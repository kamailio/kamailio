/*
 * dialog module - basic support for dialog tracking
 *
 * Copyright (C) 2006 Voice Sistem SRL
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


/*!
 * \file
 * \brief Functions related to dialog handling
 * \ingroup dialog
 * Module: \ref dialog
 */

#ifndef _DIALOG_DLG_LOAD_H_
#define _DIALOG_DLG_LOAD_H_

#include "dlg_cb.h"
#include "../../core/sr_module.h"

/* terminate_dlg function prototype */
typedef int (*terminate_dlg_f)(struct dlg_cell *dlg, str *hdrs);

typedef struct dlg_cell *(*get_dlg_f)(struct sip_msg *msg);

typedef void (*release_dlg_f)(struct dlg_cell *dlg);

/*
 * Child calls, side calls linked to a parent dialog. The str parameters
 * must not be NULL, except where noted.
 */

/* send an INVITE as a child of the dialog in context, the parameters being
 * those of t_uac_send(); cb, which may be NULL, is registered on the child
 * before any reply is processed; child is set to the id of the new dialog;
 * returns 1 on success, -1 on failure */
typedef int (*dlg_child_new_call_f)(str *ruri, str *nexthop, str *send_socket,
		str *headers, str *body, dlg_child_cb_t *cb, dlg_iuid_t *child);

/* send a request within an answered child dialog; headers, content_type and
 * content may be NULL; returns 1 on success, -1 on failure */
typedef int (*dlg_child_req_within_f)(dlg_iuid_t *child, str *method,
		str *headers, str *content_type, str *content);

/* end an answered child dialog with a BYE; headers may be NULL;
 * returns 1 on success, -1 on failure */
typedef int (*dlg_child_bye_f)(dlg_iuid_t *child, str *headers);

/* get the id of the parent of a child dialog, in any state; the parent may
 * have ended; returns 1 on success, -1 if child is not a child dialog */
typedef int (*dlg_child_get_parent_f)(dlg_iuid_t *child, dlg_iuid_t *parent);

/* make the dialog iuid the current one, so that the functions working on the
 * dialog in context use it outside of the processing of its messages; an h_id
 * of 0 leaves no current dialog; previous, which may be NULL, is set to the
 * former one, to be restored with a second call;
 * returns 1 on success, -1 if there is no such dialog or it has ended */
typedef int (*dlg_set_ctx_dialog_f)(dlg_iuid_t *iuid, dlg_iuid_t *previous);

struct dlg_binds
{
	register_dlgcb_f register_dlgcb;
	terminate_dlg_f terminate_dlg;
	set_dlg_variable_f set_dlg_var;
	get_dlg_varref_f get_dlg_varref;
	get_dlg_varval_f get_dlg_varval;
	get_dlg_vardup_f get_dlg_vardup;
	get_dlg_varstatus_f get_dlg_varstatus;
	get_dlg_f get_dlg;
	release_dlg_f release_dlg;
	dlg_child_new_call_f child_new_call;
	dlg_child_req_within_f child_req_within;
	dlg_child_bye_f child_bye;
	dlg_child_get_parent_f child_get_parent;
	dlg_set_ctx_dialog_f set_ctx_dialog;
};


typedef int (*load_dlg_f)(struct dlg_binds *dlgb);
int load_dlg(struct dlg_binds *dlgb);

static inline int load_dlg_api(struct dlg_binds *dlgb)
{
	load_dlg_f load_dlg;

	/* import the DLG auto-loading function */
	if(!(load_dlg = (load_dlg_f)find_export("load_dlg", 0, 0)))
		return -1;

	/* let the auto-loading function load all DLG stuff */
	if(load_dlg(dlgb) == -1)
		return -1;

	return 0;
}


#endif
