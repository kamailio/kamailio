/*
 * pua module - presence user agent module
 *
 * Copyright (C) 2006 Voice Sistem S.R.L.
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
 */


#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <libxml/parser.h>

#include "../../core/mem/mem.h"
#include "../../core/dprint.h"
#include "../../core/ut.h"
#include "../../modules/tm/tm_load.h"
#include "../../modules/tm/dlg.h"
#include "../../core/parser/msg_parser.h"
#include "../../core/parser/contact/parse_contact.h"
#include "../../core/parser/parse_from.h"
#include "../../core/parser/parse_expires.h"
#include "../../core/parser/parse_uri.h"
#include "../presence/hash.h"
#include "../../core/hashes.h"
#include "hash.h"
#include "pua.h"
#include "send_subscribe.h"
#include "pua_callback.h"
#include "event_list.h"
#include "pua_db.h"
#include "../presence/subscribe.h"

extern db_locking_t db_table_lock;

typedef struct pua_pending_unsubscribe
{
	str call_id, from_tag, to_tag;
	struct pua_pending_unsubscribe *next;
} pua_pending_unsubscribe_t;

static struct
{
	gen_lock_t lock;
	pua_pending_unsubscribe_t *head;
} *pending_unsubscribes;

int pua_subscribe_init(void)
{
	pending_unsubscribes = shm_malloc(sizeof(*pending_unsubscribes));
	if(!pending_unsubscribes) {
		SHM_MEM_ERROR;
		return -1;
	}
	memset(pending_unsubscribes, 0, sizeof(*pending_unsubscribes));
	if(!lock_init(&pending_unsubscribes->lock)) {
		LM_ERR("Cannot initialize the pending unsubscribe reservation lock\n");
		shm_free(pending_unsubscribes);
		pending_unsubscribes = NULL;
		return -1;
	}
	return 0;
}

void pua_subscribe_destroy(void)
{
	pua_pending_unsubscribe_t *entry, *next;

	if(!pending_unsubscribes)
		return;
	for(entry = pending_unsubscribes->head; entry; entry = next) {
		next = entry->next;
		shm_free(entry);
	}
	lock_destroy(&pending_unsubscribes->lock);
	shm_free(pending_unsubscribes);
	pending_unsubscribes = NULL;
}

/* Keep the dialog available to final NOTIFY processing in both DB modes.
 * Only the callback owns the reservation; it is never written to the DB.
 * This local guard prevents concurrent senders from generating duplicate
 * in-dialog requests; RFC 3261 12.2.1.1 defines the CSeq requirements. */
static int reserve_unsubscribe(ua_pres_t *dialog, void **reservation)
{
	pua_pending_unsubscribe_t *entry;
	char *p;

	lock_get(&pending_unsubscribes->lock);
	for(entry = pending_unsubscribes->head; entry; entry = entry->next) {
		if(str_strcmp(&entry->call_id, &dialog->call_id) == 0
				&& str_strcmp(&entry->from_tag, &dialog->from_tag) == 0
				&& str_strcmp(&entry->to_tag, &dialog->to_tag) == 0) {
			LM_DBG("Unsubscribe reservation already held: dialog=[%.*s] "
				   "from_tag=[%.*s] to_tag=[%.*s]\n",
					dialog->call_id.len, dialog->call_id.s,
					dialog->from_tag.len, dialog->from_tag.s,
					dialog->to_tag.len, dialog->to_tag.s);
			lock_release(&pending_unsubscribes->lock);
			return 0;
		}
	}
	entry = shm_malloc(sizeof(*entry) + dialog->call_id.len
					   + dialog->from_tag.len + dialog->to_tag.len);
	if(!entry) {
		lock_release(&pending_unsubscribes->lock);
		SHM_MEM_ERROR;
		return -1;
	}
	p = (char *)(entry + 1);
	entry->call_id = (str){p, dialog->call_id.len};
	memcpy(p, dialog->call_id.s, dialog->call_id.len);
	p += dialog->call_id.len;
	entry->from_tag = (str){p, dialog->from_tag.len};
	memcpy(p, dialog->from_tag.s, dialog->from_tag.len);
	p += dialog->from_tag.len;
	entry->to_tag = (str){p, dialog->to_tag.len};
	memcpy(p, dialog->to_tag.s, dialog->to_tag.len);
	entry->next = pending_unsubscribes->head;
	pending_unsubscribes->head = entry;
	LM_DBG("Reserved unsubscribe: dialog=[%.*s] from_tag=[%.*s] "
		   "to_tag=[%.*s]\n",
			dialog->call_id.len, dialog->call_id.s, dialog->from_tag.len,
			dialog->from_tag.s, dialog->to_tag.len, dialog->to_tag.s);
	*reservation = entry;
	lock_release(&pending_unsubscribes->lock);
	return 1;
}

static void release_unsubscribe(void *reservation)
{
	pua_pending_unsubscribe_t **entry;

	if(!reservation || !pending_unsubscribes)
		return;
	lock_get(&pending_unsubscribes->lock);
	for(entry = &pending_unsubscribes->head; *entry; entry = &(*entry)->next) {
		if(*entry == reservation) {
			LM_DBG("Released unsubscribe reservation: dialog=[%.*s] "
				   "from_tag=[%.*s] to_tag=[%.*s]\n",
					(*entry)->call_id.len, (*entry)->call_id.s,
					(*entry)->from_tag.len, (*entry)->from_tag.s,
					(*entry)->to_tag.len, (*entry)->to_tag.s);
			*entry = (*entry)->next;
			shm_free(reservation);
			break;
		}
	}
	lock_release(&pending_unsubscribes->lock);
}

/* Callers holding a hash bucket or DB transaction may take this lock.
 * Never acquire a bucket lock or access the DB while holding it. */
int pua_subscribe_pending(ua_pres_t *dialog)
{
	pua_pending_unsubscribe_t *entry;
	int found = 0;

	if(!pending_unsubscribes || !dialog->watcher_uri
			|| !dialog->watcher_uri->len || !dialog->to_tag.len)
		return 0;
	lock_get(&pending_unsubscribes->lock);
	for(entry = pending_unsubscribes->head; entry; entry = entry->next) {
		if(str_strcmp(&entry->call_id, &dialog->call_id) == 0
				&& str_strcmp(&entry->from_tag, &dialog->from_tag) == 0
				&& str_strcmp(&entry->to_tag, &dialog->to_tag) == 0) {
			found = 1;
			break;
		}
	}
	lock_release(&pending_unsubscribes->lock);
	return found;
}

/* RFC 3608 6.1: a persisted Service-Route supplies a loose preloaded route
 * for a new request. TM does not select a next hop from extra headers.
 * Return the first Route URI, borrowing its bytes from extra_headers.
 * This does not reuse the Record-Route of a terminated dialog. */
static int subscribe_route(str *extra_headers, str *route)
{
	struct hdr_field hf;
	struct sip_uri uri;
	char *p, *end, *next;
	int ret;

	if(!extra_headers || !extra_headers->len)
		return 0;
	p = extra_headers->s;
	end = p + extra_headers->len;
	while(p < end) {
		memset(&hf, 0, sizeof(hf));
		ret = get_hdr_field(p, end, &hf, &next);
		if(ret < 0 || hf.type == HDR_ERROR_T) {
			clean_hdr_field(&hf);
			LM_ERR("Cannot parse subscription routing headers\n");
			return -1;
		}
		if(hf.type == HDR_EOH_T) {
			clean_hdr_field(&hf);
			break;
		}
		if(hf.type == HDR_ROUTE_T) {
			ret = parse_rr(&hf);
			if(ret == 0 && hf.parsed) {
				*route = ((rr_t *)hf.parsed)->nameaddr.uri;
				ret = parse_uri(route->s, route->len, &uri);
				if(ret == 0 && !uri.lr.len)
					ret = -1;
			} else
				ret = -1;
			clean_hdr_field(&hf);
			if(ret < 0) {
				LM_ERR("Subscription preloaded Route must be a valid loose "
					   "route\n");
				return -1;
			}
			return 1;
		}
		clean_hdr_field(&hf);
		if(!next || next <= p)
			return -1;
		p = next;
	}
	return 0;
}

void print_subs(subs_info_t *subs)
{
	LM_DBG("pres_uri= %.*s - len: %d\n", subs->pres_uri->len, subs->pres_uri->s,
			subs->pres_uri->len);
	LM_DBG("watcher_uri= %.*s - len: %d\n", subs->watcher_uri->len,
			subs->watcher_uri->s, subs->watcher_uri->len);
}

str *subs_build_hdr(str *contact, int expires, int event, str *extra_headers)
{
	str *str_hdr = NULL;
	static char buf[3000];
	char *subs_expires = NULL;
	int len = 1;
	pua_event_t *ev;

	str_hdr = (str *)pkg_malloc(sizeof(str));
	if(str_hdr == NULL) {
		PKG_MEM_ERROR;
		return NULL;
	}
	memset(str_hdr, 0, sizeof(str));
	str_hdr->s = buf;

	ev = get_event(event);
	if(ev == NULL) {
		LM_ERR("getting event from list\n");
		goto error;
	}

	memcpy(str_hdr->s, "Max-Forwards: ", 14);
	str_hdr->len = 14;
	str_hdr->len += sprintf(str_hdr->s + str_hdr->len, "%d", MAX_FORWARD);
	memcpy(str_hdr->s + str_hdr->len, CRLF, CRLF_LEN);
	str_hdr->len += CRLF_LEN;

	memcpy(str_hdr->s + str_hdr->len, "Event: ", 7);
	str_hdr->len += 7;
	memcpy(str_hdr->s + str_hdr->len, ev->name.s, ev->name.len);
	str_hdr->len += ev->name.len;
	memcpy(str_hdr->s + str_hdr->len, CRLF, CRLF_LEN);
	str_hdr->len += CRLF_LEN;

	memcpy(str_hdr->s + str_hdr->len, "Contact: <", 10);
	str_hdr->len += 10;
	memcpy(str_hdr->s + str_hdr->len, contact->s, contact->len);
	str_hdr->len += contact->len;
	memcpy(str_hdr->s + str_hdr->len, ">", 1);
	str_hdr->len += 1;
	memcpy(str_hdr->s + str_hdr->len, CRLF, CRLF_LEN);
	str_hdr->len += CRLF_LEN;

	memcpy(str_hdr->s + str_hdr->len, "Expires: ", 9);
	str_hdr->len += 9;

	if(expires <= min_expires)
		subs_expires = int2str(min_expires, &len);
	else
		subs_expires = int2str(expires + 10, &len);

	if(subs_expires == NULL || len == 0) {
		LM_ERR("while converting int to str\n");
		pkg_free(str_hdr);
		return NULL;
	}
	memcpy(str_hdr->s + str_hdr->len, subs_expires, len);
	str_hdr->len += len;
	memcpy(str_hdr->s + str_hdr->len, CRLF, CRLF_LEN);
	str_hdr->len += CRLF_LEN;

	if(extra_headers && extra_headers->len) {
		memcpy(str_hdr->s + str_hdr->len, extra_headers->s, extra_headers->len);
		str_hdr->len += extra_headers->len;
	}

	str_hdr->s[str_hdr->len] = '\0';

	return str_hdr;

error:
	if(str_hdr)
		pkg_free(str_hdr);
	return NULL;
}

dlg_t *pua_build_dlg_t(ua_pres_t *presentity)
{
	dlg_t *td = NULL;
	int size;

	size = sizeof(dlg_t) + presentity->call_id.len + presentity->to_tag.len
		   + presentity->from_tag.len + presentity->watcher_uri->len
		   + presentity->pres_uri->len + presentity->remote_contact.len;

	td = (dlg_t *)pkg_malloc(size);
	if(td == NULL) {
		PKG_MEM_ERROR;
		return NULL;
	}
	memset(td, 0, size);
	size = sizeof(dlg_t);

	td->id.call_id.s = (char *)td + size;
	memcpy(td->id.call_id.s, presentity->call_id.s, presentity->call_id.len);
	td->id.call_id.len = presentity->call_id.len;
	size += presentity->call_id.len;

	td->id.rem_tag.s = (char *)td + size;
	memcpy(td->id.rem_tag.s, presentity->to_tag.s, presentity->to_tag.len);
	td->id.rem_tag.len = presentity->to_tag.len;
	size += presentity->to_tag.len;

	td->id.loc_tag.s = (char *)td + size;
	memcpy(td->id.loc_tag.s, presentity->from_tag.s, presentity->from_tag.len);
	td->id.loc_tag.len = presentity->from_tag.len;
	size += presentity->from_tag.len;

	td->loc_uri.s = (char *)td + size;
	memcpy(td->loc_uri.s, presentity->watcher_uri->s,
			presentity->watcher_uri->len);
	td->loc_uri.len = presentity->watcher_uri->len;
	size += td->loc_uri.len;

	td->rem_uri.s = (char *)td + size;
	memcpy(td->rem_uri.s, presentity->pres_uri->s, presentity->pres_uri->len);
	td->rem_uri.len = presentity->pres_uri->len;
	size += td->rem_uri.len;

	td->rem_target.s = (char *)td + size;
	memcpy(td->rem_target.s, presentity->remote_contact.s,
			presentity->remote_contact.len);
	td->rem_target.len = presentity->remote_contact.len;
	size += td->rem_target.len;

	if(presentity->record_route.s && presentity->record_route.len) {
		if(parse_rr_body(presentity->record_route.s,
				   presentity->record_route.len, &td->route_set)
				< 0) {
			LM_ERR("ERROR in function parse_rr_body\n");
			pkg_free(td);
			return NULL;
		}
	}

	td->loc_seq.value = presentity->cseq;
	td->loc_seq.is_set = 1;
	td->state = DLG_CONFIRMED;

	LM_DBG("size = %d\n", size);

	return td;
}

/**
 * free the field in dlg_t as filled/allocated by this module
 */
static int pua_free_tm_dlg(dlg_t *td)
{
	if(td) {
		if(td->route_set)
			free_rr(&td->route_set);
		pkg_free(td);
	}
	return 0;
}

static int find_and_delete_dialog(ua_pres_t *dialog, int hash_code)
{
	ua_pres_t *presentity;

	if(dbmode == PUA_DB_ONLY) {
		return delete_dialog_puadb(dialog);
	} else {
		lock_get(&HashT->p_records[hash_code].lock);
		presentity = get_dialog(dialog, hash_code);
		if(presentity == NULL) {
			presentity = get_temporary_dialog(dialog, hash_code);
			if(presentity == NULL) {
				LM_ERR("no record found\n");
				lock_release(&HashT->p_records[hash_code].lock);
				return 0;
			}
		}

		if(presentity->desired_expires
				&& presentity->desired_expires <= (int)time(NULL)) {
			lock_release(&HashT->p_records[hash_code].lock);
			return 0;
		}
		delete_htable(presentity, hash_code);
		lock_release(&HashT->p_records[hash_code].lock);
	}
	return 1;
}

static void find_and_update_dialog(
		ua_pres_t *dialog, int hash_code, int lexpire, str *contact)
{
	ua_pres_t *presentity;

	if(dbmode == PUA_DB_ONLY) {
		if(subscribe_state_puadb(dialog) != 1)
			return;
		update_dialog_puadb(dialog, lexpire, contact);
	} else {
		lock_get(&HashT->p_records[hash_code].lock);
		presentity = get_dialog(dialog, hash_code);
		if(presentity == NULL) {
			LM_ERR("no record found\n");
			lock_release(&HashT->p_records[hash_code].lock);
			return;
		}

		if(presentity->desired_expires
				&& presentity->desired_expires <= (int)time(NULL)) {
			lock_release(&HashT->p_records[hash_code].lock);
			return;
		}
		update_htable(presentity, dialog->desired_expires, lexpire, NULL,
				hash_code, contact);
		lock_release(&HashT->p_records[hash_code].lock);
	}
}

/* The caller holds the bucket lock or a DB transaction. A positive past
 * desired_expires marks a subscription which is no longer wanted; zero means
 * indefinite interest. Keep its dialog for a bounded final-NOTIFY wait. */
static int stop_subscribe(ua_pres_t *dialog, int advance_cseq)
{
	ua_pres_t stopped = *dialog;
	int now = (int)time(NULL);

	stopped.desired_expires = now;
	stopped.cseq += advance_cseq;
	if(dbmode == PUA_DB_ONLY) {
		if(update_dialog_puadb(&stopped, unsubscribe_timeout, NULL) < 0)
			return -1;
	} else if(dialog->db_flag & NO_UPDATEDB_FLAG)
		dialog->db_flag = UPDATEDB_FLAG;
	dialog->desired_expires = stopped.desired_expires;
	dialog->expires = now + unsubscribe_timeout;
	dialog->cseq = stopped.cseq;
	return 0;
}

/* Reserve CSeq when dispatching, not when a response happens to arrive.
 * A refresh already in flight and a later cancellation need distinct CSeq
 * values (RFC 3261 12.2.1.1). Caller holds the bucket lock/DB transaction. */
int pua_subscribe_refresh(ua_pres_t *dialog)
{
	ua_pres_t refreshed = *dialog;

	refreshed.cseq++;
	if(dbmode == PUA_DB_ONLY) {
		if(update_dialog_puadb(
				   &refreshed, refreshed.expires - (int)time(NULL), NULL)
				< 0)
			return -1;
	} else if(dialog->db_flag & NO_UPDATEDB_FLAG)
		dialog->db_flag = UPDATEDB_FLAG;
	dialog->cseq = refreshed.cseq;
	return 0;
}

/* A failed dispatch or a local-route drop has no TM completion callback.
 * Restore the previous interest before releasing cancellation ownership. */
static void restore_subscribe(ua_pres_t *dialog, unsigned int hash_code,
		time_t desired_expires, time_t expires)
{
	ua_pres_t *stored, restored = *dialog;

	if(!dialog->pending_unsubscribe)
		return;
	if(dbmode == PUA_DB_ONLY) {
		restored.desired_expires = desired_expires;
		restored.cseq++;
		if(update_dialog_puadb(&restored, expires - (int)time(NULL), NULL) < 0)
			LM_ERR("Cannot restore subscription after dispatch failure\n");
		return;
	}
	lock_get(&HashT->p_records[hash_code].lock);
	stored = get_dialog(dialog, hash_code);
	if(stored) {
		stored->desired_expires = desired_expires;
		stored->expires = expires;
		if(stored->db_flag & NO_UPDATEDB_FLAG)
			stored->db_flag = UPDATEDB_FLAG;
	}
	lock_release(&HashT->p_records[hash_code].lock);
}

/* Return -1 on DB failure, 0 for a missing dialog, 1 for wanted, 2 for
 * cancelled/expired. Check the full dialog identity before processing a late
 * response; it must not delete or revive a replacement subscription. */
static int subscribe_state(ua_pres_t *dialog, unsigned int hash_code)
{
	ua_pres_t *stored;
	int state;

	if(dbmode == PUA_DB_ONLY)
		return subscribe_state_puadb(dialog);
	lock_get(&HashT->p_records[hash_code].lock);
	stored = get_dialog(dialog, hash_code);
	state = !stored ? 0
					: (stored->desired_expires
											  && stored->desired_expires
														 <= (int)time(NULL)
									  ? 2
									  : 1);
	if(state == 2 && dialog->pending_unsubscribe) {
		/* RFC 6665 4.1.2.3/4.4.1: 2xx to Expires:0 may precede the
		 * final NOTIFY. Do not remove the dialog at SUBSCRIBE completion. */
		stored->expires = (int)time(NULL) + unsubscribe_timeout;
		if(stored->db_flag & NO_UPDATEDB_FLAG)
			stored->db_flag = UPDATEDB_FLAG;
	}
	lock_release(&HashT->p_records[hash_code].lock);
	return state;
}

void subs_cback_func(struct cell *t, int cb_type, struct tmcb_params *ps)
{
	struct sip_msg *msg = NULL;
	int lexpire = 0;
	unsigned int cseq;
	ua_pres_t *presentity = NULL, *hentity = NULL;
	struct to_body *pto = NULL, TO = {0}, *pfrom = NULL;
	int size = 0;
	unsigned int hash_code;
	int flag;
	str record_route = {0, 0};
	int rt;
	str contact;
	int initial_request = 0;
	int end_transaction = 1;
	int state;

	if(ps->param == NULL || *ps->param == NULL) {
		LM_ERR("null callback parameter\n");
		return;
	}
	hentity = (ua_pres_t *)(*ps->param);

	if(dbmode == PUA_DB_ONLY && pua_dbf.start_transaction) {
		if(pua_dbf.start_transaction(pua_db, db_table_lock) < 0) {
			LM_ERR("in start_transaction\n");
			goto error;
		}
	}

	LM_DBG("completed with status %d\n", ps->code);
	hash_code = core_hash(hentity->pres_uri, hentity->watcher_uri, HASH_SIZE);
	flag = hentity->flag;
	if(hentity->flag & XMPP_INITIAL_SUBS)
		hentity->flag = XMPP_SUBSCRIBE;

	/* A response to an earlier refresh must not restore cancellation intent.
	 * This includes a timeout or 481 received after the unsubscribe response. */
	if(hentity->call_id.len && hentity->to_tag.len) {
		state = subscribe_state(hentity, hash_code);
		if(state < 0)
			goto error;
		if(state != 1) {
			if(state == 2 && hentity->pending_unsubscribe
					&& dbmode == PUA_DB_ONLY && stop_subscribe(hentity, 0) < 0)
				goto error;
			LM_DBG("Ignoring subscription response for closing or removed "
				   "dialog [%.*s], status=%d\n",
					hentity->call_id.len, hentity->call_id.s, ps->code);
			msg = ps->rpl;
			goto done;
		}
	}

	/* get dialog information from reply message: callid, to_tag, from_tag */
	msg = ps->rpl;
	if(msg == NULL) {
		LM_ERR("no reply message found\n ");
		goto error;
	}

	if(msg == FAKED_REPLY) {
		struct hdr_field *callid = NULL, *from = NULL;
		struct to_body FROM = {0};

		callid = (struct hdr_field *)pkg_malloc(sizeof(struct hdr_field));
		if(callid == NULL) {
			PKG_MEM_ERROR;
			goto faked_error;
		}
		memset(callid, 0, sizeof(struct hdr_field));
		get_hdr_field(t->callid_hdr.s, t->callid_hdr.s + t->callid_hdr.len,
				callid, NULL);
		hentity->call_id = callid->body;

		from = (struct hdr_field *)pkg_malloc(sizeof(struct hdr_field));
		if(from == NULL) {
			PKG_MEM_ERROR;
			goto faked_error;
		}
		memset(from, 0, sizeof(struct hdr_field));
		get_hdr_field(
				t->from_hdr.s, t->from_hdr.s + t->from_hdr.len, from, NULL);
		parse_to(from->body.s, from->body.s + from->body.len + 1, &FROM);
		if(FROM.uri.len <= 0) {
			LM_ERR("'From' header NOT parsed\n");
			goto faked_error;
		}

		hentity->call_id = callid->body;
		hentity->from_tag = (&FROM)->tag_value;
		find_and_delete_dialog(hentity, hash_code);
	faked_error:
		if(callid)
			pkg_free(callid);
		free_to_params(&FROM);
		if(from)
			pkg_free(from);
		goto done;
	}

	if(parse_headers(msg, HDR_EOH_F, 0) == -1) {
		LM_ERR("when parsing headers\n");
		goto error;
	}

	if(ps->rpl->expires && msg->expires->body.len > 0) {
		if(!msg->expires->parsed && (parse_expires(msg->expires) < 0)) {
			LM_ERR("cannot parse Expires header\n");
			goto error;
		}
		lexpire = ((exp_body_t *)msg->expires->parsed)->val;
		LM_DBG("lexpire= %d\n", lexpire);
	}

	/*if initial request */
	if(hentity->call_id.s == NULL) {
		initial_request = 1;

		if(msg->callid == NULL || msg->callid->body.s == NULL) {
			LM_ERR("cannot parse callid header\n");
			goto error;
		}

		if(!msg->from || !msg->from->body.s) {
			LM_ERR("cannot find 'from' header!\n");
			goto error;
		}
		if(msg->from->parsed == NULL) {
			if(parse_from_header(msg) < 0) {
				LM_ERR("cannot parse From header\n");
				goto error;
			}
		}
		pfrom = (struct to_body *)msg->from->parsed;

		if(pfrom->tag_value.s == NULL || pfrom->tag_value.len == 0) {
			LM_ERR("no from tag value present\n");
			goto error;
		}

		hentity->call_id = msg->callid->body;
		hentity->from_tag = pfrom->tag_value;

		if(ps->code >= 300 || lexpire == 0) {
			hentity->to_tag.s = NULL;
			hentity->to_tag.len = 0;
			find_and_delete_dialog(hentity, hash_code);
			goto done;
		}

		if(msg->to == NULL || msg->to->body.s == NULL) {
			LM_ERR("cannot parse TO header\n");
			goto error;
		}
		if(msg->to->parsed != NULL) {
			pto = (struct to_body *)msg->to->parsed;
			LM_DBG("'To' header ALREADY PARSED: <%.*s>\n", pto->uri.len,
					pto->uri.s);
		} else {
			parse_to(msg->to->body.s, msg->to->body.s + msg->to->body.len + 1,
					&TO);
			if(TO.uri.len <= 0) {
				LM_ERR("'To' header NOT parsed\n");
				goto error;
			}
			pto = &TO;
		}
		if(pto->tag_value.s == NULL || pto->tag_value.len == 0) {
			LM_ERR("no to tag value present\n");
			goto error;
		}
		hentity->to_tag = pto->tag_value;
	}

	if(ps->code
			>= 300) { /* if an error code and a stored dialog delete it and try to send
		   a subscription with type= INSERT_TYPE, else return*/

		subs_info_t subs;
		int now;

		rt = find_and_delete_dialog(hentity, hash_code);
		if(rt < 0)
			goto error;
		if(!rt)
			goto done;

		if(dbmode == PUA_DB_ONLY && pua_dbf.end_transaction) {
			if(pua_dbf.end_transaction(pua_db) < 0) {
				LM_ERR("in end_transaction\n");
				goto error;
			}
		}

		end_transaction = 0;
		now = (int)time(NULL);
		/* Expires: 0 has desired_expires equal to the request time.
		 * Do not turn a failed unsubscribe into a fresh subscription,
		 * including when its response arrives in that same second. */
		if(hentity->desired_expires != 0 && hentity->desired_expires <= now)
			goto done;

		/* Redirect if the response 3XX */
		memset(&subs, 0, sizeof(subs_info_t));
		subs.pres_uri = hentity->pres_uri;
		subs.watcher_uri = hentity->watcher_uri;
		subs.contact = &hentity->contact;

		/* RFC 6665 3.1.2 and 4.1.2.2: after losing a reg-event dialog,
		 * the initial request must identify the original resource. The old
		 * notifier Contact is only the target for the lost dialog. Routing
		 * comes from the explicit proxy, persisted preloaded Route, or the
		 * module proxy; an old dialog Record-Route is not a service route. */
		if(ps->code == 481 && (hentity->event & REGINFO_EVENT)) {
			LM_INFO("Reginfo subscription dialog lost (481); recreating for "
					"[%.*s]\n",
					subs.pres_uri->len, subs.pres_uri->s);
		} else if(hentity->remote_contact.s)
			subs.remote_target = &hentity->remote_contact;

		if(hentity->desired_expires == 0)
			subs.expires = -1;
		else
			subs.expires = hentity->desired_expires - now + 3;

		subs.flag = INSERT_TYPE;
		subs.source_flag = flag;
		subs.event = hentity->event;
		subs.id = hentity->id;
		subs.outbound_proxy = hentity->outbound_proxy;
		subs.extra_headers = hentity->extra_headers;
		subs.cb_param = hentity->cb_param;

		if(send_subscribe(&subs) < 0) {
			LM_ERR("when trying to send SUBSCRIBE\n");
			goto error;
		}
		goto done;
	}

	if(lexpire == 0) {
		LM_DBG("lexpire= 0 Delete from hash table");
		find_and_delete_dialog(hentity, hash_code);
		goto done;
	}

	/* extract the contact */
	if(msg->contact == NULL || msg->contact->body.s == NULL) {
		LM_ERR("no contact header found");
		goto error;
	}
	if(parse_contact(msg->contact) < 0) {
		LM_ERR(" cannot parse contact header\n");
		goto error;
	}
	if(msg->contact->parsed == NULL) {
		LM_ERR("cannot parse contact header\n");
		goto error;
	}
	contact = ((contact_body_t *)msg->contact->parsed)->contacts->uri;

	if(msg->cseq == NULL || msg->cseq->body.s == NULL) {
		LM_ERR("cannot parse cseq header\n");
		goto error;
	}

	if(str2int(&(get_cseq(msg)->number), &cseq) < 0) {
		LM_ERR("while converting str to int\n");
		goto error;
	}

	if(initial_request == 0) {
		hentity->cseq = cseq;
		find_and_update_dialog(hentity, hash_code, lexpire, &contact);
		goto done;
	}

	/*process record route and add it to a string*/
	if(msg->record_route != NULL) {
		rt = print_rr_body(msg->record_route, &record_route, 1, 0);
		if(rt != 0) {
			LM_ERR("parsing record route [%d]\n", rt);
			record_route.s = NULL;
			record_route.len = 0;
		}
	}

	size = sizeof(ua_pres_t) + 2 * sizeof(str)
		   + (pto->uri.len + pfrom->uri.len + pto->tag_value.len
					 + pfrom->tag_value.len + msg->callid->body.len
					 + record_route.len + hentity->contact.len
					 + hentity->id.len)
					 * sizeof(char);

	if(hentity->outbound_proxy && hentity->outbound_proxy->len)
		size += sizeof(str) + hentity->outbound_proxy->len;
	if(hentity->extra_headers)
		size += sizeof(str) + hentity->extra_headers->len * sizeof(char);

	presentity = (ua_pres_t *)shm_malloc(size);
	if(presentity == NULL) {
		SHM_MEM_ERROR;
		goto error;
	}

	memset(presentity, 0, size);
	size = sizeof(ua_pres_t);

	presentity->pres_uri = (str *)((char *)presentity + size);
	size += sizeof(str);
	presentity->pres_uri->s = (char *)presentity + size;
	memcpy(presentity->pres_uri->s, pto->uri.s, pto->uri.len);
	presentity->pres_uri->len = pto->uri.len;
	size += pto->uri.len;

	presentity->watcher_uri = (str *)((char *)presentity + size);
	size += sizeof(str);
	presentity->watcher_uri->s = (char *)presentity + size;
	memcpy(presentity->watcher_uri->s, pfrom->uri.s, pfrom->uri.len);
	presentity->watcher_uri->len = pfrom->uri.len;
	size += pfrom->uri.len;

	presentity->call_id.s = (char *)presentity + size;
	memcpy(presentity->call_id.s, msg->callid->body.s, msg->callid->body.len);
	presentity->call_id.len = msg->callid->body.len;
	size += presentity->call_id.len;

	presentity->to_tag.s = (char *)presentity + size;
	memcpy(presentity->to_tag.s, pto->tag_value.s, pto->tag_value.len);
	presentity->to_tag.len = pto->tag_value.len;
	size += pto->tag_value.len;

	presentity->from_tag.s = (char *)presentity + size;
	memcpy(presentity->from_tag.s, pfrom->tag_value.s, pfrom->tag_value.len);
	presentity->from_tag.len = pfrom->tag_value.len;
	size += pfrom->tag_value.len;

	if(record_route.len && record_route.s) {
		presentity->record_route.s = (char *)presentity + size;
		memcpy(presentity->record_route.s, record_route.s, record_route.len);
		presentity->record_route.len = record_route.len;
		size += record_route.len;
		pkg_free(record_route.s);
		record_route.s = NULL;
	}

	presentity->contact.s = (char *)presentity + size;
	memcpy(presentity->contact.s, hentity->contact.s, hentity->contact.len);
	presentity->contact.len = hentity->contact.len;
	size += hentity->contact.len;

	if(hentity->id.s) {
		presentity->id.s = (char *)presentity + size;
		memcpy(presentity->id.s, hentity->id.s, hentity->id.len);
		presentity->id.len = hentity->id.len;
		size += presentity->id.len;
	}

	if(hentity->extra_headers) {
		presentity->extra_headers = (str *)((char *)presentity + size);
		size += sizeof(str);
		presentity->extra_headers->s = (char *)presentity + size;
		memcpy(presentity->extra_headers->s, hentity->extra_headers->s,
				hentity->extra_headers->len);
		presentity->extra_headers->len = hentity->extra_headers->len;
		size += hentity->extra_headers->len;
	}

	if(hentity->outbound_proxy && hentity->outbound_proxy->len) {
		presentity->outbound_proxy = (str *)((char *)presentity + size);
		size += sizeof(str);
		presentity->outbound_proxy->s = (char *)presentity + size;
		presentity->outbound_proxy->len = hentity->outbound_proxy->len;
		memcpy(presentity->outbound_proxy->s, hentity->outbound_proxy->s,
				hentity->outbound_proxy->len);
		size += hentity->outbound_proxy->len;
	}

	/* write the remote contact filed */
	presentity->remote_contact.s =
			(char *)shm_malloc(contact.len * sizeof(char));
	if(presentity->remote_contact.s == NULL) {
		SHM_MEM_ERROR;
		goto error;
	}
	memcpy(presentity->remote_contact.s, contact.s, contact.len);
	presentity->remote_contact.len = contact.len;

	presentity->event |= hentity->event;
	presentity->flag = hentity->flag;
	presentity->etag.s = NULL;
	presentity->cseq = cseq;
	presentity->desired_expires = hentity->desired_expires;
	presentity->expires = lexpire + (int)time(NULL);
	if(BLA_SUBSCRIBE & presentity->flag) {
		LM_DBG("BLA_SUBSCRIBE FLAG inserted\n");
	}
	LM_DBG("record for subscribe from %.*s to %.*s inserted in database\n",
			presentity->watcher_uri->len, presentity->watcher_uri->s,
			presentity->pres_uri->len, presentity->pres_uri->s);

	if(dbmode == PUA_DB_ONLY) {
		if(pua_dbf.end_transaction) {
			if(pua_dbf.end_transaction(pua_db) < 0) {
				LM_ERR("in end_transaction\n");
				goto error;
			}
		}

		if(pua_dbf.start_transaction) {
			if(pua_dbf.start_transaction(pua_db, db_table_lock) < 0) {
				LM_ERR("in start_transaction\n");
				goto error;
			}
		}

		if(convert_temporary_dialog_puadb(presentity) < 0) {
			LM_ERR("Could not convert temporary dialog into a dialog\n");
			goto error;
		}
		presentity = NULL;
	} else {
		if(convert_temporary_dialog(presentity) < 0) {
			LM_ERR("Could not convert temporary dialog into a dialog\n");
			goto error;
		}
		presentity = NULL;
	}

done:
	if(hentity->ua_flag == REQ_OTHER) {
		hentity->flag = flag;
		run_pua_callbacks(hentity, msg);
	}

	if(dbmode == PUA_DB_ONLY && pua_dbf.end_transaction && end_transaction) {
		if(pua_dbf.end_transaction(pua_db) < 0) {
			LM_ERR("in end_transaction\n");
			goto error;
		}
	}

	goto end;

error:
	if(presentity) {
		if(presentity->remote_contact.s)
			shm_free(presentity->remote_contact.s);
		shm_free(presentity);
	}

	if(record_route.s)
		pkg_free(record_route.s);

	if(dbmode == PUA_DB_ONLY && pua_dbf.abort_transaction) {
		if(pua_dbf.abort_transaction(pua_db) < 0)
			LM_ERR("in abort_transaction\n");
	}

end:

	if(hentity) {
		release_unsubscribe(hentity->pending_unsubscribe);
		shm_free(hentity);
		hentity = NULL;
	}

	free_to_params(&TO);
	return;
}

ua_pres_t *subscribe_cbparam(subs_info_t *subs, int ua_flag)
{
	ua_pres_t *hentity = NULL;
	int size;

	size = sizeof(ua_pres_t) + 2 * sizeof(str)
		   + (subs->pres_uri->len + subs->watcher_uri->len + subs->contact->len
					 + subs->id.len + 1)
					 * sizeof(char);

	if(subs->outbound_proxy && subs->outbound_proxy->len
			&& subs->outbound_proxy->s)
		size += sizeof(str) + subs->outbound_proxy->len * sizeof(char);

	if(subs->extra_headers && subs->extra_headers->s)
		size += sizeof(str) + subs->extra_headers->len * sizeof(char);

	hentity = (ua_pres_t *)shm_malloc(size);
	if(hentity == NULL) {
		SHM_MEM_ERROR;
		return NULL;
	}
	memset(hentity, 0, size);

	size = sizeof(ua_pres_t);

	hentity->pres_uri = (str *)((char *)hentity + size);
	size += sizeof(str);

	hentity->pres_uri->s = (char *)hentity + size;
	memcpy(hentity->pres_uri->s, subs->pres_uri->s, subs->pres_uri->len);
	hentity->pres_uri->len = subs->pres_uri->len;
	size += subs->pres_uri->len;

	hentity->watcher_uri = (str *)((char *)hentity + size);
	size += sizeof(str);

	hentity->watcher_uri->s = (char *)hentity + size;
	memcpy(hentity->watcher_uri->s, subs->watcher_uri->s,
			subs->watcher_uri->len);
	hentity->watcher_uri->len = subs->watcher_uri->len;
	size += subs->watcher_uri->len;

	hentity->contact.s = (char *)hentity + size;
	memcpy(hentity->contact.s, subs->contact->s, subs->contact->len);
	hentity->contact.len = subs->contact->len;
	size += subs->contact->len;

	if(subs->outbound_proxy && subs->outbound_proxy->s) {
		hentity->outbound_proxy = (str *)((char *)hentity + size);
		size += sizeof(str);
		hentity->outbound_proxy->s = (char *)hentity + size;
		memcpy(hentity->outbound_proxy->s, subs->outbound_proxy->s,
				subs->outbound_proxy->len);
		hentity->outbound_proxy->len = subs->outbound_proxy->len;
		size += subs->outbound_proxy->len;
	}
	if(subs->expires < 0)
		hentity->desired_expires = 0;
	else
		hentity->desired_expires = subs->expires + (int)time(NULL);

	if(subs->id.s) {
		CONT_COPY(hentity, hentity->id, subs->id);
	}
	if(subs->extra_headers && subs->extra_headers->s) {
		hentity->extra_headers = (str *)((char *)hentity + size);
		size += sizeof(str);
		hentity->extra_headers->s = (char *)hentity + size;
		memcpy(hentity->extra_headers->s, subs->extra_headers->s,
				subs->extra_headers->len);
		hentity->extra_headers->len = subs->extra_headers->len;
		size += subs->extra_headers->len;
	}
	hentity->flag = subs->source_flag;
	hentity->event = subs->event;
	hentity->ua_flag = ua_flag;
	hentity->cb_param = subs->cb_param;
	return hentity;
}

ua_pres_t *subs_cbparam_indlg(ua_pres_t *subs, int expires, int ua_flag)
{
	ua_pres_t *hentity = NULL;
	int size;

	size = sizeof(ua_pres_t) + 2 * sizeof(str) + subs->pres_uri->len
		   + subs->watcher_uri->len + subs->contact.len + subs->id.len
		   + subs->to_tag.len + subs->call_id.len + subs->from_tag.len + 1;

	if(subs->outbound_proxy && subs->outbound_proxy->len
			&& subs->outbound_proxy->s)
		size += sizeof(str) + subs->outbound_proxy->len;

	if(subs->extra_headers && subs->extra_headers->s)
		size += sizeof(str) + subs->extra_headers->len;

	if(subs->remote_contact.s)
		size += subs->remote_contact.len;

	hentity = (ua_pres_t *)shm_malloc(size);
	if(hentity == NULL) {
		SHM_MEM_ERROR;
		return NULL;
	}
	memset(hentity, 0, size);

	size = sizeof(ua_pres_t);

	hentity->pres_uri = (str *)((char *)hentity + size);
	size += sizeof(str);

	hentity->pres_uri->s = (char *)hentity + size;
	memcpy(hentity->pres_uri->s, subs->pres_uri->s, subs->pres_uri->len);
	hentity->pres_uri->len = subs->pres_uri->len;
	size += subs->pres_uri->len;

	hentity->watcher_uri = (str *)((char *)hentity + size);
	size += sizeof(str);

	hentity->watcher_uri->s = (char *)hentity + size;
	memcpy(hentity->watcher_uri->s, subs->watcher_uri->s,
			subs->watcher_uri->len);
	hentity->watcher_uri->len = subs->watcher_uri->len;
	size += subs->watcher_uri->len;

	CONT_COPY(hentity, hentity->contact, subs->contact);

	if(subs->outbound_proxy && subs->outbound_proxy->len
			&& subs->outbound_proxy->s) {
		hentity->outbound_proxy = (str *)((char *)hentity + size);
		size += sizeof(str);
		hentity->outbound_proxy->s = (char *)hentity + size;
		memcpy(hentity->outbound_proxy->s, subs->outbound_proxy->s,
				subs->outbound_proxy->len);
		hentity->outbound_proxy->len = subs->outbound_proxy->len;
		size += subs->outbound_proxy->len;
	}

	if(subs->id.s) {
		CONT_COPY(hentity, hentity->id, subs->id);
	}

	if(subs->remote_contact.s) {
		CONT_COPY(hentity, hentity->remote_contact, subs->remote_contact);
	}

	if(subs->extra_headers && subs->extra_headers->s) {
		hentity->extra_headers = (str *)((char *)hentity + size);
		size += sizeof(str);
		hentity->extra_headers->s = (char *)hentity + size;
		memcpy(hentity->extra_headers->s, subs->extra_headers->s,
				subs->extra_headers->len);
		hentity->extra_headers->len = subs->extra_headers->len;
		size += subs->extra_headers->len;
	}
	/* copy dialog information */

	CONT_COPY(hentity, hentity->to_tag, subs->to_tag);
	CONT_COPY(hentity, hentity->from_tag, subs->from_tag);
	CONT_COPY(hentity, hentity->call_id, subs->call_id);

	if(expires < 0)
		hentity->desired_expires = 0;
	else
		hentity->desired_expires = expires + (int)time(NULL);

	hentity->flag = subs->flag;
	hentity->event = subs->event;
	hentity->ua_flag = ua_flag;
	hentity->cb_param = subs->cb_param;

	return hentity;
}


/**
 *
 */
int send_subscribe(subs_info_t *subs)
{
	ua_pres_t *presentity = NULL;
	str met = {"SUBSCRIBE", 9};
	str *str_hdr = NULL;
	int ret = -1;
	unsigned int hash_code = 0;
	ua_pres_t *hentity = NULL;
	int expires;
	int flag;
	int result;
	uac_req_t uac_r;
	db1_res_t *res = NULL;
	ua_pres_t dbpres;
	str pres_uri = {0, 0}, watcher_uri = {0, 0}, extra_headers = {0, 0};
	dlg_t *td = NULL;
	str route = STR_NULL;
	str *proxy;
	time_t previous_desired = 0, previous_expires = 0;


	memset(&dbpres, 0, sizeof(dbpres));
	dbpres.pres_uri = &pres_uri;
	dbpres.watcher_uri = &watcher_uri;
	dbpres.extra_headers = &extra_headers;

	print_subs(subs);

	flag = subs->source_flag;
	if(subs->source_flag & XMPP_INITIAL_SUBS)
		subs->source_flag = XMPP_SUBSCRIBE;

	if(subs->expires < 0)
		expires = pua_default_expires;
	else
		expires = subs->expires;

	str_hdr = subs_build_hdr(
			subs->contact, expires, subs->event, subs->extra_headers);
	if(str_hdr == NULL || str_hdr->s == NULL) {
		LM_ERR("while building extra headers\n");
		if(str_hdr)
			pkg_free(str_hdr);
		return -1;
	}

	if(dbmode == PUA_DB_ONLY && pua_dbf.start_transaction) {
		if(pua_dbf.start_transaction(pua_db, db_table_lock) < 0) {
			LM_ERR("in start_transaction\n");
			goto error;
		}
	}

	/* generation of hash and getting lock moved from here to further down */

	if(dbmode == PUA_DB_ONLY) {
		presentity = get_dialog_puadb(subs->id, subs->pres_uri, &dbpres, &res);
	} else {
		ua_pres_t pres;

		memset(&pres, 0, sizeof(ua_pres_t));
		pres.pres_uri = subs->pres_uri;
		pres.watcher_uri = subs->watcher_uri;
		pres.flag = subs->source_flag;
		pres.id = subs->id;
		pres.event = subs->event;
		if(subs->remote_target)
			pres.remote_contact = *subs->remote_target;

		hash_code = core_hash(subs->pres_uri, subs->watcher_uri, HASH_SIZE);
		lock_get(&HashT->p_records[hash_code].lock);
		presentity = search_htable(&pres, hash_code);
	}

	if(presentity && presentity->to_tag.len && subs->expires != 0
			&& subs->internal_update_flag != INTERNAL_UPDATE_TRUE
			&& (pua_subscribe_pending(presentity)
					|| (presentity->desired_expires
							&& presentity->desired_expires
									   <= (int)time(NULL)))) {
		/* A caller wanting a new subscription must not revive the dialog
		 * whose cancellation is in progress (RFC 6665 4.1.2.3). */
		goto insert;
	}

	/* if flag == INSERT_TYPE insert no matter what the search result is */
	if(subs->flag & INSERT_TYPE) {
		LM_DBG("A subscription request with insert type\n");
		goto insert;
	}

	if(presentity == NULL) {
		int size;
	insert:

		if(subs->expires == 0) {
			/* Don't create a new dialog when expires == 0 */
			if(dbmode != PUA_DB_ONLY)
				lock_release(&HashT->p_records[hash_code].lock);
			goto done;
		}

		if(subs->flag & UPDATE_TYPE) {
			LM_DBG("request for a subscription with update type"
				   " and no record found\n");
			subs->flag = INSERT_TYPE;
		}
		proxy = subs->outbound_proxy;
		if(!proxy || !proxy->len) {
			result = (subs->event & REGINFO_EVENT)
							 ? subscribe_route(subs->extra_headers, &route)
							 : 0;
			if(result < 0) {
				if(dbmode != PUA_DB_ONLY)
					lock_release(&HashT->p_records[hash_code].lock);
				goto error;
			}
			proxy = result ? &route : &outbound_proxy;
		}
		LM_DBG("Initial SUBSCRIBE resource=[%.*s] next-hop=[%.*s]\n",
				subs->pres_uri->len, subs->pres_uri->s, proxy->len,
				ZSW(proxy->s));
		hentity = subscribe_cbparam(subs, REQ_OTHER);
		if(hentity == NULL) {
			LM_ERR("while building callback"
				   " param\n");
			if(dbmode != PUA_DB_ONLY)
				lock_release(&HashT->p_records[hash_code].lock);
			goto error;
		}
		hentity->flag = flag;

		set_uac_req(&uac_r, &met, str_hdr, 0, 0, TMCB_LOCAL_COMPLETED,
				subs_cback_func, (void *)hentity);
		result = tmb.t_request_outside(&uac_r, /* Type of the message */
				subs->remote_target ? subs->remote_target
									: subs->pres_uri, /* Request-URI*/
				subs->pres_uri,						  /* To */
				subs->watcher_uri,					  /* From */
				proxy								  /* Outbound_proxy */
		);
		if(result < 0) {
			LM_ERR("while sending request with t_request\n");
			if(uac_r.dialog != NULL) {
				uac_r.dialog->rem_target.s = 0;
				uac_r.dialog->dst_uri.s = 0;
				tmb.free_dlg(uac_r.dialog);
				uac_r.dialog = 0;
			}
			shm_free(hentity);
			if(dbmode != PUA_DB_ONLY)
				lock_release(&HashT->p_records[hash_code].lock);

			/* Although this is an error must not return -1 as the
			   calling function must continue processing. */
			ret = 0;
			goto error;
		}

		/* Now create a temporary hash table entry.
		   This is needed to deal with the race-hazard when NOTIFYs
		   arrive before the 2xx response to the SUBSCRIBE. */
		size = sizeof(ua_pres_t) + 2 * sizeof(str)
			   + (subs->pres_uri->len + subs->watcher_uri->len
						 + uac_r.dialog->id.loc_tag.len
						 + uac_r.dialog->id.call_id.len + subs->id.len)
						 * sizeof(char);

		presentity = (ua_pres_t *)shm_malloc(size);
		if(presentity == NULL) {
			SHM_MEM_ERROR;
			if(dbmode != PUA_DB_ONLY)
				lock_release(&HashT->p_records[hash_code].lock);
			goto error;
		}
		memset(presentity, 0, size);
		size = sizeof(ua_pres_t);

		presentity->pres_uri = (str *)((char *)presentity + size);
		size += sizeof(str);
		presentity->pres_uri->s = (char *)presentity + size;
		memcpy(presentity->pres_uri->s, subs->pres_uri->s, subs->pres_uri->len);
		presentity->pres_uri->len = subs->pres_uri->len;
		size += subs->pres_uri->len;

		presentity->watcher_uri = (str *)((char *)presentity + size);
		size += sizeof(str);
		presentity->watcher_uri->s = (char *)presentity + size;
		memcpy(presentity->watcher_uri->s, subs->watcher_uri->s,
				subs->watcher_uri->len);
		presentity->watcher_uri->len = subs->watcher_uri->len;
		size += subs->watcher_uri->len;

		presentity->call_id.s = (char *)presentity + size;
		memcpy(presentity->call_id.s, uac_r.dialog->id.call_id.s,
				uac_r.dialog->id.call_id.len);
		presentity->call_id.len = uac_r.dialog->id.call_id.len;
		size += uac_r.dialog->id.call_id.len;

		presentity->from_tag.s = (char *)presentity + size;
		memcpy(presentity->from_tag.s, uac_r.dialog->id.loc_tag.s,
				uac_r.dialog->id.loc_tag.len);
		presentity->from_tag.len = uac_r.dialog->id.loc_tag.len;
		size += uac_r.dialog->id.loc_tag.len;

		presentity->id.s = (char *)presentity + size;
		memcpy(presentity->id.s, subs->id.s, subs->id.len);
		presentity->id.len = subs->id.len;
		size += subs->id.len;

		presentity->event = subs->event;
		presentity->flag = subs->source_flag;
		presentity->cseq = uac_r.dialog->loc_seq.value;

		/* Set the temporary record expiry for 2 * 64T1 seconds from now */
		presentity->expires = (int)time(NULL) + 64;
		presentity->desired_expires = presentity->expires;

		if(dbmode == PUA_DB_ONLY) {
			insert_dialog_puadb(presentity);
			shm_free(presentity);
		} else {
			insert_htable(presentity, hash_code);
			lock_release(&HashT->p_records[hash_code].lock);
		}

		uac_r.dialog->rem_target.s = 0;
		uac_r.dialog->dst_uri.s = 0;
		tmb.free_dlg(uac_r.dialog);
		uac_r.dialog = 0;
	} else {
		if(subs->internal_update_flag == INTERNAL_UPDATE_TRUE) {
			LM_INFO("attempting to re-SUBSCRIBE on internal "
					"(rls_update_subs()) update - skipping\n");
			if(dbmode != PUA_DB_ONLY)
				lock_release(&HashT->p_records[hash_code].lock);
			goto done;
		}

		if(presentity->to_tag.len == 0) {
			if(subs->expires > 0)
				LM_WARN("attempting to re-SUBSCRIBE to a temporary "
						"(non-established) dialog - skipping\n");
			else {
				LM_WARN("attempting to un-SUBSCRIBE from a temporary "
						"(non-established) dialog - skipping and deleting "
						"dialog\n");
				if(dbmode == PUA_DB_ONLY)
					delete_dialog_puadb(presentity);
				else
					delete_htable(presentity, hash_code);
			}

			if(dbmode != PUA_DB_ONLY)
				lock_release(&HashT->p_records[hash_code].lock);
			goto done;
		}

		if(subs->expires == 0 && presentity->desired_expires
				&& presentity->desired_expires <= (int)time(NULL)) {
			LM_DBG("Subscription already closing; skipping repeated "
				   "cancellation\n");
			if(dbmode != PUA_DB_ONLY)
				lock_release(&HashT->p_records[hash_code].lock);
			goto done;
		}

		td = pua_build_dlg_t(presentity);
		if(td == NULL) {
			LM_ERR("while building tm dlg_t structure");
			if(dbmode != PUA_DB_ONLY)
				lock_release(&HashT->p_records[hash_code].lock);
			goto error;
		}

		/* Keep the caller's lifetime intent separate from the finite wire
		 * Expires value used to refresh an indefinite subscription. */
		hentity = subs_cbparam_indlg(presentity, subs->expires, REQ_OTHER);
		if(hentity == NULL) {
			LM_ERR("while building callback param\n");
			if(dbmode != PUA_DB_ONLY)
				lock_release(&HashT->p_records[hash_code].lock);
			goto error;
		}
		if(subs->expires == 0) {
			result = reserve_unsubscribe(
					presentity, &hentity->pending_unsubscribe);
			if(result <= 0) {
				if(dbmode != PUA_DB_ONLY)
					lock_release(&HashT->p_records[hash_code].lock);
				shm_free(hentity);
				hentity = NULL;
				if(result < 0)
					goto error;
				LM_DBG("Unsubscribe already pending for this dialog - "
					   "skipping\n");
				goto done;
			}
			/* Store cancellation intent before dispatch, including DB-only
			 * mode. The sweeper must not refresh this dialog afterwards. */
			previous_desired = presentity->desired_expires;
			previous_expires = presentity->expires;
			if(stop_subscribe(presentity, 1) < 0) {
				release_unsubscribe(hentity->pending_unsubscribe);
				shm_free(hentity);
				hentity = NULL;
				if(dbmode != PUA_DB_ONLY)
					lock_release(&HashT->p_records[hash_code].lock);
				goto error;
			}
		} else if(pua_subscribe_refresh(presentity) < 0) {
			shm_free(hentity);
			hentity = NULL;
			if(dbmode != PUA_DB_ONLY)
				lock_release(&HashT->p_records[hash_code].lock);
			goto error;
		}
		if(dbmode != PUA_DB_ONLY)
			lock_release(&HashT->p_records[hash_code].lock);

		LM_DBG("event parameter: %d\n", hentity->event);

		set_uac_req(&uac_r, &met, str_hdr, 0, td, TMCB_LOCAL_COMPLETED,
				subs_cback_func, (void *)hentity);
		result = tmb.t_request_within(&uac_r);
		if(result < 0) {
			restore_subscribe(
					hentity, hash_code, previous_desired, previous_expires);
			release_unsubscribe(hentity->pending_unsubscribe);
			shm_free(hentity);
			hentity = NULL;
			LM_ERR("while sending request with t_request\n");
			goto error;
		}
		if(uac_r.cb_flags & TMCB_LOCAL_REQUEST_DROP) {
			restore_subscribe(
					hentity, hash_code, previous_desired, previous_expires);
			release_unsubscribe(hentity->pending_unsubscribe);
			shm_free(hentity);
			hentity = NULL;
			goto done;
		}
	}


done:
	if(dbmode == PUA_DB_ONLY && pua_dbf.end_transaction) {
		if(pua_dbf.end_transaction(pua_db) < 0) {
			LM_ERR("in end_transaction\n");
			goto error;
		}
	}

	ret = 0;

error:
	pua_free_tm_dlg(td);
	pkg_free(str_hdr);
	free_results_puadb(res);

	if(dbmode == PUA_DB_ONLY && pua_dbf.abort_transaction) {
		if(pua_dbf.abort_transaction(pua_db) < 0)
			LM_ERR("in abort_transaction\n");
	}

	return ret;
}
