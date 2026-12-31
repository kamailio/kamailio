/*
 * - helper to mask the password in connection URLs before logging them
 *
 * Copyright (C) 2026 The Kamailio Project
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
 *
 */
/** Kamailio core :: mask the password of a connection URL for logging.
 * @file
 * @ingroup core
 *
 * Several components take credentials only inside a connection URL
 * (database URLs, NATS URLs, AMQP URLs), so the URL itself must never be
 * printed plain: log files, aggregators and support tickets are read by
 * people and systems that should not hold the password. Use
 * url_mask_password() to render such a URL for a log message or an RPC
 * reply, keeping scheme, username, host, port, database and query readable
 * so the failing target stays identifiable.
 */

#ifndef url_mask_h
#define url_mask_h

#include <string.h>

/**
 * Copy a connection URL into a caller-supplied buffer, replacing the
 * password in the userinfo with "xxxx".
 *
 * The password is the part between the first ':' of the userinfo and the
 * last '@' before the path, so a password containing '@' is masked whole.
 * A URL without a password (no userinfo, a username only, an empty
 * password, or no scheme separator at all) is copied unchanged. The
 * function never allocates, so it is safe on error paths.
 *
 * @param url     the URL, not necessarily NUL-terminated
 * @param urllen  length of the URL in bytes
 * @param buf     caller-supplied output buffer, NUL-terminated on success
 * @param bufsize size of buf in bytes
 * @return length of the masked URL (without the NUL) on success,
 *         -1 if the buffer is too small (nothing is written then)
 */
static inline int url_mask_password(
		const char *url, int urllen, char *buf, int bufsize)
{
	const char *end;
	const char *auth_start;
	const char *auth_end;
	const char *at;
	const char *colon;
	const char *p;
	int maskedlen;
	int headlen;

	if(url == NULL || buf == NULL || urllen < 0 || bufsize <= 0) {
		return -1;
	}
	end = url + urllen;

	/* find the scheme separator "://" */
	auth_start = NULL;
	for(p = url; p + 2 < end; p++) {
		if(p[0] == ':' && p[1] == '/' && p[2] == '/') {
			auth_start = p + 3;
			break;
		}
	}
	if(auth_start == NULL) {
		goto unchanged;
	}

	/* the authority ends at the first '/', '?' or '#' */
	auth_end = end;
	for(p = auth_start; p < end; p++) {
		if(*p == '/' || *p == '?' || *p == '#') {
			auth_end = p;
			break;
		}
	}

	/* the userinfo ends at the last '@' of the authority, so that a
	 * password containing '@' does not leave its tail standing */
	at = NULL;
	for(p = auth_start; p < auth_end; p++) {
		if(*p == '@') {
			at = p;
		}
	}
	if(at == NULL) {
		goto unchanged;
	}

	/* the password starts after the first ':' of the userinfo */
	colon = NULL;
	for(p = auth_start; p < at; p++) {
		if(*p == ':') {
			colon = p;
			break;
		}
	}
	if(colon == NULL || colon + 1 == at) {
		/* username only, or an empty password: nothing to mask */
		goto unchanged;
	}

	maskedlen = urllen - (int)(at - (colon + 1)) + 4;
	if(maskedlen + 1 > bufsize) {
		return -1;
	}
	headlen = (int)(colon + 1 - url);
	memcpy(buf, url, headlen);
	memcpy(buf + headlen, "xxxx", 4);
	memcpy(buf + headlen + 4, at, (size_t)(end - at));
	buf[maskedlen] = '\0';
	return maskedlen;

unchanged:
	if(urllen + 1 > bufsize) {
		return -1;
	}
	memcpy(buf, url, (size_t)urllen);
	buf[urllen] = '\0';
	return urllen;
}

#endif /* url_mask_h */
