/**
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
 */


#ifndef _DMQNODE_H_
#define _DMQNODE_H_

#include <string.h>
#include <stdlib.h>
#include "../../core/lock_ops.h"
#include "../../core/str.h"
#include "../../core/mem/mem.h"
#include "../../core/mem/shm_mem.h"
#include "../../core/parser/parse_uri.h"
#include "../../core/parser/parse_param.h"

#define NBODY_LEN 1024
#define DMQ_NODE_ACTIVE 1 << 1
#define DMQ_NODE_NOT_ACTIVE 1 << 2
#define DMQ_NODE_DISABLED 1 << 3

typedef struct dmq_node
{
	int fail_count; /* counts how many times node responded with response code different than 200 OK */
	int local;		/* local type set means the dmq dmqnode == self */
	str orig_uri; /* original uri string - e.g. sip:127.0.0.1:5060;passive=true */
	struct sip_uri uri;		   /* parsed uri string */
	struct ip_addr ip_address; /* resolved IP address */
	int status; /* reserved - maybe something like active,timeout,disabled */
	int last_notification; /* last notification received from the node */
	int last_peer_evt; /* last DMQ_NODE_* peer event_route emitted; 0 = none */
	struct dmq_node *next; /* pointer to the next struct dmq_node */
} dmq_node_t;

typedef struct dmq_node_list
{
	dmq_node_t *nodes; /* the nodes in the list */
	int count; /* the number of nodes in the list */
} dmq_node_list_t;

typedef struct dmq_node_data
{
	dmq_node_list_t *list; /* the node list */
	int proc_cnt; /* reference counter for the shared data */
} dmq_node_data_t;

/**
 * initialises the dmq data, initialises the global data pointer
 *
 * @return 0 on success, -1 on failure
 */
int init_dmq_node_data();

/**
 * Increases lock counter and returns a pointer to the
 * current dmq data
 *
 * @return pointer to the global routing data on success,
 * NULL on failure
*/
dmq_node_data_t *get_dmq_node_data();

/**
 * decrements the lock counter of the dmq data
 *
 * @param data data to be released
 */
void release_dmq_node_data(dmq_node_data_t *data);

/**
 * replace an existing node list in the dmq data, releases its memory
 *
 * @param data data to be replaced
 */
int dmq_replace_node_data(dmq_node_list_t *newlist);

dmq_node_t *build_dmq_node(str *uri, int shm);
int update_node_list(dmq_node_data_t *remote_list);
dmq_node_t *add_dmq_node(str *uri, int no_peer_evt);
dmq_node_t *find_dmq_node(dmq_node_t *node);
dmq_node_t *find_dmq_node_uri(str *uri);
dmq_node_t *find_dmq_node_ip(dmq_node_t *node);
int check_dmq_node_uri(str *uri);
int del_dmq_node(dmq_node_t *node);
int dmq_node_del_by_uri(str *suri);
int cmp_dmq_node(dmq_node_t *node, dmq_node_t *cmpnode);
int cmp_dmq_node_ip(dmq_node_t *node, dmq_node_t *cmpnode);
int update_dmq_node_status(dmq_node_t *node, int status);
int update_dmq_node_status_on_timeout(
		dmq_node_t *node, int fail_count_status);

dmq_node_list_t *shm_dup_node_list(dmq_node_list_t *newlist);
dmq_node_t *shm_dup_node(dmq_node_t *node);

void destroy_dmq_node_data(void);
void destroy_dmq_node_list(dmq_node_list_t *nlist, int shm);
void destroy_dmq_node(dmq_node_t *node, int shm);
void shm_free_node(dmq_node_t *node);
void pkg_free_node(dmq_node_t *node);

int set_dmq_node_params(dmq_node_t *node, param_t *params);
str *dmq_get_status_str(int status);
int dmq_get_status_int(str *status);
int build_node_str(dmq_node_t *node, char *buf, int buflen);

int reset_dmq_node_fail_count(dmq_node_t *node);

extern dmq_node_t *dmq_self_node;
extern dmq_node_t *dmq_notification_node;

#endif
