/*
 * $Id$
 *
 * Lookup contacts in usrloc
 *
 * Copyright (C) 2001-2003 FhG Fokus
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
 * History:
 * ---------
 * 2003-03-12 added support for zombie state (nils)
 */
/*!
 * \file
 * \brief SIP registrar module - lookup contacts in usrloc
 * \ingroup registrar
 */


#include <string.h>
#include "../../core/ut.h"
#include "../../core/dset.h"
#include "../../core/str.h"
#include "../../core/config.h"
#include "../../core/action.h"
#include "../../core/parser/parse_rr.h"
#include "../../core/parser/parse_param.h"
#include "../../core/trim.h"
#include "../ims_usrloc_scscf/usrloc.h"
#include "../../lib/ims/ims_getters.h"
#include "common.h"
#include "regtime.h"
#include "ims_registrar_scscf_mod.h"
#include "lookup.h"
#include "config.h"
#include "save.h"
#include "pvt_message.h"
#include "gruu.h"

#define allowed_method(_msg, _c) \
	(!method_filtering || ((_msg)->REQ_METHOD) & ((_c)->methods))

/*! \brief the binding a GRUU in the Request-URI targets */
typedef struct gruu_target
{
	int type;		  /*!< GRUU_NONE, GRUU_PUBLIC or GRUU_TEMPORARY */
	str instance;	  /*!< the instance ID of a public GRUU */
	gruu_temp_t temp; /*!< the decoded temporary GRUU */
} gruu_target_t;

/*! \brief
 * Find out if the parsed Request-URI is a GRUU (RFC 5627) and which public
 * identity it belongs to.
 * \return 0 on success, -1 if the Request-URI is a temporary GRUU that is
 * not valid
 */
static int gruu_target_init(struct sip_msg *_m, gruu_target_t *gt)
{
	memset(gt, 0, sizeof(*gt));
	if(!reg_gruu_enabled)
		return 0;

	gt->type = gruu_uri_type(&_m->parsed_uri);
	switch(gt->type) {
		case GRUU_PUBLIC:
			gt->instance = _m->parsed_uri.gr_val;
			LM_DBG("public GRUU for instance [%.*s]\n", gt->instance.len,
					gt->instance.s);
			break;
		case GRUU_TEMPORARY:
			if(gruu_temp_decode(&_m->parsed_uri.user, &gt->temp) < 0) {
				LM_DBG("[%.*s] is not a valid temporary GRUU\n",
						_m->parsed_uri.user.len, _m->parsed_uri.user.s);
				return -1;
			}
			LM_DBG("temporary GRUU of [%.*s]\n", gt->temp.impu.len,
					gt->temp.impu.s);
			break;
	}
	return 0;
}

/*! \brief 1 if contact c is a binding the GRUU target allows */
static int gruu_target_match(gruu_target_t *gt, ucontact_t *c)
{
	str instance;

	switch(gt->type) {
		case GRUU_PUBLIC:
			return gruu_public_match(&gt->instance, c);
		case GRUU_TEMPORARY:
			if(gruu_contact_instance(c, &instance) < 0)
				return 0;
			return gruu_temp_match(&gt->temp, &instance, c);
	}
	return 1;
}

/*! \brief
 * Lookup contact in the database and rewrite Request-URI
 * \return:  1 : found
 *          -1 : not found
 *          -2 : found but method not allowed
 *          -3 : error
 *          -4 : malformed caller preferences (respond with 400)
 */
/*
 * Caller preferences (RFC 3841): the Accept-Contact and Reject-Contact
 * header fields of a terminating request select among the contacts the
 * user registered with their feature tags (RFC 3840). An IMS request names
 * its communication service so (TS 24.229: an Accept-Contact with the ICSI
 * or IARI in g.3gpp.icsi-ref, g.3gpp.iari-ref), and a contact that did not
 * register the service, such as the voice and SMS stack of a device with a
 * separate RCS client, must not get a request that requires it.
 * With caller_preferences: the removal of contacts (RFC 3841 7.2.3 and
 * 7.2.4: a Reject-Contact predicate that matches explicitly, an
 * Accept-Contact predicate with "require" that does not match, or not
 * explicitly with "explicit"), and the implicit preferences of a request
 * without Accept-Contact and Reject-Contact (RFC 3841 7.2.2: the method,
 * and the event package of a SUBSCRIBE). With caller_preferences_rank:
 * the ordering of the contacts left by q value and Qa (RFC 3841 7.2.4).
 * Not implemented: contacts with numeric ranges (only a single declared
 * numeric contact value is compared).
 */
typedef struct cp_predicate
{
	param_t *params; /* its parameters: features, require, explicit */
	int require;
	int explicit;
	struct cp_predicate *next;
} cp_predicate_t;

typedef struct cp_prefs
{
	cp_predicate_t *accept;
	cp_predicate_t *reject;
	int count;	  /* explicit predicates, for caller_preferences_max */
	int implicit; /* the implicit preferences of RFC 3841 7.2.2 */
	char *ibuf;	  /* the text of the implicit predicate */
} cp_prefs_t;

/**
 * the predicates of one Accept-Contact or Reject-Contact header field:
 * comma separated values, each "*" and its parameters (RFC 3841 9.2)
 */
static int cp_parse_hf(str *body, cp_predicate_t **preds, int *count)
{
	param_hooks_t hooks;
	param_t *list;
	param_t *p;
	cp_predicate_t *pred;
	cp_predicate_t **tail;
	str s;
	str v;
	char *c;
	char *end;
	int quoted;

	c = body->s;
	end = body->s + body->len;
	tail = preds;
	while(*tail)
		tail = &(*tail)->next;
	while(c < end) {
		/* one value, up to a comma outside quotes */
		v.s = c;
		quoted = 0;
		while(c < end && (quoted || *c != ',')) {
			if(*c == '\\' && quoted && c + 1 < end) {
				c += 2;
				continue;
			}
			if(*c == '"')
				quoted = !quoted;
			c++;
		}
		v.len = c - v.s;
		if(c < end) {
			c++;
			if(c == end) {
				LM_WARN("empty caller preference after comma\n");
				return -1;
			}
		}
		trim(&v);
		if(quoted || v.len < 1 || v.s[0] != '*') {
			LM_WARN("invalid caller preference predicate\n");
			return -1;
		}
		s.s = v.s + 1;
		s.len = v.len - 1;
		trim_leading(&s);
		if(s.len > 0 && s.s[0] == ';') {
			s.s++;
			s.len--;
			if(s.len == 0) {
				LM_WARN("empty caller preference parameter\n");
				return -1;
			}
		} else if(s.len > 0) {
			LM_WARN("invalid caller preference parameters\n");
			return -1;
		}
		/* RFC 3841 11: stop at too many preference rules, before parsing
		 * and keeping more of them */
		if(caller_preferences_max > 0 && *count >= caller_preferences_max) {
			LM_WARN("more than %d caller preference predicates\n",
					caller_preferences_max);
			return -1;
		}
		list = NULL;
		if(s.len > 0 && parse_params(&s, CLASS_ANY, &hooks, &list) < 0) {
			LM_WARN("invalid caller preference parameters\n");
			free_params(list);
			return -1;
		}
		pred = pkg_malloc(sizeof(*pred));
		if(pred == NULL) {
			LM_ERR("failed to allocate caller preference predicate\n");
			free_params(list);
			return -2;
		}
		memset(pred, 0, sizeof(*pred));
		pred->params = list;
		for(p = list; p; p = p->next) {
			if(p->name.len == 7 && strncasecmp(p->name.s, "require", 7) == 0)
				pred->require = 1;
			else if(p->name.len == 8
					&& strncasecmp(p->name.s, "explicit", 8) == 0)
				pred->explicit = 1;
		}
		*tail = pred;
		tail = &pred->next;
		(*count)++;
	}
	return 0;
}

/**
 * RFC 3841 7.2.2: a request without Accept-Contact and Reject-Contact has
 * implicit preferences: an Accept-Contact predicate with "require" (not
 * "explicit") for the method of the request (7.2.2.1) and, for SUBSCRIBE,
 * the event package (7.2.2.2)
 */
static int cp_implicit(struct sip_msg *_m, cp_prefs_t *prefs)
{
	static const str m_prefix = str_init("methods=\"");
	static const str e_prefix = str_init("\";events=\"");
	param_hooks_t hooks;
	cp_predicate_t *pred;
	str method, event = STR_NULL, s;
	char *p;

	method = _m->first_line.u.request.method;
	if(_m->REQ_METHOD == METHOD_SUBSCRIBE && _m->event && _m->event->body.s) {
		event = _m->event->body;
		p = q_memchr(event.s, ';', event.len);
		if(p)
			event.len = p - event.s;
		trim(&event);
	}
	prefs->ibuf = pkg_malloc(
			m_prefix.len + method.len + e_prefix.len + event.len + 2);
	if(prefs->ibuf == NULL) {
		PKG_MEM_ERROR;
		return -2;
	}
	p = prefs->ibuf;
	memcpy(p, m_prefix.s, m_prefix.len);
	p += m_prefix.len;
	memcpy(p, method.s, method.len);
	p += method.len;
	if(event.len > 0) {
		memcpy(p, e_prefix.s, e_prefix.len);
		p += e_prefix.len;
		memcpy(p, event.s, event.len);
		p += event.len;
	}
	*p++ = '"';
	s.s = prefs->ibuf;
	s.len = p - prefs->ibuf;
	pred = pkg_malloc(sizeof(*pred));
	if(pred == NULL) {
		PKG_MEM_ERROR;
		return -2;
	}
	memset(pred, 0, sizeof(*pred));
	if(parse_params(&s, CLASS_ANY, &hooks, &pred->params) < 0) {
		LM_ERR("failed to build the implicit caller preferences\n");
		free_params(pred->params);
		pkg_free(pred);
		return -2;
	}
	pred->require = 1;
	prefs->accept = pred;
	prefs->implicit = 1;
	return 0;
}

static int cp_parse(struct sip_msg *_m, cp_prefs_t *prefs)
{
	struct hdr_field *hf;

	memset(prefs, 0, sizeof(cp_prefs_t));
	if(parse_headers(_m, HDR_EOH_F, 0) < 0)
		return -2;
	for(hf = _m->headers; hf; hf = hf->next) {
		if(hf->type == HDR_ACCEPTCONTACT_T) {
			int result = cp_parse_hf(&hf->body, &prefs->accept, &prefs->count);
			if(result < 0)
				return result;
		} else if(hf->type == HDR_REJECTCONTACT_T) {
			int result = cp_parse_hf(&hf->body, &prefs->reject, &prefs->count);
			if(result < 0)
				return result;
		}
	}
	if(prefs->count == 0)
		return cp_implicit(_m, prefs);
	return 0;
}

static void cp_free(cp_prefs_t *prefs)
{
	cp_predicate_t *pred, *next;

	for(pred = prefs->accept; pred; pred = next) {
		next = pred->next;
		free_params(pred->params);
		pkg_free(pred);
	}
	for(pred = prefs->reject; pred; pred = next) {
		next = pred->next;
		free_params(pred->params);
		pkg_free(pred);
	}
	if(prefs->ibuf)
		pkg_free(prefs->ibuf);
	memset(prefs, 0, sizeof(cp_prefs_t));
}

static void cp_unquote(str *v)
{
	trim(v);
	if(v->len >= 2 && v->s[0] == '"' && v->s[v->len - 1] == '"') {
		v->s++;
		v->len -= 2;
	}
}

/**
 * the next value of a list ("a,b" or "<a>,<b>"); retain angle brackets
 */
static int cp_next_value(str *list, str *v)
{
	char *c;
	int bracket = 0;

	while(list->len > 0 && (list->s[0] == ',' || list->s[0] == ' ')) {
		list->s++;
		list->len--;
	}
	if(list->len <= 0)
		return 0;
	for(c = list->s; c < list->s + list->len; c++) {
		if(*c == '<')
			bracket = 1;
		else if(*c == '>')
			bracket = 0;
		else if(*c == ',' && !bracket)
			break;
	}
	if(c == list->s + list->len)
		c = NULL;
	v->s = list->s;
	v->len = c ? c - list->s : list->len;
	list->s += v->len;
	list->len -= v->len;
	trim(v);
	return 1;
}

/* RFC 3841 section 8: quoted strings compare with case; tokens do not. */
static int cp_value_equal(str *a, str *b)
{
	if(a->len >= 2 && a->s[0] == '<' && a->s[a->len - 1] == '>') {
		return b->len == a->len && b->s[0] == '<'
			   && memcmp(a->s, b->s, a->len) == 0;
	}
	return a->len == b->len && strncasecmp(a->s, b->s, a->len) == 0;
}

static int cp_number(str *s, double *value)
{
	int i = 0, digit = 0;
	double n = 0, fraction = 0.1;
	int sign = 1;
	if(i < s->len && (s->s[i] == '-' || s->s[i] == '+')) {
		if(s->s[i] == '-')
			sign = -1;
		i++;
	}
	for(; i < s->len && s->s[i] >= '0' && s->s[i] <= '9'; i++) {
		n = n * 10 + s->s[i] - '0';
		digit = 1;
	}
	if(i < s->len && s->s[i] == '.') {
		for(i++; i < s->len && s->s[i] >= '0' && s->s[i] <= '9'; i++) {
			n += (s->s[i] - '0') * fraction;
			fraction /= 10;
			digit = 1;
		}
	}
	if(!digit || i != s->len || s->len > 32)
		return -1;
	*value = sign * n;
	return 0;
}

static int cp_numeric_match(str *pred, str *contact)
{
	str p = *pred, c = *contact;
	char *colon;
	double value, lower, upper;
	int op = 0;

	if(c.len <= 0 || c.s[0] != '#')
		return 0;
	c.s++;
	c.len--;
	if(c.len > 0 && c.s[0] == '=') {
		c.s++;
		c.len--;
	}
	/* A contact range is not a single declared value. Avoid claiming a
	 * match unless the interval comparison can be established. */
	if(q_memchr(c.s, ':', c.len) || cp_number(&c, &value) < 0)
		return 0;
	p.s++;
	p.len--;
	if(p.len >= 2 && p.s[0] == '>' && p.s[1] == '=') {
		op = 1;
		p.s += 2;
		p.len -= 2;
	} else if(p.len >= 2 && p.s[0] == '<' && p.s[1] == '=') {
		op = 2;
		p.s += 2;
		p.len -= 2;
	} else if(p.len > 0 && p.s[0] == '=') {
		p.s++;
		p.len--;
	}
	colon = q_memchr(p.s, ':', p.len);
	if(colon) {
		str lo = {p.s, (int)(colon - p.s)};
		str hi = {colon + 1, (int)(p.s + p.len - colon - 1)};
		return cp_number(&lo, &lower) == 0 && cp_number(&hi, &upper) == 0
			   && value >= lower && value <= upper;
	}
	if(cp_number(&p, &lower) < 0)
		return 0;
	return (op == 1)   ? value >= lower
		   : (op == 2) ? value <= lower
					   : value == lower;
}

/**
 * whether a feature of a predicate matches the same feature of a contact
 * (RFC 3840 9; RFC 3841 7.2.1): a boolean is true; a token or string list
 * matches when one of its values is among those of the contact; "!"
 * negates; numeric predicates compare against a single contact value
 */
static int cp_feature_match(param_t *pred, param_t *contact)
{
	static str true_value = str_init("TRUE");
	str pv = pred->body;
	str cv = contact->body;
	str plist, clist, a, b;
	int negate;

	cp_unquote(&pv);
	cp_unquote(&cv);
	if(pv.len == 0) {
		/* boolean, true */
		return (cv.len == 0
				|| (cv.len == 4 && strncasecmp(cv.s, "TRUE", 4) == 0));
	}
	if(cv.len == 0)
		cv = true_value;
	if(pv.len > 0 && pv.s[0] == '#')
		return cp_numeric_match(&pv, &cv);
	plist = pv;
	while(cp_next_value(&plist, &a)) {
		negate = 0;
		if(a.len > 0 && a.s[0] == '!') {
			negate = 1;
			a.s++;
			a.len--;
		}
		clist = cv;
		while(cp_next_value(&clist, &b)) {
			/* RFC 3841 section 8: each listed contact value is an
			 * alternative, including for a negated predicate value. */
			if(negate ? !cp_value_equal(&a, &b) : cp_value_equal(&a, &b))
				return 1;
		}
	}
	return 0;
}

static int cp_is_feature_param(param_t *p);

/**
 * RFC 3841 9.2: of the parameters of an Accept-Contact or Reject-Contact
 * value, only the feature parameters form the predicate (7.2.1, section 8);
 * "require", "explicit" and generic parameters are no feature terms
 */
static int cp_is_term(param_t *p)
{
	return cp_is_feature_param(p);
}

/* the feature parameter of contact c with the name of term p */
static param_t *cp_contact_feature(ucontact_t *c, param_t *p)
{
	param_t *cp;

	for(cp = c->params; cp; cp = cp->next)
		if(cp->name.len == p->name.len
				&& strncasecmp(cp->name.s, p->name.s, p->name.len) == 0
				&& cp_is_feature_param(cp))
			return cp;
	return NULL;
}

/**
 * a predicate against the feature parameters of a contact: whether it
 * matches, and whether explicitly (every feature present in the contact)
 */
static void cp_eval(
		cp_predicate_t *pred, ucontact_t *c, int *match, int *explicit)
{
	param_t *p;
	param_t *cp;

	*match = 1;
	*explicit = 1;
	for(p = pred->params; p; p = p->next) {
		if(!cp_is_term(p))
			continue;
		cp = cp_contact_feature(c, p);
		if(cp == NULL) {
			/* not registered: matches, but not explicitly */
			*explicit = 0;
			continue;
		}
		if(!cp_feature_match(p, cp)) {
			*match = 0;
			return;
		}
	}
}

/* RFC 3841 7.2.3: a Contact with no feature parameters is immune to
 * preference filtering. URI routing and registration parameters do not
 * make it feature-capable. A feature parameter is a base tag of RFC 3840
 * section 9 or a "+" followed by a feature tag name, which includes the
 * tags of the SIP tree registered later, such as +sip.instance (RFC 5626),
 * by which an application server addresses an individual client (GSMA
 * RCC.07 2.10.2). */
static int cp_is_feature_param(param_t *p)
{
	static const char *names[] = {"audio", "automata", "class", "duplex",
			"data", "control", "mobility", "description", "events", "priority",
			"methods", "schemes", "application", "video", "actor", "language",
			"isfocus", "type", "extensions", "text"};
	int i;
	if(p->name.len > 1 && p->name.s[0] == '+')
		return 1;
	for(i = 0; i < (int)(sizeof(names) / sizeof(names[0])); i++) {
		if(p->name.len == (int)strlen(names[i])
				&& strncasecmp(p->name.s, names[i], p->name.len) == 0)
			return 1;
	}
	return 0;
}

/**
 * whether the caller preferences leave a contact (RFC 3841 7.2.3, 7.2.4)
 */
static int cp_contact_ok(cp_prefs_t *prefs, ucontact_t *c)
{
	int match, explicit;
	param_t *feature;
	cp_predicate_t *pred;

	for(feature = c->params; feature; feature = feature->next)
		if(cp_is_feature_param(feature))
			break;
	if(feature == NULL)
		return 1;

	for(pred = prefs->reject; pred; pred = pred->next) {
		cp_eval(pred, c, &match, &explicit);
		if(match && explicit) {
			LM_DBG("contact <%.*s> rejected by Reject-Contact\n", c->c.len,
					c->c.s);
			return 0;
		}
	}
	for(pred = prefs->accept; pred; pred = pred->next) {
		if(!pred->require)
			continue;
		cp_eval(pred, c, &match, &explicit);
		if(!match || (pred->explicit && !explicit)) {
			LM_DBG("contact <%.*s> does not have the features the request "
				   "requires\n",
					c->c.len, c->c.s);
			return 0;
		}
	}
	return 1;
}

/**
 * RFC 3841 7.2.4: the caller preference Qa of a contact left by
 * cp_contact_ok(). A matching Accept-Contact predicate is in the contact's
 * matching set and scores 1/N for each of its N feature terms whose feature
 * tag the contact has; "explicit" sets a score below 1 to 0. Qa is the
 * average score over the matching set. A contact without feature
 * parameters is immune (7.2.3, Qa 1), as is every contact of a request
 * without Accept-Contact. RFC 3841 does not define Qa for an empty
 * matching set; such a contact matches none of the caller's preferences
 * and is ranked last (Qa 0).
 */
static double cp_qa(cp_prefs_t *prefs, ucontact_t *c)
{
	cp_predicate_t *pred;
	param_t *p;
	int match, explicit, n, present, m;
	double sum, score;

	if(prefs->accept == NULL)
		return 1.0;
	for(p = c->params; p; p = p->next)
		if(cp_is_feature_param(p))
			break;
	if(p == NULL)
		return 1.0;

	sum = 0;
	m = 0;
	for(pred = prefs->accept; pred; pred = pred->next) {
		cp_eval(pred, c, &match, &explicit);
		if(!match)
			continue;
		n = 0;
		present = 0;
		for(p = pred->params; p; p = p->next) {
			if(!cp_is_term(p))
				continue;
			n++;
			if(cp_contact_feature(c, p))
				present++;
		}
		score = n ? (double)present / n : 1.0;
		if(score < 1.0 && pred->explicit)
			score = 0;
		sum += score;
		m++;
	}
	return m ? sum / m : 0;
}

/* a contact selected by lookup() and the q value of its branch */
typedef struct cp_rank
{
	ucontact_t *c;
	qvalue_t q;
	double qa;
} cp_rank_t;

/* the Request-Disposition directives (RFC 3841 9.1) lookup() applies */
#define CP_RD_NO_FORK (1 << 0)
#define CP_RD_PARALLEL (1 << 1)
#define CP_RD_SEQUENTIAL (1 << 2)

/**
 * the fork-directive and parallel-directive of the Request-Disposition
 * header fields (RFC 3841 9.1); the other directives concern redirection,
 * CANCEL, recursion and queueing, and the last of opposite directives
 * applies.
 */
static int cp_disposition(struct sip_msg *_m)
{
	struct hdr_field *hf;
	str body, d;
	char *c;
	int flags = 0;

	if(parse_headers(_m, HDR_EOH_F, 0) < 0)
		return -1;
	for(hf = _m->headers; hf; hf = hf->next) {
		if(hf->type != HDR_REQUESTDISPOSITION_T)
			continue;
		body = hf->body;
		while(body.len > 0) {
			c = q_memchr(body.s, ',', body.len);
			d.s = body.s;
			d.len = c ? (int)(c - body.s) : body.len;
			body.len -= c ? d.len + 1 : body.len;
			body.s = c ? c + 1 : body.s;
			trim(&d);
			if(d.len == 7 && strncasecmp(d.s, "no-fork", 7) == 0)
				flags |= CP_RD_NO_FORK;
			else if(d.len == 4 && strncasecmp(d.s, "fork", 4) == 0)
				flags &= ~CP_RD_NO_FORK;
			else if(d.len == 8 && strncasecmp(d.s, "parallel", 8) == 0)
				flags = (flags & ~CP_RD_SEQUENTIAL) | CP_RD_PARALLEL;
			else if(d.len == 10 && strncasecmp(d.s, "sequential", 10) == 0)
				flags = (flags & ~CP_RD_PARALLEL) | CP_RD_SEQUENTIAL;
		}
	}
	return flags;
}

/**
 * The order of the contacts (3GPP TS 24.229 5.4.3.3 steps 9 and 10a):
 * RFC 3841 7.2.4 sorts them by the callee's q value (see CP_Q for a
 * contact without one) and, within the same q value, by Qa; contacts that
 * are equal in both keep their order. The
 * branches get q values in this order, as tm's t_load_contacts() forks
 * them: higher q values first, equal ones in parallel. Request-Disposition
 * (RFC 3841 9.1) "parallel" forks all contacts at once, "sequential" tries
 * them one after the other.
 */
/* The q value of a contact registered without one. 3GPP TS 24.229 5.4.3.3
 * step 10a leaves the selection to local policy when no q values were
 * provided; the policy here is the value RFC 3841 7.2.3 gives such a
 * contact in its caller preference algorithm, 1.0. An operator who wants
 * another value sets default_q, which is stored with the contact. */
#define CP_Q(c) ((c)->q < 0 ? MAX_Q : (c)->q)

static void cp_order(cp_rank_t *rank, int n, int disposition)
{
	cp_rank_t tmp;
	int i, j, group;

	/* stable insertion sort, best first */
	for(i = 1; i < n; i++) {
		tmp = rank[i];
		for(j = i; j > 0
				   && (CP_Q(rank[j - 1].c) < CP_Q(tmp.c)
						   || (CP_Q(rank[j - 1].c) == CP_Q(tmp.c)
								   && rank[j - 1].qa < tmp.qa));
				j--)
			rank[j] = rank[j - 1];
		rank[j] = tmp;
	}
	group = 0;
	for(i = 0; i < n; i++) {
		if(disposition & CP_RD_PARALLEL)
			group = 0;
		else if(disposition & CP_RD_SEQUENTIAL)
			group = i;
		else if(i > 0
				&& (CP_Q(rank[i].c) != CP_Q(rank[i - 1].c)
						|| rank[i].qa != rank[i - 1].qa))
			group++;
		rank[i].q = (group < MAX_Q) ? MAX_Q - group : MIN_Q;
		LM_DBG("contact <%.*s> q %d Qa %.3f: branch q %d\n", rank[i].c->c.len,
				rank[i].c->c.s, rank[i].c->q, rank[i].qa, rank[i].q);
	}
}

/**
 * the instance ID and reg-id of a contact (RFC 5626 4.1, 4.2), for tm's
 * t_next_contacts(): it puts one contact of an instance at a time into the
 * target set and keeps the others for t_next_contact_flow() (RFC 5626 5.3;
 * 3GPP TS 24.229 5.4.3.3 step 10a)
 */
static void cp_instance(ucontact_t *c, str *instance, unsigned int *reg_id)
{
	param_t *p;

	instance->s = NULL;
	instance->len = 0;
	*reg_id = 0;
	for(p = c->params; p; p = p->next) {
		if(p->name.len == 13
				&& strncasecmp(p->name.s, "+sip.instance", 13) == 0)
			*instance = p->body;
		else if(p->name.len == 6 && strncasecmp(p->name.s, "reg-id", 6) == 0)
			str2int(&p->body, reg_id);
	}
}

/* a branch for the contact c */
static int lookup_append_branch(
		struct sip_msg *_m, ucontact_t *c, qvalue_t q, int with_instance)
{
	str path_dst = STR_NULL;
	str instance;
	unsigned int reg_id;

	if(c->path.s && c->path.len && get_path_dst_uri(&c->path, &path_dst) < 0) {
		LM_ERR("failed to get dst_uri for Path\n");
		return -1;
	}
	/* The same as for the first contact applies for branches
	 * regarding path vs. received. */
	if(with_instance) {
		cp_instance(c, &instance, &reg_id);
		if(append_branch(_m, &c->c, path_dst.len ? &path_dst : &c->received,
				   &c->path, q, c->cflags, c->sock,
				   instance.len ? &instance : NULL, reg_id, NULL, NULL)
				== -1) {
			LM_ERR("failed to append a branch\n");
			return -1;
		}
		return 0;
	}
	if(km_append_branch(_m, &c->c, path_dst.len ? &path_dst : &c->received,
			   &c->path, q, c->cflags, c->sock)
			== -1) {
		LM_ERR("failed to append a branch\n");
		return -1;
	}
	return 0;
}

int lookup(struct sip_msg *_m, udomain_t *_d, char *ue_type_c)
{
	impurecord_t *r;
	str aor, tmp_aor;
	ucontact_t *ptr = 0;
	int res;
	int ret;
	str path_dst;
	flag_t old_bflags;
	int ue_type; /*0=any, 1=3gpp, 2=sip */
	impu_contact_t *impucontact;
	gruu_target_t gt;
	cp_prefs_t prefs;
	cp_rank_t *rank = NULL;
	int nrank = 0;
	int disposition = 0;
	int rank_qa;
	int fallback = 0; /* RFC 3841 7.2.4: the original target set */
	int i;
	str instance;
	unsigned int reg_id;

	if(!_m) {
		LM_ERR("NULL message!!!\n");
		return -1;
	}

	switch(ue_type_c[0]) {
		case '3':
			LM_DBG("looking for 3gpp terminals\n");
			ue_type = 1;
			break;
		case 's':
		case 'S':
			LM_DBG("looking for sip terminals\n");
			ue_type = 2;
			break;
		default:
			LM_DBG("looking for any type of terminal\n");
			ue_type = 0;
	}

	if(parse_sip_msg_uri(_m) < 0) {
		LM_ERR("Error while parsing the Request-URI\n");
		return -1;
	}

	if(_m->new_uri.s) {
		tmp_aor = _m->new_uri;
	} else {
		tmp_aor = _m->first_line.u.request.uri;
	}

	/* a GRUU targets the bindings of one instance (RFC 5627, section 6) */
	if(gruu_target_init(_m, &gt) < 0)
		return -1;

	if(gt.type == GRUU_TEMPORARY) {
		/* the public identity is carried in the temporary GRUU */
		aor.s = pkg_malloc(gt.temp.impu.len);
		if(aor.s == NULL) {
			LM_ERR("memory allocation failure\n");
			return -1;
		}
		memcpy(aor.s, gt.temp.impu.s, gt.temp.impu.len);
		aor.len = gt.temp.impu.len;
	} else if(gt.type == GRUU_PUBLIC) {
		/* keep URI params (e.g. ;user=phone) so tel-alias IMPUs resolve */
		aor.s = pkg_malloc(GRUU_URI_MAX);
		if(aor.s == NULL) {
			LM_ERR("memory allocation failure\n");
			return -1;
		}
		if(gruu_public_impu(
				   &_m->parsed_uri, &tmp_aor, aor.s, GRUU_URI_MAX, &aor)
				< 0) {
			pkg_free(aor.s);
			return -1;
		}
	} else {
		/* allow space for the eventually added @ character */
		aor.s = pkg_malloc(tmp_aor.len + 1);
		if(aor.s == NULL) {
			LM_ERR("memory allocation failure\n");
			return -1;
		}

		// build aor
		// add 'sip:' or 'tel:'
		memcpy(aor.s, tmp_aor.s, 4);
		aor.len = 4;
		// add user part
		memcpy(aor.s + aor.len, _m->parsed_uri.user.s, _m->parsed_uri.user.len);
		aor.len += _m->parsed_uri.user.len;
		// add '@' - but only if there is a host part, else we make bad URIs like tel:+123@
		if(_m->parsed_uri.host.len > 0)
			aor.s[aor.len++] = '@';
		// add host part
		memcpy(aor.s + aor.len, _m->parsed_uri.host.s, _m->parsed_uri.host.len);
		aor.len += _m->parsed_uri.host.len;
	}

	LM_DBG("Looking for <%.*s>\n", aor.len, aor.s);

	get_act_time();

	memset(&prefs, 0, sizeof(cp_prefs_t));
	if(caller_preferences && (res = cp_parse(_m, &prefs)) < 0) {
		if(res == -1)
			LM_WARN("lookup rejected malformed caller preferences\n");
		cp_free(&prefs);
		pkg_free(aor.s);
		return res == -1 ? -4 : -3;
	}
	if(request_disposition && (disposition = cp_disposition(_m)) < 0) {
		LM_ERR("failed to parse the header fields\n");
		cp_free(&prefs);
		pkg_free(aor.s);
		return -3;
	}
	rank_qa = caller_preferences && caller_preferences_rank;

	ul.lock_udomain(_d, &aor);
	res = ul.get_impurecord(_d, &aor, &r);
	if(res != 0 && gt.type == GRUU_PUBLIC) {
		/* fall back to scheme:user@host if the IMPU is stored without params */
		str bare;
		char bare_buf[GRUU_URI_MAX];

		bare.s = bare_buf;
		bare.len = snprintf(bare_buf, sizeof(bare_buf), "%s:%.*s@%.*s",
				(_m->parsed_uri.type == SIPS_URI_T) ? "sips" : "sip",
				_m->parsed_uri.user.len, _m->parsed_uri.user.s,
				_m->parsed_uri.host.len, _m->parsed_uri.host.s);
		if(bare.len > 0 && bare.len < (int)sizeof(bare_buf)
				&& (bare.len != aor.len
						|| memcmp(bare.s, aor.s, (size_t)bare.len) != 0)) {
			ul.unlock_udomain(_d, &aor);
			ul.lock_udomain(_d, &bare);
			res = ul.get_impurecord(_d, &bare, &r);
			if(res == 0) {
				pkg_free(aor.s);
				aor.s = pkg_malloc(bare.len);
				if(aor.s == NULL) {
					ul.unlock_udomain(_d, &bare);
					cp_free(&prefs);
					LM_ERR("memory allocation failure\n");
					return -1;
				}
				memcpy(aor.s, bare.s, bare.len);
				aor.len = bare.len;
			} else {
				ul.unlock_udomain(_d, &bare);
				pkg_free(aor.s);
				cp_free(&prefs);
				LM_DBG("'%.*s' Not found in usrloc\n", bare.len, ZSW(bare.s));
				return -1;
			}
		}
	}
	if(res != 0) {
		LM_DBG("'%.*s' Not found in usrloc\n", aor.len, ZSW(aor.s));
		ul.unlock_udomain(_d, &aor);
		pkg_free(aor.s);
		cp_free(&prefs);
		return -1;
	}
	ret = -1;

select_contacts:
	/* caller_preferences_rank, request_disposition: the contacts left in
	 * the order of 3GPP TS 24.229 5.4.3.3 steps 9 and 10a; contact_instance:
	 * their instance IDs (step 10a) */
	if(rank_qa || request_disposition || contact_instance) {
		for(impucontact = r->linked_contacts.head; impucontact;
				impucontact = impucontact->next)
			nrank++;
		rank = nrank ? (cp_rank_t *)pkg_malloc(nrank * sizeof(cp_rank_t))
					 : NULL;
		if(nrank && rank == NULL) {
			PKG_MEM_ERROR;
			ret = -3;
			goto done;
		}
		nrank = 0;
		for(impucontact = r->linked_contacts.head; impucontact;
				impucontact = impucontact->next) {
			ptr = impucontact->contact;
			if(ptr && VALID_UE_TYPE(ptr, ue_type)
					&& VALID_CONTACT(ptr, act_time)
					&& (fallback || allowed_method(_m, ptr))
					&& gruu_target_match(&gt, ptr)
					&& cp_contact_ok(&prefs, ptr)) {
				rank[nrank].c = ptr;
				rank[nrank].q = ptr->q;
				rank[nrank].qa = rank_qa ? cp_qa(&prefs, ptr) : 1.0;
				nrank++;
			}
		}
		/* contact_instance alone keeps the order and q values */
		if(rank_qa || request_disposition)
			cp_order(rank, nrank, disposition);
		ptr = nrank ? rank[0].c : 0;
	} else {
		impucontact = r->linked_contacts.head;
		while(impucontact && (ptr = impucontact->contact)) {
			if(VALID_UE_TYPE(ptr, ue_type) && VALID_CONTACT(ptr, act_time)
					&& (fallback || allowed_method(_m, ptr))
					&& gruu_target_match(&gt, ptr)
					&& cp_contact_ok(&prefs, ptr)) {
				LM_DBG("Found a valid contact [%.*s]\n", ptr->c.len, ptr->c.s);
				break;
			}
			impucontact = impucontact->next;
		}

		if(!impucontact)
			ptr = 0;
	}

	/* RFC 3841 7.2.4: when the implicit preferences leave no contact, the
	 * original target set is used, so that the UA answers 405 or 489 rather
	 * than the proxy 480; method_filtering, which removes contacts for the
	 * same reason, does not apply to it either. The GRUU target restrictions
	 * still apply (3GPP TS 24.229 5.4.7A; RFC 5627 section 6). */
	if(ptr == 0 && prefs.implicit) {
		LM_DBG("implicit caller preferences leave no contact, retrying "
			   "original target set\n");
		fallback = 1;
		cp_free(&prefs);
		if(rank) {
			pkg_free(rank);
			rank = NULL;
		}
		nrank = 0;
		goto select_contacts;
	}

	/* look first for an un-expired and supported contact */
	if(ptr == 0) {
		LM_INFO("No contacts founds for IMPU <%.*s>\n", aor.len, aor.s);
		/* nothing found */
		goto done;
	}

	ret = 1;
	if(ptr) {
		if(rewrite_uri(_m, &ptr->c) < 0) {
			LM_ERR("unable to rewrite Request-URI\n");
			ret = -3;
			goto done;
		}

		/* reset next hop address */
		reset_dst_uri(_m);

		/* If a Path is present, use first path-uri in favour of
         * received-uri because in that case the last hop towards the uac
         * has to handle NAT. - agranig */
		if(ptr->path.s && ptr->path.len) {
			if(get_path_dst_uri(&ptr->path, &path_dst) < 0) {
				LM_ERR("failed to get dst_uri for Path\n");
				ret = -3;
				goto done;
			}
			if(set_path_vector(_m, &ptr->path) < 0) {
				LM_ERR("failed to set path vector\n");
				ret = -1;
				goto done;
			}
			if(set_dst_uri(_m, &path_dst) < 0) {
				LM_ERR("failed to set dst_uri of Path\n");
				ret = -3;
				goto done;
			}
		} else if(ptr->received.s && ptr->received.len) {
			if(set_dst_uri(_m, &ptr->received) < 0) {
				ret = -3;
				goto done;
			}
		}

		if(rank) {
			set_ruri_q(rank[0].q);
			if(contact_instance) {
				cp_instance(ptr, &instance, &reg_id);
				if(instance.len) {
					if(set_instance(_m, &instance) < 0) {
						ret = -3;
						goto done;
					}
				} else {
					reset_instance(_m);
				}
				_m->reg_id = reg_id;
			}
		} else {
			set_ruri_q(ptr->q);
		}

		old_bflags = 0;
		getbflagsval(0, &old_bflags);
		setbflagsval(0, old_bflags | ptr->cflags);

		if(ptr->sock)
			set_force_socket(_m, ptr->sock);

		ptr = ptr->next;
	}

	/* Append branches if enabled */
	if(!cfg_get(registrar, registrar_cfg, append_branches))
		goto done;

	if(rank) {
		/* Request-Disposition no-fork: the best contact only (RFC 3841
		 * 9.1; 3GPP TS 24.229 5.4.3.3 step 10a) */
		if(disposition & CP_RD_NO_FORK)
			goto done;
		for(i = 1; i < nrank; i++)
			lookup_append_branch(_m, rank[i].c, rank[i].q, contact_instance);
		goto done;
	}

	//the last i was the first valid contact we found - let's go through the rest of valid contacts and append the branches.
	if(impucontact)
		impucontact = impucontact->next;
	for(; impucontact; impucontact = impucontact->next) {
		ptr = impucontact->contact;
		if(VALID_UE_TYPE(ptr, ue_type) && VALID_CONTACT(ptr, act_time)
				&& (fallback || allowed_method(_m, ptr))
				&& gruu_target_match(&gt, ptr) && cp_contact_ok(&prefs, ptr)) {
			/* Also give a chance to the next branches*/
			lookup_append_branch(_m, ptr, ptr->q, 0);
		}
	}

done:
	ul.unlock_udomain(_d, &aor);
	pkg_free(aor.s);
	cp_free(&prefs);
	if(rank)
		pkg_free(rank);
	return ret;
}

/*! \brief
 * Check a GRUU in the Request-URI (3GPP TS 24.229 5.4.3.3 step 3A and
 * 5.4.7A.4) and, if it is a temporary GRUU, rewrite the Request-URI to the
 * public GRUU of the same public user identity and instance ID, so that the
 * public user identity can be taken from it to match the terminating
 * initial filter criteria (5.4.3.3 step 4a). Call lookup() afterwards.
 * \return:  1 : valid GRUU (a temporary GRUU was rewritten)
 *          -1 : the Request-URI is not a GRUU
 *          -2 : the GRUU is not valid: not one of ours, or its public user
 *               identity is not known here (RFC 5627: 404)
 *          -3 : error
 *          -4 : the GRUU is valid but its instance has no registered
 *               binding (RFC 5627: 480)
 */
int resolve_gruu(struct sip_msg *_m, udomain_t *_d)
{
	gruu_target_t gt;
	impurecord_t *r;
	impu_contact_t *impucontact;
	ucontact_t *c;
	str instance = STR_NULL;
	char buf[GRUU_URI_MAX];
	str impu, pub_gruu = STR_NULL;
	int found = 0;

	if(!reg_gruu_enabled)
		return -1;
	if(parse_sip_msg_uri(_m) < 0) {
		LM_ERR("Error while parsing the Request-URI\n");
		return -3;
	}
	if(gruu_target_init(_m, &gt) < 0)
		return -2;
	if(gt.type == GRUU_NONE)
		return -1;

	if(gt.type == GRUU_TEMPORARY) {
		impu = gt.temp.impu;
	} else {
		str ruri;
		/* the public user identity is the public GRUU without "gr"/"sos",
		 * keeping other URI parameters (e.g. ;user=phone) */
		if(_m->new_uri.s)
			ruri = _m->new_uri;
		else
			ruri = _m->first_line.u.request.uri;
		if(gruu_public_impu(&_m->parsed_uri, &ruri, buf, sizeof(buf), &impu)
				< 0)
			return -2;
	}

	get_act_time();
	ul.lock_udomain(_d, &impu);
	if(ul.get_impurecord(_d, &impu, &r) != 0) {
		str bare;
		char bare_buf[GRUU_URI_MAX];

		/* fall back to scheme:user@host if the IMPU is stored without params */
		bare.s = bare_buf;
		bare.len = snprintf(bare_buf, sizeof(bare_buf), "%s:%.*s@%.*s",
				(_m->parsed_uri.type == SIPS_URI_T) ? "sips" : "sip",
				_m->parsed_uri.user.len, _m->parsed_uri.user.s,
				_m->parsed_uri.host.len, _m->parsed_uri.host.s);
		if(gt.type == GRUU_PUBLIC && bare.len > 0
				&& bare.len < (int)sizeof(bare_buf)
				&& (bare.len != impu.len
						|| memcmp(bare.s, impu.s, (size_t)bare.len) != 0)) {
			ul.unlock_udomain(_d, &impu);
			ul.lock_udomain(_d, &bare);
			if(ul.get_impurecord(_d, &bare, &r) == 0) {
				impu = bare;
			} else {
				ul.unlock_udomain(_d, &bare);
				LM_DBG("[%.*s] of GRUU not known\n", bare.len, bare.s);
				return -2;
			}
		} else {
			ul.unlock_udomain(_d, &impu);
			LM_DBG("[%.*s] of GRUU not known\n", impu.len, impu.s);
			return -2;
		}
	}
	for(impucontact = r->linked_contacts.head; impucontact;
			impucontact = impucontact->next) {
		c = impucontact->contact;
		if(VALID_CONTACT(c, act_time) && gruu_target_match(&gt, c)) {
			found = (gruu_contact_instance(c, &instance) == 0);
			if(found)
				break;
		}
	}
	if(found && gt.type == GRUU_TEMPORARY) {
		pub_gruu.s = buf;
		pub_gruu.len = gruu_print_public(
				buf, sizeof(buf), &gt.temp.impu, &instance, 0);
	}
	ul.unlock_udomain(_d, &impu);

	if(!found) {
		LM_DBG("no binding for GRUU of [%.*s]\n", impu.len, impu.s);
		return -4;
	}
	if(gt.type == GRUU_PUBLIC)
		return 1;
	if(pub_gruu.len < 0) {
		LM_ERR("cannot build public GRUU of [%.*s]\n", gt.temp.impu.len,
				gt.temp.impu.s);
		return -3;
	}
	LM_DBG("temporary GRUU resolved to [%.*s]\n", pub_gruu.len, pub_gruu.s);
	if(rewrite_uri(_m, &pub_gruu) < 0) {
		LM_ERR("unable to rewrite Request-URI\n");
		return -3;
	}
	return 1;
}

int lookup_path_to_contact(struct sip_msg *_m, char *contact_uri)
{
	ucontact_t *contact;
	str s_contact_uri;
	str path_dst;

	get_act_time();
	if(get_str_fparam(&s_contact_uri, _m, (fparam_t *)contact_uri) < 0) {
		LM_ERR("failed to get RURI\n");
		return -1;
	}
	LM_DBG("Looking up contact [%.*s]\n", s_contact_uri.len, s_contact_uri.s);

	if(ul.get_ucontact(&s_contact_uri, 0, 0, 0, &contact)
			== 0) { //get_contact returns with lock

		if(!VALID_CONTACT(contact, act_time)) {
			LM_DBG("Contact is not valid...ignoring\n");
			ul.release_ucontact(contact);
		} else {
			LM_DBG("CONTACT FOUND and path is [%.*s]\n", contact->path.len,
					contact->path.s);

			if(get_path_dst_uri(&contact->path, &path_dst) < 0) {
				LM_ERR("failed to get dst_uri for Path\n");
				ul.release_ucontact(contact);
				return -1;
			}
			if(set_path_vector(_m, &contact->path) < 0) {
				LM_ERR("failed to set path vector\n");
				ul.release_ucontact(contact);
				return -1;
			}
			if(set_dst_uri(_m, &path_dst) < 0) {
				LM_ERR("failed to set dst_uri of Path\n");
				ul.release_ucontact(contact);
				return -1;
			}

			ul.release_ucontact(contact);
			return 1;
		}
	}
	LM_DBG("no contact found for [%.*s]\n", s_contact_uri.len, s_contact_uri.s);
	return -1;
}

/*! \brief the impu_registered() function
 * Return true if the AOR in the To Header is registered
 */
int impu_registered(struct sip_msg *_m, char *_t, char *_s)
{
	impurecord_t *r;
	int res, ret = -1;

	str impu;
	impu = cscf_get_public_identity(_m);

	LM_DBG("Looking for IMPU <%.*s>\n", impu.len, impu.s);

	ul.lock_udomain((udomain_t *)_t, &impu);
	res = ul.get_impurecord((udomain_t *)_t, &impu, &r);

	if(res < 0) {
		ul.unlock_udomain((udomain_t *)_t, &impu);
		LM_ERR("failed to query usrloc for IMPU <%.*s>\n", impu.len, impu.s);
		return ret;
	}

	if(res == 0) {
		if(r->reg_state == IMPU_REGISTERED)
			ret = 1;
		ul.unlock_udomain((udomain_t *)_t, &impu);
		LM_DBG("'%.*s' found in usrloc\n", impu.len, ZSW(impu.s));
		return ret;
	}

	ul.unlock_udomain((udomain_t *)_t, &impu);
	LM_DBG("'%.*s' not found in usrloc\n", impu.len, ZSW(impu.s));
	return ret;
}

/* Called only after the script has established a trusted access peer.
 * P-Asserted-Identity is the caller; To is the destination on an INVITE. */
int orig_impu_has_contact(struct sip_msg *_m, char *_t, char *_s)
{
	impurecord_t *r;
	impu_contact_t *link;
	str identity = cscf_get_asserted_identity(_m, 0);
	int result = -1, i;
	if(!identity.len)
		return -1;
	for(i = 0; i < identity.len; i++)
		if(identity.s[i] == ';' || identity.s[i] == '?') {
			identity.len = i;
			break;
		}
	get_act_time();
	ul.lock_udomain((udomain_t *)_t, &identity);
	if(ul.get_impurecord((udomain_t *)_t, &identity, &r) == 0 && r->s
			&& r->reg_state == IMPU_REGISTERED && !r->barring) {
		for(link = r->linked_contacts.head; link; link = link->next) {
			ul.lock_contact_slot_i(link->contact->sl);
			if(VALID_CONTACT(link->contact, act_time))
				result = 1;
			ul.unlock_contact_slot_i(link->contact->sl);
			if(result == 1)
				break;
		}
	}
	ul.unlock_udomain((udomain_t *)_t, &identity);
	return result;
}

/**
 * Check that the IMPU at the Term S has at least one valid contact...
 * @param _m - msg
 * @param _t - t
 * @param _s - s
 * @return true if there is at least one valid contact. false if not
 */
int term_impu_has_contact(struct sip_msg *_m, udomain_t *_d, char *_s)
{
	impurecord_t *r;
	str aor, uri;
	ucontact_t *ptr = 0;
	int res;
	int ret = -1;

	impu_contact_t *impucontact;

	if(_m->new_uri.s)
		uri = _m->new_uri;
	else
		uri = _m->first_line.u.request.uri;

	if(extract_aor(&uri, &aor) < 0) {
		LM_ERR("failed to extract address of record\n");
		return -3;
	}

	get_act_time();

	ul.lock_udomain(_d, &aor);
	res = ul.get_impurecord(_d, &aor, &r);
	if(res != 0) {
		LM_DBG("'%.*s' Not found in usrloc\n", aor.len, ZSW(aor.s));
		ul.unlock_udomain(_d, &aor);
		return -1;
	}

	impucontact = r->linked_contacts.head;
	while(impucontact) {
		ptr = impucontact->contact;
		if(VALID_CONTACT(ptr, act_time) && allowed_method(_m, ptr)) {
			LM_DBG("Found a valid contact [%.*s]\n", ptr->c.len, ptr->c.s);
			ret = 1;
			break;
		}
		impucontact = impucontact->next;
	}

	/* look first for an un-expired and supported contact */
	if(ptr == 0) {
		/* nothing found */
		ret = -1;
	}

	ul.unlock_udomain(_d, &aor);

	return ret;
}

/*! \brief the term_impu_registered() function
 * Return true if the AOR in the Request-URI  for the terminating user is registered
 */
int term_impu_registered(struct sip_msg *_m, char *_t, char *_s)
{
	struct sip_msg *req;
	int i;
	str uri;
	impurecord_t *r;
	int res;

	//	if (_m->new_uri.s) uri = _m->new_uri;
	//	else uri = _m->first_line.u.request.uri;
	//
	//	if (extract_aor(&uri, &aor) < 0) {
	//		LM_ERR("failed to extract address of record\n");
	//		return -1;
	//	}

	req = _m;
	if(!req) {
		LM_ERR(":term_impu_registered: NULL message!!!\n");
		return -1;
	}
	if(req->first_line.type != SIP_REQUEST) {
		req = get_request_from_tx(0);
	}

	if(_m->new_uri.s)
		uri = _m->new_uri;
	else
		uri = _m->first_line.u.request.uri;

	for(i = 0; i < uri.len; i++)
		if(uri.s[i] == ';' || uri.s[i] == '?'
				|| (i > 3 /*sip:*/ && uri.s[i] == ':' /*strip port*/)) {
			uri.len = i;
			break;
		}
	LM_DBG("term_impu_registered: Looking for <%.*s>\n", uri.len, uri.s);

	ul.lock_udomain((udomain_t *)_t, &uri);
	res = ul.get_impurecord((udomain_t *)_t, &uri, &r);

	if(res != 0) {
		ul.unlock_udomain((udomain_t *)_t, &uri);
		LM_DBG("failed to query for terminating IMPU or not found <%.*s>\n",
				uri.len, uri.s);
		return -1;
	}

	res = r->s && r->reg_state != IMPU_NOT_REGISTERED ? 1 : -1;
	ul.unlock_udomain((udomain_t *)_t, &uri);
	LM_DBG("Terminating IMPU [%.*s] found in usrloc: check %s\n", uri.len,
			ZSW(uri.s), res == 1 ? "passed" : "failed");
	return res;
}
