/*
 * sip msg. header proxy parser
 *
 * Copyright (C) 2001-2003 FhG Fokus
 *
 * This file is part of Kamailio, a free SIP server.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Kamailio is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version
 *
 * Kamailio is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *
 */

/** Parser :: SIP Message header proxy parser.
 * @file
 * @ingroup parser
 */

/*! \defgroup parser SIP-router SIP message parser
 *
 * The SIP message parser
 *
 */


#include <string.h>
#include <stdlib.h>
#include <sys/time.h>

#include "../comp_defs.h"
#include "msg_parser.h"
#include "parser_f.h"
#include "../ut.h"
#include "../error.h"
#include "../dprint.h"
#include "../data_lump_rpl.h"
#include "../mem/mem.h"
#include "../core_stats.h"
#include "../globals.h"
#include "parse_hname2.h"
#include "parse_uri.h"
#include "parse_content.h"
#include "parse_to.h"
#include "parse_crlf.h"
#include "../compiler_opt.h"

#ifdef DEBUG_DMALLOC
#include <mem/dmalloc.h>
#endif


#define parse_hname(_b, _e, _h) parse_hname2((_b), (_e), (_h))

/* number of via's encountered */
int via_cnt;
/* global request flags */
msg_flags_t global_req_flags = 0;

int ksr_sip_parser_mode = KSR_SIP_PARSER_MODE_STRICT_LAZY;

/* advance _p to the next header, including folded continuation lines.
 * _match is NULL if no '\n' is found. */
#define GET_HDR_NEXT(_p, _end, _match)                                   \
	do {                                                                 \
		do {                                                             \
			(_match) = q_memchr((_p), '\n', (_end) - (_p));              \
			if((_match) == NULL)                                         \
				break;                                                   \
			(_match)++;                                                  \
			(_p) = (_match);                                             \
		} while(((_p) < (_end)) && ((*(_p) == ' ') || (*(_p) == '\t'))); \
	} while(0)

/* fill hdr and set *next to the following header line (or the EOH crlf).
 * next may be NULL if the caller does not need that pointer.
 * returns 0 on success, -1 on parse error, -2 if the Via body cannot be
 * allocated. hdr->type is HDR_ERROR_T only when parse_hname failed; a body
 * parse error keeps the name type. */
int get_hdr_field(char *const buf, char *const end, struct hdr_field *const hdr,
		char **next)
{
	char *tmp = 0;
	char *match;
	struct via_body *vb;
	struct cseq_body *cseq_b;
	struct to_body *to_b;
	int integer, err, parse_rc;
	unsigned uval;

	if(next)
		*next = NULL;

	if(!buf) {
		DBG("null buffer pointer\n");
		goto error;
	}

	if((*buf) == '\n' || (*buf) == '\r') {
		/* double crlf or lflf or crcr */
		DBG("found end of header\n");
		hdr->type = HDR_EOH_T;
		if(next)
			*next = buf;
		return 0;
	}

	tmp = parse_hname(buf, end, hdr);
	if(hdr->type == HDR_ERROR_T) {
		LOG(cfg_get(core, core_cfg, sip_parser_log), "bad header\n");
		goto error;
	}

	/* eliminate leading whitespace */
	tmp = eat_lws_end(tmp, end);
	if(tmp >= end) {
		ERR("HF empty\n");
		goto error;
	}

	/* if header-field well-known, parse it, find its end otherwise ;
	 * after leaving the hdr->type switch, tmp should be set to the
	 * next header field
	 */
	switch(hdr->type) {
		case HDR_VIA_T:
			/* keep number of vias parsed -- we want to report it in
			   replies for diagnostic purposes */
			via_cnt++;
			vb = pkg_malloc(sizeof(struct via_body));
			if(vb == 0) {
				ERR("Error allocating Via body\n");
				return E_OUT_OF_MEM;
			}
			memset(vb, 0, sizeof(struct via_body));
			hdr->body.s = tmp;
			tmp = parse_via_ex(tmp, end, vb, &parse_rc);
			if(vb->error == PARSE_ERROR) {
				ERR("bad via\n");
				free_via_list(vb);
				if(parse_rc == E_OUT_OF_MEM)
					return parse_rc;
				goto error;
			}
			hdr->parsed = vb;
			vb->hdr.s = hdr->name.s;
			vb->hdr.len = hdr->name.len;
			hdr->body.len = tmp - hdr->body.s;
			break;
		case HDR_CSEQ_T:
			cseq_b = pkg_malloc(sizeof(struct cseq_body));
			if(cseq_b == 0) {
				ERR("Error allocating CSeq body\n");
				return E_OUT_OF_MEM;
			}
			memset(cseq_b, 0, sizeof(struct cseq_body));
			hdr->body.s = tmp;
			tmp = parse_cseq(tmp, end, cseq_b);
			if(cseq_b->error == PARSE_ERROR) {
				ERR("bad cseq\n");
				free_cseq(cseq_b);
				goto error;
			}
			hdr->parsed = cseq_b;
			hdr->body.len = tmp - hdr->body.s;
			DBG("cseq <%.*s>: <%.*s> <%.*s>\n", hdr->name.len, ZSW(hdr->name.s),
					cseq_b->number.len, ZSW(cseq_b->number.s),
					cseq_b->method.len, cseq_b->method.s);
			break;
		case HDR_FROM_T:
			tmp = parse_to_body_ex(tmp, end, hdr, &parse_rc);
			if(tmp == NULL) {
				if(parse_rc == E_OUT_OF_MEM)
					return parse_rc;
				goto error;
			}
			to_b = (struct to_body *)hdr->parsed;
			DBG("<%.*s> [%d]; uri=[%.*s]\n", hdr->name.len, ZSW(hdr->name.s),
					hdr->body.len, to_b->uri.len, ZSW(to_b->uri.s));
			DBG("from body (%d)[%.*s], from tag (%d)[%.*s]\n", to_b->body.len,
					to_b->body.len, ZSW(to_b->body.s), to_b->tag_value.len,
					to_b->tag_value.len, ZSW(to_b->tag_value.s));
			break;
		case HDR_TO_T:
			tmp = parse_to_body_ex(tmp, end, hdr, &parse_rc);
			if(tmp == NULL) {
				if(parse_rc == E_OUT_OF_MEM)
					return parse_rc;
				goto error;
			}
			to_b = (struct to_body *)hdr->parsed;
			DBG("<%.*s> [%d]; uri=[%.*s]\n", hdr->name.len, ZSW(hdr->name.s),
					hdr->body.len, to_b->uri.len, ZSW(to_b->uri.s));
			DBG("to body (%d)[%.*s], to tag (%d)[%.*s]\n", to_b->body.len,
					to_b->body.len, ZSW(to_b->body.s), to_b->tag_value.len,
					to_b->tag_value.len, ZSW(to_b->tag_value.s));
			break;
		case HDR_CONTENTLENGTH_T:
			hdr->body.s = tmp;
			tmp = parse_content_length(tmp, end, &integer);
			if(tmp == 0) {
				ERR("bad content_length header\n");
				goto error;
			}
			hdr->parsed = (void *)(long)integer;
			hdr->body.len = tmp - hdr->body.s;
			DBG("content_length=%d\n", (int)(long)hdr->parsed);
			break;
		case HDR_RETRY_AFTER_T:
			hdr->body.s = tmp;
			tmp = parse_retry_after(tmp, end, &uval, &err);
			if(err) {
				ERR("bad retry_after header\n");
				goto error;
			}
			hdr->parsed = (void *)(unsigned long)uval;
			hdr->body.len = tmp - hdr->body.s;
			DBG("retry_after=%d\n", (unsigned)(long)hdr->parsed);
			break;
		case HDR_IDENTITY_T:
		case HDR_DATE_T:
		case HDR_IDENTITY_INFO_T:
		case HDR_SUPPORTED_T:
		case HDR_REQUIRE_T:
		case HDR_CONTENTTYPE_T:
		case HDR_CALLID_T:
		case HDR_CONTACT_T:
		case HDR_ROUTE_T:
		case HDR_RECORDROUTE_T:
		case HDR_MAXFORWARDS_T:
		case HDR_AUTHORIZATION_T:
		case HDR_EXPIRES_T:
		case HDR_MIN_EXPIRES_T:
		case HDR_PROXYAUTH_T:
		case HDR_PROXYREQUIRE_T:
		case HDR_UNSUPPORTED_T:
		case HDR_ALLOW_T:
		case HDR_EVENT_T:
		case HDR_ACCEPT_T:
		case HDR_ACCEPTLANGUAGE_T:
		case HDR_ORGANIZATION_T:
		case HDR_PRIORITY_T:
		case HDR_SUBJECT_T:
		case HDR_USERAGENT_T:
		case HDR_SERVER_T:
		case HDR_CONTENTDISPOSITION_T:
		case HDR_DIVERSION_T:
		case HDR_HISTORYINFO_T:
		case HDR_RPID_T:
		case HDR_SIPIFMATCH_T:
		case HDR_REFER_TO_T:
		case HDR_SESSIONEXPIRES_T:
		case HDR_MIN_SE_T:
		case HDR_SUBSCRIPTION_STATE_T:
		case HDR_ACCEPTCONTACT_T:
		case HDR_ALLOWEVENTS_T:
		case HDR_CONTENTENCODING_T:
		case HDR_REFERREDBY_T:
		case HDR_REJECTCONTACT_T:
		case HDR_REQUESTDISPOSITION_T:
		case HDR_WWW_AUTHENTICATE_T:
		case HDR_PROXY_AUTHENTICATE_T:
		case HDR_PATH_T:
		case HDR_PRIVACY_T:
		case HDR_PAI_T:
		case HDR_PPI_T:
		case HDR_REASON_T:
		case HDR_CALLINFO_T:
		case HDR_OTHER_T:
			/* just skip over it */
			hdr->body.s = tmp;
			GET_HDR_NEXT(tmp, end, match);
			if(match == NULL) {
				ERR("no eol - bad body for <%.*s> (hdr type: %d) [%.*s]\n",
						hdr->name.len, hdr->name.s, hdr->type,
						((end - tmp) > 128) ? 128 : (int)(end - tmp), tmp);
				tmp = end;
				goto error;
			}
			hdr->body.len = tmp - hdr->body.s;
			break;
		default:
			BUG("unknown header type %d [%.*s]\n", hdr->type,
					((end - buf) > 128) ? 128 : (int)(end - buf), buf);
			goto error;
	}
	/* jku: if \r covered by current length, shrink it */
	trim_r(hdr->body);
	hdr->len = tmp - hdr->name.s;
	if(next)
		*next = tmp;
	return 0;

error:
	DBG("error exit\n");
	STATS_BAD_MSG_HDR();
	/* tmp is not the next header here (often NULL or mid-body) */
	if((buf == NULL) || (buf >= end)) {
		hdr->len = 0;
		if(next)
			*next = NULL;
		return E_UNSPEC;
	}
	tmp = buf;
	GET_HDR_NEXT(tmp, end, match);
	if(match == NULL) {
		hdr->len = 0;
		if(next)
			*next = NULL;
		return E_UNSPEC;
	}
	hdr->len = tmp - buf;
	if(next)
		*next = tmp;
	return E_UNSPEC;
}


/* parse the headers and adds them to msg->headers and msg->to, from etc.
 * It stops when all the headers requested in flags were parsed, on error
 * (bad header) or end of headers
 * WARNING: parse_headers was changed to use hdr_flags_t (the flags are now
 *          different from the header types). Don't call it with a header type
 *          (HDR_xxx_T), only with header flags (HDR_xxx_F)!*/
/* note: it continues where it previously stopped and goes ahead until
   end is encountered or desired HFs are found; if you call it twice
   for the same HF which is present only once, it will fail the second
   time; if you call it twice and the HF is found on second time too,
   it's not replaced in the well-known HF pointer but just added to
   header list; if you want to use a dumb convenience function which will
   give you the first occurrence of a header you are interested in,
   look at check_transaction_quadruple
*/
int parse_headers(
		struct sip_msg *const msg, const hdr_flags_t flags, const int next)
{
	struct hdr_field *hf;
	char *tmp;
	char *rest;
	char *end;
	hdr_flags_t orig_flag;
	int hdr_field_rc;

	end = msg->buf + msg->len;
	tmp = msg->unparsed;

	if(unlikely(next)) {
		orig_flag = msg->parsed_flag;
		msg->parsed_flag &= ~flags;
	} else {
		orig_flag = 0;
	}

#ifdef EXTRA_DEBUG
	DBG("flags=%llx\n", (unsigned long long)flags);
#endif
	/* eager: keep walking to EOH so later bad/duplicate headers are
	 * seen on this call; lazy and none: stop once the requested flags are set */
	while(tmp < end
			&& ((ksr_sip_parser_mode == KSR_SIP_PARSER_MODE_STRICT_EAGER)
							? (msg->eoh == NULL)
							: ((flags & msg->parsed_flag) != flags))) {
		prefetch_loc_r(tmp + 64, 1);
		hf = pkg_malloc(sizeof(struct hdr_field));
		if(unlikely(hf == 0)) {
			PKG_MEM_ERROR;
			ser_error = E_OUT_OF_MEM;
			goto error;
		}
		memset(hf, 0, sizeof(struct hdr_field));
		hf->type = HDR_ERROR_T;
		rest = NULL;
		if((hdr_field_rc = get_hdr_field(tmp, end, hf, &rest)) < 0) {
			LOG(cfg_get(core, core_cfg, sip_parser_log),
					"bad header field [%.*s]\n",
					(end - tmp > 100) ? 100 : (int)(end - tmp), tmp);

			if((KSR_SIP_PARSER_MODE_IS_STRICT(ksr_sip_parser_mode))
					|| (hdr_field_rc == E_OUT_OF_MEM)) {
				goto error;
			}

			if(rest == NULL) {
				LOG(cfg_get(core, core_cfg, sip_parser_log),
						"bad header field, no eol\n");
				goto error;
			}
			if(IS_SIP_MSG(msg) && !sip_crlf_span_valid(tmp, rest, end, 1)) {
				goto error;
			}

			LOG(cfg_get(core, core_cfg, sip_parser_log),
					"skipping bad %.*s header field, type %d recorded as "
					"flag\n",
					hf->name.len, ZSW(hf->name.s), hf->type);

			msg->errored_hdrs |=
					(hf->type == HDR_ERROR_T || hf->type == HDR_EOH_T)
							? HDR_OTHER_F
							: HDR_T2F(hf->type);
			clean_hdr_field(hf);
			pkg_free(hf);
			tmp = rest;
			continue;
		}
		if(IS_SIP_MSG(msg)) {
			if(hf->type == HDR_EOH_T) {
				if(tmp + 1 >= end || tmp[0] != '\r' || tmp[1] != '\n') {
					goto error;
				}
			} else if(!sip_crlf_span_valid(tmp, rest, end, 1)) {
				goto error;
			}
		}
		switch(hf->type) {
			case HDR_ERROR_T:
				goto error;
			case HDR_EOH_T:
				msg->eoh = tmp; /* or rest?*/
				msg->parsed_flag |= HDR_EOH_F;
				pkg_free(hf);
				goto skip;
			case HDR_ACCEPTCONTACT_T:
			case HDR_ALLOWEVENTS_T:
			case HDR_CONTENTENCODING_T:
			case HDR_REFERREDBY_T:
			case HDR_REJECTCONTACT_T:
			case HDR_REQUESTDISPOSITION_T:
			case HDR_WWW_AUTHENTICATE_T:
			case HDR_PROXY_AUTHENTICATE_T:
			case HDR_RETRY_AFTER_T:
			case HDR_OTHER_T: /* mark the type as found/parsed*/
				msg->parsed_flag |= HDR_T2F(hf->type);
				break;
			case HDR_CALLID_T:
				if(msg->callid == 0) {
					msg->callid = hf;
				} else if(KSR_SIP_PARSER_MODE_IS_STRICT(ksr_sip_parser_mode)) {
					if(IS_SIP(msg)) {
						LOG(cfg_get(core, core_cfg, sip_parser_log),
								"duplicate Call-ID header field [%.*s]\n",
								(end - tmp > 100) ? 100 : (int)(end - tmp),
								tmp);
						goto error;
					}
				}
				msg->parsed_flag |= HDR_CALLID_F;
				break;
			case HDR_SIPIFMATCH_T:
				if(msg->sipifmatch == 0)
					msg->sipifmatch = hf;
				msg->parsed_flag |= HDR_SIPIFMATCH_F;
				break;
			case HDR_TO_T:
				if(msg->to == 0) {
					msg->to = hf;
				} else if(KSR_SIP_PARSER_MODE_IS_STRICT(ksr_sip_parser_mode)) {
					if(IS_SIP(msg)) {
						LOG(cfg_get(core, core_cfg, sip_parser_log),
								"duplicate To header field [%.*s]\n",
								(end - tmp > 100) ? 100 : (int)(end - tmp),
								tmp);
						goto error;
					}
				}
				msg->parsed_flag |= HDR_TO_F;
				break;
			case HDR_CSEQ_T:
				if(msg->cseq == 0) {
					msg->cseq = hf;
				} else if(KSR_SIP_PARSER_MODE_IS_STRICT(ksr_sip_parser_mode)) {
					if(IS_SIP(msg)) {
						LOG(cfg_get(core, core_cfg, sip_parser_log),
								"duplicate CSeq header field [%.*s]\n",
								(end - tmp > 100) ? 100 : (int)(end - tmp),
								tmp);
						goto error;
					}
				}
				msg->parsed_flag |= HDR_CSEQ_F;
				break;
			case HDR_FROM_T:
				if(msg->from == 0) {
					msg->from = hf;
				} else if(KSR_SIP_PARSER_MODE_IS_STRICT(ksr_sip_parser_mode)) {
					if(IS_SIP(msg)) {
						LOG(cfg_get(core, core_cfg, sip_parser_log),
								"duplicate From header field [%.*s]\n",
								(end - tmp > 100) ? 100 : (int)(end - tmp),
								tmp);
						goto error;
					}
				}
				msg->parsed_flag |= HDR_FROM_F;
				break;
			case HDR_CONTACT_T:
				if(msg->contact == 0)
					msg->contact = hf;
				msg->parsed_flag |= HDR_CONTACT_F;
				break;
			case HDR_MAXFORWARDS_T:
				if(msg->maxforwards == 0) {
					msg->maxforwards = hf;
				} else {
					if(IS_SIP(msg)) {
						LOG(cfg_get(core, core_cfg, sip_parser_log),
								"duplicate Max-Forwards header field [%.*s]\n",
								(end - tmp > 100) ? 100 : (int)(end - tmp),
								tmp);
						goto error;
					}
				}
				msg->parsed_flag |= HDR_MAXFORWARDS_F;
				break;
			case HDR_ROUTE_T:
				if(msg->route == 0)
					msg->route = hf;
				msg->parsed_flag |= HDR_ROUTE_F;
				break;
			case HDR_RECORDROUTE_T:
				if(msg->record_route == 0)
					msg->record_route = hf;
				msg->parsed_flag |= HDR_RECORDROUTE_F;
				break;
			case HDR_CONTENTTYPE_T:
				if(msg->content_type == 0)
					msg->content_type = hf;
				msg->parsed_flag |= HDR_CONTENTTYPE_F;
				break;
			case HDR_CONTENTLENGTH_T:
				if(msg->content_length == 0) {
					msg->content_length = hf;
				} else if(KSR_SIP_PARSER_MODE_IS_STRICT(ksr_sip_parser_mode)) {
					if(IS_SIP(msg)) {
						LOG(cfg_get(core, core_cfg, sip_parser_log),
								"duplicate Content-Length header field "
								"[%.*s]\n",
								(end - tmp > 100) ? 100 : (int)(end - tmp),
								tmp);
						goto error;
					}
				}
				msg->parsed_flag |= HDR_CONTENTLENGTH_F;
				break;
			case HDR_AUTHORIZATION_T:
				if(msg->authorization == 0)
					msg->authorization = hf;
				msg->parsed_flag |= HDR_AUTHORIZATION_F;
				break;
			case HDR_EXPIRES_T:
				if(msg->expires == 0)
					msg->expires = hf;
				msg->parsed_flag |= HDR_EXPIRES_F;
				break;
			case HDR_MIN_EXPIRES_T:
				if(msg->min_expires == 0)
					msg->min_expires = hf;
				msg->parsed_flag |= HDR_MIN_EXPIRES_F;
				break;
			case HDR_PROXYAUTH_T:
				if(msg->proxy_auth == 0)
					msg->proxy_auth = hf;
				msg->parsed_flag |= HDR_PROXYAUTH_F;
				break;
			case HDR_PROXYREQUIRE_T:
				if(msg->proxy_require == 0)
					msg->proxy_require = hf;
				msg->parsed_flag |= HDR_PROXYREQUIRE_F;
				break;
			case HDR_SUPPORTED_T:
				if(msg->supported == 0)
					msg->supported = hf;
				msg->parsed_flag |= HDR_SUPPORTED_F;
				break;
			case HDR_REQUIRE_T:
				if(msg->require == 0)
					msg->require = hf;
				msg->parsed_flag |= HDR_REQUIRE_F;
				break;
			case HDR_UNSUPPORTED_T:
				if(msg->unsupported == 0)
					msg->unsupported = hf;
				msg->parsed_flag |= HDR_UNSUPPORTED_F;
				break;
			case HDR_ALLOW_T:
				if(msg->allow == 0)
					msg->allow = hf;
				msg->parsed_flag |= HDR_ALLOW_F;
				break;
			case HDR_EVENT_T:
				if(msg->event == 0)
					msg->event = hf;
				msg->parsed_flag |= HDR_EVENT_F;
				break;
			case HDR_ACCEPT_T:
				if(msg->accept == 0)
					msg->accept = hf;
				msg->parsed_flag |= HDR_ACCEPT_F;
				break;
			case HDR_ACCEPTLANGUAGE_T:
				if(msg->accept_language == 0)
					msg->accept_language = hf;
				msg->parsed_flag |= HDR_ACCEPTLANGUAGE_F;
				break;
			case HDR_ORGANIZATION_T:
				if(msg->organization == 0)
					msg->organization = hf;
				msg->parsed_flag |= HDR_ORGANIZATION_F;
				break;
			case HDR_PRIORITY_T:
				if(msg->priority == 0)
					msg->priority = hf;
				msg->parsed_flag |= HDR_PRIORITY_F;
				break;
			case HDR_SUBJECT_T:
				if(msg->subject == 0)
					msg->subject = hf;
				msg->parsed_flag |= HDR_SUBJECT_F;
				break;
			case HDR_USERAGENT_T:
				if(msg->user_agent == 0)
					msg->user_agent = hf;
				msg->parsed_flag |= HDR_USERAGENT_F;
				break;
			case HDR_SERVER_T:
				if(msg->server == 0)
					msg->server = hf;
				msg->parsed_flag |= HDR_SERVER_F;
				break;
			case HDR_CONTENTDISPOSITION_T:
				if(msg->content_disposition == 0)
					msg->content_disposition = hf;
				msg->parsed_flag |= HDR_CONTENTDISPOSITION_F;
				break;
			case HDR_DIVERSION_T:
				if(msg->diversion == 0)
					msg->diversion = hf;
				msg->parsed_flag |= HDR_DIVERSION_F;
				break;
			case HDR_HISTORYINFO_T:
				if(msg->history_info == 0)
					msg->history_info = hf;
				msg->parsed_flag |= HDR_HISTORYINFO_F;
				break;
			case HDR_RPID_T:
				if(msg->rpid == 0)
					msg->rpid = hf;
				msg->parsed_flag |= HDR_RPID_F;
				break;
			case HDR_REFER_TO_T:
				if(msg->refer_to == 0)
					msg->refer_to = hf;
				msg->parsed_flag |= HDR_REFER_TO_F;
				break;
			case HDR_SESSIONEXPIRES_T:
				if(msg->session_expires == 0)
					msg->session_expires = hf;
				msg->parsed_flag |= HDR_SESSIONEXPIRES_F;
				break;
			case HDR_MIN_SE_T:
				if(msg->min_se == 0)
					msg->min_se = hf;
				msg->parsed_flag |= HDR_MIN_SE_F;
				break;
			case HDR_SUBSCRIPTION_STATE_T:
				if(msg->subscription_state == 0)
					msg->subscription_state = hf;
				msg->parsed_flag |= HDR_SUBSCRIPTION_STATE_F;
				break;
			case HDR_VIA_T:
				msg->parsed_flag |= HDR_VIA_F;
				DBG("Via found, flags=%llx\n", (unsigned long long)flags);
				if(msg->via1 == 0) {
					DBG("this is the first via\n");
					msg->h_via1 = hf;
					msg->via1 = hf->parsed;
					if(msg->via1->next) {
						msg->via2 = msg->via1->next;
						msg->parsed_flag |= HDR_VIA2_F;
					}
				} else if(msg->via2 == 0) {
					msg->h_via2 = hf;
					msg->via2 = hf->parsed;
					msg->parsed_flag |= HDR_VIA2_F;
					DBG("this is the second via\n");
				}
				break;
			case HDR_DATE_T:
				if(msg->date == 0)
					msg->date = hf;
				msg->parsed_flag |= HDR_DATE_F;
				break;
			case HDR_IDENTITY_T:
				if(msg->identity == 0)
					msg->identity = hf;
				msg->parsed_flag |= HDR_IDENTITY_F;
				break;
			case HDR_IDENTITY_INFO_T:
				if(msg->identity_info == 0)
					msg->identity_info = hf;
				msg->parsed_flag |= HDR_IDENTITY_INFO_F;
				break;
			case HDR_PATH_T:
				if(msg->path == 0)
					msg->path = hf;
				msg->parsed_flag |= HDR_PATH_F;
				break;
			case HDR_PRIVACY_T:
				if(msg->privacy == 0)
					msg->privacy = hf;
				msg->parsed_flag |= HDR_PRIVACY_F;
				break;
			case HDR_PAI_T:
				if(msg->pai == 0)
					msg->pai = hf;
				msg->parsed_flag |= HDR_PAI_F;
				break;
			case HDR_PPI_T:
				if(msg->ppi == 0)
					msg->ppi = hf;
				msg->parsed_flag |= HDR_PPI_F;
				break;
			case HDR_REASON_T:
				msg->parsed_flag |= HDR_REASON_F;
				break;
			case HDR_CALLINFO_T:
				msg->parsed_flag |= HDR_CALLINFO_F;
				break;
			default:
				BUG("unknown header type %d\n", hf->type);
				goto error;
		}
		/* add the header to the list*/
		if(msg->last_header == 0) {
			msg->headers = hf;
			msg->last_header = hf;
		} else {
			msg->last_header->next = hf;
			msg->last_header = hf;
		}
#ifdef EXTRA_DEBUG
		DBG("header field type %d, name=<%.*s>, body=<%.*s>\n", hf->type,
				hf->name.len, ZSW(hf->name.s), hf->body.len, ZSW(hf->body.s));
#endif
		tmp = rest;
	}

skip:
	msg->unparsed = tmp;
	if(KSR_SIP_PARSER_MODE_IS_STRICT(ksr_sip_parser_mode)) {
		if(msg->headers == NULL) {
			/* nothing parsed - invalid input sip message */
			goto error1;
		}
	}
	/* restore original flags */
	msg->parsed_flag |= orig_flag;
	return 0;

error:
	if(hf) {
		clean_hdr_field(hf);
		pkg_free(hf);
	}

error1:
	ser_error = E_BAD_REQ;
	/* restore original flags */
	msg->parsed_flag |= orig_flag;
	return -1;
}


/* returns 0 if ok, -1 for errors */
int parse_msg(
		char *const buf, const unsigned int len, struct sip_msg *const msg)
{

	char *tmp;
	char *rest;
	struct msg_start *fl;
	char *prefix;
	int offset;
	hdr_flags_t flags;

	/* eat crlf & whitespaces from the beginning */
	for(tmp = buf; (tmp - buf < len)
				   && (*tmp == '\n' || *tmp == '\r' || *tmp == '\0'
						   || *tmp == '\t' || *tmp == ' ');
			tmp++)
		;
	offset = tmp - buf;
	fl = &(msg->first_line);
	rest = parse_first_line(tmp, len - offset, fl);
	if(fl->flags & FLINE_FLAG_PROTO_SIP) {
		for(prefix = buf; prefix < tmp; prefix++) {
			if(!sip_crlf_next_valid((prefix > buf) ? prefix[-1] : 0, *prefix)) {
				goto error;
			}
		}
		if((tmp > buf && tmp[-1] == '\r')
				|| !sip_crlf_span_valid(tmp, rest, buf + len, 0)) {
			goto error;
		}
	}
	offset += rest - tmp;
	tmp = rest;
	switch(fl->type) {
		case SIP_INVALID:
			DBG("invalid message\n");
			goto error;
			break;
		case SIP_REQUEST:
			DBG("SIP Request:\n");
			DBG(" method:  <%.*s>\n", fl->u.request.method.len,
					ZSW(fl->u.request.method.s));
			DBG(" uri:     <%.*s>\n", fl->u.request.uri.len,
					ZSW(fl->u.request.uri.s));
			DBG(" version: <%.*s>\n", fl->u.request.version.len,
					ZSW(fl->u.request.version.s));
			flags = HDR_VIA_F;
			break;
		case SIP_REPLY:
			DBG("SIP Reply  (status):\n");
			DBG(" version: <%.*s>\n", fl->u.reply.version.len,
					ZSW(fl->u.reply.version.s));
			DBG(" status:  <%.*s>\n", fl->u.reply.status.len,
					ZSW(fl->u.reply.status.s));
			DBG(" reason:  <%.*s>\n", fl->u.reply.reason.len,
					ZSW(fl->u.reply.reason.s));
			/* flags=HDR_VIA | HDR_VIA2; */
			/* we don't try to parse VIA2 for local messages; -Jiri */
			flags = HDR_VIA_F;
			break;
		default:
			DBG("unknown type %d\n", fl->type);
			goto error;
	}
	msg->unparsed = tmp;
	/*find first Via: */
	if(parse_headers(msg, flags, 0) == -1) {
		goto error;
	}
	/* SIP framing must be checked through the empty CRLF before routing */
	if(IS_SIP_MSG(msg)
			&& (parse_headers(msg, HDR_EOH_F, 0) == -1 || msg->eoh == NULL
					|| msg->eoh + 1 >= buf + len || msg->eoh[0] != '\r'
					|| msg->eoh[1] != '\n')) {
		goto error;
	}

#ifdef EXTRA_DEBUG
	/* dump parsed data */
	if(msg->via1) {
		DBG("first via: <%.*s/%.*s/%.*s> <%.*s:%.*s(%d)>", msg->via1->name.len,
				ZSW(msg->via1->name.s), msg->via1->version.len,
				ZSW(msg->via1->version.s), msg->via1->transport.len,
				ZSW(msg->via1->transport.s), msg->via1->host.len,
				ZSW(msg->via1->host.s), msg->via1->port_str.len,
				ZSW(msg->via1->port_str.s), msg->via1->port);
		if(msg->via1->params.s)
			DBG(";<%.*s>", msg->via1->params.len, ZSW(msg->via1->params.s));
		if(msg->via1->comment.s)
			DBG(" <%.*s>", msg->via1->comment.len, ZSW(msg->via1->comment.s));
		DBG("\n");
	}
	if(msg->via2) {
		DBG("second via: <%.*s/%.*s/%.*s> <%.*s:%.*s(%d)>", msg->via2->name.len,
				ZSW(msg->via2->name.s), msg->via2->version.len,
				ZSW(msg->via2->version.s), msg->via2->transport.len,
				ZSW(msg->via2->transport.s), msg->via2->host.len,
				ZSW(msg->via2->host.s), msg->via2->port_str.len,
				ZSW(msg->via2->port_str.s), msg->via2->port);
		if(msg->via2->params.s)
			DBG(";<%.*s>", msg->via2->params.len, ZSW(msg->via2->params.s));
		if(msg->via2->comment.s)
			DBG(" <%.*s>", msg->via2->comment.len, ZSW(msg->via2->comment.s));
		DBG("\n");
	}
#endif


#ifdef EXTRA_DEBUG
	DBG("exiting parse_msg\n");
#endif

	return 0;

error:
	/* more debugging, msg->orig is/should be null terminated*/
	LOG(cfg_get(core, core_cfg, sip_parser_log),
			"ERROR: parse_msg: message=<%.*s>\n", (int)msg->len,
			ZSW(ksr_buf_oneline(msg->buf, (int)msg->len)));
	return -1;
}


/*only the content*/
void free_sip_msg(struct sip_msg *const msg)
{
	reset_new_uri(msg);
	reset_dst_uri(msg);
	reset_path_vector(msg);
	reset_instance(msg);
	reset_ruid(msg);
	reset_ua(msg);
	if(msg->headers)
		free_hdr_field_lst(msg->headers);
	if(msg->body && msg->body->free)
		msg->body->free(&msg->body);
	if(msg->add_rm)
		free_lump_list(msg->add_rm);
	if(msg->body_lumps)
		free_lump_list(msg->body_lumps);
	if(msg->reply_lump)
		free_reply_lump_list(msg->reply_lump);
	msg_ldata_reset(msg);
	/* no free of msg->buf -- a pointer to a static buffer */
}

/**
 * reset new uri value
 */
void reset_new_uri(struct sip_msg *const msg)
{
	if(msg->new_uri.s != 0) {
		pkg_free(msg->new_uri.s);
	}
	msg->new_uri.s = 0;
	msg->new_uri.len = 0;
	msg->parsed_uri_ok = 0;
}


/*
 * Make a private copy of the string and assign it to dst_uri
 */
int set_dst_uri(struct sip_msg *const msg, const str *const uri)
{
	char *ptr;

	if(unlikely(!msg || !uri)) {
		ERR("Invalid parameter value\n");
		return -1;
	}

	if(unlikely(uri->len == 0)) {
		reset_dst_uri(msg);
	} else if(msg->dst_uri.s && (msg->dst_uri.len >= uri->len)) {
		memcpy(msg->dst_uri.s, uri->s, uri->len);
		msg->dst_uri.len = uri->len;
	} else {
		ptr = (char *)pkg_malloc(uri->len + 1);
		if(!ptr) {
			PKG_MEM_ERROR;
			return -1;
		}

		memcpy(ptr, uri->s, uri->len);
		if(msg->dst_uri.s)
			pkg_free(msg->dst_uri.s);
		msg->dst_uri.s = ptr;
		msg->dst_uri.len = uri->len;
		msg->dst_uri.s[msg->dst_uri.len] = '\0';
	}
	return 0;
}


void reset_dst_uri(struct sip_msg *const msg)
{
	if(msg->dst_uri.s != 0) {
		pkg_free(msg->dst_uri.s);
	}
	msg->dst_uri.s = 0;
	msg->dst_uri.len = 0;
}

int set_path_vector(struct sip_msg *msg, str *path)
{
	char *ptr;

	if(unlikely(!msg || !path)) {
		ERR("invalid parameter value\n");
		return -1;
	}

	if(unlikely(path->len == 0)) {
		reset_path_vector(msg);
	} else if(msg->path_vec.s && (msg->path_vec.len >= path->len)) {
		memcpy(msg->path_vec.s, path->s, path->len);
		msg->path_vec.len = path->len;
	} else {
		ptr = (char *)pkg_malloc(path->len);
		if(!ptr) {
			PKG_MEM_ERROR;
			return -1;
		}

		memcpy(ptr, path->s, path->len);
		if(msg->path_vec.s)
			pkg_free(msg->path_vec.s);
		msg->path_vec.s = ptr;
		msg->path_vec.len = path->len;
	}
	return 0;
}


void reset_path_vector(struct sip_msg *const msg)
{
	if(!shm_address_in(msg->path_vec.s)) {
		if(msg->path_vec.s)
			pkg_free(msg->path_vec.s);
		msg->path_vec.s = 0;
		msg->path_vec.len = 0;
	} else {
		LM_WARN("Found path_vec that is not in pkg mem!\n");
	}
}


int set_instance(struct sip_msg *msg, str *instance)
{
	char *ptr;

	if(unlikely(!msg || !instance)) {
		ERR("invalid instance parameter value\n");
		return -1;
	}

	if(unlikely(instance->len == 0)) {
		reset_instance(msg);
	} else if(msg->instance.s && (msg->instance.len >= instance->len)) {
		memcpy(msg->instance.s, instance->s, instance->len);
		msg->instance.len = instance->len;
	} else {
		ptr = (char *)pkg_malloc(instance->len);
		if(!ptr) {
			PKG_MEM_ERROR;
			return -1;
		}
		memcpy(ptr, instance->s, instance->len);
		if(msg->instance.s)
			pkg_free(msg->instance.s);
		msg->instance.s = ptr;
		msg->instance.len = instance->len;
	}
	return 0;
}


void reset_instance(struct sip_msg *const msg)
{
	if(msg->instance.s != 0) {
		pkg_free(msg->instance.s);
	}
	msg->instance.s = 0;
	msg->instance.len = 0;
}


int set_ruid(struct sip_msg *msg, str *ruid)
{
	char *ptr;

	if(unlikely(!msg || !ruid)) {
		ERR("invalid ruid parameter value\n");
		return -1;
	}

	if(unlikely(ruid->len == 0)) {
		reset_ruid(msg);
	} else if(msg->ruid.s && (msg->ruid.len >= ruid->len)) {
		memcpy(msg->ruid.s, ruid->s, ruid->len);
		msg->ruid.len = ruid->len;
	} else {
		ptr = (char *)pkg_malloc(ruid->len);
		if(!ptr) {
			PKG_MEM_ERROR;
			return -1;
		}
		memcpy(ptr, ruid->s, ruid->len);
		if(msg->ruid.s)
			pkg_free(msg->ruid.s);
		msg->ruid.s = ptr;
		msg->ruid.len = ruid->len;
	}
	return 0;
}


void reset_ruid(struct sip_msg *const msg)
{
	if(msg->ruid.s != 0) {
		pkg_free(msg->ruid.s);
	}
	msg->ruid.s = 0;
	msg->ruid.len = 0;
}


int set_ua(struct sip_msg *msg, str *location_ua)
{
	char *ptr;

	if(unlikely(!msg || !location_ua)) {
		ERR("invalid location_ua parameter value\n");
		return -1;
	}

	if(unlikely(location_ua->len == 0)) {
		reset_ua(msg);
	} else if(msg->location_ua.s
			  && (msg->location_ua.len >= location_ua->len)) {
		memcpy(msg->location_ua.s, location_ua->s, location_ua->len);
		msg->location_ua.len = location_ua->len;
	} else {
		ptr = (char *)pkg_malloc(location_ua->len);
		if(!ptr) {
			PKG_MEM_ERROR;
			return -1;
		}
		memcpy(ptr, location_ua->s, location_ua->len);
		if(msg->location_ua.s)
			pkg_free(msg->location_ua.s);
		msg->location_ua.s = ptr;
		msg->location_ua.len = location_ua->len;
	}
	return 0;
}


void reset_ua(struct sip_msg *const msg)
{
	if(msg->location_ua.s != 0) {
		pkg_free(msg->location_ua.s);
	}
	msg->location_ua.s = 0;
	msg->location_ua.len = 0;
}

/**
 * reset content of msg->ldv (msg_ldata_t structure)
 */
void msg_ldata_reset(sip_msg_t *msg)
{
	if(msg == NULL)
		return;
	memset(&msg->ldv, 0, sizeof(msg_ldata_t));
}


hdr_field_t *get_hdr(const sip_msg_t *const msg, const enum _hdr_types_t ht)
{
	hdr_field_t *hdr;

	if(ht == HDR_ERROR_T || ht == HDR_EOH_T) {
		return NULL;
	}
	if(msg->parsed_flag & HDR_T2F(ht)) {
		for(hdr = msg->headers; hdr; hdr = hdr->next) {
			if(hdr->type == ht)
				return hdr;
		}
	}
	return NULL;
}


hdr_field_t *next_sibling_hdr(const hdr_field_t *const hf)
{
	hdr_field_t *hdr;

	for(hdr = hf->next; hdr; hdr = hdr->next) {
		if(hdr->type == hf->type)
			return hdr;
	}
	return NULL;
}

hdr_field_t *get_hdr_by_name(
		const sip_msg_t *const msg, const char *const name, const int name_len)
{
	hdr_field_t *hdr;

	for(hdr = msg->headers; hdr; hdr = hdr->next) {
		if(hdr->name.len == name_len && *hdr->name.s == *name
				&& strncasecmp(hdr->name.s, name, name_len) == 0)
			return hdr;
	}
	return NULL;
}

/** not used yet */
hdr_field_t *next_sibling_hdr_by_name(const hdr_field_t *const hf)
{
	hdr_field_t *hdr;

	for(hdr = hf->next; hdr; hdr = hdr->next) {
		if(hdr->name.len == hf->name.len && *hdr->name.s == *hf->name.s
				&& strncasecmp(hdr->name.s, hf->name.s, hf->name.len) == 0)
			return hdr;
	}
	return NULL;
}

/**
 * set msg context id
 * - return: -1 on error; 0 - on set
 */
int msg_ctx_id_set(const sip_msg_t *const msg, msg_ctx_id_t *const mid)
{
	if(msg == NULL || mid == NULL)
		return -1;
	mid->msgid = msg->id;
	mid->pid = msg->pid;
	return 0;
}

/**
 * check msg context id
 * - return: -1 on error; 0 - on no match; 1 - on match
 */
int msg_ctx_id_match(const sip_msg_t *const msg, const msg_ctx_id_t *const mid)
{
	if(msg == NULL || mid == NULL)
		return -1;
	if(msg->id != mid->msgid || msg->pid != mid->pid)
		return 0;
	return 1;
}

/**
 * set msg time value
 */
int msg_set_time(sip_msg_t *const msg)
{
	if(unlikely(msg == NULL))
		return -2;
	if(msg->tval.tv_sec != 0)
		return 0;
	return gettimeofday(&msg->tval, NULL);
}

/**
 * replace \r\n with . and space
 */
char *ksr_buf_oneline(char *inbuf, int inlen)
{
	static char outbuf[BUF_SIZE + 1];
	int outlen;
	int i = 0;

	if(cfg_get(core, core_cfg, sip_parser_log_oneline) == 0) {
		return inbuf;
	}

	if(inbuf == NULL) {
		outbuf[0] = '\0';
		return outbuf;
	}

	outlen = (inlen < BUF_SIZE) ? inlen : BUF_SIZE - 1;
	memcpy(outbuf, inbuf, outlen);
	outbuf[outlen] = '\0';

	for(i = 0; i < outlen; i++) {
		if(outbuf[i] == '\r') {
			outbuf[i] = '.';
		} else if(outbuf[i] == '\n') {
			outbuf[i] = ' ';
		}
	}

	return outbuf;
}

/**
 * get source ip, port and protocol in SIP URI format
 * - tmode - 0: short format (transport=udp is not added, being default)
 */
int get_src_uri(sip_msg_t *m, int tmode, str *uri)
{
	static char buf[MAX_URI_SIZE];
	char *p;
	str ip, port;
	int len;
	str proto;

	if(!uri || !m) {
		ERR("invalid parameter value\n");
		return -1;
	}

	if(tmode == 0) {
		switch(m->rcv.proto) {
			case PROTO_NONE:
			case PROTO_UDP:
				proto.s =
						0; /* Do not add transport parameter, UDP is default */
				proto.len = 0;
				break;
			default:
				if(get_valid_proto_string(m->rcv.proto, 1, 0, &proto) < 0) {
					ERR("unknown transport protocol\n");
					return -1;
				}
		}
	} else {
		if(get_valid_proto_string(m->rcv.proto, 1, 0, &proto) < 0) {
			ERR("unknown transport protocol\n");
			return -1;
		}
	}

	ip.s = ip_addr2a(&m->rcv.src_ip);
	ip.len = strlen(ip.s);

	port.s = int2str(m->rcv.src_port, &port.len);

	len = 4 + ip.len + 2 * (m->rcv.src_ip.af == AF_INET6) + 1 + port.len;
	if(proto.s) {
		len += TRANSPORT_PARAM_LEN;
		len += proto.len;
	}

	if(len > MAX_URI_SIZE) {
		ERR("buffer too small\n");
		return -1;
	}

	p = buf;
	memcpy(p, "sip:", 4);
	p += 4;

	if(m->rcv.src_ip.af == AF_INET6)
		*p++ = '[';
	memcpy(p, ip.s, ip.len);
	p += ip.len;
	if(m->rcv.src_ip.af == AF_INET6)
		*p++ = ']';

	*p++ = ':';

	memcpy(p, port.s, port.len);
	p += port.len;

	if(proto.s) {
		memcpy(p, TRANSPORT_PARAM, TRANSPORT_PARAM_LEN);
		p += TRANSPORT_PARAM_LEN;

		memcpy(p, proto.s, proto.len);
		p += proto.len;
	}

	uri->s = buf;
	uri->len = len;

	return 0;
}

/**
 * get source proto:ip:port (socket address format)
 */
int get_src_address_socket(sip_msg_t *m, str *ssock)
{
	static char buf[MAX_URI_SIZE];
	char *p;
	str ip, port;
	int len;
	str proto;

	if(!ssock || !m) {
		ERR("invalid parameter value\n");
		return -1;
	}

	if(get_valid_proto_string(m->rcv.proto, 1, 0, &proto) < 0) {
		ERR("unknown transport protocol\n");
		return -1;
	}

	ip.s = ip_addr2a(&m->rcv.src_ip);
	ip.len = strlen(ip.s);

	port.s = int2str(m->rcv.src_port, &port.len);

	len = proto.len + 1 + ip.len + 2 * (m->rcv.src_ip.af == AF_INET6) + 1
		  + port.len;

	if(len + 1 >= MAX_URI_SIZE) {
		ERR("buffer too small\n");
		return -1;
	}

	p = buf;

	memcpy(p, proto.s, proto.len);
	p += proto.len;

	*p++ = ':';

	if(m->rcv.src_ip.af == AF_INET6)
		*p++ = '[';
	memcpy(p, ip.s, ip.len);
	p += ip.len;
	if(m->rcv.src_ip.af == AF_INET6)
		*p++ = ']';

	*p++ = ':';

	memcpy(p, port.s, port.len);
	p += port.len;
	*p = '\0';

	ssock->s = buf;
	ssock->len = len;

	return 0;
}

/**
 * get received-on-socket ip, port and protocol in SIP URI format
 * - tmode - 0: short format (transport=udp is not added, being default)
 * - atype - 0: listen address; 1: advertised address
 */
int get_rcv_socket_uri(sip_msg_t *m, int tmode, str *uri, int atype)
{
	static char buf[MAX_URI_SIZE];
	char *p;
	str ip, port;
	int len;
	int af;
	str proto = STR_NULL;

	if(!uri || !m || !m->rcv.bind_address) {
		ERR("invalid parameter value\n");
		return -1;
	}

	if((tmode == 0)
			&& (m->rcv.proto == PROTO_NONE || m->rcv.proto == PROTO_UDP)) {
		/* do not add transport parameter, UDP is default */
		proto.s = NULL;
		proto.len = 0;
	} else {
		if(atype == 0 || m->rcv.bind_address->useinfo.address_str.len <= 0
				|| m->rcv.bind_address->useinfo.proto == PROTO_NONE) {
			if(get_valid_proto_string(m->rcv.proto, 1, 0, &proto) < 0) {
				ERR("unknown transport protocol\n");
				return -1;
			}
		} else {
			if(get_valid_proto_string(
					   m->rcv.bind_address->useinfo.proto, 1, 0, &proto)
					< 0) {
				ERR("unknown transport protocol\n");
				return -1;
			}
		}
	}

	if(atype == 0 || m->rcv.bind_address->useinfo.address_str.len <= 0) {
		ip.s = m->rcv.bind_address->address_str.s;
		ip.len = m->rcv.bind_address->address_str.len;
	} else {
		ip.s = m->rcv.bind_address->useinfo.address_str.s;
		ip.len = m->rcv.bind_address->useinfo.address_str.len;
	}

	if(atype == 0 || m->rcv.bind_address->useinfo.port_no_str.len <= 0) {
		port.s = m->rcv.bind_address->port_no_str.s;
		port.len = m->rcv.bind_address->port_no_str.len;
	} else {
		port.s = m->rcv.bind_address->useinfo.port_no_str.s;
		port.len = m->rcv.bind_address->useinfo.port_no_str.len;
	}
	if(atype == 1 && m->rcv.bind_address->useinfo.address_str.len > 0) {
		af = m->rcv.bind_address->useinfo.af;
	} else {
		af = m->rcv.src_ip.af;
	}

	len = 4 + ip.len + 2 * (af == AF_INET6) + 1 + port.len;
	if(proto.s) {
		len += TRANSPORT_PARAM_LEN;
		len += proto.len;
	}

	if(len > MAX_URI_SIZE) {
		ERR("buffer too small\n");
		return -1;
	}

	p = buf;
	memcpy(p, "sip:", 4);
	p += 4;

	if(af == AF_INET6)
		*p++ = '[';
	memcpy(p, ip.s, ip.len);
	p += ip.len;
	if(af == AF_INET6)
		*p++ = ']';

	*p++ = ':';

	memcpy(p, port.s, port.len);
	p += port.len;

	if(proto.s) {
		memcpy(p, TRANSPORT_PARAM, TRANSPORT_PARAM_LEN);
		p += TRANSPORT_PARAM_LEN;

		memcpy(p, proto.s, proto.len);
		p += proto.len;
	}

	uri->s = buf;
	uri->len = len;

	return 0;
}


/*! \brief returns a pointer to the beginning of the msg's body
 */
char *get_body(sip_msg_t *const msg)
{
	int offset;
	unsigned int len;

	if(parse_headers(msg, HDR_EOH_F, 0) == -1) {
		LM_ERR("failed to parse to end of headers\n");
		return 0;
	}

	if(msg->unparsed) {
		len = (unsigned int)(msg->unparsed - msg->buf);
	} else {
		LM_ERR("unparsed hook for end of headers is not set\n");
		return 0;
	}

	if((len + 2 <= msg->len) && (strncmp(CRLF, msg->unparsed, CRLF_LEN) == 0)) {
		offset = CRLF_LEN;
	} else if(!IS_SIP_MSG(msg) && (len + 1 <= msg->len)
			  && (*(msg->unparsed) == '\n' || *(msg->unparsed) == '\r')) {
		offset = 1;
	} else {
		LM_ERR("failed to locate end of headers (%p %p - %d %d [%.*s])\n",
				msg->buf, msg->unparsed, msg->len, len,
				(len < msg->len) ? (msg->len - len) : 0,
				(len < msg->len) ? msg->unparsed : "");
		return 0;
	}

	return msg->unparsed + offset;
}

/*! \brief sets body to the msg's body, bounded by the received data
 * - body->len is the Content-Length value, or the size of the rest
 *   of the message when there is no Content-Length header
 * - returns 0 on success, -1 on error (end of headers not found or
 *   Content-Length larger than the received body), with body->s set
 *   to NULL and body->len to 0
 */
int get_body_str(sip_msg_t *const msg, str *const body)
{
	long clen;
	int rlen;

	body->s = get_body(msg);
	body->len = 0;
	if(body->s == NULL) {
		return -1;
	}
	rlen = (int)(msg->buf + msg->len - body->s);
	if(msg->content_length == NULL) {
		body->len = rlen;
		return 0;
	}
	clen = get_content_length(msg);
	if(clen > rlen) {
		LM_ERR("content-length exceeds packet-length by %ld\n", clen - rlen);
		body->s = NULL;
		return -1;
	}
	body->len = (int)clen;
	return 0;
}

/*! \brief make sure all HFs needed for transaction identification have been
 * parsed; return 0 if those HFs can't be found
*/
int check_transaction_quadruple(sip_msg_t *const msg)
{
	if(parse_headers(msg, HDR_FROM_F | HDR_TO_F | HDR_CALLID_F | HDR_CSEQ_F, 0)
					!= -1
			&& msg->from && msg->to && msg->callid && msg->cseq) {
		return 1;
	} else {
		ser_error = E_BAD_TUPEL;
		return 0;
	}
}
