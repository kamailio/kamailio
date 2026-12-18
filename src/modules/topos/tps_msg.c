/**
 * Copyright (C) 2016 Daniel-Constantin Mierla (asipto.com)
 *
 * This file is part of Kamailio, a free SIP server.
 *
 * This file is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version
 *
 *
 * This file is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 */

/*!
 * \file
 * \brief SIP-router topos ::
 * \ingroup topos
 * Module: \ref topos
 */

#include <string.h>

#include "../../core/dprint.h"
#include "../../core/mem/mem.h"
#include "../../core/data_lump.h"
#include "../../core/forward.h"
#include "../../core/resolve.h"
#include "../../core/trim.h"
#include "../../core/strutils.h"
#include "../../core/dset.h"
#include "../../core/msg_translator.h"
#include "../../core/parser/parse_rr.h"
#include "../../core/parser/parse_uri.h"
#include "../../core/parser/parse_param.h"
#include "../../core/parser/parse_from.h"
#include "../../core/parser/parse_to.h"
#include "../../core/parser/parse_via.h"
#include "../../core/parser/contact/parse_contact.h"
#include "../../core/parser/parse_refer_to.h"
#include "../../core/utils/sruid.h"
#include "tps_sn.h"


#include "tps_msg.h"
#include "tps_storage.h"

extern int _tps_param_mask_callid;
extern int _tps_key_location;
extern str _tps_cparam_name;
extern sruid_t _tps_sruid;
extern int _tps_rr_update;
extern int _tps_header_mode;
extern unsigned int _tps_methods_update_time;
extern int _tps_sn_refresh_topology;
extern int _tps_dlg_mode;

extern str _tps_context_param;
extern str _tps_context_value;

str _sr_hname_xbranch = str_init("P-SR-XBranch");
str _sr_hname_xuuid = str_init("P-SR-XUID");
str _tps_owner_hname = str_init("P-TPS-Owner");

unsigned int _tps_methods_nocontact = METHOD_CANCEL | METHOD_BYE | METHOD_PRACK;
unsigned int _tps_methods_noinitial = 0;

/**
 *
 */
int tps_skip_rw(char *s, int len)
{
	while(len > 0) {
		if(s[len - 1] == ' ' || s[len - 1] == '\t' || s[len - 1] == '\n'
				|| s[len - 1] == '\r' || s[len - 1] == ',')
			len--;
		else
			return len;
	}
	return 0;
}

/**
 *
 */
struct via_param *tps_get_via_param(struct via_body *via, str *name)
{
	struct via_param *p;
	for(p = via->param_lst; p; p = p->next) {
		if(p->name.len == name->len
				&& strncasecmp(p->name.s, name->s, name->len) == 0)
			return p;
	}
	return NULL;
}

/**
 *
 */
int tps_get_param_value(str *in, str *name, str *value)
{
	param_t *params = NULL;
	param_t *p = NULL;
	param_hooks_t phooks;
	if(parse_params(in, CLASS_ANY, &phooks, &params) < 0)
		return -1;
	for(p = params; p; p = p->next) {
		if(p->name.len == name->len
				&& strncasecmp(p->name.s, name->s, name->len) == 0) {
			*value = p->body;
			free_params(params);
			return 0;
		}
	}

	if(params)
		free_params(params);
	return 1;
}

/**
 *
 */
int tps_remove_headers(sip_msg_t *msg, uint32_t hdr)
{
	struct hdr_field *hf;
	struct lump *l;

	if(parse_headers(msg, HDR_EOH_F, 0) < 0) {
		LM_ERR("failed to parse headers\n");
		return -1;
	}
	for(hf = msg->headers; hf; hf = hf->next) {
		if(hdr != hf->type)
			continue;
		l = del_lump(msg, hf->name.s - msg->buf, hf->len, 0);
		if(l == 0) {
			LM_ERR("failed to remove the header\n");
			return -1;
		}
	}
	return 0;
}

/**
 *
 */
int tps_add_headers(sip_msg_t *msg, str *hname, str *hbody, int hpos)
{
	struct lump *anchor;
	str hs;

	if(hname == NULL || hname->len <= 0 || hbody == NULL || hbody->len <= 0)
		return 0;

	if(parse_headers(msg, HDR_EOH_F, 0) < 0) {
		LM_ERR("failed to parse headers\n");
		return -1;
	}

	if(hpos == 0) { /* append */
		/* after last header */
		anchor = anchor_lump(msg, msg->unparsed - msg->buf, 0, 0);
	} else { /* insert */
		/* before first header */
		anchor = anchor_lump(msg, msg->headers->name.s - msg->buf, 0, 0);
	}

	if(anchor == 0) {
		LM_ERR("can't get anchor\n");
		return -1;
	}

	hs.len = hname->len + 2 + hbody->len;
	hs.s = (char *)pkg_malloc(hs.len + 3);
	if(hs.s == NULL) {
		PKG_MEM_ERROR_FMT("(%.*s - %d)\n", hname->len, hname->s, hs.len);
		return -1;
	}
	memcpy(hs.s, hname->s, hname->len);
	hs.s[hname->len] = ':';
	hs.s[hname->len + 1] = ' ';
	memcpy(hs.s + hname->len + 2, hbody->s, hbody->len);

	/* add end of header if not present */
	if(hs.s[hname->len + 2 + hbody->len - 1] != '\n') {
		hs.s[hname->len + 2 + hbody->len] = '\r';
		hs.s[hname->len + 2 + hbody->len + 1] = '\n';
		hs.len += 2;
	}

	LM_DBG("adding to headers(%d) - [%.*s]\n", hpos, hs.len, hs.s);

	if(insert_new_lump_before(anchor, hs.s, hs.len, 0) == 0) {
		LM_ERR("can't insert lump\n");
		pkg_free(hs.s);
		return -1;
	}

	return 0;
}

/**
 *
 */
int tps_get_uri_param_value(str *uri, str *name, str *value)
{
	struct sip_uri puri;

	memset(value, 0, sizeof(str));
	if(parse_uri(uri->s, uri->len, &puri) < 0)
		return -1;
	return tps_get_param_value(&puri.params, name, value);
}

/**
 *
 */
int tps_get_uri_type(str *uri, int *mode, str *value)
{
	struct sip_uri puri;
	int ret;
	str r2 = {"r2", 2};

	memset(value, 0, sizeof(str));
	*mode = 0;
	if(parse_uri(uri->s, uri->len, &puri) < 0)
		return -1;

	LM_DBG("PARAMS [%.*s]\n", puri.params.len, puri.params.s);

	if(check_self(&puri.host, puri.port_no, 0) == 1) {
		/* myself -- matched on all protos */
		ret = tps_get_param_value(&puri.params, &r2, value);
		if(ret < 0)
			return -1;
		if(ret == 1)  /* not found */
			return 0; /* skip */
		LM_DBG("VALUE [%.*s]\n", value->len, value->s);
		if(value->len == 2 && strncasecmp(value->s, "on", 2) == 0)
			*mode = 1;
		memset(value, 0, sizeof(str));
		return 0; /* skip */
	}
	/* not myself & not mask ip */
	return 1; /* encode */
}

/**
 *
 */
static int tps_extract_uuid_from_uri(
		str *uri, int key_location, tps_data_t *ptsd)
{
	struct sip_uri puri;
	int ret;
	str tuuid = STR_NULL;

	if(uri == NULL || uri->s == NULL || uri->len <= 0 || ptsd == NULL) {
		return -1;
	}

	memset(ptsd, 0, sizeof(tps_data_t));

	if(parse_uri(uri->s, uri->len, &puri) < 0) {
		LM_ERR("failed to parse uri [%.*s]\n", uri->len, uri->s);
		return -1;
	}

	if(key_location == TPS_KEY_LOCATION_PARAM) {
		if(puri.sip_params.len > 0) {
			ret = tps_get_param_value(
					&puri.sip_params, &_tps_cparam_name, &tuuid);
		} else {
			ret = tps_get_param_value(&puri.params, &_tps_cparam_name, &tuuid);
		}
		if(ret < 0) {
			LM_ERR("failed to parse uri parameter from [%.*s]\n", uri->len,
					uri->s);
			return -1;
		}
		if(ret == 1 || tuuid.len <= 0) {
			LM_DBG("topos uri parameter not found in [%.*s]\n", uri->len,
					uri->s);
			return 1;
		}
		if(tuuid.len < 6) {
			LM_DBG("topos uri parameter too short in [%.*s]\n", uri->len,
					uri->s);
			return 1;
		}
	} else {
		if(puri.user.len < 6) {
			LM_DBG("uri user too short for topos uuid in [%.*s]\n", uri->len,
					uri->s);
			return 1;
		}
		tuuid = puri.user;
	}

	if(memcmp(tuuid.s, "atpsh-", 6) == 0 || memcmp(tuuid.s, "btpsh-", 6) == 0) {
		ptsd->a_uuid = tuuid;
		return 0;
	}

	LM_DBG("uri [%.*s] does not contain a topos uuid\n", uri->len, uri->s);
	return 1;
}

/**
 *
 */
static int tps_unmask_refer_to(
		sip_msg_t *msg, tps_data_t *stsd, uint32_t direction)
{
	tps_data_t ltsd;
	tps_data_t rtsd;
	str *uri;
	str nuri;
	str vuri;
	struct lump *l;
	int ulen;
	int ret;

	if(!((get_cseq(msg)->method_id) & METHOD_REFER)) {
		return 0;
	}

	if(parse_refer_to_header(msg) == -1) {
		LM_DBG("no Refer-To header\n");
		return 0;
	}
	if(msg->refer_to == NULL || get_refer_to(msg) == NULL) {
		LM_DBG("Refer-To header not found\n");
		return 0;
	}

	uri = &(get_refer_to(msg)->uri);
	memset(&ltsd, 0, sizeof(tps_data_t));
	memset(&rtsd, 0, sizeof(tps_data_t));

	ret = tps_extract_uuid_from_uri(uri, _tps_key_location, &ltsd);
	if(ret != 0) {
		return (ret > 0) ? 0 : -1;
	}

	if(stsd != NULL && stsd->x_context.len > 0) {
		ltsd.x_context = stsd->x_context;
	}

	ret = tps_storage_load_dialog(msg, &ltsd, &rtsd);
	if(ret < 0) {
		LM_ERR("failed to load dialog for Refer-To target [%.*s]\n", uri->len,
				uri->s);
		return -1;
	}
	if(ret > 0) {
		LM_DBG("no stored dialog for Refer-To target [%.*s]\n", uri->len,
				uri->s);
		return 0;
	}

	if(direction == TPS_DIR_UPSTREAM) {
		nuri = rtsd.a_contact;
	} else {
		nuri = rtsd.b_contact;
	}

	if(nuri.s == NULL || nuri.len <= 0) {
		LM_ERR("no stored contact for Refer-To target [%.*s]\n", uri->len,
				uri->s);
		return -1;
	}

	vuri.s = (char *)pkg_malloc(nuri.len + 1);
	if(vuri.s == NULL) {
		PKG_MEM_ERROR;
		return -1;
	}
	memcpy(vuri.s, nuri.s, nuri.len);
	vuri.len = nuri.len;
	vuri.s[vuri.len] = '\0';

	for(ulen = 0; ulen < uri->len; ulen++) {
		if(uri->s[ulen] == '?') {
			break;
		}
	}

	l = del_lump(msg, uri->s - msg->buf, ulen, 0);
	if(l == 0) {
		LM_ERR("failed deleting Refer-To uri\n");
		pkg_free(vuri.s);
		return -1;
	}

	if(insert_new_lump_after(l, vuri.s, vuri.len, 0) == 0) {
		LM_ERR("could not insert new Refer-To uri\n");
		pkg_free(vuri.s);
		return -1;
	}

	LM_DBG("Refer-To uri updated to [%.*s]\n", vuri.len, vuri.s);
	return 0;
}

/**
 *
 */
char *tps_msg_update(sip_msg_t *msg, unsigned int *olen)
{
	struct dest_info dst;

	init_dest_info(&dst);
	dst.proto = PROTO_UDP;
	return build_req_buf_from_sip_req(
			msg, olen, &dst, BUILD_NO_LOCAL_VIA | BUILD_NO_VIA1_UPDATE, NULL);
}

/**
 *
 */
int tps_skip_msg(sip_msg_t *msg)
{
	if(msg->cseq == NULL || get_cseq(msg) == NULL) {
		LM_WARN("Invalid/Unparsed CSeq in message. Skipping.");
		return 1;
	}

	if((get_cseq(msg)->method_id) & (METHOD_REGISTER | METHOD_PUBLISH))
		return 1;

	if(_tps_methods_noinitial != 0 && msg->first_line.type == SIP_REQUEST
			&& get_to(msg)->tag_value.len <= 0) {
		if((get_cseq(msg)->method_id) & _tps_methods_noinitial) {
			return 1;
		}
	}

	return 0;
}

/**
 *
 */
int tps_dlg_detect_direction(
		sip_msg_t *msg, tps_data_t *ptsd, uint32_t *direction)
{
	str ftag = {0, 0};
	/* detect direction - get from-tag */
	if(parse_from_header(msg) < 0 || msg->from == NULL) {
		LM_ERR("failed getting 'from' header!\n");
		goto error;
	}
	ftag = get_from(msg)->tag_value;

	if(ftag.len > 0 && ptsd->a_tag.len == ftag.len
			&& memcmp(ptsd->a_tag.s, ftag.s, ftag.len) == 0) {
		*direction = TPS_DIR_DOWNSTREAM;
	} else if(ftag.len > 0 && ptsd->b_tag.len == ftag.len
			  && memcmp(ptsd->b_tag.s, ftag.s, ftag.len) == 0) {
		*direction = TPS_DIR_UPSTREAM;
	} else {
		LM_ERR("failed to detect direction!\n");
		goto error;
	}

	return 0;

error:
	return -1;
}

/**
 * Whether an incoming in-dialog request belongs to the stored dialog:
 * the Call-ID and the From/To tag pair must match the stored values
 * for the detected direction. Tags not known yet are not checked.
 */
static int tps_dialog_msg_matches(
		sip_msg_t *msg, tps_data_t *stsd, uint32_t direction)
{
	str ftag;
	str ttag;
	str callid;
	str scid;
	str stag_a;
	str stag_b;

	if(parse_from_header(msg) < 0 || msg->from == NULL
			|| parse_to_header(msg) < 0 || msg->to == NULL
			|| get_to(msg) == NULL || msg->callid == NULL) {
		return 0;
	}
	/* trim copies of both sides before comparing */
	callid = msg->callid->body;
	trim(&callid);
	scid = stsd->a_callid;
	trim(&scid);
	if(scid.len > 0 && cmp_str(&callid, &scid) != 0) {
		return 0;
	}
	ftag = get_from(msg)->tag_value;
	trim(&ftag);
	ttag = get_to(msg)->tag_value;
	trim(&ttag);
	stag_a = stsd->a_tag;
	trim(&stag_a);
	stag_b = stsd->b_tag;
	trim(&stag_b);
	if(direction == TPS_DIR_DOWNSTREAM) {
		if(stag_a.len > 0 && cmp_str(&ftag, &stag_a) != 0) {
			return 0;
		}
		if(stag_b.len > 0 && cmp_str(&ttag, &stag_b) != 0) {
			return 0;
		}
	} else {
		if(stag_b.len > 0 && cmp_str(&ftag, &stag_b) != 0) {
			return 0;
		}
		if(stag_a.len > 0 && cmp_str(&ttag, &stag_a) != 0) {
			return 0;
		}
	}
	return 1;
}

/**
 *
 */
int tps_dlg_message_update(sip_msg_t *msg, tps_data_t *ptsd, int key_location)
{
	str tuuid = STR_NULL;
	int ret;

#define TPS_TUUID_MIN_LEN 10

	if(parse_sip_msg_uri(msg) < 0) {
		LM_ERR("failed to parse r-uri\n");
		return -1;
	}

	if(key_location == TPS_KEY_LOCATION_PARAM) {
		if(msg->parsed_uri.sip_params.len < TPS_TUUID_MIN_LEN) {
			LM_DBG("not an expected param format\n");
			return 1;
		}
		/* find the r-uri parameter */
		if(msg->parsed_uri.sip_params.len > 0) {
			ret = tps_get_param_value(
					&msg->parsed_uri.sip_params, &_tps_cparam_name, &tuuid);
		} else {
			ret = tps_get_param_value(
					&msg->parsed_uri.params, &_tps_cparam_name, &tuuid);
		}
		if(ret < 0) {
			LM_ERR("failed to parse param\n");
			return -1;
		}
		if(ret == 1) {
			LM_DBG("prefix para not found\n");
			return 1;
		}
		if(tuuid.len < 6) {
			LM_DBG("prefix param too short\n");
			return 1;
		}
	} else {
		if(msg->parsed_uri.user.len < TPS_TUUID_MIN_LEN) {
			LM_DBG("not an expected user format\n");
			return 1;
		}
		tuuid = msg->parsed_uri.user;
	}

	if((tuuid.s[0] == 'a' || tuuid.s[0] == 'b') && tuuid.s[5] == '-'
			&& memcmp(tuuid.s + 1, _tps_sruid.buf, 4) == 0) {
		ptsd->a_uuid = tuuid;
		if(tuuid.s[0] == 'b')
			ptsd->b_uuid = tuuid;
		return 0;
	}

	LM_DBG("not an expected prefix\n");

	return 1;
}

/**
 *
 */
int tps_pack_message(sip_msg_t *msg, tps_data_t *ptsd)
{
	hdr_field_t *hdr;
	via_body_t *via;
	rr_t *rr;
	int i;
	int vlen;
	int r2;
	int isreq;
	int rr_update = _tps_rr_update;

	if(ptsd->cp == NULL) {
		ptsd->cp = ptsd->cbuf;
	}

	if(_tps_rr_update) {
		if((msg->first_line.type == SIP_REQUEST)
				&& !(get_to(msg)->tag_value.len > 0)) {
			rr_update = 0;
		}
	}

	i = 0;
	for(hdr = msg->h_via1; hdr; hdr = next_sibling_hdr(hdr)) {
		for(via = (struct via_body *)hdr->parsed; via; via = via->next) {
			i++;
			vlen = tps_skip_rw(via->name.s, via->bsize);
			if(ptsd->cp + vlen + 2 >= ptsd->cbuf + TPS_DATA_SIZE) {
				LM_ERR("no more space to pack via headers\n");
				return -1;
			}
			if(i > 1) {
				*ptsd->cp = ',';
				ptsd->cp++;
				if(i > 2) {
					ptsd->x_via2.len++;
				}
			}
			memcpy(ptsd->cp, via->name.s, vlen);
			if(i == 1) {
				ptsd->x_via1.s = ptsd->cp;
				ptsd->x_via1.len = vlen;
				if(via->branch != NULL) {
					ptsd->x_vbranch1.s = ptsd->x_via1.s
										 + (via->branch->value.s - via->name.s);
					ptsd->x_vbranch1.len = via->branch->value.len;
				}
			} else {
				if(i == 2) {
					ptsd->x_via2.s = ptsd->cp;
				}
				ptsd->x_via2.len += vlen;
			}
			ptsd->cp += vlen;
		}
	}
	LM_DBG("compacted headers - x_via1: [%.*s](%d) - x_via2: [%.*s](%d)"
		   " - x_vbranch1: [%.*s](%d)\n",
			ptsd->x_via1.len, ZSW(ptsd->x_via1.s), ptsd->x_via1.len,
			ptsd->x_via2.len, ZSW(ptsd->x_via2.s), ptsd->x_via2.len,
			ptsd->x_vbranch1.len, ZSW(ptsd->x_vbranch1.s),
			ptsd->x_vbranch1.len);

	ptsd->a_rr.len = 0;
	ptsd->s_rr.len = 0;
	i = 0;
	r2 = 0;
	isreq = (msg->first_line.type == SIP_REQUEST) ? 1 : 0;
	for(hdr = msg->record_route; hdr; hdr = next_sibling_hdr(hdr)) {
		if(parse_rr(hdr) < 0) {
			LM_ERR("failed to parse RR\n");
			return -1;
		}

		for(rr = (rr_t *)hdr->parsed; rr; rr = rr->next) {
			i++;
			if(ptsd->cp + rr->nameaddr.uri.len + 4
					>= ptsd->cbuf + TPS_DATA_SIZE) {
				LM_ERR("no more space to pack rr headers\n");
				return -1;
			}
			if(isreq == 1 || rr_update) {
				/* sip request - get a+s-side record route */
				if(i > 1) {
					if(i == 2 && r2 == 0) {
						ptsd->s_rr.len = ptsd->a_rr.len;
					}
					if(i == 3 && r2 == 1) {
						ptsd->s_rr.len = ptsd->a_rr.len;
					}
					*ptsd->cp = ',';
					ptsd->cp++;
					ptsd->a_rr.len++;
					if(rr_update) {
						ptsd->b_rr.len++;
					}
				}
				if(i == 1 && rr_update) {
					ptsd->b_rr.s = ptsd->cp;
				}
				*ptsd->cp = '<';
				if(i == 1) {
					ptsd->a_rr.s = ptsd->cp;
					ptsd->s_rr.s = ptsd->cp;
				}
				if(i == 2 && r2 == 0) {
					ptsd->a_rr.s = ptsd->cp;
					ptsd->a_rr.len = 0;
				}
				if(i == 3 && r2 == 1) {
					ptsd->a_rr.s = ptsd->cp;
					ptsd->a_rr.len = 0;
				}

				ptsd->cp++;
				ptsd->a_rr.len++;
				if(rr_update) {
					ptsd->b_rr.len++;
				}

				memcpy(ptsd->cp, rr->nameaddr.uri.s, rr->nameaddr.uri.len);
				if(i == 1) {
					ptsd->bs_contact.s = ptsd->cp;
					ptsd->bs_contact.len = rr->nameaddr.uri.len;
					if(_strnstr(ptsd->bs_contact.s, ";r2=on",
							   ptsd->bs_contact.len)
							== 0) {
						LM_DBG("single record routing by proxy\n");
						ptsd->as_contact.s = ptsd->cp;
						ptsd->as_contact.len = rr->nameaddr.uri.len;
					} else {
						r2 = 1;
					}
				} else {
					if(i == 2 && ptsd->as_contact.len == 0) {
						LM_DBG("double record routing by proxy\n");
						ptsd->as_contact.s = ptsd->cp;
						ptsd->as_contact.len = rr->nameaddr.uri.len;
					}
				}
				ptsd->a_rr.len += rr->nameaddr.uri.len;
				ptsd->cp += rr->nameaddr.uri.len;
				*ptsd->cp = '>';
				ptsd->cp++;
				ptsd->a_rr.len++;
				if(rr_update) {
					ptsd->b_rr.len += rr->nameaddr.uri.len;
					ptsd->b_rr.len++;
				}
			} else {
				/* sip response - get b-side record route */
				if(i == 1) {
					ptsd->b_rr.s = ptsd->cp;
				}
				if(i > 1) {
					*ptsd->cp = ',';
					ptsd->cp++;
					ptsd->b_rr.len++;
				}
				*ptsd->cp = '<';
				ptsd->cp++;
				ptsd->b_rr.len++;
				memcpy(ptsd->cp, rr->nameaddr.uri.s, rr->nameaddr.uri.len);
				ptsd->cp += rr->nameaddr.uri.len;
				ptsd->b_rr.len += rr->nameaddr.uri.len;
				*ptsd->cp = '>';
				ptsd->cp++;
				ptsd->b_rr.len++;
			}
		}
	}
	if(isreq == 1) {
		if(i == 1) {
			ptsd->s_rr.len = ptsd->a_rr.len;
			ptsd->a_rr.len = 0;
		}
		if(i == 2 && r2 == 1) {
			ptsd->s_rr.len = ptsd->a_rr.len;
			ptsd->a_rr.len = 0;
		}
	}
	LM_DBG("compacted headers - a_rr: [%.*s](%d) - b_rr: [%.*s](%d)"
		   " - s_rr: [%.*s](%d)\n",
			ptsd->a_rr.len, ZSW(ptsd->a_rr.s), ptsd->a_rr.len, ptsd->b_rr.len,
			ZSW(ptsd->b_rr.s), ptsd->b_rr.len, ptsd->s_rr.len,
			ZSW(ptsd->s_rr.s), ptsd->s_rr.len);
	LM_DBG("compacted headers - as_contact: [%.*s](%d) - bs_contact: "
		   "[%.*s](%d)\n",
			ptsd->as_contact.len, ZSW(ptsd->as_contact.s), ptsd->as_contact.len,
			ptsd->bs_contact.len, ZSW(ptsd->bs_contact.s),
			ptsd->bs_contact.len);
	ptsd->x_rr = ptsd->a_rr;
	if(isreq == 0) {
		if(msg->first_line.u.reply.statuscode >= 180
				&& msg->first_line.u.reply.statuscode < 199) {
			/* provisional replies that create early dialogs
			 * - skip 199 Early Dialog Terminated */
			ptsd->y_rr = ptsd->b_rr;
		}
	}
	ptsd->s_method_id = get_cseq(msg)->method_id;
	if(_tps_context_value.len > 0) {
		ptsd->x_context = _tps_context_value;
	} else if(_tps_context_param.len > 0) {
		ptsd->x_context = _tps_context_param;
	}
	return 0;
}


/**
 *
 */
int tps_reinsert_via(sip_msg_t *msg, tps_data_t *ptsd, str *hbody)
{
	str hname = str_init("Via");

	if(tps_add_headers(msg, &hname, hbody, 1) < 0) {
		return -1;
	}

	return 0;
}

/**
 *
 */
int tps_reinsert_contact(sip_msg_t *msg, tps_data_t *ptsd, str *hbody)
{
	str hname = str_init("Contact");

	if(get_cseq(msg)->method_id & _tps_methods_nocontact) {
		return 0;
	}

	if(tps_add_headers(msg, &hname, hbody, 0) < 0) {
		return -1;
	}

	return 0;
}

/**
 *
 */
int tps_remove_name_headers(sip_msg_t *msg, str *hname)
{
	hdr_field_t *hf;
	struct lump *l;
	for(hf = msg->headers; hf; hf = hf->next) {
		if(hf->name.len == hname->len
				&& strncasecmp(hf->name.s, hname->s, hname->len) == 0) {
			l = del_lump(msg, hf->name.s - msg->buf, hf->len, 0);
			if(l == 0) {
				LM_ERR("unable to delete header [%.*s]\n", hname->len,
						hname->s);
				return -1;
			}
			return 0;
		}
	}
	return 0;
}

/**
 * @brief remove every topos-internal header in a SINGLE pass over the headers
 * @return number of headers marked for removal (>=0), -1 on error
 */
int tps_remove_internal_headers(sip_msg_t *msg)
{
	str *names[4];
	int nnames = 0;
	hdr_field_t *hf;
	struct lump *l;
	int i;
	int n = 0;

	names[nnames++] = &_sr_hname_xuuid;
	names[nnames++] = &_sr_hname_xbranch;
	if(_tps_dlg_mode) {
		names[nnames++] = &_tps_owner_hname;
	}

	for(hf = msg->headers; hf; hf = hf->next) {
		for(i = 0; i < nnames; i++) {
			if(hf->name.len == names[i]->len
					&& cmp_hdrname_str(&hf->name, names[i]) == 0) {
				l = del_lump(msg, hf->name.s - msg->buf, hf->len, 0);
				if(l == 0) {
					LM_CRIT("unable to delete header [%.*s]\n", names[i]->len,
							names[i]->s);
					return -1;
				}
				n++;
				break;
			}
		}
	}
	return n;
}

/**
 *
 */
int tps_reappend_separate_header_values(
		sip_msg_t *msg, tps_data_t *ptsd, str *hbody, str *hname)
{

	int i;
	str sb;
	char *p = NULL;

	if(hbody == NULL || hbody->s == NULL || hbody->len <= 0
			|| hbody->s[0] == '\0')
		return 0;

	sb.len = 1;
	p = hbody->s;
	for(i = 0; i < hbody->len - 1; i++) {
		if(hbody->s[i] == ',') {
			if(sb.len > 0) {
				sb.s = p;
				if(sb.s[sb.len - 1] == ',')
					sb.len--;
				if(tps_add_headers(msg, hname, &sb, 0) < 0) {
					return -1;
				}
			}
			sb.len = 0;
			p = hbody->s + i + 1;
		}
		sb.len++;
	}


	if(sb.len > 0) {
		sb.s = p;
		if(sb.s[sb.len - 1] == ',')
			sb.len--;
		if(tps_add_headers(msg, hname, &sb, 0) < 0) {
			return -1;
		}
	}


	return 0;
}

int tps_reappend_via(sip_msg_t *msg, tps_data_t *ptsd, str *hbody)
{
	str hname = str_init("Via");

	if(TPS_SPLIT_VIA & _tps_header_mode)
		return tps_reappend_separate_header_values(msg, ptsd, hbody, &hname);

	if(tps_add_headers(msg, &hname, hbody, 0) < 0) {
		return -1;
	}

	return 0;
}

/**
 *
 */
int tps_append_xbranch(sip_msg_t *msg, str *hbody)
{
	if(tps_add_headers(msg, &_sr_hname_xbranch, hbody, 0) < 0) {
		LM_ERR("failed to add xbranch header [%.*s]/%d\n", hbody->len, hbody->s,
				hbody->len);
		return -1;
	}

	return 0;
}

/**
 *
 */
int tps_remove_xbranch(sip_msg_t *msg)
{
	return tps_remove_name_headers(msg, &_sr_hname_xbranch);
}

/**
 *
 */
int tps_get_xbranch(sip_msg_t *msg, str *hbody)
{
	hdr_field_t *hf;
	if(parse_headers(msg, HDR_EOH_F, 0) < 0) {
		return -1;
	}

	for(hf = msg->headers; hf; hf = hf->next) {
		if(_sr_hname_xbranch.len == hf->name.len
				&& strncasecmp(_sr_hname_xbranch.s, hf->name.s, hf->name.len)
						   == 0) {
			break;
		}
	}
	if(hf != NULL) {
		*hbody = hf->body;
		return 0;
	}
	return -1;
}


/**
 *
 */
int tps_append_xuuid(sip_msg_t *msg, str *hbody)
{
	if(tps_add_headers(msg, &_sr_hname_xuuid, hbody, 0) < 0) {
		LM_ERR("failed to add xuuid header [%.*s]/%d\n", hbody->len, hbody->s,
				hbody->len);
		return -1;
	}

	return 0;
}

/**
 *
 */
int tps_remove_xuuid(sip_msg_t *msg)
{
	return tps_remove_name_headers(msg, &_sr_hname_xuuid);
}

/**
 *
 */
int tps_get_xuuid(sip_msg_t *msg, str *hbody)
{
	hdr_field_t *hf;
	if(parse_headers(msg, HDR_EOH_F, 0) < 0) {
		return -1;
	}

	for(hf = msg->headers; hf; hf = hf->next) {
		if(_sr_hname_xuuid.len == hf->name.len
				&& strncasecmp(_sr_hname_xuuid.s, hf->name.s, hf->name.len)
						   == 0) {
			break;
		}
	}
	if(hf != NULL) {
		*hbody = hf->body;
		return 0;
	}
	return -1;
}

/**
 * Whether the Call-ID header was already removed or replaced, e.g. by the
 * config in event_route[topos:msg-sending]; masking it again would corrupt it
 */
static int tps_callid_edited(sip_msg_t *msg)
{
	struct lump *l;
	int start;
	int offset;

	start = msg->callid->name.s - msg->buf;
	offset = msg->callid->body.s - msg->buf;
	for(l = msg->add_rm; l; l = l->next) {
		if(l->op == LUMP_DEL && l->u.offset >= start && l->u.offset <= offset
				&& l->u.offset + l->len > offset) {
			return 1;
		}
	}
	return 0;
}

/**
 * Whether tag belongs to the side that sent the initial request of the dialog
 * with the Call-ID of msg: 1 - yes, 0 - no, -1 - unknown
 */
static int tps_tag_of_initiator(sip_msg_t *msg, str *tag)
{
	str callid;

	callid = msg->callid->body;
	trim(&callid);
	return tps_storage_is_initiator(&callid, tag);
}

/**
 *
 */
int tps_reappend_rr(sip_msg_t *msg, tps_data_t *ptsd, str *hbody)
{
	str hname = str_init("Record-Route");

	if(TPS_SPLIT_RECORD_ROUTE & _tps_header_mode)
		return tps_reappend_separate_header_values(msg, ptsd, hbody, &hname);

	if(tps_add_headers(msg, &hname, hbody, 0) < 0) {
		return -1;
	}

	return 0;
}

/**
 *
 */
int tps_reappend_route(sip_msg_t *msg, tps_data_t *ptsd, str *hbody, int rev)
{
	str hname = str_init("Route");
	int i;
	int c;
	str sb;

	if(hbody == NULL || hbody->s == NULL || hbody->len <= 0
			|| hbody->s[0] == '\0')
		return 0;

	if(rev == 1) {
		c = 0;
		sb.len = 1;
		for(i = hbody->len - 2; i >= 0; i--) {
			if(hbody->s[i] == ',') {
				c = 1;
				if(sb.len > 0) {
					sb.s = hbody->s + i + 1;
					if(sb.s[sb.len - 1] == ',')
						sb.len--;
					if(tps_add_headers(msg, &hname, &sb, 0) < 0) {
						return -1;
					}
				}
				sb.len = 0;
			}
			sb.len++;
		}
		if(c == 1) {
			if(sb.len > 0) {
				sb.s = hbody->s;
				if(sb.s[sb.len - 1] == ',')
					sb.len--;
				if(tps_add_headers(msg, &hname, &sb, 0) < 0) {
					return -1;
				}
			}
			return 0;
		}
	}

	sb = *hbody;
	if(sb.len > 0 && sb.s[sb.len - 1] == ',')
		sb.len--;
	trim_zeros_lr(&sb);
	trim(&sb);
	if(sb.len > 0 && sb.s[sb.len - 1] == ',')
		sb.len--;
	if(TPS_SPLIT_ROUTE & _tps_header_mode)
		return tps_reappend_separate_header_values(msg, ptsd, &sb, &hname);
	if(tps_add_headers(msg, &hname, &sb, 0) < 0) {
		return -1;
	}

	return 0;
}

/**
 * Find the owner node address from the stored s_rr.
 * returns 0 on success and fills *out_puri
 * returns -1 when there is no usable bare-IP s_rr
 */
static int tps_owner_uri_from_srr(tps_data_t *stsd, sip_uri_t *out_puri)
{
	rr_t *srr = NULL;
	rr_t *entry = NULL;
	int ret = -1;

	if(stsd == NULL || out_puri == NULL || stsd->s_rr.len <= 0) {
		return -1;
	}
	if(parse_rr_body(stsd->s_rr.s, stsd->s_rr.len, &srr) < 0 || srr == NULL) {
		return -1;
	}
	for(entry = srr; entry != NULL; entry = entry->next) {
		if(parse_uri(entry->nameaddr.uri.s, entry->nameaddr.uri.len, out_puri)
						== 0
				&& (str2ip(&out_puri->host) != NULL
						|| str2ip6(&out_puri->host) != NULL)) {
			/* bare IP host only; an FQDN names no specific owner */
			ret = 0;
			break;
		}
	}
	free_rr(&srr);
	return ret;
}

/**
 *
 */
int tps_request_received(sip_msg_t *msg, int dialog)
{
	tps_data_t mtsd;
	tps_data_t stsd;
	tps_data_t btsd;
	str lkey;
	str nuri;
	str *nsrr;
	uint32_t direction = TPS_DIR_DOWNSTREAM;
	int ret;
	int use_branch = 0;
	int dlg_found = 0;
	int subscribe_notify = 0;
	unsigned int metid = 0;
	uint32_t up_mode = 0;
	rr_t *srr = NULL;
	sip_uri_t opuri;
	str oduri;
	char odbuf[256];
	int um_has_owner = 0;

	LM_DBG("handling incoming request\n");

	if(dialog == 0) {
		/* nothing to do for initial request */
		return 0;
	}

	memset(&mtsd, 0, sizeof(tps_data_t));
	memset(&stsd, 0, sizeof(tps_data_t));
	memset(&btsd, 0, sizeof(tps_data_t));

	tps_unmask_callid(msg);

	if(tps_pack_message(msg, &mtsd) < 0) {
		LM_ERR("failed to extract and pack the headers\n");
		return -1;
	}

	ret = tps_dlg_message_update(msg, &mtsd, _tps_key_location);
	if(ret < 0) {
		LM_ERR("failed to update on dlg message\n");
		return -1;
	}

	lkey = msg->callid->body;
	LM_DBG("callid [%.*s] - a_uuid [%.*s] - b_uuid [%.*s]\n", lkey.len, lkey.s,
			mtsd.a_uuid.len, ((mtsd.a_uuid.len > 0) ? mtsd.a_uuid.s : ""),
			mtsd.b_uuid.len, ((mtsd.b_uuid.len > 0) ? mtsd.b_uuid.s : ""));

	tps_storage_lock_get(&lkey);

	ret = tps_storage_load_dialog(msg, &mtsd, &stsd);
	if(ret < 0) {
		goto error;
	}
	dlg_found = (ret == 0) ? 1 : 0;

	/* unmask-miss: capture the owner node from the dialog s_rr now */
	if(_tps_dlg_mode && (stsd.a_contact.len <= 0 || stsd.b_contact.len <= 0)
			&& tps_owner_uri_from_srr(&stsd, &opuri) == 0) {
		oduri.s = odbuf;
		oduri.len =
				snprintf(odbuf, sizeof(odbuf), "sip:%.*s:%u", opuri.host.len,
						opuri.host.s, opuri.port_no ? opuri.port_no : SIP_PORT);
		if(oduri.len > 0 && oduri.len < (int)sizeof(odbuf)) {
			um_has_owner = 1;
		}
	}

	metid = get_cseq(msg)->method_id;
	subscribe_notify = ((metid & METHOD_NOTIFY) && stsd.s_method.len == 9
						&& strncasecmp(stsd.s_method.s, "SUBSCRIBE", 9) == 0);
	if((metid
			   & (METHOD_BYE | METHOD_INFO | METHOD_PRACK | METHOD_UPDATE
					   | METHOD_NOTIFY))
			&& !subscribe_notify && stsd.b_contact.len <= 0) {
		/* No B-side contact in an INVITE dialog: use its initial branch.
		 * A NOTIFY in a SUBSCRIBE dialog can arrive before the 200 response
		 * updates the B-side contact; its dialog A-side contact is already
		 * usable and must not be replaced with transaction data. */
		if(metid & (METHOD_BYE | METHOD_UPDATE | METHOD_NOTIFY)) {
			/* detect direction - via from-tag */
			if(tps_dlg_detect_direction(msg, &stsd, &direction) < 0) {
				goto error;
			}
		}
		if(tps_storage_link_msg(msg, &mtsd, direction) < 0) {
			goto error;
		}
		mtsd.direction = direction;
		ret = tps_storage_load_branch(msg, &mtsd, &btsd, 1);
		if(ret < 0) {
			goto error;
		}
		if(ret == 0) {
			stsd = btsd;
			use_branch = 1;
		} else {
			LM_DBG("initial branch record not found - using dialog record\n");
		}
	} else {
		/* detect direction - via from-tag */
		if(tps_dlg_detect_direction(msg, &stsd, &direction) < 0) {
			goto error;
		}
		mtsd.direction = direction;
	}

	tps_storage_lock_release(&lkey);

	/* Only matching messages rewrite the R-URI from stored contacts
	 * or update the stored dialog. */
	if((dlg_found || use_branch)
			&& !tps_dialog_msg_matches(msg, &stsd, direction)) {
		LM_WARN("in-dialog %.*s does not match stored dialog "
				"(call-id=%.*s): skipping topos processing\n",
				get_cseq(msg)->method.len, get_cseq(msg)->method.s,
				msg->callid->body.len, msg->callid->body.s);
		return 0;
	}

	if(use_branch && direction == TPS_DIR_DOWNSTREAM) {
		nuri = stsd.b_contact;
	} else {
		if(direction == TPS_DIR_UPSTREAM) {
			nuri = stsd.a_contact;
		} else {
			nuri = stsd.b_contact;
		}
	}
	if(nuri.len > 0) {
		if(rewrite_uri(msg, &nuri) < 0) {
			LM_ERR("failed to update r-uri\n");
			return -1;
		} else {
			LM_DBG("r-uri updated to: [%.*s]\n", nuri.len, nuri.s);
		}
	} else if(_tps_dlg_mode && (mtsd.a_uuid.len > 0 || mtsd.b_uuid.len > 0)) {
		/* unmask-miss: dialog loaded but the near contact is empty */
		LM_WARN("unmask miss, near contact empty: call_id=%.*s method=%.*s "
				"cseq=%.*s dir=%s use_branch=%d um_has_owner=%d "
				"a_contact_len=%d b_contact_len=%d r-uri=%.*s left masked\n",
				msg->callid->body.len, msg->callid->body.s,
				get_cseq(msg)->method.len, get_cseq(msg)->method.s,
				get_cseq(msg)->number.len, get_cseq(msg)->number.s,
				(direction == TPS_DIR_UPSTREAM) ? "upstream" : "downstream",
				use_branch, um_has_owner, stsd.a_contact.len,
				stsd.b_contact.len, msg->first_line.u.request.uri.len,
				msg->first_line.u.request.uri.s);

		if(um_has_owner) {
			tps_add_headers(msg, &_tps_owner_hname, &oduri, 0);
		}

		/* return here on purpose; keep the request masked and skip topos */
		return 0;
	}
	if(tps_unmask_refer_to(msg, &stsd, direction) < 0) {
		LM_ERR("failed to update Refer-To header\n");
		return -1;
	}

	/* sn refresh: route this request via this node's own s_rr too */
	nsrr = &stsd.s_rr;
	if(_tps_sn_refresh_topology && !(metid & METHOD_OPTIONS)) {

		/* reset all interesting headers needed for refresh */
		mtsd.s_rr.s = mtsd.as_contact.s = mtsd.bs_contact.s = 0;
		mtsd.s_rr.len = mtsd.as_contact.len = mtsd.bs_contact.len = 0;

		if(stsd.s_rr.len > 0
				&& parse_rr_body(stsd.s_rr.s, stsd.s_rr.len, &srr) < 0) {
			LM_ERR("failed to parse stored s_rr [%.*s]\n", stsd.s_rr.len,
					stsd.s_rr.s);
			srr = NULL;
		}

		/* refresh mtsd's s_rr */
		tps_refresh_srr_from_sn(&mtsd, srr);
		if(mtsd.s_rr.len > 0) {
			LM_DBG("dialog refresh call_id=%.*s method=%.*s cseq=%.*s: "
				   "s_rr differs: stored=[%.*s] "
				   "new=[%.*s]\n",
					msg->callid->body.len, msg->callid->body.s,
					get_cseq(msg)->method.len, get_cseq(msg)->method.s,
					get_cseq(msg)->number.len, get_cseq(msg)->number.s,
					stsd.s_rr.len, stsd.s_rr.s, mtsd.s_rr.len, mtsd.s_rr.s);
			up_mode |= TPS_DBU_SRR;
			nsrr = &mtsd.s_rr;
		}

		/* refresh mtsd's as/bs contacts */
		tps_refresh_scontacts_from_sn(&mtsd, &stsd, srr);
		if(mtsd.as_contact.len > 0) {
			LM_DBG("dialog refresh call_id=%.*s method=%.*s cseq=%.*s: "
				   "as_contact differs: stored=[%.*s] "
				   "new=[%.*s]\n",
					msg->callid->body.len, msg->callid->body.s,
					get_cseq(msg)->method.len, get_cseq(msg)->method.s,
					get_cseq(msg)->number.len, get_cseq(msg)->number.s,
					stsd.as_contact.len, stsd.as_contact.s, mtsd.as_contact.len,
					mtsd.as_contact.s);
			up_mode |= TPS_DBU_SCONTACT;
		}
		if(mtsd.bs_contact.len > 0) {
			LM_DBG("dialog refresh call_id=%.*s method=%.*s cseq=%.*s: "
				   "bs_contact differs: stored=[%.*s] "
				   "new=[%.*s]\n",
					msg->callid->body.len, msg->callid->body.s,
					get_cseq(msg)->method.len, get_cseq(msg)->method.s,
					get_cseq(msg)->number.len, get_cseq(msg)->number.s,
					stsd.bs_contact.len, stsd.bs_contact.s, mtsd.bs_contact.len,
					mtsd.bs_contact.s);
			up_mode |= TPS_DBU_SCONTACT;
		}

		free_rr(&srr);
	}

	if(use_branch) {
		LM_DBG("use branch for routing information, request from direction "
			   "%d\n",
				direction);
		if(tps_reappend_route(
				   msg, &stsd, nsrr, (direction == TPS_DIR_UPSTREAM) ? 0 : 1)
				< 0) {
			LM_ERR("failed to reappend s-route\n");
			return -1;
		}
		if(direction == TPS_DIR_UPSTREAM) {
			if(tps_reappend_route(msg, &stsd, &stsd.x_rr, 0) < 0) {
				LM_ERR("failed to reappend a-route\n");
				return -1;
			}
		} else {
			if(tps_reappend_route(msg, &stsd, &stsd.y_rr, 1) < 0) {
				LM_ERR("failed to reappend b-route\n");
				return -1;
			}
		}
	} else {
		if(tps_reappend_route(
				   msg, &stsd, nsrr, (direction == TPS_DIR_UPSTREAM) ? 0 : 1)
				< 0) {
			LM_ERR("failed to reappend s-route\n");
			return -1;
		}
		if(direction == TPS_DIR_UPSTREAM) {
			if(tps_reappend_route(msg, &stsd, &stsd.a_rr, 0) < 0) {
				LM_ERR("failed to reappend a-route\n");
				return -1;
			}
		} else {
			if(tps_reappend_route(msg, &stsd, &stsd.b_rr, 1) < 0) {
				LM_ERR("failed to reappend b-route\n");
				return -1;
			}
		}
	}
	if(dialog != 0) {
		if(stsd.a_uuid.len > 0) {
			tps_append_xuuid(msg, &stsd.a_uuid);
		} else if(stsd.b_uuid.len > 0) {
			/* stored record has no a-side uuid (e.g., dialog created without
			 * a-side local contact) - link via the b-side uuid so outgoing
			 * processing can still load the dialog record and detect the
			 * direction; otherwise the no-x-uuid fallback in
			 * tps_request_sent() assumes downstream and wrongly masks the
			 * Call-ID of in-dialog ACKs relayed upstream */
			tps_append_xuuid(msg, &stsd.b_uuid);
		} else if(dlg_found && mtsd.a_uuid.len > 0) {
			/* record found but carries no uuid values (e.g., branch record
			 * loaded on the no-b-contact fallback path) - use the r-uri
			 * token that keyed the dialog lookup; when no record was found,
			 * append nothing so the outgoing side keeps the stateless
			 * cover behavior for local ACK/CANCEL */
			tps_append_xuuid(msg, &mtsd.a_uuid);
		}
		if(_tps_rr_update) {
			if(tps_storage_update_dialog(
					   msg, &mtsd, &stsd, TPS_DBU_RPLATTRS | TPS_DBU_BRR)
					< 0) {
				return -1;
			}
		}
		if(metid & _tps_methods_update_time) {
			if(tps_storage_update_dialog(
					   msg, &mtsd, &stsd, TPS_DBU_CONTACT | TPS_DBU_TIME)
					< 0) {
				return -1;
			}
		}

		if(_tps_sn_refresh_topology && !(metid & METHOD_OPTIONS)) {
			/* store mtsd's s_rr/as/bs contacts if refreshed */
			if(up_mode != 0) {
				LM_DBG("dialog refresh call_id=%.*s method=%.*s cseq=%.*s: "
					   "do persist, mode=0x%x\n",
						msg->callid->body.len, msg->callid->body.s,
						get_cseq(msg)->method.len, get_cseq(msg)->method.s,
						get_cseq(msg)->number.len, get_cseq(msg)->number.s,
						up_mode);
				if(tps_storage_update_dialog(msg, &mtsd, &stsd, up_mode) < 0) {
					return -1;
				}
			} else {
				LM_DBG("dialog refresh call_id=%.*s method=%.*s cseq=%.*s: "
					   "skip persist\n",
						msg->callid->body.len, msg->callid->body.s,
						get_cseq(msg)->method.len, get_cseq(msg)->method.s,
						get_cseq(msg)->number.len, get_cseq(msg)->number.s);
			}
		}
	}
	return 0;

error:
	tps_storage_lock_release(&lkey);
	return -1;
}

/**
 *
 */
int tps_response_received(sip_msg_t *msg)
{
	tps_data_t mtsd;
	tps_data_t stsd;
	tps_data_t btsd;
	str lkey;
	uint32_t direction = TPS_DIR_DOWNSTREAM;

	LM_DBG("handling incoming response\n");

	memset(&mtsd, 0, sizeof(tps_data_t));
	memset(&stsd, 0, sizeof(tps_data_t));
	memset(&btsd, 0, sizeof(tps_data_t));

	tps_unmask_callid(msg);

	if(tps_pack_message(msg, &mtsd) < 0) {
		LM_ERR("failed to extract and pack the headers\n");
		return -1;
	}
	lkey = msg->callid->body;

	tps_storage_lock_get(&lkey);
	if(tps_storage_load_branch(msg, &mtsd, &btsd, 0) < 0) {
		goto error;
	}
	LM_DBG("loaded dialog a_uuid [%.*s]\n", btsd.a_uuid.len,
			ZSW(btsd.a_uuid.s));
	if(tps_storage_load_dialog(msg, &btsd, &stsd) < 0) {
		goto error;
	}

	/* detect direction - via from-tag */
	if(tps_dlg_detect_direction(msg, &stsd, &direction) < 0) {
		goto error;
	}
	mtsd.direction = direction;
	if(tps_storage_update_branch(
			   msg, &mtsd, &btsd, TPS_DBU_CONTACT | TPS_DBU_RPLATTRS)
			< 0) {
		goto error;
	}
	if(tps_storage_update_dialog(msg, &mtsd, &stsd,
			   (_tps_rr_update) ? (TPS_DBU_RPLATTRS | TPS_DBU_BRR | TPS_DBU_ARR)
								: TPS_DBU_RPLATTRS)
			< 0) {
		goto error;
	}
	tps_storage_lock_release(&lkey);

	tps_reappend_via(msg, &btsd, &btsd.x_via);
	tps_reappend_rr(msg, &btsd, &btsd.s_rr);
	tps_reappend_rr(msg, &btsd, &btsd.x_rr);
	tps_append_xbranch(msg, &mtsd.x_vbranch1);

	if(msg->first_line.u.reply.statuscode > 299
			&& (get_cseq(msg)->method_id
					& (METHOD_INVITE | METHOD_SUBSCRIBE))) {
		LM_DBG("%d reply end dialog storage\n",
				msg->first_line.u.reply.statuscode);
		tps_storage_end_dialog(msg, &mtsd, &stsd);
	}

	return 0;

error:
	tps_storage_lock_release(&lkey);
	return -1;
}

/**
 *
 */
int tps_request_sent(sip_msg_t *msg, int dialog, int local)
{
	tps_data_t mtsd;
	tps_data_t btsd;
	tps_data_t stsd;
	tps_data_t *ptsd;
	str lkey;
	str xuuid;
	uint32_t direction = TPS_DIR_DOWNSTREAM;
	int dlg_loaded = 0;
	int dlg_valid = 1;

	LM_DBG("handling outgoing request (%d, %d)\n", dialog, local);

	memset(&mtsd, 0, sizeof(tps_data_t));
	memset(&btsd, 0, sizeof(tps_data_t));
	memset(&stsd, 0, sizeof(tps_data_t));
	ptsd = NULL;

	if(tps_pack_message(msg, &mtsd) < 0) {
		LM_ERR("failed to extract and pack the headers\n");
		return -1;
	}

	if(dialog != 0) {
		if(tps_get_xuuid(msg, &xuuid) < 0) {
			LM_DBG("no x-uuid header - local message only - Call-ID mask if "
				   "downstream \n");
			if(get_cseq(msg)->method_id == METHOD_ACK
					|| get_cseq(msg)->method_id == METHOD_CANCEL) {
				/* cover stateless forwarding */
				tps_remove_headers(msg, HDR_RECORDROUTE_T);
				tps_remove_headers(msg, HDR_CONTACT_T);
				tps_remove_headers(msg, HDR_VIA_T);
				tps_reinsert_via(msg, &mtsd, &mtsd.x_via1);
				/* ACK and CANCEL go downstream so Call-ID mask required,
				 * unless sent to the side that started the dialog (e.g.,
				 * ACK to a negative reply for a request of the other side) */
				if(tps_tag_of_initiator(msg, &get_to(msg)->tag_value) != 1
						&& !tps_callid_edited(msg)) {
					tps_mask_callid(msg);
				}
			} else if(local) {
				/* generated on behalf of the side that started the dialog,
				 * so it goes downstream (e.g., dlg_req_within() to callee) */
				if(parse_from_header(msg) == 0
						&& tps_tag_of_initiator(msg, &get_from(msg)->tag_value)
								   == 1
						&& !tps_callid_edited(msg)) {
					tps_mask_callid(msg);
				}
			}
			return 0;
		}
		mtsd.a_uuid = xuuid;
		tps_remove_xuuid(msg);
	}

	lkey = msg->callid->body;

	tps_storage_lock_get(&lkey);

	if(dialog != 0) {
		if(tps_storage_load_dialog(msg, &mtsd, &stsd) == 0) {
			ptsd = &stsd;
			dlg_loaded = 1;
		}
		/* detect direction - via from-tag */
		if(tps_dlg_detect_direction(msg, &stsd, &direction) < 0) {
			goto error;
		}
		mtsd.direction = direction;
		/* only matching messages record a branch or update the dialog */
		if(dlg_loaded) {
			dlg_valid = tps_dialog_msg_matches(msg, &stsd, direction);
			if(!dlg_valid) {
				LM_WARN("outgoing %.*s does not match stored dialog "
						"(call-id=%.*s): skipping dialog update\n",
						get_cseq(msg)->method.len, get_cseq(msg)->method.s,
						msg->callid->body.len, msg->callid->body.s);
			}
		}
	}

	if(tps_storage_load_branch(msg, &mtsd, &btsd, 0) != 0) {
		if(dlg_valid && tps_storage_record(msg, &mtsd, dialog, direction) < 0) {
			goto error;
		}
	} else {
		if(ptsd == NULL)
			ptsd = &btsd;
	}

	if(ptsd == NULL)
		ptsd = &mtsd;

	/* local generated requests */
	if(local) {
		/* ACK and CANCEL go downstream */
		if(get_cseq(msg)->method_id == METHOD_ACK
				|| get_cseq(msg)->method_id == METHOD_CANCEL || local == 2) {
			// ts_mask_callid(&msg);
			goto done;
		} else {
			/* should be for upstream */
			goto done;
		}
	}

	tps_remove_headers(msg, HDR_RECORDROUTE_T);
	/* keep the original Contact when there is no stored surrogate contact
	 * to reinsert (e.g., record created without that leg's local contact) -
	 * a request without any Contact is worse than an unmasked one; still
	 * strip it for the methods that do not use Contact at all */
	if((get_cseq(msg)->method_id & _tps_methods_nocontact)
			|| ((direction == TPS_DIR_UPSTREAM) ? ptsd->as_contact.len
												: ptsd->bs_contact.len)
					   > 0) {
		tps_remove_headers(msg, HDR_CONTACT_T);
	}
	tps_remove_headers(msg, HDR_VIA_T);

	tps_reinsert_via(msg, &mtsd, &mtsd.x_via1);
	if(direction == TPS_DIR_UPSTREAM) {
		tps_reinsert_contact(msg, ptsd, &ptsd->as_contact);
	} else {
		tps_reinsert_contact(msg, ptsd, &ptsd->bs_contact);
	}

	if(dialog != 0 && dlg_valid) {
		tps_storage_end_dialog(msg, &mtsd, ptsd);
		if(tps_storage_update_dialog(msg, &mtsd, &stsd,
				   (_tps_rr_update) ? (TPS_DBU_CONTACT | TPS_DBU_ARR)
									: TPS_DBU_CONTACT)
				< 0) {
			goto error;
		}
	}

done:
	tps_storage_lock_release(&lkey);
	if(direction == TPS_DIR_DOWNSTREAM) {
		tps_mask_callid(msg);
	}

	return 0;

error:
	tps_storage_lock_release(&lkey);
	return -1;
}

/**
 *
 */
int tps_response_sent(sip_msg_t *msg)
{
	tps_data_t mtsd;
	tps_data_t stsd;
	tps_data_t btsd;
	str lkey;
	uint32_t direction = TPS_DIR_UPSTREAM;
	str xvbranch = {0, 0};
	int contact_keep = 0;

	LM_DBG("handling outgoing response\n");

	memset(&mtsd, 0, sizeof(tps_data_t));
	memset(&stsd, 0, sizeof(tps_data_t));
	memset(&btsd, 0, sizeof(tps_data_t));

	if(tps_get_xbranch(msg, &xvbranch) < 0) {
		/* not a forwarded reply - a locally generated one for a request that
		 * came from the other side than the one that started the dialog has
		 * the unmasked Call-ID and needs it masked */
		if(parse_to_header(msg) == 0 && msg->to != NULL
				&& get_to(msg)->tag_value.len > 0
				&& tps_tag_of_initiator(msg, &get_to(msg)->tag_value) == 1
				&& !tps_callid_edited(msg)) {
			LM_DBG("no x-branch header - local reply, masking Call-ID\n");
			tps_mask_callid(msg);
		} else {
			LM_DBG("no x-branch header - nothing to do\n");
		}
		return 0;
	}

	if(tps_pack_message(msg, &mtsd) < 0) {
		LM_ERR("failed to extract and pack the headers\n");
		return -1;
	}
	mtsd.x_vbranch1 = xvbranch;
	tps_remove_xbranch(msg);

	if(get_cseq(msg)->method_id == METHOD_MESSAGE) {
		tps_remove_headers(msg, HDR_RECORDROUTE_T);
		tps_remove_headers(msg, HDR_CONTACT_T);
		return 0;
	}

	lkey = msg->callid->body;

	tps_storage_lock_get(&lkey);
	if(tps_storage_load_branch(msg, &mtsd, &btsd, 0) < 0) {
		goto error;
	}
	LM_DBG("loaded branch a_uuid [%.*s]\n", btsd.a_uuid.len,
			ZSW(btsd.a_uuid.s));
	if(tps_storage_load_dialog(msg, &btsd, &stsd) < 0) {
		goto error;
	}
	tps_storage_lock_release(&lkey);

	/* detect direction - via from-tag */
	if(tps_dlg_detect_direction(msg, &stsd, &direction) < 0) {
		goto error1;
	}
	mtsd.direction = direction;

	tps_remove_headers(msg, HDR_RECORDROUTE_T);

	/* keep contact without updates for redirect responses sent out */
	if(msg->first_line.u.reply.statuscode >= 300
			&& msg->first_line.u.reply.statuscode < 400) {
		contact_keep = 1;
	}
	if(contact_keep == 0 && msg->first_line.u.reply.statuscode > 100
			&& msg->first_line.u.reply.statuscode < 200
			&& msg->contact == NULL) {
		contact_keep = 1;
	}
	if(contact_keep == 0 && msg->first_line.u.reply.statuscode >= 400
			&& msg->first_line.u.reply.statuscode < 500
			&& msg->contact == NULL) {
		contact_keep = 1;
	}
	if(contact_keep == 0
			&& ((direction == TPS_DIR_DOWNSTREAM) ? stsd.as_contact.len
												  : stsd.bs_contact.len)
					   <= 0) {
		/* no stored surrogate contact to reinsert (e.g., record created
		 * without that leg's local contact) - keep the original one */
		contact_keep = 1;
	}
	if(contact_keep == 0) {
		tps_remove_headers(msg, HDR_CONTACT_T);
		if(direction == TPS_DIR_DOWNSTREAM) {
			tps_reinsert_contact(msg, &stsd, &stsd.as_contact);
		} else {
			tps_reinsert_contact(msg, &stsd, &stsd.bs_contact);
		}
	}

	tps_reappend_rr(msg, &btsd, &btsd.x_rr);
	if(tps_storage_update_branch(msg, &mtsd, &btsd, TPS_DBU_CONTACT) < 0) {
		goto error1;
	}
	if(tps_storage_update_dialog(msg, &mtsd, &stsd, TPS_DBU_CONTACT) < 0) {
		goto error1;
	}

	if(direction == TPS_DIR_UPSTREAM) {
		tps_mask_callid(msg);
	}
	return 0;

error:
	tps_storage_lock_release(&lkey);
error1:
	return -1;
}
