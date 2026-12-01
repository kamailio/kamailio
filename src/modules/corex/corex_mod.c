/**
 * Copyright (C) 2011 Daniel-Constantin Mierla (asipto.com)
 *
 * This file is part of Kamailio, a free SIP server.
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 *
 */

#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>

#include "../../core/sr_module.h"
#include "../../core/dprint.h"
#include "../../core/ut.h"
#include "../../core/socket_info.h"
#include "../../core/resolve.h"
#include "../../core/lvalue.h"
#include "../../core/pvar.h"
#include "../../core/fmsg.h"
#include "../../core/kemi.h"
#include "../../core/str_list.h"
#include "../../core/trim.h"
#include "../../core/events.h"
#include "../../core/onsend.h"
#include "../../core/forward.h"
#include "../../core/dns_cache.h"
#include "../../core/data_lump.h"
#include "../../core/async_task.h"
#include "../../core/parser/parse_uri.h"
#include "../../core/parser/parse_param.h"

#include "corex_lib.h"
#include "corex_rpc.h"
#include "corex_rpc_shm.h"
#include "corex_var.h"
#include "corex_nio.h"

MODULE_VERSION

static int nio_intercept = 0;
static int w_forward_uac(sip_msg_t *msg, char *p1, char *p2);
static int w_forward_uac_branch(sip_msg_t *msg, char *pbindex, char *p2);
static int w_forward_uac_uri(sip_msg_t *msg, char *puri, char *p2);
static int w_forward_uac_uri_branch(sip_msg_t *msg, char *puri, char *pbindex);
static int w_forward_reply(sip_msg_t *msg, char *p1, char *p2);
static int w_append_branch(sip_msg_t *msg, char *su, char *sq);
static int w_send_udp(sip_msg_t *msg, char *su, char *sq);
static int w_send_tcp(sip_msg_t *msg, char *su, char *sq);
static int w_send_data(sip_msg_t *msg, char *suri, char *sdata);
static int w_sendx(sip_msg_t *msg, char *suri, char *ssock, char *sdata);
static int w_msg_iflag_set(sip_msg_t *msg, char *pflag, char *p2);
static int w_msg_iflag_reset(sip_msg_t *msg, char *pflag, char *p2);
static int w_msg_iflag_is_set(sip_msg_t *msg, char *pflag, char *p2);
static int w_file_read(sip_msg_t *msg, char *fn, char *vn);
static int w_file_write(sip_msg_t *msg, char *fn, char *vn);
static int w_isxflagset(struct sip_msg *msg, char *flag, char *s2);
static int w_resetxflag(struct sip_msg *msg, char *flag, char *s2);
static int w_setxflag(struct sip_msg *msg, char *flag, char *s2);
static int w_set_send_socket(sip_msg_t *msg, char *psock, char *p2);
static int w_set_send_socket_name(sip_msg_t *msg, char *psock, char *p2);
static int w_set_send_socket_map(sip_msg_t *msg, char *pmap, char *p2);
static int w_set_recv_socket(sip_msg_t *msg, char *psock, char *p2);
static int w_set_recv_socket_name(sip_msg_t *msg, char *psock, char *p2);
static int w_set_source_address(sip_msg_t *msg, char *paddr, char *p2);
static int w_via_add_srvid(sip_msg_t *msg, char *pflags, char *p2);
static int w_via_add_xavp_params(sip_msg_t *msg, char *pflags, char *p2);
static int w_via_use_xavp_fields(sip_msg_t *msg, char *pflags, char *p2);
static int w_via_reply_add_xavp_params(sip_msg_t *msg, char *pflags, char *p2);
static int w_is_faked_msg(sip_msg_t *msg, char *p1, char *p2);
static int w_is_socket_name(sip_msg_t *msg, char *psockname, char *p2);

static int w_msg_vbflag_set(sip_msg_t *msg, char *pflag, char *p2);
static int w_msg_vbflag_reset(sip_msg_t *msg, char *pflag, char *p2);
static int w_msg_vbflag_is_set(sip_msg_t *msg, char *pflag, char *p2);
static int w_msg_vbflag_parse(sip_msg_t *msg, char *p1, char *p2);

static int w_add_tcp_alias(sip_msg_t *msg, char *pport, char *s2);

static int fixup_file_op(void **param, int param_no);
static int fixup_free_file_op(void **param, int param_no);

static sr_kemi_xval_t _sr_kemi_corex_xval = {0};
static str corex_evcb_reply_out = STR_NULL;
static int corex_evrt_reply_out_no = -1;

int corex_alias_subdomains_param(modparam_t type, void *val);
int corex_dns_cache_param(modparam_t type, void *val);
int corex_dns_file_param(modparam_t type, void *val);
int corex_dns_file_load(void);

static int mod_init(void);
static int child_init(int);
static void mod_destroy(void);

static str_list_t *corex_dns_cache_list = NULL;
static str_list_t *corex_dns_file_list = NULL;

static int corex_dns_cache_param_add(str *pval);

static int corex_sip_reply_out(sr_event_param_t *evp);

static int pv_get_atkv(sip_msg_t *msg, pv_param_t *param, pv_value_t *res);
static int pv_parse_atkv_name(pv_spec_t *sp, str *in);

/* clang-format off */
static pv_export_t mod_pvs[] = {
	{{"cfg", (sizeof("cfg") - 1)}, PVT_OTHER, pv_get_cfg, 0,
		pv_parse_cfg_name, 0, 0, 0},
	{{"lsock", (sizeof("lsock") - 1)}, PVT_OTHER, pv_get_lsock, 0,
		pv_parse_lsock_name, 0, 0, 0},
	{{"atkv", (sizeof("atkv") - 1)}, PVT_OTHER, pv_get_atkv, 0,
		pv_parse_atkv_name, 0, 0, 0},
	{{0, 0}, 0, 0, 0, 0, 0, 0, 0}
};

/* Exported functions */
static tr_export_t mod_trans[] = {
	{{"sock", sizeof("sock") - 1}, tr_sock_parse},
	{{0, 0}, 0}
};

static cmd_export_t cmds[] = {
	{"forward_uac", (cmd_function)w_forward_uac, 0,
		0, 0, REQUEST_ROUTE},
	{"forward_uac", (cmd_function)w_forward_uac_branch, 1,
		fixup_igp_null, fixup_free_igp_null, REQUEST_ROUTE},
	{"forward_uac_uri", (cmd_function)w_forward_uac_uri, 1,
		fixup_spve_null, fixup_free_spve_null, REQUEST_ROUTE},
	{"forward_uac_uri", (cmd_function)w_forward_uac_uri_branch, 2,
		fixup_spve_igp, fixup_free_spve_igp, REQUEST_ROUTE},
	{"forward_reply", (cmd_function)w_forward_reply, 0,
		0, 0, CORE_ONREPLY_ROUTE},
	{"append_branch", (cmd_function)w_append_branch, 0,
		0, 0, REQUEST_ROUTE | FAILURE_ROUTE},
	{"append_branch", (cmd_function)w_append_branch, 1,
		fixup_spve_null, fixup_free_spve_null, REQUEST_ROUTE | FAILURE_ROUTE},
	{"append_branch", (cmd_function)w_append_branch, 2,
		fixup_spve_spve, fixup_free_spve_spve, REQUEST_ROUTE | FAILURE_ROUTE},
	{"send_udp", (cmd_function)w_send_udp, 0,
		0, 0, REQUEST_ROUTE | FAILURE_ROUTE},
	{"send_udp", (cmd_function)w_send_udp, 1,
		fixup_spve_null, fixup_free_spve_null, REQUEST_ROUTE | FAILURE_ROUTE},
	{"send_tcp", (cmd_function)w_send_tcp, 0,
		0, 0, REQUEST_ROUTE | FAILURE_ROUTE},
	{"send_tcp", (cmd_function)w_send_tcp, 1,
		fixup_spve_null, fixup_free_spve_null, REQUEST_ROUTE | FAILURE_ROUTE},
	{"send_data", (cmd_function)w_send_data, 2,
		fixup_spve_spve, fixup_free_spve_spve, ANY_ROUTE},
	{"sendx", (cmd_function)w_sendx, 3,
		fixup_spve_all, fixup_free_spve_all, ANY_ROUTE},
	{"is_incoming", (cmd_function)nio_check_incoming, 0, 0, 0, ANY_ROUTE},
	{"msg_iflag_set", (cmd_function)w_msg_iflag_set, 1,
		fixup_spve_null, fixup_free_spve_null, ANY_ROUTE},
	{"msg_iflag_reset", (cmd_function)w_msg_iflag_reset, 1,
		fixup_spve_null, fixup_free_spve_null, ANY_ROUTE},
	{"msg_iflag_is_set", (cmd_function)w_msg_iflag_is_set, 1,
		fixup_spve_null, fixup_free_spve_null, ANY_ROUTE},
	{"file_read", (cmd_function)w_file_read, 2,
		fixup_file_op, fixup_free_file_op, ANY_ROUTE},
	{"file_write", (cmd_function)w_file_write, 2,
		fixup_spve_spve, fixup_free_spve_spve, ANY_ROUTE},
	{"setxflag", (cmd_function)w_setxflag, 1,
		fixup_igp_null, fixup_free_igp_null, ANY_ROUTE},
	{"resetxflag", (cmd_function)w_resetxflag, 1,
		fixup_igp_null, fixup_free_igp_null, ANY_ROUTE},
	{"isxflagset", (cmd_function)w_isxflagset, 1,
		fixup_igp_null, fixup_free_igp_null, ANY_ROUTE},
	{"set_send_socket", (cmd_function)w_set_send_socket, 1,
		fixup_spve_null, fixup_free_spve_null, ANY_ROUTE},
	{"set_send_socket_name", (cmd_function)w_set_send_socket_name, 1,
		fixup_spve_null, fixup_free_spve_null, ANY_ROUTE},
	{"set_send_socket_map", (cmd_function)w_set_send_socket_map, 1,
		fixup_spve_null, fixup_free_spve_null, ANY_ROUTE},
	{"set_recv_socket", (cmd_function)w_set_recv_socket, 1,
		fixup_spve_null, fixup_free_spve_null, ANY_ROUTE},
	{"set_recv_socket_name", (cmd_function)w_set_recv_socket_name, 1,
		fixup_spve_null, fixup_free_spve_null, ANY_ROUTE},
	{"set_source_address", (cmd_function)w_set_source_address, 1,
		fixup_spve_null, fixup_free_spve_null, ANY_ROUTE},
	{"via_add_srvid", (cmd_function)w_via_add_srvid, 1,
		fixup_igp_null, fixup_free_igp_null, ANY_ROUTE},
	{"via_add_xavp_params", (cmd_function)w_via_add_xavp_params, 1,
		fixup_igp_null, fixup_free_igp_null, ANY_ROUTE},
	{"via_use_xavp_fields", (cmd_function)w_via_use_xavp_fields, 1,
		fixup_igp_null, fixup_free_igp_null, ANY_ROUTE},
	{"via_reply_add_xavp_params", (cmd_function)w_via_reply_add_xavp_params, 1,
		fixup_igp_null, fixup_free_igp_null, ANY_ROUTE},
	{"is_faked_msg", (cmd_function)w_is_faked_msg, 0, 0, 0, ANY_ROUTE},
	{"is_socket_name", (cmd_function)w_is_socket_name, 1,
		fixup_spve_null, fixup_free_spve_null, ANY_ROUTE},
	{"msg_vbflag_set", (cmd_function)w_msg_vbflag_set, 1,
		fixup_igp_null, fixup_free_igp_null, ANY_ROUTE},
	{"msg_vbflag_reset", (cmd_function)w_msg_vbflag_reset, 1,
		fixup_igp_null, fixup_free_igp_null, ANY_ROUTE},
	{"msg_vbflag_is_set", (cmd_function)w_msg_vbflag_is_set, 1,
		fixup_igp_null, fixup_free_igp_null, ANY_ROUTE},
	{"msg_vbflag_parse", (cmd_function)w_msg_vbflag_parse, 1,
		0, 0, ANY_ROUTE},
	{"add_tcp_alias", (cmd_function)w_add_tcp_alias, 1,
		fixup_igp_null, fixup_free_igp_null, ANY_ROUTE},
	{0, 0, 0, 0, 0, 0}
};

static param_export_t params[] = {
	{"alias_subdomains", PARAM_STRING | PARAM_USE_FUNC,
				(void *)corex_alias_subdomains_param},
	{"dns_cache", PARAM_STR | PARAM_USE_FUNC,
				(void *)corex_dns_cache_param},
	{"dns_file", PARAM_STR | PARAM_USE_FUNC,
				(void *)corex_dns_file_param},
	{"nio_intercept", PARAM_INT, &nio_intercept},
	{"nio_min_msg_len", PARAM_INT, &nio_min_msg_len},
	{"nio_msg_avp", PARAM_STR, &nio_msg_avp_param},
	{"evcb_reply_out", PARAM_STR, &corex_evcb_reply_out},

	{0, 0, 0}
};

struct module_exports exports = {
	"corex",		 /* module name */
	DEFAULT_DLFLAGS, /* dlopen flags */
	cmds,			 /* cmd (cfg function) exports */
	params,			 /* param exports */
	0,				 /* RPC method exports */
	mod_pvs,		 /* pseudo-variables exports */
	0,				 /* response handling function */
	mod_init,		 /* module init function */
	child_init,		 /* per-child init function */
	mod_destroy		 /* module destroy function */
};
/* clang-format on */

/**
 * init module function
 */
static int mod_init(void)
{
	str_list_t *sit;

	if(corex_init_rpc() < 0) {
		LM_ERR("failed to register RPC commands\n");
		return -1;
	}

	if(corex_init_rpc_shm() < 0) {
		LM_ERR("failed to register RPC shm commands\n");
		return -1;
	}

	if(corex_register_check_self() < 0) {
		LM_ERR("failed to register check self callback\n");
		return -1;
	}

	for(sit = corex_dns_cache_list; sit != NULL; sit = sit->next) {
		if(corex_dns_cache_param_add(&sit->s) < 0) {
			LM_ERR("failed to add record: %.*s\n", sit->s.len, sit->s.s);
			return -1;
		}
	}
	if(corex_dns_file_load() < 0) {
		return -1;
	}

	if((nio_intercept > 0) && (nio_intercept_init() < 0)) {
		LM_ERR("failed to register network io intercept callback\n");
		return -1;
	}

	corex_evrt_reply_out_no = route_lookup(&event_rt, "corex:reply-out");

	if(corex_evrt_reply_out_no >= 0 || corex_evcb_reply_out.len > 0) {
		sr_event_register_cb(SREV_SIP_REPLY_OUT, corex_sip_reply_out, 0);
	}
	return 0;
}

/**
 * @brief Initialize async module children
 */
static int child_init(int rank)
{
	if(rank != PROC_MAIN)
		return 0;

	return 0;
}

/**
 * destroy module function
 */
static void mod_destroy(void)
{
}

/**
 * forward request like initial uac sender, with only one via
 */
static int ki_forward_uac(sip_msg_t *msg)
{
	int ret;

	ret = forward_uac_uri(msg, NULL, 0);
	if(ret >= 0) {
		return 1;
	}
	return -1;
}

/**
 * forward request like initial uac sender, with only one via with branch index
 */
static int ki_forward_uac_branch(sip_msg_t *msg, int bindex)
{
	int ret;

	ret = forward_uac_uri(msg, NULL, bindex);
	if(ret >= 0) {
		return 1;
	}
	return -1;
}

/**
 * forward request like initial uac sender, with only one via
 */
static int ki_forward_uac_uri(sip_msg_t *msg, str *vuri)
{
	int ret;

	ret = forward_uac_uri(msg, vuri, 0);
	if(ret >= 0) {
		return 1;
	}
	return -1;
}

/**
 * forward request like initial uac sender, with only one via with branch index
 */
static int ki_forward_uac_uri_branch(sip_msg_t *msg, str *vuri, int bindex)
{
	int ret;

	ret = forward_uac_uri(msg, vuri, bindex);
	if(ret >= 0) {
		return 1;
	}
	return -1;
}

/**
 * forward request like initial uac sender, with only one via
 */
static int w_forward_uac(sip_msg_t *msg, char *p1, char *p2)
{
	int ret;

	ret = forward_uac_uri(msg, NULL, 0);
	if(ret >= 0) {
		return 1;
	}
	return -1;
}

/**
 * forward request like initial uac sender, with only one via and branch index
 */
static int w_forward_uac_branch(sip_msg_t *msg, char *pbindex, char *p2)
{
	int ret;
	int vbindex = 0;

	if(fixup_get_ivalue(msg, (gparam_t *)pbindex, &vbindex)) {
		LM_ERR("cannot get the branch index parameter\n");
		return -1;
	}

	ret = forward_uac_uri(msg, NULL, vbindex);
	if(ret >= 0) {
		return 1;
	}
	return -1;
}

/**
 * forward request to uri like initial uac sender, with only one via
 */
static int w_forward_uac_uri(sip_msg_t *msg, char *puri, char *p2)
{
	int ret;
	str vuri = STR_NULL;

	if(fixup_get_svalue(msg, (gparam_t *)puri, &vuri)) {
		LM_ERR("cannot get the destination parameter\n");
		return -1;
	}

	ret = forward_uac_uri(msg, &vuri, 0);
	if(ret >= 0) {
		return 1;
	}
	return -1;
}

/**
 * forward request to uri like initial uac sender, with only one via and branch
 * index
 */
static int w_forward_uac_uri_branch(sip_msg_t *msg, char *puri, char *pbindex)
{
	int ret;
	int vbindex = 0;
	str vuri = STR_NULL;

	if(fixup_get_svalue(msg, (gparam_t *)puri, &vuri)) {
		LM_ERR("cannot get the destination parameter\n");
		return -1;
	}
	if(fixup_get_ivalue(msg, (gparam_t *)pbindex, &vbindex)) {
		LM_ERR("cannot get the branch index parameter\n");
		return -1;
	}

	ret = forward_uac_uri(msg, &vuri, vbindex);
	if(ret >= 0) {
		return 1;
	}
	return -1;
}

/**
 * forward reply based on via
 */
static int w_forward_reply(sip_msg_t *msg, char *p1, char *p2)
{
	forward_reply(msg);
	return 1;
}

/**
 * config wrapper for append branch
 */
static int w_append_branch(sip_msg_t *msg, char *su, char *sq)
{
	if(w_corex_append_branch(msg, (gparam_t *)su, (gparam_t *)sq) < 0)
		return -1;
	return 1;
}

/**
 * config wrapper for send_udp()
 */
static int w_send_udp(sip_msg_t *msg, char *su, char *sq)
{
	if(corex_send(msg, (gparam_t *)su, PROTO_UDP) < 0)
		return -1;
	return 1;
}

/**
 * config wrapper for send_tcp()
 */
static int w_send_tcp(sip_msg_t *msg, char *su, char *sq)
{
	if(corex_send(msg, (gparam_t *)su, PROTO_TCP) < 0)
		return -1;
	return 1;
}

static int w_send_data(sip_msg_t *msg, char *suri, char *sdata)
{
	str uri;
	str data;

	if(fixup_get_svalue(msg, (gparam_t *)suri, &uri)) {
		LM_ERR("cannot get the destination parameter\n");
		return -1;
	}
	if(fixup_get_svalue(msg, (gparam_t *)sdata, &data)) {
		LM_ERR("cannot get the destination parameter\n");
		return -1;
	}
	if(corex_send_data(&uri, NULL, &data) < 0)
		return -1;
	return 1;
}

static int ki_send_data(sip_msg_t *msg, str *uri, str *data)
{
	if(corex_send_data(uri, NULL, data) < 0)
		return -1;
	return 1;
}

static int w_sendx(sip_msg_t *msg, char *suri, char *ssock, char *sdata)
{
	str uri;
	str sock;
	str data;

	if(fixup_get_svalue(msg, (gparam_t *)suri, &uri)) {
		LM_ERR("cannot get the destination parameter\n");
		return -1;
	}
	if(fixup_get_svalue(msg, (gparam_t *)ssock, &sock)) {
		LM_ERR("cannot get the socket parameter\n");
		return -1;
	}
	if(fixup_get_svalue(msg, (gparam_t *)sdata, &data)) {
		LM_ERR("cannot get the destination parameter\n");
		return -1;
	}
	if(corex_send_data(&uri, &sock, &data) < 0)
		return -1;
	return 1;
}

static int ki_sendx(sip_msg_t *msg, str *uri, str *sock, str *data)
{
	if(corex_send_data(uri, sock, data) < 0)
		return -1;
	return 1;
}

int corex_alias_subdomains_param(modparam_t type, void *val)
{
	if(val == NULL)
		goto error;

	return corex_add_alias_subdomains((char *)val);
error:
	return -1;
}

int corex_dns_cache_param(modparam_t type, void *val)
{
	str_list_t *sit;

	if(val == NULL || ((str *)val)->s == NULL || ((str *)val)->len == 0) {
		LM_ERR("invalid parameter\n");
		return -1;
	}

	sit = (str_list_t *)pkg_mallocxz(sizeof(str_list_t));
	if(sit == NULL) {
		PKG_MEM_ERROR;
		return -1;
	}
	sit->s = *((str *)val);
	if(corex_dns_cache_list != NULL) {
		sit->next = corex_dns_cache_list;
	}
	corex_dns_cache_list = sit;

	return 0;
}

int corex_dns_file_param(modparam_t type, void *val)
{
	str_list_t *sit;

	if(val == NULL || ((str *)val)->s == NULL || ((str *)val)->len == 0) {
		LM_ERR("invalid parameter\n");
		return -1;
	}

	sit = (str_list_t *)pkg_mallocxz(sizeof(str_list_t));
	if(sit == NULL) {
		PKG_MEM_ERROR;
		return -1;
	}
	sit->s = *((str *)val);
	if(corex_dns_file_list != NULL) {
		sit->next = corex_dns_file_list;
	}
	corex_dns_file_list = sit;

	return 0;
}

int corex_dns_file_load(void)
{
	str_list_t *sit;
	str sline;
	char lbuf[512];
	FILE *FP;

	for(sit = corex_dns_file_list; sit != NULL; sit = sit->next) {
		FP = fopen(sit->s.s, "r");
		if(FP == NULL) {
			LM_ERR("failed to open file '%.*s'\n", sit->s.len, sit->s.s);
			return -1;
		}
		while(fgets(lbuf, 512, FP)) {
			sline.s = lbuf;
			sline.len = strlen(sline.s);
			trim(&sline);
			if(sline.len <= 0) {
				/* empty line */
				continue;
			}
			if(sline.s[0] == '#') {
				/* comment */
				continue;
			}
			if(corex_dns_cache_param_add(&sline) < 0) {
				LM_ERR("failed to add record: '%.*s' (%.*s)\n", sline.len,
						sline.s, sit->s.len, sit->s.s);
				fclose(FP);
				return -1;
			}
		}
		fclose(FP);
	}

	return 0;
}

static int corex_dns_cache_param_add(str *pval)
{
	str sval;
	param_t *params_list = NULL;
	param_hooks_t phooks;
	param_t *pit = NULL;
	str dns_name = STR_NULL;
	str dns_addr = STR_NULL;
	unsigned short dns_type = 0;
	int dns_ttl = 0;
	int dns_flags = 0;
	int dns_priority = 0;
	int dns_weight = 0;
	int dns_port = 0;


	if(pval == NULL) {
		LM_ERR("invalid parameter\n");
		goto error;
	}
	sval = *pval;
	if(sval.s == NULL || sval.len <= 0) {
		LM_ERR("invalid parameter value\n");
		goto error;
	}

	if(sval.s[sval.len - 1] == ';') {
		sval.len--;
	}
	if(parse_params(&sval, CLASS_ANY, &phooks, &params_list) < 0) {
		return -1;
	}

	for(pit = params_list; pit; pit = pit->next) {
		if(pit->name.len == 4 && strncasecmp(pit->name.s, "name", 4) == 0) {
			dns_name = pit->body;
		} else if(pit->name.len == 4
				  && strncasecmp(pit->name.s, "addr", 4) == 0) {
			dns_addr = pit->body;
		} else if(pit->name.len == 4
				  && strncasecmp(pit->name.s, "type", 4) == 0) {
			if((pit->body.len == 1)
					&& ((pit->body.s[0] == 'a') || (pit->body.s[0] == 'A'))) {
				dns_type = T_A;
			} else if((pit->body.len == 4)
					  && strncasecmp(pit->body.s, "aaaa", 4) == 0) {
				dns_type = T_AAAA;
			} else if((pit->body.len == 3)
					  && strncasecmp(pit->body.s, "srv", 3) == 0) {
				dns_type = T_SRV;
			}
		} else if(pit->name.len == 3
				  && strncasecmp(pit->name.s, "ttl", 3) == 0) {
			if(dns_ttl == 0) {
				if(str2sint(&pit->body, &dns_ttl) < 0) {
					LM_ERR("invalid ttl: %.*s\n", pit->body.len, pit->body.s);
					return -1;
				}
			}
		} else if(pit->name.len == 5
				  && strncasecmp(pit->name.s, "flags", 5) == 0) {
			if(dns_flags == 0) {
				if(str2sint(&pit->body, &dns_flags) < 0) {
					LM_ERR("invalid flags: %.*s\n", pit->body.len, pit->body.s);
					return -1;
				}
			}
		} else if(pit->name.len == 8
				  && strncasecmp(pit->name.s, "priority", 8) == 0) {
			if(dns_priority == 0) {
				if(str2sint(&pit->body, &dns_priority) < 0) {
					LM_ERR("invalid priority: %.*s\n", pit->body.len,
							pit->body.s);
					return -1;
				}
			}
		} else if(pit->name.len == 6
				  && strncasecmp(pit->name.s, "weight", 6) == 0) {
			if(dns_weight == 0) {
				if(str2sint(&pit->body, &dns_weight) < 0) {
					LM_ERR("invalid weight: %.*s\n", pit->body.len,
							pit->body.s);
					return -1;
				}
			}
		} else if(pit->name.len == 4
				  && strncasecmp(pit->name.s, "port", 4) == 0) {
			if(dns_port == 0) {
				if(str2sint(&pit->body, &dns_port) < 0) {
					LM_ERR("invalid port: %.*s\n", pit->body.len, pit->body.s);
					return -1;
				}
			}
		}
	}

	if(dns_cache_add_record(dns_type, &dns_name, dns_ttl, &dns_addr,
			   dns_priority, /* priority */
			   dns_weight,	 /* weight */
			   dns_port,	 /* port */
			   dns_flags)
			== 0) {
		return 0;
	}

error:
	return -1;
}


typedef struct _msg_iflag_name
{
	str name;
	msg_flags_t value;
} msg_iflag_name_t;

/* clang-format off */
static msg_iflag_name_t _msg_iflag_list[] = {
	{str_init("USE_UAC_FROM"), FL_USE_UAC_FROM},
	{str_init("USE_UAC_TO"), FL_USE_UAC_TO},
	{str_init("UAC_AUTH"), FL_UAC_AUTH},
	{str_init("MSG_APPLY_CHANGES"), FL_MSG_APPLY_CHANGES},
	{{0, 0}, 0}
};
/* clang-format on */


/**
 *
 */
static msg_flags_t msg_lookup_flag(str *fname)
{
	int i;

	for(i = 0; _msg_iflag_list[i].name.len > 0; i++) {
		if(fname->len == _msg_iflag_list[i].name.len
				&& strncasecmp(_msg_iflag_list[i].name.s, fname->s, fname->len)
						   == 0) {
			return _msg_iflag_list[i].value;
		}
	}
	if(fname->len < 1 || fname->len > 2) {
		return 0;
	}
	if(!(fname->s[0] >= '0' && fname->s[0] <= '9')) {
		return 0;
	}
	if(fname->len == 1) {
		return 1ULL << (fname->s[0] - '0');
	}
	if(!(fname->s[1] >= '0' && fname->s[1] <= '9')) {
		return 0;
	}
	if((10 * (fname->s[0] - '0') - (fname->s[1] - '0')) > 63) {
		return 0;
	}
	return 1ULL << (10 * (fname->s[0] - '0') - (fname->s[1] - '0'));
}

/**
 *
 */
static int w_msg_iflag_set(sip_msg_t *msg, char *pflag, char *p2)
{
	msg_flags_t fv;
	str fname;
	if(fixup_get_svalue(msg, (gparam_t *)pflag, &fname)) {
		LM_ERR("cannot get the msg flag name parameter\n");
		return -1;
	}
	fv = msg_lookup_flag(&fname);
	if(fv == 0) {
		LM_ERR("unsupported flag name [%.*s]\n", fname.len, fname.s);
		return -1;
	}
	msg->msg_flags |= fv;
	return 1;
}

/**
 *
 */
static int w_msg_iflag_reset(sip_msg_t *msg, char *pflag, char *p2)
{
	msg_flags_t fv;
	str fname;
	if(fixup_get_svalue(msg, (gparam_t *)pflag, &fname)) {
		LM_ERR("cannot get the msg flag name parameter\n");
		return -1;
	}
	fv = msg_lookup_flag(&fname);
	if(fv == 0) {
		LM_ERR("unsupported flag name [%.*s]\n", fname.len, fname.s);
		return -1;
	}
	msg->msg_flags &= ~fv;
	return 1;
}

/**
 *
 */
static int w_msg_iflag_is_set(sip_msg_t *msg, char *pflag, char *p2)
{
	msg_flags_t fv;
	str fname;
	if(fixup_get_svalue(msg, (gparam_t *)pflag, &fname)) {
		LM_ERR("cannot get the msg flag name parameter\n");
		return -1;
	}
	fv = msg_lookup_flag(&fname);
	if(fv == 0) {
		LM_ERR("unsupported flag name [%.*s]\n", fname.len, fname.s);
		return -1;
	}
	if(msg->msg_flags & fv)
		return 1;
	return -2;
}

/**
 *
 */
static int ki_msg_vbflag_is_set(sip_msg_t *msg, int fval)
{
	if((flag_t)fval > MAX_FLAG)
		return -1;
	if(msg->vbflags & (fval << 1)) {
		return 1;
	}
	return -1;
}

/**
 *
 */
static int w_msg_vbflag_is_set(sip_msg_t *msg, char *flag, char *s2)
{
	int fval = 0;
	if(fixup_get_ivalue(msg, (gparam_t *)flag, &fval) != 0) {
		LM_ERR("no flag value\n");
		return -1;
	}
	return ki_msg_vbflag_is_set(msg, fval);
}

/**
 *
 */
static int ki_msg_vbflag_reset(sip_msg_t *msg, int fval)
{
	if((flag_t)fval > MAX_FLAG)
		return -1;
	msg->vbflags &= ~(1 << fval);
	return 1;
}

/**
 *
 */
static int w_msg_vbflag_reset(sip_msg_t *msg, char *flag, char *s2)
{
	int fval = 0;
	if(fixup_get_ivalue(msg, (gparam_t *)flag, &fval) != 0) {
		LM_ERR("no flag value\n");
		return -1;
	}
	return ki_msg_vbflag_reset(msg, fval);
}

/**
 *
 */
static int ki_msg_vbflag_set(sip_msg_t *msg, int fval)
{
	if((flag_t)fval > MAX_FLAG)
		return -1;
	msg->vbflags |= (1 << fval);
	return 1;
}

/**
 *
 */
static int w_msg_vbflag_set(sip_msg_t *msg, char *flag, char *s2)
{
	int fval = 0;
	if(fixup_get_ivalue(msg, (gparam_t *)flag, &fval) != 0) {
		LM_ERR("no flag value\n");
		return -1;
	}
	return ki_msg_vbflag_set(msg, fval);
}

extern str _ksr_via_body_flags;

/**
 *
 */
static int ki_msg_vbflag_parse(sip_msg_t *msg)
{
	via_param_t *vp;

	if(parse_headers(msg, HDR_EOH_F, HDR_VIA_T) < 0) {
		LM_DBG("failed to parse sip headers\n");
		return -1;
	}
	if(msg->via1 == NULL) {
		LM_DBG("no via headers\n");
		return -1;
	}
	for(vp = msg->via1->param_lst; vp != NULL; vp = vp->next) {
		if(vp->name.len == _ksr_via_body_flags.len
				&& strncasecmp(vp->name.s, _ksr_via_body_flags.s,
						   _ksr_via_body_flags.len)
						   == 0) {
			if(vp->value.len > 0) {
				hexstr2int(vp->value.s, vp->value.len, &msg->vbflags);
				return 1;
			}
		}
	}
	return -1;
}

/**
 *
 */
static int w_msg_vbflag_parse(sip_msg_t *msg, char *p1, char *p2)
{
	return ki_msg_vbflag_parse(msg);
}

/**
 *
 */
static int ki_add_tcp_alias(sip_msg_t *msg, int port)
{
	if(!(msg->rcv.proto == PROTO_TCP || msg->rcv.proto == PROTO_TLS
			   || msg->rcv.proto == PROTO_WS || msg->rcv.proto == PROTO_WSS)) {
		return -1;
	}

	if(port <= 0) {
		if(parse_headers(msg, HDR_VIA1_F, 0) < 0) {
			LM_DBG("failed to parse sip headers\n");
			return -1;
		}
		if(msg->via1 == NULL) {
			LM_DBG("no via headers\n");
			return -1;
		}
		port = msg->via1->port;
	}
	if(tcpconn_add_alias(msg->rcv.proto_reserved1, port, msg->rcv.proto) != 0) {
		LM_ERR("adding tcp alias failed\n");
		return -1;
	}

	return 1;
}

/**
 *
 */
static int w_add_tcp_alias(sip_msg_t *msg, char *pport, char *s2)
{
	int pval = 0;
	if(fixup_get_ivalue(msg, (gparam_t *)pport, &pval) != 0) {
		LM_ERR("no port value\n");
		return -1;
	}
	return ki_add_tcp_alias(msg, pval);
}

/**
 *
 */
static int corex_file_read(sip_msg_t *msg, str *fname, str *fdata)
{

	FILE *f;
	long fsize;

	LM_DBG("reading from file: %.*s\n", fname->len, fname->s);

	fdata->s = NULL;
	fdata->len = 0;

	f = fopen(fname->s, "r");
	if(f == NULL) {
		LM_ERR("cannot open file: %.*s\n", fname->len, fname->s);
		return -1;
	}
	fseek(f, 0, SEEK_END);
	fsize = ftell(f);
	if(fsize < 0) {
		LM_ERR("ftell failed on file: %.*s\n", fname->len, fname->s);
		fclose(f);
		return -1;
	}
	fseek(f, 0, SEEK_SET);

	fdata->s = pkg_malloc(fsize + 1);
	if(fdata->s == NULL) {
		LM_ERR("no more pkg memory\n");
		fclose(f);
		return -1;
	}
	if(fread(fdata->s, fsize, 1, f) != fsize) {
		if(ferror(f)) {
			LM_ERR("error reading from file: %.*s\n", fname->len, fname->s);
		}
	}
	fclose(f);

	fdata->s[fsize] = 0;
	fdata->len = (int)fsize;

	return 1;
}

/**
 *
 */
static int w_file_read(sip_msg_t *msg, char *fn, char *vn)
{
	str fname;
	pv_spec_t *vp;
	pv_value_t val;

	fname.len = 0;
	if(fixup_get_svalue(msg, (gparam_p)fn, &fname) != 0 || fname.len <= 0) {
		LM_ERR("cannot get file path\n");
		return -1;
	}
	vp = (pv_spec_t *)vn;

	if(corex_file_read(msg, &fname, &val.rs) < 0) {
		return -1;
	}

	LM_DBG("file content: [[%.*s]]\n", val.rs.len, val.rs.s);
	val.flags = PV_VAL_STR;
	vp->setf(msg, &vp->pvp, (int)EQ_T, &val);
	pkg_free(val.rs.s);

	return 1;
}


static str _corex_file_read_data = STR_NULL;

/**
 *
 */
static sr_kemi_xval_t *ki_file_read(sip_msg_t *msg, str *fname)
{
	memset(&_sr_kemi_corex_xval, 0, sizeof(sr_kemi_xval_t));

	if(_corex_file_read_data.s != NULL) {
		pkg_free(_corex_file_read_data.s);
		_corex_file_read_data.s = NULL;
	}

	if(corex_file_read(msg, fname, &_corex_file_read_data) < 0) {
		sr_kemi_xval_null(&_sr_kemi_corex_xval, SR_KEMI_XVAL_NULL_EMPTY);
		return &_sr_kemi_corex_xval;
	}

	LM_DBG("file content: [[%.*s]]\n", _corex_file_read_data.len,
			_corex_file_read_data.s);

	_sr_kemi_corex_xval.vtype = SR_KEMIP_STR;
	_sr_kemi_corex_xval.v.s = _corex_file_read_data;
	return &_sr_kemi_corex_xval;
}

/**
 *
 */
static int ki_file_write(sip_msg_t *msg, str *fname, str *fdata)
{
	FILE *f;

	LM_DBG("writing to file: %.*s\n", fname->len, fname->s);
	f = fopen(fname->s, "w");
	if(f == NULL) {
		LM_ERR("cannot open file: %.*s\n", fname->len, fname->s);
		return -1;
	}
	fwrite(fdata->s, 1, fdata->len, f);
	fclose(f);

	return 1;
}

/**
 *
 */
static int w_file_write(sip_msg_t *msg, char *fn, char *vn)
{
	str fname;
	str content;

	fname.len = 0;
	if(fixup_get_svalue(msg, (gparam_p)fn, &fname) != 0 || fname.len <= 0) {
		LM_ERR("cannot get file path\n");
		return -1;
	}
	content.len = 0;
	if(fixup_get_svalue(msg, (gparam_p)vn, &content) != 0 || content.len <= 0) {
		LM_ERR("cannot get the content\n");
		return -1;
	}
	return ki_file_write(msg, &fname, &content);
}

/**
 *
 */
static int fixup_file_op(void **param, int param_no)
{
	if(param_no == 1) {
		return fixup_spve_null(param, 1);
	}

	if(param_no == 2) {
		if(fixup_pvar_null(param, 1) != 0) {
			LM_ERR("failed to fixup result pvar\n");
			return -1;
		}
		if(((pv_spec_t *)(*param))->setf == NULL) {
			LM_ERR("result pvar is not writeble\n");
			return -1;
		}
		return 0;
	}

	LM_ERR("invalid parameter number <%d>\n", param_no);
	return -1;
}

/**
 *
 */
static int fixup_free_file_op(void **param, int param_no)
{
	if(param_no == 1) {
		return fixup_free_spve_null(param, 1);
	}

	if(param_no == 2) {
		return fixup_free_pvar_null(param, 1);
	}

	LM_ERR("invalid parameter number <%d>\n", param_no);
	return -1;
}

/**
 *
 */
static int ki_append_branch(sip_msg_t *msg)
{
	if(corex_append_branch(msg, NULL, NULL) < 0)
		return -1;
	return 1;
}

/**
 *
 */
static int ki_append_branch_uri(sip_msg_t *msg, str *uri)
{
	if(corex_append_branch(msg, uri, NULL) < 0)
		return -1;
	return 1;
}

/**
 *
 */
static int ki_append_branch_uri_q(sip_msg_t *msg, str *uri, str *q)
{
	if(corex_append_branch(msg, uri, q) < 0)
		return -1;
	return 1;
}

/**
 *
 */
static int ki_isxflagset(sip_msg_t *msg, int fval)
{
	if((flag_t)fval > KSR_MAX_XFLAG)
		return -1;
	return isxflagset(msg, (flag_t)fval);
}

/**
 *
 */
static int w_isxflagset(sip_msg_t *msg, char *flag, char *s2)
{
	int fval = 0;
	if(fixup_get_ivalue(msg, (gparam_t *)flag, &fval) != 0) {
		LM_ERR("no flag value\n");
		return -1;
	}
	return ki_isxflagset(msg, fval);
}

/**
 *
 */
static int ki_resetxflag(sip_msg_t *msg, int fval)
{
	if((flag_t)fval > KSR_MAX_XFLAG)
		return -1;
	return resetxflag(msg, (flag_t)fval);
}

/**
 *
 */
static int w_resetxflag(sip_msg_t *msg, char *flag, char *s2)
{
	int fval = 0;
	if(fixup_get_ivalue(msg, (gparam_t *)flag, &fval) != 0) {
		LM_ERR("no flag value\n");
		return -1;
	}
	return ki_resetxflag(msg, fval);
}

/**
 *
 */
static int ki_setxflag(sip_msg_t *msg, int fval)
{
	if((flag_t)fval > KSR_MAX_XFLAG)
		return -1;
	return setxflag(msg, (flag_t)fval);
}

/**
 *
 */
static int w_setxflag(sip_msg_t *msg, char *flag, char *s2)
{
	int fval = 0;
	if(fixup_get_ivalue(msg, (gparam_t *)flag, &fval) != 0) {
		LM_ERR("no flag value\n");
		return -1;
	}
	return ki_setxflag(msg, fval);
}

/**
 *
 */
static int ki_set_socket_helper(sip_msg_t *msg, str *ssock, int smode, int sfmt)
{
	socket_info_t *si;
	int port, proto;
	str host;

	if(msg == NULL) {
		LM_ERR("bad parameters\n");
		return -1;
	}

	if(ssock == NULL || ssock->len <= 0) {
		reset_force_socket(msg);
		return 1;
	}

	LM_DBG("trying to set %s-socket to %s [%.*s] (%d)\n",
			(smode == 0) ? "snd" : "rcv", (sfmt == 0) ? "addr" : "name",
			ssock->len, ssock->s, smode);
	if(sfmt == 0) {
		if(parse_phostport(ssock->s, &host.s, &host.len, &port, &proto) < 0) {
			LM_ERR("invalid socket specification [%.*s] (%d)\n", ssock->len,
					ssock->s, smode);
			goto error;
		}
		si = grep_sock_info(&host, (unsigned short)port, (unsigned short)proto);
	} else {
		si = ksr_get_socket_by_name(ssock);
	}
	if(si != NULL) {
		if(smode == 0) {
			/* send socket */
			set_force_socket(msg, si);
		} else {
			/* recv socket */
			msg->rcv.bind_address = si;
			msg->rcv.dst_port = si->port_no;
			msg->rcv.dst_ip = si->address;
			msg->rcv.proto = si->proto;
			msg->rcv.proto_reserved1 = 0;
			msg->rcv.proto_reserved2 = 0;
		}
	} else {
		LM_WARN("no socket found to match [%.*s] (%d)\n", ssock->len, ssock->s,
				smode);
	}
	return 1;
error:
	return -1;
}

/**
 *
 */
static int ki_set_send_socket(sip_msg_t *msg, str *ssock)
{
	return ki_set_socket_helper(msg, ssock, 0, 0);
}

/**
 *
 */
static int w_set_send_socket(sip_msg_t *msg, char *psock, char *p2)
{
	str ssock;
	if(fixup_get_svalue(msg, (gparam_t *)psock, &ssock) != 0
			|| ssock.len <= 0) {
		LM_ERR("cannot get socket address value\n");
		return -1;
	}
	return ki_set_send_socket(msg, &ssock);
}

/**
 *
 */
static int ki_set_send_socket_name(sip_msg_t *msg, str *ssock)
{
	return ki_set_socket_helper(msg, ssock, 0, 1);
}

/**
 *
 */
static int w_set_send_socket_name(sip_msg_t *msg, char *psock, char *p2)
{
	str ssock;
	if(fixup_get_svalue(msg, (gparam_t *)psock, &ssock) != 0
			|| ssock.len <= 0) {
		LM_ERR("cannot get socket address value\n");
		return -1;
	}
	return ki_set_send_socket_name(msg, &ssock);
}

/**
 * Set forced send sockets by transport. The update is atomic: the message is
 * changed only after the complete map has been parsed and validated.
 */
static int ki_set_send_socket_map(sip_msg_t *msg, str *smap)
{
	send_socket_map_t nmap;
	struct socket_info *si;
	param_t *params_list = NULL;
	param_hooks_t phooks;
	param_t *pit;
	str sval;
	int map_proto;
	unsigned int seen;
	int ret;

	if(msg == NULL || smap == NULL) {
		LM_ERR("bad parameters\n");
		return -1;
	}

	memset(&nmap, 0, sizeof(nmap));
	sval = *smap;
	trim(&sval);
	if(sval.len == 0) {
		msg->force_send_socket_map = nmap;
		return 1;
	}
	if(sval.s[sval.len - 1] == ';') {
		sval.len--;
		trim(&sval);
	}
	if(sval.len == 0) {
		msg->force_send_socket_map = nmap;
		return 1;
	}
	if(parse_params(&sval, CLASS_ANY, &phooks, &params_list) < 0) {
		LM_ERR("cannot parse send socket map [%.*s]\n", sval.len, sval.s);
		return -1;
	}

	seen = 0;
	ret = -1;
	for(pit = params_list; pit; pit = pit->next) {
		map_proto = get_valid_proto_id(&pit->name);
		if(seen & (1U << map_proto)) {
			LM_ERR("duplicate transport [%.*s] in send socket map\n",
					pit->name.len, pit->name.s);
			goto done;
		}

		si = ksr_get_socket_by_name(&pit->body);
		if(si == NULL) {
			LM_ERR("no local socket found with name [%.*s]\n", pit->body.len,
					pit->body.s);
			goto done;
		}

		corex_send_socket_map_set(&nmap, map_proto, si);
		seen |= 1U << map_proto;
	}

	msg->force_send_socket_map = nmap;
	ret = 1;

done:
	free_params(params_list);
	return ret;
}

/**
 *
 */
static int w_set_send_socket_map(sip_msg_t *msg, char *pmap, char *p2)
{
	str smap;

	if(fixup_get_svalue(msg, (gparam_t *)pmap, &smap) != 0) {
		LM_ERR("cannot get send socket map value\n");
		return -1;
	}
	return ki_set_send_socket_map(msg, &smap);
}

/**
 *
 */
static int ki_set_recv_socket(sip_msg_t *msg, str *ssock)
{
	return ki_set_socket_helper(msg, ssock, 1, 0);
}

/**
 *
 */
static int w_set_recv_socket(sip_msg_t *msg, char *psock, char *p2)
{
	str ssock;
	if(fixup_get_svalue(msg, (gparam_t *)psock, &ssock) != 0
			|| ssock.len <= 0) {
		LM_ERR("cannot get socket address value\n");
		return -1;
	}
	return ki_set_recv_socket(msg, &ssock);
}

/**
 *
 */
static int ki_set_recv_socket_name(sip_msg_t *msg, str *ssock)
{
	return ki_set_socket_helper(msg, ssock, 1, 1);
}

/**
 *
 */
static int w_set_recv_socket_name(sip_msg_t *msg, char *psock, char *p2)
{
	str ssock;
	if(fixup_get_svalue(msg, (gparam_t *)psock, &ssock) != 0
			|| ssock.len <= 0) {
		LM_ERR("cannot get socket address value\n");
		return -1;
	}
	return ki_set_recv_socket_name(msg, &ssock);
}

/**
 *
 */
static int ki_set_source_address(sip_msg_t *msg, str *saddr)
{
	sr_phostp_t rp;
	union sockaddr_union faddr;
	char cproto;
	int ret;

	if(msg == NULL || saddr == NULL || saddr->len <= 0) {
		LM_ERR("bad parameters\n");
		return -1;
	}

	if(parse_protohostport(saddr, &rp) < 0) {
		LM_ERR("failed to parse the address [%.*s]\n", saddr->len, saddr->s);
		return -1;
	}

	cproto = (char)rp.proto;
	ret = sip_hostport2su(&faddr, &rp.host, (unsigned short)rp.port, &cproto);
	if(ret != 0) {
		LM_ERR("failed to resolve address [%.*s]\n", saddr->len, saddr->s);
		return -1;
	}

	msg->rcv.src_su = faddr;
	su2ip_addr(&msg->rcv.src_ip, &faddr);
	msg->rcv.src_port = rp.port;

	return 1;
}

/**
 *
 */
static int w_set_source_address(sip_msg_t *msg, char *paddr, char *p2)
{
	str saddr;
	if(fixup_get_svalue(msg, (gparam_t *)paddr, &saddr) != 0
			|| saddr.len <= 0) {
		LM_ERR("cannot get source address value\n");
		return -1;
	}
	return ki_set_source_address(msg, &saddr);
}

/**
 *
 */
static int ki_via_add_srvid(sip_msg_t *msg, int fval)
{
	if(msg == NULL)
		return -1;
	if(fval) {
		msg->msg_flags |= FL_ADD_SRVID;
	} else {
		msg->msg_flags &= ~(FL_ADD_SRVID);
	}
	return 1;
}

/**
 *
 */
static int w_via_add_srvid(sip_msg_t *msg, char *pflags, char *s2)
{
	int fval = 0;
	if(fixup_get_ivalue(msg, (gparam_t *)pflags, &fval) != 0) {
		LM_ERR("no flag value\n");
		return -1;
	}
	return ki_via_add_srvid(msg, fval);
}

/**
 *
 */
static int ki_via_add_xavp_params(sip_msg_t *msg, int fval)
{
	if(msg == NULL)
		return -1;
	if(fval) {
		msg->msg_flags |= FL_ADD_XAVP_VIA_PARAMS;
	} else {
		msg->msg_flags &= ~(FL_ADD_XAVP_VIA_PARAMS);
	}
	return 1;
}

/**
 *
 */
static int w_via_add_xavp_params(sip_msg_t *msg, char *pflags, char *s2)
{
	int fval = 0;
	if(fixup_get_ivalue(msg, (gparam_t *)pflags, &fval) != 0) {
		LM_ERR("no flag value\n");
		return -1;
	}
	return ki_via_add_xavp_params(msg, fval);
}

/**
 *
 */
static int ki_via_use_xavp_fields(sip_msg_t *msg, int fval)
{
	if(msg == NULL)
		return -1;
	if(fval) {
		msg->msg_flags |= FL_USE_XAVP_VIA_FIELDS;
	} else {
		msg->msg_flags &= ~(FL_USE_XAVP_VIA_FIELDS);
	}
	return 1;
}

/**
 *
 */
static int w_via_use_xavp_fields(sip_msg_t *msg, char *pflags, char *s2)
{
	int fval = 0;
	if(fixup_get_ivalue(msg, (gparam_t *)pflags, &fval) != 0) {
		LM_ERR("no flag value\n");
		return -1;
	}
	return ki_via_use_xavp_fields(msg, fval);
}

/**
 *
 */
static int ki_via_reply_add_xavp_params(sip_msg_t *msg, int fval)
{
	if(msg == NULL)
		return -1;
	if(fval) {
		msg->msg_flags |= FL_ADD_XAVP_VIA_REPLY_PARAMS;
	} else {
		msg->msg_flags &= ~(FL_ADD_XAVP_VIA_REPLY_PARAMS);
	}
	return 1;
}

/**
 *
 */
static int w_via_reply_add_xavp_params(sip_msg_t *msg, char *pflags, char *s2)
{
	int fval = 0;
	if(fixup_get_ivalue(msg, (gparam_t *)pflags, &fval) != 0) {
		LM_ERR("no flag value\n");
		return -1;
	}
	return ki_via_reply_add_xavp_params(msg, fval);
}

/**
 *
 */
static int ki_has_ruri_user(sip_msg_t *msg)
{
	if(msg == NULL)
		return -1;

	if(msg->first_line.type == SIP_REPLY) /* REPLY doesn't have a ruri */
		return -1;

	if(msg->parsed_uri_ok == 0 /* R-URI not parsed*/
			&& parse_sip_msg_uri(msg) < 0) {
		LM_ERR("failed to parse the R-URI\n");
		return -1;
	}

	if(msg->parsed_uri.user.s != NULL && msg->parsed_uri.user.len > 0) {
		return 1;
	}

	return -1;
}

/**
 *
 */
static int ki_has_user_agent(sip_msg_t *msg)
{
	if(msg == NULL)
		return -1;

	if(msg->user_agent == NULL
			&& ((parse_headers(msg, HDR_USERAGENT_F, 0) == -1)
					|| (msg->user_agent == NULL))) {
		LM_DBG("no User-Agent header\n");
		return -1;
	}

	if(msg->user_agent->body.s != NULL && msg->user_agent->body.len > 0) {
		return 1;
	}

	return -1;
}

/**
 *
 */
static int ki_is_faked_msg(sip_msg_t *msg)
{
	if(faked_msg_match(msg)) {
		return 1;
	}
	return -1;
}

/**
 *
 */
static int w_is_faked_msg(sip_msg_t *msg, char *p1, char *p2)
{
	if(faked_msg_match(msg)) {
		return 1;
	}
	return -1;
}

/**
 *
 */
static int ki_is_socket_name(sip_msg_t *msg, str *sockname)
{
	socket_info_t *si = NULL;

	if(sockname == NULL || sockname->len <= 0) {
		LM_ERR("invalid socket name value\n");
		return -1;
	}

	si = ksr_get_socket_by_name(sockname);
	if(si != NULL) {
		return 1;
	}
	return -1;
}

/**
 *
 */
static int w_is_socket_name(sip_msg_t *msg, char *psockname, char *p2)
{
	str sockname;
	socket_info_t *si = NULL;

	if(fixup_get_svalue(msg, (gparam_t *)psockname, &sockname) != 0
			|| sockname.len <= 0) {
		LM_ERR("cannot get socket name value\n");
		return -1;
	}

	si = ksr_get_socket_by_name(&sockname);
	if(si != NULL) {
		return 1;
	}
	return -1;
}

/**
 *
 */
static int corex_sip_reply_out(sr_event_param_t *evp)
{
	onsend_info_t sndinfo;
	str evname = str_init("corex:reply-out");

	memset(&sndinfo, 0, sizeof(onsend_info_t));
	sndinfo.dst = evp->dst;
	if(evp->rpl != NULL) {
		sndinfo.msg = evp->rpl;
		sndinfo.buf = evp->rpl->buf;
		sndinfo.len = evp->rpl->len;
	} else {
		sndinfo.msg = evp->req;
		sndinfo.buf = evp->req->buf;
		sndinfo.len = evp->req->len;
	}

	if(corex_evrt_reply_out_no >= 0 || corex_evcb_reply_out.len > 0) {
		run_onsend_evroute(&sndinfo, corex_evrt_reply_out_no,
				&corex_evcb_reply_out, &evname);
	}

	return 0;
}

/**
 *
 */
static int pv_get_atkv(sip_msg_t *msg, pv_param_t *param, pv_value_t *res)
{
	async_tkv_param_t *atkvp = NULL;
	async_wgroup_t *awg = NULL;

	atkvp = ksr_async_tkv_param_get();

	if(atkvp == NULL) {
		return pv_get_null(msg, param, res);
	}

	switch(param->pvn.u.isname.name.n) {
		case 0:
			return pv_get_sintval(msg, param, res, (long)atkvp->dtype);
		case 1:
			if(atkvp->skey.s == NULL || atkvp->skey.len < 0) {
				return pv_get_null(msg, param, res);
			}
			return pv_get_strval(msg, param, res, &atkvp->skey);
		case 2:
			if(atkvp->sval.s == NULL || atkvp->sval.len < 0) {
				return pv_get_null(msg, param, res);
			}
			return pv_get_strval(msg, param, res, &atkvp->sval);
		case 3:
			awg = async_task_workers_get_crt();
			if(awg == NULL || awg->name.s == NULL || awg->name.len < 0) {
				return pv_get_null(msg, param, res);
			}
			return pv_get_strval(msg, param, res, &awg->name);
		default:
			return pv_get_null(msg, param, res);
	}
}

/**
 *
 */
static int pv_parse_atkv_name(pv_spec_t *sp, str *in)
{
	if(sp == NULL || in == NULL || in->len <= 0)
		return -1;

	switch(in->len) {
		case 3:
			if(strncmp(in->s, "key", 3) == 0) {
				sp->pvp.pvn.u.isname.name.n = 1;
			} else if(strncmp(in->s, "val", 3) == 0) {
				sp->pvp.pvn.u.isname.name.n = 2;
			}
			break;
		case 4:
			if(strncmp(in->s, "type", 4) == 0)
				sp->pvp.pvn.u.isname.name.n = 0;
			break;
		case 5:
			if(strncmp(in->s, "gname", 5) == 0)
				sp->pvp.pvn.u.isname.name.n = 3;
			break;
		default:
			goto error;
	}
	sp->pvp.pvn.type = PV_NAME_INTSTR;
	sp->pvp.pvn.u.isname.type = 0;

	return 0;

error:
	LM_ERR("unknown PV atkv name %.*s\n", in->len, in->s);
	return -1;
}


/**
 *
 */
/* clang-format off */
static sr_kemi_t sr_kemi_corex_exports[] = {
	{ str_init("corex"), str_init("append_branch"),
		SR_KEMIP_INT, ki_append_branch,
		{ SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("append_branch_uri"),
		SR_KEMIP_INT, ki_append_branch_uri,
		{ SR_KEMIP_STR, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("append_branch_uri_q"),
		SR_KEMIP_INT, ki_append_branch_uri_q,
		{ SR_KEMIP_STR, SR_KEMIP_STR, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("setxflag"),
		SR_KEMIP_INT, ki_setxflag,
		{ SR_KEMIP_INT, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("resetxflag"),
		SR_KEMIP_INT, ki_resetxflag,
		{ SR_KEMIP_INT, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("isxflagset"),
		SR_KEMIP_INT, ki_isxflagset,
		{ SR_KEMIP_INT, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("set_send_socket"),
		SR_KEMIP_INT, ki_set_send_socket,
		{ SR_KEMIP_STR, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("set_send_socket_name"),
		SR_KEMIP_INT, ki_set_send_socket_name,
		{ SR_KEMIP_STR, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("set_send_socket_map"),
		SR_KEMIP_INT, ki_set_send_socket_map,
		{ SR_KEMIP_STR, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("set_recv_socket"),
		SR_KEMIP_INT, ki_set_recv_socket,
		{ SR_KEMIP_STR, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("set_recv_socket_name"),
		SR_KEMIP_INT, ki_set_recv_socket_name,
		{ SR_KEMIP_STR, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("set_source_address"),
		SR_KEMIP_INT, ki_set_source_address,
		{ SR_KEMIP_STR, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("via_add_srvid"),
		SR_KEMIP_INT, ki_via_add_srvid,
		{ SR_KEMIP_INT, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("via_add_xavp_params"),
		SR_KEMIP_INT, ki_via_add_xavp_params,
		{ SR_KEMIP_INT, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("via_use_xavp_fields"),
		SR_KEMIP_INT, ki_via_use_xavp_fields,
		{ SR_KEMIP_INT, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("via_reply_add_xavp_params"),
		SR_KEMIP_INT, ki_via_reply_add_xavp_params,
		{ SR_KEMIP_INT, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("has_ruri_user"),
		SR_KEMIP_INT, ki_has_ruri_user,
		{ SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("has_user_agent"),
		SR_KEMIP_INT, ki_has_user_agent,
		{ SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("send_data"),
		SR_KEMIP_INT, ki_send_data,
		{ SR_KEMIP_STR, SR_KEMIP_STR, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("sendx"),
		SR_KEMIP_INT, ki_sendx,
		{ SR_KEMIP_STR, SR_KEMIP_STR, SR_KEMIP_STR,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("is_faked_msg"),
		SR_KEMIP_INT, ki_is_faked_msg,
		{ SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("file_read"),
		SR_KEMIP_XVAL, ki_file_read,
		{ SR_KEMIP_STR, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("file_write"),
		SR_KEMIP_INT, ki_file_write,
		{ SR_KEMIP_STR, SR_KEMIP_STR, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("is_socket_name"),
		SR_KEMIP_INT, ki_is_socket_name,
		{ SR_KEMIP_STR, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("forward_uac"),
		SR_KEMIP_INT, ki_forward_uac,
		{ SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("forward_uac_branch"),
		SR_KEMIP_INT, ki_forward_uac_branch,
		{ SR_KEMIP_INT, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("forward_uac_uri"),
		SR_KEMIP_INT, ki_forward_uac_uri,
		{ SR_KEMIP_STR, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("corex"), str_init("forward_uac_uri_branch"),
		SR_KEMIP_INT, ki_forward_uac_uri_branch,
		{ SR_KEMIP_STR, SR_KEMIP_INT, SR_KEMIP_NONE,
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
	sr_kemi_modules_add(sr_kemi_corex_exports);
	register_trans_mod(path, mod_trans);
	return 0;
}
