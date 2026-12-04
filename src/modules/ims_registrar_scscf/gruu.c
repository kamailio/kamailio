/*
 * GRUU (RFC 5627) support for the IMS S-CSCF registrar
 *
 * Copyright (C) 2026 Alexandr Dubovikov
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

/*!
 * \file
 * \brief IMS S-CSCF registrar - GRUU (RFC 5627, 3GPP TS 24.229) handling
 */

#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdint.h>

#include "../../core/dprint.h"
#include "../../core/ut.h"
#include "../../core/parser/parse_uri.h"
#include "../../core/parser/parse_param.h"
#include "../../core/parser/parse_option_tags.h"
#include "../../core/crypto/sha256.h"
#include "../../core/crypto/rijndael.h"
#include "../../core/rand/cryptorand.h"
#include "gruu.h"

#define GRUU_KEY_LEN 32
#define GRUU_BLOCK 16
#define GRUU_IV_LEN 16
#define GRUU_CSEQ_LEN 4
#define GRUU_INSTANCE_MAX 256
#define GRUU_CALLID_MAX 512

/* IV + ciphertext of CSeq and the longest public identity, padded */
#define GRUU_TOKEN_RAW_MAX \
	(GRUU_IV_LEN           \
			+ ((GRUU_CSEQ_LEN + GRUU_IMPU_MAX) / GRUU_BLOCK + 1) * GRUU_BLOCK)
#define GRUU_TOKEN_MAX ((GRUU_TOKEN_RAW_MAX * 4 + 2) / 3)

static str gr_param = str_init(";gr");
static str gr_param_value = str_init(";gr=");
static str sos_param = str_init(";sos");
static str sip_instance_param = str_init("+sip.instance");

/* "urn:uuid:" and 36 characters */
#define GRUU_UUID_URN_LEN 45

/* name space UUID for public GRUUs of IMEI/MEID instance IDs */
static unsigned char gruu_imei_ns[16];
static int gruu_imei_ns_set = 0;

static unsigned char gruu_mac_key[GRUU_KEY_LEN];
static rijndael_ctx gruu_enc_ctx;
static rijndael_ctx gruu_dec_ctx;

/* the AES key is read as 32-bit words */
static uint32_t gruu_aes_key[4];

static void hmac_sha256(const unsigned char *key, const unsigned char *msg,
		int msg_len, unsigned char out[SHA256_DIGEST_LENGTH])
{
	SHA256_CTX ctx;
	unsigned char k_ipad[SHA256_BLOCK_LENGTH];
	unsigned char k_opad[SHA256_BLOCK_LENGTH];
	unsigned char inner[SHA256_DIGEST_LENGTH];
	int i;

	memset(k_ipad, 0, sizeof(k_ipad));
	memcpy(k_ipad, key, GRUU_KEY_LEN);
	memcpy(k_opad, k_ipad, sizeof(k_opad));
	for(i = 0; i < SHA256_BLOCK_LENGTH; i++) {
		k_ipad[i] ^= 0x36;
		k_opad[i] ^= 0x5c;
	}

	sr_SHA256_Init(&ctx);
	sr_SHA256_Update(&ctx, k_ipad, SHA256_BLOCK_LENGTH);
	sr_SHA256_Update(&ctx, msg, msg_len);
	sr_SHA256_Final(inner, &ctx);

	sr_SHA256_Init(&ctx);
	sr_SHA256_Update(&ctx, k_opad, SHA256_BLOCK_LENGTH);
	sr_SHA256_Update(&ctx, inner, SHA256_DIGEST_LENGTH);
	sr_SHA256_Final(out, &ctx);
}

/* derive a key: SHA-256 over a label and the secret */
static void gruu_derive(const char *label, unsigned char *secret,
		int secret_len, unsigned char out[SHA256_DIGEST_LENGTH])
{
	SHA256_CTX ctx;

	sr_SHA256_Init(&ctx);
	sr_SHA256_Update(&ctx, (const uint8_t *)label, strlen(label));
	sr_SHA256_Update(&ctx, secret, secret_len);
	sr_SHA256_Final(out, &ctx);
}

static int hexval(char c);

/* parse a UUID "xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx", optionally with a
 * "urn:uuid:" prefix */
static int gruu_parse_uuid(str *in, unsigned char *out)
{
	str u = *in;
	int i, n = 0, hi = -1, v;

	if(u.len > 9 && strncasecmp(u.s, "urn:uuid:", 9) == 0) {
		u.s += 9;
		u.len -= 9;
	}
	if(u.len != 36)
		return -1;
	for(i = 0; i < u.len; i++) {
		if(i == 8 || i == 13 || i == 18 || i == 23) {
			if(u.s[i] != '-')
				return -1;
			continue;
		}
		v = hexval(u.s[i]);
		if(v < 0)
			return -1;
		if(hi < 0) {
			hi = v;
		} else {
			out[n++] = (hi << 4) | v;
			hi = -1;
		}
	}
	return n == 16 ? 0 : -1;
}

int gruu_init(void)
{
	unsigned char secret[GRUU_KEY_LEN];
	unsigned char *s;
	int s_len, i;
	unsigned int r;
	unsigned char key[SHA256_DIGEST_LENGTH];

	if(!reg_gruu_enabled)
		return 0;

	if(reg_gruu_secret.s && reg_gruu_secret.len > 0) {
		s = (unsigned char *)reg_gruu_secret.s;
		s_len = reg_gruu_secret.len;
	} else {
		LM_INFO("gruu_secret is not set - temporary GRUUs will not survive "
				"a restart\n");
		for(i = 0; i < GRUU_KEY_LEN; i += sizeof(r)) {
			r = cryptorand();
			memcpy(secret + i, &r, sizeof(r));
		}
		s = secret;
		s_len = GRUU_KEY_LEN;
	}

	if(reg_gruu_imei_namespace.s && reg_gruu_imei_namespace.len > 0) {
		if(gruu_parse_uuid(&reg_gruu_imei_namespace, gruu_imei_ns) < 0) {
			LM_ERR("gruu_imei_namespace [%.*s] is not a UUID\n",
					reg_gruu_imei_namespace.len, reg_gruu_imei_namespace.s);
			return -1;
		}
		gruu_imei_ns_set = 1;
	} else {
		LM_WARN("gruu_imei_namespace is not set - public GRUUs of IMEI and "
				"MEID based instance IDs carry the instance ID as it is\n");
	}
	if(reg_temp_gruu_prefix.len > GRUU_PREFIX_MAX) {
		LM_ERR("temp_gruu_prefix is longer than %d\n", GRUU_PREFIX_MAX);
		return -1;
	}

	gruu_derive("ims-gruu-mac", s, s_len, gruu_mac_key);
	gruu_derive("ims-gruu-enc", s, s_len, key);
	memcpy(gruu_aes_key, key, sizeof(gruu_aes_key));
	aes_set_key(&gruu_enc_ctx, (const u_int8_t *)gruu_aes_key, 128, 1);
	aes_set_key(&gruu_dec_ctx, (const u_int8_t *)gruu_aes_key, 128, 0);

	memset(secret, 0, sizeof(secret));
	memset(key, 0, sizeof(key));
	return 0;
}

int gruu_requested(struct sip_msg *msg)
{
	struct hdr_field *h;
	unsigned int tags;

	if(!msg)
		return 0;
	/* save() parsed the REGISTER up to the end of the header, and msg
	 * may be its clone in shared memory: neither parse more headers nor
	 * store the parsed option tags in the message */
	for(h = msg->headers; h; h = h->next) {
		if(h->type != HDR_SUPPORTED_T)
			continue;
		if(parse_option_tag_body(&h->body, &tags) == 0
				&& (tags & F_OPTION_TAG_GRUU))
			return 1;
	}
	return 0;
}

/* characters left as they are in the "gr" URI parameter value: RFC 3261
 * unreserved and param-unreserved characters, except '&', so the GRUU can
 * also be put in reginfo XML as it is. All others are escaped. */
static int gruu_gr_char(char c)
{
	if((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
			|| (c >= '0' && c <= '9'))
		return 1;
	switch(c) {
		case '-':
		case '_':
		case '.':
		case '!':
		case '~':
		case '*':
		case '\'':
		case '(':
		case ')':
		case '[':
		case ']':
		case '/':
		case ':':
		case '+':
		case '$':
			return 1;
	}
	return 0;
}

int gruu_contact_instance(ucontact_t *c, str *instance)
{
	param_t *p;
	str v;

	for(p = c->params; p; p = p->next) {
		if(p->name.len == sip_instance_param.len
				&& strncasecmp(p->name.s, sip_instance_param.s, p->name.len)
						   == 0)
			break;
	}
	if(!p || p->body.len <= 0)
		return -1;

	v = p->body;
	if(v.len >= 2 && v.s[0] == '"' && v.s[v.len - 1] == '"') {
		v.s++;
		v.len -= 2;
	}
	if(v.len >= 2 && v.s[0] == '<' && v.s[v.len - 1] == '>') {
		v.s++;
		v.len -= 2;
	}
	if(v.len <= 0 || v.len > GRUU_INSTANCE_MAX)
		return -1;
	*instance = v;
	return 0;
}

int gruu_contact_is_sos(ucontact_t *c)
{
	char *p, *end;

	/* a "sos" URI parameter marks an emergency registration */
	end = c->c.s + c->c.len;
	for(p = c->c.s; p + 4 <= end; p++) {
		if(*p == '?')
			break;
		if(*p != ';' || strncasecmp(p + 1, "sos", 3) != 0)
			continue;
		if(p + 4 == end || p[4] == ';' || p[4] == '?' || p[4] == '>'
				|| p[4] == '=')
			return 1;
	}
	return 0;
}

int gruu_impu_allowed(str *impu)
{
	if(!impu || impu->len <= 4 || impu->len > GRUU_IMPU_MAX)
		return 0;
	/* GRUUs are SIP URIs: no GRUU for a tel URI (RFC 5627, section 3) */
	if(strncasecmp(impu->s, "sip:", 4) == 0)
		return 1;
	if(impu->len > 5 && strncasecmp(impu->s, "sips:", 5) == 0)
		return 1;
	return 0;
}

/* the first SIP URI identity of a service profile that has impu, or of the
 * whole subscription when impu is NULL; barred identities are skipped when
 * skip_barred is set */
static int gruu_find_sip_identity(
		ims_subscription *s, str *impu, int skip_barred, str *out)
{
	ims_public_identity *id;
	int i, j, k, in_profile;

	if(!s)
		return -1;
	for(i = 0; i < s->service_profiles_cnt; i++) {
		in_profile = (impu == NULL);
		for(j = 0;
				!in_profile && j < s->service_profiles[i].public_identities_cnt;
				j++) {
			id = &s->service_profiles[i].public_identities[j];
			in_profile =
					id->public_identity.len == impu->len
					&& strncasecmp(id->public_identity.s, impu->s, impu->len)
							   == 0;
		}
		if(!in_profile)
			continue;
		for(k = 0; k < s->service_profiles[i].public_identities_cnt; k++) {
			id = &s->service_profiles[i].public_identities[k];
			if(skip_barred && id->barring)
				continue;
			if(gruu_impu_allowed(&id->public_identity)) {
				*out = id->public_identity;
				return 0;
			}
		}
	}
	return -1;
}

int gruu_impu_for(impurecord_t *r, int reply, str *impu)
{
	/* 200 OK to REGISTER: a barred public identity from the To header gets
	 * the GRUUs of the default public identity (TS 24.229 5.4.7A.2 and
	 * 5.4.7A.3), the first not barred one, as in P-Associated-URI */
	if(reply && r->barring)
		return gruu_find_sip_identity(r->s, NULL, 1, impu);
	if(gruu_impu_allowed(&r->public_identity)) {
		*impu = r->public_identity;
		return 0;
	}
	/* a tel URI gets the GRUUs of its alias SIP URI (TS 24.229
	 * 5.4.2.1.2): a SIP URI in the same service profile */
	if(gruu_find_sip_identity(r->s, &r->public_identity, 1, impu) == 0)
		return 0;
	return gruu_find_sip_identity(r->s, &r->public_identity, 0, impu);
}

/* the IMEI (RFC 7254) or MEID (RFC 8464) URN name for the name-based UUID
 * of TS 24.229 5.4.7A.2: TAC and SNR, or manufacturer code and serial
 * number. 0 and the name in buf if the instance ID is such a URN. */
static int gruu_device_name(str *instance, char *buf, int max, int *len)
{
	static str imei = str_init("urn:gsma:imei:");
	static str meid = str_init("urn:3gpp2:meid:");
	char *p, *end, *dash;
	int is_imei, a_len, b_len;

	if(instance->len > imei.len
			&& strncasecmp(instance->s, imei.s, imei.len) == 0) {
		is_imei = 1;
		p = instance->s + imei.len;
	} else if(instance->len > meid.len
			  && strncasecmp(instance->s, meid.s, meid.len) == 0) {
		is_imei = 0;
		p = instance->s + meid.len;
	} else {
		return -1;
	}
	end = instance->s + instance->len;
	dash = memchr(p, '-', end - p);
	if(!dash)
		return -1;
	a_len = dash - p;
	for(b_len = 0; dash + 1 + b_len < end; b_len++) {
		char ch = dash[1 + b_len];
		if(ch == '-' || ch == ';')
			break;
	}
	/* IMEI: 8 digit TAC, 6 digit SNR; MEID: 8 hex digit manufacturer
	 * code, 6 hex digit serial number */
	if(a_len != 8 || b_len != 6 || a_len + b_len > max)
		return -1;
	if(is_imei) {
		int i;
		for(i = 0; i < a_len; i++)
			if(p[i] < '0' || p[i] > '9')
				return -1;
		for(i = 0; i < b_len; i++)
			if(dash[1 + i] < '0' || dash[1 + i] > '9')
				return -1;
	}
	memcpy(buf, p, a_len);
	memcpy(buf + a_len, dash + 1, b_len);
	*len = a_len + b_len;
	return 0;
}

static const char hexdig[] = "0123456789abcdef";

int gruu_gr_value(str *instance, char *buf, int max)
{
	SHA1_CTX ctx;
	unsigned char h[SHA1_DIGEST_LENGTH];
	char name[16];
	int name_len, i, o;
	char *p;

	if(gruu_imei_ns_set
			&& gruu_device_name(instance, name, sizeof(name), &name_len) == 0) {
		/* name-based UUID with SHA-1 (RFC 9562 version 5) */
		if(max < GRUU_UUID_URN_LEN)
			return -1;
		sr_SHA1_Init(&ctx);
		sr_SHA1_Update(&ctx, gruu_imei_ns, sizeof(gruu_imei_ns));
		sr_SHA1_Update(&ctx, (const uint8_t *)name, name_len);
		sr_SHA1_Final(h, &ctx);
		h[6] = (h[6] & 0x0f) | 0x50;
		h[8] = (h[8] & 0x3f) | 0x80;
		memcpy(buf, "urn:uuid:", 9);
		p = buf + 9;
		for(i = 0; i < 16; i++) {
			if(i == 4 || i == 6 || i == 8 || i == 10)
				*p++ = '-';
			*p++ = hexdig[h[i] >> 4];
			*p++ = hexdig[h[i] & 0x0f];
		}
		return p - buf;
	}

	/* a copy of the instance ID, escaped as in RFC 3261 */
	for(i = 0, o = 0; i < instance->len; i++) {
		if(gruu_gr_char(instance->s[i])) {
			if(o + 1 > max)
				return -1;
			buf[o++] = instance->s[i];
		} else {
			if(o + 3 > max)
				return -1;
			buf[o++] = '%';
			buf[o++] = "0123456789ABCDEF"[(unsigned char)instance->s[i] >> 4];
			buf[o++] = "0123456789ABCDEF"[instance->s[i] & 0x0f];
		}
	}
	return o;
}

static int hexval(char c)
{
	if(c >= '0' && c <= '9')
		return c - '0';
	if(c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if(c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

/* next character of an escaped string, unescaped */
static int unesc_next(str *s, int *i)
{
	int a, b;

	if(s->s[*i] == '%' && *i + 2 < s->len && (a = hexval(s->s[*i + 1])) >= 0
			&& (b = hexval(s->s[*i + 2])) >= 0) {
		*i += 3;
		return (a << 4) | b;
	}
	return (unsigned char)s->s[(*i)++];
}

/* compare two "gr" values after unescaping, ignoring case: the instance
 * IDs used in IMS (urn:uuid, urn:gsma:imei) are case-insensitive */
static int gruu_gr_equal(str *a, str *b)
{
	int i = 0, j = 0, x, y;

	while(i < a->len && j < b->len) {
		x = unesc_next(a, &i);
		y = unesc_next(b, &j);
		if(x != y && tolower(x) != tolower(y))
			return 0;
	}
	return i == a->len && j == b->len;
}

int gruu_print_public(char *buf, int max, str *impu, str *instance, int sos)
{
	int len, gr_len;

	len = impu->len + gr_param_value.len;
	if(len > max)
		return -1;
	memcpy(buf, impu->s, impu->len);
	memcpy(buf + impu->len, gr_param_value.s, gr_param_value.len);
	gr_len = gruu_gr_value(instance, buf + len, max - len);
	if(gr_len < 0)
		return -1;
	len += gr_len;
	if(sos) {
		/* TS 24.229 5.4.8.2: the public GRUU of an emergency registration
		 * carries the "sos" URI parameter */
		if(len + sos_param.len > max)
			return -1;
		memcpy(buf + len, sos_param.s, sos_param.len);
		len += sos_param.len;
	}
	return len;
}

int gruu_public_impu(
		struct sip_uri *puri, str *ruri, char *buf, int max, str *impu)
{
	param_hooks_t hooks;
	param_t *params = NULL, *p;
	str pstr, scheme;
	char *w;
	int n;

	(void)ruri;
	if(!puri || !buf || !impu || max <= 0)
		return -1;
	if(puri->type == SIPS_URI_T) {
		scheme.s = "sips";
		scheme.len = 4;
	} else if(puri->type == SIP_URI_T) {
		scheme.s = "sip";
		scheme.len = 3;
	} else {
		return -1;
	}
	/* scheme:user@host */
	n = scheme.len + 1 + puri->user.len
		+ (puri->host.len > 0 ? 1 + puri->host.len : 0);
	if(n > max)
		return -1;
	w = buf;
	memcpy(w, scheme.s, scheme.len);
	w += scheme.len;
	*w++ = ':';
	if(puri->user.len > 0) {
		memcpy(w, puri->user.s, puri->user.len);
		w += puri->user.len;
	}
	if(puri->host.len > 0) {
		*w++ = '@';
		memcpy(w, puri->host.s, puri->host.len);
		w += puri->host.len;
	}
	/* keep URI parameters in order, drop gr and sos */
	if(puri->params.len > 0 && puri->params.s) {
		pstr = puri->params;
		if(parse_params(&pstr, CLASS_ANY, &hooks, &params) < 0)
			return -1;
		for(p = params; p; p = p->next) {
			if((p->name.len == 2 && !strncasecmp(p->name.s, "gr", 2))
					|| (p->name.len == 3 && !strncasecmp(p->name.s, "sos", 3)))
				continue;
			n = 1 + p->name.len + (p->body.len > 0 ? 1 + p->body.len : 0);
			if((w - buf) + n > max) {
				free_params(params);
				return -1;
			}
			*w++ = ';';
			memcpy(w, p->name.s, p->name.len);
			w += p->name.len;
			if(p->body.len > 0) {
				*w++ = '=';
				memcpy(w, p->body.s, p->body.len);
				w += p->body.len;
			}
		}
		free_params(params);
	}
	impu->s = buf;
	impu->len = w - buf;
	return 0;
}

static const char b64url[] =
		"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

/* unpadded base64url (RFC 4648, section 5) */
static int b64url_enc(const unsigned char *in, int len, char *out)
{
	int i, o = 0;
	unsigned int v;

	for(i = 0; i + 2 < len; i += 3) {
		v = (in[i] << 16) | (in[i + 1] << 8) | in[i + 2];
		out[o++] = b64url[(v >> 18) & 0x3f];
		out[o++] = b64url[(v >> 12) & 0x3f];
		out[o++] = b64url[(v >> 6) & 0x3f];
		out[o++] = b64url[v & 0x3f];
	}
	if(len - i == 1) {
		v = in[i] << 16;
		out[o++] = b64url[(v >> 18) & 0x3f];
		out[o++] = b64url[(v >> 12) & 0x3f];
	} else if(len - i == 2) {
		v = (in[i] << 16) | (in[i + 1] << 8);
		out[o++] = b64url[(v >> 18) & 0x3f];
		out[o++] = b64url[(v >> 12) & 0x3f];
		out[o++] = b64url[(v >> 6) & 0x3f];
	}
	return o;
}

static int b64url_val(char c)
{
	if(c >= 'A' && c <= 'Z')
		return c - 'A';
	if(c >= 'a' && c <= 'z')
		return c - 'a' + 26;
	if(c >= '0' && c <= '9')
		return c - '0' + 52;
	if(c == '-')
		return 62;
	if(c == '_')
		return 63;
	return -1;
}

static int b64url_dec(const char *in, int len, unsigned char *out, int max)
{
	int i, o = 0, n = 0, d;
	unsigned int v = 0;

	if(len % 4 == 1)
		return -1;
	for(i = 0; i < len; i++) {
		d = b64url_val(in[i]);
		if(d < 0)
			return -1;
		v = (v << 6) | d;
		n += 6;
		if(n >= 8) {
			n -= 8;
			if(o >= max)
				return -1;
			out[o++] = (v >> n) & 0xff;
		}
	}
	return o;
}

/* the synthetic IV: HMAC over the registration the temporary GRUU belongs to */
static int gruu_temp_iv(str *impu, str *instance, ucontact_t *c,
		unsigned int cseq, unsigned char *iv)
{
	unsigned char mac[SHA256_DIGEST_LENGTH];
	unsigned char *m, *p;
	uint64_t created;
	unsigned int first_cseq;
	static unsigned char m_buf[GRUU_IMPU_MAX + 1 + GRUU_INSTANCE_MAX + 1
							   + GRUU_CALLID_MAX + 1 + GRUU_CSEQ_LEN + 8
							   + GRUU_CSEQ_LEN];

	/* impu NUL instance NUL callid NUL cseq created first_cseq */
	if(!c || impu->len > GRUU_IMPU_MAX || instance->len > GRUU_INSTANCE_MAX
			|| c->callid.len <= 0 || c->callid.len > GRUU_CALLID_MAX)
		return -1;
	m = p = m_buf;
	memcpy(p, impu->s, impu->len);
	p += impu->len;
	*p++ = 0;
	memcpy(p, instance->s, instance->len);
	p += instance->len;
	*p++ = 0;
	memcpy(p, c->callid.s, c->callid.len);
	p += c->callid.len;
	*p++ = 0;
	*p++ = (cseq >> 24) & 0xff;
	*p++ = (cseq >> 16) & 0xff;
	*p++ = (cseq >> 8) & 0xff;
	*p++ = cseq & 0xff;
	created = (uint64_t)c->created;
	*p++ = (created >> 56) & 0xff;
	*p++ = (created >> 48) & 0xff;
	*p++ = (created >> 40) & 0xff;
	*p++ = (created >> 32) & 0xff;
	*p++ = (created >> 24) & 0xff;
	*p++ = (created >> 16) & 0xff;
	*p++ = (created >> 8) & 0xff;
	*p++ = created & 0xff;
	first_cseq = (unsigned int)c->first_cseq;
	*p++ = (first_cseq >> 24) & 0xff;
	*p++ = (first_cseq >> 16) & 0xff;
	*p++ = (first_cseq >> 8) & 0xff;
	*p++ = first_cseq & 0xff;

	hmac_sha256(gruu_mac_key, m, p - m, mac);
	memcpy(iv, mac, GRUU_IV_LEN);
	return 0;
}

/* host part of a SIP URI */
static int gruu_impu_host(str *impu, str *host)
{
	char *at, *end;

	at = memchr(impu->s, '@', impu->len);
	if(!at)
		return -1;
	host->s = at + 1;
	end = impu->s + impu->len;
	host->len = end - host->s;
	/* drop URI parameters and headers from the domain part */
	for(at = host->s; at < end; at++) {
		if(*at == ';' || *at == '?') {
			host->len = at - host->s;
			break;
		}
	}
	return host->len > 0 ? 0 : -1;
}

int gruu_print_temp(char *buf, int max, str *impu, str *instance, ucontact_t *c)
{
	/* aligned: the AES routines work on 32-bit words */
	uint32_t raw32[GRUU_TOKEN_RAW_MAX / 4 + 1];
	unsigned char *raw = (unsigned char *)raw32;
	uint32_t iv32[GRUU_IV_LEN / 4];
	unsigned char *iv = (unsigned char *)iv32;
	unsigned char *pt;
	unsigned int cseq;
	str host, scheme;
	int pt_len, pad, len, i;
	char *p;

	if(!gruu_impu_allowed(impu))
		return -1;

	if(reg_temp_gruu_domain.s && reg_temp_gruu_domain.len > 0) {
		host = reg_temp_gruu_domain;
	} else if(gruu_impu_host(impu, &host) < 0) {
		LM_ERR("no domain in public identity [%.*s]\n", impu->len, impu->s);
		return -1;
	}
	scheme.s = impu->s;
	scheme.len = (impu->s[3] == ':') ? 4 : 5;

	cseq = (unsigned int)c->cseq;
	if(gruu_temp_iv(impu, instance, c, cseq, iv) < 0)
		return -1;

	/* IV | AES-CBC(cseq | impu | PKCS#7 padding) */
	memcpy(raw, iv, GRUU_IV_LEN);
	pt = raw + GRUU_IV_LEN;
	pt[0] = (cseq >> 24) & 0xff;
	pt[1] = (cseq >> 16) & 0xff;
	pt[2] = (cseq >> 8) & 0xff;
	pt[3] = cseq & 0xff;
	memcpy(pt + GRUU_CSEQ_LEN, impu->s, impu->len);
	pt_len = GRUU_CSEQ_LEN + impu->len;
	pad = GRUU_BLOCK - (pt_len % GRUU_BLOCK);
	for(i = 0; i < pad; i++)
		pt[pt_len + i] = (unsigned char)pad;
	pt_len += pad;
	aes_cbc_encrypt(&gruu_enc_ctx, iv, pt, pt_len);

	len = scheme.len + reg_temp_gruu_prefix.len + GRUU_TOKEN_MAX + 1 + host.len
		  + gr_param.len;
	if(len > max)
		return -1;
	p = buf;
	memcpy(p, scheme.s, scheme.len);
	p += scheme.len;
	if(reg_temp_gruu_prefix.len > 0) {
		memcpy(p, reg_temp_gruu_prefix.s, reg_temp_gruu_prefix.len);
		p += reg_temp_gruu_prefix.len;
	}
	p += b64url_enc(raw, GRUU_IV_LEN + pt_len, p);
	*p++ = '@';
	memcpy(p, host.s, host.len);
	p += host.len;
	memcpy(p, gr_param.s, gr_param.len);
	p += gr_param.len;
	return p - buf;
}

int gruu_uri_type(struct sip_uri *puri)
{
	if(!puri->gr.s)
		return GRUU_NONE;
	if(puri->gr_val.len > 0)
		return GRUU_PUBLIC;
	return GRUU_TEMPORARY;
}

int gruu_temp_decode(str *user, gruu_temp_t *t)
{
	uint32_t raw32[GRUU_TOKEN_RAW_MAX / 4 + 1];
	unsigned char *raw = (unsigned char *)raw32;
	uint32_t iv32[GRUU_IV_LEN / 4];
	unsigned char *pt;
	int raw_len, pt_len, pad, i;

	str tok;

	if(!user || user->len <= 0)
		return -1;
	tok = *user;
	if(reg_temp_gruu_prefix.len > 0) {
		if(tok.len <= reg_temp_gruu_prefix.len
				|| memcmp(tok.s, reg_temp_gruu_prefix.s,
						   reg_temp_gruu_prefix.len)
						   != 0)
			return -1;
		tok.s += reg_temp_gruu_prefix.len;
		tok.len -= reg_temp_gruu_prefix.len;
	}
	if(tok.len > GRUU_TOKEN_MAX)
		return -1;
	raw_len = b64url_dec(tok.s, tok.len, raw, sizeof(raw32));
	if(raw_len < GRUU_IV_LEN + GRUU_BLOCK
			|| (raw_len - GRUU_IV_LEN) % GRUU_BLOCK != 0)
		return -1;

	memcpy(t->iv, raw, GRUU_IV_LEN);
	memcpy(iv32, raw, GRUU_IV_LEN);
	pt = raw + GRUU_IV_LEN;
	pt_len = raw_len - GRUU_IV_LEN;
	aes_cbc_decrypt(&gruu_dec_ctx, (u_int8_t *)iv32, pt, pt_len);

	pad = pt[pt_len - 1];
	if(pad < 1 || pad > GRUU_BLOCK || pad > pt_len - GRUU_CSEQ_LEN)
		return -1;
	for(i = pt_len - pad; i < pt_len; i++)
		if(pt[i] != pad)
			return -1;
	pt_len -= pad;

	t->cseq = ((unsigned int)pt[0] << 24) | ((unsigned int)pt[1] << 16)
			  | ((unsigned int)pt[2] << 8) | pt[3];
	t->impu.len = pt_len - GRUU_CSEQ_LEN;
	if(t->impu.len <= 0 || t->impu.len > GRUU_IMPU_MAX)
		return -1;
	memcpy(t->impu_buf, pt + GRUU_CSEQ_LEN, t->impu.len);
	t->impu_buf[t->impu.len] = 0;
	t->impu.s = t->impu_buf;
	/* the IV authenticates the token; checked against a binding in
	 * gruu_temp_match() */
	if(!gruu_impu_allowed(&t->impu))
		return -1;
	return 0;
}

int gruu_temp_match(gruu_temp_t *t, str *instance, ucontact_t *c)
{
	unsigned char iv[GRUU_IV_LEN];
	unsigned char d = 0;
	int i;

	/* a temp GRUU of an earlier registration of the same Call-ID must not
	 * match (RFC 5627 sections 3.2, 5.3 and 5.4) */
	if(t->cseq < (unsigned int)c->first_cseq || t->cseq > (unsigned int)c->cseq)
		return 0;
	if(gruu_temp_iv(&t->impu, instance, c, t->cseq, iv) < 0)
		return 0;
	/* constant time compare */
	for(i = 0; i < GRUU_IV_LEN; i++)
		d |= iv[i] ^ t->iv[i];
	return d == 0;
}

int gruu_public_match(str *gr, ucontact_t *c)
{
	str instance, value;
	char buf[GRUU_URI_MAX];

	if(gruu_contact_instance(c, &instance) < 0)
		return 0;
	value.s = buf;
	value.len = gruu_gr_value(&instance, buf, sizeof(buf));
	if(value.len < 0)
		return 0;
	return gruu_gr_equal(gr, &value);
}

int gruu_uri_match(str *uri, ucontact_t *c)
{
	struct sip_uri puri;
	gruu_temp_t t;
	str u, instance;
	char *p;

	if(!uri || uri->len <= 0)
		return 0;
	u = *uri;
	/* a name-addr: keep only the URI */
	p = memchr(u.s, '<', u.len);
	if(p) {
		u.len -= p + 1 - u.s;
		u.s = p + 1;
		p = memchr(u.s, '>', u.len);
		if(p)
			u.len = p - u.s;
	}
	if(parse_uri(u.s, u.len, &puri) < 0)
		return 0;

	switch(gruu_uri_type(&puri)) {
		case GRUU_PUBLIC:
			return gruu_public_match(&puri.gr_val, c);
		case GRUU_TEMPORARY:
			if(gruu_temp_decode(&puri.user, &t) < 0
					|| gruu_contact_instance(c, &instance) < 0)
				return 0;
			return gruu_temp_match(&t, &instance, c);
	}
	return 0;
}
