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
 */

#ifndef _SIPREC_SESSION_H_
#define _SIPREC_SESSION_H_

#include "../../core/str.h"
#include "../../core/parser/msg_parser.h"
#include "../dialog/dlg_load.h"
#include "../rtpengine/api.h"
#include "siprec_event.h"

/* APIs of the modules this one depends on */
extern struct dlg_binds siprec_dlgb;
extern rtpengine_api_t siprec_rtpeb;

/* parameters of siprec_start_recording(), empty values are not set */
typedef struct siprec_params
{
	str sip_uri;
	str nexthop;
	str headers;
	str flags;
	siprec_md_t md; /* $siprec() fields set by the script */
} siprec_params_t;

/**
 * \brief Start recording the call of the dialog in context
 * \return 1 on success, -1 on failure
 */
int siprec_start_recording(sip_msg_t *msg, siprec_params_t *params);

#endif
