/*
 * Message/CPIM (RFC 3862) reading and writing for instant messages: the
 * message headers, the IMDN headers and notifications (RFC 5438) and the
 * content.
 *
 * Written by Abdul Karim Barbour <a(dot)barbour(at)telekom(punkt)de>
 *
 * This file is part of Kamailio, a free SIP server.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Kamailio is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * Kamailio is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#include <string.h>
#include <strings.h>
#include <time.h>
#include <sys/time.h>
#include <limits.h>

#include "../../core/dprint.h"
#include "../../core/mem/mem.h"
#include "../../core/mod_fix.h"
#include "../../core/lvalue.h"
#include "../../core/parser/msg_parser.h"
#include "../../core/parser/parse_content.h"
#include "../../core/pvar.h"
#include "../../core/pvapi.h"
#include "../../core/trim.h"
#include "../../core/ut.h"

#include "smsops_cpim.h"

/* Namespace of the IMDN headers (RFC 5438 15.3) and the default namespace
 * of Message/CPIM (RFC 3862 7.2) */
#define SMS_CPIM_NS_IMDN "urn:ietf:params:imdn"
#define SMS_CPIM_NS_CORE "urn:ietf:params:cpim-headers:"

enum SMS_CPIM_PV
{
	SMS_CPIM_FROM,
	SMS_CPIM_TO,
	SMS_CPIM_DATETIME,
	SMS_CPIM_MESSAGE_ID,
	SMS_CPIM_MESSAGE_ID_XML,
	SMS_CPIM_DISPOSITION,
	SMS_CPIM_NOTIFY,
	SMS_CPIM_CONTENT_TYPE,
	SMS_CPIM_CONTENT_DISPOSITION,
	SMS_CPIM_ENCODING,
	SMS_CPIM_BODY
};

/* $cpim(h=<name>) and $cpim(ch=<name>) */
typedef struct sms_cpim_hname
{
	int content; /* 0 message header, 1 header of the content */
	str prefix;	 /* the namespace prefix of a message header, or empty */
	str local;	 /* the name without the prefix */
} sms_cpim_hname_t;

/* The next line of in from *pos, without its line end (CR LF; a single LF
 * is taken too). Returns 0 when there is no further line. */
static int sms_cpim_line(str *in, int *pos, str *line)
{
	int i = *pos;

	if(i >= in->len)
		return 0;
	line->s = in->s + i;
	while(i < in->len && in->s[i] != '\n')
		i++;
	line->len = (int)(in->s + i - line->s);
	if(line->len > 0 && line->s[line->len - 1] == '\r')
		line->len--;
	*pos = (i < in->len) ? i + 1 : i;
	return 1;
}

/* "Name: value" (RFC 3862 3) */
static int sms_cpim_header(str *line, str *name, str *value)
{
	char *colon = memchr(line->s, ':', line->len);

	if(colon == NULL || colon == line->s
			|| memchr(line->s, '\0', line->len) != NULL)
		return -1;
	name->s = line->s;
	name->len = (int)(colon - line->s);
	value->s = colon + 1;
	value->len = line->len - name->len - 1;
	trim(value);
	return 0;
}

/* The URI of "[ Formal-name ] <URI>" (RFC 3862 4.1) */
static void sms_cpim_uri(str *value, str *uri)
{
	int end = value->len - 1, start;

	uri->s = NULL;
	uri->len = 0;
	while(end >= 0 && value->s[end] != '>')
		end--;
	start = end - 1;
	while(start >= 0 && value->s[start] != '<')
		start--;
	if(start < 0)
		return;
	uri->s = value->s + start + 1;
	uri->len = end - start - 1;
}

/* The notifications a Disposition-Notification value asks for: values
 * separated by commas, each with optional parameters (RFC 5438 10) */
static int sms_cpim_notify(str *value)
{
	static str positive_delivery = str_init("positive-delivery"),
			   negative_delivery = str_init("negative-delivery"),
			   display = str_init("display"),
			   processing = str_init("processing");
	int flags = 0, i = 0, quoted;
	str token;
	char *semi;

	while(i < value->len) {
		token.s = value->s + i;
		quoted = 0;
		/* RFC 5438 10 permits RFC 3862 extension parameters. A comma
		 * inside a quoted String is not a request separator. The core
		 * find_not_quoted() does not handle an escaped backslash before
		 * a closing quote, so consume CPIM escape pairs explicitly. */
		while(i < value->len) {
			if(value->s[i] == '\\') {
				if(++i == value->len)
					return -1;
			} else if(value->s[i] == '"') {
				quoted = !quoted;
			} else if(!quoted && value->s[i] == ',') {
				break;
			}
			i++;
		}
		if(quoted)
			return -1;
		token.len = (int)(value->s + i - token.s);
		if(i < value->len)
			i++;
		semi = memchr(token.s, ';', token.len);
		if(semi != NULL)
			token.len = (int)(semi - token.s);
		trim(&token);
		/* RFC 5438 10: map each requested IMDN disposition to its flag.
		 * Tokens are case sensitive. OR the flags because several
		 * dispositions may be requested in the same header. */
		if(str_strcmp(&token, &positive_delivery) == 0)
			flags |= SMS_CPIM_POSITIVE_DELIVERY;
		else if(str_strcmp(&token, &negative_delivery) == 0)
			flags |= SMS_CPIM_NEGATIVE_DELIVERY;
		else if(str_strcmp(&token, &display) == 0)
			flags |= SMS_CPIM_DISPLAY;
		else if(str_strcmp(&token, &processing) == 0)
			flags |= SMS_CPIM_PROCESSING;
	}
	return flags;
}

/* Called for each header by sms_cpim_walk(): content 0 for a message
 * header with the URI of its namespace (NULL when the prefix is not
 * declared) and its name without the prefix (RFC 3862 3.4), content 1 for
 * a header of the content, its value unfolded in place but with the line
 * ends of folding kept. NS headers come too. Returns 0 to go on, 1 to stop
 * the walk, -1 for a value that is refused. */
typedef int (*sms_cpim_walk_f)(
		void *ctx, int content, str *ns, str *local, str *value);

/* Called by sms_cpim_walk() for each NS header with a prefix */
typedef void (*sms_cpim_ns_f)(void *ctx, str *prefix, str *uri);

/* Walks through a Message/CPIM document (RFC 3862 2): the message headers
 * up to the empty line, the headers of the content up to the next one, the
 * content left in *body. prefix and uri hold the namespace declarations,
 * room for maxns. Returns 0, 1 when f stopped the walk, or -1 when in is no
 * well-formed Message/CPIM. */
static int sms_cpim_walk_ns(str *in, sms_cpim_walk_f f, sms_cpim_ns_f nsf,
		void *ctx, str *body, str *prefix, str *uri, int maxns)
{
	str line, next, name, value, ns, local;
	str cpim_ns = str_init(SMS_CPIM_NS_CORE);
	str core = cpim_ns;
	str none = STR_NULL;
	static str ns_header = str_init("NS"),
			   type_header = str_init("Content-Type");
	int pos = 0, npos, count = 0, headers = 0, ctype = 0, i, r;
	char *dot;

	if(in == NULL || in->s == NULL || in->len <= 0) {
		LM_DBG("empty or invalid CPIM input\n");
		return -1;
	}

	/* Message headers, up to the empty line (RFC 3862 2.2) */
	while(1) {
		if(!sms_cpim_line(in, &pos, &line)) {
			LM_DBG("CPIM header block has no terminating empty line\n");
			return -1;
		}
		if(line.len == 0)
			break;
		if(sms_cpim_header(&line, &name, &value) < 0) {
			LM_DBG("malformed CPIM header at offset %d\n", pos);
			return -1;
		}
		headers++;
		/* The namespace of the header name (RFC 3862 3.4): that of its
		 * prefix, declared by an NS header before, else the default one */
		ns = core;
		local = name;
		dot = memchr(name.s, '.', name.len);
		if(dot != NULL) {
			str wanted_prefix = {name.s, (int)(dot - name.s)};
			local.s = dot + 1;
			local.len = name.len - (int)(dot + 1 - name.s);
			ns.s = NULL;
			ns.len = 0;
			for(i = count - 1; i >= 0; i--) {
				if(str_strcmp(&prefix[i], &wanted_prefix) == 0) {
					ns = uri[i];
					break;
				}
			}
		}
		if(ns.s != NULL && str_strcmp(&ns, &cpim_ns) == 0
				&& str_strcmp(&local, &ns_header) == 0) {
			/* "NS: [ prefix ] <URI>"; without a prefix the default
			 * namespace of the headers that follow */
			str u, p = value;
			sms_cpim_uri(&value, &u);
			if(u.s == NULL || u.len == 0) {
				LM_DBG("CPIM namespace declaration has no URI\n");
				return -1;
			}
			p.len = (int)(u.s - 1 - value.s);
			trim(&p);
			if(p.len == 0) {
				core = u;
			} else {
				for(i = 0; i < count; i++) {
					if(str_strcmp(&prefix[i], &p) == 0)
						break;
				}
				if(i == maxns) {
					LM_ERR("CPIM namespace declarations beyond %d\n", maxns);
					return -1;
				}
				prefix[i] = p;
				uri[i] = u;
				if(i == count)
					count++;
				if(nsf)
					nsf(ctx, &prefix[i], &uri[i]);
			}
		}
		if(f) {
			r = f(ctx, 0, &ns, &local, &value);
			if(r != 0)
				return (r < 0) ? -1 : 1;
		}
	}
	if(headers == 0) {
		LM_DBG("CPIM message header block is empty\n");
		return -1;
	}

	/* RFC 3862 2.4 uses standard MIME for this block, unlike the
	 * single-line CPIM message headers: a value continues on the lines
	 * that start with a space or a tab. */
	while(1) {
		if(!sms_cpim_line(in, &pos, &line)) {
			LM_DBG("CPIM content headers have no terminating empty line\n");
			return -1;
		}
		if(line.len == 0)
			break;
		if(line.s[0] == ' ' || line.s[0] == '\t') {
			/* the continuations of a header are taken with it below */
			LM_DBG("CPIM MIME continuation has no preceding header\n");
			return -1;
		}
		if(sms_cpim_header(&line, &name, &value) < 0) {
			LM_DBG("malformed CPIM content header at offset %d\n", pos);
			return -1;
		}
		npos = pos;
		while(sms_cpim_line(in, &npos, &next) && next.len > 0
				&& (next.s[0] == ' ' || next.s[0] == '\t')) {
			if(memchr(next.s, '\0', next.len) != NULL) {
				LM_DBG("NUL in CPIM MIME continuation\n");
				return -1;
			}
			value.len = (int)(next.s + next.len - value.s);
			pos = npos;
		}
		trim(&value);
		/* MIME field names, unlike CPIM field names, ignore case.
		 * RFC 3862 2.4 requires Content-Type, with a value. */
		if(str_strcasecmp(&name, &type_header) == 0) {
			if(value.len == 0) {
				LM_DBG("CPIM content has an empty Content-Type\n");
				return -1;
			}
			ctype = 1;
		}
		if(f) {
			r = f(ctx, 1, &none, &name, &value);
			if(r != 0)
				return (r < 0) ? -1 : 1;
		}
	}
	if(!ctype) {
		LM_DBG("CPIM content has no Content-Type\n");
		return -1;
	}
	if(body) {
		body->s = in->s + pos;
		body->len = in->len - pos;
	}
	return 0;
}

/* sms_cpim_walk_ns() with room for every namespace declaration: RFC 3862
 * 3.4 does not limit their number, and each is one line of the message
 * header block, so there are no more than it has lines */
static int sms_cpim_walk(
		str *in, sms_cpim_walk_f f, sms_cpim_ns_f nsf, void *ctx, str *body)
{
	str line, *ns;
	int pos = 0, lines = 0, r;

	if(in == NULL || in->s == NULL || in->len <= 0)
		return sms_cpim_walk_ns(in, f, nsf, ctx, body, NULL, NULL, 0);
	while(sms_cpim_line(in, &pos, &line) && line.len > 0)
		lines++;
	if(lines == 0)
		return sms_cpim_walk_ns(in, f, nsf, ctx, body, NULL, NULL, 0);
	ns = (str *)pkg_malloc(2 * lines * sizeof(str));
	if(ns == NULL) {
		PKG_MEM_ERROR;
		return -1;
	}
	r = sms_cpim_walk_ns(in, f, nsf, ctx, body, ns, ns + lines, lines);
	pkg_free(ns);
	return r;
}

static int sms_cpim_parse_header(
		void *ctx, int content, str *ns, str *local, str *value)
{
	sms_cpim_t *c = (sms_cpim_t *)ctx;
	static str cpim_ns = str_init(SMS_CPIM_NS_CORE),
			   imdn_ns = str_init(SMS_CPIM_NS_IMDN),
			   from_header = str_init("From"), to_header = str_init("To"),
			   date_header = str_init("DateTime"),
			   id_header = str_init("Message-ID"),
			   notify_header = str_init("Disposition-Notification"),
			   type_header = str_init("Content-Type"),
			   disposition_header = str_init("Content-Disposition"),
			   encoding_header = str_init("Content-Transfer-Encoding");
	str *field = NULL;

	if(content) {
		if(str_strcasecmp(local, &type_header) == 0)
			field = &c->content_type;
		else if(str_strcasecmp(local, &disposition_header) == 0)
			field = &c->content_disposition;
		else if(str_strcasecmp(local, &encoding_header) == 0)
			field = &c->encoding;
		if(field != NULL) {
			if(field->s != NULL) {
				LM_DBG("duplicate CPIM MIME field [%.*s]\n", local->len,
						local->s);
				return -1;
			}
			*field = *value;
		}
		return 0;
	}
	if(ns->s == NULL)
		return 0;
	if(str_strcmp(ns, &cpim_ns) == 0) {
		if(str_strcmp(local, &from_header) == 0) {
			if(c->from.s == NULL)
				sms_cpim_uri(value, &c->from);
		} else if(str_strcmp(local, &to_header) == 0) {
			if(c->to.s == NULL)
				sms_cpim_uri(value, &c->to);
		} else if(str_strcmp(local, &date_header) == 0) {
			c->datetime = *value;
		}
	} else if(str_strcmp(ns, &imdn_ns) == 0) {
		if(str_strcmp(local, &id_header) == 0) {
			if(value->len == 0) {
				LM_DBG("empty CPIM IMDN Message-ID\n");
				return -1;
			}
			c->message_id = *value;
		} else if(str_strcmp(local, &notify_header) == 0) {
			c->disposition = *value;
			c->notify = sms_cpim_notify(value);
			if(c->notify < 0) {
				LM_DBG("invalid quoting in CPIM Disposition-Notification\n");
				return -1;
			}
		}
	}
	return 0;
}

int sms_cpim_parse(str *in, sms_cpim_t *c)
{
	if(c == NULL)
		return -1;
	memset(c, 0, sizeof(sms_cpim_t));
	if(sms_cpim_walk(in, sms_cpim_parse_header, NULL, c, &c->body) != 0) {
		memset(c, 0, sizeof(sms_cpim_t));
		return -1;
	}
	return 0;
}

/* The search of $cpim(h=...) and $cpim(ch=...) */
typedef struct sms_cpim_find
{
	sms_cpim_hname_t *want;
	str ns; /* the namespace URI of want->prefix, once known */
	str value;
	int found;
} sms_cpim_find_t;

static void sms_cpim_find_ns(void *ctx, str *prefix, str *uri)
{
	sms_cpim_find_t *f = (sms_cpim_find_t *)ctx;
	static str imdn_prefix = str_init("imdn");

	/* the prefix of the name asked for, as the document declares it; the
	 * prefix "imdn" is always the namespace of RFC 5438 */
	if(str_strcmp(&f->want->prefix, prefix) == 0
			&& str_strcmp(&f->want->prefix, &imdn_prefix) != 0)
		f->ns = *uri;
}

static int sms_cpim_find_header(
		void *ctx, int content, str *ns, str *local, str *value)
{
	sms_cpim_find_t *f = (sms_cpim_find_t *)ctx;
	static str cpim_ns = str_init(SMS_CPIM_NS_CORE);

	if(content != f->want->content)
		return 0;
	if(content) {
		/* MIME field names ignore case (RFC 2045 5.1) */
		if(str_strcasecmp(local, &f->want->local) != 0)
			return 0;
	} else {
		/* CPIM header names are case sensitive (RFC 3862 3.1) */
		if(str_strcmp(local, &f->want->local) != 0 || ns->s == NULL)
			return 0;
		if(f->want->prefix.len == 0) {
			if(str_strcmp(ns, &cpim_ns) != 0)
				return 0;
		} else if(f->ns.s == NULL || str_strcmp(ns, &f->ns) != 0) {
			return 0;
		}
	}
	f->value = *value;
	f->found = 1;
	return 1;
}

/* The value of the first header named as h: a message header by its
 * namespace (RFC 3862 3.4), the prefix "imdn" standing for the namespace
 * of RFC 5438, any other prefix as the document declares it; a header of
 * the content by its name. Returns 0 or -1. */
static int sms_cpim_get_header(str *in, sms_cpim_hname_t *h, str *value)
{
	sms_cpim_find_t f;
	static str imdn_prefix = str_init("imdn");

	memset(&f, 0, sizeof(f));
	f.want = h;
	if(str_strcmp(&h->prefix, &imdn_prefix) == 0) {
		f.ns.s = SMS_CPIM_NS_IMDN;
		f.ns.len = sizeof(SMS_CPIM_NS_IMDN) - 1;
	}
	if(sms_cpim_walk(in, sms_cpim_find_header, sms_cpim_find_ns, &f, NULL) < 0
			|| !f.found)
		return -1;
	*value = f.value;
	return 0;
}

int sms_cpim_xml_escape(str *in, char *out, int size)
{
	int i, n = 0;
	const char *rep;

	if(in == NULL || in->s == NULL || in->len < 0 || out == NULL || size <= 0)
		return -1;
	for(i = 0; i < in->len; i++) {
		switch(in->s[i]) {
			case '&':
				rep = "&amp;";
				break;
			case '<':
				rep = "&lt;";
				break;
			case '>':
				rep = "&gt;";
				break;
			default:
				rep = NULL;
		}
		if(rep) {
			int l = strlen(rep);
			if(l > size - n)
				return -1;
			memcpy(out + n, rep, l);
			n += l;
		} else {
			if(n == size)
				return -1;
			out[n++] = in->s[i];
		}
	}
	return n;
}

int pv_parse_cpim_name(pv_spec_p sp, str *in)
{
	static const struct
	{
		str name;
		int id;
	} names[] = {{str_init("from"), SMS_CPIM_FROM},
			{str_init("to"), SMS_CPIM_TO},
			{str_init("datetime"), SMS_CPIM_DATETIME},
			{str_init("message_id"), SMS_CPIM_MESSAGE_ID},
			{str_init("message_id_xml"), SMS_CPIM_MESSAGE_ID_XML},
			{str_init("disposition"), SMS_CPIM_DISPOSITION},
			{str_init("notify"), SMS_CPIM_NOTIFY},
			{str_init("content_type"), SMS_CPIM_CONTENT_TYPE},
			{str_init("content_disposition"), SMS_CPIM_CONTENT_DISPOSITION},
			{str_init("encoding"), SMS_CPIM_ENCODING},
			{str_init("body"), SMS_CPIM_BODY}, {STR_NULL, 0}};
	int i;

	if(sp == NULL || in == NULL || in->s == NULL || in->len <= 0)
		return -1;
	if((in->len > 2 && strncmp(in->s, "h=", 2) == 0)
			|| (in->len > 3 && strncmp(in->s, "ch=", 3) == 0)) {
		/* $cpim(h=[prefix.]Name), $cpim(ch=Name) */
		sms_cpim_hname_t *h;
		int skip = (in->s[0] == 'h') ? 2 : 3;
		char *dot;

		h = (sms_cpim_hname_t *)pkg_malloc(
				sizeof(sms_cpim_hname_t) + in->len - skip);
		if(h == NULL) {
			PKG_MEM_ERROR;
			return -1;
		}
		memset(h, 0, sizeof(sms_cpim_hname_t));
		h->content = (skip == 3);
		h->local.s = (char *)(h + 1);
		memcpy(h->local.s, in->s + skip, in->len - skip);
		h->local.len = in->len - skip;
		dot = h->content ? NULL : memchr(h->local.s, '.', h->local.len);
		if(dot != NULL) {
			h->prefix.s = h->local.s;
			h->prefix.len = (int)(dot - h->local.s);
			h->local.len -= h->prefix.len + 1;
			h->local.s = dot + 1;
		}
		if(h->local.len <= 0 || (dot != NULL && h->prefix.len <= 0)) {
			LM_ERR("bad $cpim header name %.*s\n", in->len, in->s);
			pkg_free(h);
			return -1;
		}
		sp->pvp.pvn.type = PV_NAME_OTHER;
		sp->pvp.pvn.u.dname = (void *)h;
		return 0;
	}
	for(i = 0; names[i].name.s; i++) {
		if(str_strcmp(in, &names[i].name) == 0) {
			sp->pvp.pvn.type = PV_NAME_INTSTR;
			sp->pvp.pvn.u.isname.type = 0;
			sp->pvp.pvn.u.isname.name.n = names[i].id;
			return 0;
		}
	}
	LM_ERR("unknown $cpim name %.*s\n", in->len, in->s);
	return -1;
}

/* The text given to cpim_parse(), for the message it was given for */
static char *_sms_cpim_buf = NULL;
static int _sms_cpim_buf_size = 0;
static str _sms_cpim_src = STR_NULL;
static unsigned int _sms_cpim_src_id = 0;
static int _sms_cpim_src_pid = -1;

/* The Message/CPIM $cpim reads: the text given to cpim_parse() while the
 * same message is processed, else the message/cpim body of the SIP
 * message. Returns 0 or -1. */
static int sms_cpim_source(struct sip_msg *msg, str *in)
{
	if(_sms_cpim_src_pid >= 0 && msg->id == _sms_cpim_src_id
			&& msg->pid == _sms_cpim_src_pid) {
		if(_sms_cpim_src.s == NULL)
			return -1;
		*in = _sms_cpim_src;
		return 0;
	}
	if(parse_content_type_hdr(msg) <= 0
			|| get_content_type(msg) != MIMETYPE(MESSAGE, CPIM))
		return -1;
	/* The core bounds the body by Content-Length when present, or by
	 * the datagram boundary without it (RFC 3261 18.3). Stream framing
	 * is handled by the transport layer. */
	if(get_body_str(msg, in) < 0 || in->len <= 0) {
		LM_DBG("CPIM body is empty or unavailable\n");
		return -1;
	}
	return 0;
}

int sms_cpim_set_source(struct sip_msg *msg, str *text)
{
	sms_cpim_t c;

	_sms_cpim_src_id = msg->id;
	_sms_cpim_src_pid = msg->pid;
	_sms_cpim_src.s = NULL;
	_sms_cpim_src.len = 0;
	if(text == NULL || text->s == NULL || text->len <= 0)
		return -1;
	if(text->len > _sms_cpim_buf_size) {
		char *b = (char *)pkg_malloc(text->len);
		if(b == NULL) {
			PKG_MEM_ERROR;
			return -1;
		}
		if(_sms_cpim_buf)
			pkg_free(_sms_cpim_buf);
		_sms_cpim_buf = b;
		_sms_cpim_buf_size = text->len;
	}
	memcpy(_sms_cpim_buf, text->s, text->len);
	_sms_cpim_src.s = _sms_cpim_buf;
	_sms_cpim_src.len = text->len;
	if(sms_cpim_parse(&_sms_cpim_src, &c) < 0) {
		_sms_cpim_src.s = NULL;
		_sms_cpim_src.len = 0;
		return -1;
	}
	return 1;
}

/* A MIME value without the line ends of its folding, in the core's
 * rotating PV storage so other CPIM values stay intact */
static int sms_cpim_unfold(
		struct sip_msg *msg, pv_param_t *param, pv_value_t *res, str *val)
{
	str result;
	int n = 0, i;

	if(memchr(val->s, '\n', val->len) == NULL)
		return pv_get_strval(msg, param, res, val);
	result.s = pv_get_buffer();
	result.len = pv_get_buffer_size();
	for(i = 0; i < val->len; i++) {
		if(val->s[i] == '\r' || val->s[i] == '\n')
			continue;
		if(n >= result.len - 1) {
			LM_DBG("CPIM unfolded MIME field exceeds PV buffer size %d\n",
					result.len);
			return pv_get_null(msg, param, res);
		}
		result.s[n++] = val->s[i];
	}
	result.s[n] = '\0';
	result.len = n;
	return pv_get_strval(msg, param, res, &result);
}

/* $cpim(name): the Message/CPIM body of the SIP message, or the text given
 * to cpim_parse(). Null when it cannot be read as Message/CPIM or does not
 * have the header. */
int pv_get_cpim(struct sip_msg *msg, pv_param_t *param, pv_value_t *res)
{
	sms_cpim_t c;
	sms_cpim_hname_t *h;
	str body, result, *val = NULL;
	int n;

	if(msg == NULL || param == NULL)
		return -1;
	if(sms_cpim_source(msg, &body) < 0)
		return pv_get_null(msg, param, res);
	if(param->pvn.type == PV_NAME_OTHER) {
		/* $cpim(h=...), $cpim(ch=...) */
		h = (sms_cpim_hname_t *)param->pvn.u.dname;
		if(h == NULL || sms_cpim_get_header(&body, h, &result) < 0)
			return pv_get_null(msg, param, res);
		if(h->content)
			return sms_cpim_unfold(msg, param, res, &result);
		return pv_get_strval(msg, param, res, &result);
	}
	if(sms_cpim_parse(&body, &c) < 0)
		return pv_get_null(msg, param, res);

	switch(param->pvn.u.isname.name.n) {
		case SMS_CPIM_FROM:
			val = &c.from;
			break;
		case SMS_CPIM_TO:
			val = &c.to;
			break;
		case SMS_CPIM_DATETIME:
			val = &c.datetime;
			break;
		case SMS_CPIM_MESSAGE_ID:
			val = &c.message_id;
			break;
		case SMS_CPIM_MESSAGE_ID_XML:
			if(c.message_id.s == NULL)
				return pv_get_null(msg, param, res);
			result.s = pv_get_buffer();
			result.len = pv_get_buffer_size();
			n = sms_cpim_xml_escape(&c.message_id, result.s, result.len - 1);
			if(n < 0) {
				LM_DBG("CPIM escaped Message-ID exceeds PV buffer size %d\n",
						result.len);
				return pv_get_null(msg, param, res);
			}
			result.len = n;
			result.s[n] = '\0';
			return pv_get_strval(msg, param, res, &result);
		case SMS_CPIM_DISPOSITION:
			val = &c.disposition;
			break;
		case SMS_CPIM_NOTIFY:
			return pv_get_sintval(msg, param, res, c.notify);
		case SMS_CPIM_CONTENT_TYPE:
			val = &c.content_type;
			break;
		case SMS_CPIM_CONTENT_DISPOSITION:
			val = &c.content_disposition;
			break;
		case SMS_CPIM_ENCODING:
			val = &c.encoding;
			break;
		case SMS_CPIM_BODY:
			val = &c.body;
			break;
		default:
			return pv_get_null(msg, param, res);
	}
	if(val->s == NULL)
		return pv_get_null(msg, param, res);
	/* unfold only MIME values, never the encapsulated body */
	if(param->pvn.u.isname.name.n >= SMS_CPIM_CONTENT_TYPE
			&& param->pvn.u.isname.name.n <= SMS_CPIM_ENCODING)
		return sms_cpim_unfold(msg, param, res, val);
	return pv_get_strval(msg, param, res, val);
}

/* --- writing --- */

/* RFC 3339 UTC date and time of now, as RCS clients write DateTime */
static int sms_cpim_now(char *buf, int size)
{
	struct timeval tv;
	struct tm t;

	gettimeofday(&tv, NULL);
	gmtime_r(&tv.tv_sec, &t);
	return snprintf(buf, size, "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ",
			t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min,
			t.tm_sec, (int)(tv.tv_usec / 1000));
}

/* A header value must not end the header (RFC 3862 3.1) */
static int sms_cpim_has_eol(str *s)
{
	return s->len > 0
		   && (memchr(s->s, '\r', s->len) != NULL
				   || memchr(s->s, '\n', s->len) != NULL);
}

/* Check arithmetic before reserving space for caller-controlled text. */
static int sms_cpim_add_size(size_t *size, int len)
{
	if(len < 0 || (size_t)len > INT_MAX - *size)
		return -1;
	*size += (size_t)len;
	return 0;
}

#define SMS_CPIM_APPEND(dst, lit)          \
	do {                                   \
		memcpy(dst, lit, sizeof(lit) - 1); \
		dst += sizeof(lit) - 1;            \
	} while(0)
#define SMS_CPIM_APPEND_STR(dst, src)      \
	do {                                   \
		memcpy(dst, (src)->s, (src)->len); \
		dst += (src)->len;                 \
	} while(0)

/* A Message/CPIM document (RFC 3862 2) in out (pkg memory, the caller
 * frees it):
 *   NS: imdn <urn:ietf:params:imdn>      when there is a message ID
 *   From: <from>
 *   To: <to>                              the URIs in angle brackets unless
 *                                         given as name-addr (RFC 3862 4.1)
 *   DateTime: datetime, else now          (RFC 3862 3.3.4)
 *   imdn.Message-ID: id                   (RFC 5438 6.3)
 *   imdn.Disposition-Notification: disp   (RFC 5438 6.2, with an ID only)
 *
 *   Content-Type: ctype
 *   Content-Disposition: notification     for message/imdn+xml
 *                                         (RFC 5438 7.2.1.1)
 *   Content-Length: octets of body
 *
 *   body
 * imdn is "[id][;disposition[;datetime]]". Returns 0 or -1. */
int sms_cpim_build(
		str *from, str *to, str *imdn, str *ctype, str *body, str *out)
{
	char now[40];
	char clen[16];
	str id = {NULL, 0}, disp = {NULL, 0}, dt = {NULL, 0}, cl;
	int notification = 0, i, field = 0, start = 0;
	size_t size = 128;
	int from_naddr, to_naddr;
	char *p;

	out->s = NULL;
	out->len = 0;
	if(from == NULL || to == NULL || ctype == NULL || from->s == NULL
			|| to->s == NULL || ctype->s == NULL || from->len <= 0
			|| to->len <= 0 || ctype->len <= 0
			|| (body != NULL
					&& (body->len < 0 || (body->len > 0 && body->s == NULL)))
			|| (imdn != NULL
					&& (imdn->len < 0 || (imdn->len > 0 && imdn->s == NULL)))) {
		LM_ERR("cpim_build: From, To and Content-Type are needed\n");
		return -1;
	}
	/* "[id][;disposition[;datetime]]" */
	if(imdn != NULL && imdn->len > 0) {
		for(i = 0; i <= imdn->len; i++) {
			if(i < imdn->len && (imdn->s[i] != ';' || field == 2))
				continue;
			if(field == 0) {
				id.s = imdn->s + start;
				id.len = i - start;
				trim(&id);
			} else if(field == 1) {
				disp.s = imdn->s + start;
				disp.len = i - start;
				trim(&disp);
			} else {
				dt.s = imdn->s + start;
				dt.len = i - start;
				trim(&dt);
			}
			field++;
			start = i + 1;
		}
	}
	if(disp.len > 0 && id.len <= 0) {
		/* RFC 5438 6.3: a disposition request needs a Message-ID */
		LM_ERR("cpim_build: Disposition-Notification without Message-ID\n");
		return -1;
	}
	if(sms_cpim_has_eol(from) || sms_cpim_has_eol(to) || sms_cpim_has_eol(&id)
			|| sms_cpim_has_eol(&disp) || sms_cpim_has_eol(&dt)
			|| sms_cpim_has_eol(ctype)) {
		LM_ERR("cpim_build: a header value with a line end\n");
		return -1;
	}
	if(dt.len <= 0) {
		dt.s = now;
		dt.len = sms_cpim_now(now, sizeof(now));
	}
	/* the type and subtype, without parameters */
	if(ctype->len >= 16 && strncasecmp(ctype->s, "message/imdn+xml", 16) == 0
			&& (ctype->len == 16 || ctype->s[16] == ';' || ctype->s[16] == ' '
					|| ctype->s[16] == '\t'))
		notification = 1;
	cl.s = clen;
	cl.len = snprintf(clen, sizeof(clen), "%d", body ? body->len : 0);
	from_naddr = (memchr(from->s, '<', from->len) != NULL);
	to_naddr = (memchr(to->s, '<', to->len) != NULL);

	if(sms_cpim_add_size(&size, from->len) < 0
			|| sms_cpim_add_size(&size, to->len) < 0
			|| sms_cpim_add_size(&size, dt.len) < 0
			|| sms_cpim_add_size(&size, ctype->len) < 0
			|| sms_cpim_add_size(&size, cl.len) < 0
			|| sms_cpim_add_size(&size, body ? body->len : 0) < 0
			|| (id.len > 0
					&& (sms_cpim_add_size(&size, id.len) < 0
							|| sms_cpim_add_size(&size, disp.len) < 0
							|| sms_cpim_add_size(&size, 128) < 0))) {
		LM_ERR("cpim_build: message exceeds the supported size\n");
		return -1;
	}
	p = out->s = (char *)pkg_malloc(size);
	if(out->s == NULL) {
		PKG_MEM_ERROR;
		return -1;
	}
	if(id.len > 0)
		SMS_CPIM_APPEND(p, "NS: imdn <" SMS_CPIM_NS_IMDN ">\r\n");
	SMS_CPIM_APPEND(p, "From: ");
	if(!from_naddr)
		*p++ = '<';
	SMS_CPIM_APPEND_STR(p, from);
	if(!from_naddr)
		*p++ = '>';
	SMS_CPIM_APPEND(p, "\r\nTo: ");
	if(!to_naddr)
		*p++ = '<';
	SMS_CPIM_APPEND_STR(p, to);
	if(!to_naddr)
		*p++ = '>';
	SMS_CPIM_APPEND(p, "\r\nDateTime: ");
	SMS_CPIM_APPEND_STR(p, &dt);
	SMS_CPIM_APPEND(p, "\r\n");
	if(id.len > 0) {
		SMS_CPIM_APPEND(p, "imdn.Message-ID: ");
		SMS_CPIM_APPEND_STR(p, &id);
		SMS_CPIM_APPEND(p, "\r\n");
		if(disp.len > 0) {
			SMS_CPIM_APPEND(p, "imdn.Disposition-Notification: ");
			SMS_CPIM_APPEND_STR(p, &disp);
			SMS_CPIM_APPEND(p, "\r\n");
		}
	}
	SMS_CPIM_APPEND(p, "\r\nContent-Type: ");
	SMS_CPIM_APPEND_STR(p, ctype);
	SMS_CPIM_APPEND(p, "\r\n");
	if(notification)
		SMS_CPIM_APPEND(p, "Content-Disposition: notification\r\n");
	SMS_CPIM_APPEND(p, "Content-Length: ");
	SMS_CPIM_APPEND_STR(p, &cl);
	SMS_CPIM_APPEND(p, "\r\n\r\n");
	if(body && body->len > 0)
		SMS_CPIM_APPEND_STR(p, body);
	out->len = (int)(p - out->s);
	return 0;
}

/* An IMDN document (RFC 5438 7.2.1.1) in out (pkg memory, the caller frees
 * it) for the message with the ID id and the original message DateTime.
 * status is "delivered", "failed", "displayed", "processed",
 * "stored", or "<kind>:<status>" with kind delivery, display or processing
 * (e.g. "display:forbidden"). Returns 0 or -1. */
int sms_imdn_build(str *id, str *datetime, str *status, str *out)
{
	static const struct
	{
		const char *status;
		const char *kind;
	} plain[] = {{"delivered", "delivery"}, {"failed", "delivery"},
			{"displayed", "display"}, {"processed", "processing"},
			{"stored", "processing"}, {NULL, NULL}};
	static const char *kinds[] = {"delivery", "display", "processing", NULL};
	str kind = {NULL, 0}, st = {NULL, 0}, dt;
	char *colon, *p;
	int i, n;
	size_t size = 256;

	out->s = NULL;
	out->len = 0;
	if(id == NULL || id->s == NULL || id->len <= 0 || status == NULL
			|| status->s == NULL || status->len <= 0 || datetime == NULL
			|| datetime->s == NULL || datetime->len <= 0) {
		LM_ERR("imdn_build: original message ID, DateTime and status are "
			   "needed\n");
		return -1;
	}
	colon = memchr(status->s, ':', status->len);
	if(colon) {
		kind.s = status->s;
		kind.len = (int)(colon - status->s);
		st.s = colon + 1;
		st.len = status->len - kind.len - 1;
		for(i = 0; kinds[i]; i++)
			if(kind.len == (int)strlen(kinds[i])
					&& memcmp(kind.s, kinds[i], kind.len) == 0)
				break;
		if(kinds[i] == NULL)
			kind.len = 0;
	} else {
		st = *status;
		for(i = 0; plain[i].status; i++) {
			if(st.len == (int)strlen(plain[i].status)
					&& memcmp(st.s, plain[i].status, st.len) == 0) {
				kind.s = (char *)plain[i].kind;
				kind.len = strlen(plain[i].kind);
				break;
			}
		}
	}
	if(kind.len <= 0 || st.len <= 0) {
		LM_ERR("imdn_build: unknown status %.*s\n", status->len, status->s);
		return -1;
	}
	for(i = 0; i < st.len; i++) {
		if(!((st.s[i] >= 'a' && st.s[i] <= 'z') || st.s[i] == '-')) {
			LM_ERR("imdn_build: bad status %.*s\n", status->len, status->s);
			return -1;
		}
	}
	/* RFC 5438 11.1.7: each notification kind has its own statuses. */
	if(!((kind.len == 8 && memcmp(kind.s, "delivery", 8) == 0
				 && ((st.len == 9 && memcmp(st.s, "delivered", 9) == 0)
						 || (st.len == 6 && memcmp(st.s, "failed", 6) == 0)))
			   || (kind.len == 7 && memcmp(kind.s, "display", 7) == 0
					   && st.len == 9 && memcmp(st.s, "displayed", 9) == 0)
			   || (kind.len == 10 && memcmp(kind.s, "processing", 10) == 0
					   && ((st.len == 9 && memcmp(st.s, "processed", 9) == 0)
							   || (st.len == 6
									   && memcmp(st.s, "stored", 6) == 0)))
			   || (st.len == 9 && memcmp(st.s, "forbidden", 9) == 0)
			   || (st.len == 5 && memcmp(st.s, "error", 5) == 0))) {
		LM_ERR("imdn_build: status is invalid for notification type\n");
		return -1;
	}
	/* RFC 5438 11.1.2: the IMDN carries the DateTime of the original IM. */
	dt = *datetime;
	if(id->len > (INT_MAX - 256) / 5 || dt.len < 0
			|| dt.len > (INT_MAX - 256 - 5 * id->len) / 5) {
		LM_ERR("imdn_build: message exceeds the supported size\n");
		return -1;
	}
	size += 5 * (size_t)id->len + 5 * (size_t)dt.len;
	if(sms_cpim_add_size(&size, kind.len) < 0
			|| sms_cpim_add_size(&size, kind.len) < 0
			|| sms_cpim_add_size(&size, st.len) < 0) {
		LM_ERR("imdn_build: message exceeds the supported size\n");
		return -1;
	}
	p = out->s = (char *)pkg_malloc(size);
	if(out->s == NULL) {
		PKG_MEM_ERROR;
		return -1;
	}
	SMS_CPIM_APPEND(p, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
					   "<imdn xmlns=\"urn:ietf:params:xml:ns:imdn\">\n"
					   "<message-id>");
	n = sms_cpim_xml_escape(id, p, size - (int)(p - out->s));
	if(n < 0)
		goto error;
	p += n;
	SMS_CPIM_APPEND(p, "</message-id>\n<datetime>");
	n = sms_cpim_xml_escape(&dt, p, size - (int)(p - out->s));
	if(n < 0)
		goto error;
	p += n;
	SMS_CPIM_APPEND(p, "</datetime>\n<");
	SMS_CPIM_APPEND_STR(p, &kind);
	SMS_CPIM_APPEND(p, "-notification><status><");
	SMS_CPIM_APPEND_STR(p, &st);
	SMS_CPIM_APPEND(p, "/></status></");
	SMS_CPIM_APPEND_STR(p, &kind);
	SMS_CPIM_APPEND(p, "-notification>\n</imdn>\n");
	out->len = (int)(p - out->s);
	return 0;

error:
	pkg_free(out->s);
	out->s = NULL;
	return -1;
}

/* --- script functions --- */

static int sms_cpim_set_pv(struct sip_msg *msg, pv_spec_t *dst, str *v)
{
	pv_value_t val;

	memset(&val, 0, sizeof(val));
	val.flags = PV_VAL_STR;
	val.rs = *v;
	if(dst->setf(msg, &dst->pvp, (int)EQ_T, &val) < 0) {
		LM_ERR("cannot set the variable\n");
		return -1;
	}
	return 1;
}

/* KEMI supplies the destination as a PV name; use the core PV cache and
 * the same writable destination check as the native configuration fixup. */
static pv_spec_t *sms_cpim_kemi_dst(str *name)
{
	pv_spec_t *dst;

	if(name == NULL || name->s == NULL || name->len <= 0) {
		LM_ERR("destination variable name is empty\n");
		return NULL;
	}
	dst = pv_cache_get(name);
	if(dst == NULL || dst->setf == NULL) {
		LM_ERR("destination must be a writable variable [%.*s]\n", name->len,
				name->s);
		return NULL;
	}
	return dst;
}

int ki_cpim_parse(struct sip_msg *msg, str *text)
{
	return sms_cpim_set_source(msg, text);
}

int ki_cpim_build(struct sip_msg *msg, str *name, str *from, str *to, str *imdn,
		str *ctype, str *body)
{
	pv_spec_t *dst;
	str out;
	int ret;

	dst = sms_cpim_kemi_dst(name);
	if(dst == NULL || sms_cpim_build(from, to, imdn, ctype, body, &out) < 0)
		return -1;
	ret = sms_cpim_set_pv(msg, dst, &out);
	pkg_free(out.s);
	return ret;
}

int ki_imdn_build(
		struct sip_msg *msg, str *name, str *id, str *datetime, str *status)
{
	pv_spec_t *dst;
	str out;
	int ret;

	dst = sms_cpim_kemi_dst(name);
	if(dst == NULL || sms_imdn_build(id, datetime, status, &out) < 0)
		return -1;
	ret = sms_cpim_set_pv(msg, dst, &out);
	pkg_free(out.s);
	return ret;
}

int w_cpim_parse(struct sip_msg *msg, char *text, char *p2)
{
	str t;

	if(fixup_get_svalue(msg, (gparam_t *)text, &t) < 0) {
		LM_ERR("cannot get the text\n");
		return -1;
	}
	return sms_cpim_set_source(msg, &t);
}

int w_cpim_build(struct sip_msg *msg, char *dst, char *from, char *to,
		char *imdn, char *ctype, char *body)
{
	str f, t, i, c, b, out;
	int ret;

	if(fixup_get_svalue(msg, (gparam_t *)from, &f) < 0
			|| fixup_get_svalue(msg, (gparam_t *)to, &t) < 0
			|| fixup_get_svalue(msg, (gparam_t *)imdn, &i) < 0
			|| fixup_get_svalue(msg, (gparam_t *)ctype, &c) < 0
			|| fixup_get_svalue(msg, (gparam_t *)body, &b) < 0) {
		LM_ERR("cannot get the parameters\n");
		return -1;
	}
	if(sms_cpim_build(&f, &t, &i, &c, &b, &out) < 0)
		return -1;
	ret = sms_cpim_set_pv(msg, (pv_spec_t *)dst, &out);
	pkg_free(out.s);
	return ret;
}

int w_imdn_build(
		struct sip_msg *msg, char *dst, char *id, char *datetime, char *status)
{
	str i, d, s, out;
	int ret;

	if(fixup_get_svalue(msg, (gparam_t *)id, &i) < 0
			|| fixup_get_svalue(msg, (gparam_t *)datetime, &d) < 0
			|| fixup_get_svalue(msg, (gparam_t *)status, &s) < 0) {
		LM_ERR("cannot get the parameters\n");
		return -1;
	}
	if(sms_imdn_build(&i, &d, &s, &out) < 0)
		return -1;
	ret = sms_cpim_set_pv(msg, (pv_spec_t *)dst, &out);
	pkg_free(out.s);
	return ret;
}

/* The first parameter is the variable written, the others are strings with
 * variables */
int fixup_cpim_build(void **param, int param_no)
{
	if(param_no == 1) {
		if(fixup_pvar_null(param, 1) < 0)
			return -1;
		if(((pv_spec_t *)(*param))->setf == NULL) {
			LM_ERR("the first parameter must be a writable variable\n");
			return -1;
		}
		return 0;
	}
	return fixup_spve_null(param, 1);
}

int fixup_free_cpim_build(void **param, int param_no)
{
	if(param_no == 1)
		return fixup_free_pvar_null(param, 1);
	return fixup_free_spve_null(param, 1);
}
