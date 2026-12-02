/*
 * Copyright (C) 2006 Voice System SRL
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

#ifndef _DIALOG_DLG_HANDLERS_H_
#define _DIALOG_DLG_HANDLERS_H_

#include "../../core/parser/msg_parser.h"
#include "../../core/str.h"
#include "../../core/pvar.h"
#include "../../modules/tm/t_hooks.h"
#include "dlg_hash.h"
#include "dlg_timer.h"

#define MAX_DLG_RR_PARAM_NAME 32

/* values for the sequential match mode */
#define SEQ_MATCH_STRICT_ID 0
#define SEQ_MATCH_FALLBACK 1
#define SEQ_MATCH_NO_ID 2


/*!
 * \brief Initialize the dialog handlers
 * \param rr_param_p added record-route parameter
 * \param timeout_avp_p AVP for timeout setting
 * \param default_timeout_p default timeout
 * \param seq_match_mode_p matching mode
 */
void init_dlg_handlers(char *rr_param, pv_spec_t *timeout_avp,
		int default_timeout, int seq_match_mode, int keep_proxy_rr);


/*!
 * \brief Shutdown operation of the module
 */
void destroy_dlg_handlers(void);


/*!
 * \brief Parse SIP message and populate leg informations
 *
 * Parse SIP message and populate leg informations.
 * \param dlg the dialog to add cseq, contact & record_route
 * \param msg sip message
 * \param t transaction
 * \param leg type of the call leg
 * \param tag SIP To tag
 * \return 0 on success, -1 on failure
 * \note for a request: get record route in normal order, for a reply get
 * in reverse order, skipping the ones from the request and the proxies' own
 */
int populate_leg_info(dlg_cell_t *dlg, sip_msg_t *msg, tm_cell_t *t,
		unsigned int leg, str *tag);


/*!
 * \brief Function that is registered as TM callback and called on requests
 * \param t transaction, used to created the dialog
 * \param type type of the entered callback
 * \param param saved dialog structure in the callback
 */
void dlg_onreq(tm_cell_t *t, int type, struct tmcb_params *param);


/*!
 * \brief Function that is registered as RR callback for dialog tracking
 *
 * Function that is registered as RR callback for dialog tracking. It
 * sets the appropriate events after the SIP method and run the state
 * machine to update the dialog state. It updates then the saved
 * dialogs and also the statistics.
 * \param req SIP request
 * \param route_params record-route parameter
 * \param param unused
 */
void dlg_onroute(sip_msg_t *req, str *rr_param, void *param);


/*!
 * \brief Timer function that removes expired dialogs, run timeout route
 * \param tl dialog timer list
 */
void dlg_ontimeout(dlg_tl_t *tl);


/*!
 * \brief Create a new dialog from a sip message
 *
 * Create a new dialog from a SIP message, register a callback
 * to keep track of the dialog with help of the tm module.
 * This function is either called from the request callback, or
 * from the dlg_manage function in the configuration script.
 * \see dlg_onreq
 * \see w_dlg_manage
 * \param req SIP message
 * \param t transaction
 * \param run_initial_cbs if set zero, initial callbacks are not executed
 * \return 0 on success, -1 on failure
 */
int dlg_new_dialog(sip_msg_t *req, tm_cell_t *t, const int run_initial_cbs);


/*!
 * \brief Function that returns the dialog lifetime as pseudo-variable
 * \param msg SIP message
 * \param param pseudo-variable parameter
 * \param res pseudo-variable result
 * \return 0 on success, -1 on failure
 */
int pv_get_dlg_lifetime(sip_msg_t *msg, pv_param_t *param, pv_value_t *res);


/*!
 * \brief Function that returns the dialog state as pseudo-variable
 * \param msg SIP message
 * \param param pseudo-variable parameter
 * \param res pseudo-variable result
 * \return 0 on success, -1 on failure
 */
int pv_get_dlg_status(sip_msg_t *msg, pv_param_t *param, pv_value_t *res);


/*!
 * \brief Dummy callback just to keep the compiler happy
 * \param t unused
 * \param type unused
 * \param param unused
 */
void dlg_tmcb_dummy(tm_cell_t *t, int type, struct tmcb_params *param);

/*!
 * \brief Get the dialog structure for the SIP message
 */
dlg_cell_t *dlg_get_msg_dialog(sip_msg_t *msg);

/*!
 * \brief Get the dialog structure and direction for the SIP message
 */
dlg_cell_t *dlg_lookup_msg_dialog(sip_msg_t *msg, unsigned int *dir);

/*!
 * \brief Clone dialog internal unique id to shared memory
 */
dlg_iuid_t *dlg_get_iuid_shm_clone(dlg_cell_t *dlg);

/*!
 * \brief Free dialog internal unique id stored in shared memory
 */
void dlg_iuid_sfree(void *iuid);

/*!
 *
 */
int dlg_manage(sip_msg_t *msg);


/*!
 * \brief TM callback for locally generated requests, creates child dialogs
 */
void dlg_on_local_reqin(struct cell *t, int type, struct tmcb_params *param);


/*!
 * \brief Send an INVITE as a side call of the dialog in context
 *
 * The parameters are those of t_uac_send(), without the method.
 * \param cb callbacks for the new dialog, may be NULL
 * \param child set to the unique id of the new dialog on success
 * \return 1 on success, -1 on failure
 */
int dlg_child_new_call(str *ruri, str *nexthop, str *send_socket, str *headers,
		str *body, dlg_child_cb_t *cb, dlg_iuid_t *child);


/*!
 * \brief Send a request within a child dialog, towards its far end
 * \param handle identifier of the child dialog, as "h_entry:h_id"
 * \param method SIP method
 * \param headers extra headers, may be empty
 * \param content_type content type of the body, may be empty
 * \param content body, may be empty
 * \return 1 on success, -1 on failure
 */
int dlg_child_req_within(str *handle, str *method, str *headers,
		str *content_type, str *content);


/*!
 * \brief Same as dlg_child_req_within(), with the dialog given by its id
 */
int dlg_child_req_within_iuid(dlg_iuid_t *iuid, str *method, str *headers,
		str *content_type, str *content);


/*!
 * \brief End an answered child dialog with a BYE
 * \param handle identifier of the child dialog, as "h_entry:h_id"
 * \param headers extra headers for the BYE, may be empty
 * \return 1 on success, -1 on failure
 */
int dlg_child_bye(str *handle, str *headers);


/*!
 * \brief Make the parent of the current dialog the current dialog
 * \param child set to the unique id of the dialog that was current
 * \return 1 on success, -1 if there is no parent dialog
 */
int dlg_child_get_parent(sip_msg_t *msg, dlg_iuid_t *child);


/*!
 * \brief Same as dlg_child_bye(), with the dialog given by its id
 */
int dlg_child_bye_iuid(dlg_iuid_t *iuid, str *headers);


/*!
 * \brief Get the unique id of the parent of a child dialog
 * \param child unique id of the child dialog
 * \param parent set to the unique id of the parent, which may have ended
 * \return 1 on success, -1 if there is no such child dialog
 */
int dlg_child_get_parent_iuid(dlg_iuid_t *child, dlg_iuid_t *parent);


/*!
 * \brief Set the dialog in context
 * \param iuid unique id of the dialog, an h_id of 0 for none
 * \param previous set to the former dialog in context, may be NULL
 * \return 1 on success, -1 if there is no such dialog or it has ended
 */
int dlg_set_ctx_dialog(dlg_iuid_t *iuid, dlg_iuid_t *previous);


/*!
 * \brief End a child dialog if its parent is gone or terminated
 * \param iuid unique id of the child dialog
 */
void dlg_end_if_orphan(dlg_iuid_t *iuid);


/*!
 * \brief Send a BYE to every answered child of a dialog
 * \param h_entry hash entry of the parent dialog
 * \param h_id hash id of the parent dialog
 */
void dlg_end_children(unsigned int h_entry, unsigned int h_id);

/*!
 *
 */
int dlg_set_state(sip_msg_t *msg, int istate);

/*!
 *
 */
int dlg_update_state(sip_msg_t *msg);

#endif
