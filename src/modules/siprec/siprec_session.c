/*
 * siprec module
 *
 * Copyright (C) 2026 Torrey Searle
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
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 */

/**
 * \file
 * \brief siprec :: recording sessions
 * \ingroup siprec
 *
 * A recording session is a child call of the recorded dialog: the media is
 * subscribed in rtpengine, the offer is sent to the recording server in an
 * INVITE and its answer is handed back to rtpengine.
 */

#include <stdio.h>
#include <string.h>

#include <libxml/tree.h>

#include "../../core/dprint.h"
#include "../../core/mem/mem.h"
#include "../../core/mem/shm_mem.h"
#include "../../core/trim.h"
#include "../../core/ut.h"
#include "../../core/fmsg.h"
#include "../../core/parser/parse_from.h"
#include "../../core/parser/parse_to.h"
#include "../../core/parser/parse_uri.h"
#include "../../core/parser/parse_content.h"
#include "../dialog/dlg_hash.h"
#include "siprec_event.h"
#include "siprec_metadata.h"
#include "siprec_session.h"

#define SIPREC_CALLID_PREFIX "siprec-"

/* stops a script retrying forever from the event route */
#define SIPREC_MAX_ATTEMPTS 10

/* the recorded call, kept so that a failed recording can be started again */
enum
{
	SIPREC_CALLID, /* of the recorded call */
	SIPREC_FROM_TAG,
	SIPREC_CALLEE_TAG,
	SIPREC_CALLER_AOR,
	SIPREC_CALLER_DISPLAY,
	SIPREC_CALLEE_AOR,
	SIPREC_CALLEE_DISPLAY,
	SIPREC_CALLER_BLOCK,
	SIPREC_CALLEE_BLOCK,
	SIPREC_EXTENSIONDATA,
	SIPREC_SESSION_ID,
	SIPREC_TO_TAG, /* of the rtpengine subscription */
	SIPREC_URI,	   /* recording server */
	SIPREC_NEXTHOP,
	SIPREC_FIELDS
};

typedef struct siprec_call
{
	dlg_iuid_t parent; /* the recorded dialog */
	int attempt;
	str f[SIPREC_FIELDS];
} siprec_call_t;

/* the failed recording, while the event route runs */
static siprec_call_t *siprec_failed_call = NULL;


/* rtpengine reads "--" and ".." in flag values as escapes of "=" and " " */
static int siprec_has_escape(str *tag)
{
	int i;

	for(i = 0; i + 1 < tag->len; i++) {
		if((tag->s[i] == '-' && tag->s[i + 1] == '-')
				|| (tag->s[i] == '.' && tag->s[i + 1] == '.'))
			return 1;
	}
	return 0;
}


/* copy of the call in shared memory, in one block */
static siprec_call_t *siprec_call_clone(siprec_call_t *call)
{
	siprec_call_t *clone;
	int size = sizeof(siprec_call_t);
	char *p;
	int i;

	for(i = 0; i < SIPREC_FIELDS; i++)
		size += call->f[i].len;
	clone = shm_malloc(size);
	if(clone == NULL) {
		SHM_MEM_ERROR;
		return NULL;
	}
	*clone = *call;
	p = (char *)(clone + 1);
	for(i = 0; i < SIPREC_FIELDS; i++) {
		clone->f[i].s = p;
		if(call->f[i].len > 0)
			memcpy(p, call->f[i].s, call->f[i].len);
		p += call->f[i].len;
	}
	return clone;
}


static void siprec_call_free(void *param)
{
	shm_free(param);
}


/* store a variable in the recorded dialog, or remove it if value is NULL */
static void siprec_set_var(struct dlg_cell *dlg, char *name, str *value)
{
	str key;

	key.s = name;
	key.len = strlen(name);
	if(siprec_dlgb.set_dlg_var(dlg, &key, value) < 0)
		LM_WARN("failed to set $dlg_var(%s)\n", name);
}


/* is the subscription to_tag still the recording of the dialog? */
static int siprec_is_current(struct dlg_cell *dlg, str *to_tag)
{
	str key = str_init("siprec_to_tag");
	str value = STR_NULL;
	int ret;

	if(siprec_dlgb.get_dlg_vardup(dlg, &key, &value) < 0 || value.s == NULL)
		return 0;
	ret = STR_EQ(value, *to_tag);
	pkg_free(value.s);
	return ret;
}


static void siprec_unsubscribe(str *callid, str *to_tag)
{
	struct rtpengine_session sess;

	memset(&sess, 0, sizeof(sess));
	sess.branch = RTPENGINE_ALL_BRANCHES;
	sess.callid = callid;
	if(siprec_rtpeb.rtpengine_unsubscribe(&sess, to_tag, NULL) < 0)
		LM_WARN("failed to unsubscribe from call [%.*s]\n", callid->len,
				callid->s);
}


/* hand the SDP answer of the recording server to rtpengine */
static void siprec_subscribe_answer(siprec_call_t *call, sip_msg_t *rpl)
{
	struct rtpengine_session sess;
	str flags = STR_NULL;
	str body;
	int size;

	body.s = get_body(rpl);
	if(body.s == NULL || (body.len = rpl->buf + rpl->len - body.s) <= 0) {
		LM_ERR("no SDP answer from the recording server of call [%.*s]\n",
				STR_FMT(&call->f[SIPREC_CALLID]));
		return;
	}

	/* the tags in the flags override the ones of the reply */
	size = call->f[SIPREC_TO_TAG].len + call->f[SIPREC_FROM_TAG].len + 32;
	flags.s = pkg_malloc(size);
	if(flags.s == NULL) {
		PKG_MEM_ERROR;
		return;
	}
	flags.len = snprintf(
			flags.s, size, "to-tag=%.*s", STR_FMT(&call->f[SIPREC_TO_TAG]));
	if(!siprec_has_escape(&call->f[SIPREC_FROM_TAG]))
		flags.len += snprintf(flags.s + flags.len, size - flags.len,
				" from-tag=%.*s", STR_FMT(&call->f[SIPREC_FROM_TAG]));

	memset(&sess, 0, sizeof(sess));
	sess.msg = rpl; /* rtpengine takes the SDP from here */
	sess.branch = RTPENGINE_ALL_BRANCHES;
	sess.callid = &call->f[SIPREC_CALLID];
	if(siprec_rtpeb.rtpengine_subscribe_answer(
			   &sess, &call->f[SIPREC_TO_TAG], &flags, &body)
			< 0)
		LM_ERR("failed to answer the subscription of call [%.*s]\n",
				STR_FMT(&call->f[SIPREC_CALLID]));
	pkg_free(flags.s);
}


/*
 * The recording server could not be reached or refused the session: run the
 * event route with the recorded dialog in context, so that the script can try
 * another server.
 */
static void siprec_failed(siprec_call_t *call, siprec_failure_t *failure)
{
	siprec_call_t *backup;
	struct dlg_cell *dlg;
	dlg_iuid_t previous = {0};

	failure->uri = call->f[SIPREC_URI];
	failure->nexthop = call->f[SIPREC_NEXTHOP];
	failure->attempt = call->attempt;
	failure->metadata[SIPREC_MD_CALLER] = call->f[SIPREC_CALLER_BLOCK];
	failure->metadata[SIPREC_MD_CALLEE] = call->f[SIPREC_CALLEE_BLOCK];
	failure->metadata[SIPREC_MD_EXTENSIONDATA] = call->f[SIPREC_EXTENSIONDATA];
	failure->metadata[SIPREC_MD_SESSION_ID] = call->f[SIPREC_SESSION_ID];

	LM_NOTICE("recording of call [%.*s] failed: %d from [%.*s]\n",
			STR_FMT(&call->f[SIPREC_CALLID]), failure->status,
			STR_FMT(&failure->uri));
	siprec_unsubscribe(&call->f[SIPREC_CALLID], &call->f[SIPREC_TO_TAG]);

	/* nothing more to do if the recorded call is over */
	if(siprec_dlgb.set_ctx_dialog(&call->parent, &previous) < 0)
		return;
	dlg = siprec_dlgb.get_dlg(faked_msg_next());
	if(dlg == NULL)
		goto restore;
	/* or if the script stopped or replaced this recording */
	if(siprec_is_current(dlg, &call->f[SIPREC_TO_TAG])) {
		siprec_set_var(dlg, "siprec_child", NULL);
		siprec_set_var(dlg, "siprec_to_tag", NULL);

		backup = siprec_failed_call;
		siprec_failed_call = call;
		siprec_event_failed(failure);
		siprec_failed_call = backup;
	}
	siprec_dlgb.release_dlg(dlg);

restore:
	siprec_dlgb.set_ctx_dialog(&previous, NULL);
}


/* dialog callback of the child call towards the recording server */
static void siprec_child_cb(
		struct dlg_cell *dlg, int type, struct dlg_cb_params *params)
{
	siprec_call_t *call = (siprec_call_t *)*params->param;
	siprec_failure_t failure;
	sip_msg_t *rpl = params->rpl;

	if(type == DLGCB_CONFIRMED_NA) {
		if(rpl == NULL || rpl == FAKED_REPLY)
			return;
		siprec_subscribe_answer(call, rpl);
	} else if(type == DLGCB_FAILED) {
		memset(&failure, 0, sizeof(siprec_failure_t));
		failure.status = 408;
		failure.reason = (str)str_init("Request Timeout");
		failure.timeout = 1;
		if(rpl != NULL && rpl != FAKED_REPLY) {
			failure.status = rpl->first_line.u.reply.statuscode;
			failure.reason = rpl->first_line.u.reply.reason;
			failure.timeout = 0;
		}
		failure.callid = dlg->callid;
		siprec_failed(call, &failure);
	}
}


/* look up the headers the script already provides */
static int siprec_check_headers(
		str *headers, str *callid, int *has_from, int *has_to)
{
	sip_msg_t hmsg;
	int ret = 0;

	callid->len = 0;
	*has_from = *has_to = 0;
	if(headers->len <= 0)
		return 0;

	memset(&hmsg, 0, sizeof(sip_msg_t));
	hmsg.len = headers->len;
	hmsg.buf = hmsg.unparsed = headers->s;
	if(parse_headers(&hmsg, HDR_EOH_F, 0) < 0) {
		LM_ERR("invalid headers\n");
		ret = -1;
		goto done;
	}
	if(hmsg.content_type != NULL || hmsg.content_length != NULL) {
		LM_ERR("Content-Type and Content-Length are set by the module\n");
		ret = -1;
		goto done;
	}
	if(hmsg.callid != NULL)
		*callid = hmsg.callid->body; /* points into headers */
	*has_from = (hmsg.from != NULL);
	*has_to = (hmsg.to != NULL);

done:
	if(hmsg.headers)
		free_hdr_field_lst(hmsg.headers);
	return ret;
}


static void siprec_add_str(xmlBufferPtr buf, str *s)
{
	if(s->len > 0)
		xmlBufferAdd(buf, BAD_CAST s->s, s->len);
}


static void siprec_add_cstr(xmlBufferPtr buf, const char *s)
{
	xmlBufferCat(buf, BAD_CAST s);
}


/* default description of a party, from a From or To header */
static void siprec_party_defaults(siprec_party_t *party, to_body_t *body)
{
	struct sip_uri uri;

	party->aor = body->uri;
	party->display = body->display;
	trim(&party->display);
	if(party->display.len >= 2 && party->display.s[0] == '"'
			&& party->display.s[party->display.len - 1] == '"') {
		party->display.s++;
		party->display.len -= 2;
	}
	if(party->display.len == 0
			&& parse_uri(body->uri.s, body->uri.len, &uri) == 0)
		party->display = uri.user;
}


/* take the description of the recorded call from a message of that call */
static int siprec_call_from_msg(
		sip_msg_t *msg, struct dlg_cell *dlg, siprec_call_t *call)
{
	siprec_party_t parties[2];
	str mfrom_tag, mto_tag;
	int caller_sends;

	if(parse_headers(msg, HDR_EOH_F, 0) < 0 || parse_from_header(msg) < 0
			|| msg->to == NULL || msg->callid == NULL) {
		LM_ERR("failed to parse the message\n");
		return -1;
	}
	mfrom_tag = get_from(msg)->tag_value;
	mto_tag = get_to(msg)->tag_value;
	if(mfrom_tag.len <= 0 || mto_tag.len <= 0) {
		LM_ERR("the message has no To tag: there are no two parties to record"
			   " yet\n");
		return -1;
	}

	/* the tags of the dialog tell which side the message belongs to */
	caller_sends = STR_EQ(dlg->tag[DLG_CALLER_LEG], mfrom_tag);
	memset(parties, 0, sizeof(parties));
	siprec_party_defaults(&parties[SIPREC_CALLER],
			caller_sends ? get_from(msg) : get_to(msg));
	siprec_party_defaults(&parties[SIPREC_CALLEE],
			caller_sends ? get_to(msg) : get_from(msg));

	call->attempt = 1;
	call->f[SIPREC_CALLID] = dlg->callid;
	call->f[SIPREC_FROM_TAG] = dlg->tag[DLG_CALLER_LEG];
	call->f[SIPREC_CALLEE_TAG] = caller_sends ? mto_tag : mfrom_tag;
	call->f[SIPREC_CALLER_AOR] = parties[SIPREC_CALLER].aor;
	call->f[SIPREC_CALLER_DISPLAY] = parties[SIPREC_CALLER].display;
	call->f[SIPREC_CALLEE_AOR] = parties[SIPREC_CALLEE].aor;
	call->f[SIPREC_CALLEE_DISPLAY] = parties[SIPREC_CALLEE].display;
	return 0;
}


int siprec_start_recording(sip_msg_t *msg, siprec_params_t *params)
{
	struct dlg_cell *dlg = NULL;
	struct rtpengine_session sess;
	struct rtpengine_streams streams;
	siprec_party_t parties[2];
	siprec_call_t source;
	siprec_call_t *call = NULL; /* copy owned by the child dialog */
	siprec_call_t *tmp = NULL;	/* copy used here */
	siprec_failure_t failure;
	dlg_child_cb_t cb;
	dlg_iuid_t child = {0};
	xmlBufferPtr headers = NULL;
	xmlBufferPtr body = NULL;
	str flags = STR_NULL, offer = STR_NULL, metadata = STR_NULL;
	str user_callid = STR_NULL;
	str hbuf = STR_NULL, bbuf = STR_NULL;
	str ruri, nexthop, socket = str_init("");
	str to_tag = STR_NULL;
	str var;
	str *sub_tag = NULL;
	char uuid[SIPREC_UUID_LEN + 1];
	char boundary[sizeof(SIPREC_CALLID_PREFIX) + SIPREC_UUID_LEN];
	char idbuf[2 * INT2STR_MAX_LEN + 2];
	str *f;
	int has_from, has_to;
	int subscribed = 0;
	int size;
	int ret = -1;

	memset(&cb, 0, sizeof(cb));
	if(params->sip_uri.len <= 0) {
		LM_ERR("no recording server URI\n");
		return -1;
	}
	dlg = siprec_dlgb.get_dlg(msg);
	if(dlg == NULL) {
		LM_ERR("no dialog for this message\n");
		return -1;
	}

	if(siprec_failed_call != NULL
			&& siprec_failed_call->parent.h_entry == dlg->h_entry
			&& siprec_failed_call->parent.h_id == dlg->h_id) {
		/* from the event route: record the same call again */
		if(siprec_failed_call->attempt >= SIPREC_MAX_ATTEMPTS) {
			LM_ERR("giving up after %d attempts\n", SIPREC_MAX_ATTEMPTS);
			goto done;
		}
		source = *siprec_failed_call;
		source.attempt++;
	} else {
		memset(&source, 0, sizeof(source));
		if(siprec_call_from_msg(msg, dlg, &source) < 0)
			goto done;
		source.parent.h_entry = dlg->h_entry;
		source.parent.h_id = dlg->h_id;
	}
	/* a retry keeps the fields which were not set again */
	if(params->md.set & (1 << SIPREC_MD_CALLER))
		source.f[SIPREC_CALLER_BLOCK] = params->md.field[SIPREC_MD_CALLER];
	if(params->md.set & (1 << SIPREC_MD_CALLEE))
		source.f[SIPREC_CALLEE_BLOCK] = params->md.field[SIPREC_MD_CALLEE];
	if(params->md.set & (1 << SIPREC_MD_EXTENSIONDATA))
		source.f[SIPREC_EXTENSIONDATA] =
				params->md.field[SIPREC_MD_EXTENSIONDATA];
	if(params->md.set & (1 << SIPREC_MD_SESSION_ID))
		source.f[SIPREC_SESSION_ID] = params->md.field[SIPREC_MD_SESSION_ID];
	source.f[SIPREC_URI] = params->sip_uri;
	source.f[SIPREC_NEXTHOP] = params->nexthop;
	source.f[SIPREC_TO_TAG].len = 0;

	/* the values may point into the message, the dialog or the failed call */
	tmp = siprec_call_clone(&source);
	if(tmp == NULL)
		goto done;
	f = tmp->f;

	if(siprec_check_headers(&params->headers, &user_callid, &has_from, &has_to)
			< 0)
		goto done;

	/* subscribe to the media of the two parties */
	size = f[SIPREC_FROM_TAG].len + f[SIPREC_CALLEE_TAG].len + params->flags.len
		   + 64;
	flags.s = pkg_malloc(size);
	if(flags.s == NULL) {
		PKG_MEM_ERROR;
		goto done;
	}
	if(siprec_has_escape(&f[SIPREC_FROM_TAG])
			|| siprec_has_escape(&f[SIPREC_CALLEE_TAG]))
		flags.len = snprintf(flags.s, size, "all");
	else
		flags.len = snprintf(flags.s, size, "from-tags=%.*s from-tags=%.*s",
				STR_FMT(&f[SIPREC_FROM_TAG]), STR_FMT(&f[SIPREC_CALLEE_TAG]));
	flags.len += snprintf(flags.s + flags.len, size - flags.len, " siprec %.*s",
			params->flags.len, params->flags.len > 0 ? params->flags.s : "");

	memset(&sess, 0, sizeof(sess));
	sess.msg = msg;
	sess.branch = RTPENGINE_ALL_BRANCHES;
	sess.callid = &f[SIPREC_CALLID];
	sess.from_tag = &f[SIPREC_FROM_TAG]; /* tells the legs of streams apart */
	memset(&streams, 0, sizeof(streams));
	if(siprec_rtpeb.rtpengine_subscribe_request(
			   &sess, &sub_tag, &flags, 0, &offer, &streams)
			< 0) {
		LM_ERR("rtpengine did not accept the subscription\n");
		goto done;
	}
	if(sub_tag == NULL) {
		LM_ERR("incomplete subscription reply of rtpengine\n");
		goto done;
	}
	subscribed = 1;
	to_tag = *sub_tag;
	if(offer.s == NULL || offer.len <= 0 || streams.count <= 0) {
		LM_ERR("rtpengine returned no media to record\n");
		goto done;
	}

	memset(parties, 0, sizeof(parties));
	parties[SIPREC_CALLER].block = f[SIPREC_CALLER_BLOCK];
	parties[SIPREC_CALLER].aor = f[SIPREC_CALLER_AOR];
	parties[SIPREC_CALLER].display = f[SIPREC_CALLER_DISPLAY];
	parties[SIPREC_CALLEE].block = f[SIPREC_CALLEE_BLOCK];
	parties[SIPREC_CALLEE].aor = f[SIPREC_CALLEE_AOR];
	parties[SIPREC_CALLEE].display = f[SIPREC_CALLEE_DISPLAY];
	if(siprec_build_metadata(&f[SIPREC_CALLID], &f[SIPREC_SESSION_ID], parties,
			   &f[SIPREC_EXTENSIONDATA], &streams, &metadata)
			< 0)
		goto done;

	headers = xmlBufferCreate();
	body = xmlBufferCreate();
	if(headers == NULL || body == NULL) {
		LM_ERR("failed to create the buffers\n");
		goto done;
	}

	siprec_uuid(uuid);
	snprintf(boundary, sizeof(boundary), SIPREC_CALLID_PREFIX "%s", uuid);

	if(!has_to) {
		siprec_add_cstr(headers, "To: <");
		siprec_add_str(headers, &params->sip_uri);
		siprec_add_cstr(headers, ">\r\n");
	}
	if(!has_from) {
		siprec_add_cstr(headers, "From: <");
		siprec_add_str(headers, &f[SIPREC_CALLER_AOR]);
		siprec_add_cstr(headers, ">\r\n");
	}
	if(user_callid.len <= 0) {
		/* siprec-<uuid>-<Call-ID of the recorded call> */
		siprec_uuid(uuid);
		siprec_add_cstr(headers, "Call-ID: " SIPREC_CALLID_PREFIX);
		siprec_add_cstr(headers, uuid);
		siprec_add_cstr(headers, "-");
		siprec_add_str(headers, &f[SIPREC_CALLID]);
		siprec_add_cstr(headers, "\r\n");
	}
	siprec_add_str(headers, &params->headers);
	if(params->headers.len > 0
			&& params->headers.s[params->headers.len - 1] != '\n')
		siprec_add_cstr(headers, "\r\n");
	siprec_add_cstr(headers, "MIME-Version: 1.0\r\n"
							 "Content-Type: multipart/mixed;boundary=");
	siprec_add_cstr(headers, boundary);
	siprec_add_cstr(headers, "\r\n");

	siprec_add_cstr(body, "--");
	siprec_add_cstr(body, boundary);
	siprec_add_cstr(body, "\r\nContent-Type: application/sdp\r\n\r\n");
	siprec_add_str(body, &offer);
	siprec_add_cstr(body, "\r\n--");
	siprec_add_cstr(body, boundary);
	siprec_add_cstr(body, "\r\nContent-Type: application/rs-metadata\r\n"
						  "Content-Disposition: recording-session\r\n\r\n");
	siprec_add_str(body, &metadata);
	siprec_add_cstr(body, "\r\n--");
	siprec_add_cstr(body, boundary);
	siprec_add_cstr(body, "--\r\n");

	hbuf.s = (char *)xmlBufferContent(headers);
	hbuf.len = xmlBufferLength(headers);
	bbuf.s = (char *)xmlBufferContent(body);
	bbuf.len = xmlBufferLength(body);

	tmp->f[SIPREC_TO_TAG] = to_tag;
	call = siprec_call_clone(tmp);
	if(call == NULL)
		goto done;
	cb.types = DLGCB_CONFIRMED_NA | DLGCB_FAILED;
	cb.callback = siprec_child_cb;
	cb.param = call;
	cb.callback_param_free = siprec_call_free;

	/* needed to end the recording while the call goes on */
	siprec_set_var(dlg, "siprec_to_tag", &to_tag);

	ruri = params->sip_uri;
	nexthop = params->nexthop;
	if(nexthop.s == NULL)
		nexthop.s = "";
	if(siprec_dlgb.child_new_call(
			   &ruri, &nexthop, &socket, &hbuf, &bbuf, &cb, &child)
			< 0) {
		LM_ERR("failed to send the INVITE to [%.*s]\n",
				STR_FMT(&params->sip_uri));
		subscribed = 0;
		if(cb.registered) {
			/* the callbacks clean up and report the failure */
			ret = 1;
		} else if(siprec_event_enabled()) {
			/* it could not be sent: report that here */
			memset(&failure, 0, sizeof(siprec_failure_t));
			failure.status = 503;
			failure.reason = (str)str_init("Send Failure");
			siprec_failed(call, &failure);
			ret = 1;
		} else {
			siprec_unsubscribe(&tmp->f[SIPREC_CALLID], &to_tag);
			siprec_set_var(dlg, "siprec_to_tag", NULL);
		}
		goto done;
	}
	subscribed = 0;

	/* unless the attempt failed already and was replaced */
	if(siprec_is_current(dlg, &to_tag)) {
		var.s = idbuf;
		var.len = snprintf(
				idbuf, sizeof(idbuf), "%u:%u", child.h_entry, child.h_id);
		siprec_set_var(dlg, "siprec_child", &var);
	}
	ret = 1;

done:
	if(subscribed)
		siprec_unsubscribe(&tmp->f[SIPREC_CALLID], &to_tag);
	if(call != NULL && !cb.registered)
		shm_free(call);
	if(tmp != NULL)
		shm_free(tmp);
	if(headers != NULL)
		xmlBufferFree(headers);
	if(body != NULL)
		xmlBufferFree(body);
	if(metadata.s != NULL)
		xmlFree(metadata.s);
	if(offer.s != NULL)
		pkg_free(offer.s);
	if(sub_tag != NULL)
		shm_free(sub_tag);
	if(flags.s != NULL)
		pkg_free(flags.s);
	siprec_dlgb.release_dlg(dlg);
	return ret;
}
