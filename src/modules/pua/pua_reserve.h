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

/*
 * Reservations: at most one request in flight per key.
 *
 * The sender takes a reservation before the request goes out and hands it
 * to the reply callback, which releases exactly that entry when the
 * transaction completes (reply, failure reply or timeout). While it is held,
 * a second request for the same key is not sent; for requests that must not
 * be lost an item can be queued on the reservation (the latest one wins) and
 * is handed back to whoever releases it.
 *
 * The registry lives in shared memory and does not depend on the pua storage
 * mode. Never take a hash bucket lock or access the database while holding
 * the registry lock; the functions here never do.
 */

#ifndef _PUA_RESERVE_H_
#define _PUA_RESERVE_H_

#include "../../core/str.h"

#define PUA_RESV_PUBLISH 'P'
#define PUA_RESV_UNSUBSCRIBE 'U'

typedef struct pua_resv pua_resv_t;

typedef struct pua_resv_key
{
	char kind;
	str s[3];
	int i[2];
} pua_resv_key_t;

int pua_resv_init(void);
void pua_resv_destroy(void);

/* returns 1 if reserved (*resv is owned by the caller), 0 if the key is
 * already held, -1 on error */
int pua_resv_acquire(pua_resv_key_t *key, pua_resv_t **resv);

/* returns 1 if the key is held */
int pua_resv_held(pua_resv_key_t *key);

/* store an item on the reservation of key, replacing the previous one that is
 * returned in *replaced; merge (optional) is called with the new and the
 * previous item while the registry lock is held, so it must be quick; returns
 * 1 if stored, 0 if the key is not held (the caller must retry the acquire) */
int pua_resv_queue(pua_resv_key_t *key, void *item,
		void (*merge)(void *item, void *previous), void **replaced);

/* release the reservation and return the item queued on it (or NULL) */
void *pua_resv_release(pua_resv_t *resv);

#endif
