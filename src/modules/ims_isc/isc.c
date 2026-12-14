/*
 * $Id$
 *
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


#include "isc.h"

/**
 * Gets the mark of the AS the transaction sent its request to last, the one
 * a failure route handles the failure of: the mark in the request sent on
 * the last branch. Not worked out from the number of branches - an AS that
 * could not be reached may have none.
 * @param t - the transaction
 * @param mark - the mark to fill in, its aor to be freed by the caller
 * @returns 1 if the last branch went to an AS, 0 if not
 */
int isc_mark_get_from_last_branch(struct cell *t, isc_mark *mark)
{
	struct retr_buf *rb;
	str buf, x;
	char *p;

	if(t->nr_of_outgoings <= 0)
		return 0;
	rb = &t->uac[t->nr_of_outgoings - 1].request;
	if(rb->buffer == NULL || rb->buffer_len <= 0)
		return 0;

	buf.s = rb->buffer;
	buf.len = rb->buffer_len;
	while((p = str_casesearch_strz(&buf, ISC_MARK_USERNAME "@")) != NULL) {
		x.s = p;
		x.len = buf.s + buf.len - p;
		if(x.len >= ISC_MARK_USERNAME_LEN + 1 + isc_my_uri.len
				&& strncasecmp(x.s + ISC_MARK_USERNAME_LEN + 1, isc_my_uri.s,
						   isc_my_uri.len)
						   == 0) {
			isc_mark_get(x, mark);
			return 1;
		}
		buf.len -= p + ISC_MARK_USERNAME_LEN + 1 - buf.s;
		buf.s = p + ISC_MARK_USERNAME_LEN + 1;
	}
	return 0;
}

/**
 * Takes back what isc_forward() changed in the request for an AS that could
 * not be reached, so that it goes on as it came: to the next AS, or on in
 * the script if there is none.
 * @param msg - the SIP message
 * @param t - the transaction
 * @param dst_uri - the destination of the request before
 */
static void isc_forward_undo(
		struct sip_msg *msg, struct cell *t, str *dst_uri, int ruri_new)
{
	/* the Route to the AS with the mark, and the P-Served-User */
	isc_mark_drop_route(msg);
	if(dst_uri->len > 0)
		set_dst_uri(msg, dst_uri);
	else
		reset_dst_uri(msg);

	/* in a failure route that is all: the request is the transaction's, and
	 * the relay appends a branch for every AS; a request resumed after
	 * t_suspend() gets its unused request URI back */
	if(!is_route_type(REQUEST_ROUTE)) {
		if(ruri_new)
			ruri_mark_new();
		return;
	}
	/* the first relay saved the changes in the transaction's request, which
	 * builds the requests of failure routes */
	isc_mark_drop_lumps(t->uas.request->add_rm);
	/* the relay used the request URI up as a branch */
	ruri_mark_new();
}

/**
 *	Forwards the message to the application server.
 * - Marks the message
 * - fills routes
 * - replaces dst_uri
 * @param msg - the SIP message
 * @param m  - the isc_match that matched with info about where to forward it
 * @param mark  - the isc_mark that should be used to mark the message
 * @param status - the state of the isc_mark
 * @returns #ISC_RETURN_TRUE if OK, #ISC_RETURN_BREAK if the request was
 * answered, #ISC_RETURN_SKIPPED if the AS could not be reached and the
 * default handling is to go on without it (the request unchanged),
 * #ISC_RETURN_ERROR if not
 */
int isc_forward(struct sip_msg *msg, isc_match *m, isc_mark *mark,
		enum isc_mark_status status)
{
	struct cell *t;
	ticks_t fr_timeout, fr_inv_timeout;
	str dst_uri = STR_NULL;
	int ret;
	/* 3GPP TS 23.218 6.4.2 and 6.5.2: after fetching an unregistered
	 * served user's profile, the S-CSCF applies its iFC and forwards a
	 * matching initial request to the selected AS. Kamailio resumes the
	 * suspended request via t_continue() in a failure route, where its
	 * Request-URI can still be unused. A genuine AS failure has already
	 * used it and needs a new branch for the next AS. */
	int ruri_new = ruri_get_forking_state();

	// The request's transaction; if there is none yet, creates one. Not
	// t_get_trans_ident() to find out: it logs an error for every request
	// that has none, which is every first request.
	t = isc_tmb.t_gett();
	if(t == NULL || t == T_UNDEFINED) {
		LM_DBG("SIP message without transaction. OK - first request\n");
		if(isc_tmb.t_newtran(msg) < 0) {
			LM_ERR("failed creating SIP transaction\n");
			return ISC_RETURN_ERROR;
		}
		// No transaction after all (shared memory exhausted): the timers
		// below are the transaction's, there is nothing to forward with
		t = isc_tmb.t_gett();
		if(t == NULL || t == T_UNDEFINED) {
			LM_ERR("SIP message still without transaction\n");
			return ISC_RETURN_ERROR;
		}
		LM_DBG("New SIP message transaction %u %u\n", t->hash_index, t->label);
	} else {
		LM_INFO("Transaction %u %u exists. Retransmission?\n", t->hash_index,
				t->label);
	}

	/* the destination before, back if the AS cannot be reached */
	if(msg->dst_uri.len > 0 && pkg_str_dup(&dst_uri, &msg->dst_uri) < 0)
		return ISC_RETURN_ERROR;

	/* only now, with the transaction there, change the request for the AS:
	 * a request that fails above goes on in the script unchanged */
	if(set_dst_uri(msg, &m->server_name) < 0) {
		LM_ERR("error setting the destination to AS (%.*s)\n",
				STR_FMT(&m->server_name));
		ret = ISC_RETURN_ERROR;
		goto done;
	}
	LM_DBG("marking for AS <%.*s>\n", m->server_name.len, m->server_name.s);
	isc_mark_set(msg, m, mark);

	/* in a failure route the request URI is used up: a branch is needed for
	 * every AS, whether a mark was found or not; with the request URI still
	 * unused the relay forwards it, and a branch would send the request to
	 * the AS a second time */
	if((status & ISCMARK_FAILURE) && !ruri_new)
		append_branch(msg, &(msg->first_line.u.request.uri), &(msg->dst_uri), 0,
				Q_UNSPECIFIED, 0, 0, 0, 0, 0, 0);

	/* set the timeout timers to a lower value */

	fr_timeout = t->fr_timeout;
	fr_inv_timeout = t->fr_inv_timeout;
	t->fr_timeout = S_TO_TICKS(isc_fr_timeout) / 1000;
	t->fr_inv_timeout = S_TO_TICKS(isc_fr_inv_timeout) / 1000;

	/* the 100 t_relay() would send for an INVITE, the processing might take
	 * long - DNS */
	if(is_route_type(REQUEST_ROUTE) && msg->REQ_METHOD == METHOD_INVITE
			&& (t->flags & T_AUTO_INV_100) && t->uas.status < 100)
		isc_tmb.t_reply(msg, 100, "Trying");

	/* send it - not with t_relay(): if it cannot be sent, the default
	 * handling below answers it, not tm's internal reply (in a request route
	 * a delayed one, sent at the end of the script whatever became of the
	 * request); with no proxy, to the dst_uri set above */
	ret = isc_tmb.t_forward_nonack(msg, NULL);

	/* recover the timeouts */
	t->fr_timeout = fr_timeout;
	t->fr_inv_timeout = fr_inv_timeout;

	/* a request that cannot be forwarded to the AS - its name does not
	 * resolve, the send fails... - gets the default handling of the iFC that
	 * named it, like one the AS does not answer (TS 24.229 5.4.3.2, 5.4.3.3) */
	if(ret > 0) {
		LM_INFO("Message forwarded to AS (%.*s)\n", STR_FMT(&m->server_name));
		ret = ISC_RETURN_TRUE;
	} else if(t->flags & T_CANCELED) {
		/* answered by the CANCEL, nothing to trigger anymore */
		LM_INFO("Not forwarded to AS (%.*s): transaction canceled\n",
				STR_FMT(&m->server_name));
		ret = ISC_RETURN_BREAK;
	} else if(m->default_handling == IFC_SESSION_TERMINATED) {
		LM_ERR("Error forwarding message to AS (%.*s): %d, terminating\n",
				STR_FMT(&m->server_name), ret);
		isc_tmb.t_reply(msg, IFC_AS_UNAVAILABLE_STATUS_CODE,
				"Server Internal Error (AS Failure)");
		ret = ISC_RETURN_BREAK;
	} else {
		/* IFC_SESSION_CONTINUED: as if the AS let the request through */
		LM_ERR("Error forwarding message to AS (%.*s): %d, skipped\n",
				STR_FMT(&m->server_name), ret);
		isc_forward_undo(msg, t, &dst_uri, ruri_new);
		ret = ISC_RETURN_SKIPPED;
	}

done:
	if(dst_uri.s)
		pkg_free(dst_uri.s);
	return ret;
}
