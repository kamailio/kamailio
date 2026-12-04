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
 * \brief siprec :: SIP recording (SIPREC, RFC 7866)
 * \ingroup siprec
 */

#include <string.h>
#include <libxml/parser.h>

#include "../../core/sr_module.h"
#include "../../core/dprint.h"
#include "../../core/mod_fix.h"
#include "../../core/ut.h"
#include "../../core/kemi.h"
#include "../dialog/dlg_load.h"
#include "../rtpengine/api.h"
#include "siprec_event.h"
#include "siprec_session.h"

MODULE_VERSION

/* APIs of the modules this one depends on */
struct dlg_binds siprec_dlgb;
rtpengine_api_t siprec_rtpeb;

static int mod_init(void);
static void mod_destroy(void);
static int w_siprec_start_recording3(
		sip_msg_t *msg, char *p1, char *p2, char *p3);
static int w_siprec_start_recording4(
		sip_msg_t *msg, char *p1, char *p2, char *p3, char *p4);

/* clang-format off */
static pv_export_t mod_pvs[] = {
	{{"siprec", (sizeof("siprec") - 1)}, PVT_OTHER, pv_get_siprec, pv_set_siprec,
		pv_parse_siprec_name, 0, 0, 0},
	{{0, 0}, 0, 0, 0, 0, 0, 0, 0}
};

static param_export_t params[] = {
	{"event_callback", PARAM_STR, &siprec_event_callback},
	{0, 0, 0}
};

static cmd_export_t cmds[] = {
	{"siprec_start_recording", (cmd_function)w_siprec_start_recording3, 3,
		fixup_spve_all, fixup_free_spve_all, ANY_ROUTE},
	{"siprec_start_recording", (cmd_function)w_siprec_start_recording4, 4,
		fixup_spve_all, fixup_free_spve_all, ANY_ROUTE},
	{0, 0, 0, 0, 0, 0}
};

struct module_exports exports = {
	"siprec",        /* module name */
	DEFAULT_DLFLAGS, /* dlopen flags */
	cmds,            /* exported functions */
	params,          /* exported parameters */
	0,               /* exported rpc functions */
	mod_pvs,         /* exported pseudo-variables */
	0,               /* response handling function */
	mod_init,        /* module init function */
	0,               /* per-child init function */
	mod_destroy      /* destroy function */
};
/* clang-format on */

static int mod_init(void)
{
	/* check that the headers and the loaded libxml2 are compatible */
	LIBXML_TEST_VERSION
	xmlInitParser();

	memset(&siprec_dlgb, 0, sizeof(struct dlg_binds));
	if(load_dlg_api(&siprec_dlgb) < 0) {
		LM_ERR("cannot bind the dialog API, is the dialog module loaded?\n");
		return -1;
	}

	memset(&siprec_rtpeb, 0, sizeof(rtpengine_api_t));
	if(rtpengine_load_api(&siprec_rtpeb) < 0) {
		LM_ERR("cannot bind the rtpengine API, is the rtpengine module"
			   " loaded?\n");
		return -1;
	}

	siprec_event_init();

	return 0;
}

static void mod_destroy(void)
{
	siprec_md_clear();
	xmlCleanupParser();
}

/* start the recording, with the $siprec() fields set for this message */
static int siprec_start(sip_msg_t *msg, siprec_params_t *params)
{
	int ret;

	siprec_md_take(msg, &params->md);
	ret = siprec_start_recording(msg, params);
	siprec_md_free(&params->md);
	return ret;
}


/**
 * siprec_start_recording(sip_uri, nexthop, headers[, flags])
 */
static int w_siprec_start_recording4(
		sip_msg_t *msg, char *p1, char *p2, char *p3, char *p4)
{
	char *args[] = {p1, p2, p3, p4};
	siprec_params_t params;
	str *values[] = {
			&params.sip_uri, &params.nexthop, &params.headers, &params.flags};
	str value;
	int i;
	int ret = -1;

	memset(&params, 0, sizeof(siprec_params_t));
	for(i = 0; i < 4; i++) {
		if(args[i] == NULL)
			continue;
		if(fixup_get_svalue(msg, (gparam_t *)args[i], &value) != 0) {
			LM_ERR("unable to get parameter %d\n", i + 1);
			goto done;
		}
		/* the values may share the buffer of the pseudo-variables */
		if(value.len > 0 && pkg_str_dup(values[i], &value) < 0)
			goto done;
	}

	ret = siprec_start(msg, &params);

done:
	for(i = 0; i < 4; i++) {
		if(values[i]->s != NULL)
			pkg_free(values[i]->s);
	}
	return ret;
}


static int w_siprec_start_recording3(
		sip_msg_t *msg, char *p1, char *p2, char *p3)
{
	return w_siprec_start_recording4(msg, p1, p2, p3, NULL);
}


static int ki_siprec_start_recording(
		sip_msg_t *msg, str *sip_uri, str *nexthop, str *headers, str *flags)
{
	siprec_params_t params;

	memset(&params, 0, sizeof(siprec_params_t));
	params.sip_uri = *sip_uri;
	params.nexthop = *nexthop;
	params.headers = *headers;
	params.flags = *flags;
	return siprec_start(msg, &params);
}


/* clang-format off */
static sr_kemi_t siprec_kemi_exports[] = {
	{ str_init("siprec"), str_init("siprec_start_recording"),
		SR_KEMIP_INT, ki_siprec_start_recording,
		{ SR_KEMIP_STR, SR_KEMIP_STR, SR_KEMIP_STR,
			SR_KEMIP_STR, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},

	{ {0, 0}, {0, 0}, 0, NULL, { 0, 0, 0, 0, 0, 0 } }
};
/* clang-format on */


int mod_register(char *path, int *dlflags, void *p1, void *p2)
{
	sr_kemi_modules_add(siprec_kemi_exports);
	return 0;
}
