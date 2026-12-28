/**
 * Copyright (C) 2026 Daniel-Constantin Mierla (asipto.com)
 *
 * This file is part of Kamailio, a free SIP server.
 *
 * This file is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version
 *
 *
 * This file is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 */

/* SPDX-License-Identifier: GPL-2.0-or-later */

/* Reformat comma-list header fields using message lumps */

#include "txt_hdr.h"
#include "../../core/data_lump.h"
#include "../../core/dprint.h"
#include "../../core/mem/mem.h"
#include "../../core/parser/parse_hname2.h"
#include <limits.h>
#include <string.h>
#include <strings.h>

enum hdr_list_scan
{
	HDR_LIST_GENERIC,
	HDR_LIST_ADDRESS,
	HDR_LIST_VIA
};

struct hdr_replacement
{
	struct hdr_replacement *next;
	hdr_field_t *field;
	char *text;
	int len;
};

/**
 *
 */
static int hdr_name_matches(
		const hdr_field_t *field, const hdr_field_t *wanted, const str *name)
{
	if(wanted->type != HDR_OTHER_T) {
		return field->type == wanted->type;
	}
	return field->type == HDR_OTHER_T && field->name.len == name->len
		   && strncasecmp(field->name.s, name->s, name->len) == 0;
}

/**
 *
 */
static int hdr_list_mode(int type)
{
	if(type == HDR_VIA_T) {
		return HDR_LIST_VIA;
	}
	switch(type) {
		case HDR_ROUTE_T:
		case HDR_RECORDROUTE_T:
		case HDR_PATH_T:
		case HDR_CONTACT_T:
		case HDR_HISTORYINFO_T:
		case HDR_PAI_T:
		case HDR_PPI_T:
		case HDR_DIVERSION_T:
			return HDR_LIST_ADDRESS;
		default:
			return HDR_LIST_GENERIC;
	}
}

/**
 *
 */
static int hdr_nonlist_type(int type)
{
	switch(type) {
		case HDR_AUTHORIZATION_T:
		case HDR_PROXYAUTH_T:
		case HDR_WWW_AUTHENTICATE_T:
		case HDR_PROXY_AUTHENTICATE_T:
		case HDR_TO_T:
		case HDR_FROM_T:
		case HDR_CSEQ_T:
		case HDR_CALLID_T:
		case HDR_MAXFORWARDS_T:
		case HDR_CONTENTLENGTH_T:
		case HDR_CONTENTTYPE_T:
		case HDR_EVENT_T:
		case HDR_SUBSCRIPTION_STATE_T:
		case HDR_EXPIRES_T:
		case HDR_MIN_EXPIRES_T:
		case HDR_MIN_SE_T:
		case HDR_SESSIONEXPIRES_T:
		case HDR_REFER_TO_T:
		case HDR_SIPIFMATCH_T:
		case HDR_IDENTITY_T:
		case HDR_IDENTITY_INFO_T:
		case HDR_DATE_T:
		case HDR_ORGANIZATION_T:
		case HDR_PRIORITY_T:
		case HDR_SUBJECT_T:
		case HDR_USERAGENT_T:
		case HDR_SERVER_T:
		case HDR_CONTENTDISPOSITION_T:
		case HDR_RETRY_AFTER_T:
		case HDR_PRIVACY_T:
		case HDR_REFERREDBY_T:
			return 1;
		default:
			return 0;
	}
}

/**
 * Return the next value span - the known address and Via families also protect
 * commas within angle brackets and Via comments, respectively
 */
static int hdr_next_value(
		const str *body, const char **cursor, str *value, int mode)
{
	const char *p;
	const char *start;
	const char *end;
	int quote = 0;
	int escaped = 0;
	int angle = 0;
	int comment = 0;

	if(*cursor == NULL) {
		return 0;
	}
	start = *cursor;
	end = body->s + body->len;
	for(p = start; p < end; p++) {
		if(escaped) {
			escaped = 0;
			continue;
		}
		if(*p == '\\') {
			escaped = 1;
			continue;
		}
		if(*p == '"' && comment == 0) {
			quote = !quote;
			continue;
		}
		if(quote) {
			continue;
		}
		if(mode == HDR_LIST_ADDRESS) {
			if(*p == '<') {
				angle++;
				continue;
			}
			if(*p == '>') {
				if(angle == 0) {
					return -1;
				}
				angle--;
				continue;
			}
		}
		if(mode == HDR_LIST_VIA) {
			if(*p == '(') {
				comment++;
				continue;
			}
			if(*p == ')') {
				if(comment == 0) {
					return -1;
				}
				comment--;
				continue;
			}
		}
		if(*p == ',' && angle == 0 && comment == 0) {
			value->s = (char *)start;
			value->len = p - start;
			*cursor = p + 1;
			return 1;
		}
	}
	if(escaped || quote || angle || comment) {
		return -1;
	}
	value->s = (char *)start;
	value->len = end - start;
	*cursor = NULL;
	return 1;
}

/**
 * unfold SIP LWS and trim whitespace at both ends of a value
 */
static int hdr_copy_value(const str *value, char *out)
{
	int i;
	int n = 0;
	char c;

	for(i = 0; i < value->len; i++) {
		c = value->s[i];
		if(c == '\r') {
			if(i + 2 >= value->len || value->s[i + 1] != '\n'
					|| (value->s[i + 2] != ' ' && value->s[i + 2] != '\t')) {
				return -1;
			}
			i += 2;
			while(i + 1 < value->len
					&& (value->s[i + 1] == ' ' || value->s[i + 1] == '\t')) {
				i++;
			}
			c = ' ';
		} else if(c == '\n') {
			return -1;
		}
		if((c == ' ' || c == '\t') && n == 0) {
			continue;
		}
		out[n] = c;
		n++;
	}
	while(n > 0 && (out[n - 1] == ' ' || out[n - 1] == '\t')) {
		n--;
	}
	return n;
}

/**
 *
 */
static void hdr_free_replacements(struct hdr_replacement *head)
{
	struct hdr_replacement *next;
	while(head != NULL) {
		next = head->next;
		if(head->text != NULL) {
			pkg_free(head->text);
		}
		pkg_free(head);
		head = next;
	}
}

/**
 *
 */
static int hdr_get_wanted(str *name, hdr_field_t *wanted)
{
	int i;
	if(name == NULL || name->s == NULL || name->len <= 0) {
		return -1;
	}
	for(i = 0; i < name->len; i++) {
		if((name->s[i] < 'A' || name->s[i] > 'Z')
				&& (name->s[i] < 'a' || name->s[i] > 'z')
				&& (name->s[i] < '0' || name->s[i] > '9')
				&& (name->s[i] == '\0'
						|| strchr("-.!%*_+`'~", name->s[i]) == NULL)) {
			return -1;
		}
	}
	memset(wanted, 0, sizeof(*wanted));
	parse_hname2_str(name, wanted);
	return wanted->type == HDR_ERROR_T ? -1 : 0;
}

/**
 *
 */
int textops_hdr_split(sip_msg_t *msg, str *name)
{
	hdr_field_t wanted;
	hdr_field_t *hf;
	struct hdr_replacement *head = NULL;
	struct hdr_replacement *change;
	struct lump *l;
	str value;
	const char *cursor;
	char *out;
	int mode;
	int count;
	int rc;
	int n;
	int size;
	int changed = 0;

	if(hdr_get_wanted(name, &wanted) < 0 || hdr_nonlist_type(wanted.type)) {
		LM_ERR("header name cannot be split\n");
		return -1;
	}
	if(parse_headers(msg, HDR_EOH_F, 0) < 0) {
		return -1;
	}
	for(hf = msg->headers; hf != NULL; hf = hf->next) {
		if(!hdr_name_matches(hf, &wanted, name)) {
			continue;
		}
		mode = hdr_list_mode(hf->type);
		cursor = hf->body.s;
		count = 0;
		size = 0;
		while((rc = hdr_next_value(&hf->body, &cursor, &value, mode)) > 0) {
			/* One header name, separator, value and CRLF per item. */
			if(hf->name.len > INT_MAX - 4 || size > INT_MAX - hf->name.len - 4
					|| value.len > INT_MAX - size - hf->name.len - 4) {
				goto error;
			}
			size += hf->name.len + 4 + value.len;
			count++;
		}
		if(rc < 0) {
			goto error;
		}
		if(count <= 1) {
			continue;
		}
		change = pkg_malloc(sizeof(*change));
		if(change == NULL) {
			goto error;
		}
		memset(change, 0, sizeof(*change));
		change->field = hf;
		change->text = pkg_malloc(size);
		if(change->text == NULL) {
			pkg_free(change);
			goto error;
		}
		change->next = head;
		head = change;
		out = change->text;
		cursor = hf->body.s;
		while((rc = hdr_next_value(&hf->body, &cursor, &value, mode)) > 0) {
			memcpy(out, hf->name.s, hf->name.len);
			out += hf->name.len;
			*out++ = ':';
			*out++ = ' ';
			n = hdr_copy_value(&value, out);
			if(n <= 0) {
				goto error;
			}
			out += n;
			*out++ = '\r';
			*out++ = '\n';
		}
		if(rc < 0) {
			goto error;
		}
		change->len = out - change->text;
	}
	for(change = head; change != NULL; change = change->next) {
		l = del_lump(
				msg, change->field->name.s - msg->buf, change->field->len, 0);
		if(l == NULL
				|| insert_new_lump_after(l, change->text, change->len, 0)
						   == NULL) {
			goto error;
		}
		change->text = NULL;
		changed = 1;
	}
	hdr_free_replacements(head);
	return changed ? 1 : -1;

error:
	LM_ERR("failed to split header values\n");
	hdr_free_replacements(head);
	return -1;
}

/**
 *
 */
int textops_hdr_merge(sip_msg_t *msg, str *name)
{
	hdr_field_t wanted;
	hdr_field_t *hf;
	hdr_field_t *first = NULL;
	struct lump *l;
	char *out;
	char *p;
	int count = 0;
	int size = 0;
	int n;
	int copied = 0;

	if(hdr_get_wanted(name, &wanted) < 0 || hdr_nonlist_type(wanted.type)) {
		LM_ERR("header name cannot be merged\n");
		return -1;
	}
	if(parse_headers(msg, HDR_EOH_F, 0) < 0) {
		return -1;
	}
	for(hf = msg->headers; hf != NULL; hf = hf->next) {
		if(!hdr_name_matches(hf, &wanted, name)) {
			continue;
		}
		if(first == NULL) {
			first = hf;
		}
		if(hf->type == HDR_CONTACT_T && hf->body.len == 1
				&& hf->body.s[0] == '*') {
			LM_ERR("Contact: * cannot be merged\n");
			return -1;
		}
		if(hf->body.len > INT_MAX - size - 2) {
			return -1;
		}
		size += hf->body.len + 2;
		count++;
	}
	if(count < 2) {
		return -1;
	}
	if(first->name.len > INT_MAX - size - 4) {
		return -1;
	}
	size += first->name.len + 4;
	out = pkg_malloc(size);
	if(out == NULL) {
		return -1;
	}
	p = out;
	memcpy(p, first->name.s, first->name.len);
	p += first->name.len;
	*p++ = ':';
	*p++ = ' ';
	for(hf = msg->headers; hf != NULL; hf = hf->next) {
		if(!hdr_name_matches(hf, &wanted, name)) {
			continue;
		}
		if(copied) {
			*p++ = ',';
			*p++ = ' ';
		}
		n = hdr_copy_value(&hf->body, p);
		if(n <= 0) {
			pkg_free(out);
			return -1;
		}
		p += n;
		copied++;
	}
	*p++ = '\r';
	*p++ = '\n';
	l = del_lump(msg, first->name.s - msg->buf, first->len, 0);
	if(l == NULL || insert_new_lump_after(l, out, p - out, 0) == NULL) {
		pkg_free(out);
		return -1;
	}
	for(hf = first->next; hf != NULL; hf = hf->next) {
		if(hdr_name_matches(hf, &wanted, name)
				&& del_lump(msg, hf->name.s - msg->buf, hf->len, 0) == NULL) {
			return -1;
		}
	}
	return 1;
}
