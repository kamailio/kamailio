/*
 * hep related functions
 *
 * Copyright (C) 2011-2014 Alexandr Dubovikov <alexandr.dubovikov@gmail.com>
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

#include <arpa/inet.h>

#include "../../core/sr_module.h"
#include "../../core/dprint.h"
#include "../../core/events.h"
#include "../../core/ut.h"
#include "../../core/ip_addr.h"
#include "../../core/mem/mem.h"
#include "../../core/mem/shm_mem.h"
#include "../../lib/srdb1/db.h"
#include "../../core/receive.h"

#include "hep.h"
#include "sipcapture.h"


static int count = 0;

extern struct hep_timeinfo *heptime;

/* HEPv2 HEPv3 */
int hepv2_received(char *buf, unsigned int len, struct receive_info *ri);
int hepv3_received(char *buf, unsigned int len, struct receive_info *ri);
int parsing_hepv3_message(char *buf, unsigned int len);

/**
 * HEP message
 */
/* int hep_msg_received(char * buf, unsigned int len, struct receive_info * ri) */
int hep_msg_received(sr_event_param_t *evp)
{
	void **srevp;
	char *buf;
	unsigned *len;
	struct receive_info *ri;

	if(!hep_capture_on) {
		LOG(L_ERR, "sipcapture:hep_msg_received HEP is not enabled\n");
		return -1;
	}

	srevp = (void **)evp->data;

	buf = (char *)srevp[0];
	len = (unsigned *)srevp[1];
	ri = (struct receive_info *)srevp[2];

	correlation_id = NULL;
	authkey = NULL;

	count++;
	struct hep_hdr *heph;
	/* hep_hdr */
	heph = (struct hep_hdr *)buf;

	/* Check version */
	if(heph->hp_v == 1 || heph->hp_v == 2) {

		return hepv2_received(buf, *len, ri);
	} else if(!memcmp(buf, "\x48\x45\x50\x33", 4)) {

		return hepv3_received(buf, *len, ri);
	} else {

		LOG(L_ERR,
				"ERROR: sipcapture:hep_msg_received: not supported version "
				"or bad length: v:[%d] l:[%d]\n",
				heph->hp_v, heph->hp_l);
		return -1;
	}
}

int hepv2_received(char *buf, unsigned int len, struct receive_info *ri)
{

	int hl;
	struct hep_hdr *heph;
	struct ip_addr dst_ip, src_ip;
	char *hep_payload, *end, *hep_ip;
	struct hep_iphdr *hepiph = NULL;

	struct hep_timehdr *heptime_tmp = NULL;
	memset(heptime, 0, sizeof(struct hep_timeinfo));

	struct hep_ip6hdr *hepip6h = NULL;

	correlation_id = NULL;
	authkey = NULL;

	hep_offset = 0;

	hl = hep_offset = sizeof(struct hep_hdr);
	end = buf + len;
	if(unlikely(len < hep_offset)) {
		LOG(L_ERR,
				"ERROR: sipcapture:hep_msg_received len less than offset "
				"[%i] vs [%i]\n",
				len, hep_offset);
		return -1;
	}

	/* hep_hdr */
	heph = (struct hep_hdr *)buf;

	switch(heph->hp_f) {
		case AF_INET:
			hl += sizeof(struct hep_iphdr);
			break;
		case AF_INET6:
			hl += sizeof(struct hep_ip6hdr);
			break;
		default:
			LOG(L_ERR,
					"ERROR: sipcapture:hep_msg_received:  unsupported "
					"family [%d]\n",
					heph->hp_f);
			return -1;
	}
	LM_DBG("header offset: %d af: %d\n", hl, (int)heph->hp_f);

	/* PROTO */
	if(heph->hp_p == IPPROTO_UDP)
		ri->proto = PROTO_UDP;
	else if(heph->hp_p == IPPROTO_TCP)
		ri->proto = PROTO_TCP;
	else if(heph->hp_p == IPPROTO_IDP)
		ri->proto = PROTO_TLS; /* fake protocol */
#ifdef USE_SCTP
	else if(heph->hp_p == IPPROTO_SCTP)
		ri->proto = PROTO_SCTP;
#endif
	else {
		LOG(L_ERR,
				"ERROR: sipcapture:hep_msg_received: unknown protocol [%d]\n",
				heph->hp_p);
		ri->proto = PROTO_NONE;
	}

	hep_ip = buf + sizeof(struct hep_hdr);

	if(unlikely(hep_ip > end)) {
		LOG(L_ERR, "hep_ip is over buf+len\n");
		return -1;
	}

	switch(heph->hp_f) {
		case AF_INET:
			hep_offset += sizeof(struct hep_iphdr);
			hepiph = (struct hep_iphdr *)hep_ip;
			break;

		case AF_INET6:
			hep_offset += sizeof(struct hep_ip6hdr);
			hepip6h = (struct hep_ip6hdr *)hep_ip;
			break;
	}

	/* VOIP payload */
	hep_payload = buf + hep_offset;

	if(unlikely(hep_payload > end)) {
		LOG(L_ERR, "hep_payload is over buf+len\n");
		return -1;
	}

	/* timing */
	if(heph->hp_v == 2) {
		hep_offset += sizeof(struct hep_timehdr);
		if(unlikely(buf + hep_offset > end)) {
			LOG(L_ERR, "HEPv2 time header "
					   "exceeds packet boundary\n");
			return -1;
		}

		heptime_tmp = (struct hep_timehdr *)hep_payload;

		heptime->tv_sec = to_le(heptime_tmp->tv_sec);
		heptime->tv_usec = to_le(heptime_tmp->tv_usec);
		heptime->captid = heptime_tmp->captid;
	}


	/* fill ip from the packet to dst_ip && to */
	switch(heph->hp_f) {

		case AF_INET:
			dst_ip.af = src_ip.af = AF_INET;
			dst_ip.len = src_ip.len = 4;
			memcpy(&dst_ip.u.addr, &hepiph->hp_dst, 4);
			memcpy(&src_ip.u.addr, &hepiph->hp_src, 4);
			break;

		case AF_INET6:
			dst_ip.af = src_ip.af = AF_INET6;
			dst_ip.len = src_ip.len = 16;
			memcpy(&dst_ip.u.addr, &hepip6h->hp6_dst, 16);
			memcpy(&src_ip.u.addr, &hepip6h->hp6_src, 16);
			break;
	}

	ri->src_ip = src_ip;
	ri->src_port = ntohs(heph->hp_sport);

	ri->dst_ip = dst_ip;
	ri->dst_port = ntohs(heph->hp_dport);

	/* cut off the offset */
	/*
	 *  len -= offset;
         *  p = buf + offset;
	 *  memmove(buf, p, BUF_SIZE+1);
	*/

	hep_payload = buf + hep_offset;

	if(unlikely(len < hep_offset)) {
		LOG(L_ERR, "Calculated payload length underflow\n");
		return -1;
	}
	receive_msg(hep_payload, (unsigned int)(len - hep_offset), ri);

	return -1;
}


/**
 * HEP message
 */
int hepv3_received(char *buf, unsigned int len, struct receive_info *ri)
{
	if(!parsing_hepv3_message(buf, len)) {
		LM_ERR("couldn't parse hepv3 message\n");
		return -2;
	}

	return -1;
}

/*
 * Return the advertised HEPv3 total length after checking the control header
 * fits and does not claim more bytes than were received, so the chunk loop
 * stays inside the datagram. Returns -1 on a malformed/oversized header.
 */
static int hepv3_total_length(const char *buf, unsigned int len)
{
	int total_length;

	if(len < sizeof(hep_ctrl_t))
		return -1;
	total_length = ntohs(((const hep_ctrl_t *)buf)->length);
	if((unsigned int)total_length > len)
		return -1;
	return total_length;
}

/*
 * Return the smallest valid on-wire length of a chunk: the size of the
 * structure the generic chunk types are cast to, or the 6-byte generic
 * header for vendor and variable length chunks.
 */
static unsigned int hepv3_chunk_min_length(
		unsigned int chunk_vendor, unsigned int chunk_type)
{
	if(chunk_vendor != 0)
		return sizeof(hep_chunk_t);

	switch(chunk_type) {
		case 1:	 /* ip family */
		case 2:	 /* ip proto */
		case 11: /* proto type */
			return sizeof(hep_chunk_uint8_t);
		case 3: /* src ipv4 */
		case 4: /* dst ipv4 */
			return sizeof(hep_chunk_ip4_t);
		case 5: /* src ipv6 */
		case 6: /* dst ipv6 */
			return sizeof(hep_chunk_ip6_t);
		case 7:	 /* src port */
		case 8:	 /* dst port */
		case 13: /* keep alive timer */
			return sizeof(hep_chunk_uint16_t);
		case 9:	 /* time sec */
		case 10: /* time usec */
		case 12: /* capture id */
			return sizeof(hep_chunk_uint32_t);
		default:
			return sizeof(hep_chunk_t);
	}
}

/*
 * Verify the chunk at offset off is safe to read before it is cast and its
 * fields are dereferenced: the 6-byte generic header must lie within the
 * blen-byte buffer, it must advertise at least the size of the structure its
 * type is read as (so the loop advances and the typed field is inside it),
 * and the whole chunk must fit. Returns 0 if in bounds, -1 if not.
 */
static int hepv3_chunk_ok(const char *buf, unsigned int blen, unsigned int off)
{
	const hep_chunk_t *chunk;
	unsigned int chunk_length;

	if(off + sizeof(hep_chunk_t) > blen)
		return -1;
	chunk = (const hep_chunk_t *)(buf + off);
	chunk_length = ntohs(chunk->length);
	/* the on-wire chunk length includes the 6-byte generic header (see the
	 * encoder in hep.h) */
	if(chunk_length < hepv3_chunk_min_length(
			   ntohs(chunk->vendor_id), ntohs(chunk->type_id))
			|| off + chunk_length > blen)
		return -1;
	return 0;
}

/*
 * Verify that the chunks the receive path dereferences after parsing are all
 * present: ip family and proto, both ports, proto type, and the source and
 * destination address chunks of the family the packet announces (the
 * address chunks are read by that family).
 * Returns 0 if they are, -1 if not.
 */
static int hepv3_required_chunks_ok(const struct hep_generic_recv *hg)
{
	if(hg->ip_family == NULL || hg->ip_proto == NULL || hg->src_port == NULL
			|| hg->dst_port == NULL || hg->proto_t == NULL)
		return -1;
	if(hg->ip_family->data == AF_INET6
			&& (hg->hep_src_ip6 == NULL || hg->hep_dst_ip6 == NULL))
		return -1;
	if(hg->ip_family->data == AF_INET
			&& (hg->hep_src_ip4 == NULL || hg->hep_dst_ip4 == NULL))
		return -1;
	return 0;
}

int parsing_hepv3_message(char *buf, unsigned int len)
{

	union sockaddr_union from;
	union sockaddr_union to;
	struct receive_info ri;
	char *tmp;
	struct ip_addr dst_ip, src_ip;
	struct socket_info *si = 0;
	int tmp_len, i;
	char *payload = NULL;
	unsigned int payload_len = 0;
	struct hep_chunk *chunk;
	struct hep_generic_recv *hg;
	int totelem = 0;
	int chunk_vendor = 0, chunk_type = 0, chunk_length = 0;
	int total_length = 0;
	static char ipbuf1[IP_ADDR_MAX_STR_SIZE];
	static char portbuf1[INT2STR_MAX_LEN];


	hg = (struct hep_generic_recv *)pkg_malloc(sizeof(struct hep_generic_recv));
	if(hg == NULL) {
		PKG_MEM_ERROR_FMT("for hg\n");
		return -1;
	}

	memset(hg, 0, sizeof(struct hep_generic_recv));


	memset(heptime, 0, sizeof(struct hep_timeinfo));


	/* HEADER */
	hg->header = (hep_ctrl_t *)(buf);

	/* bound parsing by the bytes actually received (see hepv3_total_length) */
	total_length = hepv3_total_length(buf, len);
	if(total_length < 0)
		goto error;

	ri.src_port = 0;
	ri.dst_port = 0;
	dst_ip.af = 0;
	src_ip.af = 0;

	payload = NULL;
	correlation_id = NULL;
	authkey = NULL;

	i = sizeof(hep_ctrl_t);

	while(i < total_length) {

		/*OUR TMP DATA */
		tmp = buf + i;

		/* bounds-check the chunk before dereferencing any field */
		if(hepv3_chunk_ok(buf, total_length, i) < 0)
			goto error;

		chunk = (struct hep_chunk *)tmp;

		chunk_vendor = ntohs(chunk->vendor_id);
		chunk_type = ntohs(chunk->type_id);
		chunk_length = ntohs(chunk->length);

		/* SKIP not general Chunks */
		if(chunk_vendor != 0) {
			i += chunk_length;
		} else {
			switch(chunk_type) {

				case 0:
					goto error;
					break;

				case 1:
					hg->ip_family = (hep_chunk_uint8_t *)(tmp);
					i += chunk_length;
					totelem++;
					break;
				case 2:
					hg->ip_proto = (hep_chunk_uint8_t *)(tmp);
					i += chunk_length;
					totelem++;
					break;
				case 3:
					hg->hep_src_ip4 = (hep_chunk_ip4_t *)(tmp);
					i += chunk_length;
					src_ip.af = AF_INET;
					src_ip.len = 4;
					src_ip.u.addr32[0] = hg->hep_src_ip4->data.s_addr;
					totelem++;
					break;
				case 4:
					hg->hep_dst_ip4 = (hep_chunk_ip4_t *)(tmp);
					i += chunk_length;
					dst_ip.af = AF_INET;
					dst_ip.len = 4;
					dst_ip.u.addr32[0] = hg->hep_dst_ip4->data.s_addr;
					totelem++;

					break;
				case 5:
					hg->hep_src_ip6 = (hep_chunk_ip6_t *)(tmp);
					i += chunk_length;
					src_ip.af = AF_INET6;
					src_ip.len = 16;
					memcpy(src_ip.u.addr, &hg->hep_src_ip6->data, 16);
					totelem++;
					break;
				case 6:
					hg->hep_dst_ip6 = (hep_chunk_ip6_t *)(tmp);
					i += chunk_length;
					dst_ip.af = AF_INET6;
					dst_ip.len = 16;
					memcpy(dst_ip.u.addr, &hg->hep_dst_ip6->data, 16);
					totelem++;
					break;

				case 7:
					hg->src_port = (hep_chunk_uint16_t *)(tmp);
					ri.src_port = ntohs(hg->src_port->data);
					i += chunk_length;
					totelem++;
					break;

				case 8:
					hg->dst_port = (hep_chunk_uint16_t *)(tmp);
					ri.dst_port = ntohs(hg->dst_port->data);
					i += chunk_length;
					totelem++;
					break;
				case 9:
					hg->time_sec = (hep_chunk_uint32_t *)(tmp);
					heptime->tv_sec = ntohl(hg->time_sec->data);
					i += chunk_length;
					totelem++;
					break;

				case 10:
					hg->time_usec = (hep_chunk_uint32_t *)(tmp);
					heptime->tv_usec = ntohl(hg->time_usec->data);
					i += chunk_length;
					totelem++;
					break;

				case 11:
					hg->proto_t = (hep_chunk_uint8_t *)(tmp);
					i += chunk_length;
					totelem++;
					break;

				case 12:
					hg->capt_id = (hep_chunk_uint32_t *)(tmp);
					heptime->captid = ntohl(hg->capt_id->data);
					i += chunk_length;
					totelem++;
					break;

				case 13:
					hg->keep_tm = (hep_chunk_uint16_t *)(tmp);
					i += chunk_length;
					break;

				case 14:
					authkey = (char *)tmp + sizeof(hep_chunk_t);
					i += chunk_length;
					break;

				case 15:
					hg->payload_chunk = (hep_chunk_t *)(tmp);
					payload = (char *)tmp + sizeof(hep_chunk_t);
					payload_len = chunk_length - sizeof(hep_chunk_t);
					i += chunk_length;
					totelem++;
					break;
				case 17:

					correlation_id = (char *)tmp + sizeof(hep_chunk_t);
					i += chunk_length;
					break;


				default:
					i += chunk_length;
					break;
			}
		}
	}

	/* CHECK how much elements */
	if(totelem < 9) {
		LM_ERR("Not all elements [%d]\n", totelem);
		goto done;
	}

	if(hepv3_required_chunks_ok(hg) < 0) {
		LM_ERR("required chunks missing\n");
		goto done;
	}

	if(dst_ip.af == 0 || src_ip.af == 0) {
		LM_ERR("NO IP's set\n");
		goto done;
	}


	ip_addr2su(&to, &dst_ip, ri.dst_port);
	ip_addr2su(&from, &src_ip, ri.src_port);

	ri.src_su = from;
	su2ip_addr(&ri.src_ip, &from);
	su2ip_addr(&ri.dst_ip, &to);

	if(hg->ip_proto->data == IPPROTO_TCP)
		ri.proto = PROTO_TCP;
	else if(hg->ip_proto->data == IPPROTO_UDP)
		ri.proto = PROTO_UDP;

	/* a little bit memory */
	si = (struct socket_info *)pkg_malloc(sizeof(struct socket_info));
	if(si == 0) {
		PKG_MEM_ERROR_FMT("for socket_info\n");
		goto error;
	}

	memset(si, 0, sizeof(struct socket_info));
	si->address = ri.dst_ip;
	si->socket = -1;

	/* set port & proto */
	si->port_no = ri.dst_port;

	if(hg->ip_proto->data == IPPROTO_TCP)
		si->proto = PROTO_TCP;
	else if(hg->ip_proto->data == IPPROTO_UDP)
		si->proto = PROTO_UDP;

	si->flags = 0;
	si->addr_info_lst = 0;

	si->address_str.len =
			ip_addr2sbuf(&si->address, ipbuf1, sizeof(ipbuf1) - 1);
	ipbuf1[si->address_str.len] = 0;
	si->address_str.s = ipbuf1;

	si->port_no_str.s =
			int2strbuf(si->port_no, portbuf1, INT2STR_MAX_LEN, &tmp_len);
	si->port_no_str.len = tmp_len;

	si->name.len = si->address_str.len;
	si->name.s = si->address_str.s;
	ri.bind_address = si;

	if(payload != NULL) {
		/* and now receive message */
		if(hg->proto_t->data == 5)
			receive_logging_json_msg(payload, payload_len, hg, "rtcp_capture");
		else if(hg->proto_t->data == 32)
			receive_logging_json_msg(
					payload, payload_len, hg, "report_capture");
		else if(hg->proto_t->data == 99)
			receive_logging_json_msg(
					payload, payload_len, hg, "report_capture");
		else if(hg->proto_t->data == 100)
			receive_logging_json_msg(payload, payload_len, hg, "logs_capture");
		else
			receive_msg(payload, payload_len, &ri);
	}

done:
	if(si)
		pkg_free(si);
	if(hg)
		pkg_free(hg);

	return 1;

error:

	if(si)
		pkg_free(si);
	if(hg)
		pkg_free(hg);

	return -1;
}


int hepv3_message_parse(char *buf, unsigned int len, sip_msg_t *msg)
{

	union sockaddr_union from;
	union sockaddr_union to;
	char *tmp;
	struct ip_addr dst_ip, src_ip;
	struct socket_info *si = 0;
	int i;
	char *payload = NULL;
	unsigned int payload_len = 0;
	struct hep_chunk *chunk;
	struct hep_generic_recv *hg;
	int totelem = 0;
	int chunk_vendor = 0, chunk_type = 0, chunk_length = 0;
	int total_length = 0;
	int ret = 0;

	hg = (struct hep_generic_recv *)pkg_malloc(sizeof(struct hep_generic_recv));
	if(hg == NULL) {
		PKG_MEM_ERROR_FMT("for hg\n");
		return -1;
	}

	memset(hg, 0, sizeof(struct hep_generic_recv));


	memset(heptime, 0, sizeof(struct hep_timeinfo));


	/* HEADER */
	hg->header = (hep_ctrl_t *)(buf);

	/* bound parsing by the bytes actually received (see hepv3_total_length) */
	total_length = hepv3_total_length(buf, len);
	if(total_length < 0)
		goto error;

	dst_ip.af = 0;
	src_ip.af = 0;

	payload = NULL;
	correlation_id = NULL;
	authkey = NULL;

	i = sizeof(hep_ctrl_t);

	while(i < total_length) {

		/*OUR TMP DATA */
		tmp = buf + i;

		/* bounds-check the chunk before dereferencing any field */
		if(hepv3_chunk_ok(buf, total_length, i) < 0)
			goto error;

		chunk = (struct hep_chunk *)tmp;

		chunk_vendor = ntohs(chunk->vendor_id);
		chunk_type = ntohs(chunk->type_id);
		chunk_length = ntohs(chunk->length);

		/* SKIP not general Chunks */
		if(chunk_vendor != 0) {
			i += chunk_length;
		} else {
			switch(chunk_type) {

				case 0:
					goto error;
					break;

				case 1:
					hg->ip_family = (hep_chunk_uint8_t *)(tmp);
					i += chunk_length;
					totelem++;
					break;
				case 2:
					hg->ip_proto = (hep_chunk_uint8_t *)(tmp);
					i += chunk_length;
					totelem++;
					break;
				case 3:
					hg->hep_src_ip4 = (hep_chunk_ip4_t *)(tmp);
					i += chunk_length;
					src_ip.af = AF_INET;
					src_ip.len = 4;
					src_ip.u.addr32[0] = hg->hep_src_ip4->data.s_addr;
					totelem++;
					break;
				case 4:
					hg->hep_dst_ip4 = (hep_chunk_ip4_t *)(tmp);
					i += chunk_length;
					dst_ip.af = AF_INET;
					dst_ip.len = 4;
					dst_ip.u.addr32[0] = hg->hep_dst_ip4->data.s_addr;
					totelem++;

					break;
				case 5:
					hg->hep_src_ip6 = (hep_chunk_ip6_t *)(tmp);
					i += chunk_length;
					src_ip.af = AF_INET6;
					src_ip.len = 16;
					memcpy(src_ip.u.addr, &hg->hep_src_ip6->data, 16);
					totelem++;
					break;
				case 6:
					hg->hep_dst_ip6 = (hep_chunk_ip6_t *)(tmp);
					i += chunk_length;
					dst_ip.af = AF_INET6;
					dst_ip.len = 16;
					memcpy(dst_ip.u.addr, &hg->hep_dst_ip6->data, 16);
					totelem++;
					break;

				case 7:
					hg->src_port = (hep_chunk_uint16_t *)(tmp);
					msg->rcv.src_port = ntohs(hg->src_port->data);
					i += chunk_length;
					totelem++;
					break;

				case 8:
					hg->dst_port = (hep_chunk_uint16_t *)(tmp);
					msg->rcv.dst_port = ntohs(hg->dst_port->data);
					i += chunk_length;
					totelem++;
					break;
				case 9:
					hg->time_sec = (hep_chunk_uint32_t *)(tmp);
					heptime->tv_sec = ntohl(hg->time_sec->data);
					i += chunk_length;
					totelem++;
					break;

				case 10:
					hg->time_usec = (hep_chunk_uint32_t *)(tmp);
					heptime->tv_usec = ntohl(hg->time_usec->data);
					i += chunk_length;
					totelem++;
					break;

				case 11:
					hg->proto_t = (hep_chunk_uint8_t *)(tmp);
					i += chunk_length;
					totelem++;
					break;

				case 12:
					hg->capt_id = (hep_chunk_uint32_t *)(tmp);
					i += chunk_length;
					heptime->captid = ntohl(hg->capt_id->data);
					totelem++;
					break;

				case 13:
					hg->keep_tm = (hep_chunk_uint16_t *)(tmp);
					i += chunk_length;
					break;

				case 14:
					authkey = (char *)tmp + sizeof(hep_chunk_t);
					i += chunk_length;
					break;

				case 15:
					hg->payload_chunk = (hep_chunk_t *)(tmp);
					payload = (char *)tmp + sizeof(hep_chunk_t);
					payload_len = chunk_length - sizeof(hep_chunk_t);
					i += chunk_length;
					totelem++;
					break;
				case 17:

					correlation_id = (char *)tmp + sizeof(hep_chunk_t);
					i += chunk_length;
					break;


				default:
					i += chunk_length;
					break;
			}
		}
	}

	/* CHECK how much elements */
	if(totelem < 9) {
		LM_ERR("Not all elements [%d]\n", totelem);
		goto done;
	}

	if(hepv3_required_chunks_ok(hg) < 0) {
		LM_ERR("required chunks missing\n");
		goto done;
	}

	if(dst_ip.af == 0 || src_ip.af == 0) {
		LM_ERR("NO IP's set\n");
		goto done;
	}


	ip_addr2su(&to, &dst_ip, msg->rcv.dst_port);
	ip_addr2su(&from, &src_ip, msg->rcv.src_port);

	msg->rcv.src_su = from;
	su2ip_addr(&msg->rcv.src_ip, &from);
	su2ip_addr(&msg->rcv.dst_ip, &to);

	if(hg->ip_proto->data == IPPROTO_TCP)
		msg->rcv.proto = PROTO_TCP;
	else if(hg->ip_proto->data == IPPROTO_UDP)
		msg->rcv.proto = PROTO_UDP;

	if(payload != NULL) {
		ret = len - payload_len;
		msg->buf = payload;
		msg->len = payload_len;
	}


done:

	//if(si) pkg_free(si);
	if(hg)
		pkg_free(hg);

	return ret;

error:

	if(si)
		pkg_free(si);
	if(hg)
		pkg_free(hg);

	return -1;
}

int hepv2_message_parse(char *buf, unsigned int len, sip_msg_t *msg)
{

	int hl;
	struct hep_hdr *heph;
	struct ip_addr dst_ip, src_ip;
	char *hep_payload, *end, *hep_ip;
	struct hep_iphdr *hepiph = NULL;

	struct hep_timehdr *heptime_tmp = NULL;
	memset(heptime, 0, sizeof(struct hep_timeinfo));

	struct hep_ip6hdr *hepip6h = NULL;

	correlation_id = NULL;
	authkey = NULL;

	hep_offset = 0;

	hl = hep_offset = sizeof(struct hep_hdr);
	end = buf + len;
	if(unlikely(len < hep_offset)) {
		LOG(L_ERR,
				"ERROR: sipcapture:hep_msg_received len less than offset "
				"[%i] vs [%i]\n",
				len, hep_offset);
		return -1;
	}

	/* hep_hdr */
	heph = (struct hep_hdr *)buf;

	switch(heph->hp_f) {
		case AF_INET:
			hl += sizeof(struct hep_iphdr);
			break;
		case AF_INET6:
			hl += sizeof(struct hep_ip6hdr);
			break;
		default:
			LOG(L_ERR,
					"ERROR: sipcapture:hep_msg_received:  unsupported "
					"family [%d]\n",
					heph->hp_f);
			return -1;
	}
	LM_DBG("header offset: %d af: %d\n", hl, (int)heph->hp_f);

	/* PROTO */
	if(heph->hp_p == IPPROTO_UDP)
		msg->rcv.proto = PROTO_UDP;
	else if(heph->hp_p == IPPROTO_TCP)
		msg->rcv.proto = PROTO_TCP;
	else if(heph->hp_p == IPPROTO_IDP)
		msg->rcv.proto = PROTO_TLS; /* fake protocol */
#ifdef USE_SCTP
	else if(heph->hp_p == IPPROTO_SCTP)
		msg->rcv.proto = PROTO_SCTP;
#endif
	else {
		LOG(L_ERR,
				"ERROR: sipcapture:hep_msg_received: unknown protocol [%d]\n",
				heph->hp_p);
		msg->rcv.proto = PROTO_NONE;
	}

	hep_ip = buf + sizeof(struct hep_hdr);

	if(unlikely(hep_ip > end)) {
		LOG(L_ERR, "hep_ip is over buf+len\n");
		return -1;
	}

	switch(heph->hp_f) {
		case AF_INET:
			hep_offset += sizeof(struct hep_iphdr);
			hepiph = (struct hep_iphdr *)hep_ip;
			break;

		case AF_INET6:
			hep_offset += sizeof(struct hep_ip6hdr);
			hepip6h = (struct hep_ip6hdr *)hep_ip;
			break;
	}

	/* VOIP payload */
	hep_payload = buf + hep_offset;

	if(unlikely(hep_payload > end)) {
		LOG(L_ERR, "hep_payload is over buf+len\n");
		return -1;
	}

	/* timing */
	if(heph->hp_v == 2) {
		hep_offset += sizeof(struct hep_timehdr);
		if(unlikely(buf + hep_offset > end)) {
			LOG(L_ERR, "HEPv2 time header "
					   "exceeds packet boundary\n");
			return -1;
		}
		heptime_tmp = (struct hep_timehdr *)hep_payload;

		heptime->tv_sec = to_le(heptime_tmp->tv_sec);
		heptime->tv_usec = to_le(heptime_tmp->tv_usec);
		heptime->captid = heptime_tmp->captid;
	}


	/* fill ip from the packet to dst_ip && to */
	switch(heph->hp_f) {

		case AF_INET:
			dst_ip.af = src_ip.af = AF_INET;
			dst_ip.len = src_ip.len = 4;
			memcpy(&dst_ip.u.addr, &hepiph->hp_dst, 4);
			memcpy(&src_ip.u.addr, &hepiph->hp_src, 4);
			break;

		case AF_INET6:
			dst_ip.af = src_ip.af = AF_INET6;
			dst_ip.len = src_ip.len = 16;
			memcpy(&dst_ip.u.addr, &hepip6h->hp6_dst, 16);
			memcpy(&src_ip.u.addr, &hepip6h->hp6_src, 16);
			break;
	}

	msg->rcv.src_ip = src_ip;
	msg->rcv.src_port = ntohs(heph->hp_sport);

	msg->rcv.dst_ip = dst_ip;
	msg->rcv.dst_port = ntohs(heph->hp_dport);

	if(unlikely(len < (unsigned int)hep_offset)) {
		LOG(L_ERR, "Calculated payload length underflow\n");
		return -1;
	}

	return hep_offset;
}


int hepv3_get_chunk(struct sip_msg *msg, char *buf, unsigned int len,
		int req_chunk, pv_param_t *param, pv_value_t *res)
{

	str tmpstr;
	char *tmp;
	int i;
	struct hep_chunk *chunk;
	struct hep_generic_recv *hg;
	int chunk_vendor = 0, chunk_type = 0, chunk_length = 0;
	int total_length = 0;
	int ret = 0;
	static char ipstr[INET6_ADDRSTRLEN];

	if(memcmp(buf, "\x48\x45\x50\x33", 4)
			&& !memcmp(buf, "\x45\x45\x50\x31", 4)) {

		LM_ERR("not hep 3 protocol");
		pv_get_uintval(msg, param, res, -1);
		return -1;
	}

	hg = (struct hep_generic_recv *)pkg_malloc(sizeof(struct hep_generic_recv));
	if(hg == NULL) {
		PKG_MEM_ERROR_FMT("for hg\n");
		return -1;
	}

	memset(hg, 0, sizeof(struct hep_generic_recv));

	/* HEADER */
	hg->header = (hep_ctrl_t *)(buf);

	/* bound parsing by the bytes actually received (see hepv3_total_length) */
	total_length = hepv3_total_length(buf, len);
	if(total_length < 0)
		goto error;

	i = sizeof(hep_ctrl_t);

	while(i < total_length) {

		/*OUR TMP DATA */
		tmp = buf + i;

		/* bounds-check the chunk before dereferencing any field */
		if(hepv3_chunk_ok(buf, total_length, i) < 0)
			goto error;

		chunk = (struct hep_chunk *)tmp;

		chunk_vendor = ntohs(chunk->vendor_id);
		chunk_type = ntohs(chunk->type_id);
		chunk_length = ntohs(chunk->length);

		/* SKIP not general Chunks */
		if(chunk_vendor != 0) {
			i += chunk_length;
		} else {
			if(chunk_type != req_chunk) {
				i += chunk_length;
				continue;
			}

			switch(chunk_type) {

				case 0:
					goto error;
					break;

				case 1:
					hg->ip_family = (hep_chunk_uint8_t *)(tmp);
					ret = pv_get_uintval(msg, param, res, hg->ip_family->data);
					goto done;
				case 2:
					hg->ip_proto = (hep_chunk_uint8_t *)(tmp);
					ret = pv_get_uintval(msg, param, res, hg->ip_proto->data);
					goto done;
				case 3:
					hg->hep_src_ip4 = (hep_chunk_ip4_t *)(tmp);
					inet_ntop(AF_INET, &(hg->hep_src_ip4->data), ipstr,
							INET_ADDRSTRLEN);
					tmpstr.s = ipstr;
					tmpstr.len = strlen(ipstr);
					ret = pv_get_strval(msg, param, res, &tmpstr);
					goto done;
				case 4:
					hg->hep_dst_ip4 = (hep_chunk_ip4_t *)(tmp);
					inet_ntop(AF_INET, &(hg->hep_dst_ip4->data), ipstr,
							INET_ADDRSTRLEN);
					tmpstr.s = ipstr;
					tmpstr.len = strlen(ipstr);
					ret = pv_get_strval(msg, param, res, &tmpstr);
					goto done;
				case 5:
					hg->hep_src_ip6 = (hep_chunk_ip6_t *)(tmp);
					inet_ntop(AF_INET6, &(hg->hep_src_ip6->data), ipstr,
							INET6_ADDRSTRLEN);
					tmpstr.s = ipstr;
					tmpstr.len = strlen(ipstr);
					ret = pv_get_strval(msg, param, res, &tmpstr);
					goto done;
				case 6:
					hg->hep_dst_ip6 = (hep_chunk_ip6_t *)(tmp);
					inet_ntop(AF_INET6, &(hg->hep_dst_ip6->data), ipstr,
							INET6_ADDRSTRLEN);
					tmpstr.s = ipstr;
					tmpstr.len = strlen(ipstr);
					ret = pv_get_strval(msg, param, res, &tmpstr);
					goto done;
				case 7:
					hg->src_port = (hep_chunk_uint16_t *)(tmp);
					ret = pv_get_uintval(
							msg, param, res, ntohs(hg->src_port->data));
					goto done;
				case 8:
					hg->dst_port = (hep_chunk_uint16_t *)(tmp);
					ret = pv_get_uintval(
							msg, param, res, ntohs(hg->dst_port->data));
					goto done;
				case 9:
					hg->time_sec = (hep_chunk_uint32_t *)(tmp);
					ret = pv_get_uintval(
							msg, param, res, ntohl(hg->time_sec->data));
					goto done;

				case 10:
					hg->time_usec = (hep_chunk_uint32_t *)(tmp);
					ret = pv_get_uintval(
							msg, param, res, ntohl(hg->time_usec->data));
					goto done;

				case 11:
					hg->proto_t = (hep_chunk_uint8_t *)(tmp);
					ret = pv_get_uintval(msg, param, res, hg->proto_t->data);
					goto done;

				case 12:
					hg->capt_id = (hep_chunk_uint32_t *)(tmp);
					ret = pv_get_uintval(
							msg, param, res, ntohl(hg->capt_id->data));
					goto done;

				case 13:
					hg->keep_tm = (hep_chunk_uint16_t *)(tmp);
					ret = pv_get_uintval(
							msg, param, res, ntohs(hg->keep_tm->data));
					goto done;

				case 14:
					tmpstr.s = (char *)tmp + sizeof(hep_chunk_t);
					tmpstr.len = chunk_length - sizeof(hep_chunk_t);
					ret = pv_get_strval(msg, param, res, &tmpstr);
					goto done;

				case 15:
					hg->payload_chunk = (hep_chunk_t *)(tmp);
					tmpstr.s = (char *)tmp + sizeof(hep_chunk_t);
					tmpstr.len = chunk_length - sizeof(hep_chunk_t);
					ret = pv_get_strval(msg, param, res, &tmpstr);
					goto done;
				case 17:
					tmpstr.s = (char *)tmp + sizeof(hep_chunk_t);
					tmpstr.len = chunk_length - sizeof(hep_chunk_t);
					ret = pv_get_strval(msg, param, res, &tmpstr);
					goto done;
				default:
					ret = pv_get_uintval(msg, param, res, -1);
					goto done;
			}
		}
	}

done:

	//if(si) pkg_free(si);
	if(hg)
		pkg_free(hg);
	return ret;

error:

	if(hg)
		pkg_free(hg);
	ret = pv_get_uintval(msg, param, res, -1);
	return -1;
}
