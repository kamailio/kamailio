/**
*
* Copyright (C) 2014 Alex Hermann (SpeakUp BV)
* Based on ht_dmq.c Copyright (C) 2013 Charles Chance (Sipcentric Ltd)
*
* This file is part of Kamailio, a free SIP server.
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

#include "dlg_dmq.h"
#include "dlg_hash.h"
#include "dlg_profile.h"
#include "dlg_var.h"
#include <time.h>

static str dlg_dmq_content_type = str_init("application/json");
static str dmq_200_rpl = str_init("OK");
static str dmq_400_rpl = str_init("Bad Request");
static str dmq_500_rpl = str_init("Server Internal Error");

dmq_api_t dlg_dmqb;
dmq_peer_t *dlg_dmq_peer = NULL;

int dmq_send_all_dlgs(dmq_node_t *dmq_node);
int dlg_dmq_request_sync(dmq_node_t *dmq_node);

extern int dlg_enable_stats;
extern str dlg_dmq_peer_id;
extern int dlg_dmq_ka_iflags_sync;
extern int dlg_dmq_timeout_iflags_sync;
extern int dlg_dmq_load_callbacks;

/**
* @brief add notification peer
*/
int dlg_dmq_initialize()
{
	dmq_peer_t not_peer;

	/* load the DMQ API */
	if(dmq_load_api(&dlg_dmqb) != 0) {
		LM_ERR("cannot load dmq api\n");
		return -1;
	} else {
		LM_DBG("loaded dmq api\n");
	}

	not_peer.callback = dlg_dmq_handle_msg;
	not_peer.init_callback = dlg_dmq_request_sync;
	not_peer.peer_id = dlg_dmq_peer_id;
	not_peer.description = dlg_dmq_peer_id;
	dlg_dmq_peer = dlg_dmqb.register_dmq_peer(&not_peer);
	if(!dlg_dmq_peer) {
		LM_ERR("error in register_dmq_peer\n");
		goto error;
	} else {
		LM_DBG("dmq peer registered\n");
	}
	return 0;
error:
	return -1;
}


int dlg_dmq_send(str *body, dmq_node_t *node)
{
	if(!dlg_dmq_peer) {
		LM_ERR("dlg_dmq_peer is null!\n");
		return -1;
	}
	if(node) {
		LM_DBG("sending dmq message ...\n");
		dlg_dmqb.send_message(
				dlg_dmq_peer, body, node, NULL, 1, &dlg_dmq_content_type);
	} else {
		LM_DBG("sending dmq broadcast...\n");
		dlg_dmqb.bcast_message(
				dlg_dmq_peer, body, 0, NULL, 1, &dlg_dmq_content_type);
	}
	return 0;
}


/**
* @brief apply peer leg info, if does not have local socket already
*/
static void dlg_dmq_set_leg_info(dlg_cell_t *dlg, str *tag, str *rr, str *ct,
		str *cseq, unsigned int leg)
{
	/* own socket for this leg: take only the cseq */
	if(dlg->bind_addr[leg] != NULL && dlg->tag[leg].len > 0) {
		if(cseq->len > 0) {
			dlg_update_cseq(dlg, leg, cseq);
		}
		return;
	}
	dlg_set_leg_info(dlg, tag, rr, ct, cseq, leg);
}

/**
 * mark a replicated parent dialog, if it is already known on this node
 */
static void dlg_dmq_mark_parent(dlg_iuid_t *piuid)
{
	dlg_cell_t *parent;

	parent = dlg_get_by_iuid(piuid);
	if(parent == NULL) {
		LM_DBG("parent dialog [%u:%u] not found\n", piuid->h_entry,
				piuid->h_id);
		return;
	}
	dlg_lock(d_table, &(d_table->entries[parent->h_entry]));
	parent->iflags |= DLG_IFLAG_HAS_CHILDREN;
	dlg_unlock(d_table, &(d_table->entries[parent->h_entry]));
	dlg_release(parent);
}

/**
* @brief ht dmq callback
*/
int dlg_dmq_handle_msg(
		struct sip_msg *msg, peer_reponse_t *resp, dmq_node_t *node)
{
	int content_length;
	str body;
	dlg_cell_t *dlg = NULL;
	int unref = 0;
	int ret;
	srjson_doc_t jdoc, prof_jdoc;
	srjson_t *it = NULL;

	dlg_dmq_action_t action = DLG_DMQ_NONE;
	dlg_iuid_t iuid = {0};
	str profiles = {0, 0}, callid = {0, 0}, tag1 = {0, 0}, tag2 = {0, 0},
		contact1 = {0, 0}, contact2 = {0, 0}, k = {0, 0}, v = {0, 0};
	str cseq1 = {0, 0}, cseq2 = {0, 0}, route_set1 = {0, 0},
		route_set2 = {0, 0}, from_uri = {0, 0}, to_uri = {0, 0},
		req_uri = {0, 0};
	unsigned int init_ts = 0, start_ts = 0, lifetime = 0;
	unsigned int state = 1;
	unsigned int lm = 0;
	unsigned int iflags = 0;
	unsigned int iflags_mask = 0;
	unsigned int has_children = 0;
	dlg_iuid_t puid = {0};
	srjson_t *vj;
	int newdlg = 0;
	dlg_entry_t *d_entry = NULL;

	/* received dmq message */
	LM_DBG("dmq message received\n");

	if(!msg->content_length) {
		LM_ERR("no content length header found\n");
		goto invalid2;
	}
	content_length = get_content_length(msg);
	if(!content_length) {
		LM_DBG("content length is 0\n");
		goto invalid2;
	}

	if(get_body_str(msg, &body) < 0) {
		LM_ERR("unable to get body\n");
		goto invalid2;
	}

	/* parse body */
	LM_DBG("body: %.*s\n", body.len, body.s);

	srjson_InitDoc(&jdoc, NULL);
	jdoc.buf = body;

	if(jdoc.root == NULL) {
		jdoc.root = srjson_Parse(&jdoc, jdoc.buf.s);
		if(jdoc.root == NULL) {
			LM_ERR("invalid json doc [[%s]]\n", jdoc.buf.s);
			goto invalid;
		}
	}

	for(it = jdoc.root->child; it; it = it->next) {
		if((it->string == NULL) || (strcmp(it->string, "vars") == 0))
			continue;

		LM_DBG("found field: %s\n", it->string);

		if(strcmp(it->string, "action") == 0) {
			action = SRJSON_GET_UINT(it);
		} else if(strcmp(it->string, "h_entry") == 0) {
			iuid.h_entry = SRJSON_GET_UINT(it);
		} else if(strcmp(it->string, "h_id") == 0) {
			iuid.h_id = SRJSON_GET_UINT(it);
		} else if(strcmp(it->string, "init_ts") == 0) {
			init_ts = SRJSON_GET_UINT(it);
		} else if(strcmp(it->string, "start_ts") == 0) {
			start_ts = SRJSON_GET_UINT(it);
		} else if(strcmp(it->string, "state") == 0) {
			state = SRJSON_GET_UINT(it);
		} else if(strcmp(it->string, "lifetime") == 0) {
			lifetime = SRJSON_GET_UINT(it);
		} else if(strcmp(it->string, "iflags") == 0) {
			iflags = SRJSON_GET_UINT(it);
		} else if(strcmp(it->string, "parent_h_id") == 0) {
			puid.h_id = SRJSON_GET_UINT(it);
		} else if(strcmp(it->string, "parent_h_entry") == 0) {
			puid.h_entry = SRJSON_GET_UINT(it);
		} else if(strcmp(it->string, "has_children") == 0) {
			has_children = SRJSON_GET_UINT(it);
		} else if(strcmp(it->string, "callid") == 0) {
			callid.s = it->valuestring;
			callid.len = strlen(callid.s);
		} else if(strcmp(it->string, "profiles") == 0) {
			profiles.s = it->valuestring;
			profiles.len = strlen(profiles.s);
		} else if(strcmp(it->string, "tag1") == 0) {
			tag1.s = it->valuestring;
			tag1.len = strlen(tag1.s);
		} else if(strcmp(it->string, "tag2") == 0) {
			tag2.s = it->valuestring;
			tag2.len = strlen(tag2.s);
		} else if(strcmp(it->string, "cseq1") == 0) {
			cseq1.s = it->valuestring;
			cseq1.len = strlen(cseq1.s);
		} else if(strcmp(it->string, "cseq2") == 0) {
			cseq2.s = it->valuestring;
			cseq2.len = strlen(cseq2.s);
		} else if(strcmp(it->string, "route_set1") == 0) {
			route_set1.s = it->valuestring;
			route_set1.len = strlen(route_set1.s);
		} else if(strcmp(it->string, "route_set2") == 0) {
			route_set2.s = it->valuestring;
			route_set2.len = strlen(route_set2.s);
		} else if(strcmp(it->string, "contact1") == 0) {
			contact1.s = it->valuestring;
			contact1.len = strlen(contact1.s);
		} else if(strcmp(it->string, "contact2") == 0) {
			contact2.s = it->valuestring;
			contact2.len = strlen(contact2.s);
		} else if(strcmp(it->string, "from_uri") == 0) {
			from_uri.s = it->valuestring;
			from_uri.len = strlen(from_uri.s);
		} else if(strcmp(it->string, "to_uri") == 0) {
			to_uri.s = it->valuestring;
			to_uri.len = strlen(to_uri.s);
		} else if(strcmp(it->string, "req_uri") == 0) {
			req_uri.s = it->valuestring;
			req_uri.len = strlen(req_uri.s);
		} else if(strcmp(it->string, "last_modified") == 0) {
			lm = SRJSON_GET_UINT(it);
		} else {
			LM_WARN("unrecognized field in json object: %s\n", it->string);
		}
	}

	dlg = dlg_get_by_iuid_mode(&iuid, 1);
	if(dlg) {
		LM_DBG("found dialog [%u:%u] at %p\n", iuid.h_entry, iuid.h_id, dlg);
		d_entry = &(d_table->entries[dlg->h_entry]);
		unref++;

		if(lm > 0 && dlg->last_modified > lm && action != DLG_DMQ_SYNC
				&& action != DLG_DMQ_RM) {
			/* LWW: skip if local dialog is newer */
			LM_DBG("LWW: skipping stale action %d for dlg [%u:%u] "
				   "local=%u incoming=%u\n",
					action, iuid.h_entry, iuid.h_id, dlg->last_modified, lm);
			goto skip;
		}
		if(lm > 0 && lm > dlg->last_modified) {
			dlg->last_modified = lm;
		}
	}

	switch(action) {
		case DLG_DMQ_UPDATE:
			LM_DBG("Updating dlg [%u:%u] with callid [%.*s]\n", iuid.h_entry,
					iuid.h_id, callid.len, callid.s);
			if(!dlg) {
				dlg = build_new_dlg(
						&callid, &from_uri, &to_uri, &tag1, &req_uri);
				if(!dlg) {
					LM_ERR("failed to build new dialog\n");
					goto error;
				}

				if(dlg->h_entry != iuid.h_entry) {
					LM_ERR("inconsistent hash data from peer: "
						   "make sure all Kamailio's use the same hash size\n");
					shm_free(dlg);
					dlg = NULL;
					goto error;
				}

				/* link the dialog */
				link_dlg(dlg, 0, 0);
				dlg_set_leg_info(dlg, &tag1, &route_set1, &contact1, &cseq1, 0);
				/* override generated h_id */
				dlg->h_id = iuid.h_id;
				/* prevent DB sync */
				dlg->dflags &= ~(DLG_FLAG_NEW | DLG_FLAG_CHANGED);
				dlg->iflags |= DLG_IFLAG_DMQ_SYNC;
				if(node && node->orig_uri.s && node->orig_uri.len > 0) {
					dlg->dmq_node_uri.s =
							(char *)shm_malloc(node->orig_uri.len + 1);
					if(dlg->dmq_node_uri.s) {
						memcpy(dlg->dmq_node_uri.s, node->orig_uri.s,
								node->orig_uri.len);
						dlg->dmq_node_uri.s[node->orig_uri.len] = '\0';
						dlg->dmq_node_uri.len = node->orig_uri.len;
					} else {
						LM_ERR("no shm memory for dmq_node_uri\n");
						dlg->dmq_node_uri.len = 0;
					}
				}
				if(lm > 0) {
					dlg->last_modified = lm;
				}
				newdlg = 1;
			} else {
				/* remove existing profiles */
				if(dlg->profile_links != NULL) {
					destroy_linkers(dlg->profile_links);
					dlg->profile_links = NULL;
				}
			}

			dlg->init_ts = init_ts;
			dlg->start_ts = start_ts;
			/* lifetime from UPDATE, needed for UNCONFIRMED state of the dialog */
			if(lifetime > 0)
				dlg->lifetime = lifetime;

			/* sync only the enabled internal flags from owner */
			iflags_mask = 0;
			if(dlg_dmq_ka_iflags_sync != 0) {
				iflags_mask |= (DLG_IFLAG_KA_SRC | DLG_IFLAG_KA_DST);
			}
			if(dlg_dmq_timeout_iflags_sync != 0) {
				iflags_mask |= DLG_IFLAG_TIMEOUTBYE;
			}
			if(iflags_mask != 0 && iflags > 0) {
				dlg->iflags |= (iflags & iflags_mask);
			}
			if(has_children != 0) {
				dlg->iflags |= DLG_IFLAG_HAS_CHILDREN;
			}
			if(puid.h_id != 0) {
				dlg->parent_h_id = puid.h_id;
				dlg->parent_h_entry = puid.h_entry;
			}

			vj = srjson_GetObjectItem(&jdoc, jdoc.root, "vars");
			if(vj != NULL) {
				for(it = vj->child; it; it = it->next) {
					k.s = it->string;
					k.len = strlen(k.s);
					v.s = it->valuestring;
					v.len = strlen(v.s);
					set_dlg_variable(dlg, &k, &v);
				}
			}
			/* add profiles */
			if(profiles.s != NULL) {
				srjson_InitDoc(&prof_jdoc, NULL);
				prof_jdoc.buf = profiles;
				dlg_json_to_profiles(dlg, &prof_jdoc);
				srjson_DestroyDoc(&prof_jdoc);
			}
			if(state == dlg->state) {
				break;
			}
			/* intentional fallthrough */

		case DLG_DMQ_STATE:
			if(!dlg) {
				LM_ERR("dialog [%u:%u] not found\n", iuid.h_entry, iuid.h_id);
				goto error;
			}
			if(state < dlg->state) {
				LM_NOTICE("Ignoring backwards state change on dlg [%u:%u]"
						  " with callid [%.*s] from state [%u] to state [%u]\n",
						iuid.h_entry, iuid.h_id, dlg->callid.len, dlg->callid.s,
						dlg->state, state);
				break;
			}
			if(action == DLG_DMQ_STATE) {
				vj = srjson_GetObjectItem(&jdoc, jdoc.root, "vars");
				if(vj != NULL) {
					for(it = vj->child; it; it = it->next) {
						k.s = it->string;
						k.len = strlen(k.s);
						v.s = it->valuestring;
						v.len = strlen(v.s);
						set_dlg_variable(dlg, &k, &v);
					}
				}
			}
			LM_DBG("State update dlg [%u:%u] with callid [%.*s] from state [%u]"
				   " to state [%u]\n",
					iuid.h_entry, iuid.h_id, dlg->callid.len, dlg->callid.s,
					dlg->state, state);
			switch(state) {
				case DLG_STATE_EARLY:
					dlg->start_ts = start_ts;
					if(lifetime > 0)
						dlg->lifetime = lifetime;
					/* apply leg info if it carries data */
					if(tag1.len > 0) {
						dlg_dmq_set_leg_info(
								dlg, &tag1, &route_set1, &contact1, &cseq1, 0);
					}
					break;
				case DLG_STATE_CONFIRMED:
					dlg->start_ts = start_ts;
					if(lifetime > 0)
						dlg->lifetime = lifetime;
					/* apply leg info if it carries data */
					if(tag1.len > 0) {
						dlg_dmq_set_leg_info(
								dlg, &tag1, &route_set1, &contact1, &cseq1, 0);
					}
					if(tag2.len > 0) {
						dlg_dmq_set_leg_info(
								dlg, &tag2, &route_set2, &contact2, &cseq2, 1);
					}
					ret = insert_dlg_timer(&dlg->tl, dlg->lifetime);
					if(ret < 0) {
						LM_CRIT("Unable to insert dlg timer %p [%u:%u]\n", dlg,
								dlg->h_entry, dlg->h_id);
					} else if(ret == 0) {
						/* dialog pointer inserted in timer list */
						dlg_ref(dlg, 1);
					}
					/* register keep-alive on the replicated CONFIRMED dialog */
					if(dlg_dmq_ka_iflags_sync != 0
							&& dlg->state != DLG_STATE_CONFIRMED) {
						dlg_ka_add(dlg);
					}
					break;
				case DLG_STATE_DELETED:
					if(dlg->state == DLG_STATE_CONFIRMED_NA
							|| dlg->state == DLG_STATE_CONFIRMED) {
						ret = remove_dialog_timer(&dlg->tl);
						if(ret == 0) {
							/* one extra unref due to removal from timer list */
							unref++;
						} else if(ret < 0) {
							LM_CRIT("unable to unlink the timer on dlg %p "
									"[%u:%u]\n",
									dlg, dlg->h_entry, dlg->h_id);
						}
					}

					/* remove dialog from profiles when no longer active */
					if(dlg->profile_links != NULL) {
						destroy_linkers(dlg->profile_links);
						dlg->profile_links = NULL;
					}

					/* prevent DB sync */
					dlg->dflags |= DLG_FLAG_NEW;
					/* mark as deleted by a dmq peer */
					dlg->dflags |= DLG_FLAG_DMQ_DELETED;
					/* keep dialog around for a bit, to prevent out-of-order
					 * syncs to reestablish the dlg */
					dlg->init_ts = ksr_time_uint(NULL, NULL);
					/* ensure end_ts is set so dlg_clean_run can clean the dialog */
					if(dlg->end_ts == 0)
						dlg->end_ts = ksr_time_uint(NULL, NULL);

					break;
				default:
					/* this was intentional fallthrough, don't err */
					if(action == DLG_DMQ_UPDATE) {
						state = dlg->state;
						break;
					}
					LM_ERR("unhandled state update to state %u\n", state);
					dlg_unref(dlg, unref);
					goto error;
			}
			/* update node-local stats for the dlg dmq synced state transition */
			if(dlg->state != state) {
				if(dlg->state == DLG_STATE_EARLY) {
					if_update_stat(dlg_enable_stats, early_dlgs, -1);
				}
				if(state == DLG_STATE_EARLY) {
					if_update_stat(dlg_enable_stats, early_dlgs, 1);
				} else if((state == DLG_STATE_CONFIRMED_NA
								  || state == DLG_STATE_CONFIRMED)
						  && dlg->state < DLG_STATE_CONFIRMED_NA) {
					if_update_stat(dlg_enable_stats, active_dlgs, 1);
				} else if(state == DLG_STATE_DELETED
						  && (dlg->state == DLG_STATE_CONFIRMED_NA
								  || dlg->state == DLG_STATE_CONFIRMED)) {
					if_update_stat(dlg_enable_stats, active_dlgs, -1);
				}
			}
			dlg->state = state;
			break;

		case DLG_DMQ_RM:
			if(!dlg) {
				LM_DBG("dialog [%u:%u] not found\n", iuid.h_entry, iuid.h_id);
				goto error;
			}
			LM_DBG("Removed dlg [%u:%u] with callid [%.*s] int state [%u]\n",
					iuid.h_entry, iuid.h_id, dlg->callid.len, dlg->callid.s,
					dlg->state);
			if(dlg->state == DLG_STATE_CONFIRMED_NA
					|| dlg->state == DLG_STATE_CONFIRMED
					|| dlg->state == DLG_STATE_EARLY) {
				ret = remove_dialog_timer(&dlg->tl);
				if(ret == 0) {
					/* one extra unref due to removal from timer list */
					unref++;
				} else if(ret < 0) {
					LM_CRIT("unable to unlink the timer on dlg %p [%u:%u]\n",
							dlg, dlg->h_entry, dlg->h_id);
				}
			}
			/* update node-local stats for the dlg dmq synced removal */
			if(dlg->state == DLG_STATE_CONFIRMED_NA
					|| dlg->state == DLG_STATE_CONFIRMED) {
				if_update_stat(dlg_enable_stats, active_dlgs, -1);
			} else if(dlg->state == DLG_STATE_EARLY) {
				if_update_stat(dlg_enable_stats, early_dlgs, -1);
			}
			/* prevent DB sync */
			dlg->dflags |= DLG_FLAG_NEW;
			dlg->iflags &= ~DLG_IFLAG_DMQ_SYNC;
			/* mark as deleted by a dmq peer */
			dlg->dflags |= DLG_FLAG_DMQ_DELETED;

			/* mark deleted if not already marked */
			if(dlg->state != DLG_STATE_DELETED) {
				dlg->state = DLG_STATE_DELETED;
				if(dlg->end_ts == 0)
					dlg->end_ts = ksr_time_uint(NULL, NULL);
			}
			unref++;
			break;

		case DLG_DMQ_SYNC:
			dmq_send_all_dlgs(0);
			break;

		case DLG_DMQ_NONE:
			break;
	}
	if(newdlg && dlg->state != DLG_STATE_DELETED
			&& dlg_dmq_load_callbacks != 0) {
		run_dlg_load_callbacks(dlg);
	}
skip:
	if(dlg) {
		if(unref) {
			dlg_unref(dlg, unref);
		}
	}
	if(newdlg == 0 && d_entry != NULL) {
		dlg_unlock(d_table, d_entry);
	}

	/* done with the child lock released, to not hold two entry locks */
	if(action == DLG_DMQ_UPDATE && puid.h_id != 0) {
		dlg_dmq_mark_parent(&puid);
	}

	srjson_DestroyDoc(&jdoc);
	resp->reason = dmq_200_rpl;
	resp->resp_code = 200;
	return 0;

invalid:
	srjson_DestroyDoc(&jdoc);
invalid2:
	resp->reason = dmq_400_rpl;
	resp->resp_code = 400;
	return 0;

error:
	if(newdlg == 0 && d_entry != NULL) {
		dlg_unlock(d_table, d_entry);
	}
	srjson_DestroyDoc(&jdoc);
	resp->reason = dmq_500_rpl;
	resp->resp_code = 500;
	return 0;
}


int dlg_dmq_request_sync(dmq_node_t *dmq_node)
{
	srjson_doc_t jdoc;

	LM_DBG("requesting sync from dmq peers\n");

	srjson_InitDoc(&jdoc, NULL);

	jdoc.root = srjson_CreateObject(&jdoc);
	if(jdoc.root == NULL) {
		LM_ERR("cannot create json root\n");
		goto error;
	}

	srjson_AddNumberToObject(&jdoc, jdoc.root, "action", DLG_DMQ_SYNC);
	jdoc.buf.s = srjson_PrintUnformatted(&jdoc, jdoc.root);
	if(jdoc.buf.s == NULL) {
		LM_ERR("unable to serialize data\n");
		goto error;
	}
	jdoc.buf.len = strlen(jdoc.buf.s);
	LM_DBG("sending serialized data %.*s\n", jdoc.buf.len, jdoc.buf.s);
	if(dlg_dmq_send(&jdoc.buf, dmq_node) != 0) {
		goto error;
	}

	jdoc.free_fn(jdoc.buf.s);
	jdoc.buf.s = NULL;
	srjson_DestroyDoc(&jdoc);
	return 0;

error:
	if(jdoc.buf.s != NULL) {
		jdoc.free_fn(jdoc.buf.s);
		jdoc.buf.s = NULL;
	}
	srjson_DestroyDoc(&jdoc);
	return -1;
}


int dlg_dmq_replicate_action(dlg_dmq_action_t action, dlg_cell_t *dlg,
		int needlock, dmq_node_t *node)
{

	srjson_doc_t jdoc, prof_jdoc;
	dlg_var_t *var;

	LM_DBG("replicating action [%d] on [%u:%u] to dmq peers\n", action,
			dlg->h_entry, dlg->h_id);

	if(action == DLG_DMQ_UPDATE) {
		if(!node && (dlg->iflags & DLG_IFLAG_DMQ_SYNC)
				&& ((dlg->dflags & DLG_FLAG_CHANGED_PROF) == 0)) {
			LM_DBG("dlg not changed, no sync\n");
			return 1;
		}
	} else if((dlg->iflags & DLG_IFLAG_DMQ_SYNC) == 0) {
		LM_DBG("dlg not synced, no sync\n");
		return 1;
	}
	if(action == DLG_DMQ_STATE
			&& (dlg->state != DLG_STATE_CONFIRMED
					&& dlg->state != DLG_STATE_DELETED
					&& dlg->state != DLG_STATE_EARLY)) {
		LM_DBG("not syncing state %u\n", dlg->state);
		return 1;
	}

	srjson_InitDoc(&jdoc, NULL);

	jdoc.root = srjson_CreateObject(&jdoc);
	if(jdoc.root == NULL) {
		LM_ERR("cannot create json root\n");
		goto error;
	}

	if(needlock)
		dlg_lock(d_table, &(d_table->entries[dlg->h_entry]));

	srjson_AddNumberToObject(&jdoc, jdoc.root, "action", action);
	srjson_AddNumberToObject(&jdoc, jdoc.root, "h_entry", dlg->h_entry);
	srjson_AddNumberToObject(&jdoc, jdoc.root, "h_id", dlg->h_id);
	srjson_AddNumberToObject(
			&jdoc, jdoc.root, "last_modified", dlg->last_modified);

	switch(action) {
		case DLG_DMQ_UPDATE:
			dlg->iflags |= DLG_IFLAG_DMQ_SYNC;
			dlg->dflags &= ~DLG_FLAG_CHANGED_PROF;
			srjson_AddNumberToObject(&jdoc, jdoc.root, "init_ts", dlg->init_ts);
			if(dlg_dmq_ka_iflags_sync != 0
					|| dlg_dmq_timeout_iflags_sync != 0) {
				/* send iflags from owner */
				srjson_AddNumberToObject(
						&jdoc, jdoc.root, "iflags", dlg->iflags);
			}
			if(dlg->parent_h_id != 0) {
				srjson_AddNumberToObject(
						&jdoc, jdoc.root, "parent_h_id", dlg->parent_h_id);
				srjson_AddNumberToObject(&jdoc, jdoc.root, "parent_h_entry",
						dlg->parent_h_entry);
			}
			if(dlg->iflags & DLG_IFLAG_HAS_CHILDREN) {
				srjson_AddNumberToObject(&jdoc, jdoc.root, "has_children", 1);
			}
			srjson_AddStrToObject(
					&jdoc, jdoc.root, "callid", dlg->callid.s, dlg->callid.len);

			srjson_AddStrToObject(&jdoc, jdoc.root, "from_uri", dlg->from_uri.s,
					dlg->from_uri.len);
			srjson_AddStrToObject(
					&jdoc, jdoc.root, "to_uri", dlg->to_uri.s, dlg->to_uri.len);
			srjson_AddStrToObject(&jdoc, jdoc.root, "req_uri", dlg->req_uri.s,
					dlg->req_uri.len);

			srjson_AddStrToObject(
					&jdoc, jdoc.root, "tag1", dlg->tag[0].s, dlg->tag[0].len);
			srjson_AddStrToObject(&jdoc, jdoc.root, "cseq1", dlg->cseq[0].s,
					dlg->cseq[0].len);
			srjson_AddStrToObject(&jdoc, jdoc.root, "route_set1",
					dlg->route_set[0].s, dlg->route_set[0].len);
			srjson_AddStrToObject(&jdoc, jdoc.root, "contact1",
					dlg->contact[0].s, dlg->contact[0].len);

			if(dlg->vars != NULL) {
				srjson_t *pj = NULL;
				pj = srjson_CreateObject(&jdoc);
				for(var = dlg->vars; var; var = var->next) {
					srjson_AddStrToObject(&jdoc, pj, var->key.s, var->value.s,
							var->value.len);
				}
				srjson_AddItemToObject(&jdoc, jdoc.root, "vars", pj);
			}

			if(dlg->profile_links) {
				srjson_InitDoc(&prof_jdoc, NULL);
				dlg_profiles_to_json(dlg, &prof_jdoc);
				if(prof_jdoc.buf.s != NULL) {
					LM_DBG("adding profiles: [%.*s]\n", prof_jdoc.buf.len,
							prof_jdoc.buf.s);
					srjson_AddStrToObject(&jdoc, jdoc.root, "profiles",
							prof_jdoc.buf.s, prof_jdoc.buf.len);
					prof_jdoc.free_fn(prof_jdoc.buf.s);
					prof_jdoc.buf.s = NULL;
				}
				srjson_DestroyDoc(&prof_jdoc);
			}
			/* intentional fallthrough */

		case DLG_DMQ_STATE:
			srjson_AddNumberToObject(&jdoc, jdoc.root, "state", dlg->state);
			if(action != DLG_DMQ_UPDATE && dlg_dmq_load_callbacks != 0
					&& dlg->vars != NULL) {
				srjson_t *pj = NULL;
				pj = srjson_CreateObject(&jdoc);
				for(var = dlg->vars; var; var = var->next) {
					srjson_AddStrToObject(&jdoc, pj, var->key.s, var->value.s,
							var->value.len);
				}
				srjson_AddItemToObject(&jdoc, jdoc.root, "vars", pj);
			}
			switch(dlg->state) {
				case DLG_STATE_EARLY:
					srjson_AddNumberToObject(
							&jdoc, jdoc.root, "start_ts", dlg->start_ts);
					srjson_AddNumberToObject(
							&jdoc, jdoc.root, "lifetime", dlg->lifetime);

					if(action != DLG_DMQ_UPDATE) {
						srjson_AddStrToObject(&jdoc, jdoc.root, "tag1",
								dlg->tag[0].s, dlg->tag[0].len);
						srjson_AddStrToObject(&jdoc, jdoc.root, "cseq1",
								dlg->cseq[0].s, dlg->cseq[0].len);
						srjson_AddStrToObject(&jdoc, jdoc.root, "route_set1",
								dlg->route_set[0].s, dlg->route_set[0].len);
						srjson_AddStrToObject(&jdoc, jdoc.root, "contact1",
								dlg->contact[0].s, dlg->contact[0].len);
					}
					break;
				case DLG_STATE_CONFIRMED:
					srjson_AddNumberToObject(
							&jdoc, jdoc.root, "start_ts", dlg->start_ts);
					srjson_AddNumberToObject(
							&jdoc, jdoc.root, "lifetime", dlg->lifetime);

					if(action != DLG_DMQ_UPDATE) {
						srjson_AddStrToObject(&jdoc, jdoc.root, "tag1",
								dlg->tag[0].s, dlg->tag[0].len);
						srjson_AddStrToObject(&jdoc, jdoc.root, "cseq1",
								dlg->cseq[0].s, dlg->cseq[0].len);
						srjson_AddStrToObject(&jdoc, jdoc.root, "route_set1",
								dlg->route_set[0].s, dlg->route_set[0].len);
						srjson_AddStrToObject(&jdoc, jdoc.root, "contact1",
								dlg->contact[0].s, dlg->contact[0].len);
					}
					srjson_AddStrToObject(&jdoc, jdoc.root, "tag2",
							dlg->tag[1].s, dlg->tag[1].len);
					srjson_AddStrToObject(&jdoc, jdoc.root, "cseq2",
							dlg->cseq[1].s, dlg->cseq[1].len);
					srjson_AddStrToObject(&jdoc, jdoc.root, "route_set2",
							dlg->route_set[1].s, dlg->route_set[1].len);
					srjson_AddStrToObject(&jdoc, jdoc.root, "contact2",
							dlg->contact[1].s, dlg->contact[1].len);
					break;
				case DLG_STATE_DELETED:
					//dlg->iflags &= ~DLG_IFLAG_DMQ_SYNC;
					break;
				default:
					/* lifetime on UPDATE fallthrough */
					srjson_AddNumberToObject(
							&jdoc, jdoc.root, "lifetime", dlg->lifetime);
					LM_DBG("not syncing state %u\n", dlg->state);
			}
			break;

		case DLG_DMQ_RM:
			srjson_AddNumberToObject(&jdoc, jdoc.root, "state", dlg->state);
			dlg->iflags &= ~DLG_IFLAG_DMQ_SYNC;
			break;

		case DLG_DMQ_NONE:
		case DLG_DMQ_SYNC:
			break;
	}
	if(needlock)
		dlg_unlock(d_table, &(d_table->entries[dlg->h_entry]));

	jdoc.buf.s = srjson_PrintUnformatted(&jdoc, jdoc.root);
	if(jdoc.buf.s == NULL) {
		LM_ERR("unable to serialize data\n");
		goto error;
	}
	jdoc.buf.len = strlen(jdoc.buf.s);
	LM_DBG("sending serialized data %.*s\n", jdoc.buf.len, jdoc.buf.s);
	if(dlg_dmq_send(&jdoc.buf, node) != 0) {
		goto error;
	}

	jdoc.free_fn(jdoc.buf.s);
	jdoc.buf.s = NULL;
	srjson_DestroyDoc(&jdoc);
	return 0;

error:
	if(jdoc.buf.s != NULL) {
		jdoc.free_fn(jdoc.buf.s);
		jdoc.buf.s = NULL;
	}
	srjson_DestroyDoc(&jdoc);
	return -1;
}


int dmq_send_all_dlgs(dmq_node_t *dmq_node)
{
	int index;
	dlg_entry_t *entry;
	dlg_cell_t *dlg;

	LM_DBG("sending all dialogs \n");

	for(index = 0; index < d_table->size; index++) {
		/* lock the whole entry */
		entry = &d_table->entries[index];
		dlg_lock(d_table, entry);

		for(dlg = entry->first; dlg != NULL; dlg = dlg->next) {
			dlg->dflags |= DLG_FLAG_CHANGED_PROF;
			dlg_dmq_replicate_action(DLG_DMQ_UPDATE, dlg, 0, dmq_node);
		}

		dlg_unlock(d_table, entry);
	}

	return 0;
}


int ki_dlg_remove_dialogs_from_node(sip_msg_t *msg, str *node_uri)
{
	unsigned int i;
	dlg_cell_t *dlg;
	dlg_cell_t *tdlg;
	int ret;
	int count = 0;

	if(node_uri == NULL || node_uri->s == NULL || node_uri->len <= 0) {
		LM_ERR("invalid node_uri parameter\n");
		return -1;
	}

	if(d_table == NULL) {
		LM_ERR("dialog table not initialized\n");
		return -1;
	}

	LM_DBG("removing DMQ-synced dialogs from node [%.*s]\n", node_uri->len,
			node_uri->s);

	for(i = 0; i < d_table->size; i++) {
		dlg_lock(d_table, &d_table->entries[i]);
		dlg = d_table->entries[i].first;
		while(dlg) {
			tdlg = dlg;
			dlg = dlg->next;
			if(!(tdlg->iflags & DLG_IFLAG_DMQ_SYNC)) {
				continue;
			}
			if(tdlg->dmq_node_uri.len != node_uri->len
					|| strncmp(tdlg->dmq_node_uri.s, node_uri->s, node_uri->len)
							   != 0) {
				continue;
			}
			LM_DBG("removing dlg [%u:%u] callid [%.*s] state [%u] "
				   "from node [%.*s]\n",
					tdlg->h_entry, tdlg->h_id, tdlg->callid.len, tdlg->callid.s,
					tdlg->state, node_uri->len, node_uri->s);
			if(tdlg->state == DLG_STATE_CONFIRMED
					|| tdlg->state == DLG_STATE_EARLY) {
				ret = remove_dialog_timer(&tdlg->tl);
				if(ret < 0) {
					LM_CRIT("unable to unlink timer on dlg %p [%u:%u]\n", tdlg,
							tdlg->h_entry, tdlg->h_id);
				}
			}
			if(tdlg->state == DLG_STATE_CONFIRMED
					|| tdlg->state == DLG_STATE_CONFIRMED_NA) {
				if_update_stat(dlg_enable_stats, active_dlgs, -1);
			} else if(tdlg->state == DLG_STATE_EARLY) {
				if_update_stat(dlg_enable_stats, early_dlgs, -1);
			}
			/* prevent DB sync and DMQ re-broadcast */
			tdlg->dflags |= DLG_FLAG_NEW;
			tdlg->iflags &= ~DLG_IFLAG_DMQ_SYNC;
			unlink_unsafe_dlg(&d_table->entries[i], tdlg);
			destroy_dlg(tdlg);
			count++;
		}
		dlg_unlock(d_table, &d_table->entries[i]);
	}

	LM_INFO("removed %d DMQ-synced dialogs from node [%.*s]\n", count,
			node_uri->len, node_uri->s);
	return count > 0 ? 1 : -1;
}
