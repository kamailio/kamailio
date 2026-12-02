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
 * \brief siprec :: recording metadata (RFC 7865)
 * \ingroup siprec
 */

#ifndef _SIPREC_METADATA_H_
#define _SIPREC_METADATA_H_

#include "../../core/str.h"
#include "../rtpengine/rtpengine.h"

#define SIPREC_UUID_LEN 36

/* participants, matching the leg of the rtpengine streams */
#define SIPREC_CALLER RTPENGINE_CALLER
#define SIPREC_CALLEE RTPENGINE_CALLEE

typedef struct siprec_party
{
	str block;	 /* XML given by the script, may be empty */
	str aor;	 /* used if there is no block */
	str display; /* used if there is no block */
} siprec_party_t;

/**
 * \brief Write a random (version 4) UUID, NUL terminated
 */
void siprec_uuid(char out[SIPREC_UUID_LEN + 1]);

/**
 * \brief Build the recording metadata document
 * \param callid Call-ID of the recorded call
 * \param id session_id of the recorded session, a random one if empty
 * \param parties caller and callee
 * \param extensiondata XML for the extensiondata element, may be empty
 * \param streams streams returned by rtpengine
 * \param out set to the document, to be released with xmlFree()
 * \return 0 on success, -1 on failure
 */
int siprec_build_metadata(str *callid, str *id, siprec_party_t parties[2],
		str *extensiondata, struct rtpengine_streams *streams, str *out);

#endif
