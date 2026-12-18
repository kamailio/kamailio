/**
 * dispatcher module - load balancing
 *
 * Copyright (C) 2004-2005 FhG Fokus
 * Copyright (C) 2006 Voice Sistem SRL
 * Copyright (C) 2015 Daniel-Constantin Mierla (asipto.com)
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

/*! \file
 * \ingroup dispatcher
 * \brief Dispatcher :: Dispatch
 */

/*! \defgroup dispatcher Dispatcher :: Load balancing and failover module
 * 	The dispatcher module implements a set of functions for distributing SIP requests on a
 *	set of servers, but also grouping of server resources.
 *
 *	- The module has an internal API exposed to other modules.
 *	- The module implements a couple of MI functions for managing the list of server resources
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/types.h>
#include <unistd.h>

#include "../../core/sr_module.h"
#include "../../core/dprint.h"
#include "../../core/error.h"
#include "../../core/ut.h"
#include "../../core/route.h"
#include "../../core/timer_proc.h"
#include "../../core/mem/mem.h"
#include "../../core/mod_fix.h"
#include "../../core/rpc.h"
#include "../../core/rpc_lookup.h"
#include "../../core/kemi.h"

#include "ds_ht.h"
#include "dispatch.h"
#include "config.h"
#include "api.h"

MODULE_VERSION

/* clang-format off */
#define DS_SET_ID_COL			"setid"
#define DS_DEST_URI_COL			"destination"
#define DS_DEST_FLAGS_COL		"flags"
#define DS_DEST_PRIORITY_COL	"priority"
#define DS_DEST_ATTRS_COL		"attrs"
#define DS_TABLE_NAME			"dispatcher"

/** parameters */
char *dslistfile = CFG_DIR"dispatcher.list";
int  ds_force_dst   = 1;
int  ds_flags       = 0;
int  ds_use_default = 0;
str ds_xavp_dst = str_init("_dsdst_");
int ds_xavp_dst_mode = 0;
str ds_xavp_ctx = str_init("_dsctx_");
int ds_xavp_ctx_mode = 0;

str hash_pvar_param = STR_NULL;

str ds_xavp_dst_addr = str_init("uri");
str ds_xavp_dst_grp = str_init("grp");
str ds_xavp_dst_dstidx = str_init("dstidx");
str ds_xavp_dst_dstid = str_init("dstid");
str ds_xavp_dst_attrs = str_init("attrs");
str ds_xavp_dst_sock = str_init("sock");
str ds_xavp_dst_sockmap_set = str_init("sockmap_set");
str ds_xavp_dst_sockmap_udp = str_init("sockmap_udp");
str ds_xavp_dst_sockmap_tcp = str_init("sockmap_tcp");
str ds_xavp_dst_sockmap_tls = str_init("sockmap_tls");
str ds_xavp_dst_sockmap_sctp = str_init("sockmap_sctp");
str ds_xavp_dst_socket = str_init("socket");
str ds_xavp_dst_sockname = str_init("sockname");

str ds_xavp_ctx_cnt = str_init("cnt");


pv_elem_t * hash_param_model = NULL;

int probing_threshold = 1; /* number of failed requests, before a destination
							* is taken into probing */
int inactive_threshold = 1; /* number of replied requests, before a destination
							 * is taken into back in active state */
str ds_ping_method = str_init("OPTIONS");
str ds_ping_from   = str_init("sip:dispatcher@localhost");
static int ds_ping_interval = 0;
int ds_ping_latency_stats = 0;
int ds_ping_fr_timeout = 0;
int ds_retain_latency_stats = 0;
int ds_latency_estimator_alpha_i = 100;
float ds_latency_estimator_alpha = 0.1f;
int ds_probing_mode = DS_PROBE_NONE;

static str ds_ping_reply_codes_str= STR_NULL;
static int** ds_ping_reply_codes = NULL;
static int* ds_ping_reply_codes_cnt;

str ds_default_socket = STR_NULL;
str ds_default_sockname = STR_NULL;
str ds_ping_socket = STR_NULL;
struct socket_info * ds_default_sockinfo = NULL;

int ds_hash_size = 0;
int ds_hash_expire = 7200;
int ds_hash_initexpire = 7200;
int ds_hash_check_interval = 30;
int ds_timer_mode = 0;
int ds_attrs_none = 0;
int ds_load_mode = 0;
uint32_t ds_dns_mode = DS_DNS_MODE_INIT;
static int ds_dns_interval = 600;
int ds_dns_ttl = 0;
int ds_dns_match_all = 0;

str ds_outbound_proxy = STR_NULL;

/* tm */
struct tm_binds tmb;

/*db */
str ds_db_url            = STR_NULL;
str ds_set_id_col        = str_init(DS_SET_ID_COL);
str ds_dest_uri_col      = str_init(DS_DEST_URI_COL);
str ds_dest_flags_col    = str_init(DS_DEST_FLAGS_COL);
str ds_dest_priority_col = str_init(DS_DEST_PRIORITY_COL);
str ds_dest_attrs_col    = str_init(DS_DEST_ATTRS_COL);
str ds_table_name        = str_init(DS_TABLE_NAME);

str ds_setid_pvname   = STR_NULL;
pv_spec_t ds_setid_pv;
str ds_attrs_pvname   = STR_NULL;
pv_spec_t ds_attrs_pv;

str ds_event_callback = STR_NULL;
int ds_event_callback_mode = DS_EVRTMODE_RUNTIME;
str ds_db_extra_attrs = STR_NULL;
param_t *ds_db_extra_attrs_list = NULL;

static int ds_reload_delta = 0;
static time_t *ds_rpc_reload_time = NULL;

/** module functions */
static int mod_init(void);
static int child_init(int);

static int ds_parse_reply_codes();
static int ds_init_rpc(void);

static int w_ds_select(sip_msg_t*, char*, char*);
static int w_ds_select_limit(sip_msg_t*, char*, char*, char*);
static int w_ds_select_dns0(sip_msg_t*, char*, char*);
static int w_ds_select_dns1(sip_msg_t*, char*, char*);
static int w_ds_select_dst(struct sip_msg*, char*, char*);
static int w_ds_select_dst_limit(struct sip_msg*, char*, char*, char*);
static int w_ds_select_domain(struct sip_msg*, char*, char*);
static int w_ds_select_domain_limit(struct sip_msg*, char*, char*, char*);
static int w_ds_select_routes(sip_msg_t*, char*, char*);
static int w_ds_select_routes_limit(sip_msg_t*, char*, char*, char*);
static int w_ds_next_dst(struct sip_msg*, char*, char*);
static int w_ds_next_domain(struct sip_msg*, char*, char*);
static int w_ds_set_dst(struct sip_msg*, char*, char*);
static int w_ds_set_domain(struct sip_msg*, char*, char*);
static int w_ds_mark_dst0(struct sip_msg*, char*, char*);
static int w_ds_mark_dst1(struct sip_msg*, char*, char*);
static int w_ds_mark_addr(struct sip_msg *msg, char *state, char *group,
		char *uri);
static int w_ds_load_unset(struct sip_msg*, char*, char*);
static int w_ds_load_unset_cid(struct sip_msg*, char*, char*);
static int w_ds_load_update(struct sip_msg*, char*, char*);

static int w_ds_is_from_list0(struct sip_msg*, char*, char*);
static int w_ds_is_from_list1(struct sip_msg*, char*, char*);
static int w_ds_is_from_list2(struct sip_msg*, char*, char*);
static int w_ds_is_from_list3(struct sip_msg*, char*, char*, char*);
static int w_ds_list_exist(struct sip_msg*, char*, char*);
static int w_ds_reload(struct sip_msg* msg, char*, char*);

static int w_ds_is_active(sip_msg_t *msg, char *pset, char *p2);
static int w_ds_is_active_uri(sip_msg_t *msg, char *pset, char *puri);
static int w_ds_dsg_fetch(sip_msg_t *msg, char *pset, char *p2);
static int w_ds_dsg_fetch_uri(sip_msg_t *msg, char *pset, char *puri);
static int w_ds_oc_set_attrs(sip_msg_t*, char*, char*, char*, char*, char*);

static int fixup_ds_is_from_list(void** param, int param_no);
static int fixup_free_ds_is_from_list(void** param, int param_no);

static void destroy(void);

static int ds_warn_fixup(void** param, int param_no);

static int pv_get_dsv(sip_msg_t *msg, pv_param_t *param, pv_value_t *res);
static int pv_parse_dsv(pv_spec_p sp, str *in);
static int pv_get_dsg(sip_msg_t *msg, pv_param_t *param, pv_value_t *res);
static int pv_parse_dsg(pv_spec_p sp, str *in);
static void ds_dsg_fetch(int dg);
static void ds_dsg_fetch_uri(int dg, str *uri);

static pv_export_t mod_pvs[] = {
	{ {"dsv", (sizeof("dsv")-1)}, PVT_OTHER, pv_get_dsv, 0,
		pv_parse_dsv, 0, 0, 0 },
	{ {"dsg", (sizeof("dsg")-1)}, PVT_OTHER, pv_get_dsg, 0,
		pv_parse_dsg, 0, 0, 0 },

	{ {0, 0}, 0, 0, 0, 0, 0, 0, 0 }
};

static cmd_export_t cmds[]={
	{"ds_select",    (cmd_function)w_ds_select,            2,
		fixup_igp_igp, fixup_free_igp_igp, ANY_ROUTE},
	{"ds_select",    (cmd_function)w_ds_select_limit,      3,
		fixup_igp_all, fixup_free_igp_all, REQUEST_ROUTE|FAILURE_ROUTE},
	{"ds_select_dns", (cmd_function)w_ds_select_dns0,      0,
		0, 0, REQUEST_ROUTE|FAILURE_ROUTE},
	{"ds_select_dns", (cmd_function)w_ds_select_dns1,      1,
		fixup_igp_null, fixup_free_igp_null, REQUEST_ROUTE|FAILURE_ROUTE},
	{"ds_select_dst",    (cmd_function)w_ds_select_dst,    2,
		fixup_igp_igp, fixup_free_igp_igp, REQUEST_ROUTE|FAILURE_ROUTE},
	{"ds_select_dst",    (cmd_function)w_ds_select_dst_limit,    3,
		fixup_igp_all, fixup_free_igp_all, REQUEST_ROUTE|FAILURE_ROUTE},
	{"ds_select_domain", (cmd_function)w_ds_select_domain, 2,
		fixup_igp_igp, fixup_free_igp_igp, REQUEST_ROUTE|FAILURE_ROUTE},
	{"ds_select_domain", (cmd_function)w_ds_select_domain_limit, 3,
		fixup_igp_all, fixup_free_igp_all, REQUEST_ROUTE|FAILURE_ROUTE},
	{"ds_select_routes", (cmd_function)w_ds_select_routes, 2,
		fixup_spve_spve, fixup_free_spve_spve, REQUEST_ROUTE|FAILURE_ROUTE},
	{"ds_select_routes", (cmd_function)w_ds_select_routes_limit, 3,
		fixup_spve_spve_igp, fixup_free_spve_spve_igp, REQUEST_ROUTE|FAILURE_ROUTE},
	{"ds_next_dst",      (cmd_function)w_ds_next_dst,      0,
		ds_warn_fixup, 0, REQUEST_ROUTE|FAILURE_ROUTE},
	{"ds_next_domain",   (cmd_function)w_ds_next_domain,   0,
		ds_warn_fixup, 0, REQUEST_ROUTE|FAILURE_ROUTE},
	{"ds_set_dst",       (cmd_function)w_ds_set_dst,      0,
		ds_warn_fixup, 0, REQUEST_ROUTE|FAILURE_ROUTE},
	{"ds_set_domain",    (cmd_function)w_ds_set_domain,   0,
		ds_warn_fixup, 0, REQUEST_ROUTE|FAILURE_ROUTE},
	{"ds_mark_dst",      (cmd_function)w_ds_mark_dst0,     0,
		ds_warn_fixup, 0, REQUEST_ROUTE|FAILURE_ROUTE|ONREPLY_ROUTE},
	{"ds_mark_dst",      (cmd_function)w_ds_mark_dst1,     1,
		ds_warn_fixup, 0, REQUEST_ROUTE|FAILURE_ROUTE|ONREPLY_ROUTE},
	{"ds_mark_addr",     (cmd_function)w_ds_mark_addr,     3,
		fixup_sis, fixup_free_sis, ANY_ROUTE},
	{"ds_is_from_list",  (cmd_function)w_ds_is_from_list0, 0,
		0, 0, REQUEST_ROUTE|FAILURE_ROUTE|ONREPLY_ROUTE|BRANCH_ROUTE},
	{"ds_is_from_list",  (cmd_function)w_ds_is_from_list1, 1,
		fixup_igp_null, fixup_free_igp_null, ANY_ROUTE},
	{"ds_is_from_list",  (cmd_function)w_ds_is_from_list2, 2,
		fixup_ds_is_from_list, fixup_free_ds_is_from_list, ANY_ROUTE},
	{"ds_is_from_list",  (cmd_function)w_ds_is_from_list3, 3,
		fixup_ds_is_from_list, fixup_free_ds_is_from_list, ANY_ROUTE},
	{"ds_list_exist",  (cmd_function)w_ds_list_exist, 1,
		fixup_igp_null, fixup_free_igp_null, ANY_ROUTE},
	{"ds_list_exists",  (cmd_function)w_ds_list_exist, 1,
		fixup_igp_null, fixup_free_igp_null, ANY_ROUTE},
	{"ds_load_unset",    (cmd_function)w_ds_load_unset,   0,
		0, 0, ANY_ROUTE},
	{"ds_load_unset",    (cmd_function)w_ds_load_unset_cid, 1,
		fixup_spve_null, fixup_free_spve_null, ANY_ROUTE},
	{"ds_load_update",   (cmd_function)w_ds_load_update,  0,
		0, 0, ANY_ROUTE},
	{"ds_is_active",  (cmd_function)w_ds_is_active, 1,
		fixup_igp_null, fixup_free_igp_null, ANY_ROUTE},
	{"ds_is_active",  (cmd_function)w_ds_is_active_uri, 2,
		fixup_igp_spve, fixup_free_igp_spve, ANY_ROUTE},
	{"bind_dispatcher",   (cmd_function)bind_dispatcher,  0,
		0, 0, 0},
	{"ds_reload", (cmd_function)w_ds_reload, 0,
		0, 0, ANY_ROUTE},
	{"ds_oc_set_attrs",  (cmd_function)w_ds_oc_set_attrs, 5,
		fixup_isiii, fixup_free_isiii, ANY_ROUTE},
	{"ds_dsg_fetch",  (cmd_function)w_ds_dsg_fetch, 1,
		fixup_igp_null, fixup_free_igp_null, ANY_ROUTE},
	{"ds_dsg_fetch_uri",  (cmd_function)w_ds_dsg_fetch_uri, 2,
		fixup_igp_spve, fixup_free_igp_spve, ANY_ROUTE},
	{0,0,0,0,0,0}
};


static param_export_t params[]={
	{"list_file",       PARAM_STRING, &dslistfile},
	{"db_url",		    PARAM_STR, &ds_db_url},
	{"table_name", 	    PARAM_STR, &ds_table_name},
	{"setid_col",       PARAM_STR, &ds_set_id_col},
	{"destination_col", PARAM_STR, &ds_dest_uri_col},
	{"flags_col",       PARAM_STR, &ds_dest_flags_col},
	{"priority_col",    PARAM_STR, &ds_dest_priority_col},
	{"attrs_col",       PARAM_STR, &ds_dest_attrs_col},
	{"force_dst",       PARAM_INT, &ds_force_dst},
	{"flags",           PARAM_INT, &ds_flags},
	{"use_default",     PARAM_INT, &ds_use_default},
	{"xavp_dst",        PARAM_STR, &ds_xavp_dst},
	{"xavp_dst_mode",   PARAM_INT, &ds_xavp_dst_mode},
	{"xavp_ctx",        PARAM_STR, &ds_xavp_ctx},
	{"xavp_ctx_mode",   PARAM_INT, &ds_xavp_ctx_mode},
	{"hash_pvar",       PARAM_STR, &hash_pvar_param},
	{"setid_pvname",    PARAM_STR, &ds_setid_pvname},
	{"attrs_pvname",    PARAM_STR, &ds_attrs_pvname},
	{"ds_probing_threshold", PARAM_INT, &probing_threshold},
	{"ds_inactive_threshold", PARAM_INT, &inactive_threshold},
	{"ds_ping_method",     PARAM_STR, &ds_ping_method},
	{"ds_ping_from",       PARAM_STR, &ds_ping_from},
	{"ds_ping_interval",   PARAM_INT, &ds_ping_interval},
	{"ds_ping_fr_timeout", PARAM_INT, &ds_ping_fr_timeout},
	{"ds_ping_fr_timer", PARAM_INT, &ds_ping_fr_timeout},
	{"ds_ping_latency_stats", PARAM_INT, &ds_ping_latency_stats},
	{"ds_retain_latency_stats", PARAM_INT, &ds_retain_latency_stats},
	{"ds_latency_estimator_alpha", PARAM_INT, &ds_latency_estimator_alpha_i},
	{"ds_ping_reply_codes", PARAM_STR, &ds_ping_reply_codes_str},
	{"ds_probing_mode",    PARAM_INT, &ds_probing_mode},
	{"ds_hash_size",       PARAM_INT, &ds_hash_size},
	{"ds_hash_expire",     PARAM_INT, &ds_hash_expire},
	{"ds_hash_initexpire", PARAM_INT, &ds_hash_initexpire},
	{"ds_hash_check_interval", PARAM_INT, &ds_hash_check_interval},
	{"outbound_proxy",     PARAM_STR, &ds_outbound_proxy},
	{"ds_default_socket",  PARAM_STR, &ds_default_socket},
	{"ds_default_sockname",PARAM_STR, &ds_default_sockname},
	{"ds_ping_socket",     PARAM_STR, &ds_ping_socket},
	{"ds_timer_mode",      PARAM_INT, &ds_timer_mode},
	{"event_callback",     PARAM_STR, &ds_event_callback},
	{"event_callback_mode", PARAM_INT, &ds_event_callback_mode},
	{"ds_attrs_none",      PARAM_INT, &ds_attrs_none},
	{"ds_db_extra_attrs",  PARAM_STR, &ds_db_extra_attrs},
	{"ds_load_mode",       PARAM_INT, &ds_load_mode},
	{"reload_delta",       PARAM_INT, &ds_reload_delta },
	{"ds_dns_mode",        PARAM_INT, &ds_dns_mode},
	{"ds_dns_interval",    PARAM_INT, &ds_dns_interval},
	{"ds_dns_ttl",         PARAM_INT, &ds_dns_ttl},
	{"ds_dns_match_all",   PARAM_INT, &ds_dns_match_all},
	{0,0,0}
};


/** module exports */
struct module_exports exports= {
	"dispatcher",    /* module name */
	DEFAULT_DLFLAGS, /* dlopen flags */
	cmds,            /* cmd (cfg function) exports */
	params,          /* param exports */
	0,               /* exported rpc functions */
	mod_pvs,         /* exported pseudo-variables */
	0,               /* response handling function */
	mod_init,        /* module init function */
	child_init,      /* per-child init function */
	destroy          /* module destroy function */
};
/* clang-format on */

/**
 * init module function
 */
static int mod_init(void)
{
	str host;
	int port, proto;
	param_hooks_t phooks;
	param_t *pit = NULL;

	if(ds_dns_mode & DS_DNS_MODE_TIMER) {
		if(ds_dns_interval <= 0) {
			LM_WARN("dns interval parameter not set - using 600\n");
			ds_dns_interval = 600;
		}
		if(sr_wtimer_add(ds_dns_timer, NULL, ds_dns_interval) < 0) {
			return -1;
		}
	}
	if(ds_dns_ttl < 0) {
		ds_dns_ttl = 0;
	}
	if(ds_ping_active_init() < 0) {
		return -1;
	}
	if(ds_sruid_init() < 0) {
		return -1;
	}

	if(ds_init_rpc() < 0) {
		LM_ERR("failed to register RPC commands\n");
		return -1;
	}

	if(cfg_declare("dispatcher", dispatcher_cfg_def, &default_dispatcher_cfg,
			   cfg_sizeof(dispatcher), &dispatcher_cfg)) {
		LM_ERR("fail to declare the configuration\n");
		return -1;
	}
	/* if the ping-keepalive-timer is enabled the tm-api needs to be loaded */
	if(ds_ping_interval > 0) {
		if(load_tm_api(&tmb) == -1) {
			LM_ERR("could not load the TM-functions - disable DS ping\n");
			return -1;
		}
		if(ds_timer_mode == 1) {
			if(sr_wtimer_add(ds_check_timer, NULL, ds_ping_interval) < 0)
				return -1;
		} else {
			if(register_timer(ds_check_timer, NULL, ds_ping_interval) < 0)
				return -1;
		}
	}
	/* Initialize the counter */
	ds_ping_reply_codes = (int **)shm_malloc(sizeof(unsigned int *));
	if(!(ds_ping_reply_codes)) {
		SHM_MEM_ERROR;
		return -1;
	}
	*ds_ping_reply_codes = 0;
	ds_ping_reply_codes_cnt = (int *)shm_malloc(sizeof(int));
	if(!(ds_ping_reply_codes_cnt)) {
		shm_free(ds_ping_reply_codes);
		SHM_MEM_ERROR;
		return -1;
	}
	*ds_ping_reply_codes_cnt = 0;
	if(ds_ping_reply_codes_str.s) {
		cfg_get(dispatcher, dispatcher_cfg, ds_ping_reply_codes_str) =
				ds_ping_reply_codes_str;
		if(ds_parse_reply_codes() < 0) {
			return -1;
		}
	}
	/* copy threshholds to config */
	cfg_get(dispatcher, dispatcher_cfg, probing_threshold) = probing_threshold;
	cfg_get(dispatcher, dispatcher_cfg, inactive_threshold) =
			inactive_threshold;

	if(ds_default_sockname.s && ds_default_sockname.len > 0) {
		ds_default_sockinfo = ksr_get_socket_by_name(&ds_default_sockname);
		if(ds_default_sockinfo == 0) {
			LM_ERR("non-local socket name <%.*s>\n", ds_default_sockname.len,
					ds_default_sockname.s);
			return -1;
		}
		LM_INFO("default dispatcher socket set by name to <%.*s>\n",
				ds_default_sockname.len, ds_default_sockname.s);
	} else {
		if(ds_default_socket.s && ds_default_socket.len > 0) {
			if(parse_phostport(
					   ds_default_socket.s, &host.s, &host.len, &port, &proto)
					!= 0) {
				LM_ERR("bad socket <%.*s>\n", ds_default_socket.len,
						ds_default_socket.s);
				return -1;
			}
			ds_default_sockinfo =
					grep_sock_info(&host, (unsigned short)port, proto);
			if(ds_default_sockinfo == 0) {
				LM_ERR("non-local socket <%.*s>\n", ds_default_socket.len,
						ds_default_socket.s);
				return -1;
			}
			LM_INFO("default dispatcher socket set to <%.*s>\n",
					ds_default_socket.len, ds_default_socket.s);
		}
	}

	if(ds_ping_socket.s && ds_ping_socket.len > 0) {
		if(parse_phostport(ds_ping_socket.s, &host.s, &host.len, &port, &proto)
				!= 0) {
			LM_ERR("bad socket <%.*s>\n", ds_ping_socket.len, ds_ping_socket.s);
			return -1;
		}
		if(grep_sock_info(&host, (unsigned short)port, proto) == 0) {
			LM_ERR("non-local socket <%.*s>\n", ds_ping_socket.len,
					ds_ping_socket.s);
			return -1;
		}
		LM_INFO("ping dispatcher socket set to <%.*s>\n", ds_ping_socket.len,
				ds_ping_socket.s);
	}

	if(ds_init_data() != 0)
		return -1;

	if(ds_db_url.s) {
		if(ds_db_extra_attrs.s != NULL && ds_db_extra_attrs.len > 2) {
			if(ds_db_extra_attrs.s[ds_db_extra_attrs.len - 1] == ';') {
				ds_db_extra_attrs.len--;
			}
			if(parse_params(&ds_db_extra_attrs, CLASS_ANY, &phooks,
					   &ds_db_extra_attrs_list)
					< 0) {
				LM_ERR("failed to parse extra attrs parameter\n");
				return -1;
			}
			for(pit = ds_db_extra_attrs_list; pit != NULL; pit = pit->next) {
				if(pit->body.s == NULL || pit->body.len <= 0) {
					LM_ERR("invalid db extra attrs parameter\n");
					return -1;
				}
			}
		}
		if(ds_init_db() != 0) {
			LM_ERR("could not initiate a connect to the database\n");
			return -1;
		}
	} else {
		if(ds_load_list(dslistfile) != 0) {
			LM_ERR("no dispatching list loaded from file\n");
			return -1;
		} else {
			LM_DBG("loaded dispatching list\n");
		}
	}

	if(hash_pvar_param.s && *hash_pvar_param.s) {
		if(pv_parse_format(&hash_pvar_param, &hash_param_model) < 0
				|| hash_param_model == NULL) {
			LM_ERR("malformed PV string: %s\n", hash_pvar_param.s);
			return -1;
		}
	} else {
		hash_param_model = NULL;
	}

	if(ds_setid_pvname.s != 0) {
		if(pv_parse_spec(&ds_setid_pvname, &ds_setid_pv) == NULL
				|| !pv_is_w(&ds_setid_pv)) {
			LM_ERR("[%s]- invalid setid_pvname\n", ds_setid_pvname.s);
			return -1;
		}
	}

	if(ds_attrs_pvname.s != 0) {
		if(pv_parse_spec(&ds_attrs_pvname, &ds_attrs_pv) == NULL
				|| !pv_is_w(&ds_attrs_pv)) {
			LM_ERR("[%s]- invalid attrs_pvname\n", ds_attrs_pvname.s);
			return -1;
		}
	}

	if(ds_hash_size > 0) {
		if(ds_hash_load_init(
				   1 << ds_hash_size, ds_hash_expire, ds_hash_initexpire)
				< 0)
			return -1;
		if(ds_timer_mode == 1) {
			if(sr_wtimer_add(ds_ht_timer, NULL, ds_hash_check_interval) < 0)
				return -1;
		} else {
			if(register_timer(ds_ht_timer, NULL, ds_hash_check_interval) < 0)
				return -1;
		}
	}

	if(ds_latency_estimator_alpha_i > 0
			&& ds_latency_estimator_alpha_i < 1000) {
		ds_latency_estimator_alpha = ds_latency_estimator_alpha_i / 1000.0f;
	} else {
		LM_ERR("invalid ds_latency_estimator_alpha must be between 0 and 1000,"
			   " using default[%.3f]\n",
				ds_latency_estimator_alpha);
	}

	if(ds_reload_delta > 0) {
		ds_rpc_reload_time = shm_malloc(sizeof(time_t));
		if(ds_rpc_reload_time == NULL) {
			shm_free(ds_ping_reply_codes);
			shm_free(ds_ping_reply_codes_cnt);
			SHM_MEM_ERROR;
			return -1;
		}
		*ds_rpc_reload_time = 0;
	}
	return 0;
}

/*! \brief
 * Initialize children
 */
static int child_init(int rank)
{
	if(rank == PROC_SIPINIT) {
		ds_run_init_event_routes();
	}
	return 0;
}

/*! \brief
 * destroy function
 */
static void destroy(void)
{
	ds_destroy_list();
	if(ds_db_url.s)
		ds_disconnect_db();
	ds_hash_load_destroy();
	if(ds_ping_reply_codes)
		shm_free(ds_ping_reply_codes);
	if(ds_ping_reply_codes_cnt)
		shm_free(ds_ping_reply_codes_cnt);
	if(ds_rpc_reload_time != NULL) {
		shm_free(ds_rpc_reload_time);
		ds_rpc_reload_time = 0;
	}
}

#define GET_VALUE(param_name, param, i_value, s_value, value_flags)        \
	do {                                                                   \
		if(get_is_fparam(&(i_value), &(s_value), msg, (fparam_t *)(param), \
				   &(value_flags))                                         \
				!= 0) {                                                    \
			LM_ERR("no %s value\n", (param_name));                         \
			return -1;                                                     \
		}                                                                  \
	} while(0)

/*! \brief
 * parses string to dispatcher dst flags set
 * returns <0 on failure or int with flag on success.
 */
int ds_parse_flags(char *flag_str, int flag_len)
{
	int flag = 0;
	int i;

	for(i = 0; i < flag_len; i++) {
		if(flag_str[i] == 'a' || flag_str[i] == 'A') {
			flag &= ~(DS_STATES_ALL);
		} else if(flag_str[i] == 'i' || flag_str[i] == 'I') {
			flag |= DS_INACTIVE_DST;
		} else if(flag_str[i] == 'd' || flag_str[i] == 'D') {
			flag |= DS_DISABLED_DST;
		} else if(flag_str[i] == 't' || flag_str[i] == 'T') {
			flag |= DS_TRYING_DST;
		} else if(flag_str[i] == 'p' || flag_str[i] == 'P') {
			flag |= DS_PROBING_DST;
		} else {
			flag = -1;
			break;
		}
	}

	return flag;
}

/**
 *
 */
static int w_ds_select_addr(
		sip_msg_t *msg, char *set, char *alg, char *limit, int mode)
{
	unsigned int algo_flags, set_flags, limit_flags;
	str s_algo = STR_NULL;
	str s_set = STR_NULL;
	str s_limit = STR_NULL;
	int a, s, l;
	if(msg == NULL)
		return -1;

	GET_VALUE("destination set", set, s, s_set, set_flags);
	if(!(set_flags & PARAM_INT)) {
		if(set_flags & PARAM_STR)
			LM_ERR("unable to get destination set from [%.*s]\n", s_set.len,
					s_set.s);
		else
			LM_ERR("unable to get destination set\n");
		return -1;
	}
	GET_VALUE("algorithm", alg, a, s_algo, algo_flags);
	if(!(algo_flags & PARAM_INT)) {
		if(algo_flags & PARAM_STR)
			LM_ERR("unable to get algorithm from [%.*s]\n", s_algo.len,
					s_algo.s);
		else
			LM_ERR("unable to get algorithm\n");
		return -1;
	}

	if(limit) {
		GET_VALUE("limit", limit, l, s_limit, limit_flags);
		if(!(limit_flags & PARAM_INT)) {
			if(limit_flags & PARAM_STR)
				LM_ERR("unable to get dst number limit from [%.*s]\n",
						s_limit.len, s_limit.s);
			else
				LM_ERR("unable to get dst number limit\n");
			return -1;
		}
	} else {
		l = -1; /* will be casted to a rather big unsigned value */
	}

	return ds_select_dst_limit(msg, s, a, (unsigned int)l, mode, NULL);
}

/**
 *
 */
static int w_ds_select(struct sip_msg *msg, char *set, char *alg)
{
	return w_ds_select_addr(msg, set, alg, 0 /* limit number of dst*/,
			DS_SETOP_XAVP /*set no dst/uri*/);
}

/**
 *
 */
static int w_ds_select_limit(
		struct sip_msg *msg, char *set, char *alg, char *limit)
{
	return w_ds_select_addr(msg, set, alg, limit /* limit number of dst*/,
			DS_SETOP_XAVP /*set no dst/uri*/);
}

/**
 *
 */
static int w_ds_select_dns0(sip_msg_t *msg, char *p1, char *p2)
{
	return ds_select_dns(msg, 0);
}

/**
 *
 */
static int w_ds_select_dns1(sip_msg_t *msg, char *limit, char *p2)
{
	int vlimit;

	if(fixup_get_ivalue(msg, (gparam_t *)limit, &vlimit) < 0) {
		LM_ERR("unable to get DNS destination limit\n");
		return -1;
	}
	if(vlimit < 0) {
		LM_ERR("DNS destination limit must not be negative\n");
		return -1;
	}
	return ds_select_dns(msg, (uint32_t)vlimit);
}

/**
 *
 */
static int w_ds_select_dst(struct sip_msg *msg, char *set, char *alg)
{
	return w_ds_select_addr(msg, set, alg, 0 /* limit number of dst*/,
			DS_SETOP_DSTURI /*set dst uri*/);
}

/**
 *
 */
static int w_ds_select_dst_limit(
		struct sip_msg *msg, char *set, char *alg, char *limit)
{
	return w_ds_select_addr(msg, set, alg, limit /* limit number of dst*/,
			DS_SETOP_DSTURI /*set dst uri*/);
}

/**
 *
 */
static int w_ds_select_domain(struct sip_msg *msg, char *set, char *alg)
{
	return w_ds_select_addr(msg, set, alg, 0 /* limit number of dst*/,
			DS_SETOP_RURI /*set host port*/);
}

/**
 *
 */
static int w_ds_select_domain_limit(
		struct sip_msg *msg, char *set, char *alg, char *limit)
{
	return w_ds_select_addr(msg, set, alg, limit /* limit number of dst*/,
			DS_SETOP_RURI /*set host port*/);
}

/**
 *
 */
static int ki_ds_select_routes_limit(
		sip_msg_t *msg, str *srules, str *smode, int rlimit)
{
	return ds_select_routes_limit(msg, srules, smode, rlimit, NULL);
}

/**
 *
 */
static int ki_ds_select_routes(sip_msg_t *msg, str *srules, str *smode)
{
	return ki_ds_select_routes_limit(msg, srules, smode, 0);
}

/**
 *
 */
static int w_ds_select_routes(sip_msg_t *msg, char *lrules, char *umode)
{
	return w_ds_select_routes_limit(msg, lrules, umode, 0);
}

/**
 *
 */
static int w_ds_select_routes_limit(
		sip_msg_t *msg, char *lrules, char *umode, char *rlimit)
{
	str vrules;
	str vmode;
	int vlimit;

	if(fixup_get_svalue(msg, (gparam_t *)lrules, &vrules) < 0) {
		LM_ERR("failed to get routing rules parameter\n");
		return -1;
	}
	if(fixup_get_svalue(msg, (gparam_t *)umode, &vmode) < 0) {
		LM_ERR("failed to get update mode parameter\n");
		return -1;
	}
	if(rlimit != NULL) {
		if(fixup_get_ivalue(msg, (gparam_t *)rlimit, &vlimit) < 0) {
			LM_ERR("failed to get limit parameter\n");
			return -1;
		}
	} else {
		vlimit = 0;
	}
	return ki_ds_select_routes_limit(msg, &vrules, &vmode, vlimit);
}

/**
 *
 */
static int w_ds_next_dst(struct sip_msg *msg, char *str1, char *str2)
{
	return ds_update_dst(msg, DS_USE_NEXT, DS_SETOP_DSTURI /*set dst uri*/);
}

/**
 *
 */
static int w_ds_next_domain(struct sip_msg *msg, char *str1, char *str2)
{
	return ds_update_dst(msg, DS_USE_NEXT, DS_SETOP_RURI /*set host port*/);
}

/**
 *
 */
static int w_ds_set_dst(struct sip_msg *msg, char *str1, char *str2)
{
	return ds_update_dst(msg, DS_USE_CRT, DS_SETOP_DSTURI /*set dst uri*/);
}

/**
 *
 */
static int w_ds_set_domain(struct sip_msg *msg, char *str1, char *str2)
{
	return ds_update_dst(msg, DS_USE_CRT, DS_SETOP_RURI /*set host port*/);
}

/**
 *
 */
static int ki_ds_mark_dst(sip_msg_t *msg)
{
	int state;

	state = DS_INACTIVE_DST;
	if(ds_probing_mode == DS_PROBE_ALL)
		state |= DS_PROBING_DST;

	return ds_mark_dst_mode(msg, state, DS_STATE_MODE_SET | DS_STATE_MODE_FUNC);
}

/**
 *
 */
static int w_ds_mark_dst0(struct sip_msg *msg, char *str1, char *str2)
{
	return ki_ds_mark_dst(msg);
}

/**
 *
 */
static int ki_ds_mark_dst_state(sip_msg_t *msg, str *sval)
{
	int state;

	if(sval->s == NULL || sval->len == 0)
		return ki_ds_mark_dst(msg);

	state = ds_parse_flags(sval->s, sval->len);

	if(state < 0) {
		LM_WARN("failed to parse state flags: %.*s", sval->len, sval->s);
		return -1;
	}

	return ds_mark_dst_mode(msg, state, DS_STATE_MODE_SET | DS_STATE_MODE_FUNC);
}

/**
 *
 */
static int w_ds_mark_dst1(struct sip_msg *msg, char *str1, char *str2)
{
	str sval;

	sval.s = str1;
	sval.len = strlen(str1);

	return ki_ds_mark_dst_state(msg, &sval);
}

/**
 *
 */
static int ki_ds_mark_addr(sip_msg_t *msg, str *vstate, int vgroup, str *vuri)
{
	int state;


	state = ds_parse_flags(vstate->s, vstate->len);

	if(state < 0) {
		LM_WARN("failed to parse state flags: %.*s", vstate->len, vstate->s);
		return -1;
	}

	return ds_mark_addr(
			msg, state, vgroup, vuri, DS_STATE_MODE_SET | DS_STATE_MODE_FUNC);
}

/**
 *
 */
static int w_ds_mark_addr(
		struct sip_msg *msg, char *state, char *group, char *uri)
{
	str vstate;
	int vgroup;
	str vuri;

	if(fixup_get_svalue(msg, (gparam_t *)state, &vstate) < 0) {
		LM_ERR("failed to get state parameter\n");
		return -1;
	}
	if(fixup_get_ivalue(msg, (gparam_t *)group, &vgroup) < 0) {
		LM_ERR("failed to get group id parameter\n");
		return -1;
	}
	if(fixup_get_svalue(msg, (gparam_t *)uri, &vuri) < 0) {
		LM_ERR("failed to get uri parameter\n");
		return -1;
	}

	return ki_ds_mark_addr(msg, &vstate, vgroup, &vuri);
}

/**
 *
 */
static int w_ds_load_unset(struct sip_msg *msg, char *str1, char *str2)
{
	if(ds_load_unset(msg) < 0)
		return -1;
	return 1;
}

static int w_ds_load_unset_cid(struct sip_msg *msg, char *pcid, char *str2)
{
	str scid = STR_NULL;

	if(fixup_get_svalue(msg, (gparam_t *)pcid, &scid) < 0) {
		LM_ERR("failed to get Call-ID parameter\n");
		return -1;
	}
	if(ds_load_unset_callid(msg, &scid) < 0)
		return -1;
	return 1;
}

/**
 *
 */
static int w_ds_load_update(struct sip_msg *msg, char *str1, char *str2)
{
	if(ds_load_update(msg) < 0)
		return -1;
	return 1;
}

/**
 *
 */
static int ds_warn_fixup(void **param, int param_no)
{
	if(ds_xavp_dst.len <= 0 || ds_xavp_ctx.len <= 0) {
		LM_ERR("failover functions used, but required XAVP parameters"
			   " are NULL -- feature disabled\n");
	}
	return 0;
}

static int ds_reload(sip_msg_t *msg)
{
	if(ds_rpc_reload_time != NULL) {
		if(*ds_rpc_reload_time != 0
				&& *ds_rpc_reload_time > time(NULL) - ds_reload_delta) {
			LM_ERR("ongoing reload\n");
			return -1;
		}
		*ds_rpc_reload_time = time(NULL);
	}
	if(!ds_db_url.s) {
		if(ds_load_list(dslistfile) != 0) {
			LM_ERR("failed reloading the list file\n");
			return -1;
		}
	} else {
		if(ds_reload_db() < 0) {
			LM_ERR("failed reloading records from db\n");
			return -1;
		}
	}
	LM_DBG("reloaded dispatcher\n");
	return 1;
}


static int w_ds_reload(struct sip_msg *msg, char *str1, char *str2)
{
	return ds_reload(msg);
}

static int w_ds_is_from_list0(struct sip_msg *msg, char *str1, char *str2)
{
	return ds_is_from_list(msg, -1);
}

static int ki_ds_is_from_lists(sip_msg_t *msg)
{
	return ds_is_from_list(msg, -1);
}

static int w_ds_is_from_list1(struct sip_msg *msg, char *set, char *str2)
{
	int s;
	if(fixup_get_ivalue(msg, (gparam_p)set, &s) != 0) {
		LM_ERR("cannot get set id value\n");
		return -1;
	}
	return ds_is_from_list(msg, s);
}

static int w_ds_is_from_list2(struct sip_msg *msg, char *set, char *mode)
{
	int vset;
	int vmode;

	if(fixup_get_ivalue(msg, (gparam_t *)set, &vset) != 0) {
		LM_ERR("cannot get set id value\n");
		return -1;
	}
	if(fixup_get_ivalue(msg, (gparam_t *)mode, &vmode) != 0) {
		LM_ERR("cannot get mode value\n");
		return -1;
	}

	return ds_is_addr_from_list(msg, vset, NULL, vmode);
}

static int ki_ds_is_from_list_mode(sip_msg_t *msg, int vset, int vmode)
{
	return ds_is_addr_from_list(msg, vset, NULL, vmode);
}

static int w_ds_is_from_list3(
		struct sip_msg *msg, char *set, char *mode, char *uri)
{
	int vset;
	int vmode;
	str suri;

	if(fixup_get_ivalue(msg, (gparam_t *)set, &vset) != 0) {
		LM_ERR("cannot get set id value\n");
		return -1;
	}
	if(fixup_get_ivalue(msg, (gparam_t *)mode, &vmode) != 0) {
		LM_ERR("cannot get mode value\n");
		return -1;
	}
	if(fixup_get_svalue(msg, (gparam_t *)uri, &suri) != 0) {
		LM_ERR("cannot get uri value\n");
		return -1;
	}

	return ds_is_addr_from_list(msg, vset, &suri, vmode);
}

static int ki_ds_is_from_list_uri(
		sip_msg_t *msg, int vset, int vmode, str *vuri)
{
	return ds_is_addr_from_list(msg, vset, vuri, vmode);
}

static int fixup_ds_is_from_list(void **param, int param_no)
{
	if(param_no == 1 || param_no == 2)
		return fixup_igp_null(param, 1);
	if(param_no == 3)
		return fixup_spve_null(param, 1);
	return 0;
}

static int fixup_free_ds_is_from_list(void **param, int param_no)
{
	if(param_no == 1 || param_no == 2)
		return fixup_free_igp_null(param, 1);
	if(param_no == 3)
		return fixup_free_spve_null(param, 1);
	return 0;
}

/* Check if a given set exist in memory */
static int w_ds_list_exist(struct sip_msg *msg, char *param, char *p2)
{
	int set;

	if(fixup_get_ivalue(msg, (gparam_p)param, &set) != 0) {
		LM_ERR("cannot get set id param value\n");
		return -2;
	}
	return ds_list_exist(set);
}

static int ki_ds_list_exists(struct sip_msg *msg, int set)
{
	return ds_list_exist(set);
}

static int ki_ds_is_active(sip_msg_t *msg, int set)
{
	return ds_is_active_uri(msg, set, NULL);
}

static int w_ds_is_active(sip_msg_t *msg, char *pset, char *p2)
{
	int vset;

	if(fixup_get_ivalue(msg, (gparam_t *)pset, &vset) != 0) {
		LM_ERR("cannot get set id value\n");
		return -1;
	}

	return ds_is_active_uri(msg, vset, NULL);
}

static int ki_ds_is_active_uri(sip_msg_t *msg, int set, str *uri)
{
	return ds_is_active_uri(msg, set, uri);
}

static int w_ds_is_active_uri(sip_msg_t *msg, char *pset, char *puri)
{
	int vset;
	str suri;

	if(fixup_get_ivalue(msg, (gparam_t *)pset, &vset) != 0) {
		LM_ERR("cannot get set id value\n");
		return -1;
	}
	if(fixup_get_svalue(msg, (gparam_t *)puri, &suri) != 0) {
		LM_ERR("cannot get uri value\n");
		return -1;
	}

	return ki_ds_is_active_uri(msg, vset, &suri);
}

/**
 * \brief Parse a reply-codes string into a newly shm-allocated int array.
 *
 * Accepts the same 'class=N'/'code=N' tokens as the ds_ping_reply_codes
 * modparam; entries are 1..6 for a class and 100..699 for an exact code.
 * Tokens may be separated by ';' or ',' (the per-destination attribute uses
 * ',' because ';' is the attributes separator). Returns the number of parsed
 * entries (0 if none), or -1 on error; *pcodes receives the array (NULL if 0).
 */
int ds_parse_reply_codes_list(str *input, int **pcodes)
{
	param_t *params_list = NULL;
	param_t *pit = NULL;
	int list_size = 0;
	int pos = 0;
	int code = 0;
	str in = STR_NULL;
	char *buf = NULL;
	int *codes_new = NULL;

	*pcodes = NULL;
	if(input == NULL || input->s == NULL || input->len <= 0) {
		return 0;
	}

	/* work on a private copy: parse_params() advances the str it is given
	 * and modifies the buffer in place. Keep the original allocation in buf
	 * to free it, as in.s is moved forward by parse_params(). */
	buf = (char *)pkg_malloc(input->len + 1);
	if(buf == NULL) {
		PKG_MEM_ERROR;
		return -1;
	}
	memcpy(buf, input->s, input->len);
	buf[input->len] = '\0';
	in.s = buf;
	in.len = input->len;

	if(parse_params(&in, CLASS_ANY, 0, &params_list) < 0) {
		pkg_free(buf);
		return -1;
	}

	for(pit = params_list; pit; pit = pit->next) {
		if(pit->name.len == 4 && strncasecmp(pit->name.s, "code", 4) == 0) {
			str2sint(&pit->body, &code);
			if((code >= 100) && (code < 700)) {
				list_size += 1;
			}
		} else if(pit->name.len == 5
				  && strncasecmp(pit->name.s, "class", 5) == 0) {
			str2sint(&pit->body, &code);
			if((code >= 1) && (code < 7)) {
				list_size += 1;
			}
		}
	}

	if(list_size > 0) {
		codes_new = (int *)shm_malloc(list_size * sizeof(int));
		if(codes_new == NULL) {
			free_params(params_list);
			pkg_free(buf);
			SHM_MEM_ERROR;
			return -1;
		}
		for(pit = params_list; pit; pit = pit->next) {
			if(pit->name.len == 4 && strncasecmp(pit->name.s, "code", 4) == 0) {
				str2sint(&pit->body, &code);
				if((code >= 100) && (code < 700)) {
					codes_new[pos++] = code;
				}
			} else if(pit->name.len == 5
					  && strncasecmp(pit->name.s, "class", 5) == 0) {
				str2sint(&pit->body, &code);
				if((code >= 1) && (code < 7)) {
					codes_new[pos++] = code;
				}
			}
		}
	}
	free_params(params_list);
	pkg_free(buf);
	*pcodes = codes_new;
	return list_size;
}

static int ds_parse_reply_codes()
{
	int i = 0;
	int list_size = 0;
	str input = STR_NULL;
	int *ds_ping_reply_codes_new = NULL;
	int *ds_ping_reply_codes_old = NULL;

	/* validate input string */
	if(cfg_get(dispatcher, dispatcher_cfg, ds_ping_reply_codes_str).s == 0
			|| cfg_get(dispatcher, dispatcher_cfg, ds_ping_reply_codes_str).len
					   <= 0) {
		return 0;
	}

	input.s = cfg_get(dispatcher, dispatcher_cfg, ds_ping_reply_codes_str).s;
	input.len =
			cfg_get(dispatcher, dispatcher_cfg, ds_ping_reply_codes_str).len;

	list_size = ds_parse_reply_codes_list(&input, &ds_ping_reply_codes_new);
	if(list_size < 0) {
		return -1;
	}
	LM_DBG("expecting %d reply codes and classes\n", list_size);

	if(list_size > *ds_ping_reply_codes_cnt) {
		/* if more reply-codes -- change pointer and then set number of codes */
		ds_ping_reply_codes_old = *ds_ping_reply_codes;
		*ds_ping_reply_codes = ds_ping_reply_codes_new;
		*ds_ping_reply_codes_cnt = list_size;
		if(ds_ping_reply_codes_old)
			shm_free(ds_ping_reply_codes_old);
	} else {
		/* less or equal reply codes -- set the number of codes first */
		*ds_ping_reply_codes_cnt = list_size;
		ds_ping_reply_codes_old = *ds_ping_reply_codes;
		*ds_ping_reply_codes = ds_ping_reply_codes_new;
		if(ds_ping_reply_codes_old)
			shm_free(ds_ping_reply_codes_old);
	}
	/* Print the list as INFO: */
	for(i = 0; i < *ds_ping_reply_codes_cnt; i++) {
		LM_DBG("accepting reply %s %d (%d/%d) as valid\n",
				((*ds_ping_reply_codes)[i] / 10) ? "code" : "class",
				(*ds_ping_reply_codes)[i], (i + 1), *ds_ping_reply_codes_cnt);
	}
	return 0;
}

int ds_ping_check_rplcode_list(int code, int *codes, int cnt)
{
	int i;

	for(i = 0; i < cnt; i++) {
		if(codes[i] / 10) {
			/* reply code */
			if(codes[i] == code) {
				return 1;
			}
		} else {
			/* reply class */
			if(codes[i] == code / 100) {
				return 1;
			}
		}
	}

	return 0;
}

int ds_ping_check_rplcode(int code)
{
	return ds_ping_check_rplcode_list(
			code, *ds_ping_reply_codes, *ds_ping_reply_codes_cnt);
}

void ds_ping_reply_codes_update(str *gname, str *name)
{
	ds_parse_reply_codes();
}

/**
 *
 */
static int pv_get_dsv(sip_msg_t *msg, pv_param_t *param, pv_value_t *res)
{
	ds_rctx_t *rctx;

	if(param == NULL) {
		return -1;
	}
	rctx = ds_get_rctx();
	if(rctx == NULL) {
		return pv_get_null(msg, param, res);
	}
	switch(param->pvn.u.isname.name.n) {
		case 0:
			return pv_get_sintval(msg, param, res, rctx->code);
		case 1:
			if(rctx->reason.s != NULL && rctx->reason.len > 0) {
				return pv_get_strval(msg, param, res, &rctx->reason);
			}
			return pv_get_null(msg, param, res);
		case 2:
			return pv_get_sintval(msg, param, res, rctx->flags);
		case 3:
			if(rctx->uri.s != NULL && rctx->uri.len > 0) {
				return pv_get_strval(msg, param, res, &rctx->uri);
			}
			return pv_get_null(msg, param, res);
		case 4:
			return pv_get_sintval(msg, param, res, rctx->setid);
		case 5:
			if(rctx->attrs.s != NULL && rctx->attrs.len > 0) {
				return pv_get_strval(msg, param, res, &rctx->attrs);
			}
			return pv_get_null(msg, param, res);
		default:
			return pv_get_null(msg, param, res);
	}
}

/**
 *
 */
static int pv_parse_dsv(pv_spec_p sp, str *in)
{
	if(sp == NULL || in == NULL || in->len <= 0)
		return -1;

	switch(in->len) {
		case 3:
			if(strncmp(in->s, "uri", 3) == 0)
				sp->pvp.pvn.u.isname.name.n = 3;
			else
				goto error;
			break;
		case 4:
			if(strncmp(in->s, "code", 4) == 0)
				sp->pvp.pvn.u.isname.name.n = 0;
			else
				goto error;
			break;
		case 5:
			if(strncmp(in->s, "flags", 5) == 0)
				sp->pvp.pvn.u.isname.name.n = 2;
			else if(strncmp(in->s, "attrs", 5) == 0)
				sp->pvp.pvn.u.isname.name.n = 5;
			else if(strncmp(in->s, "setid", 5) == 0)
				sp->pvp.pvn.u.isname.name.n = 4;
			else if(strncmp(in->s, "group", 5) == 0)
				sp->pvp.pvn.u.isname.name.n = 4;
			else
				goto error;
			break;
		case 6:
			if(strncmp(in->s, "reason", 6) == 0)
				sp->pvp.pvn.u.isname.name.n = 1;
			else
				goto error;
			break;
		default:
			goto error;
	}
	sp->pvp.pvn.type = PV_NAME_INTSTR;
	sp->pvp.pvn.u.isname.type = 0;

	return 0;

error:
	LM_ERR("unknown PV key: %.*s\n", in->len, in->s);
	return -1;
}

/**
 *
 */
static int _pv_dsg_fetch_dg = 1;
static str _pv_dsg_fetch_uri = STR_NULL;

/**
 *
 */
static void ds_dsg_fetch(int dg)
{
	_pv_dsg_fetch_dg = dg;
	if(_pv_dsg_fetch_uri.s != NULL) {
		pkg_free(_pv_dsg_fetch_uri.s);
	}
	_pv_dsg_fetch_uri.s = NULL;
	_pv_dsg_fetch_uri.len = 0;
}

/**
 *
 */
static void ds_dsg_fetch_uri(int dg, str *uri)
{
	_pv_dsg_fetch_dg = dg;
	if(_pv_dsg_fetch_uri.s != NULL) {
		pkg_free(_pv_dsg_fetch_uri.s);
	}
	pkg_str_dup(&_pv_dsg_fetch_uri, uri);
}

/**
 *
 */
static int w_ds_dsg_fetch(sip_msg_t *msg, char *pset, char *p2)
{
	int set;

	if(fixup_get_ivalue(msg, (gparam_p)pset, &set) != 0) {
		LM_ERR("cannot get set id param value\n");
		return -1;
	}
	ds_dsg_fetch(set);

	return 1;
}

/**
 *
 */
static int w_ds_dsg_fetch_uri(sip_msg_t *msg, char *pset, char *puri)
{
	int set;
	str suri = STR_NULL;

	if(fixup_get_ivalue(msg, (gparam_p)pset, &set) != 0) {
		LM_ERR("cannot get set id param value\n");
		return -1;
	}
	if(fixup_get_svalue(msg, (gparam_p)puri, &suri) != 0) {
		LM_ERR("cannot get uri param value\n");
		return -1;
	}

	ds_dsg_fetch_uri(set, &suri);

	return 1;
}

/**
 *
 */
static int w_ds_oc_set_attrs(sip_msg_t *msg, char *pset, char *puri,
		char *prval, char *ptval, char *psval)
{
	int iset;
	str suri;
	int irval;
	int itval;
	int isval;

	if(fixup_get_ivalue(msg, (gparam_t *)pset, &iset) != 0) {
		LM_ERR("cannot get set id param value\n");
		return -1;
	}
	if(fixup_get_svalue(msg, (gparam_t *)puri, &suri) != 0) {
		LM_ERR("cannot get uri value\n");
		return -1;
	}
	if(fixup_get_ivalue(msg, (gparam_t *)prval, &irval) != 0) {
		LM_ERR("cannot get rate param value\n");
		return -1;
	}
	if(fixup_get_ivalue(msg, (gparam_t *)ptval, &itval) != 0) {
		LM_ERR("cannot get time interval param value\n");
		return -1;
	}
	if(fixup_get_ivalue(msg, (gparam_t *)psval, &isval) != 0) {
		LM_ERR("cannot get seq param value\n");
		return -1;
	}

	return ds_oc_set_attrs(msg, iset, &suri, irval, itval, isval);
}

/**
 *
 */
static int pv_get_dsg(sip_msg_t *msg, pv_param_t *param, pv_value_t *res)
{
	ds_set_t *dsg;
	int count = 0;
	int active = 0;
	int inactive = 0;
	int j = 0;
	ds_ocdata_t ocdata;
	ds_list_t *list;

	if(param == NULL) {
		return -1;
	}
	list = ds_get_list();
	dsg = ds_list_lookup(list, _pv_dsg_fetch_dg);

	if(dsg == NULL) {
		ds_put_list(list);
		return pv_get_null(msg, param, res);
	}

	memset(&ocdata, 0, sizeof(ds_ocdata_t));

	lock_get(&dsg->lock);
	count = dsg->nr;
	for(j = 0; j < dsg->nr; j++) {
		if(ds_skip_dst(dsg->dlist[j].flags)) {
			inactive++;
		} else {
			active++;
		}
		if(_pv_dsg_fetch_uri.s != NULL && _pv_dsg_fetch_uri.len > 0) {
			if((_pv_dsg_fetch_uri.len == dsg->dlist[j].uri.len)
					&& (strncmp(dsg->dlist[j].uri.s, _pv_dsg_fetch_uri.s,
								_pv_dsg_fetch_uri.len)
							== 0)) {
				memcpy(&ocdata, &dsg->dlist[j].ocdata, sizeof(ds_ocdata_t));
			}
		}
	}
	lock_release(&dsg->lock);
	ds_put_list(list);

	switch(param->pvn.u.isname.name.n) {
		case 0: /* count */
			return pv_get_sintval(msg, param, res, count);
		case 1: /* active */
			return pv_get_sintval(msg, param, res, active);
		case 2: /* inactive */
			return pv_get_sintval(msg, param, res, inactive);
		case 3: /* pactive */
			if(count == 0)
				return pv_get_sintval(msg, param, res, 0);
			return pv_get_sintval(
					msg, param, res, (int)((active * 100) / count));
		case 4: /* pinactive */
			if(count == 0)
				return pv_get_sintval(msg, param, res, 0);
			return pv_get_sintval(
					msg, param, res, (int)((inactive * 100) / count));
		case 5: /* octime_sec */
			return pv_get_uintval(
					msg, param, res, (unsigned long)ocdata.octime.tv_sec);
		case 6: /* octime_usec */
			return pv_get_uintval(
					msg, param, res, (unsigned long)ocdata.octime.tv_usec);
		case 7: /* ocseq */
			return pv_get_sintval(msg, param, res, ocdata.ocseq);
		case 8: /* ocrate */
			return pv_get_sintval(msg, param, res, ocdata.ocrate);
		default:
			return pv_get_null(msg, param, res);
	}
}

/**
 *
 */
static int pv_parse_dsg(pv_spec_p sp, str *in)
{
	if(sp == NULL || in == NULL || in->len <= 0)
		return -1;

	switch(in->len) {
		case 5:
			if(strncmp(in->s, "count", 5) == 0)
				sp->pvp.pvn.u.isname.name.n = 0;
			else if(strncmp(in->s, "ocseq", 5) == 0)
				sp->pvp.pvn.u.isname.name.n = 7;
			else
				goto error;
			break;
		case 6:
			if(strncmp(in->s, "active", 6) == 0)
				sp->pvp.pvn.u.isname.name.n = 1;
			else if(strncmp(in->s, "ocrate", 6) == 0)
				sp->pvp.pvn.u.isname.name.n = 8;
			else
				goto error;
			break;
		case 7:
			if(strncmp(in->s, "pactive", 7) == 0)
				sp->pvp.pvn.u.isname.name.n = 3;
			else
				goto error;
			break;
		case 8:
			if(strncmp(in->s, "inactive", 8) == 0)
				sp->pvp.pvn.u.isname.name.n = 2;
			else
				goto error;
			break;
		case 9:
			if(strncmp(in->s, "pinactive", 9) == 0)
				sp->pvp.pvn.u.isname.name.n = 4;
			else
				goto error;
			break;
		case 10:
			if(strncmp(in->s, "octime_sec", 10) == 0)
				sp->pvp.pvn.u.isname.name.n = 5;
			else
				goto error;
			break;
		case 11:
			if(strncmp(in->s, "octime_usec", 11) == 0)
				sp->pvp.pvn.u.isname.name.n = 6;
			else
				goto error;
			break;
		default:
			goto error;
	}
	sp->pvp.pvn.type = PV_NAME_INTSTR;
	sp->pvp.pvn.u.isname.type = 0;

	return 0;

error:
	LM_ERR("unknown PV key: %.*s\n", in->len, in->s);
	return -1;
}

/* KEMI wrappers */
/**
 *
 */
static int ki_ds_select(sip_msg_t *msg, int set, int alg)
{
	return ds_select_dst_limit(msg, set, alg, 0xffff /* limit number of dst*/,
			2 /*set no dst/uri*/, NULL);
}

/**
 *
 */
static int ki_ds_select_limit(sip_msg_t *msg, int set, int alg, int limit)
{
	return ds_select_dst_limit(msg, set, alg, limit /* limit number of dst*/,
			2 /*set no dst/uri*/, NULL);
}

/**
 *
 */
static int ki_ds_select_dns(sip_msg_t *msg)
{
	return ds_select_dns(msg, 0);
}

/**
 *
 */
static int ki_ds_select_dns_limit(sip_msg_t *msg, int limit)
{
	if(limit < 0) {
		LM_ERR("DNS destination limit must not be negative\n");
		return -1;
	}
	return ds_select_dns(msg, (uint32_t)limit);
}

/**
 *
 */
static int ki_ds_select_dst(sip_msg_t *msg, int set, int alg)
{
	return ds_select_dst_limit(msg, set, alg, 0xffff /* limit number of dst*/,
			0 /*set dst uri*/, NULL);
}

/**
 *
 */
static int ki_ds_select_dst_limit(sip_msg_t *msg, int set, int alg, int limit)
{
	return ds_select_dst_limit(msg, set, alg, limit /* limit number of dst*/,
			0 /*set dst uri*/, NULL);
}

/**
 *
 */
static int ki_ds_select_domain(sip_msg_t *msg, int set, int alg)
{
	return ds_select_dst_limit(msg, set, alg, 0xffff /* limit number of dst*/,
			1 /*set host port*/, NULL);
}

/**
 *
 */
static int ki_ds_select_domain_limit(
		sip_msg_t *msg, int set, int alg, int limit)
{
	return ds_select_dst_limit(msg, set, alg, limit /* limit number of dst*/,
			1 /*set host port*/, NULL);
}

/**
 *
 */
static int ki_ds_next_dst(sip_msg_t *msg)
{
	return ds_update_dst(msg, DS_USE_NEXT, DS_SETOP_DSTURI /*set dst uri*/);
}

/**
 *
 */
static int ki_ds_next_domain(sip_msg_t *msg)
{
	return ds_update_dst(msg, DS_USE_NEXT, DS_SETOP_RURI /*set host port*/);
}

/**
 *
 */
static int ki_ds_set_dst(sip_msg_t *msg)
{
	return ds_update_dst(msg, DS_USE_CRT, DS_SETOP_DSTURI /*set dst uri*/);
}

/**
 *
 */
static int ki_ds_set_domain(sip_msg_t *msg)
{
	return ds_update_dst(msg, DS_USE_CRT, DS_SETOP_RURI /*set host port*/);
}

/**
 *
 */
/* clang-format off */
static sr_kemi_t sr_kemi_dispatcher_exports[] = {
	{ str_init("dispatcher"), str_init("ds_select"),
		SR_KEMIP_INT, ki_ds_select,
		{ SR_KEMIP_INT, SR_KEMIP_INT, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_select_limit"),
		SR_KEMIP_INT, ki_ds_select_limit,
		{ SR_KEMIP_INT, SR_KEMIP_INT, SR_KEMIP_INT,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_select_dns"),
		SR_KEMIP_INT, ki_ds_select_dns,
		{ SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_select_dns_limit"),
		SR_KEMIP_INT, ki_ds_select_dns_limit,
		{ SR_KEMIP_INT, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_select_domain"),
		SR_KEMIP_INT, ki_ds_select_domain,
		{ SR_KEMIP_INT, SR_KEMIP_INT, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_select_domain_limit"),
		SR_KEMIP_INT, ki_ds_select_domain_limit,
		{ SR_KEMIP_INT, SR_KEMIP_INT, SR_KEMIP_INT,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_next_domain"),
		SR_KEMIP_INT, ki_ds_next_domain,
		{ SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_set_domain"),
		SR_KEMIP_INT, ki_ds_set_domain,
		{ SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_select_dst"),
		SR_KEMIP_INT, ki_ds_select_dst,
		{ SR_KEMIP_INT, SR_KEMIP_INT, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_select_dst_limit"),
		SR_KEMIP_INT, ki_ds_select_dst_limit,
		{ SR_KEMIP_INT, SR_KEMIP_INT, SR_KEMIP_INT,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_select_routes"),
		SR_KEMIP_INT, ki_ds_select_routes,
		{ SR_KEMIP_STR, SR_KEMIP_STR, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_select_routes_limit"),
		SR_KEMIP_INT, ki_ds_select_routes_limit,
		{ SR_KEMIP_STR, SR_KEMIP_STR, SR_KEMIP_INT,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_next_dst"),
		SR_KEMIP_INT, ki_ds_next_dst,
		{ SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_set_dst"),
		SR_KEMIP_INT, ki_ds_set_dst,
		{ SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_mark_dst"),
		SR_KEMIP_INT, ki_ds_mark_dst,
		{ SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_mark_dst_state"),
		SR_KEMIP_INT, ki_ds_mark_dst_state,
		{ SR_KEMIP_STR, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_mark_addr"),
		SR_KEMIP_INT, ki_ds_mark_addr,
		{ SR_KEMIP_STR, SR_KEMIP_INT, SR_KEMIP_STR,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_is_from_lists"),
		SR_KEMIP_INT, ki_ds_is_from_lists,
		{ SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_is_from_list"),
		SR_KEMIP_INT, ds_is_from_list,
		{ SR_KEMIP_INT, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_is_from_list_mode"),
		SR_KEMIP_INT, ki_ds_is_from_list_mode,
		{ SR_KEMIP_INT, SR_KEMIP_INT, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_is_from_list_uri"),
		SR_KEMIP_INT, ki_ds_is_from_list_uri,
		{ SR_KEMIP_INT, SR_KEMIP_INT, SR_KEMIP_STR,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_load_update"),
		SR_KEMIP_INT, ds_load_update,
		{ SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_load_unset"),
		SR_KEMIP_INT, ds_load_unset,
		{ SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_load_unset_callid"),
		SR_KEMIP_INT, ds_load_unset_callid,
		{ SR_KEMIP_STR, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_reload"),
		SR_KEMIP_INT, ds_reload,
		{ SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_list_exists"),
		SR_KEMIP_INT, ki_ds_list_exists,
		{ SR_KEMIP_INT, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_is_active"),
		SR_KEMIP_INT, ki_ds_is_active,
		{ SR_KEMIP_INT, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("dispatcher"), str_init("ds_is_active_uri"),
		SR_KEMIP_INT, ki_ds_is_active_uri,
		{ SR_KEMIP_INT, SR_KEMIP_STR, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ {0, 0}, {0, 0}, 0, NULL, { 0, 0, 0, 0, 0, 0 } }
};
/* clang-format on */

/**
 *
 */
int mod_register(char *path, int *dlflags, void *p1, void *p2)
{
	sr_kemi_modules_add(sr_kemi_dispatcher_exports);
	return 0;
}

/*** RPC implementation ***/

static const char *dispatcher_rpc_reload_doc[2] = {
		"Reload dispatcher destination sets", 0};


/*
 * RPC command to reload dispatcher destination sets
 */
static void dispatcher_rpc_reload(rpc_t *rpc, void *ctx)
{

	if(ds_rpc_reload_time != NULL) {
		if(*ds_rpc_reload_time != 0
				&& *ds_rpc_reload_time > time(NULL) - ds_reload_delta) {
			LM_ERR("ongoing reload\n");
			rpc->fault(ctx, 500, "Ongoing reload");
			return;
		}
		*ds_rpc_reload_time = time(NULL);
	}

	if(!ds_db_url.s) {
		if(ds_load_list(dslistfile) != 0) {
			rpc->fault(ctx, 500, "Reload Failed");
			return;
		}
	} else {
		if(ds_reload_db() < 0) {
			rpc->fault(ctx, 500, "Reload Failed");
			return;
		}
	}
	ds_run_init_event_routes();
	rpc->rpl_printf(ctx, "Ok. Dispatcher successfully reloaded.");
	return;
}


static const char *dispatcher_rpc_list_doc[2] = {
		"Return the content of dispatcher sets", 0};

static const char *dispatcher_rpc_show_doc[2] = {
		"Return destinations matching a group and optional address", 0};

static const char *dispatcher_rpc_load_list_doc[2] = {
		"Return the content of the call-load hash table", 0};

static const char *dispatcher_rpc_load_add_doc[2] = {
		"Add a call-load hash-table entry", 0};

static const char *dispatcher_rpc_load_set_doc[2] = {
		"Update fields of a call-load hash-table entry", 0};

static const char *dispatcher_rpc_load_rm_doc[2] = {
		"Remove a matching call-load hash-table entry", 0};


#define DS_RPC_PRINT_NORMAL 1
#define DS_RPC_PRINT_SHORT 2
#define DS_RPC_PRINT_FULL 3

/**
 *
 */
static int ds_rpc_print_group(ds_set_t *node, rpc_t *rpc, void *ctx,
		void *rpc_handle, int mode, str *address)
{
	void *rh;
	void *sh;
	void *vh;
	void *wh;
	void *lh;
	void *dh;
	int j;
	char c[3];
	str data = STR_NULL;
	char ipbuf[IP_ADDR_MAX_STRZ_SIZE];

	if(!node)
		return 0;

	if(rpc->struct_add(rpc_handle, "{", "SET", &sh) < 0) {
		rpc->fault(ctx, 500, "Internal error set structure");
		return -1;
	}
	if(rpc->struct_add(sh, "d[", "ID", node->id, "TARGETS", &rh) < 0) {
		rpc->fault(ctx, 500, "Internal error creating set id");
		return -1;
	}

	for(j = 0; j < node->nr; j++) {
		if(address != NULL
				&& (node->dlist[j].uri.len != address->len
						|| strncasecmp(node->dlist[j].uri.s, address->s,
								   address->len)
								   != 0))
			continue;

		if(rpc->struct_add(rh, "{", "DEST", &vh) < 0) {
			rpc->fault(ctx, 500, "Internal error creating dest");
			return -1;
		}

		memset(&c, 0, sizeof(c));
		if(node->dlist[j].flags & DS_INACTIVE_DST)
			c[0] = 'I';
		else if(node->dlist[j].flags & DS_DISABLED_DST)
			c[0] = 'D';
		else if(node->dlist[j].flags & DS_TRYING_DST)
			c[0] = 'T';
		else
			c[0] = 'A';

		if(node->dlist[j].flags & DS_PROBING_DST)
			c[1] = 'P';
		else if(node->dlist[j].flags & DS_NOPING_DST)
			c[1] = 'N';
		else
			c[1] = 'X';

		if(rpc->struct_add(vh, "dSsduS", "IDX", j, "URI", &node->dlist[j].uri,
				   "FLAGS", c, "PRIORITY", node->dlist[j].priority, "PRESSURE",
				   node->dlist[j].pressure, "IUID", &node->dlist[j].suid)
				< 0) {
			rpc->fault(ctx, 500, "Internal error creating dest struct");
			return -1;
		}

		if(mode == DS_RPC_PRINT_FULL) {
			ipbuf[0] = '\0';
			ip_addr2sbufz(
					&node->dlist[j].ip_address, ipbuf, IP_ADDR_MAX_STRZ_SIZE);
			if(rpc->struct_add(vh, "Ssddjjujjjj", "HOST", &node->dlist[j].host,
					   "IPADDR", ipbuf, "PORT", (int)node->dlist[j].port,
					   "PROTOID", (int)node->dlist[j].proto, "DNSTIME_SEC",
					   (unsigned long)node->dlist[j].dnstime.tv_sec,
					   "DNSTIME_USEC",
					   (unsigned long)node->dlist[j].dnstime.tv_usec, "OCRATE",
					   node->dlist[j].ocdata.ocrate, "OCIDX",
					   (unsigned long)node->dlist[j].ocdata.ocidx, "OCSEQ",
					   (unsigned long)node->dlist[j].ocdata.ocseq, "OCTIME_SEC",
					   (unsigned long)node->dlist[j].ocdata.octime.tv_sec,
					   "OCTIME_USEC",
					   (unsigned long)node->dlist[j].ocdata.octime.tv_usec)
					< 0) {
				rpc->fault(ctx, 500, "Internal error creating dest struct");
				return -1;
			}
		}

		if((mode != DS_RPC_PRINT_SHORT && node->dlist[j].attrs.body.s != NULL)
				|| (mode == DS_RPC_PRINT_FULL)) {
			if(rpc->struct_add(vh, "{", "ATTRS", &wh) < 0) {
				rpc->fault(ctx, 500, "Internal error creating dest struct");
				return -1;
			}
			if(rpc->struct_add(wh, "SSddddSSSSSjj", "BODY",
					   &(node->dlist[j].attrs.body), "DUID",
					   (node->dlist[j].attrs.duid.s)
							   ? &(node->dlist[j].attrs.duid)
							   : &data,
					   "PROBING_COUNT", node->dlist[j].probing_count, "MAXLOAD",
					   node->dlist[j].attrs.maxload, "WEIGHT",
					   node->dlist[j].attrs.weight, "RWEIGHT",
					   node->dlist[j].attrs.rweight, "SOCKET",
					   (node->dlist[j].attrs.socket.s)
							   ? &(node->dlist[j].attrs.socket)
							   : &data,
					   "SOCKNAME",
					   (node->dlist[j].attrs.sockname.s)
							   ? &(node->dlist[j].attrs.sockname)
							   : &data,
					   "SOCKMAP",
					   (node->dlist[j].attrs.sockmap.s)
							   ? &(node->dlist[j].attrs.sockmap)
							   : &data,
					   "PING_SOCKET",
					   (node->dlist[j].attrs.ping_socket.s)
							   ? &(node->dlist[j].attrs.ping_socket)
							   : &data,
					   "OBPROXY",
					   (node->dlist[j].attrs.obproxy.s)
							   ? &(node->dlist[j].attrs.obproxy)
							   : &data,
					   "OCMIN", node->dlist[j].ocdata.ocmin, "OCMAX",
					   node->dlist[j].ocdata.ocmax)
					< 0) {
				rpc->fault(ctx, 500, "Internal error creating attrs struct");
				return -1;
			}
		}
		if(ds_ping_latency_stats) {
			if(rpc->struct_add(vh, "{", "LATENCY", &lh) < 0) {
				rpc->fault(ctx, 500, "Internal error creating dest");
				return -1;
			}
			if(rpc->struct_add(lh, "fffdd", "AVG",
					   node->dlist[j].latency_stats.average, "STD",
					   node->dlist[j].latency_stats.stdev, "EST",
					   node->dlist[j].latency_stats.estimate, "MAX",
					   node->dlist[j].latency_stats.max, "TIMEOUT",
					   node->dlist[j].latency_stats.timeout)
					< 0) {
				rpc->fault(ctx, 500, "Internal error creating dest struct");
				return -1;
			}
		}
		if(ds_hash_size > 0) {
			if(rpc->struct_add(vh, "{", "RUNTIME", &dh) < 0) {
				rpc->fault(ctx, 500, "Internal error creating runtime struct");
				return -1;
			}
			if(rpc->struct_add(dh, "d", "DLGLOAD", node->dlist[j].dload) < 0) {
				rpc->fault(ctx, 500, "Internal error creating runtime attrs");
				return -1;
			}
		}
	}

	return 0;
}

static int ds_rpc_print_set(
		ds_set_t *node, rpc_t *rpc, void *ctx, void *rpc_handle, int mode)
{
	int i;
	int rc;

	if(!node)
		return 0;

	for(i = 0; i < 2; ++i) {
		rc = ds_rpc_print_set(node->next[i], rpc, ctx, rpc_handle, mode);
		if(rc != 0)
			return rc;
	}

	return ds_rpc_print_group(node, rpc, ctx, rpc_handle, mode, NULL);
}

/*
 * RPC command to print dispatcher destination sets
 */
static void dispatcher_rpc_list(rpc_t *rpc, void *ctx)
{
	void *th;
	void *ih;
	int n;
	str smode;
	int vmode = DS_RPC_PRINT_NORMAL;
	ds_list_t *dslist = NULL;
	int dslistnr = 0;

	n = rpc->scan(ctx, "*S", &smode);
	if(n == 1) {
		if(smode.len == 5 && strncasecmp(smode.s, "short", 5) == 0) {
			vmode = DS_RPC_PRINT_SHORT;
		} else if(smode.len == 4 && strncasecmp(smode.s, "full", 4) == 0) {
			vmode = DS_RPC_PRINT_FULL;
		}
	}

	dslist = ds_get_list();
	dslistnr = ds_get_list_nr();

	if(dslist == NULL || dslistnr <= 0) {
		ds_put_list(dslist);
		LM_DBG("no destination sets\n");
		rpc->fault(ctx, 500, "No Destination Sets");
		return;
	}

	/* add entry node */
	if(rpc->add(ctx, "{", &th) < 0) {
		ds_put_list(dslist);
		rpc->fault(ctx, 500, "Internal error root reply");
		return;
	}
	if(rpc->struct_add(th, "d[", "NRSETS", dslistnr, "RECORDS", &ih) < 0) {
		ds_put_list(dslist);
		rpc->fault(ctx, 500, "Internal error sets structure");
		return;
	}

	ds_rpc_print_set(dslist->head, rpc, ctx, ih, vmode);
	ds_put_list(dslist);

	return;
}

/* RPC command to print one destination group, optionally filtered by URI. */
static void dispatcher_rpc_show(rpc_t *rpc, void *ctx)
{
	int group;
	int i;
	int n;
	int matched = 0;
	str address = STR_NULL;
	ds_list_t *list;
	ds_set_t *node;
	void *th;
	void *ih;

	n = rpc->scan(ctx, "d*S", &group, &address);
	if(n < 1) {
		rpc->fault(ctx, 500, "Invalid Parameters");
		return;
	}

	list = ds_get_list();
	node = ds_list_lookup(list, group);
	if(node == NULL) {
		ds_put_list(list);
		rpc->fault(ctx, 404, "Destination Group Not Found");
		return;
	}

	if(n == 2) {
		for(i = 0; i < node->nr; i++) {
			if(node->dlist[i].uri.len == address.len
					&& strncasecmp(node->dlist[i].uri.s, address.s, address.len)
							   == 0) {
				matched = 1;
				break;
			}
		}
		if(!matched) {
			ds_put_list(list);
			rpc->fault(ctx, 404, "Destination Not Found");
			return;
		}
	}

	if(rpc->add(ctx, "{", &th) < 0) {
		ds_put_list(list);
		rpc->fault(ctx, 500, "Internal error root reply");
		return;
	}
	if(rpc->struct_add(th, "d[", "NRSETS", 1, "RECORDS", &ih) < 0) {
		ds_put_list(list);
		rpc->fault(ctx, 500, "Internal error sets structure");
		return;
	}

	ds_rpc_print_group(
			node, rpc, ctx, ih, DS_RPC_PRINT_NORMAL, n == 2 ? &address : NULL);
	ds_put_list(list);
}

typedef struct ds_rpc_ctx
{
	rpc_t *rpc;
	void *ctx;
} ds_rpc_ctx_t;

static int dispatcher_rpc_load_list_cell(
		unsigned int slot, const ds_cell_t *cell, void *param)
{
	ds_rpc_ctx_t *rctx = param;
	void *th;

	if(rctx->rpc->add(rctx->ctx, "{", &th) < 0) {
		return -1;
	}
	if(rctx->rpc->struct_add(th, "uudSSdjj", "SLOT", slot, "CELLID",
			   cell->cellid, "GROUP", cell->dset, "DUID", &cell->duid, "CALLID",
			   &cell->callid, "STATE", cell->state, "EXPIRE",
			   (unsigned long)cell->expire, "INITEXPIRE",
			   (unsigned long)cell->initexpire)
			< 0) {
		return -1;
	}
	return 0;
}

/* RPC command to print the call-load hash table. */
static void dispatcher_rpc_load_list(rpc_t *rpc, void *ctx)
{
	ds_rpc_ctx_t rctx;

	rctx.rpc = rpc;
	rctx.ctx = ctx;
	if(ds_load_for_each(dispatcher_rpc_load_list_cell, &rctx) < 0) {
		rpc->fault(ctx, 500, "Internal error creating load list");
	}
}

/**
 * RPC command to add a call-load hash-table item
 */
static void dispatcher_rpc_load_add(rpc_t *rpc, void *ctx)
{
	int group;
	int n;
	int ret;
	int state;
	unsigned int expire = 0;
	unsigned int initexpire = 0;
	str duid;
	str callid;

	n = rpc->scan(ctx, "dSSd*uu", &group, &duid, &callid, &state, &expire,
			&initexpire);
	if(n < 4) {
		rpc->fault(ctx, 500, "Invalid Parameters");
		return;
	}
	if(state != DS_LOAD_INIT && state != DS_LOAD_CONFIRMED) {
		rpc->fault(ctx, 400, "State must be 0 or 1");
		return;
	}

	ret = ds_load_add_record(group, &duid, &callid, state, expire, initexpire);
	if(ret == -2) {
		rpc->fault(ctx, 404, "Destination Not Found");
		return;
	}
	if(ret == -3) {
		rpc->fault(ctx, 409, "Call-ID Already Exists");
		return;
	}
	if(ret < 0) {
		rpc->fault(ctx, 500, "Adding load item failed");
		return;
	}

	rpc->rpl_printf(ctx, "Ok. Load item added.");
}

/**
 * RPC command to update selected fields of a call-load hash-table item
 */
static void dispatcher_rpc_load_set(rpc_t *rpc, void *ctx)
{
	int group;
	int n;
	int ret;
	int state = 0;
	int set_state = 0;
	int set_expire = 0;
	int set_initexpire = 0;
	unsigned long expire = 0;
	unsigned long initexpire = 0;
	unsigned long value;
	str attr;
	str duid;
	str callid;

	if(rpc->scan(ctx, "dSS", &group, &duid, &callid) < 3) {
		rpc->fault(ctx, 500, "Invalid Parameters");
		return;
	}

	while((n = rpc->scan(ctx, "*Sj", &attr, &value)) != 0) {
		if(n != 2) {
			rpc->fault(ctx, 400, "Attribute requires a value");
			return;
		}
		if(attr.len == 5 && strncasecmp(attr.s, "state", 5) == 0) {
			if(set_state) {
				rpc->fault(ctx, 400, "Duplicate state attribute");
				return;
			}
			if(value != DS_LOAD_INIT && value != DS_LOAD_CONFIRMED) {
				rpc->fault(ctx, 400, "State must be 0 or 1");
				return;
			}
			state = (int)value;
			set_state = 1;
		} else if(attr.len == 6 && strncasecmp(attr.s, "expire", 6) == 0) {
			if(set_expire) {
				rpc->fault(ctx, 400, "Duplicate expire attribute");
				return;
			}
			expire = value;
			set_expire = 1;
		} else if(attr.len == 10
				  && strncasecmp(attr.s, "initexpire", 10) == 0) {
			if(set_initexpire) {
				rpc->fault(ctx, 400, "Duplicate initexpire attribute");
				return;
			}
			initexpire = value;
			set_initexpire = 1;
		} else {
			rpc->fault(ctx, 400, "Unknown load attribute");
			return;
		}
	}

	if(!set_state && !set_expire && !set_initexpire) {
		rpc->fault(ctx, 400, "At least one attribute is required");
		return;
	}

	ret = ds_load_set_record(group, &duid, &callid, set_state, state,
			set_expire, expire, set_initexpire, initexpire);
	if(ret == -2) {
		rpc->fault(ctx, 404, "Load Entry Not Found");
		return;
	}
	if(ret < 0) {
		rpc->fault(ctx, 500, "Updating load item failed");
		return;
	}

	rpc->rpl_printf(ctx, "Ok. Load item updated.");
}

/**
 * RPC command to remove a matching call-load hash-table entry
 */
static void dispatcher_rpc_load_rm(rpc_t *rpc, void *ctx)
{
	int group;
	int ret;
	str duid;
	str callid;

	if(rpc->scan(ctx, "dSS", &group, &duid, &callid) < 3) {
		rpc->fault(ctx, 500, "Invalid Parameters");
		return;
	}

	ret = ds_load_remove_match(group, &duid, &callid);
	if(ret == -2) {
		rpc->fault(ctx, 404, "Load Entry Not Found");
		return;
	}
	if(ret < 0) {
		rpc->fault(ctx, 500, "Removing load entry failed");
		return;
	}

	rpc->rpl_printf(ctx, "Ok. Load entry removed.");
}


/*
 * RPC command to set the state of a destination address or duid
 */
static void dispatcher_rpc_set_state_helper(rpc_t *rpc, void *ctx, int mattr)
{
	int group;
	str dest;
	str state;
	int stval;

	if(rpc->scan(ctx, ".SdS", &state, &group, &dest) < 3) {
		rpc->fault(ctx, 500, "Invalid Parameters");
		return;
	}
	if(state.len <= 0 || state.s == NULL) {
		LM_ERR("bad state value\n");
		rpc->fault(ctx, 500, "Invalid State Parameter");
		return;
	}

	stval = 0;
	if(state.s[0] == '0' || state.s[0] == 'I' || state.s[0] == 'i') {
		/* set inactive */
		stval |= DS_INACTIVE_DST;
		if((state.len > 1) && (state.s[1] == 'P' || state.s[1] == 'p'))
			stval |= DS_PROBING_DST;
	} else if(state.s[0] == '1' || state.s[0] == 'A' || state.s[0] == 'a') {
		/* set active */
		if((state.len > 1) && (state.s[1] == 'P' || state.s[1] == 'p'))
			stval |= DS_PROBING_DST;
	} else if(state.s[0] == '2' || state.s[0] == 'D' || state.s[0] == 'd') {
		/* set disabled */
		stval |= DS_DISABLED_DST;
	} else if(state.s[0] == '3' || state.s[0] == 'T' || state.s[0] == 't') {
		/* set trying */
		stval |= DS_TRYING_DST;
		if((state.len > 1) && (state.s[1] == 'P' || state.s[1] == 'p'))
			stval |= DS_PROBING_DST;
	} else {
		LM_ERR("unknown state value\n");
		rpc->fault(ctx, 500, "Unknown State Value");
		return;
	}

	if(dest.len == 3 && strncmp(dest.s, "all", 3) == 0) {
		ds_reinit_state_all(group, stval);
	} else {
		if(mattr == 1) {
			if(ds_reinit_duid_state(group, &dest, stval) < 0) {
				rpc->fault(ctx, 500, "State Update Failed");
				return;
			}
		} else {
			if(ds_reinit_state(group, &dest, NULL, stval) < 0) {
				rpc->fault(ctx, 500, "State Update Failed");
				return;
			}
		}
	}
	rpc->rpl_printf(ctx, "Ok. Dispatcher state updated.");
	return;
}


static const char *dispatcher_rpc_set_state_doc[2] = {
		"Set the state of a destination by address", 0};

/*
 * RPC command to set the state of a destination address
 */
static void dispatcher_rpc_set_state(rpc_t *rpc, void *ctx)
{
	dispatcher_rpc_set_state_helper(rpc, ctx, 0);
}

static const char *dispatcher_rpc_set_duid_state_doc[2] = {
		"Set the state of a destination by duid", 0};

/*
 * RPC command to set the state of a destination duid
 */
static void dispatcher_rpc_set_duid_state(rpc_t *rpc, void *ctx)
{
	dispatcher_rpc_set_state_helper(rpc, ctx, 1);
}

static const char *dispatcher_rpc_ping_active_doc[2] = {
		"Manage setting on/off the pinging (keepalive) of destinations", 0};


/*
 * RPC command to set the state of a destination address
 */
static void dispatcher_rpc_ping_active(rpc_t *rpc, void *ctx)
{
	int state;
	int ostate;
	void *th;

	if(rpc->scan(ctx, "*d", &state) != 1) {
		state = -1;
	}
	ostate = ds_ping_active_get();
	/* add entry node */
	if(rpc->add(ctx, "{", &th) < 0) {
		rpc->fault(ctx, 500, "Internal error root reply");
		return;
	}
	if(state == -1) {
		if(rpc->struct_add(th, "d", "OldPingState", ostate) < 0) {
			rpc->fault(ctx, 500, "Internal error reply structure");
			return;
		}
		return;
	}

	if(ds_ping_active_set(state) < 0) {
		rpc->fault(ctx, 500, "Ping State Update Failed");
		return;
	}
	if(rpc->struct_add(th, "dd", "NewPingState", state, "OldPingState", ostate)
			< 0) {
		rpc->fault(ctx, 500, "Internal error reply structure");
		return;
	}
	return;
}

static const char *dispatcher_rpc_add_doc[2] = {
		"Add a destination address in memory", 0};


/*
 * RPC command to add a destination address to memory
 */
static void dispatcher_rpc_add(rpc_t *rpc, void *ctx)
{
	int group, flags, priority, nparams;
	str dest;
	str attrs = STR_NULL;

	if(ds_rpc_reload_time != NULL) {
		if(*ds_rpc_reload_time != 0
				&& *ds_rpc_reload_time > time(NULL) - ds_reload_delta) {
			LM_ERR("ongoing reload\n");
			rpc->fault(ctx, 500, "Ongoing reload");
			return;
		}
		*ds_rpc_reload_time = time(NULL);
	}

	flags = 0;
	priority = 0;

	nparams =
			rpc->scan(ctx, "dS*ddS", &group, &dest, &flags, &priority, &attrs);
	if(nparams < 2) {
		rpc->fault(ctx, 500, "Invalid Parameters");
		return;
	} else if(nparams <= 4) {
		attrs.s = 0;
		attrs.len = 0;
	}

	if(ds_add_dst(group, &dest, flags, priority, &attrs) != 0) {
		rpc->fault(ctx, 500, "Adding dispatcher dst failed");
		return;
	}
	rpc->rpl_printf(ctx, "Ok. Dispatcher destination added.");
	return;
}

static const char *dispatcher_rpc_remove_doc[2] = {
		"Remove a destination address from memory", 0};

static const char *dispatcher_rpc_update_doc[2] = {
		"Update a destination address in memory", 0};


/*
 * RPC command to remove a destination address from memory
 */
static void dispatcher_rpc_remove(rpc_t *rpc, void *ctx)
{
	int group;
	str dest;

	if(ds_rpc_reload_time != NULL) {
		if(*ds_rpc_reload_time != 0
				&& *ds_rpc_reload_time > time(NULL) - ds_reload_delta) {
			LM_ERR("ongoing reload\n");
			rpc->fault(ctx, 500, "Ongoing reload");
			return;
		}
		*ds_rpc_reload_time = time(NULL);
	}

	if(rpc->scan(ctx, "dS", &group, &dest) < 2) {
		rpc->fault(ctx, 500, "Invalid Parameters");
		return;
	}

	if(ds_remove_dst(group, &dest) != 0) {
		rpc->fault(ctx, 500, "Removing dispatcher dst failed");
		return;
	}
	rpc->rpl_printf(ctx, "Ok. Dispatcher destination removed.");
	return;
}

/*
 * RPC command to replace a destination address in memory
 */
static void dispatcher_rpc_update(rpc_t *rpc, void *ctx)
{
	int group, flags, priority, nparams;
	str dest;
	str attrs = STR_NULL;

	if(ds_rpc_reload_time != NULL) {
		if(*ds_rpc_reload_time != 0
				&& *ds_rpc_reload_time > time(NULL) - ds_reload_delta) {
			LM_ERR("ongoing reload\n");
			rpc->fault(ctx, 500, "Ongoing reload");
			return;
		}
		*ds_rpc_reload_time = time(NULL);
	}

	flags = 0;
	priority = 0;

	nparams =
			rpc->scan(ctx, "dS*ddS", &group, &dest, &flags, &priority, &attrs);
	if(nparams < 2) {
		rpc->fault(ctx, 500, "Invalid Parameters");
		return;
	} else if(nparams <= 4) {
		attrs.s = 0;
		attrs.len = 0;
	}

	if(ds_update_dst_record(group, &dest, flags, priority, &attrs) != 0) {
		rpc->fault(ctx, 500, "Updating dispatcher dst failed");
		return;
	}
	rpc->rpl_printf(ctx, "Ok. Dispatcher destination updated.");
	return;
}

static const char *dispatcher_rpc_pressure_dec_doc[2] = {
		"Decrement the pressure of a destination address", 0};

static const char *dispatcher_rpc_pressure_inc_doc[2] = {
		"Increment the pressure of a destination address", 0};

static const char *dispatcher_rpc_pressure_set_doc[2] = {
		"Set the pressure of a destination address", 0};

static const char *dispatcher_rpc_weight_gset_doc[2] = {
		"Set all destination weights in a group", 0};

static const char *dispatcher_rpc_rweight_gset_doc[2] = {
		"Set all destination relative weights in a group", 0};

static void dispatcher_rpc_pressure_update(rpc_t *rpc, void *ctx, int increment)
{
	int group;
	int ret;
	str dest;
	uint32_t pressure;
	void *th;

	if(rpc->scan(ctx, "dS", &group, &dest) < 2) {
		rpc->fault(ctx, 500, "Invalid Parameters");
		return;
	}

	ret = increment ? ds_pressure_inc(group, &dest, &pressure)
					: ds_pressure_dec(group, &dest, &pressure);
	if(ret == -1) {
		rpc->fault(ctx, 404, "Destination Group Not Found");
		return;
	}
	if(ret == -2) {
		rpc->fault(ctx, 404, "Destination Not Found");
		return;
	}

	if(rpc->add(ctx, "{", &th) < 0
			|| rpc->struct_add(th, "dSu", "GROUP", group, "URI", &dest,
					   "PRESSURE", pressure)
					   < 0) {
		rpc->fault(ctx, 500, "Internal error reply structure");
	}
}

/* RPC command to decrement destination pressure. */
static void dispatcher_rpc_pressure_dec(rpc_t *rpc, void *ctx)
{
	dispatcher_rpc_pressure_update(rpc, ctx, 0);
}

/* RPC command to increment destination pressure. */
static void dispatcher_rpc_pressure_inc(rpc_t *rpc, void *ctx)
{
	dispatcher_rpc_pressure_update(rpc, ctx, 1);
}

/* RPC command to set destination pressure. */
static void dispatcher_rpc_pressure_set(rpc_t *rpc, void *ctx)
{
	int group;
	int ret;
	str dest;
	uint32_t pressure;
	uint32_t value;
	void *th;

	if(rpc->scan(ctx, "dSu", &group, &dest, &value) < 3) {
		rpc->fault(ctx, 500, "Invalid Parameters");
		return;
	}

	ret = ds_pressure_set(group, &dest, value, &pressure);
	if(ret == -1) {
		rpc->fault(ctx, 404, "Destination Group Not Found");
		return;
	}
	if(ret == -2) {
		rpc->fault(ctx, 404, "Destination Not Found");
		return;
	}

	if(rpc->add(ctx, "{", &th) < 0
			|| rpc->struct_add(th, "dSu", "GROUP", group, "URI", &dest,
					   "PRESSURE", pressure)
					   < 0) {
		rpc->fault(ctx, 500, "Internal error reply structure");
	}
}

static void dispatcher_rpc_weights_set(rpc_t *rpc, void *ctx, int relative)
{
	int group;
	int weight;
	int count = 0;
	int nr;
	int ret;
	int *weights;
	ds_list_t *list;
	ds_set_t *node;
	void *th;

	if(rpc->scan(ctx, "d", &group) < 1) {
		rpc->fault(ctx, 500, "Invalid Parameters");
		return;
	}

	list = ds_get_list();
	if(list == NULL) {
		rpc->fault(ctx, 404, "Destination Group Not Found");
		return;
	}
	node = ds_list_lookup(list, group);
	if(node == NULL) {
		ds_put_list(list);
		rpc->fault(ctx, 404, "Destination Group Not Found");
		return;
	}
	nr = node->nr;
	ds_put_list(list);

	weights = pkg_malloc(sizeof(int) * nr);
	if(weights == NULL) {
		PKG_MEM_ERROR;
		rpc->fault(ctx, 500, "Internal memory error");
		return;
	}

	while(rpc->scan(ctx, "*d", &weight) > 0) {
		if(count >= nr) {
			pkg_free(weights);
			rpc->fault(ctx, 400, "%s count does not match destination count",
					relative ? "Relative weight" : "Weight");
			return;
		}
		if(weight < 0 || weight > 100) {
			pkg_free(weights);
			rpc->fault(ctx, 400, "%s must be between 0 and 100",
					relative ? "Relative weight" : "Weight");
			return;
		}
		weights[count++] = weight;
	}
	if(count != nr) {
		pkg_free(weights);
		rpc->fault(ctx, 400, "%s count does not match destination count",
				relative ? "Relative weight" : "Weight");
		return;
	}

	ret = relative ? ds_rweight_set(group, weights, count)
				   : ds_weight_set(group, weights, count);
	pkg_free(weights);
	if(ret == -1) {
		rpc->fault(ctx, 404, "Destination Group Not Found");
		return;
	}
	if(ret == -2) {
		rpc->fault(ctx, 409, "Destination count changed while updating %s",
				relative ? "relative weights" : "weights");
		return;
	}
	if(ret == -3) {
		rpc->fault(ctx, 400, "Invalid %s",
				relative ? "Relative Weight" : "Weight");
		return;
	}

	if(rpc->add(ctx, "{", &th) < 0
			|| rpc->struct_add(th, "dd", "GROUP", group, "DESTINATIONS", count)
					   < 0) {
		rpc->fault(ctx, 500, "Internal error reply structure");
	}
}

/* RPC command to replace all destination weights in a group. */
static void dispatcher_rpc_weight_gset(rpc_t *rpc, void *ctx)
{
	dispatcher_rpc_weights_set(rpc, ctx, 0);
}

/* RPC command to replace all destination relative weights in a group. */
static void dispatcher_rpc_rweight_gset(rpc_t *rpc, void *ctx)
{
	dispatcher_rpc_weights_set(rpc, ctx, 1);
}

static const char *dispatcher_rpc_hash_doc[2] = {
		"Compute the hash if the values", 0};


/*
 * RPC command to compute the hash of the values
 */
static void dispatcher_rpc_hash(rpc_t *rpc, void *ctx)
{
	int n = 0;
	unsigned int hashid = 0;
	int nslots = 0;
	str val1 = STR_NULL;
	str val2 = STR_NULL;
	void *th;

	n = rpc->scan(ctx, "dS*S", &nslots, &val1, &val2);
	if(n < 2) {
		rpc->fault(ctx, 500, "Invalid Parameters");
		return;
	}
	if(n == 2) {
		val2.s = NULL;
		val2.s = 0;
	}

	hashid = ds_get_hash(&val1, &val2);

	/* add entry node */
	if(rpc->add(ctx, "{", &th) < 0) {
		rpc->fault(ctx, 500, "Internal error root reply");
		return;
	}
	if(rpc->struct_add(th, "uu", "hashid", hashid, "slot",
			   (nslots > 0) ? (hashid % nslots) : 0)
			< 0) {
		rpc->fault(ctx, 500, "Internal error reply structure");
		return;
	}

	return;
}

static const char *dispatcher_rpc_oclist_doc[2] = {
		"List overload control details for a group", 0};

/*
 * RPC command to set the state of a destination address
 */
static void dispatcher_rpc_oclist(rpc_t *rpc, void *ctx)
{
	int group = 0;
	int i = 0;
	ds_set_t *node = NULL;
	void *th = NULL;
	ds_list_t *list;

	if(rpc->scan(ctx, "d", &group) != 1) {
		rpc->fault(ctx, 500, "Invalid Parameters");
		return;
	}

	/* get the index of the set */
	list = ds_get_list();
	node = ds_list_lookup(list, group);
	if(node == NULL) {
		ds_put_list(list);
		LM_ERR("destination set [%d] not found\n", group);
		rpc->fault(ctx, 404, "Destination Group Not Found");
		return;
	}

	for(i = 0; i < node->nr; i++) {
		/* add entry node */
		if(rpc->add(ctx, "{", &th) < 0) {
			ds_put_list(list);
			rpc->fault(ctx, 500, "Internal error root reply");
			return;
		}
		if(rpc->struct_add(th, "dSdduuujjuu", "group", group, "uri",
				   &node->dlist[i].uri, "flags", node->dlist[i].flags,
				   "priority", node->dlist[i].priority, "ocrate",
				   node->dlist[i].ocdata.ocrate, "ocidx",
				   node->dlist[i].ocdata.ocidx, "ocseq",
				   node->dlist[i].ocdata.ocseq, "octime_sec",
				   (unsigned long)node->dlist[i].ocdata.octime.tv_sec,
				   "octime_usec",
				   (unsigned long)node->dlist[i].ocdata.octime.tv_usec, "ocmin",
				   node->dlist[i].ocdata.ocmin, "ocmax",
				   node->dlist[i].ocdata.ocmax)
				< 0) {
			ds_put_list(list);
			rpc->fault(ctx, 500, "Internal error main structure");
			return;
		}
	}
	ds_put_list(list);
}

/* clang-format off */
rpc_export_t dispatcher_rpc_cmds[] = {
	{"dispatcher.reload", dispatcher_rpc_reload,
		dispatcher_rpc_reload_doc, 0},
	{"dispatcher.list",   dispatcher_rpc_list,
		dispatcher_rpc_list_doc,   0},
	{"dispatcher.show", dispatcher_rpc_show,
		dispatcher_rpc_show_doc, 0},
	{"dispatcher.load_list", dispatcher_rpc_load_list,
		dispatcher_rpc_load_list_doc, RPC_RET_ARRAY},
	{"dispatcher.load_add", dispatcher_rpc_load_add,
		dispatcher_rpc_load_add_doc, 0},
	{"dispatcher.load_set", dispatcher_rpc_load_set,
		dispatcher_rpc_load_set_doc, 0},
	{"dispatcher.load_rm", dispatcher_rpc_load_rm,
		dispatcher_rpc_load_rm_doc, 0},
	{"dispatcher.set_state",   dispatcher_rpc_set_state,
		dispatcher_rpc_set_state_doc,   0},
	{"dispatcher.set_duid_state",   dispatcher_rpc_set_duid_state,
		dispatcher_rpc_set_duid_state_doc,   0},
	{"dispatcher.ping_active",   dispatcher_rpc_ping_active,
		dispatcher_rpc_ping_active_doc, 0},
	{"dispatcher.add",   dispatcher_rpc_add,
		dispatcher_rpc_add_doc, 0},
	{"dispatcher.update", dispatcher_rpc_update,
		dispatcher_rpc_update_doc, 0},
	{"dispatcher.pressure_dec", dispatcher_rpc_pressure_dec,
		dispatcher_rpc_pressure_dec_doc, 0},
	{"dispatcher.pressure_inc", dispatcher_rpc_pressure_inc,
		dispatcher_rpc_pressure_inc_doc, 0},
	{"dispatcher.pressure_set", dispatcher_rpc_pressure_set,
		dispatcher_rpc_pressure_set_doc, 0},
	{"dispatcher.weight_gset", dispatcher_rpc_weight_gset,
		dispatcher_rpc_weight_gset_doc, 0},
	{"dispatcher.rweight_gset", dispatcher_rpc_rweight_gset,
		dispatcher_rpc_rweight_gset_doc, 0},
	{"dispatcher.remove",   dispatcher_rpc_remove,
		dispatcher_rpc_remove_doc, 0},
	{"dispatcher.hash",   dispatcher_rpc_hash,
		dispatcher_rpc_hash_doc, 0},
	{"dispatcher.oclist", dispatcher_rpc_oclist,
		dispatcher_rpc_oclist_doc, RPC_RET_ARRAY},
	{0, 0, 0, 0}
};
/* clang-format on */

/**
 * register RPC commands
 */
static int ds_init_rpc(void)
{
	if(rpc_register_array(dispatcher_rpc_cmds) != 0) {
		LM_ERR("failed to register RPC commands\n");
		return -1;
	}
	return 0;
}
