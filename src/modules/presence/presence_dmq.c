/**
*
* Copyright (C) 2018 Charles Chance (Sipcentric Ltd)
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

#include "presence.h"
#include "presence_dmq.h"

static str pres_dmq_content_type = str_init("application/json");
static str pres_dmq_200_rpl = str_init("OK");
static str pres_dmq_400_rpl = str_init("Bad Request");
static str pres_dmq_500_rpl = str_init("Server Internal Error");

static int *pres_dmq_proc_init = 0;
static int *pres_dmq_recv = 0;

dmq_api_t pres_dmqb;
dmq_peer_t *pres_dmq_peer = NULL;

extern str pres_dmq_peer_id;

int pres_dmq_send_all_presentities(dmq_node_t *dmq_node);
int pres_dmq_send_all_subscriptions(dmq_node_t *dmq_node);
int pres_dmq_request_sync(dmq_node_t *dmq_node);

/**
* @brief add notification peer
*/
int pres_dmq_initialize()
{
	dmq_peer_t not_peer;

	/* load the DMQ API */
	if(dmq_load_api(&pres_dmqb) != 0) {
		LM_ERR("cannot load dmq api\n");
		return -1;
	} else {
		LM_DBG("loaded dmq api\n");
	}

	not_peer.callback = pres_dmq_handle_msg;
	not_peer.init_callback = pres_dmq_request_sync;
	not_peer.peer_id = pres_dmq_peer_id;
	not_peer.description = pres_dmq_peer_id;
	pres_dmq_peer = pres_dmqb.register_dmq_peer(&not_peer);
	if(!pres_dmq_peer) {
		LM_ERR("error in register_dmq_peer\n");
		goto error;
	} else {
		LM_DBG("dmq peer registered\n");
	}
	return 0;
error:
	return -1;
}

static int pres_dmq_init_proc()
{
	// TODO: tidy up

	if(!pres_dmq_proc_init) {
		LM_DBG("Initializing pres_dmq_proc_init for pid (%d)\n", my_pid());
		pres_dmq_proc_init = (int *)pkg_malloc(sizeof(int));
		if(!pres_dmq_proc_init) {
			LM_ERR("no more pkg memory\n");
			return -1;
		}
		*pres_dmq_proc_init = 0;
	}

	if(!pres_dmq_recv) {
		LM_DBG("Initializing pres_dmq_recv for pid (%d)\n", my_pid());
		pres_dmq_recv = (int *)pkg_malloc(sizeof(int));
		if(!pres_dmq_recv) {
			LM_ERR("no more pkg memory\n");
			return -1;
		}
		*pres_dmq_recv = 0;
	}

	if(pres_sruid.pid == 0) {
		LM_DBG("Initializing pres_sruid for pid (%d)\n", my_pid());
		if(sruid_init(&pres_sruid, '-', "pres", SRUID_INC) < 0) {
			return -1;
		}
	}

	if(publ_cache_mode == PS_PCACHE_RECORD && pres_subs_dbmode == NO_DB) {
		goto finish;
	}

	if(!pa_db) {
		LM_DBG("Initializing presence DB connection for pid (%d)\n", my_pid());

		if(pa_dbf.init == 0) {
			LM_ERR("database not bound\n");
			return -1;
		}

		/* Do not pool the connections where possible when running notifier
		* processes. */
		if(pres_notifier_processes > 0 && pa_dbf.init2)
			pa_db = pa_dbf.init2(&pres_db_url, DB_POOLING_NONE);
		else
			pa_db = pa_dbf.init(&pres_db_url);

		if(!pa_db) {
			LM_ERR("dmq_worker_init: unsuccessful database connection\n");
			return -1;
		}
	}

finish:
	*pres_dmq_proc_init = 1;

	LM_DBG("process initialization complete\n");

	return 0;
}

int pres_dmq_send(str *body, dmq_node_t *node)
{
	if(!pres_dmq_peer) {
		LM_ERR("pres_dmq_peer is null!\n");
		return -1;
	}
	if(node) {
		LM_DBG("sending dmq message ...\n");
		pres_dmqb.send_message(
				pres_dmq_peer, body, node, NULL, 1, &pres_dmq_content_type);
	} else {
		LM_DBG("sending dmq broadcast...\n");
		pres_dmqb.bcast_message(
				pres_dmq_peer, body, 0, NULL, 1, &pres_dmq_content_type);
	}
	return 0;
}

/**
 * @brief extract presentity from json object
*/
presentity_t *pres_parse_json_presentity(srjson_t *in)
{

	int p_expires = 0, p_recv = 0;
	str p_domain = STR_NULL, p_user = STR_NULL, p_etag = STR_NULL,
		p_sender = STR_NULL, p_event_str = STR_NULL;
	srjson_t *p_it;
	pres_ev_t *p_event = NULL;
	presentity_t *presentity = NULL;

	LM_DBG("extracting presentity\n");

	for(p_it = in->child; p_it; p_it = p_it->next) {
		if(strcmp(p_it->string, "domain") == 0) {
			p_domain.s = p_it->valuestring;
			p_domain.len = strlen(p_it->valuestring);
		} else if(strcmp(p_it->string, "user") == 0) {
			p_user.s = p_it->valuestring;
			p_user.len = strlen(p_it->valuestring);
		} else if(strcmp(p_it->string, "etag") == 0) {
			p_etag.s = p_it->valuestring;
			p_etag.len = strlen(p_it->valuestring);
		} else if(strcmp(p_it->string, "expires") == 0) {
			p_expires = SRJSON_GET_INT(p_it);
		} else if(strcmp(p_it->string, "recv") == 0) {
			p_recv = SRJSON_GET_INT(p_it);
		} else if(strcmp(p_it->string, "sender") == 0) {
			p_sender.s = p_it->valuestring;
			p_sender.len = strlen(p_it->valuestring);
		} else if(strcmp(p_it->string, "event") == 0) {
			p_event_str.s = p_it->valuestring;
			p_event_str.len = strlen(p_it->valuestring);
			p_event = contains_event(&p_event_str, 0);
			if(!p_event) {
				LM_ERR("unsupported event %s\n", p_it->valuestring);
				return NULL;
			}
		} else {
			LM_WARN("unrecognized field [%s] in presentity json object"
					" - skipping\n",
					p_it->string);
		}
	}

	if(!p_event) {
		LM_ERR("presence event not found\n");
		return NULL;
	}

	LM_DBG("building presentity from domain: %.*s, user: %.*s, expires: %d, "
		   "event: %.*s, etag: %.*s, sender: %.*s",
			p_domain.len, p_domain.s, p_user.len, p_user.s, p_expires,
			p_event->name.len, p_event->name.s, p_etag.len, p_etag.s,
			p_sender.len, p_sender.s);

	presentity = new_presentity(
			&p_domain, &p_user, p_expires, p_event, &p_etag, &p_sender);

	if(!presentity)
		return NULL;

	if(p_recv > 0)
		presentity->received_time = p_recv;

	return presentity;
}

/**
 * @brief extract subscription from json object
*/
subs_t *pres_parse_json_subscription(srjson_t *in)
{
	subs_t subscription;
	str s_event_str = STR_NULL;
	srjson_t *s_it;

	memset(&subscription, 0, sizeof(subs_t));
	LM_DBG("extracting subscription\n");

	for(s_it = in->child; s_it; s_it = s_it->next) {
		if(strcmp(s_it->string, "pres_uri") == 0) {
			subscription.pres_uri.s = s_it->valuestring;
			subscription.pres_uri.len = strlen(s_it->valuestring);
		} else if(strcmp(s_it->string, "contact") == 0) {
			subscription.contact.s = s_it->valuestring;
			subscription.contact.len = strlen(s_it->valuestring);
		} else if(strcmp(s_it->string, "local_contact") == 0) {
			subscription.local_contact.s = s_it->valuestring;
			subscription.local_contact.len = strlen(s_it->valuestring);
		} else if(strcmp(s_it->string, "watcher_domain") == 0) {
			subscription.watcher_domain.s = s_it->valuestring;
			subscription.watcher_domain.len = strlen(s_it->valuestring);
		} else if(strcmp(s_it->string, "watcher_user") == 0) {
			subscription.watcher_user.s = s_it->valuestring;
			subscription.watcher_user.len = strlen(s_it->valuestring);
		} else if(strcmp(s_it->string, "from_domain") == 0) {
			subscription.from_domain.s = s_it->valuestring;
			subscription.from_domain.len = strlen(s_it->valuestring);
		} else if(strcmp(s_it->string, "from_user") == 0) {
			subscription.from_user.s = s_it->valuestring;
			subscription.from_user.len = strlen(s_it->valuestring);
		} else if(strcmp(s_it->string, "to_domain") == 0) {
			subscription.to_domain.s = s_it->valuestring;
			subscription.to_domain.len = strlen(s_it->valuestring);
		} else if(strcmp(s_it->string, "to_user") == 0) {
			subscription.to_user.s = s_it->valuestring;
			subscription.to_user.len = strlen(s_it->valuestring);
		} else if(strcmp(s_it->string, "from_tag") == 0) {
			subscription.from_tag.s = s_it->valuestring;
			subscription.from_tag.len = strlen(s_it->valuestring);
		} else if(strcmp(s_it->string, "to_tag") == 0) {
			subscription.to_tag.s = s_it->valuestring;
			subscription.to_tag.len = strlen(s_it->valuestring);
		} else if(strcmp(s_it->string, "user_agent") == 0) {
			subscription.user_agent.s = s_it->valuestring;
			subscription.user_agent.len = strlen(s_it->valuestring);
		} else if(strcmp(s_it->string, "callid") == 0) {
			subscription.callid.s = s_it->valuestring;
			subscription.callid.len = strlen(s_it->valuestring);
		} else if(strcmp(s_it->string, "reason") == 0) {
			subscription.reason.s = s_it->valuestring;
			subscription.reason.len = strlen(s_it->valuestring);
		} else if(strcmp(s_it->string, "socket_info") == 0) {
			subscription.sockinfo_str.s = s_it->valuestring;
			subscription.sockinfo_str.len = strlen(s_it->valuestring);
		} else if(strcmp(s_it->string, "record_route") == 0) {
			subscription.record_route.s = s_it->valuestring;
			subscription.record_route.len = strlen(s_it->valuestring);
		} else if(strcmp(s_it->string, "event_id") == 0) {
			subscription.event_id.s = s_it->valuestring;
			subscription.event_id.len = strlen(s_it->valuestring);
		} else if(strcmp(s_it->string, "local_cseq") == 0) {
			subscription.local_cseq = SRJSON_GET_INT(s_it);
		} else if(strcmp(s_it->string, "remote_cseq") == 0) {
			subscription.remote_cseq = SRJSON_GET_INT(s_it);
		} else if(strcmp(s_it->string, "expires") == 0) {
			subscription.expires = SRJSON_GET_INT(s_it);
		} else if(strcmp(s_it->string, "flags") == 0) {
			subscription.flags = SRJSON_GET_INT(s_it);
		} else if(strcmp(s_it->string, "status") == 0) {
			subscription.status = SRJSON_GET_INT(s_it);
		} else if(strcmp(s_it->string, "version") == 0) {
			subscription.version = SRJSON_GET_INT(s_it);
		} else if(strcmp(s_it->string, "updated") == 0) {
			subscription.updated = SRJSON_GET_INT(s_it);
		} else if(strcmp(s_it->string, "updated_winfo") == 0) {
			subscription.updated_winfo = SRJSON_GET_INT(s_it);
		} else if(strcmp(s_it->string, "recv") == 0) {
			subscription.received_time = SRJSON_GET_INT(s_it);
		} else if(strcmp(s_it->string, "event") == 0) {
			s_event_str.s = s_it->valuestring;
			s_event_str.len = strlen(s_it->valuestring);
			subscription.event = contains_event(&s_event_str, 0);
			if(!subscription.event) {
				LM_ERR("unsupported event %s\n", s_it->valuestring);
				return NULL;
			}
		} else {
			LM_WARN("unrecognized field [%s] in json object - skipping\n",
					s_it->string);
		}
	}

	if((pres_server_address.s) && (pres_server_address.len != 0)) {
		subscription.local_contact.s = pres_server_address.s;
		subscription.local_contact.len = pres_server_address.len;
	}

	if((pres_default_socket.s) && (pres_default_socket.len != 0)) {
		subscription.sockinfo_str.s = pres_default_socket.s;
		subscription.sockinfo_str.len = pres_default_socket.len;
	}

	return mem_copy_subs(&subscription, PKG_MEM_TYPE);
}

/**
* @brief presence dmq callback
*/
int pres_dmq_handle_msg(
		struct sip_msg *msg, peer_reponse_t *resp, dmq_node_t *node)
{
	int content_length = 0;
	str body = STR_NULL;
	srjson_doc_t jdoc;
	srjson_t *it = NULL;
	srjson_t *multi_it = NULL;
	presentity_t *presentity = NULL;
	subs_t *subscription = NULL;

	pres_dmq_action_t action = PRES_DMQ_NONE;

	/* received dmq message */
	LM_DBG("dmq message received\n");

	if(!pres_dmq_proc_init && pres_dmq_init_proc() < 0) {
		return 0;
	}

	*pres_dmq_recv = 1;
	srjson_InitDoc(&jdoc, NULL);

	if(!msg->content_length) {
		LM_ERR("no content length header found\n");
		goto invalid;
	}
	content_length = get_content_length(msg);
	if(!content_length) {
		LM_DBG("content length is 0\n");
		goto invalid;
	}

	if(get_body_str(msg, &body) < 0) {
		LM_ERR("unable to get body\n");
		goto error;
	}

	/* parse body */
	LM_DBG("body: %.*s\n", body.len, body.s);

	jdoc.buf = body;

	if(jdoc.root == NULL) {
		jdoc.root = srjson_Parse(&jdoc, jdoc.buf.s);
		if(jdoc.root == NULL) {
			LM_ERR("invalid json doc [[%s]]\n", jdoc.buf.s);
			goto invalid;
		}
	}

	if(jdoc.root->type != srjson_Object) {
		LM_ERR("dmq json doc is not an object\n");
		goto invalid;
	}

	if(jdoc.root->child != NULL && jdoc.root->child->type == srjson_Array
			&& strcmp(jdoc.root->child->string, "multi") == 0) {
		multi_it = jdoc.root->child->child;
	} else {
		multi_it = jdoc.root;
	}
	while(multi_it) {
		int t_new = 0, sent_reply = 0;
		str cur_etag = STR_NULL, p_body = STR_NULL, ruid = STR_NULL;
		char *sphere = NULL;
		if(presentity)
			pkg_free(presentity);
		if(subscription)
			pkg_free(subscription);
		presentity = NULL;
		subscription = NULL;
		action = PRES_DMQ_NONE;
		if(multi_it->type != srjson_Object) {
			LM_WARN("dmq json item is not an object - skipping\n");
			multi_it = multi_it->next;
			continue;
		}
		/* iterate over keys */
		for(it = multi_it->child; it; it = it->next) {
			LM_DBG("found field: %s\n", it->string);
			if(strcmp(it->string, "action") == 0) {
				action = SRJSON_GET_INT(it);
			} else if(strcmp(it->string, "presentity") == 0) {
				if(presentity != NULL) {
					action = PRES_DMQ_NONE;
					break;
				}
				presentity = pres_parse_json_presentity(it);
				if(!presentity) {
					LM_ERR("failed to construct presentity from json\n");
					action = PRES_DMQ_NONE;
					break;
				}
			} else if(strcmp(it->string, "subscription") == 0) {
				if(subscription != NULL) {
					action = PRES_DMQ_NONE;
					break;
				}
				subscription = pres_parse_json_subscription(it);
				if(!subscription) {
					LM_ERR("failed to construct subscription from json\n");
					action = PRES_DMQ_NONE;
					break;
				}
			} else if(strcmp(it->string, "t_new") == 0) {
				t_new = SRJSON_GET_INT(it);
			} else if(strcmp(it->string, "cur_etag") == 0) {
				cur_etag.s = it->valuestring;
				cur_etag.len = strlen(it->valuestring);
			} else if(strcmp(it->string, "sphere") == 0) {
				sphere = it->valuestring;
			} else if(strcmp(it->string, "ruid") == 0) {
				ruid.s = it->valuestring;
				ruid.len = strlen(it->valuestring);
			} else if(strcmp(it->string, "body") == 0) {
				p_body.s = it->valuestring;
				p_body.len = strlen(it->valuestring);
				if(p_body.len == 0) {
					p_body.s = NULL;
				}
			} else {
				LM_WARN("unrecognized field [%s] in dmq json object"
						" - skipping\n",
						it->string);
			}
		}

		switch(action) {
			case PRES_DMQ_UPDATE_PRESENTITY:
				if(presentity == NULL
						|| update_presentity(NULL, presentity, &p_body, t_new,
								   &sent_reply, sphere, &cur_etag, &ruid,
								   presentity->event->evp->type == EVENT_DIALOG
										   ? 0
										   : 1,
								   pres_skip_notify_dmq)
								   < 0) {
					goto error;
				}
				break;
			case PRES_DMQ_SYNC_PRESENTITY:
				*pres_dmq_recv = 0;
				if(pres_dmq_send_all_presentities(node) < 0) {
					goto error;
				}
				break;
			case PRES_DMQ_UPDATE_SUBSCRIPTION:
				if(subscription == NULL
						|| replace_subscription(subscription) < 0) {
					goto error;
				}
				break;
			case PRES_DMQ_SYNC_SUBSCRIPTION:
				*pres_dmq_recv = 0;
				if(pres_dmq_send_all_subscriptions(node) < 0) {
					goto error;
				}
				break;
			case PRES_DMQ_NONE:
				break;
		}
		multi_it = multi_it->next;
	}

	resp->reason = pres_dmq_200_rpl;
	resp->resp_code = 200;
	goto cleanup;

invalid:
	resp->reason = pres_dmq_400_rpl;
	resp->resp_code = 400;
	goto cleanup;

error:
	resp->reason = pres_dmq_500_rpl;
	resp->resp_code = 500;

cleanup:
	*pres_dmq_recv = 0;
	srjson_DestroyDoc(&jdoc);
	if(presentity)
		pkg_free(presentity);
	if(subscription)
		pkg_free(subscription);

	return 0;
}


int pres_dmq_request_method_sync(int action, dmq_node_t *dmq_node)
{
	srjson_doc_t jdoc;

	LM_DBG("requesting sync from dmq peers\n");

	srjson_InitDoc(&jdoc, NULL);

	jdoc.root = srjson_CreateObject(&jdoc);
	if(jdoc.root == NULL) {
		LM_ERR("cannot create json root\n");
		goto error;
	}

	srjson_AddNumberToObject(&jdoc, jdoc.root, "action", action);
	jdoc.buf.s = srjson_PrintUnformatted(&jdoc, jdoc.root);
	if(jdoc.buf.s == NULL) {
		LM_ERR("unable to serialize data\n");
		goto error;
	}
	jdoc.buf.len = strlen(jdoc.buf.s);
	LM_DBG("sending serialized data %.*s\n", jdoc.buf.len, jdoc.buf.s);
	if(pres_dmq_send(&jdoc.buf, dmq_node) != 0) {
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


int pres_dmq_request_sync(dmq_node_t *dmq_node)
{
	if(pres_enable_pres_dmq > 0 && pres_enable_pres_sync_dmq > 0) {
		if(pres_dmq_request_method_sync(PRES_DMQ_SYNC_PRESENTITY, dmq_node)
				!= 0) {
			LM_ERR("cannot send presence sync request\n");
			return -1;
		}
	}
	if(pres_enable_subs_dmq > 0 && pres_enable_subs_sync_dmq > 0) {
		if(pres_dmq_request_method_sync(PRES_DMQ_SYNC_SUBSCRIPTION, dmq_node)
				!= 0) {
			LM_ERR("cannot send subscription sync request\n");
			return -1;
		}
	}
	return 0;
}


int pres_dmq_build_json_presentity(srjson_doc_t jdoc, srjson_t *jobj,
		presentity_t *presentity, str *body, int t_new, str *cur_etag,
		char *sphere, str *ruid)
{
	srjson_t *p_json;
	int res = 97; // initial structure {"action":,"presentity":{...}}

	// action
	srjson_AddNumberToObject(&jdoc, jobj, "action", PRES_DMQ_UPDATE_PRESENTITY);
	res += snprintf(NULL, 0, "%d", PRES_DMQ_UPDATE_PRESENTITY);

	// presentity
	p_json = srjson_CreateObject(&jdoc);
	srjson_AddStrToObject(&jdoc, p_json, "domain", presentity->domain.s,
			presentity->domain.len);
	res += presentity->domain.len;
	srjson_AddStrToObject(
			&jdoc, p_json, "user", presentity->user.s, presentity->user.len);
	res += presentity->user.len;
	srjson_AddStrToObject(
			&jdoc, p_json, "etag", presentity->etag.s, presentity->etag.len);
	res += presentity->etag.len;
	srjson_AddNumberToObject(&jdoc, p_json, "expires", presentity->expires);
	res += snprintf(NULL, 0, "%.0lf", (double)presentity->expires);
	srjson_AddNumberToObject(&jdoc, p_json, "recv", presentity->received_time);
	res += snprintf(NULL, 0, "%.0lf", (double)presentity->received_time);
	if(presentity->sender) {
		srjson_AddStrToObject(&jdoc, p_json, "sender", presentity->sender->s,
				presentity->sender->len);
		res += 12 + presentity->sender->len;
	}
	srjson_AddStrToObject(&jdoc, p_json, "event", presentity->event->name.s,
			presentity->event->name.len);
	res += presentity->event->name.len;
	srjson_AddItemToObject(&jdoc, jobj, "presentity", p_json);
	// t_new
	srjson_AddNumberToObject(&jdoc, jobj, "t_new", t_new);
	res += snprintf(NULL, 0, "%d", t_new);
	// cur_etag
	if(cur_etag) {
		srjson_AddStrToObject(
				&jdoc, jobj, "cur_etag", cur_etag->s, cur_etag->len);
		res += 14 + cur_etag->len;
	}
	// sphere
	if(sphere) {
		srjson_AddStringToObject(&jdoc, jobj, "sphere", sphere);
		res += 12 + snprintf(NULL, 0, "%s", sphere);
	}
	// ruid
	if(ruid) {
		srjson_AddStrToObject(&jdoc, jobj, "ruid", ruid->s, ruid->len);
		res += 10 + ruid->len;
	}
	// body
	if(body && body->s) {
		srjson_AddStrToObject(&jdoc, jobj, "body", body->s, body->len);
		res += 10 + body->len;
	}

	return res;
}


int pres_dmq_replicate_presentity(presentity_t *presentity, str *body,
		int t_new, str *cur_etag, char *sphere, str *ruid, dmq_node_t *node)
{
	srjson_doc_t jdoc;

	if(!pres_dmq_proc_init && pres_dmq_init_proc() < 0) {
		return -1;
	}

	if(*pres_dmq_recv) {
		return 0;
	}

	srjson_InitDoc(&jdoc, NULL);

	jdoc.root = srjson_CreateObject(&jdoc);
	if(jdoc.root == NULL) {
		LM_ERR("cannot create json root\n");
		goto error;
	}

	LM_DBG("replicating presentity record - old etag %.*s, new etag %.*s, ruid "
		   "%.*s\n",
			presentity->etag.len, presentity->etag.s, cur_etag->len,
			cur_etag->s, ruid->len, ruid->s);

	pres_dmq_build_json_presentity(
			jdoc, jdoc.root, presentity, body, t_new, cur_etag, sphere, ruid);

	jdoc.buf.s = srjson_PrintUnformatted(&jdoc, jdoc.root);
	if(jdoc.buf.s == NULL) {
		LM_ERR("unable to serialize data\n");
		goto error;
	}
	jdoc.buf.len = strlen(jdoc.buf.s);

	LM_DBG("sending serialized data %.*s\n", jdoc.buf.len, jdoc.buf.s);
	if(pres_dmq_send(&jdoc.buf, node) != 0) {
		LM_ERR("unable to send dmq message\n");
		goto error;
	}

	jdoc.free_fn(jdoc.buf.s);
	jdoc.buf.s = NULL;
	srjson_DestroyDoc(&jdoc);
	return 0;

error:
	LM_ERR("presentity replication failed\n");
	if(jdoc.buf.s != NULL) {
		jdoc.free_fn(jdoc.buf.s);
		jdoc.buf.s = NULL;
	}
	srjson_DestroyDoc(&jdoc);
	return -1;
}


int pres_dmq_build_json_subscription(
		srjson_doc_t jdoc, srjson_t *jobj, subs_t *subscription)
{
	srjson_t *s_json;
	int res = 386; // initial structure {"action":,"subscription":{...}}

	// action
	srjson_AddNumberToObject(
			&jdoc, jobj, "action", PRES_DMQ_UPDATE_SUBSCRIPTION);
	res += snprintf(NULL, 0, "%d", PRES_DMQ_UPDATE_SUBSCRIPTION);
	// subscription
	s_json = srjson_CreateObject(&jdoc);
	srjson_AddStrToObject(&jdoc, s_json, "pres_uri", subscription->pres_uri.s,
			subscription->pres_uri.len);
	res += subscription->pres_uri.len;
	srjson_AddStrToObject(&jdoc, s_json, "contact", subscription->contact.s,
			subscription->contact.len);
	res += subscription->contact.len;
	srjson_AddStrToObject(&jdoc, s_json, "local_contact",
			subscription->local_contact.s, subscription->local_contact.len);
	res += subscription->local_contact.len;
	srjson_AddStrToObject(&jdoc, s_json, "watcher_domain",
			subscription->watcher_domain.s, subscription->watcher_domain.len);
	res += subscription->watcher_domain.len;
	srjson_AddStrToObject(&jdoc, s_json, "watcher_user",
			subscription->watcher_user.s, subscription->watcher_user.len);
	res += subscription->watcher_user.len;
	srjson_AddStrToObject(&jdoc, s_json, "from_domain",
			subscription->from_domain.s, subscription->from_domain.len);
	res += subscription->from_domain.len;
	srjson_AddStrToObject(&jdoc, s_json, "from_user", subscription->from_user.s,
			subscription->from_user.len);
	res += subscription->from_user.len;
	srjson_AddStrToObject(&jdoc, s_json, "to_domain", subscription->to_domain.s,
			subscription->to_domain.len);
	res += subscription->to_domain.len;
	srjson_AddStrToObject(&jdoc, s_json, "to_user", subscription->to_user.s,
			subscription->to_user.len);
	res += subscription->to_user.len;
	srjson_AddStrToObject(&jdoc, s_json, "from_tag", subscription->from_tag.s,
			subscription->from_tag.len);
	res += subscription->from_tag.len;
	srjson_AddStrToObject(&jdoc, s_json, "to_tag", subscription->to_tag.s,
			subscription->to_tag.len);
	res += subscription->to_tag.len;
	srjson_AddStrToObject(&jdoc, s_json, "user_agent",
			subscription->user_agent.s, subscription->user_agent.len);
	res += subscription->user_agent.len;
	srjson_AddStrToObject(&jdoc, s_json, "callid", subscription->callid.s,
			subscription->callid.len);
	res += subscription->callid.len;
	srjson_AddStrToObject(&jdoc, s_json, "reason", subscription->reason.s,
			subscription->reason.len);
	res += subscription->reason.len;
	srjson_AddStrToObject(&jdoc, s_json, "socket_info",
			subscription->sockinfo_str.s, subscription->sockinfo_str.len);
	res += subscription->sockinfo_str.len;
	srjson_AddStrToObject(&jdoc, s_json, "record_route",
			subscription->record_route.s, subscription->record_route.len);
	res += subscription->record_route.len;
	srjson_AddStrToObject(&jdoc, s_json, "event_id", subscription->event_id.s,
			subscription->event_id.len);
	res += subscription->event_id.len;
	if(subscription->event) {
		srjson_AddStrToObject(&jdoc, s_json, "event",
				subscription->event->name.s, subscription->event->name.len);
		res += 11 + subscription->event->name.len; // "event":"", + name.len
	}
	srjson_AddNumberToObject(
			&jdoc, s_json, "local_cseq", subscription->local_cseq);
	res += snprintf(NULL, 0, "%u", subscription->local_cseq);
	srjson_AddNumberToObject(
			&jdoc, s_json, "remote_cseq", subscription->remote_cseq);
	res += snprintf(NULL, 0, "%u", subscription->remote_cseq);
	if(subscription->expires != 0
			&& subscription->expires < ksr_time_sint(NULL, NULL)) {
		srjson_AddNumberToObject(&jdoc, s_json, "expires",
				subscription->expires + ksr_time_sint(NULL, NULL));
		res += snprintf(NULL, 0, "%u",
				subscription->expires + ksr_time_sint(NULL, NULL));
	} else {
		srjson_AddNumberToObject(
				&jdoc, s_json, "expires", subscription->expires);
		res += snprintf(NULL, 0, "%u", subscription->expires);
	}
	srjson_AddNumberToObject(&jdoc, s_json, "flags", subscription->flags);
	res += snprintf(NULL, 0, "%d", subscription->flags);
	srjson_AddNumberToObject(&jdoc, s_json, "status", subscription->status);
	res += snprintf(NULL, 0, "%u", subscription->status);
	srjson_AddNumberToObject(&jdoc, s_json, "version", subscription->version);
	res += snprintf(NULL, 0, "%d", subscription->version);
	srjson_AddNumberToObject(&jdoc, s_json, "updated", subscription->updated);
	res += snprintf(NULL, 0, "%d", subscription->updated);
	srjson_AddNumberToObject(
			&jdoc, s_json, "updated_winfo", subscription->updated_winfo);
	res += snprintf(NULL, 0, "%d", subscription->updated_winfo);
	srjson_AddNumberToObject(
			&jdoc, s_json, "recv", subscription->received_time);
	res += snprintf(NULL, 0, "%d", subscription->received_time);

	srjson_AddItemToObject(&jdoc, jobj, "subscription", s_json);

	return res;
}


int pres_dmq_replicate_subscription(subs_t *subscription, dmq_node_t *node)
{
	srjson_doc_t jdoc;

	LM_DBG("replicating subscription record - pres_uri %.*s, watcher_user "
		   "%.*s, watcher_domain %.*s\n",
			subscription->pres_uri.len, subscription->pres_uri.s,
			subscription->watcher_user.len, subscription->watcher_user.s,
			subscription->watcher_domain.len, subscription->watcher_domain.s);

	if(!pres_dmq_proc_init && pres_dmq_init_proc() < 0) {
		return -1;
	}

	if(*pres_dmq_recv) {
		return 0;
	}

	srjson_InitDoc(&jdoc, NULL);

	jdoc.root = srjson_CreateObject(&jdoc);
	if(jdoc.root == NULL) {
		LM_ERR("cannot create json root\n");
		goto error;
	}

	pres_dmq_build_json_subscription(jdoc, jdoc.root, subscription);

	jdoc.buf.s = srjson_PrintUnformatted(&jdoc, jdoc.root);
	if(jdoc.buf.s == NULL) {
		LM_ERR("unable to serialize data\n");
		goto error;
	}
	jdoc.buf.len = strlen(jdoc.buf.s);

	LM_DBG("sending serialized data %.*s\n", jdoc.buf.len, jdoc.buf.s);
	if(pres_dmq_send(&jdoc.buf, node) != 0) {
		LM_ERR("unable to send dmq message\n");
		goto error;
	}

	jdoc.free_fn(jdoc.buf.s);
	jdoc.buf.s = NULL;
	srjson_DestroyDoc(&jdoc);
	return 0;

error:
	LM_ERR("subscription replication failed\n");
	if(jdoc.buf.s != NULL) {
		jdoc.free_fn(jdoc.buf.s);
		jdoc.buf.s = NULL;
	}
	srjson_DestroyDoc(&jdoc);
	return -1;
}


/* send the batched items as one dmq message and start a new batch */
static int pres_dmq_send_batch(
		srjson_doc_t *jdoc, srjson_t **arr, dmq_node_t *dmq_node)
{
	int ret = 0;

	jdoc->buf.s = srjson_PrintUnformatted(jdoc, jdoc->root);
	if(jdoc->buf.s == NULL) {
		LM_ERR("unable to serialize data\n");
		ret = -1;
	} else {
		jdoc->buf.len = strlen(jdoc->buf.s);
		LM_DBG("sending serialized data %.*s\n", jdoc->buf.len, jdoc->buf.s);
		if(pres_dmq_send(&jdoc->buf, dmq_node) != 0) {
			LM_ERR("unable to send dmq message\n");
			ret = -1;
		}
		jdoc->free_fn(jdoc->buf.s);
		jdoc->buf.s = NULL;
	}
	srjson_DestroyDoc(jdoc);
	srjson_InitDoc(jdoc, NULL);
	jdoc->root = srjson_CreateObject(jdoc);
	*arr = srjson_CreateArray(jdoc);
	if(jdoc->root == NULL || *arr == NULL) {
		LM_ERR("cannot create json root\n");
		ret = -1;
	} else {
		srjson_AddItemToObject(jdoc, jdoc->root, "multi", *arr);
	}
	return ret;
}

static str pres_dmq_all = str_init("all");

/* pacing is on only when both batch_size and batch_usleep are set */
static int pres_dmq_pacing(void)
{
	return pres_dmq_batch_size > 0 && pres_dmq_batch_usleep > 0;
}

/* sleep batch_usleep after each batch_size messages, between hash slots */
static void pres_dmq_dump_pace(int n, int *paced, int *pauses)
{
	if(!pres_dmq_pacing() || n - *paced < pres_dmq_batch_size) {
		return;
	}
	*paced = n;
	(*pauses)++;
	sleep_us(pres_dmq_batch_usleep);
}


int pres_dmq_cache_send_all_presentities(dmq_node_t *dmq_node)
{
	int i;
	int n = 0;
	int p = 0;
	int items = 0;
	int paced = 0;
	int pauses = 0;
	int buf_size = 12; // initial structure {"multi":[...]}
	time_t start = time(NULL);
	str *to = (dmq_node) ? &dmq_node->orig_uri : &pres_dmq_all;
	ps_ptable_t *ps_ptable = NULL;
	ps_presentity_t *ptn = NULL;
	presentity_t *presentity = NULL;
	str pempty = str_init("");
	pres_ev_t *ev;
	srjson_doc_t jdoc;
	srjson_t *p_arr;
	srjson_t *p_json;

	LM_DBG("send_all_presentities from cache started\n");

	ps_ptable = ps_ptable_get();
	if(ps_ptable == NULL) {
		LM_ERR("can't find presence table\n");
		return -1;
	}

	if(pres_dmq_batch_msg_pres > 1) {
		srjson_InitDoc(&jdoc, NULL);

		jdoc.root = srjson_CreateObject(&jdoc);
		p_arr = srjson_CreateArray(&jdoc);
		if(jdoc.root == NULL || p_arr == NULL) {
			LM_ERR("cannot create json root\n");
			goto error;
		}
		srjson_AddItemToObject(&jdoc, jdoc.root, "multi", p_arr);
	}

	for(i = 0; i < ps_ptable->ssize; i++) {
		lock_get(&ps_ptable->slots[i].lock);
		ptn = ps_ptable->slots[i].plist;
		while(ptn != NULL) {
			ev = contains_event(&ptn->event, NULL);
			presentity = new_presentity(&ptn->domain, &ptn->user,
					ptn->expires - ptn->received_time, ev, &ptn->etag,
					(ptn->sender.s) ? &ptn->sender : NULL);
			if(presentity != NULL) {
				presentity->priority = ptn->priority;
				presentity->received_time = ptn->received_time;

				if(pres_dmq_batch_msg_pres > 1) {
					p_json = srjson_CreateObject(&jdoc);
					if(p_json == NULL) {
						LM_ERR("cannot create json root\n");
						pkg_free(presentity);
						lock_release(&ps_ptable->slots[i].lock);
						goto error;
					}

					buf_size += pres_dmq_build_json_presentity(jdoc, p_json,
							presentity, (ptn->body.s) ? &ptn->body : &pempty, 1,
							&pempty, NULL,
							(ptn->ruid.s) ? &ptn->ruid : &pempty);

					srjson_AddItemToArray(&jdoc, p_arr, p_json);
					p++;

					if(p >= pres_dmq_batch_msg_pres
							|| (pres_dmq_batch_msg_size > 0
									&& buf_size > pres_dmq_batch_msg_size)) {
						if(pres_dmq_send_batch(&jdoc, &p_arr, dmq_node) < 0) {
							pkg_free(presentity);
							lock_release(&ps_ptable->slots[i].lock);
							goto error;
						}
						p = 0;
						buf_size = 12; // initial structure {"multi":[...]}
						n++;
					}
				} else {
					pres_dmq_replicate_presentity(presentity,
							(ptn->body.s) ? &ptn->body : &pempty, 1, &pempty,
							NULL, (ptn->ruid.s) ? &ptn->ruid : &pempty,
							dmq_node);
					n++;
				}
				pkg_free(presentity);
				items++;
			}
			ptn = ptn->next;
		}
		lock_release(&ps_ptable->slots[i].lock);
		pres_dmq_dump_pace(n, &paced, &pauses);
	}

	if(pres_dmq_batch_msg_pres > 1) {
		if(p > 0) {
			if(pres_dmq_send_batch(&jdoc, &p_arr, dmq_node) < 0) {
				goto error;
			}
			n++;
		}
		srjson_DestroyDoc(&jdoc);
	}
	if(pres_dmq_pacing()) {
		LM_NOTICE("dmq dump to %.*s done: %d presentities in %d messages, %d "
				  "pauses, %d s\n",
				to->len, to->s, items, n, pauses, (int)(time(NULL) - start));
	}
	return 0;

error:
	if(jdoc.buf.s != NULL) {
		jdoc.free_fn(jdoc.buf.s);
		jdoc.buf.s = NULL;
	}
	srjson_DestroyDoc(&jdoc);
	return -1;
}


int pres_dmq_send_all_presentities(dmq_node_t *dmq_node)
{
	if(publ_cache_mode == PS_PCACHE_RECORD) {
		return pres_dmq_cache_send_all_presentities(dmq_node);
	} else {
		// not implemented for db mode
		return 0;
	}
}


int pres_dmq_cache_send_all_subscriptions(dmq_node_t *dmq_node)
{
	int i;
	int n = 0;
	int sn = 0;
	int items = 0;
	int paced = 0;
	int pauses = 0;
	int buf_size = 12; // initial structure {"multi":[...]}
	time_t start = time(NULL);
	str *to = (dmq_node) ? &dmq_node->orig_uri : &pres_dmq_all;
	subs_t *s = NULL;
	srjson_doc_t jdoc;
	srjson_t *s_arr;
	srjson_t *s_json;

	LM_DBG("send_all_subscriptions from cache started\n");
	if(pres_dmq_batch_msg_subs > 1) {
		srjson_InitDoc(&jdoc, NULL);

		jdoc.root = srjson_CreateObject(&jdoc);
		s_arr = srjson_CreateArray(&jdoc);
		if(jdoc.root == NULL || s_arr == NULL) {
			LM_ERR("cannot create json root\n");
			goto error;
		}
		srjson_AddItemToObject(&jdoc, jdoc.root, "multi", s_arr);
	}

	for(i = 0; i < shtable_size; i++) {
		lock_get(&subs_htable[i].lock);

		s = subs_htable[i].entries->next;

		while(s) {
			LM_DBG("send_all_subscriptions found subs to pres_uri %.*s with "
				   "callid %.*s\n",
					s->pres_uri.len, s->pres_uri.s, s->callid.len, s->callid.s);
			if(pres_dmq_batch_msg_subs > 1) {
				s_json = srjson_CreateObject(&jdoc);
				if(s_json == NULL) {
					LM_ERR("cannot create json root\n");
					lock_release(&subs_htable[i].lock);
					goto error;
				}

				buf_size += pres_dmq_build_json_subscription(jdoc, s_json, s);

				srjson_AddItemToArray(&jdoc, s_arr, s_json);
				sn++;

				if(sn >= pres_dmq_batch_msg_subs
						|| (pres_dmq_batch_msg_size > 0
								&& buf_size > pres_dmq_batch_msg_size)) {
					if(pres_dmq_send_batch(&jdoc, &s_arr, dmq_node) < 0) {
						lock_release(&subs_htable[i].lock);
						goto error;
					}
					sn = 0;
					buf_size = 12; // initial structure {"multi":[...]}
					n++;
				}
			} else {
				pres_dmq_replicate_subscription(s, dmq_node);
				n++;
			}
			items++;
			s = s->next;
		}

		lock_release(&subs_htable[i].lock);
		pres_dmq_dump_pace(n, &paced, &pauses);
	}

	if(pres_dmq_batch_msg_subs > 1) {
		if(sn > 0) {
			if(pres_dmq_send_batch(&jdoc, &s_arr, dmq_node) < 0) {
				goto error;
			}
			n++;
		}
		srjson_DestroyDoc(&jdoc);
	}
	if(pres_dmq_pacing()) {
		LM_NOTICE("dmq dump to %.*s done: %d subscriptions in %d messages, %d "
				  "pauses, %d s\n",
				to->len, to->s, items, n, pauses, (int)(time(NULL) - start));
	}
	return 0;

error:
	if(jdoc.buf.s != NULL) {
		jdoc.free_fn(jdoc.buf.s);
		jdoc.buf.s = NULL;
	}
	srjson_DestroyDoc(&jdoc);
	return -1;
}


int pres_dmq_send_all_subscriptions(dmq_node_t *dmq_node)
{
	if(pres_subs_dbmode != DB_ONLY) {
		return pres_dmq_cache_send_all_subscriptions(dmq_node);
	} else {
		// not implemented for db mode
		return 0;
	}
}
