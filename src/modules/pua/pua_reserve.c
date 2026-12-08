/*
 * pua module - presence user agent module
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

#include <string.h>

#include "../../core/dprint.h"
#include "../../core/locking.h"
#include "../../core/mem/shm_mem.h"
#include "pua_reserve.h"

struct pua_resv
{
	pua_resv_key_t key;
	void *queued;
	struct pua_resv *next;
};

static struct
{
	gen_lock_t lock;
	struct pua_resv *head;
} *resv_list = NULL;

int pua_resv_init(void)
{
	resv_list = shm_malloc(sizeof(*resv_list));
	if(!resv_list) {
		SHM_MEM_ERROR;
		return -1;
	}
	memset(resv_list, 0, sizeof(*resv_list));
	if(!lock_init(&resv_list->lock)) {
		LM_ERR("cannot initialize the reservation lock\n");
		shm_free(resv_list);
		resv_list = NULL;
		return -1;
	}
	return 0;
}

void pua_resv_destroy(void)
{
	struct pua_resv *e, *next;

	if(!resv_list)
		return;
	for(e = resv_list->head; e; e = next) {
		next = e->next;
		shm_free(e);
	}
	lock_destroy(&resv_list->lock);
	shm_free(resv_list);
	resv_list = NULL;
}

static int key_equal(pua_resv_key_t *a, pua_resv_key_t *b)
{
	int n;

	if(a->kind != b->kind || a->i[0] != b->i[0] || a->i[1] != b->i[1])
		return 0;
	for(n = 0; n < 3; n++) {
		if(a->s[n].len != b->s[n].len)
			return 0;
		if(a->s[n].len && memcmp(a->s[n].s, b->s[n].s, a->s[n].len) != 0)
			return 0;
	}
	return 1;
}

/* the caller holds the lock */
static struct pua_resv *find(pua_resv_key_t *key)
{
	struct pua_resv *e;

	for(e = resv_list->head; e; e = e->next)
		if(key_equal(&e->key, key))
			return e;
	return NULL;
}

int pua_resv_acquire(pua_resv_key_t *key, pua_resv_t **resv)
{
	struct pua_resv *e;
	char *p;
	int n, size;

	lock_get(&resv_list->lock);
	if(find(key)) {
		lock_release(&resv_list->lock);
		return 0;
	}
	size = sizeof(*e);
	for(n = 0; n < 3; n++)
		size += key->s[n].len;
	e = shm_malloc(size);
	if(!e) {
		lock_release(&resv_list->lock);
		SHM_MEM_ERROR;
		return -1;
	}
	memset(e, 0, sizeof(*e));
	e->key = *key;
	p = (char *)(e + 1);
	for(n = 0; n < 3; n++) {
		e->key.s[n].s = p;
		if(key->s[n].len)
			memcpy(p, key->s[n].s, key->s[n].len);
		p += key->s[n].len;
	}
	e->next = resv_list->head;
	resv_list->head = e;
	lock_release(&resv_list->lock);
	*resv = e;
	return 1;
}

int pua_resv_held(pua_resv_key_t *key)
{
	int held;

	if(!resv_list)
		return 0;
	lock_get(&resv_list->lock);
	held = find(key) != NULL;
	lock_release(&resv_list->lock);
	return held;
}

int pua_resv_queue(pua_resv_key_t *key, void *item,
		void (*merge)(void *item, void *previous), void **replaced)
{
	struct pua_resv *e;

	lock_get(&resv_list->lock);
	e = find(key);
	if(!e) {
		lock_release(&resv_list->lock);
		return 0;
	}
	*replaced = e->queued;
	if(merge && e->queued)
		merge(item, e->queued);
	e->queued = item;
	lock_release(&resv_list->lock);
	return 1;
}

void *pua_resv_release(pua_resv_t *resv)
{
	struct pua_resv **e;
	void *queued = NULL;

	if(!resv || !resv_list)
		return NULL;
	lock_get(&resv_list->lock);
	for(e = &resv_list->head; *e; e = &(*e)->next) {
		if(*e == resv) {
			*e = resv->next;
			queued = resv->queued;
			shm_free(resv);
			break;
		}
	}
	lock_release(&resv_list->lock);
	return queued;
}
