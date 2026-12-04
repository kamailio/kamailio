/*
 * $Id$
 *
 * Copyright (C) 2012 Smile Communications, jason.penton@smilecoms.com
 * Copyright (C) 2012 Smile Communications, richard.good@smilecoms.com
 *
 * The initial version of this code was written by Dragos Vingarzan
 * (dragos(dot)vingarzan(at)fokus(dot)fraunhofer(dot)de and the
 * Fraunhofer FOKUS Institute. It was and still is maintained in a separate
 * branch of the original SER. We are therefore migrating it to
 * Kamailio/SR and look forward to maintaining it from here on out.
 * 2011/2012 Smile Communications, Pty. Ltd.
 * ported/maintained/improved by
 * Jason Penton (jason(dot)penton(at)smilecoms.com and
 * Richard Good (richard(dot)good(at)smilecoms.com) as part of an
 * effort to add full IMS support to Kamailio/SR using a new and
 * improved architecture
 *
 * NB: A lot of this code was originally part of OpenIMSCore,
 * FhG Fokus.
 * Copyright (C) 2004-2006 FhG Fokus
 * Thanks for great work! This is an effort to
 * break apart the various CSCF functions into logically separate
 * components. We hope this will drive wider use. We also feel
 * that in this way the architecture is more complete and thereby easier
 * to manage in the Kamailio/SR environment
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
 *
 */

#ifndef ISC_MOD_H
#define ISC_MOD_H

#include "../../core/sr_module.h"
#include "../../modules/tm/tm_load.h"
#include "../../core/qvalue.h"
#include "../ims_usrloc_scscf/usrloc.h"

#define STR_APPEND(dst, src)                             \
	{                                                    \
		memcpy((dst).s + (dst).len, (src).s, (src).len); \
		(dst).len = (dst).len + (src).len;               \
	}

/** SER routing script return and break execution */
#define ISC_RETURN_BREAK 0
/** SER routing script return true */
#define ISC_RETURN_TRUE 1
/** SER routing script return false */
#define ISC_RETURN_FALSE -1
/** retargeting has happened */
#define ISC_RETURN_RETARGET -2
/** SER routing script return error */
#define ISC_RETURN_ERROR -3
/** session should be terminated */
#define ISC_RETURN_TERMINATE -4
/** internal, not for the script: the AS could not be reached and is
 * skipped by its default handling */
#define ISC_RETURN_SKIPPED -5

/** Direction of the dialog */
enum dialog_direction
{
	DLG_MOBILE_ORIGINATING = 0, /** Originating */
	DLG_MOBILE_TERMINATING = 1, /** Terminating */
	DLG_MOBILE_UNKNOWN = 2
	/** Unknown 	*/
};

/* Method of obtaining isc_mark
First bit -> 0=REQUEST_ROUTE/1=FAILURE_ROUTE 
Second bit -> 0=Found/1=Missing
*/
enum isc_mark_status
{
	ISCMARK_FOUND_ROUTE_HEADER =
			0, /*Request has been received from AS, old ISCMARK found in Route header field*/
	ISCMARK_FOUND_LUMPS =
			1, /*Request to AS has been rejected or timed out, old ISCMARK found in lumps*/
	ISCMARK_MISSING_START_TRIGGERING =
			2, /*Request has been received without old ISCMARK in Route header field*/
	ISCMARK_MISSING_START_TRIGGERING_SAR =
			3 /*SAR/SAA has happened with HSS, due to terminating request (no old ISCMARK)*/
};

/* ISCMARK Status bits*/

/* ISCMARK is obtained in failure route*/
#define ISCMARK_FAILURE (1 << 0)
/* ISCMARK could not be found */
#define ISCMARK_MISSING (1 << 1)

/* Various constants */
/** User Not Registered */
#define IMS_USER_NOT_REGISTERED 0
/** User registered */
#define IMS_USER_REGISTERED 1
/** User unregistered (not registered but with services for unregistered state) */
#define IMS_USER_UNREGISTERED -1

#endif /* ISC_MOD_H */
