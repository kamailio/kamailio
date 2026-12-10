/*
 * Copyright (C) 2026 Lyubomir Yatanski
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
 */

/* The TLS profile of ETSI TS 103 221-2 clause 6, mandatory with LI_X2 by
 * default (3GPP TS 33.128 5.3.2): TLS 1.2 or 1.3, both ends authenticated
 * with X.509 certificates (33.128 table O.2-2) issued by the LI CA (TS 33.127
 * 8.3.2) */

#ifndef _X2_TLS_H_
#define _X2_TLS_H_

#include <sys/types.h>

#include "../../core/ip_addr.h"

extern str x2_tls_certificate;
extern str x2_tls_private_key;
extern str x2_tls_ca_list;
extern int x2_tls_verify_address;

/* At mod_init: the context, when a certificate is configured */
int x2_tls_init(void);
int x2_tls_enabled(void);
void x2_tls_destroy(void);

/* A client session on a connected socket, to the MDF at su */
void *x2_tls_new(int fd, union sockaddr_union *su, const char *name);
void x2_tls_free(void *ssl);

/* 1 when the handshake is done, 0 when it waits for *want (POLLIN or
 * POLLOUT), -1 when it failed */
int x2_tls_handshake(void *ssl, short *want, const char *name);

/* As send() and recv() on a non-blocking socket: -1 with errno EAGAIN when
 * the session waits for *want, -1 with errno EPROTO on a TLS error (logged),
 * and for recv 0 when the MDF closed the session */
ssize_t x2_tls_send(
		void *ssl, const void *buf, size_t len, short *want, const char *name);
ssize_t x2_tls_recv(
		void *ssl, void *buf, size_t len, short *want, const char *name);

#endif
