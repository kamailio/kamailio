/*
 * dmq module - distributed message queue
 *
 * Copyright (C) 2011 Bucur Marius - Ovidiu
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

#include "dmq_funcs.h"
#include "notification_peer.h"
#include "dmqnode.h"
#include "../../core/dset.h"
#include "../../core/resolve.h"
#include "../../core/forward.h"
#include "../../core/globals.h"
#include "../../core/rand/kam_rand.h"

extern int dmq_sl_send;

/**
 * @brief register a DMQ peer
 */
dmq_peer_t *register_dmq_peer(dmq_peer_t *peer)
{
	dmq_peer_t *new_peer;
	if(!dmq_peer_list) {
		LM_ERR("peer list not initialized\n");
		return NULL;
	}
	lock_get(&dmq_peer_list->lock);
	if(search_peer_list(dmq_peer_list, peer)) {
		LM_ERR("peer already exists: %.*s %.*s\n", peer->peer_id.len,
				peer->peer_id.s, peer->description.len, peer->description.s);
		lock_release(&dmq_peer_list->lock);
		return NULL;
	}
	new_peer = add_peer(dmq_peer_list, peer);
	lock_release(&dmq_peer_list->lock);
	return new_peer;
}

/**
 * @brief dmq tm callback
 */
void dmq_tm_callback(struct cell *t, int type, struct tmcb_params *ps)
{
	dmq_cback_param_t *cb_param;

	cb_param = (dmq_cback_param_t *)(*ps->param);

	if(cb_param == NULL)
		return;

	LM_DBG("dmq_tm_callback start\n");
	if(cb_param->resp_cback.f) {
		if(cb_param->resp_cback.f(ps->rpl, ps->code, cb_param->node,
				   cb_param->resp_cback.param)
				< 0) {
			LM_ERR("error in response callback\n");
		}
	}
	LM_DBG("dmq_tm_callback done\n");
	destroy_dmq_node(cb_param->node, 1);
	shm_free(cb_param);
	*ps->param = NULL;
}

int build_uri_str(str *username, struct sip_uri *uri, str *from)
{
	/* sip:user@host:port;transport=abcd */
	int from_len;
	str sproto = STR_NULL;

	if(!uri->host.s || !uri->host.len) {
		LM_ERR("no host in uri\n");
		return -1;
	}
	if(!username->s || !username->len) {
		LM_ERR("no username given\n");
		return -1;
	}

	from_len = username->len + uri->host.len + uri->port.len + 12
			   + TRANSPORT_PARAM_LEN;
	from->s = pkg_malloc(from_len);
	if(from->s == NULL) {
		PKG_MEM_ERROR;
		return -1;
	}
	from->len = 0;

	memcpy(from->s, "sip:", 4);
	from->len += 4;

	memcpy(from->s + from->len, username->s, username->len);
	from->len += username->len;

	memcpy(from->s + from->len, "@", 1);
	from->len += 1;

	memcpy(from->s + from->len, uri->host.s, uri->host.len);
	from->len += uri->host.len;

	if(uri->port.s && uri->port.len) {
		memcpy(from->s + from->len, ":", 1);
		from->len += 1;
		memcpy(from->s + from->len, uri->port.s, uri->port.len);
		from->len += uri->port.len;
	}

	if(uri->proto != PROTO_NONE && uri->proto != PROTO_UDP
			&& uri->proto != PROTO_OTHER) {
		if(get_valid_proto_string(uri->proto, 1, 0, &sproto) < 0) {
			LM_WARN("unknown transport protocol - fall back to udp\n");
			sproto.s = "udp";
			sproto.len = 3;
		}
		memcpy(from->s + from->len, TRANSPORT_PARAM, TRANSPORT_PARAM_LEN);
		from->len += TRANSPORT_PARAM_LEN;
		memcpy(from->s + from->len, sproto.s, sproto.len);
		from->len += sproto.len;
	}
	from->s[from->len] = '\0';

	return 0;
}

/* Checks if the request (sip_msg_t* msg) comes from another DMQ node based on source IP. */
int is_from_remote_node(sip_msg_t *msg)
{
	ip_addr_t *ip;
	dmq_node_data_t *ndata;
	dmq_node_t *node;
	int result = -1;

	ip = &msg->rcv.src_ip;
	LM_DBG("check if request comes from another node\n");
	ndata = get_dmq_node_data();
	if(!ndata) {
		LM_ERR("could not aquire dmq node data\n");
		return -1;
	}
	node = ndata->list->nodes;

	while(node) {
		if(!node->local && ip_addr_cmp(ip, &node->ip_address)) {
			result = 1;
			goto done;
		}
		node = node->next;
	}
done:
	release_dmq_node_data(ndata);
	return result;
}

/**
 * @brief broadcast a dmq message
 *
 * peer - the peer structure on behalf of which we are sending
 * body - the body of the message
 * except - we do not send the message to this node
 * resp_cback - a response callback that gets called when the transaction is complete
 */
int bcast_dmq_message1(dmq_peer_t *peer, str *body, dmq_node_t *except,
		dmq_resp_cback_t *resp_cback, int max_forwards, str *content_type,
		int incl_inactive)
{
	dmq_node_data_t *ndata;
	dmq_node_t *node;
	LM_DBG("broadcast dmq message\n");
	ndata = get_dmq_node_data();
	if(!ndata) {
		LM_ERR("could not aquire dmq node data\n");
		return -1;
	}
	node = ndata->list->nodes;
	while(node) {
		/* we do not send the message to the following:
		 *   - the except node
		 *   - itself
		 *   - any inactive nodes (unless incl_inactive is specified)
		 */
		if((except && cmp_dmq_node(node, except)) || node->local
				|| (node->status != DMQ_NODE_ACTIVE && !incl_inactive)) {
			LM_DBG("skipping node %.*s\n", STR_FMT(&node->orig_uri));
			node = node->next;
			continue;
		}
		if(dmq_send_message(
				   peer, body, node, resp_cback, max_forwards, content_type)
				< 0) {
			LM_ERR("error sending dmq message\n");
			release_dmq_node_data(ndata);
			return -1;
		}
		node = node->next;
	}
	release_dmq_node_data(ndata);
	return 0;
}

int bcast_dmq_message(dmq_peer_t *peer, str *body, dmq_node_t *except,
		dmq_resp_cback_t *resp_cback, int max_forwards, str *content_type)
{
	return bcast_dmq_message1(
			peer, body, except, resp_cback, max_forwards, content_type, 0);
}

/**
 * @brief send a dmq message
 *
 * peer - the peer structure on behalf of which we are sending
 * body - the body of the message
 * node - we send the message to this node
 * resp_cback - a response callback that gets called when the transaction is complete
 */
int dmq_tm_send_message(dmq_peer_t *peer, str *body, dmq_node_t *node,
		dmq_resp_cback_t *resp_cback, int max_forwards, str *content_type)
{
	uac_req_t uac_r;
	str str_hdr = {0, 0};
	str from = {0, 0}, to = {0, 0};
	dmq_cback_param_t *cb_param = NULL;
	int result = 0;
	int len = 0;

	if(!content_type) {
		LM_ERR("content-type is null\n");
		return -1;
	}
	/* add Max-Forwards and Content-Type headers */
	str_hdr.len = 40 + content_type->len + (CRLF_LEN * 2);
	str_hdr.s = pkg_malloc(str_hdr.len);
	if(str_hdr.s == NULL) {
		PKG_MEM_ERROR;
		return -1;
	}
	len = snprintf(str_hdr.s, str_hdr.len,
			"Max-Forwards: %d" CRLF "Content-Type: %.*s" CRLF, max_forwards,
			content_type->len, content_type->s);
	if(len < 0 || len >= str_hdr.len) {
		LM_ERR("failed to create the headers\n");
		pkg_free(str_hdr.s);
		return -1;
	}
	str_hdr.len = len;

	cb_param = shm_malloc(sizeof(*cb_param));
	if(cb_param == NULL) {
		SHM_MEM_ERROR;
		goto error;
	}
	memset(cb_param, 0, sizeof(*cb_param));
	if(resp_cback == NULL) {
		cb_param->resp_cback = dmq_default_resp_callback;
	} else {
		cb_param->resp_cback = *resp_cback;
	}
	cb_param->node = dup_dmq_node(node, 1);
	if(cb_param->node == NULL) {
		LM_ERR("error building callback parameter\n");
		goto error;
	}

	if(build_uri_str(&peer->peer_id, &dmq_server_uri, &from) < 0) {
		LM_ERR("error building from string [username %.*s]\n",
				STR_FMT(&peer->peer_id));
		goto error;
	}
	if(build_uri_str(&peer->peer_id, &node->uri, &to) < 0) {
		LM_ERR("error building to string\n");
		goto error;
	}

	set_uac_req(&uac_r, &dmq_request_method, &str_hdr, body, NULL,
			TMCB_LOCAL_COMPLETED, dmq_tm_callback, (void *)cb_param);
	uac_r.ssock = &dmq_server_socket;

	result = _dmq_tmb.t_request(&uac_r, &to, &to, &from, NULL);
	if(result < 0) {
		LM_ERR("error in tm t_request_within()\n");
		goto error;
	}
	/* TM does not invoke TMCB_LOCAL_COMPLETED for a locally dropped request.
	 * The callback parameter is still owned by DMQ and must be released. */
	if(uac_r.cb_flags & TMCB_LOCAL_REQUEST_DROP) {
		LM_DBG("local DMQ request dropped, releasing callback state\n");
		destroy_dmq_node(cb_param->node, 1);
		shm_free(cb_param);
	}
	pkg_free(str_hdr.s);
	pkg_free(from.s);
	pkg_free(to.s);
	return 0;
error:
	pkg_free(str_hdr.s);
	if(from.s != NULL)
		pkg_free(from.s);
	if(to.s != NULL)
		pkg_free(to.s);
	if(cb_param) {
		if(cb_param->node)
			destroy_dmq_node(cb_param->node, 1);
		shm_free(cb_param);
	}
	return -1;
}

/**
 * @brief kemi function for sending dmq message
 */
int ki_dmq_send_message(
		sip_msg_t *msg, str *peer_str, str *to_str, str *body_str, str *ct_str)
{
	LM_DBG("cfg_dmq_send_message: %.*s - %.*s - %.*s - %.*s\n", peer_str->len,
			peer_str->s, to_str->len, to_str->s, body_str->len, body_str->s,
			ct_str->len, ct_str->s);

	dmq_peer_t *destination_peer = find_peer(*peer_str);
	if(!destination_peer) {
		dmq_peer_t new_peer = {0};
		LM_INFO("cannot find peer %.*s\n", peer_str->len, peer_str->s);
		new_peer.callback = empty_peer_callback;
		new_peer.description.s = "";
		new_peer.description.len = 0;
		new_peer.peer_id = *peer_str;
		destination_peer = register_dmq_peer(&new_peer);
		if(!destination_peer) {
			LM_ERR("error in register_dmq_peer\n");
			goto error;
		}
	}
	dmq_node_t *to_dmq_node = find_dmq_node_uri(to_str);
	if(!to_dmq_node) {
		LM_ERR("cannot find dmq_node: %.*s\n", to_str->len, to_str->s);
		goto error;
	}
	if(dmq_send_message(destination_peer, body_str, to_dmq_node,
			   &dmq_notification_resp_callback, 1, ct_str)
			< 0) {
		LM_ERR("cannot send dmq message\n");
		goto error;
	}
	return 1;
error:
	return -1;
}

/**
 * @brief config file function for sending dmq message
 */
int cfg_dmq_send_message(struct sip_msg *msg, char *peer, char *to, char *body,
		char *content_type)
{
	str peer_str;
	str to_str;
	str body_str;
	str ct_str;

	if(get_str_fparam(&peer_str, msg, (fparam_t *)peer) < 0) {
		LM_ERR("cannot get peer value\n");
		return -1;
	}
	if(get_str_fparam(&to_str, msg, (fparam_t *)to) < 0) {
		LM_ERR("cannot get dst value\n");
		return -1;
	}
	if(get_str_fparam(&body_str, msg, (fparam_t *)body) < 0) {
		LM_ERR("cannot get body value\n");
		return -1;
	}
	if(get_str_fparam(&ct_str, msg, (fparam_t *)content_type) < 0) {
		LM_ERR("cannot get content-type value\n");
		return -1;
	}

	return ki_dmq_send_message(msg, &peer_str, &to_str, &body_str, &ct_str);
}

/**
 * @brief config file function for broadcasting dmq message
 */
int ki_dmq_bcast_message(
		sip_msg_t *msg, str *peer_str, str *body_str, str *ct_str)
{
	LM_DBG("cfg_dmq_bcast_message: %.*s - %.*s - %.*s\n", peer_str->len,
			peer_str->s, body_str->len, body_str->s, ct_str->len, ct_str->s);

	dmq_peer_t *destination_peer = find_peer(*peer_str);
	if(!destination_peer) {
		dmq_peer_t new_peer = {0};
		LM_INFO("cannot find peer %.*s - adding it.\n", peer_str->len,
				peer_str->s);
		new_peer.callback = empty_peer_callback;
		new_peer.description.s = "";
		new_peer.description.len = 0;
		new_peer.peer_id = *peer_str;
		destination_peer = register_dmq_peer(&new_peer);
		if(!destination_peer) {
			LM_ERR("error in register_dmq_peer\n");
			goto error;
		}
	}
	if(bcast_dmq_message(destination_peer, body_str, 0,
			   &dmq_notification_resp_callback, 1, ct_str)
			< 0) {
		LM_ERR("cannot send dmq message\n");
		goto error;
	}
	return 1;
error:
	return -1;
}

/**
 * @brief config file function for broadcasting dmq message
 */
int cfg_dmq_bcast_message(
		sip_msg_t *msg, char *peer, char *body, char *content_type)
{
	str peer_str;
	str body_str;
	str ct_str;

	if(get_str_fparam(&peer_str, msg, (fparam_t *)peer) < 0) {
		LM_ERR("cannot get peer value\n");
		return -1;
	}
	if(get_str_fparam(&body_str, msg, (fparam_t *)body) < 0) {
		LM_ERR("cannot get body value\n");
		return -1;
	}
	if(get_str_fparam(&ct_str, msg, (fparam_t *)content_type) < 0) {
		LM_ERR("cannot get content-type value\n");
		return -1;
	}

	return ki_dmq_bcast_message(msg, &peer_str, &body_str, &ct_str);
}

/**
 * @brief config file function for replicating SIP message to all nodes (wraps t_replicate)
 */
int ki_dmq_t_replicate_mode(struct sip_msg *msg, int mode)
{
	dmq_node_data_t *ndata;
	dmq_node_t *node;
	struct socket_info *sock;
	int first = 1;

	/* avoid loops - do not replicate if message has come from another node
	 * (override if optional parameter is set)
	 */
	if(mode == 0 && is_from_remote_node(msg) > 0) {
		LM_DBG("message is from another node - skipping replication\n");
		return -1;
	}

	LM_DBG("replicating SIP message with dmq\n");
	/* TODO - backup/restore original send socket */
	sock = lookup_local_socket(&dmq_server_socket);
	if(sock) {
		set_force_socket(msg, sock);
	}
	ndata = get_dmq_node_data();
	if(!ndata) {
		LM_ERR("could not aquire dmq node data\n");
		return -1;
	}
	node = ndata->list->nodes;
	while(node) {
		/* we do not send the message to the following:
		 *   - ourself
		 *   - any inactive nodes
		 */
		if(node->local || node->status != DMQ_NODE_ACTIVE) {
			LM_DBG("skipping node %.*s\n", STR_FMT(&node->orig_uri));
			node = node->next;
			continue;
		}

		if(!first) {
			if(append_branch(msg, 0, 0, 0, Q_UNSPECIFIED, 0, sock, 0, 0, 0, 0)
					== -1) {
				LM_ERR("failed to append a branch\n");
				node = node->next;
				continue;
			}
		} else {
			first = 0;
		}

		if(_dmq_tmb.t_replicate(msg, &node->orig_uri) < 0) {
			LM_ERR("error calling t_replicate\n");
			goto error;
		}

		node = node->next;
	}
	release_dmq_node_data(ndata);
	return 0;
error:
	release_dmq_node_data(ndata);
	return -1;
}

int ki_dmq_t_replicate(sip_msg_t *msg)
{
	return ki_dmq_t_replicate_mode(msg, 0);
}

/**
 * @brief config file function for replicating SIP message to all nodes (wraps t_replicate)
 */
int cfg_dmq_t_replicate(struct sip_msg *msg, char *s, char *p2)
{
	int i = 0;
	if(s != NULL && get_int_fparam(&i, msg, (fparam_t *)s) < 0) {
		LM_ERR("failed to get parameter value\n");
		return -1;
	}
	return ki_dmq_t_replicate_mode(msg, i);
}

/*
 * @brief config file function to check if received message is from another DMQ node based on source IP
 */
int cfg_dmq_is_from_node(struct sip_msg *msg, char *p1, char *p2)
{
	return is_from_remote_node(msg);
}

/**
 * @brief pings the servers in the nodelist
 *
 * if the server does not reply to the ping, it is removed from the list
 * the ping messages are actually notification requests
 * this way the ping will have two uses:
 *   - checks if the servers in the list are up and running
 *   - updates the list of servers from the other nodes
 */
void ping_servers(unsigned int ticks, void *param)
{
	dmq_node_data_t *ndata;
	dmq_node_t *node;
	str *body;
	int ret;
	LM_DBG("ping_servers\n");
	ndata = get_dmq_node_data();
	if(!ndata) {
		LM_ERR("could not aquire dmq node data\n");
		return;
	}
	node = ndata->list->nodes;
	if(!node || (node->local && !node->next)) {
		LM_DBG("node list is empty - attempt to rebuild from notification "
			   "address\n");
		*dmq_init_callback_done = 0;
		if(dmq_notification_address_list) {
			dmq_notification_node =
					add_server_and_notify(dmq_notification_address_list);
			if(!dmq_notification_node) {
				LM_ERR("cannot retrieve initial nodelist, first list "
					   "entry %.*s\n",
						STR_FMT(&dmq_notification_address_list->s));
			}
		} else {
			LM_ERR("no notification address");
		}
		release_dmq_node_data(ndata);
		return;
	}

	release_dmq_node_data(ndata);
	body = build_notification_body();
	if(!body) {
		LM_ERR("could not build notification body\n");
		return;
	}
	ret = bcast_dmq_message1(dmq_notification_peer, body, NULL,
			&dmq_notification_resp_callback, 1, &dmq_notification_content_type,
			1);
	pkg_free(body->s);
	pkg_free(body);
	if(ret < 0) {
		LM_ERR("error broadcasting message\n");
	}
}

str get_dmq_server_socket()
{
	return dmq_server_socket;
}

/**
 * @brief send raw SIP message to a destination (stateless, protocol-aware)
 */
static int dmq_sl_send_proto(str *msg, dest_info_t *dst)
{
	if(dst->proto == PROTO_UDP) {
		return udp_send(dst, msg->s, msg->len);
	}

#ifdef USE_TCP
	else if(dst->proto == PROTO_TCP) {
		/*tcp*/
		return tcp_send(dst, 0, msg->s, msg->len);
	}
#endif
#ifdef USE_TLS
	else if(dst->proto == PROTO_TLS) {
		/*tls*/
		return tcp_send(dst, 0, msg->s, msg->len);
	}
#endif
	else {
		LM_ERR("unknown proto [%d] for sending dmq message\n", dst->proto);
		return -1;
	}
}


#define MAX_BRANCHID 9999999
#define MIN_BRANCHID 1000000
#define DMQ_SL_BUF_SIZE 65507

int dmq_sl_send_message(dmq_peer_t *peer, str *body, dmq_node_t *node,
		int max_forwards, str *content_type)
{
	char buffer[DMQ_SL_BUF_SIZE];
	str dmqmsg;
	str sproto = STR_NULL;
	str from = {0, 0}, to = {0, 0};
	struct hostent *hostent;
	socket_info_t *ssock;
	struct dest_info dst;
	int len;

	if(!content_type) {
		LM_ERR("content-type is null\n");
		return -1;
	}
	if(!body) {
		LM_ERR("body is null\n");
		return -1;
	}

	if(build_uri_str(&peer->peer_id, &dmq_server_uri, &from) < 0) {
		LM_ERR("error building from string\n");
		goto error;
	}
	if(build_uri_str(&peer->peer_id, &node->uri, &to) < 0) {
		LM_ERR("error building to string\n");
		goto error;
	}

	if(node->uri.port_no == 0) {
		node->uri.port_no = SIP_PORT;
	}
	if(node->uri.proto == PROTO_NONE) {
		node->uri.proto = PROTO_UDP;
	}

	get_valid_proto_string(node->uri.proto, 1, 1, &sproto);
	hostent = sip_resolvehost(&node->uri.host, &node->uri.port_no,
			(char *)(void *)&node->uri.proto);
	if(hostent == NULL) {
		LM_ERR("cannot resolve destination\n");
		goto error;
	}
	init_dest_info(&dst);
	hostent2su(&dst.to, hostent, 0, node->uri.port_no);
	ssock = lookup_local_socket(&dmq_server_socket);
	if(ssock == NULL) {
		LM_ERR("cannot get sending socket\n");
		goto error;
	}
	dst.proto = node->uri.proto;
	dst.send_sock = ssock;

	len = snprintf(buffer, sizeof(buffer),
			"%.*s %.*s SIP/2.0\r\n"
			"Via: SIP/2.0/%.*s %.*s:%.*s;branch=z9hG4bK%ld\r\n"
			"From: <%.*s>;tag=%ld\r\n"
			"To: <%.*s>\r\n"
			"Call-ID: %ld@%.*s\r\n"
			"CSeq: 1 %.*s\r\n"
			"Max-Forwards: %d\r\n"
			"Content-Type: %.*s\r\n"
			"Content-Length: %d\r\n\r\n"
			"%.*s",
			/* request line */
			dmq_request_method.len, dmq_request_method.s, to.len, to.s,
			/* Via */
			sproto.len, sproto.s, ssock->address_str.len, ssock->address_str.s,
			ssock->port_no_str.len, ssock->port_no_str.s,
			(long)(kam_rand() / (float)KAM_RAND_MAX
							* (MAX_BRANCHID - MIN_BRANCHID)
					+ MIN_BRANCHID),
			/* From */
			from.len, from.s,
			(long)(kam_rand() / (float)KAM_RAND_MAX
							* (MAX_BRANCHID - MIN_BRANCHID)
					+ MIN_BRANCHID),
			/* To */
			to.len, to.s,
			/* Call-ID */
			(long)(kam_rand() / (float)KAM_RAND_MAX
							* (MAX_BRANCHID - MIN_BRANCHID)
					+ MIN_BRANCHID),
			ssock->address_str.len, ssock->address_str.s,
			/* CSeq */
			dmq_request_method.len, dmq_request_method.s,
			/* Max-Forwards */
			max_forwards,
			/* Content-Type */
			content_type->len, content_type->s,
			/* Content-Length */
			body->len,
			/* body */
			body->len, body->s);

	if(len >= sizeof(buffer)) {
		LM_ERR("dmq message is longer than %lu bytes\n",
				(unsigned long)sizeof(buffer));
		goto error;
	}

	LM_DBG("dmq sl request (len: %d) [[\n%.*s]]\n", len, len, buffer);
	dmqmsg.s = buffer;
	dmqmsg.len = len;

	if(dmq_sl_send_proto(&dmqmsg, &dst) < 0) {
		LM_ERR("error sending dmq sl message\n");
		goto error;
	}

	pkg_free(from.s);
	pkg_free(to.s);
	return 0;
error:
	if(from.s != NULL)
		pkg_free(from.s);
	if(to.s != NULL)
		pkg_free(to.s);
	return -1;
}

int dmq_send_message(dmq_peer_t *peer, str *body, dmq_node_t *node,
		dmq_resp_cback_t *resp_cback, int max_forwards, str *content_type)
{
	if(dmq_sl_send && !resp_cback) {
		return dmq_sl_send_message(
				peer, body, node, max_forwards, content_type);
	} else {
		return dmq_tm_send_message(
				peer, body, node, resp_cback, max_forwards, content_type);
	}
}
