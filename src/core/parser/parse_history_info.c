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
 *
 * History-Info header parser (RFC 7044)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <string.h>
#include <strings.h>

#include "parse_history_info.h"
#include "../dprint.h"
#include "../mem/mem.h"

static int hi_token_char(char c)
{
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
		   || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '!'
		   || c == '%' || c == '*' || c == '_' || c == '+' || c == '`'
		   || c == '\'' || c == '~';
}

/* skip SIP linear whitespace; an unfolded CR or LF remains an error */
static const char *hi_skip_lws(const char *p, const char *end)
{
	while(p < end) {
		if(*p == ' ' || *p == '\t') {
			p++;
		} else if(*p == '\r' && p + 2 < end && p[1] == '\n'
				  && (p[2] == ' ' || p[2] == '\t')) {
			p += 2;
		} else if(*p == '\n' && p + 1 < end && (p[1] == ' ' || p[1] == '\t')) {
			p++;
		} else {
			break;
		}
	}
	return p;
}

/**
 *
 */
static int hi_valid_index(const str *value)
{
	int i;
	int segment_start = 0;

	if(value->len == 0) {
		return 0;
	}
	for(i = 0; i < value->len; i++) {
		if(value->s[i] == '.') {
			if(i == segment_start) {
				return 0;
			}
			segment_start = i + 1;
		} else if(value->s[i] < '0' || value->s[i] > '9'
				  || (i > segment_start && value->s[segment_start] == '0')) {
			return 0;
		}
	}
	return segment_start < value->len;
}

/**
 *
 */
static int hi_valid_display(const str *name)
{
	const char *p = name->s;
	const char *end = p + name->len;

	p = hi_skip_lws(p, end);
	if(p == end) {
		return 1;
	}
	if(*p == '"') {
		p++;
		while(p < end && *p != '"') {
			if(*p == '\\') {
				p++;
				if(p == end) {
					return 0;
				}
			} else if(*p == '\r' || *p == '\n') {
				const char *next = hi_skip_lws(p, end);
				if(next == p) {
					return 0;
				}
				p = next;
				continue;
			} else if(*p == 0) {
				return 0;
			}
			p++;
		}
		return p < end && hi_skip_lws(p + 1, end) == end;
	}
	while(p < end) {
		if(!hi_token_char(*p)) {
			return 0;
		}
		while(p < end && hi_token_char(*p)) {
			p++;
		}
		if(p == end) {
			return 0;
		}
		if(*p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') {
			return 0;
		}
		p = hi_skip_lws(p, end);
	}
	return 1;
}

/**
 *
 */
static int hi_valid_uri(const str *uri)
{
	int i;

	if(uri->len < 3
			|| !((uri->s[0] >= 'A' && uri->s[0] <= 'Z')
					|| (uri->s[0] >= 'a' && uri->s[0] <= 'z'))) {
		return 0;
	}
	for(i = 1; i < uri->len; i++) {
		if(uri->s[i] == ':') {
			return i + 1 < uri->len;
		}
		if(!((uri->s[i] >= 'A' && uri->s[i] <= 'Z')
				   || (uri->s[i] >= 'a' && uri->s[i] <= 'z')
				   || (uri->s[i] >= '0' && uri->s[i] <= '9') || uri->s[i] == '+'
				   || uri->s[i] == '-' || uri->s[i] == '.')) {
			return 0;
		}
	}
	return 0;
}

/**
 *
 */
void free_history_info_body(history_info_t *entries)
{
	history_info_t *entry;
	history_info_param_t *param;

	while(entries) {
		entry = entries;
		entries = entries->next;
		while(entry->params) {
			param = entry->params;
			entry->params = param->next;
			pkg_free(param);
		}
		pkg_free(entry);
	}
}

/**
 *
 */
int parse_history_info_body(const str *body, history_info_t **entries)
{
	const char *p, *end, *start, *entry_end, *name_end;
	str remainder;
	history_info_t *head = NULL, *tail = NULL, *entry;
	history_info_param_t *param, *last_param;
	str *known;
	int target_seen, non_token_value;

	if(entries == NULL) {
		return -1;
	}
	*entries = NULL;
	if(body == NULL || body->s == NULL || body->len <= 0) {
		return -1;
	}
	p = body->s;
	end = p + body->len;
	if(end > p && end[-1] == '\n') {
		end--;
		if(end > p && end[-1] == '\r') {
			end--;
		}
	}

	for(;;) {
		p = hi_skip_lws(p, end);
		if(p == end) {
			goto error;
		}
		entry = pkg_malloc(sizeof(*entry));
		if(entry == NULL) {
			PKG_MEM_ERROR;
			goto error;
		}
		memset(entry, 0, sizeof(*entry));
		entry->body.s = (char *)p;
		if(tail) {
			tail->next = entry;
		} else {
			head = entry;
		}
		tail = entry;

		remainder.s = (char *)p;
		remainder.len = end - p;
		if(parse_nameaddr(&remainder, &entry->target) < 0
				|| !hi_valid_display(&entry->target.name)
				|| !hi_valid_uri(&entry->target.uri)) {
			goto error;
		}
		for(start = entry->target.uri.s;
				start < entry->target.uri.s + entry->target.uri.len; start++) {
			if(*start <= ' ' || *start == '<' || *start == '>'
					|| *start == 127) {
				goto error;
			}
		}
		p += entry->target.len;
		entry_end = p;
		last_param = NULL;
		target_seen = 0;
		for(;;) {
			p = hi_skip_lws(p, end);
			if(p == end || *p == ',') {
				break;
			}
			if(*p++ != ';') {
				goto error;
			}
			p = hi_skip_lws(p, end);
			start = p;
			while(p < end && hi_token_char(*p)) {
				p++;
			}
			if(p == start) {
				goto error;
			}
			name_end = p;
			param = pkg_malloc(sizeof(*param));
			if(param == NULL) {
				PKG_MEM_ERROR;
				goto error;
			}
			memset(param, 0, sizeof(*param));
			param->name.s = (char *)start;
			param->name.len = p - start;
			if(last_param) {
				last_param->next = param;
			} else {
				entry->params = param;
			}
			last_param = param;
			p = hi_skip_lws(p, end);
			non_token_value = 0;
			if(p < end && *p == '=') {
				param->has_value = 1;
				p = hi_skip_lws(p + 1, end);
				if(p < end && *p == '"') {
					non_token_value = 1;
					param->value.s = (char *)++p;
					while(p < end && *p != '"') {
						if(*p == '\\') {
							p++;
							if(p == end) {
								goto error;
							}
						} else if(*p == '\r' || *p == '\n') {
							const char *next = hi_skip_lws(p, end);
							if(next == p) {
								goto error;
							}
							p = next;
							continue;
						} else if(*p == 0) {
							goto error;
						}
						p++;
					}
					if(p == end) {
						goto error;
					}
					param->value.len = p++ - param->value.s;
				} else if(p < end && *p == '[') {
					non_token_value = 1;
					param->value.s = (char *)p++;
					while(p < end && *p != ']') {
						if(!((*p >= '0' && *p <= '9')
								   || (*p >= 'a' && *p <= 'f')
								   || (*p >= 'A' && *p <= 'F') || *p == ':'
								   || *p == '.')) {
							goto error;
						}
						p++;
					}
					if(p == end || p == param->value.s + 1) {
						goto error;
					}
					param->value.len = ++p - param->value.s;
				} else {
					param->value.s = (char *)p;
					while(p < end && hi_token_char(*p)) {
						p++;
					}
					if(p == param->value.s) {
						goto error;
					}
					param->value.len = p - param->value.s;
				}
			}
			known = NULL;
			if(param->name.len == 5
					&& strncasecmp(param->name.s, "index", 5) == 0) {
				known = &entry->index;
			} else if(param->name.len == 2
					  && strncasecmp(param->name.s, "rc", 2) == 0) {
				known = &entry->rc;
			} else if(param->name.len == 2
					  && strncasecmp(param->name.s, "mp", 2) == 0) {
				known = &entry->mp;
			} else if(param->name.len == 2
					  && strncasecmp(param->name.s, "np", 2) == 0) {
				known = &entry->np;
			}
			if(known != NULL) {
				if(known->s != NULL || !param->has_value || non_token_value
						|| !hi_valid_index(&param->value)) {
					goto error;
				}
				if(known != &entry->index && target_seen++) {
					goto error;
				}
				*known = param->value;
			}
			entry_end = param->has_value ? p : name_end;
		}
		if(entry->index.s == NULL) {
			goto error;
		}
		entry->body.len = entry_end - entry->body.s;
		if(p == end) {
			break;
		}
		p++;
		if(hi_skip_lws(p, end) == end) {
			goto error;
		}
	}
	*entries = head;
	return 0;

error:
	free_history_info_body(head);
	LM_ERR("invalid History-Info header body\n");
	return -1;
}

/**
 *
 */
int parse_history_info_header(sip_msg_t *msg)
{
	hdr_field_t *hdr;
	history_info_t *entries;

	if(msg == NULL || parse_headers(msg, HDR_EOH_F, 0) < 0
			|| msg->history_info == NULL) {
		return -1;
	}
	for(hdr = msg->history_info; hdr; hdr = next_sibling_hdr(hdr)) {
		if(hdr->parsed != NULL) {
			continue;
		}
		if(parse_history_info_body(&hdr->body, &entries) < 0) {
			return -1;
		}
		hdr->parsed = entries;
	}
	return 0;
}
