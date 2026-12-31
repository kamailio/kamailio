/*
 * Copyright (C) 2005 Voice Sistem SRL
 *
 * This file is part of Kamailio, a free SIP server.
 *
 * Kamailio is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * Kamailio is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 *
 *
 */


#ifndef _UAC_AUTH_H_
#define _UAC_AUTH_H_

#include "../../core/parser/msg_parser.h"

#define UAC_FLCRED_HA1 (1 << 0)

typedef struct uac_credential
{
	str realm;
	str user;
	str passwd;
	uint32_t aflags;
	struct uac_credential *next;
} uac_credential_t;

typedef struct authenticate_body
{
	int flags;
	str algorithm;
	str realm;
	str domain;
	str nonce;
	str opaque;
	str qop;
	str *nc;
	str *cnonce;
} uac_authenticate_body_t;

#define UACAUTH_MODE_HA1 (1 << 0)

#define AUTHENTICATE_MD5 (1 << 0)
#define AUTHENTICATE_MD5SESS (1 << 1)
#define AUTHENTICATE_STALE (1 << 2)
#define AUTHENTICATE_SHA256 (1 << 3)
#define QOP_AUTH (1 << 4)
#define QOP_AUTH_INT (1 << 5)

#define AUTHENTICATE_ALG_ALL \
	(AUTHENTICATE_MD5 | AUTHENTICATE_MD5SESS | AUTHENTICATE_SHA256)

#define HASHLEN 16
typedef char HASH[HASHLEN];

#define HASHHEXLEN 32
#define HASHLEN_SHA256 32
#define HASHHEXLEN_SHA256 64
#define HASHHEXLEN_MAX HASHHEXLEN_SHA256
typedef char HASHHEX[HASHHEXLEN_MAX + 1];

int has_credentials(void);

int add_credential(unsigned int type, void *val);

void destroy_credentials(void);

/* algorithms (AUTHENTICATE_* flags) that a HA1 value of this length fits */
int uac_ha1_algs(int len);

/* select the strongest challenge using one of algs (AUTHENTICATE_* flags) */
struct hdr_field *get_authenticate_hdr(struct sip_msg *rpl, int rpl_code,
		int algs, struct authenticate_body *auth);

int uac_auth(sip_msg_t *msg);
int uac_auth_mode(sip_msg_t *msg, int mode);

void do_uac_auth(str *method, str *uri, struct uac_credential *crd,
		struct authenticate_body *auth, HASHHEX response);

#endif
