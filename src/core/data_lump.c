/*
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
 */
/*!
 * \file
 * \brief Kamailio core :: Data lumps
 * \ingroup core
 * Module: \ref core
 */


#include "data_lump.h"
#include "dprint.h"
#include "mem/mem.h"
#include "globals.h"
#include "error.h"

#include <stdlib.h>
#include <string.h>

#ifdef DEBUG_DMALLOC
#include <dmalloc.h>
#endif

/* WARNING: all lump add/insert operations expect a pkg_malloc'ed char*
 * pointer the will be DEALLOCATED when the sip_msg is destroyed! */

enum lump_dir
{
	LD_NEXT,
	LD_BEFORE,
	LD_AFTER
};

/* adds text content to the end of lump list
 * returns  pointer on success, 0 on error */
struct lump *append_new_lump(
		struct lump **list, char *txt, int len, enum _hdr_types_t type)
{
	struct lump **t;
	struct lump *tmp;

	for(t = list; *t; t = &((*t)->next))
		;

	tmp = pkg_malloc(sizeof(struct lump));
	if(tmp == 0) {
		ser_error = E_OUT_OF_MEM;
		PKG_MEM_ERROR;
		return 0;
	}

	memset(tmp, 0, sizeof(struct lump));
	tmp->type = type;
	tmp->op = LUMP_ADD;
	tmp->u.value = txt;
	tmp->len = len;
	*t = tmp;
	return tmp;
}

/* adds text content right after an anchor (list) point if exists
 * returns  pointer on success, 0 on error */
struct lump *add_new_lump(
		struct lump **list, char *txt, int len, enum _hdr_types_t type)
{
	struct lump **t;
	struct lump *tmp;

	t = (*list) ? &((*list)->next) : list;

	tmp = pkg_malloc(sizeof(struct lump));
	if(tmp == 0) {
		ser_error = E_OUT_OF_MEM;
		PKG_MEM_ERROR;
		return 0;
	}

	memset(tmp, 0, sizeof(struct lump));
	tmp->type = type;
	tmp->op = LUMP_ADD;
	tmp->u.value = txt;
	tmp->len = len;
	tmp->next = *t;
	*t = tmp;
	return tmp;
}


/* inserts text content to the beginning of lump list
 * returns pointer if success, 0 on error */
struct lump *insert_new_lump(
		struct lump **list, char *txt, int len, enum _hdr_types_t type)
{
	struct lump *tmp;

	tmp = pkg_malloc(sizeof(struct lump));
	if(tmp == 0) {
		ser_error = E_OUT_OF_MEM;
		PKG_MEM_ERROR;
		return 0;
	}
	memset(tmp, 0, sizeof(struct lump));
	tmp->next = *list;
	tmp->type = type;
	tmp->op = LUMP_ADD;
	tmp->u.value = txt;
	tmp->len = len;
	*list = tmp;
	return tmp;
}


/* inserts text content (data lump) immediately after lump pointer
 * returns pointer on success, 0 on error */
struct lump *insert_new_lump_after(
		struct lump *after, char *txt, int len, enum _hdr_types_t type)
{
	struct lump *tmp;

	tmp = pkg_malloc(sizeof(struct lump));
	if(tmp == 0) {
		ser_error = E_OUT_OF_MEM;
		PKG_MEM_ERROR;
		return 0;
	}
	memset(tmp, 0, sizeof(struct lump));
	tmp->after = after->after;
	tmp->type = type;
	tmp->op = LUMP_ADD;
	tmp->u.value = txt;
	tmp->len = len;
	after->after = tmp;
	return tmp;
}


/* inserts a  header/data lump immediately before the lump "before"
 * returns pointer on success, 0 on error */
struct lump *insert_new_lump_before(
		struct lump *before, char *txt, int len, enum _hdr_types_t type)
{
	struct lump *tmp;

	tmp = pkg_malloc(sizeof(struct lump));
	if(tmp == 0) {
		ser_error = E_OUT_OF_MEM;
		PKG_MEM_ERROR;
		return 0;
	}
	memset(tmp, 0, sizeof(struct lump));
	tmp->before = before->before;
	tmp->type = type;
	tmp->op = LUMP_ADD;
	tmp->u.value = txt;
	tmp->len = len;
	before->before = tmp;
	return tmp;
}


/* inserts a subst lump immediately after the lump "after"
 * returns pointer on success, 0 on error */
struct lump *insert_subst_lump_after(
		struct lump *after, enum lump_subst subst, enum _hdr_types_t type)
{
	struct lump *tmp;

	tmp = pkg_malloc(sizeof(struct lump));
	if(tmp == 0) {
		ser_error = E_OUT_OF_MEM;
		PKG_MEM_ERROR;
		return 0;
	}
	memset(tmp, 0, sizeof(struct lump));
	tmp->after = after->after;
	tmp->type = type;
	tmp->op = LUMP_ADD_SUBST;
	tmp->u.subst = subst;
	tmp->len = 0;
	after->after = tmp;
	return tmp;
}


/* inserts a subst lump immediately before the lump "before"
 * returns pointer on success, 0 on error */
struct lump *insert_subst_lump_before(
		struct lump *before, enum lump_subst subst, enum _hdr_types_t type)
{
	struct lump *tmp;

	tmp = pkg_malloc(sizeof(struct lump));
	if(tmp == 0) {
		ser_error = E_OUT_OF_MEM;
		PKG_MEM_ERROR;
		return 0;
	}
	memset(tmp, 0, sizeof(struct lump));
	tmp->before = before->before;
	tmp->type = type;
	tmp->op = LUMP_ADD_SUBST;
	tmp->u.subst = subst;
	tmp->len = 0;
	before->before = tmp;
	return tmp;
}


/* inserts a  cond lump immediately after the lump "after"
 * returns pointer on success, 0 on error */
struct lump *insert_cond_lump_after(
		struct lump *after, enum lump_conditions c, enum _hdr_types_t type)
{
	struct lump *tmp;

	tmp = pkg_malloc(sizeof(struct lump));
	if(tmp == 0) {
		ser_error = E_OUT_OF_MEM;
		PKG_MEM_ERROR;
		return 0;
	}
	memset(tmp, 0, sizeof(struct lump));
	tmp->after = after->after;
	tmp->type = type;
	tmp->op = LUMP_ADD_OPT;
	tmp->u.cond = c;
	tmp->len = 0;
	after->after = tmp;
	return tmp;
}


/* inserts a  conditional lump immediately before the lump "before"
 * returns pointer on success, 0 on error */
struct lump *insert_cond_lump_before(
		struct lump *before, enum lump_conditions c, enum _hdr_types_t type)
{
	struct lump *tmp;

	tmp = pkg_malloc(sizeof(struct lump));
	if(tmp == 0) {
		ser_error = E_OUT_OF_MEM;
		PKG_MEM_ERROR;
		return 0;
	}
	memset(tmp, 0, sizeof(struct lump));
	tmp->before = before->before;
	tmp->type = type;
	tmp->op = LUMP_ADD_OPT;
	tmp->u.cond = c;
	tmp->len = 0;
	before->before = tmp;
	return tmp;
}


/* removes an already existing content with a data lump */
/* WARNING: this function adds the lump either to the msg->add_rm or
 * msg->body_lumps list, depending on the offset being greater than msg->eoh,
 * so msg->eoh must be parsed (parse with HDR_EOH) if you think your lump
 *  might affect the body!! */
struct lump *del_lump(
		struct sip_msg *msg, int offset, int len, enum _hdr_types_t type)
{
	struct lump *tmp;
	struct lump *prev, *t;
	struct lump **list;

	/* extra checks */
	if(offset > msg->len) {
		LM_CRIT("offset exceeds message size (%d > %d)\n", offset, msg->len);
		return 0;
	}
	if(offset + len > msg->len) {
		LM_CRIT("offset + len exceeds message size (%d + %d > %d)\n", offset,
				len, msg->len);
		return 0;
	}
	if(len == 0) {
		LM_WARN("0 len (offset=%d)\n", offset);
	}

	tmp = pkg_malloc(sizeof(struct lump));
	if(tmp == 0) {
		ser_error = E_OUT_OF_MEM;
		PKG_MEM_ERROR;
		return 0;
	}
	memset(tmp, 0, sizeof(struct lump));
	tmp->op = LUMP_DEL;
	tmp->type = type;
	tmp->u.offset = offset;
	tmp->len = len;
	prev = 0;
	/* check to see whether this might be a body lump */
	if((msg->eoh) && (offset > (int)(msg->eoh - msg->buf)))
		list = &msg->body_lumps;
	else
		list = &msg->add_rm;
	for(t = *list; t; prev = t, t = t->next) {
		/* insert it sorted after offset */
		if(((t->op == LUMP_DEL) || (t->op == LUMP_NOP))
				&& (t->u.offset > offset))
			break;
	}
	tmp->next = t;
	if(prev)
		prev->next = tmp;
	else
		*list = tmp;
	return tmp;
}


/* add an anchor
 * WARNING: this function adds the lump either to the msg->add_rm or
 * msg->body_lumps list, depending on the offset being greater than msg->eoh,
 * so msg->eoh must be parsed (parse with HDR_EOH) if you think your lump
 *  might affect the body!! */
struct lump *anchor_lump(
		struct sip_msg *msg, int offset, int len, enum _hdr_types_t type)
{
	struct lump *tmp;
	struct lump *prev, *t;
	struct lump **list;

	/* extra checks */
	if(offset > msg->len) {
		LM_CRIT("offset exceeds message size (%d > %d)\n", offset, msg->len);
		return 0;
	}
	if(len) {
		LM_WARN("len !=0 (%d)\n", len);
		if(offset + len > msg->len)
			LM_WARN("offset + len exceeds message size (%d + %d > %d)\n",
					offset, len, msg->len);
	}

	tmp = pkg_malloc(sizeof(struct lump));
	if(tmp == 0) {
		ser_error = E_OUT_OF_MEM;
		PKG_MEM_ERROR;
		return 0;
	}
	memset(tmp, 0, sizeof(struct lump));
	tmp->op = LUMP_NOP;
	tmp->type = type;
	tmp->u.offset = offset;
	tmp->len = len;
	prev = 0;
	/* check to see whether this might be a body lump */
	if((msg->eoh) && (offset > (int)(msg->eoh - msg->buf)))
		list = &msg->body_lumps;
	else
		list = &msg->add_rm;

	for(t = *list; t; prev = t, t = t->next) {
		/* insert it sorted after offset */
		if(((t->op == LUMP_DEL) || (t->op == LUMP_NOP))
				&& (t->u.offset > offset))
			break;
	}
	tmp->next = t;

	if(prev)
		prev->next = tmp;
	else
		*list = tmp;
	return tmp;
}

/* add an anchor
 * Similar to anchor_lump() but this function checks whether or not a lump
 * has already been added to the same position. If an existing lump is found
 * then it is returned without adding a new one and is_ref is set to 1.
 *
 * WARNING: this function adds the lump either to the msg->add_rm or
 * msg->body_lumps list, depending on the offset being greater than msg->eoh,
 * so msg->eoh must be parsed (parse with HDR_EOH) if you think your lump
 *  might affect the body!! */
struct lump *anchor_lump2(struct sip_msg *msg, int offset, int len,
		enum _hdr_types_t type, int *is_ref)
{
	struct lump *tmp;
	struct lump *prev, *t;
	struct lump **list;

	/* extra checks */
	if(offset > msg->len) {
		LM_CRIT("offset exceeds message size (%d > %d)\n", offset, msg->len);
		return 0;
	}
	if(len) {
		LM_WARN("len !=0 (%d)\n", len);
		if(offset + len > msg->len)
			LM_WARN("offset + len exceeds message size (%d + %d > %d)\n",
					offset, len, msg->len);
	}

	prev = 0;
	/* check to see whether this might be a body lump */
	if((msg->eoh) && (offset > (int)(msg->eoh - msg->buf)))
		list = &msg->body_lumps;
	else
		list = &msg->add_rm;

	for(t = *list; t; prev = t, t = t->next) {
		/* insert it sorted after offset */
		if(((t->op == LUMP_DEL) || (t->op == LUMP_NOP))
				&& (t->u.offset >= offset))
			break;
	}
	if(t && (t->u.offset == offset)) {
		/* A lump with the same offset is found */
		*is_ref = 1;
		return t;
	}

	tmp = pkg_malloc(sizeof(struct lump));
	if(tmp == 0) {
		ser_error = E_OUT_OF_MEM;
		PKG_MEM_ERROR;
		return 0;
	}
	memset(tmp, 0, sizeof(struct lump));
	tmp->op = LUMP_NOP;
	tmp->type = type;
	tmp->u.offset = offset;
	tmp->len = len;

	tmp->next = t;

	if(prev)
		prev->next = tmp;
	else
		*list = tmp;

	*is_ref = 0;
	return tmp;
}


/**
 * free lump content
 */
void free_lump(struct lump *lmp)
{
	if(lmp && (lmp->op == LUMP_ADD)) {
		if(lmp->u.value) {
			if(lmp->flags & LUMPFLAG_SHMEM) {
				LM_CRIT("non free-able lump: %p flags=%x\n", lmp, lmp->flags);
				abort();
			} else if(!(lmp->flags & LUMPFLAG_DUPED)) {
				pkg_free(lmp->u.value);
				lmp->u.value = 0;
				lmp->len = 0;
			}
		}
	}
}


void free_lump_list(struct lump *l)
{
	struct lump *t, *r, *foo, *crt;
	t = l;
	while(t) {
		crt = t;
		t = t->next;
		/*
		dangerous recursive clean
		if (crt->before) free_lump_list(crt->before);
		if (crt->after)  free_lump_list(crt->after);
	*/
		/* no more recursion, clean after and before and that's it */
		r = crt->before;
		while(r) {
			foo = r;
			r = r->before;
			free_lump(foo);
			pkg_free(foo);
		}
		r = crt->after;
		while(r) {
			foo = r;
			r = r->after;
			free_lump(foo);
			pkg_free(foo);
		}

		/*clean current elem*/
		free_lump(crt);
		pkg_free(crt);
	}
}

/* free (shallow-ly) a lump and its after/before lists */
static void free_shallow_lump(struct lump *l)
{
	struct lump *r, *foo;

	r = l->before;
	while(r) {
		foo = r;
		r = r->before;
		pkg_free(foo);
	}
	r = l->after;
	while(r) {
		foo = r;
		r = r->after;
		pkg_free(foo);
	}
	pkg_free(l);
}

/* duplicate (shallow-ly) a lump list into pkg memory */
static struct lump *dup_lump_list_r(
		struct lump *l, enum lump_dir dir, int *error)
{
	int deep_error;
	struct lump *new_lump;

	deep_error = 0; /* optimist: assume success in recursion */
	/* if at list end, terminate recursion successfully */
	if(!l) {
		*error = 0;
		return 0;
	}
	/* otherwise duplicate current element */
	new_lump = pkg_malloc(sizeof(struct lump));
	if(!new_lump) {
		ser_error = E_OUT_OF_MEM;
		PKG_MEM_ERROR;
		*error = 1;
		return 0;
	}

	memcpy(new_lump, l, sizeof(struct lump));
	new_lump->flags |= LUMPFLAG_DUPED;
	new_lump->next = new_lump->before = new_lump->after = 0;

	switch(dir) {
		case LD_NEXT:
			new_lump->before =
					dup_lump_list_r(l->before, LD_BEFORE, &deep_error);
			if(deep_error)
				goto deeperror;
			new_lump->after = dup_lump_list_r(l->after, LD_AFTER, &deep_error);
			if(deep_error)
				goto deeperror;
			new_lump->next = dup_lump_list_r(l->next, LD_NEXT, &deep_error);
			break;
		case LD_BEFORE:
			new_lump->before =
					dup_lump_list_r(l->before, LD_BEFORE, &deep_error);
			break;
		case LD_AFTER:
			new_lump->after = dup_lump_list_r(l->after, LD_AFTER, &deep_error);
			break;
		default:
			LM_CRIT("unknown dir: %d\n", dir);
			deep_error = 1;
	}
	if(deep_error)
		goto deeperror;

	*error = 0;
	return new_lump;

deeperror:
	LM_ERR("out of mem\n");
	free_shallow_lump(new_lump);
	*error = 1;
	return 0;
}


/* shallow pkg copy of a lump list
 *
 * if either original list empty or error occur returns, 0
 * is returned, pointer to the copy otherwise
 */
struct lump *dup_lump_list(struct lump *l)
{
	int deep_error;

	deep_error = 0;
	return dup_lump_list_r(l, LD_NEXT, &deep_error);
}


void free_duped_lump_list(struct lump *l)
{
	struct lump *r, *foo, *crt;
	while(l) {
		crt = l;
		l = l->next;

		r = crt->before;
		while(r) {
			foo = r;
			r = r->before;
			/* (+): if a new item was introduced to the shallow-ly
			 * duped list, remove it completely, preserve it
			 * otherwise (it is still referred by original list)
			 */
			if(!(foo->flags & LUMPFLAG_DUPED))
				free_lump(foo);
			pkg_free(foo);
		}
		r = crt->after;
		while(r) {
			foo = r;
			r = r->after;
			if(!(foo->flags & LUMPFLAG_DUPED)) /* (+) ... see above */
				free_lump(foo);
			pkg_free(foo);
		}

		/*clean current elem*/
		if(!(crt->flags & LUMPFLAG_DUPED)) /* (+) ... see above */
			free_lump(crt);
		pkg_free(crt);
	}
}


/* duplicate (deep) a lump list into pkg memory */
static struct lump *copy_lump_list_r(
		struct lump *l, enum lump_dir dir, int *error)
{
	int deep_error;
	struct lump *new_lump;

	deep_error = 0; /* optimist: assume success in recursion */
	/* if at list end, terminate recursion successfully */
	if(!l) {
		*error = 0;
		return 0;
	}
	/* otherwise duplicate current element */
	new_lump = pkg_malloc(sizeof(struct lump));
	if(!new_lump) {
		ser_error = E_OUT_OF_MEM;
		PKG_MEM_ERROR;
		*error = 1;
		return 0;
	}

	memcpy(new_lump, l, sizeof(struct lump));
	/* the copy and its value are in pkg memory and its own, also when the
	 * original is the one of a transaction in shared memory */
	new_lump->flags &= ~(LUMPFLAG_SHMEM | LUMPFLAG_DUPED);
	new_lump->next = new_lump->before = new_lump->after = 0;
	if(l->op == LUMP_ADD) {
		if(l->u.value != NULL) {
			/* duplicate value */
			new_lump->u.value = (char *)pkg_malloc(l->len + 1);
			if(new_lump->u.value == NULL) {
				pkg_free(new_lump);
				ser_error = E_OUT_OF_MEM;
				PKG_MEM_ERROR;
				*error = 1;
				return 0;
			}
			new_lump->len = l->len;
			memcpy(new_lump->u.value, l->u.value, l->len);
			new_lump->u.value[new_lump->len] = '\0';
		}
	}

	switch(dir) {
		case LD_NEXT:
			new_lump->before =
					copy_lump_list_r(l->before, LD_BEFORE, &deep_error);
			if(deep_error)
				goto deeperror;
			new_lump->after = copy_lump_list_r(l->after, LD_AFTER, &deep_error);
			if(deep_error)
				goto deeperror;
			new_lump->next = copy_lump_list_r(l->next, LD_NEXT, &deep_error);
			break;
		case LD_BEFORE:
			new_lump->before =
					copy_lump_list_r(l->before, LD_BEFORE, &deep_error);
			break;
		case LD_AFTER:
			new_lump->after = copy_lump_list_r(l->after, LD_AFTER, &deep_error);
			break;
		default:
			LM_CRIT("unknown dir: %d\n", dir);
			deep_error = 1;
	}
	if(deep_error)
		goto deeperror;

	*error = 0;
	return new_lump;

deeperror:
	LM_ERR("out of mem\n");
	free_lump_list(new_lump);
	*error = 1;
	return 0;
}


/* deep pkg copy of a lump list
 *
 * if either original list empty or error occur returns, 0
 * is returned, pointer to the copy otherwise
 */
struct lump *copy_lump_list(struct lump *l)
{
	int deep_error;

	deep_error = 0;
	return copy_lump_list_r(l, LD_NEXT, &deep_error);
}

void del_nonshm_lump(struct lump **lump_list)
{
	struct lump *r, *foo, *crt, **prev, *prev_r;

	prev = lump_list;
	crt = *lump_list;

	while(crt) {
		if(!(crt->flags & LUMPFLAG_SHMEM)) {
			/* unlink it */
			foo = crt;
			crt = crt->next;
			foo->next = 0;
			/* update the 'next' link of the previous lump */
			*prev = crt;
			/* entire before/after list must be removed */
			free_lump_list(foo);
		} else {
			/* check on before and prev list for non-shmem lumps */
			r = crt->after;
			prev_r = crt;
			while(r) {
				foo = r;
				r = r->after;
				if(!(foo->flags & LUMPFLAG_SHMEM)) {
					prev_r->after = r;
					free_lump(foo);
					pkg_free(foo);
				} else {
					prev_r = foo;
				}
			}
			/* before */
			r = crt->before;
			prev_r = crt;
			while(r) {
				foo = r;
				r = r->before;
				if(!(foo->flags & LUMPFLAG_SHMEM)) {
					prev_r->before = r;
					free_lump(foo);
					pkg_free(foo);
				} else {
					prev_r = foo;
				}
			}
			/* go to next lump */
			prev = &(crt->next);
			crt = crt->next;
		}
	}
}

unsigned int count_applied_lumps(struct lump *ll, int type)
{
	unsigned int n = 0;
	struct lump *l = 0;

	for(l = ll; l; l = l->next) {
		if(l->op == LUMP_NOP && l->type == type) {
			if(l->after && l->after->op == LUMP_ADD_OPT) {
				if(LUMP_IS_COND_TRUE(l->after)) {
					n++;
				}
			} else {
				n++;
			}
		}
	}
	return n;
}

/**
 * remove a lump in a root list
 * - it doesn't look for lumps added as before/after rule
 * - destroys the entire lump, with associated before/after rules
 */
int remove_lump(sip_msg_t *msg, struct lump *l)
{
	struct lump *t = NULL;
	struct lump *prev = NULL;
	struct lump **list = NULL;

	list = &msg->add_rm;
	for(t = *list; t; prev = t, t = t->next) {
		if(t == l)
			break;
	}
	if(t == NULL) {
		list = &msg->body_lumps;
		for(t = *list; t; prev = t, t = t->next) {
			if(t == l)
				break;
		}
	}
	if(t != NULL) {
		if(prev == NULL) {
			*list = t->next;
		} else {
			prev->next = t->next;
		}
		/* detach and free all its content */
		t->next = NULL;
		free_lump_list(t);
		return 1;
	}
	return 0;
}

/**
 *
 */
int sr_hdr_add(sip_msg_t *msg, str *sname, str *sbody)
{
	struct lump *anchor;
	str h;

	if(parse_headers(msg, HDR_EOH_F, 0) < 0 || msg->last_header == 0) {
		LM_ERR("failed to parse headers\n");
		return -1;
	}
	h.len = sname->len + 2 + sbody->len + CRLF_LEN;
	h.s = (char *)pkg_malloc(h.len + 1);
	if(h.s == 0) {
		ser_error = E_OUT_OF_MEM;
		PKG_MEM_ERROR;
		return -1;
	}
	anchor = anchor_lump(msg,
			msg->last_header->name.s + msg->last_header->len - msg->buf, 0, 0);
	if(anchor == 0) {
		LM_ERR("cannot get the anchor\n");
		pkg_free(h.s);
		return -1;
	}
	memcpy(h.s, sname->s, sname->len);
	memcpy(h.s + sname->len, ": ", 2);
	memcpy(h.s + sname->len + 2, sbody->s, sbody->len);
	memcpy(h.s + sname->len + 2 + sbody->len, CRLF, CRLF_LEN);
	h.s[h.len] = '\0';
	if(insert_new_lump_after(anchor, h.s, h.len, 0) == 0) {
		LM_ERR("cannot insert lump\n");
		pkg_free(h.s);
		return -1;
	}
	LM_DBG("added new header (%d) [%s]\n", h.len, h.s);
	return 0;
}

/**
 *
 */
int sr_hdr_add_zz(sip_msg_t *msg, char *hname, char *hbody)
{
	str sname;
	str sbody;

	sname.s = hname;
	sname.len = strlen(sname.s);
	sbody.s = hbody;
	sbody.len = strlen(sbody.s);

	return sr_hdr_add(msg, &sname, &sbody);
}

/**
 *
 */
int sr_hdr_add_zs(sip_msg_t *msg, char *hname, str *sbody)
{
	str sname;

	sname.s = hname;
	sname.len = strlen(sname.s);

	return sr_hdr_add(msg, &sname, sbody);
}

/**
 *
 */
hdr_field_t *sr_hdr_get_z(sip_msg_t *msg, char *hname)
{
	hdr_field_t *hf;
	str sname;

	sname.s = hname;
	sname.len = strlen(sname.s);

	for(hf = msg->headers; hf; hf = hf->next) {
		if(hf->name.len == sname.len
				&& strncasecmp(hf->name.s, sname.s, sname.len) == 0) {
			return hf;
		}
	}
	return NULL;
}

/**
 *
 */
int sr_hdr_del_z(sip_msg_t *msg, char *hname)
{
	hdr_field_t *hf;
	struct lump *l;
	str sname;

	sname.s = hname;
	sname.len = strlen(sname.s);

	for(hf = msg->headers; hf; hf = hf->next) {
		if(hf->name.len == sname.len
				&& strncasecmp(hf->name.s, sname.s, sname.len) == 0) {
			l = del_lump(msg, hf->name.s - msg->buf, hf->len, 0);
			if(l == 0) {
				LM_ERR("unable to delete cookie header\n");
				return -1;
			}
			return 0;
		}
	}
	return 0;
}
