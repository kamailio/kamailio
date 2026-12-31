/**
 *
 * Copyright (C) 2013 Charles Chance (Sipcentric Ltd)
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


#include "../../core/globals.h"
#include "ht_dmq.h"
#include "ht_api.h"

/* upper limit for one sync message body, as in dmq_usrloc */
#define HT_DMQ_SYNC_MSG_SIZE_MAX 60000
/* room left for the SIP headers of the KDMQ request */
#define HT_DMQ_SYNC_MSG_HDR_ROOM 2048

typedef struct _ht_dmq_repdata
{
	int action;
	str htname;
	str cname;
	int type;
	int intval;
	str strval;
	int expire;
} ht_dmq_repdata_t;

typedef struct _ht_dmq_jdoc_cell_group
{
	int count;
	int size;
	srjson_doc_t jdoc;
	srjson_t *jdoc_cells;
} ht_dmq_jdoc_cell_group_t;

static str ht_dmq_content_type = str_init("application/json");
static str dmq_200_rpl = str_init("OK");
static str dmq_400_rpl = str_init("Bad Request");
static str dmq_500_rpl = str_init("Server Internal Error");
static int dmq_cell_group_empty_size = 12; // {"cells":[]}
static int dmq_cell_group_max_size = HT_DMQ_SYNC_MSG_SIZE_MAX;
static ht_dmq_jdoc_cell_group_t ht_dmq_jdoc_cell_group;
extern int ht_dmq_init_sync;
extern int ht_dmq_sync_msg_size;
extern str ht_dmq_peer_id;

dmq_api_t ht_dmqb;
dmq_peer_t *ht_dmq_peer = NULL;

int ht_dmq_send(str *body, dmq_node_t *node);
int ht_dmq_send_sync(dmq_node_t *node, str *htname);
int ht_dmq_handle_sync(srjson_doc_t *jdoc);

typedef enum ht_dmq_value_type
{
	HT_DMQ_VAL_NONE = 0,
	HT_DMQ_VAL_STR,
	HT_DMQ_VAL_INT
} ht_dmq_value_type_t;

static inline int ht_dmq_json_get_str(srjson_t *it, str *out, const char *fname)
{
	if(it == NULL || out == NULL) {
		LM_ERR("invalid parameters for json string extraction\n");
		return -1;
	}
	if(it->type != srjson_String || it->valuestring == NULL) {
		LM_ERR("missing string value for json field [%s]\n", fname);
		return -1;
	}
	out->s = it->valuestring;
	out->len = strlen(out->s);
	return 0;
}

/* Parse a strval/intval field into val, rejecting duplicate value fields that
 * would overwrite the other member of the int_str union. */
static inline int ht_dmq_json_get_value(srjson_t *it,
		ht_dmq_value_type_t *got_val, int_str *val,
		ht_dmq_value_type_t value_type)
{
	if(*got_val != HT_DMQ_VAL_NONE) {
		LM_ERR("multiple value fields in json object\n");
		return -1;
	}
	if(value_type == HT_DMQ_VAL_STR) {
		if(ht_dmq_json_get_str(it, &val->s, "strval") < 0)
			return -1;
		*got_val = HT_DMQ_VAL_STR;
	} else if(value_type == HT_DMQ_VAL_INT) {
		if(it->type != srjson_Number) {
			LM_ERR("invalid number value for json field [intval]\n");
			return -1;
		}
		val->n = SRJSON_GET_INT(it);
		*got_val = HT_DMQ_VAL_INT;
	} else {
		LM_ERR("invalid htable DMQ value type\n");
		return -1;
	}
	return 0;
}

static inline int ht_dmq_val_matches_type(ht_dmq_value_type_t got_val, int type)
{
	if(got_val == HT_DMQ_VAL_NONE)
		return 0;
	return ((type & AVP_VAL_STR) != 0) ? (got_val == HT_DMQ_VAL_STR)
									   : (got_val == HT_DMQ_VAL_INT);
}

static inline int ht_dmq_val_matches_action(
		ht_dmq_action_t action, ht_dmq_value_type_t got_val, int type)
{
	if(action == HT_DMQ_RM_CELL_RE || action == HT_DMQ_RM_CELL_SW) {
		return (type & AVP_VAL_STR) && got_val == HT_DMQ_VAL_STR;
	}
	return ht_dmq_val_matches_type(got_val, type);
}

static int ht_dmq_cell_group_init(void)
{

	if(ht_dmq_jdoc_cell_group.jdoc.root)
		return 0; // already initialised

	ht_dmq_jdoc_cell_group.count = 0;
	ht_dmq_jdoc_cell_group.size = dmq_cell_group_empty_size;

	srjson_InitDoc(&ht_dmq_jdoc_cell_group.jdoc, NULL);

	ht_dmq_jdoc_cell_group.jdoc.root =
			srjson_CreateObject(&ht_dmq_jdoc_cell_group.jdoc);
	if(ht_dmq_jdoc_cell_group.jdoc.root == NULL) {
		LM_ERR("cannot create json root object! \n");
		return -1;
	}

	ht_dmq_jdoc_cell_group.jdoc_cells =
			srjson_CreateArray(&ht_dmq_jdoc_cell_group.jdoc);
	if(ht_dmq_jdoc_cell_group.jdoc_cells == NULL) {
		LM_ERR("cannot create json cells array! \n");
		srjson_DestroyDoc(&ht_dmq_jdoc_cell_group.jdoc);
		return -1;
	}

	return 0;
}

static int ht_dmq_cell_group_write(str *htname, ht_cell_t *ptr)
{

	// jsonify cell and add to array

	str tmp;
	uint64_t lmv;
	int lmlen;
	srjson_doc_t *jdoc = &ht_dmq_jdoc_cell_group.jdoc;
	srjson_t *jdoc_cells = ht_dmq_jdoc_cell_group.jdoc_cells;
	srjson_t *jdoc_cell = srjson_CreateObject(jdoc);

	if(!jdoc_cell) {
		LM_ERR("cannot create cell json root\n");
		return -1;
	}

	// add json overhead
	if(ptr->flags & AVP_VAL_STR) {
		ht_dmq_jdoc_cell_group.size +=
				54; // {"htname":"","cname":"","type":,"strval":"","expire":}
	} else {
		ht_dmq_jdoc_cell_group.size +=
				52; // {"htname":"","cname":"","type":,"intval":,"expire":}
	}

	srjson_AddStrToObject(jdoc, jdoc_cell, "htname", htname->s, htname->len);
	ht_dmq_jdoc_cell_group.size += htname->len;

	srjson_AddStrToObject(jdoc, jdoc_cell, "cname", ptr->name.s, ptr->name.len);
	ht_dmq_jdoc_cell_group.size += ptr->name.len;

	if(ptr->flags & AVP_VAL_STR) {
		srjson_AddNumberToObject(jdoc, jdoc_cell, "type", AVP_VAL_STR);
		ht_dmq_jdoc_cell_group.size += 1;
		srjson_AddStrToObject(
				jdoc, jdoc_cell, "strval", ptr->value.s.s, ptr->value.s.len);
		ht_dmq_jdoc_cell_group.size += ptr->value.s.len;
	} else {
		srjson_AddNumberToObject(jdoc, jdoc_cell, "type", 0);
		ht_dmq_jdoc_cell_group.size += 1;
		srjson_AddNumberToObject(jdoc, jdoc_cell, "intval", ptr->value.n);
		tmp.s = sint2str((long)ptr->value.n, &tmp.len);
		ht_dmq_jdoc_cell_group.size += tmp.len;
	}

	srjson_AddNumberToObject(jdoc, jdoc_cell, "expire", ptr->expire);
	tmp.s = sint2str((long)ptr->expire, &tmp.len);
	ht_dmq_jdoc_cell_group.size += tmp.len;

	/* per-cell timestamp */
	if(ptr->last_modified > 0) {
		srjson_AddNumberToObject(
				jdoc, jdoc_cell, "last_modified", ptr->last_modified);
		/* count digits without truncating the 64-bit value */
		lmv = ptr->last_modified;
		lmlen = 1;
		while(lmv >= 10) {
			lmv /= 10;
			lmlen++;
		}
		ht_dmq_jdoc_cell_group.size += 17 + lmlen; // ,"last_modified":
	}

	srjson_AddItemToArray(jdoc, jdoc_cells, jdoc_cell);

	ht_dmq_jdoc_cell_group.count++;

	return 0;
}

static int ht_dmq_cell_group_flush(dmq_node_t *node)
{

	srjson_doc_t *jdoc = &ht_dmq_jdoc_cell_group.jdoc;
	srjson_t *jdoc_cells = ht_dmq_jdoc_cell_group.jdoc_cells;
	int ret = 0;

	srjson_AddItemToObject(jdoc, jdoc->root, "cells", jdoc_cells);

	LM_DBG("jdoc size[%d]\n", ht_dmq_jdoc_cell_group.size);
	jdoc->buf.s = srjson_PrintUnformatted(jdoc, jdoc->root);
	if(jdoc->buf.s == NULL) {
		LM_ERR("unable to serialize data\n");
		ret = -1;
		goto cleanup;
	}
	jdoc->buf.len = strlen(jdoc->buf.s);

	LM_DBG("sending serialized data %.*s\n", jdoc->buf.len, jdoc->buf.s);
	if(ht_dmq_send(&jdoc->buf, node) != 0) {
		LM_ERR("unable to send data\n");
		ret = -1;
	}

cleanup:

	srjson_DeleteItemFromObject(jdoc, jdoc->root, "cells");
	ht_dmq_jdoc_cell_group.count = 0;
	ht_dmq_jdoc_cell_group.size = dmq_cell_group_empty_size;

	if(jdoc->buf.s != NULL) {
		jdoc->free_fn(jdoc->buf.s);
		jdoc->buf.s = NULL;
	}

	ht_dmq_jdoc_cell_group.jdoc_cells =
			srjson_CreateArray(&ht_dmq_jdoc_cell_group.jdoc);
	if(ht_dmq_jdoc_cell_group.jdoc_cells == NULL) {
		LM_ERR("cannot re-create json cells array! \n");
		ret = -1;
	}

	return ret;
}

static void ht_dmq_cell_group_destroy()
{

	srjson_doc_t *jdoc = &ht_dmq_jdoc_cell_group.jdoc;

	if(jdoc->buf.s != NULL) {
		jdoc->free_fn(jdoc->buf.s);
		jdoc->buf.s = NULL;
	}
	srjson_DestroyDoc(jdoc);
}

/**
 * @brief add notification peer
 */
int ht_dmq_initialize()
{
	dmq_peer_t not_peer;

	/* size of the sync message body: by default derived from the core
	 * msg_recv_max_size, so that peers using the same value accept it */
	if(ht_dmq_sync_msg_size <= 0) {
		dmq_cell_group_max_size =
				ksr_msg_recv_max_size - HT_DMQ_SYNC_MSG_HDR_ROOM;
	} else {
		dmq_cell_group_max_size = ht_dmq_sync_msg_size;
		if(dmq_cell_group_max_size
				> ksr_msg_recv_max_size - HT_DMQ_SYNC_MSG_HDR_ROOM) {
			LM_WARN("dmq_sync_msg_size [%d] is close to or above"
					" msg_recv_max_size [%d] - peers may drop sync messages"
					" received over UDP\n",
					dmq_cell_group_max_size, ksr_msg_recv_max_size);
		}
	}
	if(dmq_cell_group_max_size > HT_DMQ_SYNC_MSG_SIZE_MAX) {
		dmq_cell_group_max_size = HT_DMQ_SYNC_MSG_SIZE_MAX;
	}
	if(dmq_cell_group_max_size <= dmq_cell_group_empty_size) {
		/* each item is sent in its own message */
		dmq_cell_group_max_size = dmq_cell_group_empty_size + 1;
	}
	LM_DBG("dmq sync message size set to [%d]\n", dmq_cell_group_max_size);

	/* load the DMQ API */
	if(dmq_load_api(&ht_dmqb) != 0) {
		LM_ERR("cannot load dmq api\n");
		return -1;
	} else {
		LM_DBG("loaded dmq api\n");
	}

	not_peer.callback = ht_dmq_handle_msg;
	not_peer.init_callback =
			(ht_dmq_init_sync ? ht_dmq_request_sync_all : NULL);
	not_peer.peer_id = ht_dmq_peer_id;
	not_peer.description = ht_dmq_peer_id;
	ht_dmq_peer = ht_dmqb.register_dmq_peer(&not_peer);
	if(!ht_dmq_peer) {
		LM_ERR("error in register_dmq_peer\n");
		goto error;
	} else {
		LM_DBG("dmq peer registered\n");
	}
	return 0;
error:
	return -1;
}

int ht_dmq_send(str *body, dmq_node_t *node)
{
	if(!ht_dmq_peer) {
		LM_ERR("ht_dmq_peer is null!\n");
		return -1;
	}
	if(node) {
		LM_DBG("sending dmq message ...\n");
		ht_dmqb.send_message(
				ht_dmq_peer, body, node, NULL, 1, &ht_dmq_content_type);
	} else {
		LM_DBG("sending dmq broadcast...\n");
		ht_dmqb.bcast_message(
				ht_dmq_peer, body, 0, NULL, 1, &ht_dmq_content_type);
	}
	return 0;
}

/**
 * @brief ht dmq callback
 */
int ht_dmq_handle_msg(
		struct sip_msg *msg, peer_reponse_t *resp, dmq_node_t *dmq_node)
{
	int content_length;
	str body;
	ht_dmq_action_t action = HT_DMQ_NONE;
	str htname = str_init("");
	str cname = str_init("");
	int type = 0, mode = 0;
	int_str val = {0};
	ht_dmq_value_type_t got_val = HT_DMQ_VAL_NONE;
	uint64_t lm = 0;
	srjson_doc_t jdoc;
	srjson_t *it = NULL;

	/* received dmq message */
	LM_DBG("dmq message received\n");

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
	if(jdoc.root->child == NULL || jdoc.root->child->string == NULL) {
		LM_ERR("invalid json doc: missing root child\n");
		goto invalid;
	}

	if(unlikely(strcmp(jdoc.root->child->string, "cells") == 0)) {
		if(ht_dmq_handle_sync(&jdoc) < 0)
			goto invalid;
	} else {
		for(it = jdoc.root->child; it; it = it->next) {
			LM_DBG("found field: %s\n", it->string);
			if(strcmp(it->string, "action") == 0) {
				action = SRJSON_GET_INT(it);
			} else if(strcmp(it->string, "htname") == 0) {
				if(ht_dmq_json_get_str(it, &htname, "htname") < 0)
					goto invalid;
			} else if(strcmp(it->string, "cname") == 0) {
				if(ht_dmq_json_get_str(it, &cname, "cname") < 0)
					goto invalid;
			} else if(strcmp(it->string, "type") == 0) {
				type = SRJSON_GET_INT(it);
			} else if(strcmp(it->string, "strval") == 0) {
				if(ht_dmq_json_get_value(it, &got_val, &val, HT_DMQ_VAL_STR)
						< 0)
					goto invalid;
			} else if(strcmp(it->string, "intval") == 0) {
				if(ht_dmq_json_get_value(it, &got_val, &val, HT_DMQ_VAL_INT)
						< 0)
					goto invalid;
			} else if(strcmp(it->string, "mode") == 0) {
				mode = SRJSON_GET_INT(it);
			} else if(strcmp(it->string, "last_modified") == 0) {
				lm = SRJSON_GET_ULLONG(it);
			} else {
				/* warn and skip unknown fields */
				LM_WARN("unrecognized field in json object: %s\n", it->string);
			}
		}

		if(unlikely(action == HT_DMQ_SYNC)) {
			ht_dmq_send_sync(dmq_node, &htname);
		} else {
			if(action == HT_DMQ_SET_CELL || action == HT_DMQ_SET_CELL_EXPIRE
					|| action == HT_DMQ_RM_CELL_RE
					|| action == HT_DMQ_RM_CELL_SW) {
				if(!ht_dmq_val_matches_action(action, got_val, type)) {
					LM_ERR("missing or mismatched value field for "
						   "action %d type %d on [%.*s]=>[%.*s], dropping\n",
							action, type, htname.len, htname.s, cname.len,
							cname.s);
					goto invalid;
				}
			}
			if(ht_dmq_replay_action(
					   action, &htname, &cname, type, &val, mode, lm)
					!= 0) {
				LM_ERR("failed to replay action\n");
				goto error;
			}
		}
	}

	srjson_DestroyDoc(&jdoc);
	resp->reason = dmq_200_rpl;
	resp->resp_code = 200;
	return 0;

invalid:
	srjson_DestroyDoc(&jdoc);
	resp->reason = dmq_400_rpl;
	resp->resp_code = 400;
	return 0;

error:
	srjson_DestroyDoc(&jdoc);
	resp->reason = dmq_500_rpl;
	resp->resp_code = 500;
	return 0;
}

int ht_dmq_replicate_action(ht_dmq_action_t action, str *htname, str *cname,
		int type, int_str *val, int mode, uint64_t lm)
{

	srjson_doc_t jdoc;

	LM_DBG("replicating action to dmq peers...\n");

	if(ht_enable_dmq != 1) {
		LM_INFO("dmq replication not activated, skipping action\n");
		return 0;
	}

	srjson_InitDoc(&jdoc, NULL);

	jdoc.root = srjson_CreateObject(&jdoc);
	if(jdoc.root == NULL) {
		LM_ERR("cannot create json root\n");
		goto error;
	}

	srjson_AddNumberToObject(&jdoc, jdoc.root, "action", action);
	srjson_AddStrToObject(&jdoc, jdoc.root, "htname", htname->s, htname->len);
	if(cname != NULL) {
		srjson_AddStrToObject(&jdoc, jdoc.root, "cname", cname->s, cname->len);
	}

	if(action == HT_DMQ_SET_CELL || action == HT_DMQ_SET_CELL_EXPIRE
			|| action == HT_DMQ_RM_CELL_RE || action == HT_DMQ_RM_CELL_SW) {
		srjson_AddNumberToObject(&jdoc, jdoc.root, "type", type);
		if(type & AVP_VAL_STR) {
			srjson_AddStrToObject(
					&jdoc, jdoc.root, "strval", val->s.s, val->s.len);
		} else {
			srjson_AddNumberToObject(&jdoc, jdoc.root, "intval", val->n);
		}
		/* per-cell timestamp */
		if(action == HT_DMQ_SET_CELL && lm > 0) {
			srjson_AddNumberToObject(&jdoc, jdoc.root, "last_modified", lm);
		}
	}

	srjson_AddNumberToObject(&jdoc, jdoc.root, "mode", mode);

	jdoc.buf.s = srjson_PrintUnformatted(&jdoc, jdoc.root);
	if(jdoc.buf.s != NULL) {
		jdoc.buf.len = strlen(jdoc.buf.s);
		LM_DBG("sending serialized data %.*s\n", jdoc.buf.len, jdoc.buf.s);
		if(ht_dmq_send(&jdoc.buf, 0) != 0) {
			goto error;
		}
		jdoc.free_fn(jdoc.buf.s);
		jdoc.buf.s = NULL;
	} else {
		LM_ERR("unable to serialize data\n");
		goto error;
	}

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

/* Replay DMQ action

Return 0 for non-error. All other returns are parsed as error.
*/
int ht_dmq_replay_action(ht_dmq_action_t action, str *htname, str *cname,
		int type, int_str *val, int mode, uint64_t lm)
{

	ht_t *ht;
	ht = ht_get_table(htname);
	if(ht == NULL) {
		LM_ERR("unable to get table\n");
		return -1;
	}
	if(ht->dmqreplicate <= 0) {
		LM_WARN("table %.*s is not enabled for dmq replication\n", htname->len,
				htname->s);
		return -1;
	}

	LM_DBG("replaying action %d on %.*s=>%.*s...\n", action, htname->len,
			htname->s, cname->len, cname->s);

	if(action == HT_DMQ_SET_CELL) {
		/* lm > 0: gated apply (set only if newer); lm == 0: old-peer fallback */
		if(lm > 0) {
			return ht_set_cell_lww(ht, cname, type, val, mode, 0, lm);
		}
		return ht_set_cell(ht, cname, type, val, mode);
	} else if(action == HT_DMQ_SET_CELL_EXPIRE) {
		return ht_set_cell_expire(ht, cname, 0, val);
	} else if(action == HT_DMQ_DEL_CELL) {
		return ht_del_cell(ht, cname);
	} else if(action == HT_DMQ_RM_CELL_RE) {
		return ht_rm_cell_re(&val->s, ht, mode);
	} else if(action == HT_DMQ_RM_CELL_SW) {
		return ht_rm_cell_op(&val->s, ht, mode, HT_RM_OP_SW);
	} else {
		LM_ERR("unrecognized action\n");
		return -1;
	}
}

int ht_dmq_request_sync(str *htname, dmq_node_t *dmq_node)
{

	srjson_doc_t jdoc;

	LM_DBG("requesting sync from dmq peers\n");
	srjson_InitDoc(&jdoc, NULL);

	jdoc.root = srjson_CreateObject(&jdoc);
	if(jdoc.root == NULL) {
		LM_ERR("cannot create json root\n");
		goto error;
	}

	srjson_AddNumberToObject(&jdoc, jdoc.root, "action", HT_DMQ_SYNC);
	if(htname != NULL && htname->len > 0) {
		srjson_AddStrToObject(
				&jdoc, jdoc.root, "htname", htname->s, htname->len);
	}
	jdoc.buf.s = srjson_PrintUnformatted(&jdoc, jdoc.root);
	if(jdoc.buf.s == NULL) {
		LM_ERR("unable to serialize data\n");
		goto error;
	}
	jdoc.buf.len = strlen(jdoc.buf.s);
	LM_DBG("sending serialized data %.*s\n", jdoc.buf.len, jdoc.buf.s);
	if(ht_dmq_send(&jdoc.buf, dmq_node) != 0) {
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

int ht_dmq_request_sync_all(dmq_node_t *dmq_node)
{
	return ht_dmq_request_sync(NULL, dmq_node);
}

int ht_dmq_send_sync(dmq_node_t *node, str *htname)
{
	ht_t *ht;
	ht_cell_t *it;
	time_t now;
	int i;

	ht = ht_get_root();
	if(ht == NULL) {
		LM_DBG("no htables to sync!\n");
		return 0;
	}

	if(ht_dmq_cell_group_init() < 0)
		return -1;

	now = time(NULL);

	while(ht != NULL) {
		if(!ht->dmqreplicate || !ht_enable_dmq)
			goto skip;

		if(htname != NULL && htname->len > 0) {
			if(htname->len != ht->name.len
					|| strncmp(htname->s, ht->name.s, htname->len) != 0) {
				goto skip;
			}
		}
		for(i = 0; i < ht->htsize; i++) {
			ht_slot_lock(ht, i);
			it = ht->entries[i].first;
			while(it) {
				if(ht->htexpire > 0) {
					if(it->expire <= now) {
						LM_DBG("skipping expired entry\n");
						it = it->next;
						continue;
					}
				}

				if(ht_dmq_cell_group_write(&ht->name, it) < 0) {
					ht_slot_unlock(ht, i);
					goto error;
				}

				if(ht_dmq_jdoc_cell_group.size >= dmq_cell_group_max_size) {
					LM_DBG("sending group count[%d]size[%d]\n",
							ht_dmq_jdoc_cell_group.count,
							ht_dmq_jdoc_cell_group.size);
					if(ht_dmq_cell_group_flush(node) < 0) {
						ht_slot_unlock(ht, i);
						goto error;
					}
				}

				it = it->next;
			}
			ht_slot_unlock(ht, i);
		}

	skip:
		ht = ht->next;
	}

	if(ht_dmq_cell_group_flush(node) < 0)
		goto error;

	ht_dmq_cell_group_destroy();
	return 0;

error:
	ht_dmq_cell_group_destroy();
	return -1;
}

int ht_dmq_handle_sync(srjson_doc_t *jdoc)
{
	LM_DBG("handling sync\n");

	srjson_t *cells = NULL;
	srjson_t *cell = NULL;
	srjson_t *it = NULL;
	str htname = STR_NULL;
	str cname = STR_NULL;
	int type = 0;
	int_str val = {0};
	ht_dmq_value_type_t got_val = HT_DMQ_VAL_NONE;
	int expire = 0;
	uint64_t lm = 0;
	int rc = 0;
	ht_t *ht = NULL;
	time_t now = 0;

	cells = jdoc->root->child;
	cell = cells->child;

	now = time(NULL);

	while(cell) {
		htname.s = NULL;
		htname.len = 0;
		cname.s = NULL;
		cname.len = 0;
		type = 0;
		val.n = 0;
		got_val = HT_DMQ_VAL_NONE;
		expire = 0;
		lm = 0;
		for(it = cell->child; it; it = it->next) {
			if(it->string == NULL) {
				LM_WARN("missing field name in json sync cell\n");
				continue;
			}
			if(strcmp(it->string, "htname") == 0) {
				if(ht_dmq_json_get_str(it, &htname, "htname") < 0)
					goto invalid;
			} else if(strcmp(it->string, "cname") == 0) {
				if(ht_dmq_json_get_str(it, &cname, "cname") < 0)
					goto invalid;
			} else if(strcmp(it->string, "type") == 0) {
				type = SRJSON_GET_INT(it);
			} else if(strcmp(it->string, "strval") == 0) {
				if(ht_dmq_json_get_value(it, &got_val, &val, HT_DMQ_VAL_STR)
						< 0)
					goto invalid;
			} else if(strcmp(it->string, "intval") == 0) {
				if(ht_dmq_json_get_value(it, &got_val, &val, HT_DMQ_VAL_INT)
						< 0)
					goto invalid;
			} else if(strcmp(it->string, "expire") == 0) {
				expire = SRJSON_GET_INT(it);
			} else if(strcmp(it->string, "last_modified") == 0) {
				lm = SRJSON_GET_ULLONG(it);
			} else {
				LM_WARN("unrecognized field in json object\n");
			}
		}

		if(!ht_dmq_val_matches_type(got_val, type)) {
			LM_ERR("missing or mismatched value field for sync cell "
				   "type %d on [%.*s]=>[%.*s], dropping\n",
					type, htname.len, (htname.s) ? htname.s : "", cname.len,
					(cname.s) ? cname.s : "");
			goto invalid;
		}

		if(htname.s != NULL && htname.len > 0 && cname.s != NULL
				&& cname.len > 0) {
			ht = ht_get_table(&htname);
			if(ht == NULL) {
				LM_WARN("unable to get table %.*s\n", htname.len,
						(htname.s) ? htname.s : "");
			} else if(ht->dmqreplicate <= 0) {
				LM_WARN("table %.*s is not enabled for dmq replication\n",
						htname.len, (htname.s) ? htname.s : "");
			} else {
				/* lm > 0: gated apply; lm == 0: old-peer fallback */
				if(lm > 0) {
					rc = ht_set_cell_lww(
							ht, &cname, type, &val, 0, expire - now, lm);
				} else {
					rc = ht_set_cell_ex(
							ht, &cname, type, &val, 0, expire - now);
				}
				if(rc < 0) {
					LM_WARN("unable to set cell %.*s in table %.*s\n",
							cname.len, cname.s, ht->name.len, ht->name.s);
				}
			}
		}

		cell = cell->next;
	}
	return 0;
invalid:
	return -1;
}
