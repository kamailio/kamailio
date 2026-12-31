/**
 * Copyright (C) 2017 kamailio.org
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

#include "sec_agree.h"

#include "../../core/str.h"
#include "../../core/strutils.h"
#include "../../core/parser/msg_parser.h"
#include "../../core/mem/mem.h"

extern str ipsec_preferred_alg;
extern str ipsec_preferred_ealg;

static uint32_t parse_digits(str value)
{
	uint32_t ret = 0;

	int buf_len = value.len + 1;
	char *buf = (char *)malloc(buf_len);

	if(!buf) {
		return ret;
	}

	memset(buf, 0, buf_len);
	memcpy(buf, value.s, value.len);

	ret = atoll(buf);

	free(buf);

	return ret;
}

static void trim_whitespaces(str *string)
{
	// skip leading whitespace
	while(string->len
			&& (string->s[0] == ' ' || string->s[0] == '\t'
					|| string->s[0] == '<')) {
		string->s = string->s + 1;
		string->len--;
	}

	// skip trailing whitespace
	while(string->len
			&& (string->s[string->len - 1] == ' '
					|| string->s[string->len - 1] == '\t')) {
		string->len--;
	}
}

#define SEC_COPY_STR_PARAM(DST, SRC) \
	if(DST.s != NULL) {              \
		shm_free(DST.s);             \
	}                                \
	DST.s = shm_malloc(SRC.len);     \
	if(DST.s == NULL) {              \
		SHM_MEM_ERROR;               \
		DST.len = 0;                 \
		return -1;                   \
	}                                \
	memcpy(DST.s, SRC.s, SRC.len);   \
	DST.len = SRC.len;


static int process_sec_agree_param(str name, str value, ipsec_t *ret)
{
	if(strncasecmp(name.s, "alg", name.len) == 0) {
		SEC_COPY_STR_PARAM(ret->r_alg, value);
	} else if(strncasecmp(name.s, "mod", name.len) == 0) {
		SEC_COPY_STR_PARAM(ret->mod, value);
	} else if(strncasecmp(name.s, "ealg", name.len) == 0) {
		SEC_COPY_STR_PARAM(ret->r_ealg, value);
	} else if(strncasecmp(name.s, "spi-c", name.len) == 0) {
		ret->spi_uc = parse_digits(value);
	} else if(strncasecmp(name.s, "spi-s", name.len) == 0) {
		ret->spi_us = parse_digits(value);
	} else if(strncasecmp(name.s, "port-c", name.len) == 0) {
		ret->port_uc = parse_digits(value);
	} else if(strncasecmp(name.s, "port-s", name.len) == 0) {
		ret->port_us = parse_digits(value);
	} else {
		//unknown parameter
	}

	return 0;
}

/**
 * Completeness: does an ipsec-3gpp mechanism have what a tunnel needs from the
 * UE, alg, both SPIs and both ports? prot, mod and ealg have a default (TS
 * 33.203 Annex H). It says nothing about the preferred algorithms.
 * @returns 1 when it is complete, 0 when not
 */
static int is_complete(ipsec_t *params)
{
	return params->spi_uc != 0 && params->spi_us != 0 && params->port_uc != 0
		   && params->port_us != 0 && params->r_alg.len != 0;
}

/**
 * Preference: does a complete mechanism match ipsec_preferred_alg and
 * ipsec_preferred_ealg? A parameter that is not set matches always.
 * is_complete() is checked before, in parse_sec_mechanism().
 * @returns 1 when it matches, 0 when not
 */
static int is_preferred(ipsec_t *params)
{
	if(ipsec_preferred_alg.len
			&& cmpi_str(&params->r_alg, &ipsec_preferred_alg) != 0) {
		return 0;
	}
	if(ipsec_preferred_ealg.len
			&& cmpi_str(&params->r_ealg, &ipsec_preferred_ealg) != 0) {
		return 0;
	}
	return 1;
}

// The same piece of code also lives in modules/ims_usrloc_pcscf/pcontact.c
// Function - free_security()
// Keep them in sync!
void free_security_t(security_t *params)
{
	if(!params) {
		return;
	}

	switch(params->type) {
		case SECURITY_IPSEC:
			if(params->data.ipsec) {
				if(params->data.ipsec->ealg.s)
					shm_free(params->data.ipsec->ealg.s);
				if(params->data.ipsec->r_ealg.s)
					shm_free(params->data.ipsec->r_ealg.s);
				if(params->data.ipsec->ck.s)
					shm_free(params->data.ipsec->ck.s);
				if(params->data.ipsec->alg.s)
					shm_free(params->data.ipsec->alg.s);
				if(params->data.ipsec->r_alg.s)
					shm_free(params->data.ipsec->r_alg.s);
				if(params->data.ipsec->ik.s)
					shm_free(params->data.ipsec->ik.s);
				if(params->data.ipsec->mod.s)
					shm_free(params->data.ipsec->mod.s);

				shm_free(params->data.ipsec);
			}
			break;

		case SECURITY_TLS:
			if(params->data.tls) {
				shm_free(params->data.tls);
			}
			break;

		case SECURITY_NONE:
			break;
	}

	shm_free(params);
}

/**
 * @returns the next separator from p on that is not in a quoted string
 * (RFC 3261 25.1), or end
 */
static char *find_separator(char *p, char *end, char separator)
{
	int quoted = 0;

	for(; p < end; p++) {
		if(quoted && *p == '\\') {
			// the character after it is escaped
			if(++p == end)
				break;
		} else if(*p == '"') {
			quoted = !quoted;
		} else if(*p == separator && !quoted) {
			break;
		}
	}
	return p;
}

/**
 * Parses one security mechanism of the Security-Client header (RFC 3329), the
 * part between two commas.
 * @returns the parameters in shared memory, NULL when it is not usable: it is
 * not ipsec-3gpp, or not complete. The preferred algorithms do not matter here.
 */
static security_t *parse_sec_mechanism(str mech)
{
	static str ealg_name = str_init("ealg");
	static str ealg_null = str_init("null");
	security_t *params = NULL;
	str param, name, value;
	char *end = mech.s + mech.len;
	char *p, *eq;

	trim_whitespaces(&mech);

	p = find_separator(mech.s, end, ';');
	name.s = mech.s;
	name.len = p - mech.s;
	trim_whitespaces(&name);
	if(name.len != 10 || strncasecmp(name.s, "ipsec-3gpp", 10) != 0) {
		LM_DBG("Unsupported mechanism: %.*s\n", STR_FMT(&name));
		return NULL;
	}

	// it will be saved in the contact
	if((params = shm_malloc(sizeof(security_t))) == NULL) {
		SHM_MEM_ERROR;
		return NULL;
	}
	memset(params, 0, sizeof(security_t));
	params->type = SECURITY_IPSEC;

	params->data.ipsec = shm_malloc(sizeof(ipsec_t));
	if(!params->data.ipsec) {
		SHM_MEM_ERROR;
		goto error;
	}
	memset(params->data.ipsec, 0, sizeof(ipsec_t));

	while(p < end) {
		// p is at the ';' before the parameter
		param.s = p + 1;
		p = find_separator(param.s, end, ';');
		param.len = p - param.s;

		eq = memchr(param.s, '=', param.len);
		if(eq == NULL)
			continue;
		name.s = param.s;
		name.len = eq - param.s;
		value.s = eq + 1;
		value.len = p - value.s;
		trim_whitespaces(&name);
		trim_whitespaces(&value);
		if(name.len == 0 || value.len == 0)
			continue;
		if(process_sec_agree_param(name, value, params->data.ipsec))
			goto error;
	}

	if(!is_complete(params->data.ipsec)) {
		LM_DBG("Incomplete mechanism: %.*s\n", STR_FMT(&mech));
		goto error;
	}
	// without an ealg it is "null" (TS 33.203 Annex H), also for those who use
	// the parameters later
	if(params->data.ipsec->r_ealg.len == 0
			&& process_sec_agree_param(
					ealg_name, ealg_null, params->data.ipsec)) {
		goto error;
	}

	return params;

error:
	free_security_t(params);
	return NULL;
}

/**
 * Selects one of the mechanisms the UE offers: the first usable ipsec-3gpp one
 * that matches all preferred algorithms that are set. The fallback, without a
 * match or without any preference, is the last usable ipsec-3gpp offer.
 * @returns the selected one in shared memory, NULL when none is usable
 */
static security_t *parse_sec_agree(struct hdr_field *h)
{
	security_t *selected = NULL;
	security_t *params;
	char *p = h->body.s;
	char *end = h->body.s + h->body.len;
	str mech;

	while(p < end) {
		mech.s = p;
		p = find_separator(p, end, ',');
		mech.len = p - mech.s;
		p++;

		params = parse_sec_mechanism(mech);
		if(params == NULL)
			continue;
		if(selected)
			free_security_t(selected);
		selected = params;

		if((ipsec_preferred_alg.len || ipsec_preferred_ealg.len)
				&& is_preferred(params->data.ipsec)) {
			return selected;
		}
	}

	if(selected == NULL) {
		LM_ERR("No usable mechanism in Security-Client: %.*s\n",
				STR_FMT(&h->body));
	} else if(ipsec_preferred_alg.len || ipsec_preferred_ealg.len) {
		LM_NOTICE("The UE does not offer the preferred algorithms, using alg "
				  "%.*s ealg %.*s\n",
				STR_FMT(&selected->data.ipsec->r_alg),
				STR_FMT(&selected->data.ipsec->r_ealg));
	}
	return selected;
}

static str s_security_client = {"Security-Client", 15};
/**
 * Looks for the Security-Client header
 * @param msg - the sip message
 * @param found - set to 1 when the message has the header, 0 when not
 * @returns the selected mechanism in shared memory, NULL when there is no
 * header or no usable mechanism in it
 */
security_t *cscf_get_security(struct sip_msg *msg, int *found)
{
	struct hdr_field *h = NULL;

	*found = 0;
	if(!msg)
		return NULL;

	if(parse_headers(msg, HDR_EOH_F, 0) < 0) {
		return NULL;
	}

	h = msg->headers;
	while(h) {
		if(h->name.len == s_security_client.len
				&& strncasecmp(h->name.s, s_security_client.s,
						   s_security_client.len)
						   == 0) {
			*found = 1;
			return parse_sec_agree(h);
		}

		h = h->next;
	}

	LM_INFO("No security parameters found\n");

	return NULL;
}
