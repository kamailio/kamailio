/*
 * TLS module - main server part
 *
 * Copyright (C) 2005-2010 iptelorg GmbH
 *
 * This file is part of Kamailio, a free SIP server.
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

/** main tls part (implements the tls hooks that are called from the tcp code).
 * @file tls_server.h
 * @ingroup tls
 * Module: @ref tls
 */


#ifndef _TLS_SERVER_H
#define _TLS_SERVER_H

#include <stdio.h>
#include "../../core/tcp_conn.h"
#include "../../core/tcp_read.h"
#include "../../core/locking.h"
#include "tls_domain.h"
#include "tls_ct_wrq.h"
#include "tls_bio.h"

typedef enum tls_conn_states
{
	S_TLS_NONE = 0,
	S_TLS_ACCEPTING,
	S_TLS_CONNECTING,
	S_TLS_ESTABLISHED
} tls_conn_states_t;

typedef struct tls_rd_buf
{
	unsigned int pos;  /* current position */
	unsigned int size; /* total size (buf) */
	unsigned char buf[1];
} tls_rd_buf_t;

/* tls conn flags */
#define F_TLS_CON_WR_WANTS_RD 1	  /* write wants read */
#define F_TLS_CON_HANDSHAKED 2	  /* connection is handshaked */
#define F_TLS_CON_RENEGOTIATION 4 /* renegotiation by client */

typedef struct tls_extra_data
{
	tls_domains_cfg_t *cfg;		  /* Configuration used for this connection */
	str dom;					  /* tls_domain_str() for this connection */
	WOLFSSL *ssl;				  /* SSL context used for the connection */
	struct tls_bio_mbuf_data mbd; /* I/O context: current rd/wr mbufs */
	tls_ct_q *ct_wq;
	struct tls_rd_buf *enc_rd_buf; /* ciphertext read but not yet decoded */

	unsigned int flags;
	enum tls_conn_states state;
	struct tcp_connection *tcp_conn; /* socket for the SNI profile lookup */

	long ssl_verify_result;
	int ssl_peer_cert_len;
	unsigned char *ssl_peer_cert;
	int ssl_my_cert_len;
	unsigned char *ssl_my_cert;
	int ssl_cert_chain_len;
	unsigned char *ssl_cert_chain;
	char ssl_version[64];
	char *ssl_cipher_name;
	char ssl_cipher_desc[128];
	int ssl_cipher_bits;
	char *ssl_servername;

	/* protects the ssl_* cache above: filled at the end of the handshake in
	 * tcp main, read by tls.list in another process */
	gen_lock_t cache_lock;
} tls_extra_data_t;

#define tls_ssl_cache_lock(ed) lock_get(&(ed)->cache_lock)
#define tls_ssl_cache_unlock(ed) lock_release(&(ed)->cache_lock)


/* return true if write wants read */
#define tls_write_wants_read(tls_ed) (tls_ed->flags & F_TLS_CON_WR_WANTS_RD)

/* wolfSSL_get_error() wrapper: wolfSSL returns its own negative codes for
 * protocol errors (e.g. a fatal alert from the peer): map them to
 * WOLFSSL_ERROR_SSL, as OpenSSL reports them */
static inline int tls_get_error(WOLFSSL *ssl, int ret)
{
	int err = wolfSSL_get_error(ssl, ret);

	return (err < 0) ? WOLFSSL_ERROR_SSL : err;
}


/*
 * Called when new tcp connection is accepted
 */
int tls_h_tcpconn_init_f(struct tcp_connection *c, int sock);

/*
 * clean the extra data upon connection shut down
 */
void tls_h_tcpconn_clean_f(struct tcp_connection *c);

/*
 * shut down the TLS connection
 */
void tls_h_tcpconn_close_f(struct tcp_connection *c, int fd);

int tls_h_match_domain_f(
		struct tcp_connection *c, struct ip_addr *ip, unsigned short port);

int tls_h_match_connections_domain_f(
		struct tcp_connection *l_c, struct tcp_connection *r_c);

int tls_h_encode_f(struct tcp_connection *c, const char **pbuf,
		unsigned int *plen, const char **rest_buf, unsigned int *rest_len,
		snd_flags_t *send_flags);

int tls_h_read_f(struct tcp_connection *c, rd_conn_flags_t *flags);

int tls_h_fix_read_conn(struct tcp_connection *c);

int tls_connect(struct tcp_connection *c, int *error);
int tls_accept(struct tcp_connection *c, int *error);

void tls_h_connect_info_f(ksr_coninfo_t *ci);
int ksr_tls_set_connect_server_id(str *srvid);
int ksr_tls_set_connect_server_name(str *sname);

#endif /* _TLS_SERVER_H */
