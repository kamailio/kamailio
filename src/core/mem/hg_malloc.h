/*
 * hg_malloc - size classes with per-thread caches
 *
 * Copyright (C) 2026 Yury Kirsanov
 *
 * This file is part of Kamailio, a free SIP server.
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */

/* the manager's state stays in hg_malloc.c: the core reaches it through the
 * memory api that its init functions fill (declared in memcore.h), and
 * core.hg_status through hg_shm_status() */

#ifndef _hg_malloc_h_
#define _hg_malloc_h_

#ifdef HG_MALLOC

#ifdef DBG_SR_MEMORY
#define DBG_HG_MALLOC
#endif

#define HG_NCLASSES 21

/* a size class in core.hg_status */
struct hg_class_status
{
	unsigned long cells, pool;
	unsigned int size, blocks, partial, drained, keep;
};

/* the shm figures of core.hg_status */
struct hg_shm_status
{
	unsigned long total, carved, peak, free;
	unsigned long blocks, cut, given_back, runs, run_bytes;
	unsigned long pool_bytes, errors, refused;
	struct hg_class_status cls[HG_NCLASSES];
};

int hg_shm_status(struct hg_shm_status *st);

#endif /* HG_MALLOC */

#endif /* _hg_malloc_h_ */
