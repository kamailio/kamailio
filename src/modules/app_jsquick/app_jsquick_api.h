/**
 * Copyright (C) 2017 Daniel-Constantin Mierla (asipto.com)
 * Copyright (C) 2026 Victor Adascalitei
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
 *
 */

#ifndef _APP_JSQUICK_API_H_
#define _APP_JSQUICK_API_H_

#include "../../core/parser/msg_parser.h"
#include "quickjs.h"

int jsquick_sr_init_mod(void);
int jsquick_sr_init_child(int rank);
void jsquick_sr_destroy(void);

int jsquick_sr_initialized(void);


int app_jsquick_run_ex(
		sip_msg_t *msg, char *func, char *p1, char *p2, char *p3, int emode);
int app_jsquick_run(sip_msg_t *msg, char *func, char *p1, char *p2, char *p3);
int app_jsquick_runstring(sip_msg_t *msg, char *script);
int app_jsquick_dostring(sip_msg_t *msg, char *script);
int app_jsquick_dofile(sip_msg_t *msg, char *script);

int app_jsquick_init_rpc(void);

#endif
