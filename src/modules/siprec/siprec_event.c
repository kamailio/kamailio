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
 * \brief siprec :: event route and pseudo-variables
 * \ingroup siprec
 */

#include <string.h>

#include "../../core/dprint.h"
#include "../../core/ut.h"
#include "../../core/mem/mem.h"
#include "../../core/sr_module.h"
#include "../../core/route.h"
#include "../../core/action.h"
#include "../../core/receive.h"
#include "../../core/script_cb.h"
#include "../../core/fmsg.h"
#include "../../core/kemi.h"
#include "siprec_event.h"

str siprec_event_callback = STR_NULL;

static int siprec_failed_rt = -1;

/* set while the event route runs */
static siprec_failure_t *siprec_failure = NULL;

enum
{
	SIPREC_PV_STATUS = 1,
	SIPREC_PV_REASON,
	SIPREC_PV_TIMEOUT,
	SIPREC_PV_URI,
	SIPREC_PV_NEXTHOP,
	SIPREC_PV_CALLID,
	SIPREC_PV_ATTEMPT,
	/* writable, in the order of the SIPREC_MD_* fields */
	SIPREC_PV_CALLER,
	SIPREC_PV_CALLEE,
	SIPREC_PV_EXTENSIONDATA,
	SIPREC_PV_SESSION_ID
};

/* metadata set by the script for the current message */
static struct
{
	unsigned int msg_id;
	int pid;
	siprec_md_t md;
} siprec_md_pending;

static struct
{
	str name;
	int id;
} siprec_pv_names[] = {{str_init("status"), SIPREC_PV_STATUS},
		{str_init("reason"), SIPREC_PV_REASON},
		{str_init("timeout"), SIPREC_PV_TIMEOUT},
		{str_init("uri"), SIPREC_PV_URI},
		{str_init("nexthop"), SIPREC_PV_NEXTHOP},
		{str_init("callid"), SIPREC_PV_CALLID},
		{str_init("attempt"), SIPREC_PV_ATTEMPT},
		{str_init("caller"), SIPREC_PV_CALLER},
		{str_init("callee"), SIPREC_PV_CALLEE},
		{str_init("extensiondata"), SIPREC_PV_EXTENSIONDATA},
		{str_init("session_id"), SIPREC_PV_SESSION_ID}, {STR_NULL, 0}};


void siprec_md_free(siprec_md_t *md)
{
	int i;

	for(i = 0; i < SIPREC_MD_FIELDS; i++) {
		if(md->field[i].s != NULL)
			pkg_free(md->field[i].s);
	}
	memset(md, 0, sizeof(siprec_md_t));
}


void siprec_md_clear(void)
{
	siprec_md_free(&siprec_md_pending.md);
}


static int siprec_md_is_for(sip_msg_t *msg)
{
	return siprec_md_pending.md.set != 0 && siprec_md_pending.msg_id == msg->id
		   && siprec_md_pending.pid == msg->pid;
}


void siprec_md_take(sip_msg_t *msg, siprec_md_t *md)
{
	memset(md, 0, sizeof(siprec_md_t));
	if(siprec_md_is_for(msg)) {
		/* handed over: a failure event may set values during a recording */
		*md = siprec_md_pending.md;
		memset(&siprec_md_pending.md, 0, sizeof(siprec_md_t));
	}
	siprec_md_clear();
}


void siprec_event_init(void)
{
	siprec_failed_rt = route_lookup(&event_rt, "siprec:failed");
	if(siprec_failed_rt >= 0 && event_rt.rlist[siprec_failed_rt] == NULL)
		siprec_failed_rt = -1;
}


int siprec_event_enabled(void)
{
	return siprec_event_callback.len > 0 || siprec_failed_rt >= 0;
}


void siprec_event_failed(siprec_failure_t *failure)
{
	siprec_failure_t *backup;
	sr_kemi_eng_t *keng = NULL;
	str evname = str_init("siprec:failed");
	sip_msg_t *fmsg;
	int bkroute;

	if(siprec_event_callback.len > 0) {
		keng = sr_kemi_eng_get();
		if(keng == NULL) {
			LM_ERR("event callback set, but no KEMI engine\n");
			return;
		}
	} else if(siprec_failed_rt < 0) {
		return;
	}

	fmsg = faked_msg_next();
	if(exec_pre_script_cb(fmsg, LOCAL_CB_TYPE) <= 0)
		return;

	/* the route may start another recording, which can fail at once */
	backup = siprec_failure;
	siprec_failure = failure;
	bkroute = get_route_type();
	set_route_type(LOCAL_ROUTE);
	if(keng != NULL) {
		if(sr_kemi_route(
				   keng, fmsg, EVENT_ROUTE, &siprec_event_callback, &evname)
				< 0)
			LM_ERR("error running the KEMI callback of %s\n", evname.s);
	} else {
		run_top_route(event_rt.rlist[siprec_failed_rt], fmsg, 0);
	}
	set_route_type(bkroute);
	siprec_failure = backup;
	exec_post_script_cb(fmsg, LOCAL_CB_TYPE);
}


int pv_parse_siprec_name(pv_spec_p sp, str *in)
{
	int i;

	if(sp == NULL || in == NULL || in->len <= 0)
		return -1;

	for(i = 0; siprec_pv_names[i].name.s != NULL; i++) {
		if(in->len == siprec_pv_names[i].name.len
				&& memcmp(in->s, siprec_pv_names[i].name.s, in->len) == 0) {
			sp->pvp.pvn.type = PV_NAME_INTSTR;
			sp->pvp.pvn.u.isname.type = 0;
			sp->pvp.pvn.u.isname.name.n = siprec_pv_names[i].id;
			return 0;
		}
	}
	LM_ERR("unknown name in $siprec(%.*s)\n", in->len, in->s);
	return -1;
}


int pv_get_siprec(sip_msg_t *msg, pv_param_t *param, pv_value_t *res)
{
	siprec_failure_t *f = siprec_failure;
	str *value = NULL;
	int field;
	int id;

	if(param == NULL)
		return -1;
	id = param->pvn.u.isname.name.n;

	if(id >= SIPREC_PV_CALLER) {
		/* what the next recording of this message is going to use */
		field = id - SIPREC_PV_CALLER;
		if(siprec_md_is_for(msg) && (siprec_md_pending.md.set & (1 << field)))
			value = &siprec_md_pending.md.field[field];
		else if(f != NULL)
			value = &f->metadata[field];
		if(value == NULL || value->len <= 0)
			return pv_get_null(msg, param, res);
		return pv_get_strval(msg, param, res, value);
	}

	if(f == NULL)
		return pv_get_null(msg, param, res);

	switch(param->pvn.u.isname.name.n) {
		case SIPREC_PV_STATUS:
			return pv_get_sintval(msg, param, res, f->status);
		case SIPREC_PV_REASON:
			return pv_get_strval(msg, param, res, &f->reason);
		case SIPREC_PV_TIMEOUT:
			return pv_get_sintval(msg, param, res, f->timeout);
		case SIPREC_PV_URI:
			return pv_get_strval(msg, param, res, &f->uri);
		case SIPREC_PV_NEXTHOP:
			return pv_get_strval(msg, param, res, &f->nexthop);
		case SIPREC_PV_CALLID:
			return pv_get_strval(msg, param, res, &f->callid);
		case SIPREC_PV_ATTEMPT:
			return pv_get_sintval(msg, param, res, f->attempt);
		default:
			return pv_get_null(msg, param, res);
	}
}


int pv_set_siprec(sip_msg_t *msg, pv_param_t *param, int op, pv_value_t *val)
{
	str value = STR_NULL;
	int field;
	int id;

	if(msg == NULL || param == NULL)
		return -1;
	id = param->pvn.u.isname.name.n;
	if(id < SIPREC_PV_CALLER) {
		LM_ERR("this $siprec() name is read only\n");
		return -1;
	}
	field = id - SIPREC_PV_CALLER;

	/* $null and the empty string leave the field blank */
	if(val != NULL && !(val->flags & PV_VAL_NULL)) {
		if(!(val->flags & PV_VAL_STR)) {
			LM_ERR("$siprec() takes a string\n");
			return -1;
		}
		/* copied first, the value may be the one being replaced */
		if(val->rs.len > 0 && pkg_str_dup(&value, &val->rs) < 0)
			return -1;
	}

	if(!siprec_md_is_for(msg))
		siprec_md_clear();
	if(siprec_md_pending.md.field[field].s != NULL)
		pkg_free(siprec_md_pending.md.field[field].s);
	siprec_md_pending.md.field[field] = value;
	siprec_md_pending.md.set |= (1 << field);
	siprec_md_pending.msg_id = msg->id;
	siprec_md_pending.pid = msg->pid;
	return 0;
}
