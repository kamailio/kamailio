/*
 * TLS module
 *
 * Copyright (C) 2010 iptelorg GmbH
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
/*!
 * \file
 * \brief Kamailio TLS support :: Common functions
 * \ingroup tls
 * Module: \ref tls
 */


#ifndef _TLS_UTIL_H
#define _TLS_UTIL_H

#include "../../core/dprint.h"
#include "../../core/str.h"
#include "tls_cfg.h"
#include "tls_domain.h"

static inline int tls_err_ret(
		char *s, WOLFSSL *ssl, tls_domains_cfg_t **tls_domains_cfg)
{
	long err;
	int ret = 0;
	const char *sn = NULL;
	char ebuf[256];

	if((*tls_domains_cfg)->srv_default->ctx
			&& (*tls_domains_cfg)->srv_default->ctx[0]) {
		if(ssl) {
			sn = wolfSSL_get_servername(ssl, WOLFSSL_SNI_HOST_NAME);
		}
		while((err = ERR_get_error())) {
			ret = 1;
			/* own buffer: mode 2 pool threads log here at the same time */
			wolfSSL_ERR_error_string_n(err, ebuf, sizeof(ebuf));
			ERR("%s%s (sni: %s)\n", s ? s : "", ebuf, (sn) ? sn : "unknown");
		}
	}
	return ret;
}

#define TLS_ERR_RET(r, s)                              \
	do {                                               \
		(r) = tls_err_ret((s), NULL, tls_domains_cfg); \
	} while(0)


#define TLS_ERR(s)                               \
	do {                                         \
		tls_err_ret((s), NULL, tls_domains_cfg); \
	} while(0)

#define TLS_ERR_SSL(s, ssl)                       \
	do {                                          \
		tls_err_ret((s), (ssl), tls_domains_cfg); \
	} while(0)

/*
 * Make a shared memory copy of ASCII zero terminated string
 * Return value: -1 on error
 *                0 on success
 */
int shm_asciiz_dup(char **dest, char *val);


/*
 * Delete old TLS configuration that is not needed anymore
 */
void collect_garbage(void);

void tls_dump_verification_failure(long verification_result);
unsigned char *cert_to_x509_DER(WOLFSSL_X509 *x509, int *out_sz);
WOLFSSL_X509 *x509_DER_to_cert(const unsigned char *der, int len);
unsigned char *stack_to_x509_DER(WOLF_STACK_OF(WOLFSSL_X509) * sk, int *out_sz);
WOLF_STACK_OF(WOLFSSL_X509) * x509_DER_to_stack(unsigned char *buf, int buf_sz);
#endif /* _TLS_UTIL_H */
