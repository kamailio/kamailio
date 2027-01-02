/*
 * dmq module - distributed message queue
 *
 * Copyright (C) 2011 Bucur Marius - Ovidiu
 * Copyright (C) 2026 Henning Westerholt, GILAWA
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

#include "../../core/ut.h"
#include "../../core/resolve.h"
#include "dmqnode.h"
#include "dmq.h"

/** Pointer to the dmq node data */
static dmq_node_data_t **global_dmq_node_data = NULL;
/* lock to protect the dmq_node_data itself */
static gen_lock_t *global_dmq_node_data_lock;

dmq_node_t *dmq_self_node;
dmq_node_t *dmq_notification_node;

/* name */
str dmq_node_status_str = str_init("status");
/* possible values */
str dmq_node_active_str = str_init("active");
str dmq_node_not_active_str = str_init("not_active");
str dmq_node_disabled_str = str_init("disabled");

/**
 * @brief get the string status of the node
 */
str *dmq_get_status_str(int status)
{
	switch(status) {
		case DMQ_NODE_ACTIVE: {
			return &dmq_node_active_str;
		}
		case DMQ_NODE_NOT_ACTIVE: {
			return &dmq_node_not_active_str;
		}
		case DMQ_NODE_DISABLED: {
			return &dmq_node_disabled_str;
		}
		default: {
			return 0;
		}
	}
}

/**
 * @brief get the integer status of the node
 */
int dmq_get_status_int(str *status)
{
	if(STR_EQ(*status, dmq_node_active_str)) {
		return DMQ_NODE_ACTIVE;
	} else if(STR_EQ(*status, dmq_node_not_active_str)) {
		return DMQ_NODE_NOT_ACTIVE;
	} else if(STR_EQ(*status, dmq_node_disabled_str)) {
		return DMQ_NODE_DISABLED;
	} else {
		return 0;
	}
}

/**
 * initialises the dmq node data, initialises the global data, pointer and list
 *
 * @return 0 on success, -1 on failure
 */
int init_dmq_node_data(void)
{
	dmq_node_list_t *node_list;

	if(global_dmq_node_data == NULL) {
		global_dmq_node_data = (dmq_node_data_t **)shm_malloc(
				sizeof(dmq_node_data_t *));
		if(global_dmq_node_data == NULL) {
			SHM_MEM_ERROR;
			return -1;
		}
		if((*global_dmq_node_data = shm_malloc(
				sizeof(dmq_node_data_t))) == NULL) {
			SHM_MEM_ERROR;
			goto error;
		}
		global_dmq_node_data_lock = lock_alloc();
		if(!global_dmq_node_data_lock) {
			SHM_MEM_ERROR;
			goto error;
		}
		lock_init(global_dmq_node_data_lock);
	}
	node_list = shm_malloc(sizeof(dmq_node_list_t));
	if(node_list == NULL) {
		SHM_MEM_ERROR;
		goto error;
	}
	memset(node_list, 0, sizeof(dmq_node_list_t));
	/* we meed to have at least one list element for next */
	node_list->nodes = shm_malloc(sizeof(dmq_node_t));
	if(node_list->nodes == NULL) {
		SHM_MEM_ERROR;
		goto error;
	}
	memset(node_list->nodes, 0, sizeof(dmq_node_t));
	node_list->count = 1;
	(*global_dmq_node_data)->list = node_list;
	LM_DBG("initialized dmq node data %p with lock %p\n",
			global_dmq_node_data, global_dmq_node_data_lock);

	return 0;

error:
	if(node_list->nodes)
		destroy_dmq_node(node_list->nodes, 1);
	if(node_list)
		shm_free(node_list);
	if(global_dmq_node_data_lock)
		lock_dealloc(global_dmq_node_data_lock);
	if(global_dmq_node_data)
		shm_free(*global_dmq_node_data);
	if(global_dmq_node_data)
		shm_free(global_dmq_node_data);
	return -1;
}

/**
 * Destroy the dmq node data
 */
void destroy_dmq_node_data(void)
{
	LM_DBG("destroying dmq node data\n");
	dmq_node_data_t *data = get_dmq_node_data();
        destroy_dmq_node_list(data->list, 1);
        if(global_dmq_node_data) {
                *global_dmq_node_data = NULL;
                shm_free(*global_dmq_node_data);
                global_dmq_node_data = NULL;
        }
        if(global_dmq_node_data_lock) {
                lock_destroy(global_dmq_node_data_lock);
                lock_dealloc(global_dmq_node_data_lock);
                global_dmq_node_data_lock = NULL;
        }
}

/**
 * Free the all nodes, the node data and the pointer
 */
void free_dmq_node_data(dmq_node_data_t *data)
{
	LM_DBG("freeing dmq node data %p\n", data);
	if(data == NULL)
		return;

        destroy_dmq_node_list(data->list, 1);
        shm_free(data);
}



/**
 * Increases lock counter and returns a pointer to the
 * current routing data
 *
 * @return pointer to the global routing data on success,
 * NULL on failure
*/
dmq_node_data_t *get_dmq_node_data(void)
{
	dmq_node_data_t *ret;

	if(!global_dmq_node_data_lock)
		return NULL;

	lock_get(global_dmq_node_data_lock);
	if(!global_dmq_node_data || !*global_dmq_node_data) {
		lock_release(global_dmq_node_data_lock);
		return NULL;
	}
	ret = *global_dmq_node_data;
	++ret->proc_cnt;
	lock_release(global_dmq_node_data_lock);
	// safe reference to "ret" held here
	LM_DBG("aquired node data %p\n", ret);
	return ret;
}

/**
 * decrements the lock counter of the routing data
 *
 * @param data data to be released
 */
void release_dmq_node_data(dmq_node_data_t *data)
{
	if(!global_dmq_node_data_lock || !data)
		return;

	lock_get(global_dmq_node_data_lock);
	--data->proc_cnt;
	lock_release(global_dmq_node_data_lock);
	LM_DBG("released node data %p\n", data);
}

/**
 * replace an existing node list in the dmq data, releases its memory
 *
 * @param data data to be replaced
 */
int dmq_replace_node_data(dmq_node_list_t *newlist)
{
	dmq_node_data_t *old_data;
	dmq_node_data_t *new_data = NULL;
	int i = 0;

	if(newlist == NULL)
		return -1;

	if((new_data = shm_malloc(sizeof(dmq_node_data_t))) == NULL) {
		SHM_MEM_ERROR;
		return -1;
	}

	new_data->list = newlist;
	new_data->proc_cnt = 0;
	lock_get(global_dmq_node_data_lock);
	// swap out pointers with lock held
	old_data = *global_dmq_node_data;
	*global_dmq_node_data = new_data;
	// lock still held for proc_cnt
	while(old_data->proc_cnt > 0) {
		// release lock while sleeping so other threads can drop reference.
		// no other thread can be checking the same table as the pointers were
		// swapped with the lock held
		lock_release(global_dmq_node_data_lock);
		i++;
		sleep_us(i * 1000000);
		LM_NOTICE("data is still locked after %d seconds\n", i);
		lock_get(global_dmq_node_data_lock);
	}
	lock_release(global_dmq_node_data_lock);
	free_dmq_node_data(old_data);
	LM_DBG("swapped old data %p with new data %p, list %p with %d elements\n",
			old_data, new_data, newlist, newlist->count);

        return 0;
}

/**
 * @brief compare dmq node addresses
 */
int cmp_dmq_node(dmq_node_t *node, dmq_node_t *cmpnode)
{
	if(!node || !cmpnode) {
		LM_ERR("null node received\n");
		return -1;
	}
	/* LM_DBG("compare host %.*s:%.*s, port %.*s:%.*s and proto %d:%d\n",
			node->uri.host.len, node->uri.host.s,
			cmpnode->uri.host.len, cmpnode->uri.host.s,
			node->uri.port.len, node->uri.port.s,
			cmpnode->uri.port.len, cmpnode->uri.port.s,
			node->uri.proto, cmpnode->uri.proto);
	*/
	return STR_EQ(node->uri.host, cmpnode->uri.host)
		   && STR_EQ(node->uri.port, cmpnode->uri.port)
		   && (node->uri.proto == cmpnode->uri.proto);
}

/**
 * @brief compare dmq node ip addresses
 */
int cmp_dmq_node_ip(dmq_node_t *node, dmq_node_t *cmpnode)
{
	if(!node || !cmpnode) {
		LM_ERR("null node received\n");
		return -1;
	}
	return ip_addr_cmp(&node->ip_address, &cmpnode->ip_address);
}

/**
 * @brief get the value of a parameter
 */
str *get_param_value(param_t *params, str *param)
{
	while(params) {
		if((params->name.len == param->len)
				&& (strncmp(params->name.s, param->s, param->len) == 0)) {
			return &params->body;
		}
		params = params->next;
	}
	return NULL;
}

/**
 * @brief set the parameters for the node
 */
int set_dmq_node_params(dmq_node_t *node, param_t *params)
{
	str *status_str;
	int status_int;
	if(!params) {
		LM_DBG("no parameters given\n");
		return 0;
	}
	status_str = get_param_value(params, &dmq_node_status_str);
	if(status_str) {
		if((status_int = dmq_get_status_int(status_str)) != 0) {
			node->status = status_int;
		} else {
			LM_ERR("invalid status parameter: %.*s\n", STR_FMT(status_str));
			goto error;
		}
	}
	return 0;
error:
	return -1;
}

/**
 * @brief set default node params
 */
int set_default_dmq_node_params(dmq_node_t *node)
{
	node->status = DMQ_NODE_ACTIVE;
	return 0;
}

/**
 * @brief build a dmq node
 */
dmq_node_t *build_dmq_node(str *uri, int shm)
{
	dmq_node_t *ret = NULL;
	param_hooks_t hooks;
	param_t *params;

	/* For DNS-Lookups */
	static char hn[256];
	struct hostent *he;

	LM_DBG("%.*s with %s memory\n", STR_FMT(uri),
			shm ? "shm" : "private");

	if(shm) {
		ret = shm_malloc(sizeof(dmq_node_t));
		if(ret == NULL) {
			SHM_MEM_ERROR;
			goto error;
		}
		memset(ret, 0, sizeof(dmq_node_t));
		if(shm_str_dup(&ret->orig_uri, uri) < 0) {
			goto error;
		}
	} else {
		ret = pkg_malloc(sizeof(dmq_node_t));
		if(ret == NULL) {
			PKG_MEM_ERROR;
			goto error;
		}
		memset(ret, 0, sizeof(dmq_node_t));
		if(pkg_str_dup(&ret->orig_uri, uri) < 0) {
			goto error;
		}
	}
	set_default_dmq_node_params(ret);
	if(parse_uri(ret->orig_uri.s, ret->orig_uri.len, &ret->uri) < 0
			|| ret->uri.host.len > 254) {
		LM_ERR("error parsing uri\n");
		goto error;
	}
	/* if any parameters found, parse them */
	if(parse_params(&ret->uri.params, CLASS_ANY, &hooks, &params) < 0) {
		LM_ERR("error parsing params\n");
		goto error;
	}
	/* if any params found */
	if(params) {
		if(set_dmq_node_params(ret, params) < 0) {
			free_params(params);
			LM_ERR("error setting parameters\n");
			goto error;
		}
		free_params(params);
	} else {
		LM_DBG("no dmqnode params found\n");
	}
	/* resolve hostname */
	strncpy(hn, ret->uri.host.s, ret->uri.host.len);
	hn[ret->uri.host.len] = '\0';
	he = resolvehost(hn);
	if(he == 0) {
		LM_ERR("could not resolve %.*s\n", ret->uri.host.len, ret->uri.host.s);
		goto error;
	}
	hostent2ip_addr(&ret->ip_address, he, 0);

	return ret;

error:
	if(ret != NULL) {
		destroy_dmq_node(ret, shm);
	}
	return NULL;
}

/**
 * @brief destroy dmq node list
 */
void destroy_dmq_node_list(dmq_node_list_t *nlist, int shm) {
	dmq_node_t *cur;
	cur = nlist->nodes;

	while(cur) {
		destroy_dmq_node(cur, shm);
		cur = cur->next;
	}
	shm_free(nlist);
}

/**
 * @brief free shm dmq node
 */
void shm_free_node(dmq_node_t *node)
{
	if(node->orig_uri.s != NULL)
		shm_free(node->orig_uri.s);
	shm_free(node);
}

/**
 * @brief free pkg dmq node
 */
void pkg_free_node(dmq_node_t *node)
{
	if(node->orig_uri.s != NULL)
		pkg_free(node->orig_uri.s);
	pkg_free(node);
}

/**
 * @brief destroy dmq node
 */
void destroy_dmq_node(dmq_node_t *node, int shm)
{
	if(shm) {
		shm_free_node(node);
	} else {
		pkg_free_node(node);
	}
}

/**
 * @brief find dmq node by uri, allocates new pkg memory (from find_dmq_node)
 */
dmq_node_t *find_dmq_node_uri(str *uri)
{
	dmq_node_t *ret, find;

	LM_DBG("trying to find node by URI %.*s\n", uri->len, uri->s);
	memset(&find, 0, sizeof(find));
	if(parse_uri(uri->s, uri->len, &find.uri) < 0) {
		LM_ERR("error parsing uri\n");
		return NULL;
	}
	ret = find_dmq_node(&find);
	return ret;
}

/**
 * @brief find dmq node, allocates new pkg memory
 */
dmq_node_t *find_dmq_node(dmq_node_t *node)
{
	dmq_node_t *cur;
	dmq_node_data_t *ndata;

	ndata = get_dmq_node_data();
	if(!ndata) {
		LM_ERR("could not aquire dmq node data\n");
		return NULL;
	}

	LM_DBG("trying to find dmq node %p\n", node);
	cur = ndata->list->nodes;
	while(cur) {
		if(cmp_dmq_node(cur, node)) {
			release_dmq_node_data(ndata);
			return dup_dmq_node(cur, 0);
		}
		cur = cur->next;
	}
	release_dmq_node_data(ndata);
	return NULL;
}

/**
 * @brief find dmq node by ip, allocates new pkg memory
 */
dmq_node_t *find_dmq_node_ip(dmq_node_t *node)
{
	dmq_node_t *cur;
	dmq_node_data_t *ndata;

	ndata = get_dmq_node_data();
	if(!ndata) {
		LM_ERR("could not aquire dmq node data\n");
		return NULL;
	}

	LM_DBG("trying to find dmq node %p\n by IP", node);
	cur = ndata->list->nodes;
	while(cur) {
		if(cmp_dmq_node_ip(cur, node)) {
			release_dmq_node_data(ndata);
			return dup_dmq_node(cur, 0);
		}
		cur = cur->next;
	}
	release_dmq_node_data(ndata);
	return NULL;
}

/**
 * @brief check if a dmq node exists with a similar uri
 */
int check_dmq_node_uri(str *uri)
{
	dmq_node_t *cur, find;
	dmq_node_data_t *ndata;

	LM_DBG("trying to check for node by URI %.*s\n", uri->len, uri->s);
	memset(&find, 0, sizeof(find));
	if(parse_uri(uri->s, uri->len, &find.uri) < 0) {
		LM_ERR("error parsing uri\n");
		return 0;
	}

	ndata = get_dmq_node_data();
	if(!ndata) {
		LM_ERR("could not aquire dmq node data\n");
		return 0;
	}

	cur = ndata->list->nodes;
	while(cur) {
		if(cmp_dmq_node(cur, &find)) {
			release_dmq_node_data(ndata);
			return 1;
		}
		cur = cur->next;
	}
	release_dmq_node_data(ndata);
	return 0;

}

/**
 * @brief duplicate dmq node list
 */
dmq_node_list_t *shm_dup_node_list(dmq_node_list_t *oldlist)
{
	dmq_node_t *tmp, *cur, *prev;
	dmq_node_list_t *newlist;

	if(oldlist == NULL) {
		LM_ERR("empty list\n");
		return NULL;
	}

	newlist = shm_malloc(sizeof(dmq_node_list_t));
	if(newlist == NULL) {
		SHM_MEM_ERROR;
		return NULL;
	}
	memset(newlist, 0, sizeof(dmq_node_list_t));

	newlist->nodes = dup_dmq_node(oldlist->nodes, 1);
	if(newlist->nodes == NULL) {
		LM_ERR("could not copy node\n");
		destroy_dmq_node_list(newlist, 1);
		return NULL;
	}
	prev = newlist->nodes;
	tmp = oldlist->nodes->next;

	while(tmp) {
		cur = dup_dmq_node(tmp, 1);
		if(cur == NULL) {
			LM_ERR("could not copy node\n");
			destroy_dmq_node_list(newlist, 1);
			return NULL;
		}
		prev->next = cur;
		prev = prev->next;
		tmp = tmp->next;
	}
	newlist->count = oldlist->count;

	LM_DBG("new node list %p with %d elements duplicated from %p\n",
			newlist, newlist->count, oldlist);
	return newlist;
}

/**
 * @brief duplicate dmq node, only important parameter
 */
dmq_node_t *dup_dmq_node(dmq_node_t *node, int shm)
{
	dmq_node_t *newnode;
	if(!node) {
		LM_ERR("node is null\n");
		return NULL;
	}
	if(!node->orig_uri.s) {
		LM_ERR("nod->orig_uri.s is null\n");
		return NULL;
	}

	if (shm) {
		newnode = shm_malloc(sizeof(dmq_node_t));
		if(newnode == NULL) {
			SHM_MEM_ERROR;
			return NULL;
		}
	} else {
		newnode = pkg_malloc(sizeof(dmq_node_t));
		if(newnode == NULL) {
			PKG_MEM_ERROR;
			return NULL;
		}
	}
	memcpy(newnode, node, sizeof(dmq_node_t));
	newnode->orig_uri.s = NULL;
	if (shm) {
		if(shm_str_dup(&newnode->orig_uri, &node->orig_uri) < 0) {
			goto error;
		}
	} else {
		if(pkg_str_dup(&newnode->orig_uri, &node->orig_uri) < 0) {
			goto error;
		}
	}
	if(parse_uri(newnode->orig_uri.s, newnode->orig_uri.len, &newnode->uri)
			< 0) {
		LM_ERR("error in parsing node uri\n");
		goto error;
	}
	return newnode;
error:
	destroy_dmq_node(newnode, shm);
	return NULL;
}


/**
 * @brief delete dmq node with filter rules
 * - node - the structure with characteristics of the node to be deleted
 * - filter - if 0: delete node always; if 1: delete node if not local
 */
int dmq_node_del_filter(dmq_node_t *node, int filter)
{
	dmq_node_t *cur, **prev;
	dmq_node_list_t *newlist;
	dmq_node_data_t *ndata;

	ndata = get_dmq_node_data();
	if(!ndata) {
		LM_ERR("could not aquire dmq node data\n");
		return -1;
	}

	LM_DBG("delete node %p with filter %d\n", node, filter);
	newlist = shm_dup_node_list(ndata->list);
	release_dmq_node_data(ndata);

	cur = newlist->nodes;
	prev = &cur;
	while(cur) {
		if(cmp_dmq_node(cur, node)) {
			if(filter == 0 || cur->local == 0) {
				/* README: "disabled" = node will be deleted from dmq node list.
				 * On removal we announce peer-disabled only when status was not
				 * already disabled (ACTIVE/NOT_ACTIVE -> removed); if already
				 * DISABLED, dmq:peer-disabled was emitted on that transition. */
				int notify_peer = !cur->local;
				int need_peer_evt =
						notify_peer && cur->status != DMQ_NODE_DISABLED;

				if(need_peer_evt)
					cur->status = DMQ_NODE_DISABLED;
				*prev = cur->next;
				if(need_peer_evt)
					dmq_peer_run_event_route(cur);
				destroy_dmq_node(cur, 1);
				newlist->count--;

				if(dmq_replace_node_data(newlist) != 0) {
					LM_ERR("Could not replace dmq node list\n");
					destroy_dmq_node_list(newlist, 1);
					return -1;
				}
				return 1;
			}
			destroy_dmq_node_list(newlist, 1);
			return 1;
		}
		prev = &cur->next;
		cur = cur->next;
	}
	destroy_dmq_node_list(newlist, 1);
	return 0;
}

/**
 * @brief delete dmq node
 */
int del_dmq_node(dmq_node_t *node)
{
	return dmq_node_del_filter(node, 0);
}

/**
 * @brief delete dmq node by uri
 */
int dmq_node_del_by_uri(str *suri)
{
	dmq_node_t dnode;

	memset(&dnode, 0, sizeof(dmq_node_t));
	if(parse_uri(suri->s, suri->len, &dnode.uri) < 0) {
		LM_ERR("error parsing uri [%.*s]\n", suri->len, suri->s);
		return -1;
	}

	return dmq_node_del_filter(&dnode, 1);
}

/**
 * @brief add dmq node
 */
dmq_node_t *add_dmq_node(str *uri, int no_peer_evt)
{
	dmq_node_t *newnode;
	dmq_node_list_t *newlist;
	dmq_node_data_t *ndata;

	newnode = build_dmq_node(uri, 1);
	if(!newnode) {
		LM_ERR("error creating node\n");
		goto error;
	}
	LM_DBG("dmq node successfully created\n");

	ndata = get_dmq_node_data();
	if(!ndata) {
		LM_ERR("could not aquire dmq node data\n");
		goto error;
	}

	/* for initial empty node list */
	if(ndata->list->count == 1 && ndata->list->nodes->orig_uri.s == NULL) {
		release_dmq_node_data(ndata);
		LM_DBG("initial empty node list\n");
		newlist = shm_malloc(sizeof(dmq_node_list_t));
		if(newlist == NULL) {
			SHM_MEM_ERROR;
			goto error;
		}
		memset(newlist, 0, sizeof(dmq_node_list_t));
		newlist->nodes = newnode;
		newlist->count = 1;

	} else {
		newlist = shm_dup_node_list(ndata->list);
		release_dmq_node_data(ndata);

		newnode->next = newlist->nodes;
		newlist->nodes = newnode;
		newlist->count++;
	}

	if(dmq_replace_node_data(newlist) != 0) {
		LM_ERR("Could not replace dmq node list\n");
		destroy_dmq_node_list(newlist, 1);
		return NULL;
	}
	/* Initial status may come from URI (;status=...) or default (active).
	 * dmq_peer_run_event_route() dedupes via last_peer_evt so the same state
	 * is never announced twice (e.g. add then notification). */
	if(!no_peer_evt && !newnode->local)
		dmq_peer_run_event_route(newnode);
	return newnode;
error:
	if (newnode)
		destroy_dmq_node(newnode, 1);
	return NULL;
}

/**
 * @brief update status of existing dmq node
 */
int update_dmq_node_status(dmq_node_t *node, int status)
{
	dmq_node_t *cur;
	dmq_node_list_t *newlist;
	dmq_node_data_t *ndata;
	int oldst;
	int pending_evt = 0;

	ndata = get_dmq_node_data();
	if(!ndata) {
		LM_ERR("could not aquire dmq node data\n");
		return -1;
	}

	LM_DBG("updating dmq node %p status %d\n", node, status);
	newlist = shm_dup_node_list(ndata->list);
	release_dmq_node_data(ndata);

	if (!newlist) {
		LM_ERR("could not copy list\n");
		return -1;
	}
	cur = newlist->nodes;
	while(cur) {
		if(cmp_dmq_node(cur, node)) {
			LM_DBG("doing update on %p\n", cur);
			oldst = cur->status;
			cur->status = status;
			if(!cur->local) {
				if(oldst != DMQ_NODE_ACTIVE && status == DMQ_NODE_ACTIVE)
					pending_evt = DMQ_NODE_ACTIVE;
				else if(oldst == DMQ_NODE_ACTIVE
						&& status == DMQ_NODE_NOT_ACTIVE)
					pending_evt = DMQ_NODE_NOT_ACTIVE;
				else if((oldst == DMQ_NODE_ACTIVE
								|| oldst == DMQ_NODE_NOT_ACTIVE)
						&& status == DMQ_NODE_DISABLED)
					pending_evt = DMQ_NODE_DISABLED;
			}
			if(pending_evt)
				dmq_peer_run_event_route(cur);

			if (oldst != cur->status) {
				if(dmq_replace_node_data(newlist) != 0) {
					LM_ERR("Could not replace dmq node list\n");
					destroy_dmq_node_list(newlist, 1);
					return -1;
				} else {
					return 1;
				}
			}
			destroy_dmq_node_list(newlist, 1);
			return 1;
		}
		cur = cur->next;
	}
	destroy_dmq_node_list(newlist, 1);
	return 0;
}

/**
 * @brief update status of existing dmq node, when 408 timeout received
 */
int update_dmq_node_status_on_timeout(
		dmq_node_t *node, int fail_count_status)
{
	dmq_node_t *cur;
	dmq_node_list_t *newlist;
	dmq_node_data_t *ndata;
	int pending_evt = 0;

	ndata = get_dmq_node_data();
	if(!ndata) {
		LM_ERR("could not aquire dmq node data\n");
		return -1;
	}

	LM_DBG("updating dmq node %p status %d\n", node, fail_count_status);
	newlist = shm_dup_node_list(ndata->list);
	release_dmq_node_data(ndata);

	if (!newlist) {
		LM_ERR("could not copy list\n");
		return -1;
	}
	cur = newlist->nodes;
	while(cur) {
		if(cmp_dmq_node(cur, node)) {
			LM_DBG("doing update on %p\n", cur);
			/* if node has specific status */
			if(cur->status & fail_count_status) {
				/* update fail_count*/
				cur->fail_count++;

				/* update state possibly based on fail_count */
				/* put the node from not_active to disabled state */
				if(cur->fail_count > dmq_fail_count_threshold_disabled
						&& cur->status == DMQ_NODE_NOT_ACTIVE) {
					LM_WARN("move to disabled: updated fail_count=%d "
							"fail_threshold_not_active=%d "
							"fail_threshold_disabled=%d "
							"host=%.*s port=%.*s\n",
							cur->fail_count,
							dmq_fail_count_threshold_not_active,
							dmq_fail_count_threshold_disabled,
							node->uri.host.len, node->uri.host.s,
							node->uri.port.len, node->uri.port.s);
					cur->status = DMQ_NODE_DISABLED;
					if(!cur->local)
						pending_evt = DMQ_NODE_DISABLED;

					/* put the node from active to not_active state */
				} else if(cur->fail_count > dmq_fail_count_threshold_not_active
						  && cur->status == DMQ_NODE_ACTIVE) {
					LM_WARN("move to not_active: cur->fail_count=%d "
							"fail_threshold_not_active=%d "
							"fail_threshold_disabled=%d "
							"host=%.*s port=%.*s\n",
							cur->fail_count,
							dmq_fail_count_threshold_not_active,
							dmq_fail_count_threshold_disabled,
							node->uri.host.len, node->uri.host.s,
							node->uri.port.len, node->uri.port.s);
					cur->status = DMQ_NODE_NOT_ACTIVE;
					if(!cur->local)
						pending_evt = DMQ_NODE_NOT_ACTIVE;
				}
				if(pending_evt)
					dmq_peer_run_event_route(cur);

				if(dmq_replace_node_data(newlist) != 0) {
					LM_ERR("Could not replace dmq node list\n");
					destroy_dmq_node_list(newlist, 1);
					return -1;
				} else {
					return 1;
				}
			}
			destroy_dmq_node_list(newlist, 1);
			return 1;
		}
		cur = cur->next;
	}
	destroy_dmq_node_list(newlist, 1);
	return 0;
}


/**
 * @brief build dmq node string
 */
int build_node_str(dmq_node_t *node, char *buf, int buflen)
{
	/* sip:host:port;protocol=abcd;status=[status] */
	int len = 0;
	str sproto = STR_NULL;

	if(buflen < node->orig_uri.len + 32) {
		LM_ERR("no more space left for node string\n");
		return -1;
	}
	memcpy(buf + len, "sip:", 4);
	len += 4;
	memcpy(buf + len, node->uri.host.s, node->uri.host.len);
	len += node->uri.host.len;
	memcpy(buf + len, ":", 1);
	len += 1;
	memcpy(buf + len, node->uri.port.s, node->uri.port.len);
	len += node->uri.port.len;
	if(node->uri.proto != PROTO_NONE && node->uri.proto != PROTO_UDP
			&& node->uri.proto != PROTO_OTHER) {
		if(get_valid_proto_string(node->uri.proto, 1, 0, &sproto) < 0) {
			LM_WARN("unknown transport protocol - fall back to udp\n");
			sproto.s = "udp";
			sproto.len = 3;
		}
		memcpy(buf + len, TRANSPORT_PARAM, TRANSPORT_PARAM_LEN);
		len += TRANSPORT_PARAM_LEN;
		memcpy(buf + len, sproto.s, sproto.len);
		len += sproto.len;
	}
	memcpy(buf + len, ";", 1);
	len += 1;
	memcpy(buf + len, "status=", 7);
	len += 7;
	memcpy(buf + len, dmq_get_status_str(node->status)->s,
			dmq_get_status_str(node->status)->len);
	len += dmq_get_status_str(node->status)->len;
	return len;
}

/**
 * @brief reset fail counter
 */
int reset_dmq_node_fail_count(dmq_node_t *node)
{
	dmq_node_t *cur;
	dmq_node_data_t *ndata;

	ndata = get_dmq_node_data();
	if(!ndata) {
		LM_ERR("could not aquire dmq node data\n");
		return -1;
	}

	cur = ndata->list->nodes;
	while(cur) {
		if(cmp_dmq_node(cur, node)) {
			cur->fail_count = 0;
			release_dmq_node_data(ndata);
			return 1;
		}
		cur = cur->next;
	}
	release_dmq_node_data(ndata);
	return 0;
}
