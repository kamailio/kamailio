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
 * History-Info editing functions for siputils (RFC 7044)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <limits.h>
#include <string.h>
#include <strings.h>

#include "history_info.h"
#include "../../core/data_lump.h"
#include "../../core/dprint.h"
#include "../../core/mem/mem.h"
#include "../../core/mod_fix.h"
#include "../../core/parser/parse_history_info.h"
#include "../../core/parser/parse_uri.h"
#include "../../core/trim.h"

/**
 *
 */
typedef struct hi_item
{
	str text; /* owned; index and uri point into it */
	str index;
	str uri;
	struct hi_item *next;
} hi_item_t;

/**
 *
 */
typedef struct hi_state
{
	sip_msg_t *msg;
	unsigned int msgid;
	int pid;
	char *buf;
	struct lump *lumps;
	hi_item_t *items;
	struct lump *wire_lump;
	str privacy_wire; /* owned, complete replacement Privacy header or empty */
	int privacy_rewritten;
} hi_state_t;

/* a worker handles one message at a time */
static hi_state_t hi_state;

/**
 *
 */
static void hi_items_free(hi_item_t *items)
{
	hi_item_t *next;
	while(items) {
		next = items->next;
		pkg_free(items->text.s);
		pkg_free(items);
		items = next;
	}
}

/**
 *
 */
void hi_state_destroy(void)
{
	hi_items_free(hi_state.items);
	if(hi_state.privacy_wire.s) {
		pkg_free(hi_state.privacy_wire.s);
	}
	memset(&hi_state, 0, sizeof(hi_state));
}

/**
 *
 */
static hi_item_t *hi_item_from_owned(char *text, int len)
{
	history_info_t *parsed = NULL;
	hi_item_t *item;
	str body;

	body.s = text;
	body.len = len;
	if(parse_history_info_body(&body, &parsed) < 0) {
		return NULL;
	}
	if(parsed->next) {
		free_history_info_body(parsed);
		return NULL;
	}
	item = pkg_malloc(sizeof(*item));
	if(item == NULL) {
		PKG_MEM_ERROR;
		free_history_info_body(parsed);
		return NULL;
	}
	memset(item, 0, sizeof(*item));
	item->text = body;
	item->index = parsed->index;
	item->uri = parsed->target.uri;
	free_history_info_body(parsed);
	return item;
}

/**
 *
 */
static hi_item_t *hi_item_copy(const str *text)
{
	hi_item_t *item;
	char *buf;

	if(text == NULL || text->s == NULL || text->len <= 0) {
		return NULL;
	}
	buf = pkg_malloc(text->len);
	if(buf == NULL) {
		PKG_MEM_ERROR;
		return NULL;
	}
	memcpy(buf, text->s, text->len);
	item = hi_item_from_owned(buf, text->len);
	if(item == NULL) {
		pkg_free(buf);
	}
	return item;
}

/**
 *
 */
static hi_item_t *hi_items_copy(const hi_item_t *src)
{
	hi_item_t *head = NULL, *tail = NULL, *item;
	for(; src; src = src->next) {
		item = hi_item_copy(&src->text);
		if(item == NULL) {
			hi_items_free(head);
			return NULL;
		}
		if(tail) {
			tail->next = item;
		} else {
			head = item;
		}
		tail = item;
	}
	return head;
}

/**
 *
 */
static struct lump *hi_find_wire_lump(struct lump *lump)
{
	static const char prefix[] = "History-Info: ";
	struct lump *found;

	if(lump == NULL) {
		return NULL;
	}
	if(lump->op == LUMP_ADD && lump->type == HDR_HISTORYINFO_T
			&& lump->u.value != NULL && lump->len >= (int)sizeof(prefix) - 1
			&& !memcmp(lump->u.value, prefix, sizeof(prefix) - 1)) {
		return lump;
	}
	if((found = hi_find_wire_lump(lump->before)) != NULL) {
		return found;
	}
	if((found = hi_find_wire_lump(lump->after)) != NULL) {
		return found;
	}
	return hi_find_wire_lump(lump->next);
}

/**
 *
 */
static int hi_has_privacy_delete(struct lump *lump)
{
	if(lump == NULL) {
		return 0;
	}
	return (lump->op == LUMP_DEL && lump->type == HDR_PRIVACY_T)
		   || hi_has_privacy_delete(lump->before)
		   || hi_has_privacy_delete(lump->after)
		   || hi_has_privacy_delete(lump->next);
}

/**
 * branch can receive a shallow copy of pending edits from the request
 */
static int hi_state_from_lumps(sip_msg_t *msg)
{
	static const char prefix[] = "History-Info: ";
	static const char privacy_prefix[] = "Privacy: ";
	struct lump *lump;
	history_info_t *entry, *parsed = NULL;
	hi_item_t *tail = NULL, *item;
	str body;
	char *end, *line_end;

	lump = hi_find_wire_lump(msg->add_rm);
	if(lump == NULL) {
		return 0;
	}
	end = lump->u.value + lump->len;
	body.s = lump->u.value + sizeof(prefix) - 1;
	line_end = memchr(body.s, '\r', end - body.s);
	if(line_end == NULL || line_end + 1 >= end || line_end[1] != '\n') {
		return -1;
	}
	body.len = line_end - body.s;
	if(parse_history_info_body(&body, &parsed) < 0) {
		return -1;
	}
	for(entry = parsed; entry; entry = entry->next) {
		item = hi_item_copy(&entry->body);
		if(item == NULL) {
			free_history_info_body(parsed);
			return -1;
		}
		if(tail) {
			tail->next = item;
		} else {
			hi_state.items = item;
		}
		tail = item;
	}
	free_history_info_body(parsed);
	line_end += 2;
	if(line_end < end) {
		if(end - line_end < (int)sizeof(privacy_prefix) - 1
				|| memcmp(
						line_end, privacy_prefix, sizeof(privacy_prefix) - 1)) {
			return -1;
		}
		hi_state.privacy_wire.len = end - line_end;
		hi_state.privacy_wire.s = pkg_malloc(hi_state.privacy_wire.len);
		if(hi_state.privacy_wire.s == NULL) {
			PKG_MEM_ERROR;
			return -1;
		}
		memcpy(hi_state.privacy_wire.s, line_end, hi_state.privacy_wire.len);
		hi_state.privacy_rewritten = 1;
	}
	if(hi_has_privacy_delete(msg->add_rm)) {
		hi_state.privacy_rewritten = 1;
	}
	hi_state.wire_lump = lump;
	return 1;
}

/**
 *
 */
static int hi_state_prepare(sip_msg_t *msg)
{
	hdr_field_t *hf;
	history_info_t *entry;
	hi_item_t *tail = NULL, *item;
	int from_lumps;

	if(msg == NULL || parse_headers(msg, HDR_EOH_F, 0) < 0) {
		return -1;
	}
	if(hi_state.msg == msg && hi_state.msgid == msg->id
			&& hi_state.pid == msg->pid && hi_state.buf == msg->buf
			&& hi_state.lumps == msg->add_rm
			&& (hi_state.wire_lump == NULL
					|| hi_find_wire_lump(msg->add_rm) == hi_state.wire_lump)) {
		return 0;
	}
	hi_state_destroy();
	hi_state.msg = msg;
	hi_state.msgid = msg->id;
	hi_state.pid = msg->pid;
	hi_state.buf = msg->buf;
	hi_state.lumps = msg->add_rm;
	from_lumps = hi_state_from_lumps(msg);
	if(from_lumps < 0) {
		goto error;
	}
	if(from_lumps > 0) {
		return 0;
	}
	if(msg->history_info == NULL) {
		return 0;
	}
	if(parse_history_info_header(msg) < 0) {
		goto error;
	}
	for(hf = msg->history_info; hf; hf = next_sibling_hdr(hf)) {
		for(entry = (history_info_t *)hf->parsed; entry; entry = entry->next) {
			item = hi_item_copy(&entry->body);
			if(item == NULL) {
				goto error;
			}
			if(tail) {
				tail->next = item;
			} else {
				hi_state.items = item;
			}
			tail = item;
		}
	}
	return 0;
error:
	hi_state_destroy();
	return -1;
}

/**
 *
 */
static int hi_index_equal(const str *a, const str *b)
{
	return a->len == b->len && memcmp(a->s, b->s, a->len) == 0;
}

/**
 * compare decimal components without integer conversion or overflow */
static int hi_index_compare(const str *a, const str *b)
{
	int ia = 0, ib = 0, sa, sb, la, lb, cmp;
	while(ia < a->len && ib < b->len) {
		sa = ia;
		sb = ib;
		while(ia < a->len && a->s[ia] != '.') {
			ia++;
		}
		while(ib < b->len && b->s[ib] != '.') {
			ib++;
		}
		la = ia - sa;
		lb = ib - sb;
		if(la != lb) {
			return (la > lb) ? 1 : -1;
		}
		cmp = memcmp(a->s + sa, b->s + sb, la);
		if(cmp != 0) {
			return (cmp > 0) ? 1 : -1;
		}
		if(ia < a->len) {
			ia++;
		}
		if(ib < b->len) {
			ib++;
		}
	}
	if(ia < a->len) {
		return 1;
	}
	if(ib < b->len) {
		return -1;
	}
	return 0;
}

/**
 *
 */
static hi_item_t *hi_find_unique(hi_item_t *items, const str *index)
{
	hi_item_t *found = NULL;
	for(; items; items = items->next) {
		if(hi_index_equal(&items->index, index)) {
			if(found) {
				return NULL;
			}
			found = items;
		}
	}
	return found;
}

/**
 *
 */
static int hi_build_wire(const hi_item_t *items, const str *privacy, str *wire)
{
	static const char prefix[] = "History-Info: ";
	const hi_item_t *item;
	char *p;
	size_t len = sizeof(prefix) - 1 + 2 + privacy->len;
	int count = 0;

	for(item = items; item; item = item->next) {
		len += item->text.len + (count != 0 ? 2 : 0);
		count++;
	}
	if(count == 0 || len > INT_MAX) {
		return -1;
	}
	wire->s = pkg_malloc(len);
	if(wire->s == NULL) {
		PKG_MEM_ERROR;
		return -1;
	}
	wire->len = len;
	p = wire->s;
	memcpy(p, prefix, sizeof(prefix) - 1);
	p += sizeof(prefix) - 1;
	count = 0;
	for(item = items; item; item = item->next) {
		if(count++) {
			memcpy(p, ", ", 2);
			p += 2;
		}
		memcpy(p, item->text.s, item->text.len);
		p += item->text.len;
	}
	memcpy(p, "\r\n", 2);
	p += 2;
	if(privacy->len) {
		memcpy(p, privacy->s, privacy->len);
	}
	return 0;
}

/**
 *
 */
static int hi_count_original_headers(sip_msg_t *msg, int privacy)
{
	hdr_field_t *hf;
	int count = 1; /* possible insertion anchor */
	for(hf = msg->history_info; hf; hf = next_sibling_hdr(hf)) {
		count++;
	}
	if(privacy) {
		for(hf = msg->privacy; hf; hf = next_sibling_hdr(hf)) {
			count++;
		}
	}
	return count;
}

/**
 *
 */
static int hi_commit(
		sip_msg_t *msg, hi_item_t *items, int replace_privacy, str *new_privacy)
{
	str wire = STR_NULL;
	str *privacy = replace_privacy ? new_privacy : &hi_state.privacy_wire;
	struct lump **created = NULL, *anchor = NULL, *added;
	hdr_field_t *hf;
	int ncreated = 0, capacity = 0;

	if(hi_build_wire(items, privacy, &wire) < 0) {
		return -1;
	}
	if(hi_state.wire_lump == NULL || replace_privacy) {
		capacity = hi_count_original_headers(msg, replace_privacy);
		created = pkg_malloc(sizeof(*created) * capacity);
		if(created == NULL) {
			PKG_MEM_ERROR;
			goto error;
		}
	}
	if(hi_state.wire_lump == NULL) {
		for(hf = msg->history_info; hf; hf = next_sibling_hdr(hf)) {
			added = del_lump(
					msg, hf->name.s - msg->buf, hf->len, HDR_HISTORYINFO_T);
			if(added == NULL) {
				goto error;
			}
			created[ncreated++] = added;
			if(anchor == NULL) {
				anchor = added;
			}
		}
		if(anchor == NULL) {
			if(msg->last_header == NULL) {
				goto error;
			}
			anchor = anchor_lump(msg,
					msg->last_header->name.s + msg->last_header->len - msg->buf,
					0, HDR_HISTORYINFO_T);
			if(anchor == NULL) {
				goto error;
			}
			created[ncreated++] = anchor;
		}
	}
	if(replace_privacy && !hi_state.privacy_rewritten) {
		for(hf = msg->privacy; hf; hf = next_sibling_hdr(hf)) {
			added = del_lump(
					msg, hf->name.s - msg->buf, hf->len, HDR_PRIVACY_T);
			if(added == NULL) {
				goto error;
			}
			created[ncreated++] = added;
		}
	}
	if(hi_state.wire_lump == NULL) {
		added = insert_new_lump_after(
				anchor, wire.s, wire.len, HDR_HISTORYINFO_T);
		if(added == NULL) {
			goto error;
		}
		hi_state.wire_lump = added;
	} else {
		if(hi_state.wire_lump->flags & LUMPFLAG_SHMEM) {
			goto error;
		}
		if(!(hi_state.wire_lump->flags & LUMPFLAG_DUPED)) {
			pkg_free(hi_state.wire_lump->u.value);
		}
		hi_state.wire_lump->u.value = wire.s;
		hi_state.wire_lump->len = wire.len;
		hi_state.wire_lump->flags &= ~LUMPFLAG_DUPED;
	}
	hi_items_free(hi_state.items);
	hi_state.items = items;
	hi_state.lumps = msg->add_rm;
	if(replace_privacy) {
		if(hi_state.privacy_wire.s) {
			pkg_free(hi_state.privacy_wire.s);
		}
		hi_state.privacy_wire = *new_privacy;
		hi_state.privacy_rewritten = 1;
	}
	if(created) {
		pkg_free(created);
	}
	return 1;
error:
	while(ncreated > 0) {
		remove_lump(msg, created[--ncreated]);
	}
	if(created) {
		pkg_free(created);
	}
	pkg_free(wire.s);
	return -1;
}

/**
 *
 */
int ki_hi_add(sip_msg_t *msg, str *uri, str *index, str *mode, str *reference)
{
	hi_item_t *items = NULL, *tail, *item;
	str body;
	char *p;
	int len;

	if(msg == NULL || !IS_SIP_REQUEST(msg) || uri == NULL || index == NULL
			|| mode == NULL || reference == NULL || uri->len <= 0
			|| index->len <= 0 || hi_state_prepare(msg) < 0) {
		return -1;
	}
	if(mode->len == 0) {
		if(reference->len != 0) {
			return -1;
		}
	} else if(!((mode->len == 2 && !strncasecmp(mode->s, "rc", 2))
					  || (mode->len == 2 && !strncasecmp(mode->s, "mp", 2))
					  || (mode->len == 2 && !strncasecmp(mode->s, "np", 2)))
			  || reference->len == 0
			  || hi_find_unique(hi_state.items, reference) == NULL) {
		return -1;
	}
	if(uri->len > INT_MAX - index->len - reference->len - 32) {
		return -1;
	}
	len = uri->len + index->len + 9; /* <uri>;index=index */
	if(mode->len) {
		len += mode->len + reference->len + 2;
	}
	body.s = pkg_malloc(len);
	if(body.s == NULL) {
		PKG_MEM_ERROR;
		return -1;
	}
	body.len = len;
	p = body.s;
	*p++ = '<';
	memcpy(p, uri->s, uri->len);
	p += uri->len;
	memcpy(p, ">;index=", 8);
	p += 8;
	memcpy(p, index->s, index->len);
	p += index->len;
	if(mode->len) {
		*p++ = ';';
		memcpy(p, mode->s, mode->len);
		p += mode->len;
		*p++ = '=';
		memcpy(p, reference->s, reference->len);
	}
	item = hi_item_from_owned(body.s, body.len);
	if(item == NULL) {
		pkg_free(body.s);
		return -1;
	}
	if(!hi_index_equal(&item->index, index)) {
		goto error_item;
	}
	for(tail = hi_state.items; tail && tail->next; tail = tail->next)
		;
	if(tail == NULL) {
		if(index->len != 1 || index->s[0] != '1') {
			goto error_item;
		}
	} else if(hi_index_compare(&tail->index, index) >= 0
			  || hi_find_unique(hi_state.items, index) != NULL) {
		goto error_item;
	}
	items = hi_items_copy(hi_state.items);
	if(hi_state.items && items == NULL) {
		goto error_item;
	}
	if(items == NULL) {
		items = item;
	} else {
		for(tail = items; tail->next; tail = tail->next)
			;
		tail->next = item;
	}
	if(hi_commit(msg, items, 0, NULL) < 0) {
		hi_items_free(items);
		return -1;
	}
	return 1;
error_item:
	hi_items_free(item);
	return -1;
}

/**
 *
 */
static int hi_item_replace_uri(hi_item_t **item, const str *uri)
{
	hi_item_t *replacement;
	char *p, *text;
	int prefix, suffix, len;

	prefix = (*item)->uri.s - (*item)->text.s;
	suffix = (*item)->text.len - prefix - (*item)->uri.len;
	if(uri->len > INT_MAX - prefix - suffix) {
		return -1;
	}
	len = prefix + uri->len + suffix;
	text = pkg_malloc(len);
	if(text == NULL) {
		PKG_MEM_ERROR;
		return -1;
	}
	p = text;
	memcpy(p, (*item)->text.s, prefix);
	p += prefix;
	memcpy(p, uri->s, uri->len);
	p += uri->len;
	memcpy(p, (*item)->uri.s + (*item)->uri.len, suffix);
	replacement = hi_item_from_owned(text, len);
	if(replacement == NULL) {
		pkg_free(text);
		return -1;
	}
	replacement->next = (*item)->next;
	(*item)->next = NULL;
	hi_items_free(*item);
	*item = replacement;
	return 0;
}

/**
 *
 */
int ki_hi_set_reason(sip_msg_t *msg, str *index, str *status)
{
	static const char reason[] = "Reason=SIP%3Bcause%3D";
	hi_item_t *items, **cursor, *item;
	str uri;
	char *p, *query, *field, *end, *next, *reason_field = NULL;
	int reason_len = 0;
	int code;

	if(msg == NULL || index == NULL || status == NULL || status->len != 3
			|| hi_state_prepare(msg) < 0) {
		return -1;
	}
	if(status->s[0] < '1' || status->s[0] > '6' || status->s[1] < '0'
			|| status->s[1] > '9' || status->s[2] < '0' || status->s[2] > '9') {
		return -1;
	}
	code = (status->s[0] - '0') * 100 + (status->s[1] - '0') * 10
		   + (status->s[2] - '0');
	if(code == 100 || (code >= 200 && code < 300)) {
		return -1;
	}
	if(hi_find_unique(hi_state.items, index) == NULL) {
		return -1;
	}
	items = hi_items_copy(hi_state.items);
	if(items == NULL) {
		return -1;
	}
	for(cursor = &items; *cursor; cursor = &(*cursor)->next) {
		if(hi_index_equal(&(*cursor)->index, index)) {
			break;
		}
	}
	item = *cursor;
	if(item->uri.len >= 4 && !strncasecmp(item->uri.s, "tel:", 4)) {
		hi_items_free(items);
		return -1;
	}
	end = item->uri.s + item->uri.len;
	query = memchr(item->uri.s, '?', item->uri.len);
	if(query) {
		for(field = query + 1; field < end; field = next + 1) {
			next = memchr(field, '&', end - field);
			if(next == NULL) {
				next = end;
			}
			if(next - field >= 7 && !strncasecmp(field, "Reason=", 7)) {
				if(reason_field != NULL) {
					hi_items_free(items);
					return -1;
				}
				reason_field = field;
				reason_len = next - field;
			}
			if(next == end) {
				break;
			}
		}
	}
	if(item->uri.len > INT_MAX - (int)sizeof(reason) - status->len - 1) {
		hi_items_free(items);
		return -1;
	}
	uri.len = item->uri.len + sizeof(reason) - 1 + status->len
			  + (reason_field == NULL ? 1 : -reason_len);
	uri.s = pkg_malloc(uri.len);
	if(uri.s == NULL) {
		PKG_MEM_ERROR;
		hi_items_free(items);
		return -1;
	}
	p = uri.s;
	if(reason_field) {
		memcpy(p, item->uri.s, reason_field - item->uri.s);
		p += reason_field - item->uri.s;
	} else {
		memcpy(p, item->uri.s, item->uri.len);
		p += item->uri.len;
		*p++ = query ? '&' : '?';
	}
	memcpy(p, reason, sizeof(reason) - 1);
	p += sizeof(reason) - 1;
	memcpy(p, status->s, status->len);
	p += status->len;
	if(reason_field) {
		memcpy(p, reason_field + reason_len, end - reason_field - reason_len);
	}
	if(hi_item_replace_uri(cursor, &uri) < 0) {
		pkg_free(uri.s);
		hi_items_free(items);
		return -1;
	}
	pkg_free(uri.s);
	if(hi_commit(msg, items, 0, NULL) < 0) {
		hi_items_free(items);
		return -1;
	}
	return 1;
}

/**
 * remove the history priv-value while preserving all other Privacy values
 */
static int hi_make_privacy_wire(sip_msg_t *msg, str *wire, int *changed)
{
	static const char prefix[] = "Privacy: ";
	hdr_field_t *hf;
	str value;
	char *p, *cursor, *end, *sep;
	size_t capacity = sizeof(prefix) + 2;
	int count = 0;

	*changed = 0;
	wire->s = NULL;
	wire->len = 0;
	for(hf = msg->privacy; hf; hf = next_sibling_hdr(hf)) {
		capacity += hf->body.len + 1;
	}
	if(capacity > INT_MAX) {
		return -1;
	}
	wire->s = pkg_malloc(capacity);
	if(wire->s == NULL) {
		PKG_MEM_ERROR;
		return -1;
	}
	p = wire->s;
	memcpy(p, prefix, sizeof(prefix) - 1);
	p += sizeof(prefix) - 1;
	for(hf = msg->privacy; hf; hf = next_sibling_hdr(hf)) {
		cursor = hf->body.s;
		end = cursor + hf->body.len;
		while(cursor < end) {
			sep = memchr(cursor, ';', end - cursor);
			if(sep == NULL) {
				sep = end;
			}
			value.s = cursor;
			value.len = sep - cursor;
			trim(&value);
			if(value.len == 7 && !strncasecmp(value.s, "history", 7)) {
				*changed = 1;
			} else if(value.len > 0) {
				if(count++) {
					*p++ = ';';
				}
				memcpy(p, value.s, value.len);
				p += value.len;
			}
			cursor = (sep == end) ? end : sep + 1;
		}
	}
	if(count) {
		memcpy(p, "\r\n", 2);
		p += 2;
		wire->len = p - wire->s;
	}
	if(!*changed) {
		pkg_free(wire->s);
		wire->s = NULL;
		wire->len = 0;
	}
	return 0;
}

/**
 *
 */
int ki_hi_apply_privacy(sip_msg_t *msg, str *domain)
{
	hi_item_t *items, **cursor, *item;
	sip_uri_t parsed;
	str anonymous, privacy = STR_NULL;
	int changed = 0, replace_privacy = 0;

	if(msg == NULL || domain == NULL || domain->s == NULL || domain->len == 0
			|| hi_state_prepare(msg) < 0 || hi_state.items == NULL) {
		return -1;
	}
	items = hi_items_copy(hi_state.items);
	if(items == NULL) {
		return -1;
	}
	for(cursor = &items; *cursor; cursor = &(*cursor)->next) {
		item = *cursor;
		if(parse_uri(item->uri.s, item->uri.len, &parsed) < 0
				|| parsed.host.len != domain->len
				|| strncasecmp(parsed.host.s, domain->s, domain->len)) {
			continue;
		}
		if(item->uri.len >= 5 && !strncasecmp(item->uri.s, "sips:", 5)) {
			anonymous.s = "sips:anonymous@anonymous.invalid";
		} else {
			anonymous.s = "sip:anonymous@anonymous.invalid";
		}
		anonymous.len = strlen(anonymous.s);
		if(hi_item_replace_uri(cursor, &anonymous) < 0) {
			goto error;
		}
		changed = 1;
	}
	if(!hi_state.privacy_rewritten) {
		if(hi_make_privacy_wire(msg, &privacy, &replace_privacy) < 0) {
			goto error;
		}
	}
	if(!changed && !replace_privacy) {
		hi_items_free(items);
		return 1;
	}
	if(hi_commit(msg, items, replace_privacy, &privacy) < 0) {
		goto error;
	}
	return 1;
error:
	hi_items_free(items);
	if(privacy.s) {
		pkg_free(privacy.s);
	}
	return -1;
}

/**
 *
 */
int w_hi_add(sip_msg_t *msg, char *puri, char *pindex, char *pmode, char *pref)
{
	str uri, index, mode, reference;
	if(fixup_get_svalue(msg, (gparam_t *)puri, &uri) < 0
			|| fixup_get_svalue(msg, (gparam_t *)pindex, &index) < 0
			|| fixup_get_svalue(msg, (gparam_t *)pmode, &mode) < 0
			|| fixup_get_svalue(msg, (gparam_t *)pref, &reference) < 0) {
		return -1;
	}
	return ki_hi_add(msg, &uri, &index, &mode, &reference);
}

/**
 *
 */
int w_hi_set_reason(sip_msg_t *msg, char *pindex, char *pstatus)
{
	str index, status;
	if(fixup_get_svalue(msg, (gparam_t *)pindex, &index) < 0
			|| fixup_get_svalue(msg, (gparam_t *)pstatus, &status) < 0) {
		return -1;
	}
	return ki_hi_set_reason(msg, &index, &status);
}

/**
 *
 */
int w_hi_apply_privacy(sip_msg_t *msg, char *pdomain)
{
	str domain;
	if(fixup_get_svalue(msg, (gparam_t *)pdomain, &domain) < 0) {
		return -1;
	}
	return ki_hi_apply_privacy(msg, &domain);
}
