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
 * History-Info editing functions for siputils
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SIPUTILS_HISTORY_INFO_H
#define SIPUTILS_HISTORY_INFO_H

#include "../../core/parser/msg_parser.h"

int ki_hi_add(sip_msg_t *msg, str *uri, str *index, str *mode, str *reference);
int ki_hi_set_reason(sip_msg_t *msg, str *index, str *status);
int ki_hi_apply_privacy(sip_msg_t *msg, str *domain);

int w_hi_add(sip_msg_t *msg, char *puri, char *pindex, char *pmode, char *pref);
int w_hi_set_reason(sip_msg_t *msg, char *pindex, char *pstatus);
int w_hi_apply_privacy(sip_msg_t *msg, char *pdomain);

void hi_state_destroy(void);

#endif
