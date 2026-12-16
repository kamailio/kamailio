/*
 * Copyright (C) 2012 Smile Communications, jason.penton@smilecoms.com
 * Copyright (C) 2012 Smile Communications, richard.good@smilecoms.com
 *
 * The initial version of this code was written by Dragos Vingarzan
 * (dragos(dot)vingarzan(at)fokus(dot)fraunhofer(dot)de and the
 * Fraunhofer FOKUS Institute. It was and still is maintained in a separate
 * branch of the original SER. We are therefore migrating it to
 * Kamailio/SR and look forward to maintaining it from here on out.
 * 2011/2012 Smile Communications, Pty. Ltd.
 * ported/maintained/improved by
 * Jason Penton (jason(dot)penton(at)smilecoms.com and
 * Richard Good (richard(dot)good(at)smilecoms.com) as part of an
 * effort to add full IMS support to Kamailio/SR using a new and
 * improved architecture
 *
 * NB: A lot of this code was originally part of OpenIMSCore,
 * FhG Fokus.
 * Copyright (C) 2004-2006 FhG Fokus
 * Thanks for great work! This is an effort to
 * break apart the various CSCF functions into logically separate
 * components. We hope this will drive wider use. We also feel
 * that in this way the architecture is more complete and thereby easier
 * to manage in the Kamailio/SR environment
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

#include "../../core/str.h"
#include "../../core/socket_info.h"
#include "../../core/parser/parse_allow.h"
#include "../../core/parser/parse_methods.h"
#include "../../core/parser/digest/digest.h"
#include "../../core/parser/msg_parser.h"
#include "../../core/parser/parse_to.h"
#include "../../core/parser/parse_uri.h"
#include "../../core/dprint.h"
#include "../../core/trim.h"
#include "../../core/ut.h"
#include "../../core/qvalue.h"
#include "../../core/dset.h"
#include "../../core/mod_fix.h"
#include "../../core/strutils.h"
#include "../../core/counters.h"

#ifdef USE_TCP
#include "../../core/tcp_server.h"
#endif

#include "../ims_usrloc_scscf/usrloc.h"
#include "common.h"
#include "sip_msg.h"
#include "rerrno.h"
#include "reply.h"
#include "gruu.h"
#include "ims_registrar_scscf_mod.h"
#include "regtime.h"
#include "path.h"
#include "save.h"
#include "config.h"
#include "server_assignment.h"
#include "userdata_parser.h"
#include "../../lib/ims/ims_getters.h"
#include "registrar_notify.h"

#include "cxdx_sar.h"

extern struct tm_binds tmb;
extern int
		store_data_on_dereg; /**< should we store SAR user data on de-registration  */

extern int ue_unsubscribe_on_dereg;
extern int user_data_always;
extern int skip_multiple_bindings_on_reg_resp;

#define DO_NOT_USE_REALM_FOR_PRIVATE_IDENTITY 0x01

/* \brief
 * Return randomized expires between expires-range% and expires.
 * RFC allows only value less or equal to the one provided by UAC.
 */
static inline int randomize_expires(int expires, int range)
{
	/* if no range is given just return expires */
	if(range == 0)
		return expires;

	int range_min = expires - (float)range / 100 * expires;

	return range_min + (float)(kam_rand() % 100) / 100 * (expires - range_min);
}

/*! \brief
 * Calculate absolute expires value per contact as follows:
 * 1) If the contact has expires value, use the value. If it
 *    is not zero, add actual time to it
 * 2) If the contact has no expires parameter, use expires
 *    header field in the same way
 * 3) If the message contained no expires header field, use
 *    the default value
 */
static inline int calc_contact_expires(
		contact_t *c, int expires_hdr, int sos_reg)
{
	int r = 0;
	if(c && c->expires)
		str2int(&(c->expires->body), (unsigned int *)&r);
	else if(expires_hdr >= 0)
		r = expires_hdr;
	else {
		r = (sos_reg > 0) ? default_registrar_cfg.em_default_expires
						  : default_registrar_cfg.default_expires;
		goto end;
	}
	if(!sos_reg && r < default_registrar_cfg.min_expires
			&& default_registrar_cfg.min_expires != 0) {
		r = default_registrar_cfg.min_expires;
		goto end;
	}
	if(sos_reg && r < default_registrar_cfg.em_min_expires
			&& default_registrar_cfg.em_min_expires != 0) {
		r = default_registrar_cfg.em_min_expires;
		goto end;
	}
	if(!sos_reg && r > default_registrar_cfg.max_expires
			&& default_registrar_cfg.max_expires != 0) {
		r = default_registrar_cfg.max_expires;
		goto end;
	}
	if(sos_reg && r > default_registrar_cfg.em_max_expires
			&& default_registrar_cfg.em_max_expires != 0) {
		r = default_registrar_cfg.em_max_expires;
		goto end;
	}
end:
	r = randomize_expires(r, default_registrar_cfg.default_expires_range);
	LM_DBG("Calculated expires for contact is %d\n", r);
	return time(NULL) + r;
}

/*! \brief
 * Process request that contained a star, in that case,
 * we will remove all bindings with the given impu
 * from the usrloc and return 200 OK response
 */
static inline int star(udomain_t *_d, str *_a)
{
	int ret = 0;
	impurecord_t *r;
	contact_for_header_t *contact_header;

	ul.lock_udomain(_d, _a);

	if(ul.delete_impurecord(_d, _a, 0) != 0) {
		LM_ERR("failed to remove record from usrloc\n");

		/* Delete failed, try to get corresponding
		* record structure and send back all existing
		* contacts
		*/
		rerrno = R_UL_DEL_R;

		if(ul.get_impurecord(_d, _a, &r) == 0) {
			build_contact(r, &contact_header, 0, 0);
			free_contact_buf(contact_header);
		}
		ret = -1;
	}
	ul.unlock_udomain(_d, _a);
	return ret;
}

/*! \brief
 */
static struct socket_info *get_sock_hdr(struct sip_msg *msg)
{
	struct socket_info *sock;
	struct hdr_field *hf;
	str socks;
	str hosts;
	int port;
	int proto;
	char c;

	if(parse_headers(msg, HDR_EOH_F, 0) == -1) {
		LM_ERR("failed to parse message\n");
		return 0;
	}

	for(hf = msg->headers; hf; hf = hf->next) {
		if(cmp_hdrname_str(&hf->name, &sock_hdr_name) == 0)
			break;
	}

	/* hdr found? */
	if(hf == 0)
		return 0;

	trim_len(socks.len, socks.s, hf->body);
	if(socks.len == 0)
		return 0;

	/*FIXME: This is a hack */
	c = socks.s[socks.len];
	socks.s[socks.len] = '\0';
	if(parse_phostport(socks.s, &hosts.s, &hosts.len, &port, &proto) != 0) {
		socks.s[socks.len] = c;
		LM_ERR("bad socket <%.*s> in \n", socks.len, socks.s);
		return 0;
	}
	socks.s[socks.len] = c;
	sock = grep_sock_info(&hosts, (unsigned short)port, (unsigned short)proto);
	if(sock == 0) {
		LM_ERR("non-local socket <%.*s>\n", socks.len, socks.s);
		return 0;
	}

	LM_DBG("%d:<%.*s>:%d -> p=%p\n", proto, socks.len, socks.s, port_no, sock);

	return sock;
}

/*! \brief
 * Fills the common part (for all contacts) of the info structure
 */
static inline ucontact_info_t *pack_ci(
		struct sip_msg *_m, contact_t *_c, unsigned int _e, unsigned int _f)
{
	static ucontact_info_t ci;
	static str no_ua = str_init("n/a");
	static str callid;
	static str path_received = {0, 0};
	static str path;
	static str received = {0, 0};
	static int received_found;
	static unsigned int allowed, allow_parsed;
	static struct sip_msg *m = 0;
	int_str val;

	if(_m != 0) {
		memset(&ci, 0, sizeof(ucontact_info_t));

		/* Get callid of the message */
		callid = _m->callid->body;
		trim_trailing(&callid);
		if(callid.len > CALLID_MAX_SIZE) {
			rerrno = R_CALLID_LEN;
			LM_ERR("callid too long\n");
			goto error;
		}
		ci.callid = &callid;

		/* Get CSeq number of the message */
		if(str2int(&get_cseq(_m)->number, (unsigned int *)&ci.cseq) < 0) {
			rerrno = R_INV_CSEQ;
			LM_ERR("failed to convert cseq number\n");
			goto error;
		}

		/* set received socket */
		if(_m->flags & sock_flag) {
			ci.sock = get_sock_hdr(_m);
			if(ci.sock == 0)
				ci.sock = _m->rcv.bind_address;
		} else {
			ci.sock = _m->rcv.bind_address;
		}

		/* additional info from message */
		if(parse_headers(_m, HDR_USERAGENT_F, 0) != -1 && _m->user_agent
				&& _m->user_agent->body.len > 0
				&& _m->user_agent->body.len < MAX_UA_SIZE) {
			ci.user_agent = &_m->user_agent->body;
		} else {
			ci.user_agent = &no_ua;
		}

		/* extract Path headers */
		if(path_enabled) {
			if(build_path_vector(_m, &path, &path_received) < 0) {
				rerrno = R_PARSE_PATH;
				goto error;
			}
			if(path.len && path.s) {
				ci.path = &path;
				if(path_mode != PATH_MODE_OFF) {
					/* save in msg too for reply */
					if(set_path_vector(_m, &path) < 0) {
						rerrno = R_PARSE_PATH;
						goto error;
					}
				}
			}
		}

		if(_c->params) {
			ci.params = _c->params;
		}

		/* set flags */
		ci.flags = _f;
		if(reg_gruu_enabled && gruu_requested(_m))
			ci.flags |= UL_CONTACT_GRUU;
		getbflagsval(0, &ci.cflags);

		/* get received */
		if(path_received.len && path_received.s) {
			ci.cflags |= ul.nat_flag;
			ci.received = path_received;
		}

		allow_parsed = 0;	/* not parsed yet */
		received_found = 0; /* not found yet */
		m = _m;				/* remember the message */
	}

	if(_c != 0) {
		/* Calculate q value of the contact */
		if(calc_contact_q(_c->q, &ci.q) < 0) {
			rerrno = R_INV_Q;
			LM_ERR("failed to calculate q\n");
			goto error;
		}

		/* set expire time */
		ci.expires = _e;

		/* Get methods of contact */
		if(_c->methods) {
			if(parse_methods(&(_c->methods->body), &ci.methods) < 0) {
				rerrno = R_PARSE;
				LM_ERR("failed to parse contact methods\n");
				goto error;
			}
		} else {
			/* check on Allow hdr */
			if(allow_parsed == 0) {
				if(m && parse_allow(m) != -1) {
					allowed = get_allow_methods(m);
				} else {
					allowed = ALL_METHODS;
				}
				allow_parsed = 1;
			}
			ci.methods = allowed;
		}

		/* get received */
		if(ci.received.len == 0) {
			if(_c->received) {
				ci.received = _c->received->body;
			} else {
				if(received_found == 0) {
					memset(&val, 0, sizeof(int_str));
					if(rcv_avp_name.n != 0
							&& search_first_avp(
									rcv_avp_type, rcv_avp_name, &val, 0)
							&& val.s.len > 0) {
						if(val.s.len > RECEIVED_MAX_SIZE) {
							rerrno = R_CONTACT_LEN;
							LM_ERR("received too long\n");
							goto error;
						}
						received = val.s;
					} else {
						received.s = 0;
						received.len = 0;
					}
					received_found = 1;
				}
				ci.received = received;
			}
		}
	}

	return &ci;
error:
	return 0;
}

/**
 * Deallocates memory used by a subscription.
 * \note Must be called with the lock got to avoid races
 * @param s - the ims_subscription to free
 */
void free_ims_subscription_data(ims_subscription *s)
{
	int i, j, k;
	ims_service_profile *profile = NULL;
	ims_filter_criteria *filter = NULL;
	ims_spt *spt = NULL;

	if(!s)
		return;
	/*	lock_get(s->lock); - must be called with the lock got */
	for(i = 0; i < s->service_profiles_cnt; i++) {
		profile = &s->service_profiles[i];
		for(j = 0; j < profile->public_identities_cnt; j++) {
			if(profile->public_identities[j].public_identity.s)
				shm_free(profile->public_identities[j].public_identity.s);
			if(profile->public_identities[j].wildcarded_psi.s)
				shm_free(profile->public_identities[j].wildcarded_psi.s);
		}
		if(profile->public_identities)
			shm_free(profile->public_identities);

		for(j = 0; j < profile->filter_criteria_cnt; j++) {
			filter = &profile->filter_criteria[j];
			if(filter->trigger_point) {
				for(k = 0; k < filter->trigger_point->spt_cnt; k++) {
					spt = &filter->trigger_point->spt[k];
					switch(spt->type) {
						case IFC_REQUEST_URI:
							if(spt->request_uri.s)
								shm_free(spt->request_uri.s);
							break;
						case IFC_METHOD:
							if(spt->method.s)
								shm_free(spt->method.s);
							break;
						case IFC_SIP_HEADER:
							if(spt->sip_header.header.s)
								shm_free(spt->sip_header.header.s);
							if(spt->sip_header.content.s)
								shm_free(spt->sip_header.content.s);
							break;
						case IFC_SESSION_CASE:
							break;
						case IFC_SESSION_DESC:
							if(spt->session_desc.line.s)
								shm_free(spt->session_desc.line.s);
							if(spt->session_desc.content.s)
								shm_free(spt->session_desc.content.s);
							break;
					}
				}
				if(filter->trigger_point->spt)
					shm_free(filter->trigger_point->spt);
				shm_free(filter->trigger_point);
			}
			if(filter->application_server.server_name.s)
				shm_free(filter->application_server.server_name.s);
			if(filter->application_server.service_info.s)
				shm_free(filter->application_server.service_info.s);
			if(filter->profile_part_indicator)
				shm_free(filter->profile_part_indicator);
		}
		if(profile->filter_criteria)
			shm_free(profile->filter_criteria);

		if(profile->cn_service_auth)
			shm_free(profile->cn_service_auth);

		if(profile->shared_ifc_set)
			shm_free(profile->shared_ifc_set);
	}
	if(s->service_profiles)
		shm_free(s->service_profiles);
	if(s->private_identity.s)
		shm_free(s->private_identity.s);
	ul.unlock_subscription(s);
#ifdef EXTRA_DEBUG
	LM_DBG("SUBSCRIPTION LOCK %p destroyed\n", s->lock);
#endif
	lock_destroy(s->lock);
	lock_dealloc(s->lock);
	shm_free(s);
}

/** Check if an impu record exists.
 * 1. must be in registered state (impurecord)
 * 2. must have at least one valid contact
 */
static inline int is_impu_registered(udomain_t *_d, str *public_identity)
{
	int res, ret = 1;
	impurecord_t *impu;

	ul.lock_udomain(_d, public_identity);
	res = ul.get_impurecord(_d, public_identity, &impu);
	if(res != 0) {
		ul.unlock_udomain(_d, public_identity);
		return 0;
	} else {
		//check reg status
		if(impu->reg_state != IMPU_REGISTERED) {
			LM_DBG("IMPU <%.*s> is not currently registered\n",
					public_identity->len, public_identity->s);
			ret = 0;
		}

		//check valid contacts
		if((impu->linked_contacts.numcontacts <= 0)
				|| (impu->linked_contacts.head == 0)) {
			LM_DBG("IMPU <%.*s> has no valid contacts\n", public_identity->len,
					public_identity->s);
			ret = 0;
		}
		ul.unlock_udomain(_d, public_identity);
	}
	return ret;
}

/*! Call-ID of a binding restored from an HSS that did not keep the REGISTER's
 * own (restore_ucontact()) */
static str restoration_callid = str_init("scscf-restoration");

/*!
 * A binding restore_ucontact() made without the REGISTER's Call-ID, which a
 * lookup by the UE's own Call-ID misses when usrloc matches on it
 * (matching_mode CONTACT_CALLID).
 * @returns 0 and the contact (to release) if found, 1 otherwise
 */
static int get_restored_ucontact(str *uri, str *path, struct ucontact **c)
{
	if(ul.get_ucontact(uri, &restoration_callid, path, 0, c) != 0)
		return 1;
	if(!str_strcmp(&(*c)->callid, &restoration_callid))
		return 0;
	ul.release_ucontact(*c);
	*c = NULL;
	return 1;
}

/*!
 * The value of a +sip.instance parameter without the angle brackets around
 * the URN (the parser has already dropped the quotes), so that the same
 * instance compares equal whether it came from a REGISTER, the usrloc database
 * or a restoration Contact.
 */
static inline str instance_urn(str instance)
{
	if(instance.len >= 2 && instance.s[0] == '<'
			&& instance.s[instance.len - 1] == '>') {
		instance.s++;
		instance.len -= 2;
	}
	return instance;
}

/*!
 * The +sip.instance and reg-id of a stored binding. reg-id is at least 1
 * (RFC 5626 4.2), so 0 stands for "no reg-id".
 */
static void ucontact_instance(
		ucontact_t *c, str *instance, unsigned int *reg_id)
{
	param_t *p;

	instance->s = NULL;
	instance->len = 0;
	*reg_id = 0;
	for(p = c->params; p; p = p->next) {
		if(p->name.len == 13 && strncasecmp(p->name.s, "+sip.instance", 13) == 0
				&& p->body.len > 0) {
			*instance = instance_urn(p->body);
		} else if(p->name.len == 6 && strncasecmp(p->name.s, "reg-id", 6) == 0
				  && p->body.len > 0) {
			if(str2int(&p->body, reg_id) < 0)
				*reg_id = 0;
		}
	}
}

/*!
 * Whether a Contact of the REGISTER of private user identity impi, being
 * registered (not removed), replaces the stored binding c (TS 24.229
 * 5.4.1.2.1). Only a binding registered by the same IMPI is replaced: another
 * IMPI sharing the public user identity (TS 23.228 4.3.3.4) is another UE,
 * and a binding whose IMPI is not known is left alone.
 *  - with a reg-id, the multiple registrations mechanism is used and it
 *    replaces the registration flow of the same +sip.instance and reg-id
 *    (step 3, RFC 5626 6);
 *  - without one, it replaces every other registration of the IMPI,
 *    whatever its +sip.instance - or none (step 2).
 * An emergency Contact only replaces an emergency binding and a normal one
 * only a normal one: the emergency registration is a registration of its own
 * (TS 24.229 5.4.1.2.1D NOTE 2: contacts related to emergency registration
 * are not affected).
 */
static int contact_replaces(
		contact_t *chi, int expires_hdr, str *impi, ucontact_t *c)
{
	int sos;
	str instance, c_instance;
	unsigned int reg_id, c_reg_id;

	if(!impi || impi->len <= 0 || c->private_identity.len != impi->len
			|| memcmp(c->private_identity.s, impi->s, impi->len) != 0)
		return 0;
	sos = cscf_get_sos_uri_param(chi->uri);
	if(sos < 0)
		return 0;
	if(calc_contact_expires(chi, expires_hdr, sos) <= act_time)
		return 0; /* this Contact is being removed, it replaces nothing */
	if((cscf_get_sos_uri_param(c->c) > 0) != (sos > 0))
		return 0;
	if(!chi->reg_id)
		return 1;

	if(!chi->instance || chi->instance->body.len <= 0) {
		LM_WARN("reg-id without +sip.instance in <%.*s> - not replacing any "
				"binding\n",
				STR_FMT(&chi->uri));
		return 0;
	}
	if(str2int(&chi->reg_id->body, &reg_id) < 0) {
		LM_WARN("invalid reg-id [%.*s] in <%.*s> - not replacing any "
				"binding\n",
				STR_FMT(&chi->reg_id->body), STR_FMT(&chi->uri));
		return 0;
	}
	instance = instance_urn(chi->instance->body);
	ucontact_instance(c, &c_instance, &c_reg_id);
	return c_instance.len == instance.len
		   && memcmp(c_instance.s, instance.s, instance.len) == 0
		   && c_reg_id == reg_id;
}

/*!
 * The Contact of the REGISTER that replaces c, or NULL.
 */
static contact_t *replacing_contact(
		struct sip_msg *msg, int expires_hdr, str *impi, ucontact_t *c)
{
	struct hdr_field *h;
	contact_t *chi;

	for(h = msg->contact; h; h = h->next) {
		if(h->type != HDR_CONTACT_T || !h->parsed)
			continue;
		for(chi = ((contact_body_t *)h->parsed)->contacts; chi;
				chi = chi->next) {
			if(contact_replaces(chi, expires_hdr, impi, c))
				return chi;
		}
	}
	return NULL;
}

/*!
 * TS 24.229 5.4.1.2.1 steps 2 and 3: a successful registration of private user
 * identity impi replaces the earlier bindings of the same UE (see
 * contact_replaces()).
 */
static void replace_superseded_contacts(struct sip_msg *msg,
		impurecord_t *impu_rec, int expires_hdr, str *impi, ucontact_t **saved,
		int num_saved)
{
	impu_contact_t *impucontact, *next;
	ucontact_t *c;
	contact_t *by;
	str dereg_contact;
	int i, sl;

	if(!impi || impi->len <= 0 || !saved)
		return;

	get_act_time();
	for(impucontact = impu_rec->linked_contacts.head; impucontact;
			impucontact = next) {
		/* unlink_contact_from_impu() frees impucontact */
		next = impucontact->next;
		c = impucontact->contact;
		if(!c)
			break;
		for(i = 0; i < num_saved && saved[i] != c; i++)
			;
		if(i < num_saved)
			continue;
		sl = c->sl;
		ul.lock_contact_slot_i(sl);
		if(VALID_CONTACT(c, act_time)
				&& (by = replacing_contact(msg, expires_hdr, impi, c))
						   != NULL) {
			LM_INFO("<%.*s> replaces <%.*s> for <%.*s>%s\n", STR_FMT(&by->uri),
					STR_FMT(&c->c), STR_FMT(&impu_rec->public_identity),
					by->reg_id ? " (same +sip.instance and reg-id)" : "");
			if(impu_rec->shead) {
				/* new_notification() copies the URI: the body is rendered
				 * later, in the notification worker, when the binding may be
				 * gone */
				dereg_contact = c->c;
				notify_subscribers(impu_rec, c, &dereg_contact, 1,
						IMS_REGISTRAR_CONTACT_UNREGISTERED_IMPLICIT);
			}
			ul.unlink_contact_from_impu(impu_rec, c, 1, 1);
		}
		ul.unlock_contact_slot_i(sl);
	}
}

/**
 * update the contacts for a public identity. Make sure you have the lock on the domain before calling this
 * returns 0 on success, -1 on failure
 */
static inline int update_contacts_helper(struct sip_msg *msg,
		impurecord_t *impu_rec, int assignment_type, int expires_hdr,
		str *private_identity)
{
	struct hdr_field *h;
	contact_t *chi;		 //contact header information
	ucontact_info_t *ci; //ucontact info
	qvalue_t qvalue;
	int sos = 0, expires;
	struct ucontact *ucontact;
	int result, sl;
	ucontact_t **saved = NULL; /* bindings inserted or refreshed here */
	int num_saved = 0, max_saved = 0;

	LM_DBG("updating the contacts for IMPU <%.*s>\n",
			impu_rec->public_identity.len, impu_rec->public_identity.s);

	switch(assignment_type) {

		case AVP_IMS_SAR_USER_DEREGISTRATION:
			LM_DBG("update_contacts_helper: doing de-reg\n");
			break;

		case AVP_IMS_SAR_REGISTRATION:
		case AVP_IMS_SAR_RE_REGISTRATION:
			for(h = msg->contact; h; h = h->next) {
				if(h->type == HDR_CONTACT_T && h->parsed) {
					for(chi = ((contact_body_t *)h->parsed)->contacts; chi;
							chi = chi->next)
						max_saved++;
				}
			}
			if(max_saved > 0) {
				saved = (ucontact_t **)pkg_malloc(
						max_saved * sizeof(ucontact_t *));
				if(!saved)
					LM_WARN("no more pkg memory - not replacing earlier "
							"bindings of <%.*s>\n",
							STR_FMT(&impu_rec->public_identity));
			}
			for(h = msg->contact; h; h = h->next) {
				if(h->type == HDR_CONTACT_T && h->parsed) {

					for(chi = ((contact_body_t *)h->parsed)->contacts; chi;
							chi = chi->next) {
						if(calc_contact_q(chi->q, &qvalue) != 0) {
							LM_ERR("error on <%.*s>\n", chi->uri.len,
									chi->uri.s);
							goto error;
						}
						sos = cscf_get_sos_uri_param(chi->uri);
						if(sos < 0) {
							LM_ERR("Error trying to determine if this is a sos "
								   "contact <%.*s>\n",
									chi->uri.len, chi->uri.s);
							goto error;
						}
						expires = calc_contact_expires(chi, expires_hdr, sos);
						//TODO: this next line will fail if the expires is in the main body and not the contact body //FIXED
						LM_DBG("Need to update contact: <%.*s>: "
							   "q_value [%d],"
							   "sos: [%d],"
							   "expires [%" TIME_T_FMT "]\n",
								chi->uri.len, chi->uri.s, qvalue, sos,
								TIME_T_CAST(expires - time(NULL)));

						LM_DBG("packing contact information\n");
						if((ci = pack_ci(msg, chi, expires, 0)) == 0) {
							LM_ERR("Failed to extract contact info\n");
							goto error;
						}
						ci->private_identity = private_identity;

						LM_DBG("adding/updating contact based on prior "
							   "existence\n");
						//stick the contacts into usrloc
						//ul.lock_contact_slot(&chi->uri);
						result = ul.get_ucontact(&chi->uri, ci->callid,
								ci->path, ci->cseq, &ucontact);
						if(result != 0)
							result = get_restored_ucontact(
									&chi->uri, ci->path, &ucontact);
						if(result != 0) { //get_contact returns with lock
							LM_DBG("inserting new contact\n");
							if(ul.insert_ucontact(
									   impu_rec, &chi->uri, ci, &ucontact)
									!= 0) {
								LM_ERR("Error inserting contact <%.*s>\n",
										chi->uri.len, chi->uri.s);
								//				ul.unlock_contact_slot(&chi->uri);
								goto error;
							}
							if(saved && num_saved < max_saved)
								saved[num_saved++] = ucontact;
						} else {
							LM_DBG("Contact already exists - updating - it's "
								   "currently in state [%s]\n",
									get_contact_state_as_string(
											ucontact->state));
							sl = ucontact->sl;
							ul.lock_contact_slot_i(sl);
							if(ucontact->state != CONTACT_VALID) {
								LM_WARN("contact is not in state valid - this "
										"is a race between dereg and "
										"reg/re-reg");
								ucontact->state =
										CONTACT_VALID; //TODO this should prob move into the contact info structure - ie pass state into update
								/* new registration of a reused contact: reset
								 * the GRUU registration epoch (RFC 5627) */
								ucontact->created = time(NULL);
								ucontact->first_cseq = ci->cseq;
							}
							if(ul.update_ucontact(impu_rec, ucontact, ci)
									!= 0) {
								LM_ERR("Error updating contact <%.*s>\n",
										chi->uri.len, chi->uri.s);
								ul.unlock_contact_slot_i(sl);
								ul.release_ucontact(ucontact);
								//				ul.unlock_contact_slot(&chi->uri);
								goto error;
							}
							ul.unlock_contact_slot_i(sl);
							if(saved && num_saved < max_saved)
								saved[num_saved++] = ucontact;
							ul.release_ucontact(ucontact);
						}
						//			ul.unlock_contact_slot(&chi->uri);
					}
				}
			}
			replace_superseded_contacts(msg, impu_rec, expires_hdr,
					private_identity, saved, num_saved);
			break;
	}

	if(saved)
		pkg_free(saved);
	return 0;

error:
	if(saved)
		pkg_free(saved);
	return -1;
}

/* A request contact and the referenced binding selected for removal. */
typedef struct dereg_contact
{
	contact_t *request;
	ucontact_t *binding;
	str private_identity;
	int reply_offset;
	int reply_len;
} dereg_contact_t;

/**
 * Get the number of valid contacts for an impu. Ie contacts not expired and not in deleted or delete_pending state
 * @param impu
 * @return
 */
int get_number_of_valid_contacts(impurecord_t *impu)
{
	int ret = 0;
	impu_contact_t *impucontact;
	get_act_time();

	impucontact = impu->linked_contacts.head;
	while(impucontact) {
		if(impucontact->contact) {
			if VALID_CONTACT(impucontact->contact, act_time)
				ret++;
		} else {
			//if we hit a null ref then we are at the end of the list.
			return ret;
		}
		impucontact = impucontact->next;
	}

	return ret;
}

static int store_explicit_dereg_contact(dereg_contact_t *dereg, int num_dereg,
		str **explicit_dereg_contact, int *num_explicit_dereg_contact)
{
	int bytes_needed_explicit_dereg_contact = 0;
	int len_num_explicit_dereg_contact = 0;
	int k;
	contact_t *chi; //contact header information

	LM_DBG("This is an explicit deregistration so we need to store the contact "
		   "URI to send out NOTIFY\n");

	//get lengths
	for(k = 0; k < num_dereg; k++) {
		chi = dereg[k].request;
		(*num_explicit_dereg_contact)++;
		bytes_needed_explicit_dereg_contact += chi->uri.len;
		LM_DBG("URI [%.*s] and current bytes needed [%d]\n", chi->uri.len,
				chi->uri.s, bytes_needed_explicit_dereg_contact);
	}

	LM_DBG("We have [%d] explicit contacts of total length [%d] to store\n",
			(*num_explicit_dereg_contact), bytes_needed_explicit_dereg_contact);

	//now load data

	len_num_explicit_dereg_contact =
			(sizeof(str) * (*num_explicit_dereg_contact))
			+ bytes_needed_explicit_dereg_contact;

	*explicit_dereg_contact = (str *)shm_malloc(len_num_explicit_dereg_contact);
	if(*explicit_dereg_contact == NULL) {
		SHM_MEM_ERROR;
		return -1;
	}
	memset(*explicit_dereg_contact, 0, len_num_explicit_dereg_contact);

	char *ptr = (char *)(*explicit_dereg_contact + *num_explicit_dereg_contact);

	int count = 0;
	//populate data
	for(k = 0; k < num_dereg; k++) {
		chi = dereg[k].request;
		LM_DBG("Adding [%.*s] to list of explicit contacts that have "
			   "been de-reged\n",
				chi->uri.len, chi->uri.s);
		(*explicit_dereg_contact)[count].s = ptr;
		memcpy(ptr, chi->uri.s, chi->uri.len);
		(*explicit_dereg_contact)[count].len = chi->uri.len;
		ptr += chi->uri.len;
		count++;
	}

	if(ptr
			!= ((char *)*explicit_dereg_contact
					+ len_num_explicit_dereg_contact)) {
		LM_CRIT("buffer overflow\n");
		shm_free(*explicit_dereg_contact);
		*explicit_dereg_contact = NULL;
		return -1;
	}

	return 1;
}

void clean_watchers(udomain_t *_d, str *public_identity, contact_t *chi,
		ucontact_t *contact)
{
	impurecord_t *impu_rec = NULL;
	struct ucontact *ucontact = NULL;
	str callid = STR_NULL;
	str path = STR_NULL;
	reg_subscriber *s;

	if(public_identity == NULL || (chi == NULL && contact == NULL))
		return;

	if(ul.get_impurecord(_d, public_identity, &impu_rec) != 0) {
		LM_ERR("Error, no public identity exists for <%.*s>\n",
				STR_FMT(public_identity));
		return;
	}

	if(contact) {
		ucontact = contact;
	} else {
		if(ul.get_ucontact(&chi->uri, &callid, &path, 0 /*cseq*/, &ucontact)
				!= 0) {
			LM_DBG("contact does not exist <%.*s>\n", STR_FMT(&chi->uri));
			return;
		}
	}
	s = impu_rec->shead;

	LM_DBG("Checking if there is a subscription to this IMPU that has same "
		   "watcher contact as this contact\n");
	while(s) {
		LM_DBG("Subscription for this impurecord: watcher uri [%.*s] "
			   "presentity uri [%.*s] watcher contact [%.*s]\n",
				STR_FMT(&s->watcher_uri), STR_FMT(&s->presentity_uri),
				STR_FMT(&s->watcher_contact));
		if(contact_port_ip_match(&s->watcher_contact, &ucontact->c)) {
			LM_DBG("Contact[%.*s] has a subscription to its own status - so "
				   "going to delete the subscription\n",
					STR_FMT(&ucontact->c));
			ul.external_delete_subscriber(s, _d, 0 /*domain is locked*/);
		}
		s = s->next;
	}
	if(contact == NULL) {
		ul.release_ucontact(ucontact);
	}
}

static int update_contacts_sar_registration(struct sip_msg *msg, udomain_t *_d,
		str *public_identity, str *private_identity, int assignment_type,
		ims_subscription **s, str *ccf1, str *ccf2, str *ecf1, str *ecf2,
		contact_for_header_t **contact_header, int expires_hdr)
{
	ims_service_profile *profile = NULL;
	ims_public_identity *pi = NULL;
	int reg_state = IMS_USER_REGISTERED, i, j;
	contact_t *chi; //contact header information
	impurecord_t *impu_rec = NULL;
	struct hdr_field *h = NULL;
	// this is used to flag the IMPU as anchor for implicit set
	int first_unbarred_impu = 1;
	int is_primary_impu = 0;
	str callid = STR_NULL, path = STR_NULL;
	ucontact_t *ucontact = NULL;

	LM_DBG("updating contacts in REGISTRATION state\n");
	if(!s) {
		LM_ERR("no userdata supplied for AVP_IMS_SAR_REGISTRATION\n");
		return -1;
	}

	for(i = 0; i < (*s)->service_profiles_cnt; i++) {
		profile = &(*s)->service_profiles[i];
		for(j = 0; j < profile->public_identities_cnt; j++) {
			pi = &(profile->public_identities[j]);
			ul.lock_udomain(_d, &pi->public_identity);
			if(first_unbarred_impu && !pi->barring) {
				is_primary_impu = 1;
				first_unbarred_impu = 0;
			} else {
				is_primary_impu = 0;
			}
			if(ul.update_impurecord(_d, &pi->public_identity, 0, reg_state,
					   -1 /*do not change send sar on delete */, pi->barring,
					   is_primary_impu, s, ccf1, ccf2, ecf1, ecf2, &impu_rec)
					!= 0) {
				LM_ERR("Unable to update impurecord for <%.*s>\n",
						STR_FMT(&pi->public_identity));
				ul.unlock_udomain(_d, &pi->public_identity);
				return -1;
			}
			//here we can do something with impu_rec if we want but we must unlock when done
			//lets update the contacts
			if(update_contacts_helper(msg, impu_rec, assignment_type,
					   expires_hdr, private_identity)
					!= 0) {
				LM_ERR("Failed trying to update contacts\n");
				ul.unlock_udomain(_d, &pi->public_identity);
				return -1;
			}
			ul.unlock_udomain(_d, &pi->public_identity);
		}
	}
	/* if we were successful up to this point, then we need to copy the contacts
	 * from main impu record (asserted IMPU) into the register response
	 */
	ul.lock_udomain(_d, public_identity);
	if(ul.get_impurecord(_d, public_identity, &impu_rec) != 0) {
		LM_ERR("Error, we should have a record after registration\n");
		ul.unlock_udomain(_d, public_identity);
		return -1;
	}
	//now build the contact buffer to be include in the reply message and unlock
	build_contact(impu_rec, contact_header, 0, gruu_requested(msg));
	build_p_associated_uri(*s);

	for(h = msg->contact; h; h = h->next) {
		if(h->type == HDR_CONTACT_T && h->parsed) {
			for(chi = ((contact_body_t *)h->parsed)->contacts; chi;
					chi = chi->next) {
				if(ul.get_ucontact(&chi->uri, &callid, &path, 0, &ucontact)
						!= 0) {
					LM_DBG("Contact does not exist <%.*s>\n",
							STR_FMT(&chi->uri));
					ul.unlock_udomain(_d, public_identity);
					return -1;
				}
				event_reg(0, impu_rec, ucontact,
						IMS_REGISTRAR_CONTACT_REGISTERED, 0, 0, &chi->uri, 0,
						0);
				ul.release_ucontact(ucontact);
			}
		}
	}

	ul.unlock_udomain(_d, public_identity);
	return 1;
}

/* TS 24.229 5.4.1.4.1: establish the contact/flow association and apply
 * the security procedures for the authentication mechanism in use. As before,
 * the calling route must authenticate and authorize the REGISTER as required.
 * Reject a known IMPI mismatch. Missing credential or stored IMPI data alone
 * is not a mismatch and does not prove ownership; preserve the existing
 * Contact/IMPU association checks without guessing an IMPI from the record. */
static int dereg_impi_compatible(ucontact_t *c, str *impi)
{
	return !impi || !impi->s || impi->len <= 0 || !c->private_identity.s
		   || c->private_identity.len <= 0
		   || STR_EQ(c->private_identity, *impi);
}

/* The contact slot must be locked. Even without a request IMPI, do not remove
 * a retained binding whose stored identity changed after selection. */
static int dereg_contact_unchanged(dereg_contact_t *dereg)
{
	str *stored = &dereg->binding->private_identity;

	if(dereg->private_identity.len > 0)
		return stored->s && STR_EQ(*stored, dereg->private_identity);
	return !stored->s || stored->len <= 0;
}

/* The IMPU's domain slot must be locked when following these links. */
static int dereg_contact_linked(impurecord_t *r, ucontact_t *c)
{
	impu_contact_t *link;

	for(link = r->linked_contacts.head; link; link = link->next) {
		if(link->contact == c)
			return 1;
	}
	return 0;
}

static void free_dereg_contacts(dereg_contact_t *dereg, int count)
{
	int k;

	for(k = 0; k < count; k++) {
		if(dereg[k].private_identity.s)
			pkg_free(dereg[k].private_identity.s);
		ul.release_ucontact(dereg[k].binding);
	}
	if(dereg)
		pkg_free(dereg);
}

/* Build one removal list while the requested IMPU's domain slot is locked.
 * Retain each matching binding, rather than looking its URI up again later.
 * Contact validity and ownership are read under the existing contact lock;
 * the same checks are repeated there when committing the removal. */
static int get_dereg_contacts(struct sip_msg *msg, impurecord_t *r, str *impi,
		dereg_contact_t **dereg)
{
	struct hdr_field *h;
	contact_t *chi;
	ucontact_t *c;
	str callid = STR_NULL, path = STR_NULL;
	int n = 0, k = 0, i, valid;
	const char *skip_reason;

	*dereg = NULL;
	if(!impi || !impi->s || impi->len <= 0)
		LM_DBG("No credential IMPI for de-registration; using the existing "
			   "Contact/IMPU association checks\n");
	for(h = msg->contact; h; h = h->next) {
		if(h->type == HDR_CONTACT_T && h->parsed) {
			for(chi = ((contact_body_t *)h->parsed)->contacts; chi;
					chi = chi->next)
				n++;
		}
	}
	if(n == 0)
		return 0;
	*dereg = (dereg_contact_t *)pkg_malloc(n * sizeof(**dereg));
	if(!*dereg) {
		PKG_MEM_ERROR;
		return -1;
	}
	memset(*dereg, 0, n * sizeof(**dereg));
	get_act_time();
	for(h = msg->contact; h; h = h->next) {
		if(h->type != HDR_CONTACT_T || !h->parsed)
			continue;
		for(chi = ((contact_body_t *)h->parsed)->contacts; chi;
				chi = chi->next) {
			if(ul.get_ucontact(&chi->uri, &callid, &path, 0, &c) != 0) {
				LM_DBG("Contact <%.*s> not found for de-registration, "
					   "skipped\n",
						STR_FMT(&chi->uri));
				continue;
			}
			ul.lock_contact_slot_i(c->sl);
			skip_reason = NULL;
			if(!dereg_contact_linked(r, c))
				skip_reason = "not linked to the requested IMPU";
			else if(!VALID_CONTACT(c, act_time))
				skip_reason = "expired or inactive binding";
			else if(!dereg_impi_compatible(c, impi))
				skip_reason = "different private identity";
			valid = (skip_reason == NULL);
			for(i = 0; i < k && (*dereg)[i].binding != c; i++)
				;
			if(valid && i == k) {
				if(c->private_identity.s && c->private_identity.len > 0) {
					if(pkg_str_dup(&(*dereg)[k].private_identity,
							   &c->private_identity)
							< 0) {
						ul.unlock_contact_slot_i(c->sl);
						ul.release_ucontact(c);
						free_dereg_contacts(*dereg, k);
						*dereg = NULL;
						return -1;
					}
				} else {
					LM_DBG("Binding <%.*s> has no stored IMPI; using the "
						   "existing Contact/IMPU association checks\n",
							STR_FMT(&chi->uri));
				}
			}
			ul.unlock_contact_slot_i(c->sl);
			if(!valid || i != k) {
				LM_DBG("Contact <%.*s> excluded from de-registration: %s\n",
						STR_FMT(&chi->uri),
						valid ? "duplicate binding" : skip_reason);
				ul.release_ucontact(c);
				continue;
			}
			(*dereg)[k].request = chi;
			(*dereg)[k++].binding = c;
		}
	}
	if(k == 0) {
		pkg_free(*dereg);
		*dereg = NULL;
	}
	return k;
}

/* The header was allocated for the full selection before any binding changed.
 * Compact its already formatted Contact values if commit-time revalidation
 * dropped a binding. This cannot allocate after the first removal. */
static void compact_dereg_reply(
		contact_for_header_t *header, dereg_contact_t *dereg, int count)
{
	char *p = header->buf + sizeof("Contact: ") - 1;
	int k;

	for(k = 0; k < count; k++) {
		if(k) {
			memcpy(p, ", ", 2);
			p += 2;
		}
		memmove(p, header->buf + dereg[k].reply_offset, dereg[k].reply_len);
		p += dereg[k].reply_len;
	}
	memcpy(p, CRLF, CRLF_LEN);
	header->data_len = p + CRLF_LEN - header->buf;
}

static int update_contacts_sar_user_deregistration(struct sip_msg *msg,
		udomain_t *_d, str *public_identity, str *private_identity,
		int assignment_type, ims_subscription **s, str *ccf1, str *ccf2,
		str *ecf1, str *ecf2, contact_for_header_t **contact_header,
		int expires_hdr)
{
	int reg_state = IMS_USER_REGISTERED;
	impurecord_t *impu_rec = NULL, *tmp_impu_rec = NULL;
	ims_subscription *subscription = NULL;
	ims_service_profile *profile;
	ims_public_identity *pi;
	contact_t *chi;
	dereg_contact_t *dereg = NULL;
	int num_dereg = 0, num_explicit_dereg_contact = 0;
	int k, kept, build_reply, old_len, i, j, current, remaining;
	int sos, ret = -1;
	qvalue_t qvalue;
	str *explicit_dereg_contact = NULL;
	ucontact_t *ucontact;

	/* Keep this IMPU's links stable through selection, preparation and commit.
	 * Contact locks are taken one at a time, always after the domain lock. */
	ul.lock_udomain(_d, public_identity);
	if(ul.get_impurecord(_d, public_identity, &impu_rec) != 0) {
		LM_DBG("No record for <%.*s> on explicit de-registration\n",
				STR_FMT(public_identity));
		ret = 3;
		goto unlock_domain;
	}
	num_dereg = get_dereg_contacts(msg, impu_rec, private_identity, &dereg);
	if(num_dereg < 0) {
		num_dereg = 0;
		goto unlock_domain;
	}
	if(num_dereg == 0) {
		ret = 3;
		goto unlock_domain;
	}
	LM_DBG("Selected %d binding(s) of <%.*s> for de-registration\n", num_dereg,
			STR_FMT(public_identity));
	build_reply = (*contact_header == NULL);

	/* Prepare the reply and NOTIFY URI list before changing a binding.
	 * Later SAR/transaction errors remain the existing save() lifecycle. */
	for(k = 0; k < num_dereg; k++) {
		chi = dereg[k].request;
		if(calc_contact_q(chi->q, &qvalue) != 0) {
			LM_ERR("error on <%.*s>\n", STR_FMT(&chi->uri));
			goto unlock_domain;
		}
		sos = cscf_get_sos_uri_param(chi->uri);
		if(sos < 0) {
			LM_ERR("Error checking emergency contact <%.*s>\n",
					STR_FMT(&chi->uri));
			goto unlock_domain;
		}
		calc_contact_expires(chi, expires_hdr, sos);
		if(build_reply) {
			old_len = *contact_header ? (*contact_header)->data_len : 0;
			if(build_expired_contact(chi, contact_header) < 0) {
				LM_ERR("Error adding <%.*s> to the 200 OK\n",
						STR_FMT(&chi->uri));
				goto unlock_domain;
			}
			dereg[k].reply_offset = old_len ? old_len : sizeof("Contact: ") - 1;
			dereg[k].reply_len = (*contact_header)->data_len
								 - dereg[k].reply_offset - CRLF_LEN;
		}
	}
	if(store_explicit_dereg_contact(dereg, num_dereg, &explicit_dereg_contact,
			   &num_explicit_dereg_contact)
			< 0) {
		LM_ERR("Error preparing de-registration URI list for <%.*s>\n",
				STR_FMT(public_identity));
		goto unlock_domain;
	}

	/* A related IMPU can share a contact and change it during preparation.
	 * Revalidate the retained object under its slot lock at the state change.
	 * Compact the same list; no allocation or URI lookup is needed here. */
	kept = 0;
	for(k = 0; k < num_dereg; k++) {
		ucontact = dereg[k].binding;
		ul.lock_contact_slot_i(ucontact->sl);
		get_act_time();
		current = dereg_contact_linked(impu_rec, ucontact)
				  && VALID_CONTACT(ucontact, act_time)
				  && dereg_impi_compatible(ucontact, private_identity)
				  && dereg_contact_unchanged(&dereg[k]);
		if(current) {
			ucontact->state = CONTACT_DELETE_PENDING;
			dereg[kept] = dereg[k];
			explicit_dereg_contact[kept++] = explicit_dereg_contact[k];
		}
		ul.unlock_contact_slot_i(ucontact->sl);
		if(!current) {
			LM_DBG("Binding <%.*s> changed before de-registration, skipped\n",
					STR_FMT(&dereg[k].request->uri));
			if(dereg[k].private_identity.s)
				pkg_free(dereg[k].private_identity.s);
			ul.release_ucontact(ucontact);
		}
	}
	if(kept && kept != num_dereg && build_reply)
		compact_dereg_reply(*contact_header, dereg, kept);
	num_dereg = num_explicit_dereg_contact = kept;
	if(kept == 0) {
		ret = 3;
		goto unlock_domain;
	}
	if(!ue_unsubscribe_on_dereg) {
		for(k = 0; k < num_dereg; k++)
			clean_watchers(_d, public_identity, NULL, dereg[k].binding);
	}
	/* The existing aggregate-contact SAR decision is unchanged. */
	remaining = get_number_of_valid_contacts(impu_rec);
	LM_DBG("After de-registration, IMPU <%.*s> has %d valid binding(s)\n",
			STR_FMT(public_identity), remaining);
	ret = remaining > 0 ? 1 : 2;
	subscription = impu_rec->s;
	if(subscription) {
		ul.lock_subscription(subscription);
		subscription->ref_count++;
		ul.unlock_subscription(subscription);
	} else {
		LM_WARN("subscription is null, continuing without de-registering "
				"implicit set\n");
	}
	ul.unlock_udomain(_d, public_identity);

	if(subscription) {
		for(i = 0; i < subscription->service_profiles_cnt; i++) {
			profile = &subscription->service_profiles[i];
			for(j = 0; j < profile->public_identities_cnt; j++) {
				pi = &profile->public_identities[j];
				ul.lock_udomain(_d, &pi->public_identity);
				if(ul.get_impurecord(_d, &pi->public_identity, &tmp_impu_rec)
						!= 0) {
					LM_DBG("No local record for implicit identity <%.*s>, "
						   "de-registration skipped\n",
							STR_FMT(&pi->public_identity));
					ul.unlock_udomain(_d, &pi->public_identity);
					continue;
				}
				LM_DBG("Processing implicit de-registration of IMPU <%.*s>\n",
						STR_FMT(&pi->public_identity));
				for(k = 0; k < num_dereg; k++) {
					ucontact = dereg[k].binding;
					ul.lock_contact_slot_i(ucontact->sl);
					current =
							dereg_contact_linked(tmp_impu_rec, ucontact)
							&& dereg_impi_compatible(ucontact, private_identity)
							&& dereg_contact_unchanged(&dereg[k])
							&& (ucontact->state == CONTACT_DELETE_PENDING
									|| ucontact->state == CONTACT_DELETED);
					ul.unlock_contact_slot_i(ucontact->sl);
					if(!current) {
						LM_DBG("Binding <%.*s> no longer eligible for implicit "
							   "de-registration of <%.*s>, skipped\n",
								STR_FMT(&dereg[k].request->uri),
								STR_FMT(&pi->public_identity));
						continue;
					}
					if(!ue_unsubscribe_on_dereg)
						clean_watchers(
								_d, &pi->public_identity, NULL, ucontact);
					notify_subscribers(tmp_impu_rec, ucontact,
							explicit_dereg_contact, num_explicit_dereg_contact,
							IMS_REGISTRAR_CONTACT_UNREGISTERED);
					ul.lock_contact_slot_i(ucontact->sl);
					if(ucontact->state == CONTACT_DELETE_PENDING
							&& dereg_impi_compatible(ucontact, private_identity)
							&& dereg_contact_unchanged(&dereg[k]))
						ucontact->state = CONTACT_DELETED;
					ul.unlock_contact_slot_i(ucontact->sl);
				}
				remaining = get_number_of_valid_contacts(tmp_impu_rec);
				LM_DBG("After implicit de-registration, IMPU <%.*s> has %d "
					   "valid binding(s)\n",
						STR_FMT(&pi->public_identity), remaining);
				if(remaining == 0
						&& ul.update_impurecord(_d, 0, tmp_impu_rec, reg_state,
								   0 /* do not send SAR on delete */, -1, 0, 0,
								   0, 0, 0, 0, &tmp_impu_rec)
								   != 0)
					LM_ERR("Unable to update explicit impurecord for <%.*s>\n",
							STR_FMT(&pi->public_identity));
				ul.unlock_udomain(_d, &pi->public_identity);
			}
		}
		ul.lock_subscription(subscription);
		subscription->ref_count--;
		ul.unlock_subscription(subscription);
	}
	if(ret == 2) {
		ul.lock_udomain(_d, public_identity);
		if(ul.update_impurecord(_d, public_identity, 0, reg_state,
				   0 /* do not send SAR on delete */, -1, 0, 0, 0, 0, 0, 0,
				   &tmp_impu_rec)
				!= 0)
			LM_ERR("Unable to update explicit impurecord for <%.*s>\n",
					STR_FMT(public_identity));
		ul.unlock_udomain(_d, public_identity);
	}
	goto done;

unlock_domain:
	ul.unlock_udomain(_d, public_identity);
done:
	if(ret == 3)
		LM_DBG("No associated live binding selected for de-registration of "
			   "<%.*s>\n",
				STR_FMT(public_identity));
	if(explicit_dereg_contact)
		shm_free(explicit_dereg_contact);
	free_dereg_contacts(dereg, num_dereg);
	return ret;
}

static int update_contacts_sar_re_registration(struct sip_msg *msg,
		udomain_t *_d, str *public_identity, str *private_identity,
		int assignment_type, ims_subscription **s, str *ccf1, str *ccf2,
		str *ecf1, str *ecf2, contact_for_header_t **contact_header,
		int expires_hdr)
{
	int reg_state = IMS_USER_REGISTERED, i, j;
	impurecord_t *impu_rec = NULL;
	ims_public_identity *pi = NULL;
	ims_subscription *subscription = 0;
	contact_t *chi; //contact header information
	str callid = STR_NULL, path = STR_NULL;
	ucontact_t *ucontact = NULL;
	struct hdr_field *h = NULL;

	/* first update all the implicit IMPU based on the existing IMPUs subscription
	 * then, once done with the implicits, update the explicit with the new subscription data
	 */
	LM_DBG("updating contacts in RE-REGISTRATION state\n");
	ul.lock_udomain(_d, public_identity);
	if(ul.get_impurecord(_d, public_identity, &impu_rec) != 0) {
		LM_ERR("No IMPU record fond for re-registration, aborting\n");
		ul.unlock_udomain(_d, public_identity);
		return -1;
	}

	if(update_contacts_helper(
			   msg, impu_rec, assignment_type, expires_hdr, private_identity)
			!= 0) { //update the contacts for the explicit IMPU
		LM_ERR("Failed trying to update contacts for re-registration\n");
		ul.unlock_udomain(_d, public_identity);
		return -1;
	}
	//build the contact buffer for the exact registered contact for reply on explicit IMPU
	build_contact(impu_rec, contact_header,
			skip_multiple_bindings_on_reg_resp == 1 ? msg : 0,
			gruu_requested(msg));
	build_p_associated_uri(impu_rec->s);

	subscription = impu_rec->s;
	if(!subscription) {
		LM_ERR("No subscriber info associated with <%.*s>, not doing any "
			   "implicit re-registrations\n",
				STR_FMT(&impu_rec->public_identity));
		//update the new subscription infor for the explicit IMPU
		if(ul.update_impurecord(_d, public_identity, 0, reg_state,
				   -1 /*do not change send sar on delete */,
				   0 /*this is explicit so barring must be 0*/, 0, s, ccf1,
				   ccf2, ecf1, ecf2, &impu_rec)
				!= 0) {
			LM_ERR("Unable to update explicit impurecord for <%.*s>\n",
					STR_FMT(public_identity));
		}
		build_contact(impu_rec, contact_header,
				skip_multiple_bindings_on_reg_resp == 1 ? msg : 0,
				gruu_requested(msg));
		goto done;
	}

	ul.lock_subscription(subscription);
	subscription->ref_count++;
	LM_DBG("ref count after add is now %d\n", subscription->ref_count);
	ul.unlock_subscription(subscription);
	ul.unlock_udomain(_d, public_identity);

	//now update the implicit set
	for(i = 0; i < subscription->service_profiles_cnt; i++) {
		for(j = 0; j < subscription->service_profiles[i].public_identities_cnt;
				j++) {
			pi = &(subscription->service_profiles[i].public_identities[j]);

			if(memcmp(public_identity->s, pi->public_identity.s,
					   public_identity->len)
					== 0) { //we don't need to update the explicit IMPU
				LM_DBG("Ignoring explicit identity <%.*s>, updating later\n",
						STR_FMT(public_identity));
				continue;
			}
			ul.lock_udomain(_d, &pi->public_identity);

			//update the implicit IMPU with the new data
			if(ul.update_impurecord(_d, &pi->public_identity, 0, reg_state,
					   -1 /*do not change send sar on delete */, pi->barring, 0,
					   s, ccf1, ccf2, ecf1, ecf2, &impu_rec)
					!= 0) {
				LM_ERR("Unable to update implicit impurecord for <%.*s>, "
					   "continuing\n",
						STR_FMT(&pi->public_identity));
				ul.unlock_udomain(_d, &pi->public_identity);
				continue;
			}

			//update the contacts for the explicit IMPU
			if(update_contacts_helper(msg, impu_rec, assignment_type,
					   expires_hdr, private_identity)
					!= 0) {
				LM_ERR("Failed trying to update contacts for re-registration "
					   "of implicit IMPU <%.*s>, continuing\n",
						STR_FMT(&pi->public_identity));
				ul.unlock_udomain(_d, &pi->public_identity);
				continue;
			}
			ul.unlock_udomain(_d, &pi->public_identity);
		}
	}
	ul.lock_subscription(subscription);
	subscription->ref_count--;
	LM_DBG("ref count after sub is now %d\n", subscription->ref_count);
	ul.unlock_subscription(subscription);

	ul.lock_udomain(_d, public_identity);
	//finally we update the explicit IMPU record with the new data
	if(ul.update_impurecord(_d, public_identity, 0, reg_state,
			   -1 /*do not change send sar on delete */,
			   0 /*this is explicit so barring must be 0*/, 0, s, ccf1, ccf2,
			   ecf1, ecf2, &impu_rec)
			!= 0) {
		LM_ERR("Unable to update explicit impurecord for <%.*s>\n",
				STR_FMT(public_identity));
	}

	for(h = msg->contact; h; h = h->next) {
		if(h->type == HDR_CONTACT_T && h->parsed) {
			for(chi = ((contact_body_t *)h->parsed)->contacts; chi;
					chi = chi->next) {
				if(ul.get_ucontact(&chi->uri, &callid, &path, 0, &ucontact)
						!= 0) {
					LM_DBG("Contact does not exist <%.*s>\n",
							STR_FMT(&chi->uri));
					ul.unlock_udomain(_d, public_identity);
					return -1;
				}
				event_reg(0, impu_rec, ucontact,
						IMS_REGISTRAR_CONTACT_REFRESHED, 0, 0, &chi->uri, 0, 0);
				ul.release_ucontact(ucontact);
			}
		}
	}
done:
	ul.unlock_udomain(_d, public_identity);
	return 1;
}

/*!
 * TS 23.380 4.6.2 restoration information, the other half: give the restored
 * Contact and its Path a binding in usrloc the way a REGISTER would, so a
 * terminating request finds someone to deliver to instead of falling back to
 * unregistered-service handling.
 *
 * The Contact is the header field value backed up at REGISTER, parameters
 * included (TS 29.229 6.3.48), so feature tags, q, methods and the expires
 * the REGISTER asked for all come back with it - see
 * build_restoration_contact(). The expiry is counted from now, as the time of
 * that REGISTER was not backed up: the restored binding can outlive the UE's
 * by up to one registration period, never the other way round, so the UE's
 * own re-REGISTER always arrives before usrloc would expire it and have the
 * user de-registered at the HSS.
 *
 * CSeq was not backed up and the Call-ID may not have been (both optional in
 * Restoration-Info); a missing Call-ID is replaced with restoration_callid,
 * which update_contacts_helper() knows to supersede with the UE's own.
 *
 * A binding the S-CSCF still holds is the UE's, and newer than the backup: it
 * is only linked to impu_rec, never overwritten. One that has lapsed is
 * refreshed from the backup.
 * @returns 0 on success, -1 on error
 */
static int restore_ucontact(
		struct sip_msg *_m, impurecord_t *impu_rec, restoration_info_t *ri)
{
	static str no_ua = str_init("n/a");
	ucontact_info_t ci;
	struct ucontact *ucontact = NULL;
	contact_t *c = NULL;
	str value = ri->contact;
	int sl, sos, ret = -1;

	if(parse_contacts(&value, &c) < 0 || !c || c->uri.len < 3) {
		LM_ERR("invalid restored contact <%.*s>\n", ri->contact.len,
				ri->contact.s);
		goto done;
	}

	memset(&ci, 0, sizeof(ucontact_info_t));
	ci.callid = ri->callid.len ? &ri->callid : &restoration_callid;
	ci.cseq = 0;
	if(calc_contact_q(c->q, &ci.q) < 0) {
		LM_ERR("invalid q in restored contact <%.*s>\n", c->uri.len, c->uri.s);
		goto done;
	}
	sos = cscf_get_sos_uri_param(c->uri);
	ci.expires = calc_contact_expires(c, -1, sos > 0 ? sos : 0);
	ci.methods = ALL_METHODS;
	if(c->methods && parse_methods(&c->methods->body, &ci.methods) < 0) {
		LM_ERR("invalid methods in restored contact <%.*s>\n", c->uri.len,
				c->uri.s);
		goto done;
	}
	if(c->received)
		ci.received = c->received->body;
	ci.params = c->params;
	ci.user_agent = &no_ua;
	ci.private_identity = &ri->impi;
	ci.sock = _m ? _m->rcv.bind_address : 0;
	ci.path = &ri->path;

	if(ul.get_ucontact(&c->uri, ci.callid, ci.path, ci.cseq, &ucontact) != 0) {
		LM_DBG("restoring contact <%.*s> for IMPU <%.*s>\n", c->uri.len,
				c->uri.s, impu_rec->public_identity.len,
				impu_rec->public_identity.s);
		if(ul.insert_ucontact(impu_rec, &c->uri, &ci, &ucontact) != 0) {
			LM_ERR("Error restoring contact <%.*s>\n", c->uri.len, c->uri.s);
			goto done;
		}
		ret = 0;
		goto done;
	}

	sl = ucontact->sl;
	ul.lock_contact_slot_i(sl);
	get_act_time();
	if(VALID_CONTACT(ucontact, act_time)) {
		LM_DBG("contact <%.*s> still bound - linking it to IMPU <%.*s> "
			   "without touching it\n",
				c->uri.len, c->uri.s, impu_rec->public_identity.len,
				impu_rec->public_identity.s);
		ret = ul.link_contact_to_impu(impu_rec, ucontact, 1) == 0 ? 0 : -1;
	} else {
		LM_DBG("refreshing lapsed contact <%.*s> from restoration info\n",
				c->uri.len, c->uri.s);
		ucontact->state = CONTACT_VALID;
		ucontact->created = time(NULL);
		ucontact->first_cseq = ci.cseq;
		ret = ul.update_ucontact(impu_rec, ucontact, &ci) == 0 ? 0 : -1;
	}
	if(ret != 0)
		LM_ERR("Error restoring contact <%.*s>\n", c->uri.len, c->uri.s);
	ul.unlock_contact_slot_i(sl);
	ul.release_ucontact(ucontact);

done:
	if(c)
		free_contacts(&c);
	return ret;
}

/*!
 * Store the profile a script-sent SAR (assign_server()) downloaded, for every
 * IMPU in it.
 *
 * Restoration information comes back only for an identity the HSS holds as
 * registered (TS 29.228 6.1.2.1), which TS 23.380 4.3.2/4.4.2 have the S-CSCF
 * serve as registered, whichever type asked: the IMPU becomes
 * IMPU_REGISTERED and the backed-up contact is bound to it. Without it:
 *  - UNREGISTERED_USER: IMPU_UNREGISTERED, as the HSS now has it.
 *  - NO_ASSIGNMENT: the HSS changed nothing, so neither does this. An IMPU
 *    already in usrloc keeps its state and bindings and only has its profile
 *    refreshed; one that is not is stored IMPU_UNREGISTERED - which is also
 *    what the usrloc timer makes of any record without a valid contact.
 */
static int update_contacts_sar_script(struct sip_msg *msg, udomain_t *_d,
		int assignment_type, ims_subscription **s, str *ccf1, str *ccf2,
		str *ecf1, str *ecf2, restoration_info_t *ri)
{
	int i, j;
	impurecord_t *impu_rec = NULL;
	ims_public_identity *pi = NULL;
	int restore = ri && ri->contact.len && ri->path.len;
	int reg_state;
	int first_unbarred_impu = 1;
	int is_primary_impu = 0;

	LM_DBG("updating contacts for %s%s\n",
			assignment_type == AVP_IMS_SAR_NO_ASSIGNMENT ? "NO_ASSIGNMENT"
														 : "UNREGISTERED_USER",
			restore ? " with restoration information" : "");
	for(i = 0; i < (*s)->service_profiles_cnt; i++)
		for(j = 0; j < (*s)->service_profiles[i].public_identities_cnt; j++) {
			pi = &((*s)->service_profiles[i].public_identities[j]);
			ul.lock_udomain(_d, &pi->public_identity);
			if(ul.get_impurecord(_d, &pi->public_identity, &impu_rec) != 0)
				impu_rec = NULL;
			if(restore)
				reg_state = IMPU_REGISTERED;
			else if(assignment_type == AVP_IMS_SAR_NO_ASSIGNMENT && impu_rec)
				reg_state = impu_rec->reg_state;
			else
				reg_state = IMPU_UNREGISTERED;
			/* as on registration: the first unbarred identity is the
			 * anchor of the set, the one the SAR is sent for when the
			 * record ends (only used when the record is created here) */
			if(first_unbarred_impu && !pi->barring) {
				is_primary_impu = 1;
				first_unbarred_impu = 0;
			} else {
				is_primary_impu = 0;
			}
			if(ul.update_impurecord(_d, &pi->public_identity, impu_rec,
					   reg_state, -1 /*do not change send sar on delete */,
					   pi->barring, is_primary_impu, s, ccf1, ccf2, ecf1, ecf2,
					   &impu_rec)
					!= 0) {
				LM_ERR("Unable to update impurecord for <%.*s>\n",
						STR_FMT(&pi->public_identity));
				ul.unlock_udomain(_d, &pi->public_identity);
				return -1;
			}
			if(restore && restore_ucontact(msg, impu_rec, ri) != 0) {
				ul.unlock_udomain(_d, &pi->public_identity);
				return -1;
			}
			ul.unlock_udomain(_d, &pi->public_identity);
		}
	return 1;
}

/**
 *
 * @param msg
 * @param _d
 * @param public_identity
 * @param assignment_type
 * @param s
 * @param ccf1
 * @param ccf2
 * @param ecf1
 * @param ecf2
 * @param contact_header
 * @return  1 - success(contacts left) - unregistered contacts and remaining contacts in contact buffer for reply message
 *          2 - success(no contacts left)
 *          <=0 - on failure
 */

int update_contacts(struct sip_msg *msg, udomain_t *_d, str *public_identity,
		str *private_identity, int assignment_type, ims_subscription **s,
		str *ccf1, str *ccf2, str *ecf1, str *ecf2,
		contact_for_header_t **contact_header, restoration_info_t *ri)
{
	int expires_hdr = -1; //by default registration doesn't expire
	int ret = -1;

	if(msg) {
		//get the expires from the main body of the sip message (global)
		expires_hdr = cscf_get_expires_hdr(msg, 0);
	}

	switch(assignment_type) {
		case AVP_IMS_SAR_REGISTRATION:
			ret = update_contacts_sar_registration(msg, _d, public_identity,
					private_identity, assignment_type, s, ccf1, ccf2, ecf1,
					ecf2, contact_header, expires_hdr);
			break;
		case AVP_IMS_SAR_RE_REGISTRATION:
			ret = update_contacts_sar_re_registration(msg, _d, public_identity,
					private_identity, assignment_type, s, ccf1, ccf2, ecf1,
					ecf2, contact_header, expires_hdr);
			break;
		case AVP_IMS_SAR_USER_DEREGISTRATION:
		case AVP_IMS_SAR_USER_DEREGISTRATION_STORE_SERVER_NAME:
			ret = update_contacts_sar_user_deregistration(msg, _d,
					public_identity, private_identity, assignment_type, s, ccf1,
					ccf2, ecf1, ecf2, contact_header, expires_hdr);
			break;
		case AVP_IMS_SAR_UNREGISTERED_USER:
		case AVP_IMS_SAR_NO_ASSIGNMENT:
			ret = update_contacts_sar_script(
					msg, _d, assignment_type, s, ccf1, ccf2, ecf1, ecf2, ri);
			break;
		default:
			LM_ERR("unimplemented assignment_type[%d] when trying to update "
				   "contacts\n",
					assignment_type);
	}
	return ret;
}

int assign_server_unreg(
		struct sip_msg *_m, char *str1, str *direction, char *route)
{
	return assign_server_type(
			_m, str1, direction, route, AVP_IMS_SAR_UNREGISTERED_USER);
}

/*!
 * A SAR on behalf of a request other than REGISTER, resumed in the async route
 * with $avp(saa_return_code) set. Only the types that download a profile
 * without the S-CSCF owning any binding change are accepted:
 *  - UNREGISTERED_USER: the served user is unregistered here, and the HSS is
 *    told so (TS 29.228 6.1.2.1). The profile is stored IMPU_UNREGISTERED.
 *  - NO_ASSIGNMENT: the profile is fetched and nothing changes at the HSS -
 *    the HSS refuses it with DIAMETER_UNABLE_TO_COMPLY if another S-CSCF is
 *    assigned (TS 23.380 4.4.2), which is how an S-CSCF that lost its data
 *    restores it for an originating request.
 * Either answer may carry restoration information, for a user the HSS holds
 * as registered: the profile is then stored IMPU_REGISTERED with the backed-up
 * binding (update_contacts_sar_script()).
 * REGISTRATION and RE_REGISTRATION are save()'s, and the de-registration types
 * have to move usrloc with them, which a script-initiated SAR does not do.
 */
int assign_server_type(struct sip_msg *_m, char *str1, str *direction,
		char *route, int assignment_type)
{
	str private_identity = {0, 0}, public_identity = {0, 0};
	int data_available = AVP_IMS_SAR_USER_DATA_NOT_AVAILABLE;
	int require_user_data = 1;
	rerrno = R_FINE;
	tm_cell_t *t = 0;
	str route_name;

	saved_transaction_t *saved_t;
	cfg_action_t *cfg_action;
	enum cscf_dialog_direction dir = CSCF_MOBILE_UNKNOWN;
	int ret;

	udomain_t *_d = (udomain_t *)str1;

	if(assignment_type != AVP_IMS_SAR_UNREGISTERED_USER
			&& assignment_type != AVP_IMS_SAR_NO_ASSIGNMENT) {
		LM_ERR("assignment type %d cannot be sent from the script\n",
				assignment_type);
		return -1;
	}

	if(fixup_get_svalue(_m, (gparam_t *)route, &route_name) != 0) {
		LM_ERR("no async route block for assign_server\n");
		return -1;
	}

	LM_DBG("Looking for route block [%.*s]\n", route_name.len, route_name.s);
	int ri = route_get(&main_rt, route_name.s);
	if(ri < 0) {
		LM_ERR("unable to find route block [%.*s]\n", route_name.len,
				route_name.s);
		return -1;
	}
	cfg_action = main_rt.rlist[ri];
	if(cfg_action == NULL) {
		LM_ERR("empty action lists in route block [%.*s]\n", route_name.len,
				route_name.s);
		return -1;
	}

	LM_DBG("Assigning server (type %d) for direction [%.*s]\n", assignment_type,
			direction->len, direction->s);

	dir = cscf_get_dialog_direction(direction->s);
	switch(dir) {
		case CSCF_MOBILE_ORIGINATING:
			public_identity = cscf_get_asserted_identity(_m, 0);
			break;
		case CSCF_MOBILE_TERMINATING:
			public_identity = cscf_get_public_identity_from_requri(_m);
			break;
		default:
			LM_ERR("Bad dialog direction [%.*s]\n", direction->len,
					direction->s);
			rerrno = R_SAR_FAILED;
			goto error;
	}

	if(!public_identity.s || public_identity.len <= 0) {
		LM_ERR("No public identity\n");
		rerrno = R_SAR_FAILED;
		goto error;
	}

	data_available = AVP_IMS_SAR_USER_DATA_NOT_AVAILABLE; //TODO: check this


	//before we send lets suspend the transaction
	t = tmb.t_gett();
	if(t == NULL || t == T_UNDEFINED) {
		if(tmb.t_newtran(_m) < 0) {
			LM_ERR("cannot create the transaction for SAR async\n");
			rerrno = R_SAR_FAILED;
			goto error;
		}
		t = tmb.t_gett();
		if(t == NULL || t == T_UNDEFINED) {
			LM_ERR("cannot lookup the transaction\n");
			rerrno = R_SAR_FAILED;
			goto error;
		}
	}

	saved_t = shm_malloc(sizeof(saved_transaction_t));
	if(!saved_t) {
		LM_ERR("no more memory trying to save transaction state\n");
		rerrno = R_SAR_FAILED;
		goto error;
	}
	memset(saved_t, 0, sizeof(saved_transaction_t));
	saved_t->act = cfg_action;

	saved_t->expires = 1; //not a dereg as this is server_assign_unreg
	saved_t->require_user_data = require_user_data;
	saved_t->sar_assignment_type = assignment_type;
	saved_t->script_assignment = 1;
	saved_t->domain = (udomain_t *)_d;

	saved_t->contact_header = 0;

	LM_DBG("Setting default AVP return code used for async callbacks to "
		   "default as ERROR \n");
	create_return_code(CSCF_RETURN_ERROR);

	LM_DBG("Suspending SIP TM transaction\n");
	if(tmb.t_suspend(_m, &saved_t->tindex, &saved_t->tlabel) != 0) {
		LM_ERR("failed to suspend the TM processing\n");
		free_saved_transaction_data(saved_t);
		rerrno = R_SAR_FAILED;
		goto error;
	}

	if(scscf_assign_server(_m, public_identity, private_identity,
			   assignment_type, data_available, saved_t)
			!= 0) {
		LM_ERR("ERR:I_MAR: Error sending SAR or SAR time-out\n");
		tmb.t_cancel_suspend(saved_t->tindex, saved_t->tlabel);
		free_saved_transaction_data(saved_t);
		rerrno = R_SAR_FAILED;
		goto error;
	}

	ret = CSCF_RETURN_BREAK;
	goto done;

error:
	update_stat(rejected_registrations, 1);
	ret = CSCF_RETURN_BREAK;
	if((is_route_type(REQUEST_ROUTE)) && (reg_send_reply(_m, 0) < 0))
		ret = CSCF_RETURN_ERROR;

done:
	if(public_identity.s && dir == CSCF_MOBILE_TERMINATING) {
		// shm_malloc in cscf_get_public_identity_from_requri
		shm_free(public_identity.s);
	}
	return ret;
}

/*!\brief
 * Process REGISTER request and save its contacts
 * 1. ensure request
 * 2. get impu, impi,realm,expiry,etc
 * 3. check expiry
 * 4. do SAR (reg,re-reg,dereg and no contacts left)
 * 5. update usrloc based on SAR results
 */
//int save(struct sip_msg* msg, udomain_t* _d) {

/*!
 * Whether impi, as cscf_get_private_identity() returned it, is the username
 * of the REGISTER's credentials. Without usable credentials that function
 * falls back to the IMPU without its scheme, the same string for every UE
 * sharing the IMPU, which then cannot tell their bindings apart: a contact is
 * only stored with an IMPI the UE presented itself.
 */
static int impi_from_credentials(struct sip_msg *msg, str *impi)
{
	struct hdr_field *h;

	for(h = msg->headers; h; h = h->next) {
		if((h->type == HDR_AUTHORIZATION_T || h->type == HDR_PROXYAUTH_T)
				&& h->parsed
				&& ((auth_body_t *)h->parsed)->digest.username.whole.s
						   == impi->s)
			return 1;
	}
	return 0;
}

/*! \brief RFC 5627 section 5.1: reject a Contact with +sip.instance that is
 * the AOR, a GRUU, or not a SIP/SIPS URI, to avoid request loops. */
static int gruu_check_contacts(struct sip_msg *msg)
{
	struct hdr_field *h;
	contact_t *c;
	struct sip_uri puri;
	struct to_body *to;
	int expires_hdr, expires;
	unsigned int exp_val;

	if(!msg || !msg->to || !msg->to->parsed)
		return 0;
	to = get_to(msg);
	if(!to || to->uri.len <= 0)
		return 0;

	expires_hdr = cscf_get_expires_hdr(msg, 0);
	for(h = msg->contact; h; h = h->next) {
		if(h->type != HDR_CONTACT_T || !h->parsed)
			continue;
		for(c = ((contact_body_t *)h->parsed)->contacts; c; c = c->next) {
			if(!c->instance)
				continue;
			expires = -1;
			if(c->expires) {
				if(str2int(&c->expires->body, &exp_val) < 0)
					continue;
				expires = (int)exp_val;
			} else if(expires_hdr >= 0) {
				expires = expires_hdr;
			} else {
				expires = 1; /* default registration: treat as non-zero */
			}
			if(expires == 0)
				continue;
			if(parse_uri(c->uri.s, c->uri.len, &puri) < 0
					|| (puri.type != SIP_URI_T && puri.type != SIPS_URI_T)) {
				rerrno = R_GRUU_CONTACT;
				return 1;
			}
			if(gruu_uri_type(&puri) != GRUU_NONE) {
				rerrno = R_GRUU_CONTACT;
				return 1;
			}
			if(cmp_uri_str(&c->uri, &to->uri) == 0) {
				rerrno = R_GRUU_CONTACT;
				return 1;
			}
		}
	}
	return 0;
}

int save(struct sip_msg *msg, char *str1, char *route, int _cflags)
{
	int expires;
	int require_user_data = 0;
	int data_available;
	contact_t *c;
	int st;
	str public_identity, private_identity, realm = {0, 0};
	str contact_impi = {0, 0};
	int sar_assignment_type = AVP_IMS_SAR_NO_ASSIGNMENT;
	str route_name;

	udomain_t *_d = (udomain_t *)str1;

	rerrno = R_FINE;
	get_act_time();

	tm_cell_t *t = 0;

	saved_transaction_t *saved_t;
	cfg_action_t *cfg_action;

	contact_for_header_t *contact_header = 0;

	if(fixup_get_svalue(msg, (gparam_t *)route, &route_name) != 0) {
		LM_ERR("no async route block for assign_server_unreg\n");
		return -1;
	}

	LM_DBG("Looking for route block [%.*s]\n", route_name.len, route_name.s);
	int ri = route_get(&main_rt, route_name.s);
	if(ri < 0) {
		LM_ERR("unable to find route block [%.*s]\n", route_name.len,
				route_name.s);
		return -1;
	}
	cfg_action = main_rt.rlist[ri];
	if(cfg_action == NULL) {
		LM_ERR("empty action lists in route block [%.*s]\n", route_name.len,
				route_name.s);
		return -1;
	}

	//check which route block we are in - if not request then we fail out.
	if(!is_route_type(REQUEST_ROUTE)) {
		LM_ERR("Should only be called in REQUEST route\n");
		rerrno = R_SAR_FAILED;
		goto error;
	}

	/* check and see that all the required headers are available and can be parsed */
	if(parse_message_for_register(msg) < 0) {
		LM_ERR("Unable to parse register message correctly\n");
		rerrno = R_SAR_FAILED;
		goto error;
	}
	/** check we have valid contacts according to IMS spec. */
	if(check_contacts(msg, &st) > 0) {
		/* rerrno is set by check_contacts() - keep it so that the
		 * UE gets the proper 4xx reply instead of 500 SAR failed */
		LM_ERR("contacts not valid for REGISTER\n");
		goto error;
	}
	if(reg_gruu_enabled && gruu_check_contacts(msg) > 0) {
		LM_ERR("Contact with +sip.instance is the AOR or a GRUU\n");
		goto error;
	}

	/* get IMPU,IMPI,realm,expires */
	public_identity = cscf_get_public_identity(msg);
	if(public_identity.len <= 0 || !public_identity.s) {
		LM_ERR("failed to extract Address Of Record\n");
		rerrno = R_SAR_FAILED;
		goto error;
	}

	if(!(_cflags & DO_NOT_USE_REALM_FOR_PRIVATE_IDENTITY)) {
		realm = cscf_get_realm_from_uri(public_identity);
		if(realm.len <= 0 || !realm.s) {
			LM_ERR("can't get realm\n");
			rerrno = R_SAR_FAILED;
			goto error;
		}
	}

	private_identity = cscf_get_private_identity(msg, realm);
	if(private_identity.len <= 0 || !private_identity.s) {
		LM_ERR("cant get private identity\n");
	} else if(impi_from_credentials(msg, &private_identity)) {
		contact_impi = private_identity;
	}

	expires = cscf_get_max_expires(msg, 0); //check all contacts for max expires
	if(expires
			!= 0) { //if <0 then no expires was found in which case we treat as reg/re-reg with default expires.
		if(is_impu_registered(_d, &public_identity)) {
			LM_DBG("preparing for SAR assignment for RE-REGISTRATION <%.*s>\n",
					public_identity.len, public_identity.s);
			sar_assignment_type = AVP_IMS_SAR_RE_REGISTRATION;
		} else {
			LM_DBG("preparing for SAR assignment for new REGISTRATION <%.*s>\n",
					public_identity.len, public_identity.s);
			sar_assignment_type = AVP_IMS_SAR_REGISTRATION;
			require_user_data = 1;
		}
	} else { //de-reg
		if(store_data_on_dereg) {
			LM_DBG("preparing for SAR assignment for DE-REGISTRATION with "
				   "storage <%.*s>\n",
					public_identity.len, public_identity.s);
			sar_assignment_type =
					AVP_IMS_SAR_USER_DEREGISTRATION_STORE_SERVER_NAME;
		} else {
			LM_DBG("preparing for SAR assignment for DE-REGISTRATION <%.*s>\n",
					public_identity.len, public_identity.s);
			sar_assignment_type = AVP_IMS_SAR_USER_DEREGISTRATION;
		}

		c = get_first_contact(msg);
		if(!c && !st) { //no contacts found - no need to do anything
			LM_ERR("no contacts found for de-registration and no star\n");
			rerrno = R_SAR_FAILED;
			goto error;
		}

		//if we get here there are contacts to deregister, BUT we only send a SAR if there are no contacts (valid) left.
		if(!st) { //if it is a star then we delete all contacts and send a SAR
			//unregister the requested contacts, if none left at the end then send a SAR, otherwise return successfully
			LM_DBG("need to unregister contacts\n");
			//lets update the contacts - we need to know if all were deleted or not for the public identity
			int res = update_contacts(msg, _d, &public_identity, &contact_impi,
					sar_assignment_type, 0, 0, 0, 0, 0, &contact_header, 0);
			if(res <= 0) {
				LM_DBG("Error processing REGISTER for de-registration\n");
				free_contact_buf(contact_header);
				contact_header = 0; /* the error reply must not use it */
				rerrno = R_SAR_FAILED;
				goto error;
			} else if(res == 3) {
				//no contact associated with the request (TS 24.229 5.4.1.4.1)
				free_contact_buf(contact_header);
				contact_header = 0; /* the error reply must not use it */
				rerrno = R_NO_BINDING;
				goto error;
			} else if(res == 2) {
				//send sar
				LM_DBG("no contacts left after explicit de-registration, doing "
					   "SAR\n");
			} else { //res=1
				//still contacts left so return success
				LM_DBG("contacts still available after deregister.... not "
					   "doing SAR\n");
				//we must send the de reged contacts in this! so we only free the contact header after sending
				//free_contact_buf(contact_header);
				rerrno = R_FINE;
				goto no_sar;
			}
		}
	}

	if(!user_data_always) {
		if(require_user_data)
			data_available = AVP_IMS_SAR_USER_DATA_NOT_AVAILABLE;
		else
			data_available = AVP_IMS_SAR_USER_DATA_ALREADY_AVAILABLE;
	} else {
		data_available = AVP_IMS_SAR_USER_DATA_NOT_AVAILABLE;
	}

	//before we send lets suspend the transaction
	t = tmb.t_gett();
	if(t == NULL || t == T_UNDEFINED) {
		if(tmb.t_newtran(msg) < 0) {
			LM_ERR("cannot create the transaction for SAR async\n");
			rerrno = R_SAR_FAILED;
			goto error;
		}
		t = tmb.t_gett();
		if(t == NULL || t == T_UNDEFINED) {
			LM_ERR("cannot lookup the transaction\n");
			rerrno = R_SAR_FAILED;
			goto error;
		}
	}

	saved_t = shm_malloc(sizeof(saved_transaction_t));
	if(!saved_t) {
		LM_ERR("no more memory trying to save transaction state\n");
		free_contact_buf(contact_header);
		contact_header = 0; /* the error reply must not use it */
		rerrno = R_SAR_FAILED;
		goto error;
	}
	memset(saved_t, 0, sizeof(saved_transaction_t));
	saved_t->act = cfg_action;

	//this is not server assign unreg - this is a save
	saved_t->expires = expires;
	saved_t->require_user_data = require_user_data;
	saved_t->sar_assignment_type = sar_assignment_type;

	saved_t->domain = _d;

	saved_t->public_identity.s = (char *)shm_malloc(public_identity.len + 1);
	if(!saved_t->public_identity.s) {
		LM_ERR("no more memory trying to save transaction state : callid\n");
		shm_free(saved_t);
		free_contact_buf(contact_header);
		contact_header = 0; /* the error reply must not use it */
		rerrno = R_SAR_FAILED;
		goto error;
	}
	memset(saved_t->public_identity.s, 0, public_identity.len + 1);
	memcpy(saved_t->public_identity.s, public_identity.s, public_identity.len);
	saved_t->public_identity.len = public_identity.len;

	if(contact_impi.len > 0
			&& shm_str_dup(&saved_t->private_identity, &contact_impi) < 0) {
		LM_ERR("no more memory trying to save transaction state : "
			   "private identity\n");
		free_saved_transaction_data(saved_t);
		free_contact_buf(contact_header);
		contact_header = 0; /* the error reply must not use it */
		rerrno = R_SAR_FAILED;
		goto error;
	}

	saved_t->contact_header = contact_header;

	create_return_code(CSCF_RETURN_ERROR);

	LM_DBG("Suspending SIP TM transaction with index [%d] and label [%d]\n",
			saved_t->tindex, saved_t->tlabel);
	if(tmb.t_suspend(msg, &saved_t->tindex, &saved_t->tlabel) != 0) {
		LM_ERR("failed to suspend the TM processing\n");
		free_saved_transaction_data(saved_t);
		contact_header = 0; /* freed with saved_t, not for the error reply */
		rerrno = R_SAR_FAILED;
		goto error;
	}

	if(scscf_assign_server(msg, public_identity, private_identity,
			   sar_assignment_type, data_available, saved_t)
			!= 0) {
		LM_ERR("ERR:I_MAR: Error sending SAR or SAR time-out\n");
		tmb.t_cancel_suspend(saved_t->tindex, saved_t->tlabel);
		free_saved_transaction_data(saved_t);
		contact_header = 0; /* freed with saved_t, not for the error reply */
		rerrno = R_SAR_FAILED;
		goto error;
	}

	return CSCF_RETURN_BREAK;

no_sar:

	update_stat(accepted_registrations, 1);

	//we must send the de reged contacts in this! so we only free the contact header after sending
	/* Only send reply upon request, not upon reply */
	if((is_route_type(REQUEST_ROUTE))
			&& (reg_send_reply(msg, contact_header) < 0)) {
		free_contact_buf(contact_header);
		return CSCF_RETURN_ERROR;
	}
	free_contact_buf(contact_header);
	return CSCF_RETURN_BREAK;

error:
	update_stat(rejected_registrations, 1);
	if((is_route_type(REQUEST_ROUTE))
			&& (reg_send_reply(msg, contact_header) < 0))
		return CSCF_RETURN_ERROR;
	return CSCF_RETURN_BREAK;
}

int unregister(struct sip_msg *_m, char *_d, char *_uri)
{
	str aor = {0, 0};
	str uri = {0, 0};

	if(fixup_get_svalue(_m, (gparam_p)_uri, &uri) != 0 || uri.len <= 0) {
		LM_ERR("invalid uri parameter\n");
		return -1;
	}

	if(extract_aor(&uri, &aor) < 0) {
		LM_ERR("failed to extract Address Of Record\n");
		return -1;
	}

	if(star((udomain_t *)_d, &aor) < 0) {
		LM_ERR("error unregistering user [%.*s]\n", aor.len, aor.s);
		return -1;
	}
	return 1;
}
