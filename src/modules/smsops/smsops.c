/**
 * Copyright (C) 2015 Carsten Bock, ng-voice GmbH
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
#include <string.h>
#include <stdlib.h>

#include "../../core/sr_module.h"
#include "../../core/pvar.h"
#include "../../core/mod_fix.h"
#include "../../core/kemi.h"

#include "smsops_impl.h"
#include "smsops_cpim.h"

MODULE_VERSION

/* clang-format off */
static pv_export_t mod_pvs[] = {
	{{"smsack", sizeof("smsack") - 1}, PVT_OTHER, pv_sms_ack, 0, 0, 0, 0, 0},
	{{"rpdata", sizeof("rpdata") - 1}, PVT_OTHER, pv_get_sms, pv_set_sms,
		pv_parse_rpdata_name, 0, 0, 0},
	{{"tpdu", sizeof("tpdu") - 1}, PVT_OTHER, pv_get_sms, pv_set_sms,
				pv_parse_tpdu_name, 0, 0, 0},
	{{"smsbody", sizeof("smsbody") - 1}, PVT_OTHER, pv_sms_body, 0, 0, 0, 0, 0},
	{{"smsparts", sizeof("smsparts") - 1}, PVT_OTHER, pv_sms_parts, 0, 0, 0, 0, 0},
	{{"cpim", sizeof("cpim") - 1}, PVT_OTHER, pv_get_cpim, 0,
		pv_parse_cpim_name, 0, 0, 0},

	{{0, 0}, 0, 0, 0, 0, 0, 0, 0}
};

static cmd_export_t cmds[] = {
	{"smsdump", (cmd_function)smsdump, 0, 0, 0, REQUEST_ROUTE},
	{"isRPDATA", (cmd_function)isRPDATA, 0, 0, 0, REQUEST_ROUTE},
	{"cpim_parse", (cmd_function)w_cpim_parse, 1, fixup_spve_null,
		fixup_free_spve_null, ANY_ROUTE},
	{"cpim_build", (cmd_function)w_cpim_build, 6, fixup_cpim_build,
		fixup_free_cpim_build, ANY_ROUTE},
	{"imdn_build", (cmd_function)w_imdn_build, 4, fixup_cpim_build,
		fixup_free_cpim_build, ANY_ROUTE},

	{0, 0, 0, 0, 0, 0}
};

/** module exports */
struct module_exports exports = {
	"smsops",		 /* module name */
	DEFAULT_DLFLAGS, /* dlopen flags */
	cmds,			 /* exported functions */
	0,				 /* exported parameters */
	0,				 /* exported rpc functions */
	mod_pvs,		 /* exported pseudo-variables */
	0,				 /* response handling function*/
	0,				 /* module init function */
	0,				 /* per-child init function */
	0				 /* module destroy function */
};
/* clang-format on */

/* clang-format off */
static sr_kemi_t sr_kemi_smsops_exports[] = {
	{ str_init("smsops"), str_init("cpim_parse"),
		SR_KEMIP_INT, ki_cpim_parse,
		{ SR_KEMIP_STR, SR_KEMIP_NONE, SR_KEMIP_NONE,
			SR_KEMIP_NONE, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ str_init("smsops"), str_init("cpim_build"),
		SR_KEMIP_INT, ki_cpim_build,
		{ SR_KEMIP_STR, SR_KEMIP_STR, SR_KEMIP_STR,
			SR_KEMIP_STR, SR_KEMIP_STR, SR_KEMIP_STR }
	},
	{ str_init("smsops"), str_init("imdn_build"),
		SR_KEMIP_INT, ki_imdn_build,
		{ SR_KEMIP_STR, SR_KEMIP_STR, SR_KEMIP_STR,
			SR_KEMIP_STR, SR_KEMIP_NONE, SR_KEMIP_NONE }
	},
	{ {0, 0}, {0, 0}, 0, NULL, {0, 0, 0, 0, 0, 0} }
};
/* clang-format on */

int mod_register(char *path, int *dlflags, void *p1, void *p2)
{
	sr_kemi_modules_add(sr_kemi_smsops_exports);
	return 0;
}
