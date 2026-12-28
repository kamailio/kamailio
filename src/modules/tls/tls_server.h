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
	tls_domains_cfg_t *cfg; /* Configuration used for this connection */
	str dom;				/* tls_domain_str() for this connection */
	SSL *ssl;				/* SSL context used for the connection */
	BIO *rwbio;				/* bio used for read/write
							 * (openssl code might add buffering BIOs so
							 * it's better to remember our original BIO) */
	tls_ct_q *ct_wq;
	struct tls_rd_buf *enc_rd_buf;
	unsigned int flags;
	enum tls_conn_states state;
	int run_conn_out_pending; /* tcp_main_threads>0: tls:connection-out should not
							   * run on a PROC_TCP_MAIN mtops thread; this flag
							   * marks deferred execution */
	struct tcp_connection *tcp_conn; /* keylog tuple and SNI profile lookup
									  * (memory bio, no fd) */

	char *ssl_servername;
	char *ssl_cipher_name;
	char ssl_cipher_desc[256];
	char ssl_version[32];
	int ssl_cipher_bits;
	long ssl_verify_result;

	unsigned char *ssl_my_cert;	  /* shared memory - must be free'd  */
	int ssl_my_cert_len;		  /* shared memory must be free'd */
	unsigned char *ssl_peer_cert; /* shared memory must be free'd */
	int ssl_peer_cert_len;		  /* shared memory must be free'd */

	unsigned char *ssl_cert_chain;
	int ssl_cert_chain_len;

	/* protects the ssl_* cached fields above: they are rebuilt after a
	 * renegotiation by the process owning the SSL*, while other processes
	 * (or tcp_main threads) may be reading them */
	gen_lock_t cache_lock;
} tls_extra_data_t;

#define tls_ssl_cache_lock(ed) lock_get(&(ed)->cache_lock)
#define tls_ssl_cache_unlock(ed) lock_release(&(ed)->cache_lock)

void tls_refresh_ssl_cache(struct tls_extra_data *data);

/* SSL ex_data slot marking the SSLs of this module (value: their
 * tls_extra_data) */
extern int ksr_tls_ssl_ex_idx;

/* return true if write wants read */
#define tls_write_wants_read(tls_ed) (tls_ed->flags & F_TLS_CON_WR_WANTS_RD)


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

void tls_lookup_event_routes(void);
int tls_run_event_routes(struct tcp_connection *c);
void tls_h_connect_info_f(ksr_coninfo_t *ci);
int ksr_tls_set_connect_server_id(str *srvid);
int ksr_tls_set_connect_server_name(str *sname);

#endif /* _TLS_SERVER_H */
