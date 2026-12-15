/**
 * MSRP module - sending own SEND requests (RFC 4975)
 *
 * Written by Abdul Karim Barbour <a(dot)barbour(at)telekom(punkt)de>
 *
 * This file is part of Kamailio, a free SIP server.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * This file is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version
 *
 * This file is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *
 */

/*
 * An endpoint of an MSRP session - an application server that keeps
 * messages for a user and hands them over later, for example - sends its
 * own messages: SEND requests it builds itself (RFC 4975 7.1), not frames
 * it relays. The message is sent in chunks of at most 2048 octets, each
 * with a complete Byte-Range, so none has to be interruptible (RFC 4975
 * 7.1, 7.1.1). The connection is the one the peer opened (the passive
 * endpoint of the session, RFC 4975 5.4, RFC 6135) or, without one, a
 * connection to the first URI of the To-Path (the active endpoint).
 */

#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "../../core/dprint.h"
#include "../../core/ut.h"
#include "../../core/events.h"
#include "../../core/ip_addr.h"
#include "../../core/tcp_conn.h"
#include "../../core/tcp_server.h"
#include "../../core/cfg_core.h"
#include "../../core/rand/cryptorand.h"

#include "msrp_parser.h"
#include "msrp_netio.h"
#include "msrp_send.h"

/* frame: the headers, the chunk and the end-line */
#define MSRP_SEND_FRAME_SIZE (MSRP_MAX_HDRS_SIZE + MSRP_SEND_CHUNK_SIZE + 64)
/* transaction identifier: 64 random bits as hex, '.', the chunk number */
#define MSRP_SEND_TID_SIZE 32

static char _msrp_send_tid_buf[MSRP_SEND_TID_SIZE];
static str _msrp_send_tid = {_msrp_send_tid_buf, 0};

/**
 * the transaction identifier of the last message sent by this process:
 * that of its first chunk; the further chunks have it followed by '.' and
 * the number of the chunk
 */
str *msrp_send_last_tid(void)
{
	return &_msrp_send_tid;
}

/**
 * a new transaction identifier with 64 bits of randomness (RFC 4975 7.1)
 */
static void msrp_send_new_tid(void)
{
	_msrp_send_tid.len = snprintf(_msrp_send_tid_buf, MSRP_SEND_TID_SIZE,
			"%08x%08x", cryptorand(), cryptorand());
}

/* RFC 4975 7.1: no chunk may contain its own closing end-line. Check all
 * chunk identifiers before sending the first one, so a collision never
 * leaves a partially sent message. */
static int msrp_send_tid_in_body(str *body, str *base)
{
	char tid[MSRP_SEND_TID_SIZE];
	size_t offset, i, end;
	int chunk, tidlen;

	for(offset = 0, chunk = 1; offset < (size_t)body->len;
			offset += MSRP_SEND_CHUNK_SIZE, chunk++) {
		if(chunk == 1) {
			memcpy(tid, base->s, base->len);
			tidlen = base->len;
		} else {
			tidlen = snprintf(
					tid, sizeof(tid), "%.*s.%d", base->len, base->s, chunk);
		}
		end = offset + MSRP_SEND_CHUNK_SIZE;
		if(end > (size_t)body->len)
			end = (size_t)body->len;
		for(i = offset; i + 7 + tidlen < end; i++) {
			if(body->s[i] == '-' && memcmp(body->s + i, "-------", 7) == 0
					&& memcmp(body->s + i + 7, tid, tidlen) == 0
					&& (body->s[i + 7 + tidlen] == '$'
							|| body->s[i + 7 + tidlen] == '+'
							|| body->s[i + 7 + tidlen] == '#'))
				return 1;
		}
	}
	return 0;
}

/**
 * whether a header line has the given name
 */
static int msrp_send_hdr_is(str *line, char *name, int nlen)
{
	return (line->len > nlen && line->s[nlen] == ':'
			&& strncasecmp(line->s, name, nlen) == 0);
}

typedef struct msrp_send_hdrs
{
	str hdrs;		  /* the header lines the script gives */
	str content_type; /* the Content-Type line in hdrs, if any */
} msrp_send_hdrs_t;

/**
 * the next non-empty line of hdrs from *p, without CRLF; RFC 4975 does not
 * limit the number of header fields, so they are walked, not stored
 */
static int msrp_send_next_hdr(char **p, char *end, str *line)
{
	char *eol;

	while(*p < end) {
		eol = q_memchr(*p, '\n', end - *p);
		line->s = *p;
		line->len = (eol ? eol : end) - *p;
		*p = eol ? eol + 1 : end;
		if(line->len > 0 && line->s[line->len - 1] == '\r')
			line->len--;
		if(line->len > 0)
			return 1;
	}
	return 0;
}

/**
 * splits and checks the headers the script gives: they carry the
 * Message-ID (RFC 4975 7.1), the report headers and, for a message with a
 * body, its Content-Type and other MIME headers; To-Path, From-Path and
 * Byte-Range are this function's
 */
static int msrp_send_parse_hdrs(str *hdrs, int has_body, msrp_send_hdrs_t *h)
{
	char *p;
	char *end;
	char *colon;
	str line;
	int msgid = 0;

	memset(h, 0, sizeof(msrp_send_hdrs_t));
	if(hdrs == NULL || hdrs->s == NULL) {
		LM_ERR("no headers - a SEND needs a Message-ID\n");
		return -1;
	}
	h->hdrs = *hdrs;
	p = hdrs->s;
	end = hdrs->s + hdrs->len;
	while(msrp_send_next_hdr(&p, end, &line)) {
		char *name_end = q_memchr(line.s, ':', line.len);
		char *ch;

		/* RFC 4975 section 9: ext-header = hname ":" SP hval,
		 * with hname beginning with ALPHA. Check before serializing SEND. */
		if(name_end == NULL || name_end == line.s) {
			LM_ERR("invalid MSRP header line (missing name or colon)\n");
			return -1;
		}
		if(!((*line.s >= 'A' && *line.s <= 'Z')
				   || (*line.s >= 'a' && *line.s <= 'z'))
				|| name_end + 1 >= line.s + line.len || name_end[1] != ' ') {
			LM_ERR("invalid MSRP header syntax (name or space after colon)\n");
			return -1;
		}
		for(ch = line.s; ch < name_end; ch++) {
			unsigned char c = (unsigned char)*ch;
			if(!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
					   || (c >= '0' && c <= '9')
					   || (c != 0 && strchr("!#$%&'*+-.^_`{|}~", c) != NULL))) {
				LM_ERR("invalid MSRP header name\n");
				return -1;
			}
		}
		for(ch = name_end + 1; ch < line.s + line.len; ch++) {
			unsigned char c = (unsigned char)*ch;
			if((c < 0x20 && c != '\t') || c == 0x7f) {
				LM_ERR("control character in MSRP header value\n");
				return -1;
			}
		}
		if(msrp_send_hdr_is(&line, "To-Path", 7)
				|| msrp_send_hdr_is(&line, "From-Path", 9)
				|| msrp_send_hdr_is(&line, "Byte-Range", 10)) {
			colon = q_memchr(line.s, ':', line.len);
			LM_ERR("header set by msrp_send() was supplied by caller: %.*s\n",
					(int)(colon - line.s), line.s);
			return -1;
		}
		if(!has_body && line.len > 8
				&& strncasecmp(line.s, "Content-", 8) == 0) {
			/* RFC 4975 7.1: no MIME headers without a body */
			colon = q_memchr(line.s, ':', line.len);
			LM_ERR("MIME header without a body: %.*s\n",
					colon ? (int)(colon - line.s) : line.len, line.s);
			return -1;
		}
		if(msrp_send_hdr_is(&line, "Message-ID", 10))
			msgid++;
		if(msrp_send_hdr_is(&line, "Content-Type", 12)) {
			if(h->content_type.s != NULL) {
				LM_ERR("more than one Content-Type\n");
				return -1;
			}
			h->content_type = line;
		}
	}
	if(msgid != 1) {
		LM_ERR("a SEND needs exactly one Message-ID header (%d)\n", msgid);
		return -1;
	}
	if(has_body && h->content_type.s == NULL) {
		LM_ERR("a SEND with a body needs a Content-Type header\n");
		return -1;
	}
	return 0;
}

/**
 * where the frames go: the connection with the given id, or one to the
 * first URI of the To-Path
 */
static int msrp_send_set_dst(int conid, str *tpath, struct dest_info *dst)
{
	struct tcp_connection *con;
	snd_flags_t sflags = {0};
	str uri;
	char *sp;

	if(conid > 0) {
		con = tcpconn_get(conid, 0, 0, 0, 0);
		if(con == NULL) {
			LM_DBG("connection %d not found\n", conid);
			return -2;
		}
		init_dst_from_rcv(dst, &con->rcv);
		dst->id = conid;
		dst->send_flags.f |= SND_F_FORCE_CON_REUSE;
		tcpconn_chld_put(con);
		return 0;
	}

	uri = *tpath;
	sp = q_memchr(uri.s, ' ', uri.len);
	if(sp != NULL)
		uri.len = sp - uri.s;
	if(msrp_uri_to_dstinfo(NULL, dst, NULL, sflags, &uri) == NULL) {
		LM_ERR("cannot send to [%.*s]\n", uri.len, uri.s);
		return -1;
	}
	return 0;
}

/**
 * sends a frame
 */
static int msrp_send_frame(struct dest_info *dst, char *buf, int len)
{
	struct tcp_connection *con;
	sr_event_param_t evp = {0};
	ws_event_info_t wsev;
	int ret;

	if(unlikely((dst->proto == PROTO_WS || dst->proto == PROTO_WSS)
				&& sr_event_enabled(SREV_TCP_WS_FRAME_OUT))) {
		con = tcpconn_get(dst->id, 0, 0, 0, 0);
		if(con == NULL) {
			LM_WARN("WebSocket connection %d not found\n", dst->id);
			return -2;
		}
		memset(&wsev, 0, sizeof(ws_event_info_t));
		wsev.type = SREV_TCP_WS_FRAME_OUT;
		wsev.buf = buf;
		wsev.len = len;
		wsev.id = con->id;
		evp.data = (void *)&wsev;
		ret = sr_event_exec(SREV_TCP_WS_FRAME_OUT, &evp);
		tcpconn_chld_put(con);
		return (ret < 0) ? -1 : 0;
	}
	if(tcp_send(dst, 0, buf, len) < 0) {
		LM_ERR("sending MSRP frame failed: connection=%d protocol=%d "
			   "bytes=%d\n",
				dst->id, dst->proto, len);
		return -1;
	}
	return 0;
}

#define msrp_send_append(val, vlen)                                  \
	do {                                                             \
		int append_len = (vlen);                                     \
		if(append_len < 0                                            \
				|| (size_t)append_len                                \
						   >= sizeof(frame) - (size_t)(p - frame)) { \
			LM_ERR("frame too large\n");                             \
			return -1;                                               \
		}                                                            \
		memcpy(p, (val), (size_t)append_len);                        \
		p += append_len;                                             \
	} while(0)

/**
 * sends a message as SEND requests on the connection with the id conid,
 * or, with conid 0, towards the first URI of tpath
 * - tpath, fpath: the To-Path and From-Path of the session (RFC 4975 7.1)
 * - hdrs: the further headers, each ending with CRLF: the Message-ID and,
 *   with a body, the Content-Type (sent last) and other MIME headers
 * - body: the message, may be empty (a SEND only to bind the connection,
 *   RFC 4975 5.4)
 * returns 0 when all chunks were sent, -2 when the connection is gone,
 * -1 on any other error
 */
int msrp_send(int conid, str *tpath, str *fpath, str *hdrs, str *body)
{
	char frame[MSRP_SEND_FRAME_SIZE];
	char tid[MSRP_SEND_TID_SIZE];
	char brange[64];
	msrp_send_hdrs_t h;
	struct dest_info dst;
	str line;
	char *hp;
	char *p;
	int tidlen;
	int blen;
	int total;
	int start;
	int clen;
	int chunk;
	int ret;
	int attempt;

	_msrp_send_tid.len = 0;
	if(tpath == NULL || tpath->len <= 0 || fpath == NULL || fpath->len <= 0) {
		LM_ERR("To-Path and From-Path are needed\n");
		return -1;
	}
	total = (body != NULL && body->s != NULL) ? body->len : 0;
	if(msrp_send_parse_hdrs(hdrs, total > 0, &h) < 0)
		return -1;

	init_dest_info(&dst);
	ret = msrp_send_set_dst(conid, tpath, &dst);
	if(ret < 0)
		return ret;

	for(attempt = 0; attempt < 8; attempt++) {
		msrp_send_new_tid();
		if(total <= 0 || !msrp_send_tid_in_body(body, &_msrp_send_tid))
			break;
	}
	if(attempt == 8) {
		LM_ERR("could not find an MSRP transaction ID absent from the body\n");
		return -1;
	}
	start = 1;
	chunk = 1;
	do {
		clen = total - start + 1;
		if(clen > MSRP_SEND_CHUNK_SIZE)
			clen = MSRP_SEND_CHUNK_SIZE;
		if(chunk == 1) {
			memcpy(tid, _msrp_send_tid.s, _msrp_send_tid.len);
			tidlen = _msrp_send_tid.len;
		} else {
			tidlen = snprintf(tid, MSRP_SEND_TID_SIZE, "%.*s.%d",
					_msrp_send_tid.len, _msrp_send_tid.s, chunk);
		}

		p = frame;
		msrp_send_append("MSRP ", 5);
		msrp_send_append(tid, tidlen);
		msrp_send_append(" SEND\r\nTo-Path: ", 16);
		msrp_send_append(tpath->s, tpath->len);
		msrp_send_append("\r\nFrom-Path: ", 13);
		msrp_send_append(fpath->s, fpath->len);
		msrp_send_append("\r\n", 2);
		hp = h.hdrs.s;
		while(msrp_send_next_hdr(&hp, h.hdrs.s + h.hdrs.len, &line)) {
			if(line.s == h.content_type.s)
				continue;
			msrp_send_append(line.s, line.len);
			msrp_send_append("\r\n", 2);
		}
		/* empty: 1-0/0; else the octets of this chunk (RFC 4975 7.1.1) */
		blen = snprintf(brange, sizeof(brange), "Byte-Range: %d-%d/%d\r\n",
				start, start + clen - 1, total);
		msrp_send_append(brange, blen);
		if(total > 0) {
			/* Content-Type last, then the body (RFC 4975 7.1) */
			msrp_send_append(h.content_type.s, h.content_type.len);
			msrp_send_append("\r\n\r\n", 4);
			msrp_send_append(body->s + start - 1, clen);
			msrp_send_append("\r\n", 2);
		}
		msrp_send_append("-------", 7);
		msrp_send_append(tid, tidlen);
		/* '+': more chunks follow, '$': the last one */
		msrp_send_append((start + clen - 1 < total) ? "+\r\n" : "$\r\n", 3);

		LM_DBG("chunk %d of [%.*s]: %d octets\n", chunk, _msrp_send_tid.len,
				_msrp_send_tid.s, clen);
		ret = msrp_send_frame(&dst, frame, p - frame);
		if(ret < 0)
			return ret;
		start += clen;
		chunk++;
	} while(start <= total);

	return 0;
}
