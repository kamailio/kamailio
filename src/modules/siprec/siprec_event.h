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

#ifndef _SIPREC_EVENT_H_
#define _SIPREC_EVENT_H_

#include "../../core/str.h"
#include "../../core/pvar.h"

/* name of a KEMI function to run instead of the event route */
extern str siprec_event_callback;

/* metadata fields the script can set with $siprec(...) */
enum
{
	SIPREC_MD_CALLER,
	SIPREC_MD_CALLEE,
	SIPREC_MD_EXTENSIONDATA,
	SIPREC_MD_SESSION_ID,
	SIPREC_MD_FIELDS
};

typedef struct siprec_md
{
	str field[SIPREC_MD_FIELDS]; /* in private memory */
	unsigned int set;			 /* bit (1 << field) if assigned */
} siprec_md_t;

/**
 * \brief Take over the metadata set for this message, forgetting it
 * \param md to be released with siprec_md_free()
 */
void siprec_md_take(sip_msg_t *msg, siprec_md_t *md);

void siprec_md_free(siprec_md_t *md);

/**
 * \brief Forget the metadata set by the script
 */
void siprec_md_clear(void);

/* what $siprec(...) tells about the failed attempt */
typedef struct siprec_failure
{
	int status;	 /* SIP status code, 408 if there was no reply */
	str reason;	 /* reason phrase */
	int timeout; /* 1 if there was no reply */
	str uri;	 /* recording server */
	str nexthop;
	str callid; /* of the failed recording session */
	int attempt;
	str metadata[SIPREC_MD_FIELDS]; /* used by the failed attempt */
} siprec_failure_t;

/**
 * \brief Find the event route, to be called from mod_init
 */
void siprec_event_init(void);

/**
 * \brief Is there an event route or KEMI callback?
 */
int siprec_event_enabled(void);

/**
 * \brief Run event_route[siprec:failed] or the KEMI callback
 */
void siprec_event_failed(siprec_failure_t *failure);

int pv_parse_siprec_name(pv_spec_p sp, str *in);

int pv_get_siprec(sip_msg_t *msg, pv_param_t *param, pv_value_t *res);

int pv_set_siprec(sip_msg_t *msg, pv_param_t *param, int op, pv_value_t *val);

#endif
