/**
 * Copyright (C) 2026 Daniel-Constantin Mierla (asipto.com)
 *
 * This file is part of Kamailio, a free SIP server.
 *
 * This file is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version
 *
 *
 * This file is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *
 * History-Info header parser (RFC 7044)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef PARSE_HISTORY_INFO_H
#define PARSE_HISTORY_INFO_H

#include "msg_parser.h"
#include "parse_nameaddr.h"

typedef struct history_info_param
{
	str name;
	str value;
	int has_value;
	struct history_info_param *next;
} history_info_param_t;

typedef struct history_info
{
	str body; /* entire body excluding surrounding whitespace and comma */
	name_addr_t target;
	str index;
	str rc;
	str mp;
	str np;
	history_info_param_t *params;
	struct history_info *next;
} history_info_t;

/* parse a single header field body. Values point into the supplied buffer */
int parse_history_info_body(const str *body, history_info_t **entries);

/* parse all History-Info fields. Each hdr_field->parsed holds its own list;
 * use next_sibling_hdr() to visit repeated fields in wire order */
int parse_history_info_header(sip_msg_t *msg);

void free_history_info_body(history_info_t *entries);

#endif
