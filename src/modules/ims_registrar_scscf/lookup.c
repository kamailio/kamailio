/*
 * $Id$
 *
 * Lookup contacts in usrloc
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
 * History:
 * ---------
 * 2003-03-12 added support for zombie state (nils)
 */
/*!
 * \file
 * \brief SIP registrar module - lookup contacts in usrloc
 * \ingroup registrar
 */


#include <string.h>
#include "../../core/ut.h"
#include "../../core/dset.h"
#include "../../core/str.h"
#include "../../core/config.h"
#include "../../core/action.h"
#include "../../core/parser/parse_rr.h"
#include "../ims_usrloc_scscf/usrloc.h"
#include "../../lib/ims/ims_getters.h"
#include "common.h"
#include "regtime.h"
#include "ims_registrar_scscf_mod.h"
#include "lookup.h"
#include "config.h"
#include "save.h"
#include "pvt_message.h"
#include "gruu.h"

#define allowed_method(_msg, _c) \
	(!method_filtering || ((_msg)->REQ_METHOD) & ((_c)->methods))

/*! \brief the binding a GRUU in the Request-URI targets */
typedef struct gruu_target
{
	int type;		  /*!< GRUU_NONE, GRUU_PUBLIC or GRUU_TEMPORARY */
	str instance;	  /*!< the instance ID of a public GRUU */
	gruu_temp_t temp; /*!< the decoded temporary GRUU */
} gruu_target_t;

/*! \brief
 * Find out if the parsed Request-URI is a GRUU (RFC 5627) and which public
 * identity it belongs to.
 * \return 0 on success, -1 if the Request-URI is a temporary GRUU that is
 * not valid
 */
static int gruu_target_init(struct sip_msg *_m, gruu_target_t *gt)
{
	memset(gt, 0, sizeof(*gt));
	if(!reg_gruu_enabled)
		return 0;

	gt->type = gruu_uri_type(&_m->parsed_uri);
	switch(gt->type) {
		case GRUU_PUBLIC:
			gt->instance = _m->parsed_uri.gr_val;
			LM_DBG("public GRUU for instance [%.*s]\n", gt->instance.len,
					gt->instance.s);
			break;
		case GRUU_TEMPORARY:
			if(gruu_temp_decode(&_m->parsed_uri.user, &gt->temp) < 0) {
				LM_DBG("[%.*s] is not a valid temporary GRUU\n",
						_m->parsed_uri.user.len, _m->parsed_uri.user.s);
				return -1;
			}
			LM_DBG("temporary GRUU of [%.*s]\n", gt->temp.impu.len,
					gt->temp.impu.s);
			break;
	}
	return 0;
}

/*! \brief 1 if contact c is a binding the GRUU target allows */
static int gruu_target_match(gruu_target_t *gt, ucontact_t *c)
{
	str instance;

	switch(gt->type) {
		case GRUU_PUBLIC:
			return gruu_public_match(&gt->instance, c);
		case GRUU_TEMPORARY:
			if(gruu_contact_instance(c, &instance) < 0)
				return 0;
			return gruu_temp_match(&gt->temp, &instance, c);
	}
	return 1;
}

/*! \brief
 * Lookup contact in the database and rewrite Request-URI
 * \return:  1 : found
 *          -1 : not found
 *          -2 : found but method not allowed
 *          -3 : error
 */
int lookup(struct sip_msg *_m, udomain_t *_d, char *ue_type_c)
{
	impurecord_t *r;
	str aor, tmp_aor;
	ucontact_t *ptr = 0;
	int res;
	int ret;
	str path_dst;
	flag_t old_bflags;
	int ue_type; /*0=any, 1=3gpp, 2=sip */
	impu_contact_t *impucontact;
	gruu_target_t gt;

	if(!_m) {
		LM_ERR("NULL message!!!\n");
		return -1;
	}

	switch(ue_type_c[0]) {
		case '3':
			LM_DBG("looking for 3gpp terminals\n");
			ue_type = 1;
			break;
		case 's':
		case 'S':
			LM_DBG("looking for sip terminals\n");
			ue_type = 2;
			break;
		default:
			LM_DBG("looking for any type of terminal\n");
			ue_type = 0;
	}

	if(parse_sip_msg_uri(_m) < 0) {
		LM_ERR("Error while parsing the Request-URI\n");
		return -1;
	}

	if(_m->new_uri.s) {
		tmp_aor = _m->new_uri;
	} else {
		tmp_aor = _m->first_line.u.request.uri;
	}

	/* a GRUU targets the bindings of one instance (RFC 5627, section 6) */
	if(gruu_target_init(_m, &gt) < 0)
		return -1;

	if(gt.type == GRUU_TEMPORARY) {
		/* the public identity is carried in the temporary GRUU */
		aor.s = pkg_malloc(gt.temp.impu.len);
		if(aor.s == NULL) {
			LM_ERR("memory allocation failure\n");
			return -1;
		}
		memcpy(aor.s, gt.temp.impu.s, gt.temp.impu.len);
		aor.len = gt.temp.impu.len;
	} else if(gt.type == GRUU_PUBLIC) {
		/* keep URI params (e.g. ;user=phone) so tel-alias IMPUs resolve */
		aor.s = pkg_malloc(GRUU_URI_MAX);
		if(aor.s == NULL) {
			LM_ERR("memory allocation failure\n");
			return -1;
		}
		if(gruu_public_impu(
				   &_m->parsed_uri, &tmp_aor, aor.s, GRUU_URI_MAX, &aor)
				< 0) {
			pkg_free(aor.s);
			return -1;
		}
	} else {
		/* allow space for the eventually added @ character */
		aor.s = pkg_malloc(tmp_aor.len + 1);
		if(aor.s == NULL) {
			LM_ERR("memory allocation failure\n");
			return -1;
		}

		// build aor
		// add 'sip:' or 'tel:'
		memcpy(aor.s, tmp_aor.s, 4);
		aor.len = 4;
		// add user part
		memcpy(aor.s + aor.len, _m->parsed_uri.user.s, _m->parsed_uri.user.len);
		aor.len += _m->parsed_uri.user.len;
		// add '@' - but only if there is a host part, else we make bad URIs like tel:+123@
		if(_m->parsed_uri.host.len > 0)
			aor.s[aor.len++] = '@';
		// add host part
		memcpy(aor.s + aor.len, _m->parsed_uri.host.s, _m->parsed_uri.host.len);
		aor.len += _m->parsed_uri.host.len;
	}

	LM_DBG("Looking for <%.*s>\n", aor.len, aor.s);

	get_act_time();

	ul.lock_udomain(_d, &aor);
	res = ul.get_impurecord(_d, &aor, &r);
	if(res != 0 && gt.type == GRUU_PUBLIC) {
		/* fall back to scheme:user@host if the IMPU is stored without params */
		str bare;
		char bare_buf[GRUU_URI_MAX];

		bare.s = bare_buf;
		bare.len = snprintf(bare_buf, sizeof(bare_buf), "%s:%.*s@%.*s",
				(_m->parsed_uri.type == SIPS_URI_T) ? "sips" : "sip",
				_m->parsed_uri.user.len, _m->parsed_uri.user.s,
				_m->parsed_uri.host.len, _m->parsed_uri.host.s);
		if(bare.len > 0 && bare.len < (int)sizeof(bare_buf)
				&& (bare.len != aor.len
						|| memcmp(bare.s, aor.s, (size_t)bare.len) != 0)) {
			ul.unlock_udomain(_d, &aor);
			ul.lock_udomain(_d, &bare);
			res = ul.get_impurecord(_d, &bare, &r);
			if(res == 0) {
				pkg_free(aor.s);
				aor.s = pkg_malloc(bare.len);
				if(aor.s == NULL) {
					ul.unlock_udomain(_d, &bare);
					LM_ERR("memory allocation failure\n");
					return -1;
				}
				memcpy(aor.s, bare.s, bare.len);
				aor.len = bare.len;
			} else {
				ul.unlock_udomain(_d, &bare);
				pkg_free(aor.s);
				LM_DBG("'%.*s' Not found in usrloc\n", bare.len, ZSW(bare.s));
				return -1;
			}
		}
	}
	if(res != 0) {
		LM_DBG("'%.*s' Not found in usrloc\n", aor.len, ZSW(aor.s));
		ul.unlock_udomain(_d, &aor);
		pkg_free(aor.s);
		return -1;
	}
	ret = -1;

	impucontact = r->linked_contacts.head;
	while(impucontact && (ptr = impucontact->contact)) {
		if(VALID_UE_TYPE(ptr, ue_type) && VALID_CONTACT(ptr, act_time)
				&& allowed_method(_m, ptr) && gruu_target_match(&gt, ptr)) {
			LM_DBG("Found a valid contact [%.*s]\n", ptr->c.len, ptr->c.s);
			break;
		}
		impucontact = impucontact->next;
	}

	if(!impucontact)
		ptr = 0;

	/* look first for an un-expired and supported contact */
	if(ptr == 0) {
		LM_INFO("No contacts founds for IMPU <%.*s>\n", aor.len, aor.s);
		/* nothing found */
		goto done;
	}

	ret = 1;
	if(ptr) {
		if(rewrite_uri(_m, &ptr->c) < 0) {
			LM_ERR("unable to rewrite Request-URI\n");
			ret = -3;
			goto done;
		}

		/* reset next hop address */
		reset_dst_uri(_m);

		/* If a Path is present, use first path-uri in favour of
         * received-uri because in that case the last hop towards the uac
         * has to handle NAT. - agranig */
		if(ptr->path.s && ptr->path.len) {
			if(get_path_dst_uri(&ptr->path, &path_dst) < 0) {
				LM_ERR("failed to get dst_uri for Path\n");
				ret = -3;
				goto done;
			}
			if(set_path_vector(_m, &ptr->path) < 0) {
				LM_ERR("failed to set path vector\n");
				ret = -1;
				goto done;
			}
			if(set_dst_uri(_m, &path_dst) < 0) {
				LM_ERR("failed to set dst_uri of Path\n");
				ret = -3;
				goto done;
			}
		} else if(ptr->received.s && ptr->received.len) {
			if(set_dst_uri(_m, &ptr->received) < 0) {
				ret = -3;
				goto done;
			}
		}

		set_ruri_q(ptr->q);

		old_bflags = 0;
		getbflagsval(0, &old_bflags);
		setbflagsval(0, old_bflags | ptr->cflags);

		if(ptr->sock)
			set_force_socket(_m, ptr->sock);

		ptr = ptr->next;
	}

	/* Append branches if enabled */
	if(!cfg_get(registrar, registrar_cfg, append_branches))
		goto done;

	//the last i was the first valid contact we found - let's go through the rest of valid contacts and append the branches.
	if(impucontact)
		impucontact = impucontact->next;
	for(; impucontact; impucontact = impucontact->next) {
		ptr = impucontact->contact;
		if(VALID_UE_TYPE(ptr, ue_type) && VALID_CONTACT(ptr, act_time)
				&& allowed_method(_m, ptr) && gruu_target_match(&gt, ptr)) {
			path_dst.len = 0;
			if(ptr->path.s && ptr->path.len
					&& get_path_dst_uri(&ptr->path, &path_dst) < 0) {
				LM_ERR("failed to get dst_uri for Path\n");
				continue;
			}

			/* The same as for the first contact applies for branches
             * regarding path vs. received. */
			if(km_append_branch(_m, &ptr->c,
					   path_dst.len ? &path_dst : &ptr->received, &ptr->path,
					   ptr->q, ptr->cflags, ptr->sock)
					== -1) {
				LM_ERR("failed to append a branch\n");
				/* Also give a chance to the next branches*/
				continue;
			}
		}
	}

done:
	ul.unlock_udomain(_d, &aor);
	pkg_free(aor.s);
	return ret;
}

/*! \brief
 * Check a GRUU in the Request-URI (3GPP TS 24.229 5.4.3.3 step 3A and
 * 5.4.7A.4) and, if it is a temporary GRUU, rewrite the Request-URI to the
 * public GRUU of the same public user identity and instance ID, so that the
 * public user identity can be taken from it to match the terminating
 * initial filter criteria (5.4.3.3 step 4a). Call lookup() afterwards.
 * \return:  1 : valid GRUU (a temporary GRUU was rewritten)
 *          -1 : the Request-URI is not a GRUU
 *          -2 : the GRUU is not valid: not one of ours, or its public user
 *               identity is not known here (RFC 5627: 404)
 *          -3 : error
 *          -4 : the GRUU is valid but its instance has no registered
 *               binding (RFC 5627: 480)
 */
int resolve_gruu(struct sip_msg *_m, udomain_t *_d)
{
	gruu_target_t gt;
	impurecord_t *r;
	impu_contact_t *impucontact;
	ucontact_t *c;
	str instance = STR_NULL;
	char buf[GRUU_URI_MAX];
	str impu, pub_gruu = STR_NULL;
	int found = 0;

	if(!reg_gruu_enabled)
		return -1;
	if(parse_sip_msg_uri(_m) < 0) {
		LM_ERR("Error while parsing the Request-URI\n");
		return -3;
	}
	if(gruu_target_init(_m, &gt) < 0)
		return -2;
	if(gt.type == GRUU_NONE)
		return -1;

	if(gt.type == GRUU_TEMPORARY) {
		impu = gt.temp.impu;
	} else {
		str ruri;
		/* the public user identity is the public GRUU without "gr"/"sos",
		 * keeping other URI parameters (e.g. ;user=phone) */
		if(_m->new_uri.s)
			ruri = _m->new_uri;
		else
			ruri = _m->first_line.u.request.uri;
		if(gruu_public_impu(&_m->parsed_uri, &ruri, buf, sizeof(buf), &impu)
				< 0)
			return -2;
	}

	get_act_time();
	ul.lock_udomain(_d, &impu);
	if(ul.get_impurecord(_d, &impu, &r) != 0) {
		str bare;
		char bare_buf[GRUU_URI_MAX];

		/* fall back to scheme:user@host if the IMPU is stored without params */
		bare.s = bare_buf;
		bare.len = snprintf(bare_buf, sizeof(bare_buf), "%s:%.*s@%.*s",
				(_m->parsed_uri.type == SIPS_URI_T) ? "sips" : "sip",
				_m->parsed_uri.user.len, _m->parsed_uri.user.s,
				_m->parsed_uri.host.len, _m->parsed_uri.host.s);
		if(gt.type == GRUU_PUBLIC && bare.len > 0
				&& bare.len < (int)sizeof(bare_buf)
				&& (bare.len != impu.len
						|| memcmp(bare.s, impu.s, (size_t)bare.len) != 0)) {
			ul.unlock_udomain(_d, &impu);
			ul.lock_udomain(_d, &bare);
			if(ul.get_impurecord(_d, &bare, &r) == 0) {
				impu = bare;
			} else {
				ul.unlock_udomain(_d, &bare);
				LM_DBG("[%.*s] of GRUU not known\n", bare.len, bare.s);
				return -2;
			}
		} else {
			ul.unlock_udomain(_d, &impu);
			LM_DBG("[%.*s] of GRUU not known\n", impu.len, impu.s);
			return -2;
		}
	}
	for(impucontact = r->linked_contacts.head; impucontact;
			impucontact = impucontact->next) {
		c = impucontact->contact;
		if(VALID_CONTACT(c, act_time) && gruu_target_match(&gt, c)) {
			found = (gruu_contact_instance(c, &instance) == 0);
			if(found)
				break;
		}
	}
	if(found && gt.type == GRUU_TEMPORARY) {
		pub_gruu.s = buf;
		pub_gruu.len = gruu_print_public(
				buf, sizeof(buf), &gt.temp.impu, &instance, 0);
	}
	ul.unlock_udomain(_d, &impu);

	if(!found) {
		LM_DBG("no binding for GRUU of [%.*s]\n", impu.len, impu.s);
		return -4;
	}
	if(gt.type == GRUU_PUBLIC)
		return 1;
	if(pub_gruu.len < 0) {
		LM_ERR("cannot build public GRUU of [%.*s]\n", gt.temp.impu.len,
				gt.temp.impu.s);
		return -3;
	}
	LM_DBG("temporary GRUU resolved to [%.*s]\n", pub_gruu.len, pub_gruu.s);
	if(rewrite_uri(_m, &pub_gruu) < 0) {
		LM_ERR("unable to rewrite Request-URI\n");
		return -3;
	}
	return 1;
}

int lookup_path_to_contact(struct sip_msg *_m, char *contact_uri)
{
	ucontact_t *contact;
	str s_contact_uri;
	str path_dst;

	get_act_time();
	if(get_str_fparam(&s_contact_uri, _m, (fparam_t *)contact_uri) < 0) {
		LM_ERR("failed to get RURI\n");
		return -1;
	}
	LM_DBG("Looking up contact [%.*s]\n", s_contact_uri.len, s_contact_uri.s);

	if(ul.get_ucontact(&s_contact_uri, 0, 0, 0, &contact)
			== 0) { //get_contact returns with lock

		if(!VALID_CONTACT(contact, act_time)) {
			LM_DBG("Contact is not valid...ignoring\n");
			ul.release_ucontact(contact);
		} else {
			LM_DBG("CONTACT FOUND and path is [%.*s]\n", contact->path.len,
					contact->path.s);

			if(get_path_dst_uri(&contact->path, &path_dst) < 0) {
				LM_ERR("failed to get dst_uri for Path\n");
				ul.release_ucontact(contact);
				return -1;
			}
			if(set_path_vector(_m, &contact->path) < 0) {
				LM_ERR("failed to set path vector\n");
				ul.release_ucontact(contact);
				return -1;
			}
			if(set_dst_uri(_m, &path_dst) < 0) {
				LM_ERR("failed to set dst_uri of Path\n");
				ul.release_ucontact(contact);
				return -1;
			}

			ul.release_ucontact(contact);
			return 1;
		}
	}
	LM_DBG("no contact found for [%.*s]\n", s_contact_uri.len, s_contact_uri.s);
	return -1;
}

/*! \brief the impu_registered() function
 * Return true if the AOR in the To Header is registered
 */
int impu_registered(struct sip_msg *_m, char *_t, char *_s)
{
	impurecord_t *r;
	int res, ret = -1;

	str impu;
	impu = cscf_get_public_identity(_m);

	LM_DBG("Looking for IMPU <%.*s>\n", impu.len, impu.s);

	ul.lock_udomain((udomain_t *)_t, &impu);
	res = ul.get_impurecord((udomain_t *)_t, &impu, &r);

	if(res < 0) {
		ul.unlock_udomain((udomain_t *)_t, &impu);
		LM_ERR("failed to query usrloc for IMPU <%.*s>\n", impu.len, impu.s);
		return ret;
	}

	if(res == 0) {
		if(r->reg_state == IMPU_REGISTERED)
			ret = 1;
		ul.unlock_udomain((udomain_t *)_t, &impu);
		LM_DBG("'%.*s' found in usrloc\n", impu.len, ZSW(impu.s));
		return ret;
	}

	ul.unlock_udomain((udomain_t *)_t, &impu);
	LM_DBG("'%.*s' not found in usrloc\n", impu.len, ZSW(impu.s));
	return ret;
}

/* Called only after the script has established a trusted access peer.
 * P-Asserted-Identity is the caller; To is the destination on an INVITE. */
int orig_impu_has_contact(struct sip_msg *_m, char *_t, char *_s)
{
	impurecord_t *r;
	impu_contact_t *link;
	str identity = cscf_get_asserted_identity(_m, 0);
	int result = -1, i;
	if(!identity.len)
		return -1;
	for(i = 0; i < identity.len; i++)
		if(identity.s[i] == ';' || identity.s[i] == '?') {
			identity.len = i;
			break;
		}
	get_act_time();
	ul.lock_udomain((udomain_t *)_t, &identity);
	if(ul.get_impurecord((udomain_t *)_t, &identity, &r) == 0 && r->s
			&& r->reg_state == IMPU_REGISTERED && !r->barring) {
		for(link = r->linked_contacts.head; link; link = link->next) {
			ul.lock_contact_slot_i(link->contact->sl);
			if(VALID_CONTACT(link->contact, act_time))
				result = 1;
			ul.unlock_contact_slot_i(link->contact->sl);
			if(result == 1)
				break;
		}
	}
	ul.unlock_udomain((udomain_t *)_t, &identity);
	return result;
}

/**
 * Check that the IMPU at the Term S has at least one valid contact...
 * @param _m - msg
 * @param _t - t
 * @param _s - s
 * @return true if there is at least one valid contact. false if not
 */
int term_impu_has_contact(struct sip_msg *_m, udomain_t *_d, char *_s)
{
	impurecord_t *r;
	str aor, uri;
	ucontact_t *ptr = 0;
	int res;
	int ret = -1;

	impu_contact_t *impucontact;

	if(_m->new_uri.s)
		uri = _m->new_uri;
	else
		uri = _m->first_line.u.request.uri;

	if(extract_aor(&uri, &aor) < 0) {
		LM_ERR("failed to extract address of record\n");
		return -3;
	}

	get_act_time();

	ul.lock_udomain(_d, &aor);
	res = ul.get_impurecord(_d, &aor, &r);
	if(res != 0) {
		LM_DBG("'%.*s' Not found in usrloc\n", aor.len, ZSW(aor.s));
		ul.unlock_udomain(_d, &aor);
		return -1;
	}

	impucontact = r->linked_contacts.head;
	while(impucontact) {
		ptr = impucontact->contact;
		if(VALID_CONTACT(ptr, act_time) && allowed_method(_m, ptr)) {
			LM_DBG("Found a valid contact [%.*s]\n", ptr->c.len, ptr->c.s);
			ret = 1;
			break;
		}
		impucontact = impucontact->next;
	}

	/* look first for an un-expired and supported contact */
	if(ptr == 0) {
		/* nothing found */
		ret = -1;
	}

	ul.unlock_udomain(_d, &aor);

	return ret;
}

/*! \brief the term_impu_registered() function
 * Return true if the AOR in the Request-URI  for the terminating user is registered
 */
int term_impu_registered(struct sip_msg *_m, char *_t, char *_s)
{
	struct sip_msg *req;
	int i;
	str uri;
	impurecord_t *r;
	int res;

	//	if (_m->new_uri.s) uri = _m->new_uri;
	//	else uri = _m->first_line.u.request.uri;
	//
	//	if (extract_aor(&uri, &aor) < 0) {
	//		LM_ERR("failed to extract address of record\n");
	//		return -1;
	//	}

	req = _m;
	if(!req) {
		LM_ERR(":term_impu_registered: NULL message!!!\n");
		return -1;
	}
	if(req->first_line.type != SIP_REQUEST) {
		req = get_request_from_tx(0);
	}

	if(_m->new_uri.s)
		uri = _m->new_uri;
	else
		uri = _m->first_line.u.request.uri;

	for(i = 0; i < uri.len; i++)
		if(uri.s[i] == ';' || uri.s[i] == '?'
				|| (i > 3 /*sip:*/ && uri.s[i] == ':' /*strip port*/)) {
			uri.len = i;
			break;
		}
	LM_DBG("term_impu_registered: Looking for <%.*s>\n", uri.len, uri.s);

	ul.lock_udomain((udomain_t *)_t, &uri);
	res = ul.get_impurecord((udomain_t *)_t, &uri, &r);

	if(res != 0) {
		ul.unlock_udomain((udomain_t *)_t, &uri);
		LM_DBG("failed to query for terminating IMPU or not found <%.*s>\n",
				uri.len, uri.s);
		return -1;
	}

	res = r->s && r->reg_state != IMPU_NOT_REGISTERED ? 1 : -1;
	ul.unlock_udomain((udomain_t *)_t, &uri);
	LM_DBG("Terminating IMPU [%.*s] found in usrloc: check %s\n", uri.len,
			ZSW(uri.s), res == 1 ? "passed" : "failed");
	return res;
}
