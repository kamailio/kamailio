/**
 * Copyright (C) 2025 Daniel-Constantin Mierla (asipto.com)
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
 */

#ifndef _TCP_MTOPS_
#define _TCP_MTOPS_

#include <pthread.h>

#define TLS_RD_MBUF_SZ 65536
#define TLS_WR_MBUF_SZ 65536

/* stack of the threads running TLS reads and writes (modes 1/2): the read
 * keeps TLS_RD_MBUF_SZ + TLS_WR_MBUF_SZ on the stack */
#define KSR_TCPX_THREAD_STACK_SZ (2 * 1024 * 1024)

/* pidx sentinel: the caller runs in PROC_TCP_MAIN (io_wait or a mode 2 pool
 * thread); call exec() in place and skip the relay */
#define KSR_TCPX_MAIN_PIDX (-1)

typedef void (*tcpx_cbe_f)(void *p, int pidx);

/* mode 2: run exec() on the io_wait thread, the owner of the tcp sockets
 * (e.g. setsockopt() on c->s); default: a pool thread */
#define KSR_TCPX_F_IOWAIT (1 << 0)

typedef struct tcpx_task
{
	tcpx_cbe_f exec;
	void *param;
	int flags; /* KSR_TCPX_F_* */
} tcpx_task_t;

typedef struct tcpx_task_result
{
	int code;
	void *data;
} tcpx_task_result_t;

int ksr_tcpx_proc_list_init(void);
int ksr_tcpx_proc_list_prepare(void);
int ksr_tcpx_task_send(tcpx_task_t *task, int pidx);
int ksr_tcpx_task_result_recv(tcpx_task_result_t **rtask, int pidx);
int ksr_tcpx_thread_eresult(tcpx_task_result_t *rtask, int pidx);

unsigned char *ksr_tcpx_thread_wrbuf(int pidx);
int ksr_tcpx_thread_attr_init(pthread_attr_t *attr);

#endif
