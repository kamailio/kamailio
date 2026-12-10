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

#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <string.h>

#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>

#include "../../core/dprint.h"
#include "../../core/str.h"

#include "x2_tls.h"

str x2_tls_certificate = STR_NULL;
str x2_tls_private_key = STR_NULL;
str x2_tls_ca_list = STR_NULL;
int x2_tls_verify_address = 1;

static SSL_CTX *x2_tls_ctx = NULL;

/* Logs and empties the OpenSSL error queue */
static void tls_log_errors(const char *what, const char *name)
{
	char buf[256];
	unsigned long e;
	int n = 0;

	while((e = ERR_get_error()) != 0) {
		ERR_error_string_n(e, buf, sizeof(buf));
		LM_ERR("X2 Destination %s: %s: %s\n", name, what, buf);
		n++;
	}
	if(n == 0)
		LM_ERR("X2 Destination %s: %s failed\n", name, what);
}

int x2_tls_init(void)
{
	if(x2_tls_certificate.len == 0 && x2_tls_private_key.len == 0
			&& x2_tls_ca_list.len == 0)
		return 0;
	/* Mutual authentication: a certificate of our own, and the CA that
	 * vouches for the MDFs */
	if(x2_tls_certificate.len == 0 || x2_tls_private_key.len == 0
			|| x2_tls_ca_list.len == 0) {
		LM_ERR("tls_certificate, tls_private_key and tls_ca_list go "
			   "together\n");
		return -1;
	}
	x2_tls_ctx = SSL_CTX_new(TLS_client_method());
	if(x2_tls_ctx == NULL) {
		tls_log_errors("SSL_CTX_new", "-");
		return -1;
	}
	if(!SSL_CTX_set_min_proto_version(x2_tls_ctx, TLS1_2_VERSION))
		goto error;
	SSL_CTX_set_mode(x2_tls_ctx, SSL_MODE_ENABLE_PARTIAL_WRITE
										 | SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER);
#ifdef SSL_OP_IGNORE_UNEXPECTED_EOF
	/* an MDF gone without close_notify is a closed connection, as over TCP */
	SSL_CTX_set_options(x2_tls_ctx, SSL_OP_IGNORE_UNEXPECTED_EOF);
#endif
	if(SSL_CTX_use_certificate_chain_file(x2_tls_ctx, x2_tls_certificate.s)
			!= 1) {
		LM_ERR("cannot load tls_certificate %s\n", x2_tls_certificate.s);
		goto error;
	}
	if(SSL_CTX_use_PrivateKey_file(
			   x2_tls_ctx, x2_tls_private_key.s, SSL_FILETYPE_PEM)
			!= 1) {
		LM_ERR("cannot load tls_private_key %s\n", x2_tls_private_key.s);
		goto error;
	}
	if(SSL_CTX_check_private_key(x2_tls_ctx) != 1) {
		LM_ERR("tls_private_key does not match tls_certificate\n");
		goto error;
	}
	if(SSL_CTX_load_verify_locations(x2_tls_ctx, x2_tls_ca_list.s, NULL) != 1) {
		LM_ERR("cannot load tls_ca_list %s\n", x2_tls_ca_list.s);
		goto error;
	}
	SSL_CTX_set_verify(x2_tls_ctx, SSL_VERIFY_PEER, NULL);
	return 0;
error:
	tls_log_errors("TLS context", "-");
	x2_tls_destroy();
	return -1;
}

int x2_tls_enabled(void)
{
	return x2_tls_ctx != NULL;
}

void x2_tls_destroy(void)
{
	if(x2_tls_ctx) {
		SSL_CTX_free(x2_tls_ctx);
		x2_tls_ctx = NULL;
	}
}

void *x2_tls_new(int fd, union sockaddr_union *su, const char *name)
{
	struct ip_addr ip;
	SSL *ssl;

	ERR_clear_error();
	ssl = SSL_new(x2_tls_ctx);
	if(ssl == NULL) {
		tls_log_errors("SSL_new", name);
		return NULL;
	}
	if(SSL_set_fd(ssl, fd) != 1) {
		tls_log_errors("SSL_set_fd", name);
		SSL_free(ssl);
		return NULL;
	}
	/* The Destination is an address: the MDF's certificate is to name it */
	if(x2_tls_verify_address) {
		su2ip_addr(&ip, su);
		if(X509_VERIFY_PARAM_set1_ip(SSL_get0_param(ssl), ip.u.addr, ip.len)
				!= 1) {
			tls_log_errors("X509_VERIFY_PARAM_set1_ip", name);
			SSL_free(ssl);
			return NULL;
		}
	}
	SSL_set_connect_state(ssl);
	return ssl;
}

void x2_tls_free(void *ssl)
{
	if(ssl == NULL)
		return;
	/* close_notify, if the socket takes it now; no waiting for the MDF's */
	ERR_clear_error();
	SSL_shutdown(ssl);
	ERR_clear_error();
	SSL_free(ssl);
}

/* What a failed SSL_* call means: -1 with errno EAGAIN when it waits for
 * the socket, with the socket's error when that failed, with EPROTO (the
 * OpenSSL errors logged) otherwise */
static int tls_result(
		SSL *ssl, int ret, short *want, const char *what, const char *name)
{
	int err = errno;

	switch(SSL_get_error(ssl, ret)) {
		case SSL_ERROR_WANT_READ:
			*want = POLLIN;
			errno = EAGAIN;
			return -1;
		case SSL_ERROR_WANT_WRITE:
			*want = POLLOUT;
			errno = EAGAIN;
			return -1;
		case SSL_ERROR_SYSCALL:
			if(ERR_peek_error() == 0) {
				errno = err ? err : ECONNRESET;
				return -1;
			}
			break;
		default:
			break;
	}
	tls_log_errors(what, name);
	errno = EPROTO;
	return -1;
}

int x2_tls_handshake(void *ssl, short *want, const char *name)
{
	long v;
	int ret;

	ERR_clear_error();
	ret = SSL_connect(ssl);
	if(ret == 1) {
		LM_DBG("X2 Destination %s: %s, %s\n", name, SSL_get_version(ssl),
				SSL_get_cipher_name(ssl));
		return 1;
	}
	v = SSL_get_verify_result(ssl);
	if(v != X509_V_OK)
		LM_ERR("X2 Destination %s: certificate not accepted: %s\n", name,
				X509_verify_cert_error_string(v));
	if(tls_result(ssl, ret, want, "TLS handshake", name) == -1
			&& errno == EAGAIN)
		return 0;
	return -1;
}

ssize_t x2_tls_send(
		void *ssl, const void *buf, size_t len, short *want, const char *name)
{
	int ret;

	ERR_clear_error();
	ret = SSL_write(ssl, buf, len > INT_MAX ? INT_MAX : (int)len);
	if(ret > 0)
		return ret;
	return tls_result(ssl, ret, want, "TLS send", name);
}

ssize_t x2_tls_recv(
		void *ssl, void *buf, size_t len, short *want, const char *name)
{
	int ret;

	ERR_clear_error();
	ret = SSL_read(ssl, buf, len > INT_MAX ? INT_MAX : (int)len);
	if(ret > 0)
		return ret;
	if(SSL_get_error(ssl, ret) == SSL_ERROR_ZERO_RETURN)
		return 0;
	return tls_result(ssl, ret, want, "TLS receive", name);
}
