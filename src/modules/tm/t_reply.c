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

/** Defines:
 *           TM_ONREPLY_FINAL_DROP_OK - allows dropping the final reply
 *            from the tm onreply_routes, but comes with a small performance
 *            hit (extra unlock()/lock() for each final reply when an onreply
 *            route is set).
 */

#include <sys/time.h>

#ifdef EXTRA_DEBUG
#include <assert.h>
#endif
#include "../../core/comp_defs.h"
#include "../../core/hash_func.h"
#include "../../core/dprint.h"
#include "../../core/config.h"
#include "../../core/parser/parser_f.h"
#include "../../core/parser/parse_to.h"
#include "../../core/ut.h"
#include "../../core/timer.h"
#include "../../core/error.h"
#include "../../core/action.h"
#include "../../core/script_cb.h"
#include "../../core/dset.h"
#include "../../core/tags.h"
#include "../../core/route.h"
#include "../../core/data_lump.h"
#include "../../core/data_lump_rpl.h"
#include "../../core/usr_avp.h"
#include "../../core/atomic_ops.h" /* membar_write() */
#include "../../core/compiler_opt.h"
#ifdef USE_DST_BLOCKLIST
#include "../../core/dst_blocklist.h"
#endif
#ifdef USE_DNS_FAILOVER
#include "../../core/dns_cache.h"
#include "../../core/cfg_core.h" /* cfg_get(core, core_cfg, use_dns_failover) */
#endif

#include "config.h"
#include "h_table.h"
#include "t_hooks.h"
#include "t_funcs.h"
#include "t_reply.h"
#include "t_cancel.h"
#include "t_msgbuilder.h"
#include "t_lookup.h"
#include "t_fwd.h"
#include "../../core/fix_lumps.h"
#include "../../core/sip_msg_clone.h"
#include "../../core/sr_compat.h"
#include "../../core/receive.h"
#include "../../core/onsend.h"
#include "../../core/kemi.h"
#include "t_stats.h"
#include "uac.h"


#ifdef NO_TM_ONREPLY_FINAL_DROP_OK
#undef TM_ONREPLY_FINAL_DROP_OK
#endif

/* private place where we create to-tags for replies */
/* janakj: made public, I need to access this value to store it in dialogs */
char tm_tags[TOTAG_VALUE_LEN];
/* bogdan: pack tm_tag buffer and len into a str to pass them to
 * build_res_buf_from_sip_req() */
static str tm_tag = {tm_tags, TOTAG_VALUE_LEN};
char *tm_tag_suffix;

/* where to go if there is no positive reply (>=300) */
static int goto_on_failure = 0;
/* where to go if a failure is returned on a branch */
static int goto_on_branch_failure = 0;
/* where to go on receipt of reply */
static int goto_on_reply = 0;
/* where to go on receipt of reply without transaction context */
int goto_on_sl_reply = 0;
extern str on_sl_reply_name;
extern str tm_event_callback;
extern int _tm_evlreq_mode;

extern str _tm_event_callback_lres_sent;

extern unsigned long tm_exec_time_check;

#ifdef USE_DNS_FAILOVER
extern str failover_reply_codes_str;
#endif

/* remap 503 response code to 500 */
extern int tm_remap_503_500;
/* send path and flags in 3xx class reply */
int tm_rich_redirect = 0;

/* control if reply should be relayed
 * when transaction reply status is RPS_PUSHED_AFTER_COMPLETION */
extern int tm_reply_relay_mode;

/* how to deal with winning branch reply selection in failure_route
 * can be overwritten per transaction with t_drop_replies(...)
 * Values:
 * - 0 - all branches are kept (default, and default ser 2.1.x behaviour)
 * - 1 - all branches are discarded
 * - 2 - branches of last step of serial forking are discarded
 * - 3 - all branches are discarded if a new leg of serial forking
 *       is started (default kamailio 1.5.x behaviour)
 */
int failure_reply_mode = 3;

/* responses priority (used by t_pick_branch)
 *  0xx is used only for the initial value (=> should have no chance to be
 *  selected => the highest value); 1xx is not used */
static unsigned short resp_class_prio[] = {
		32000, /* 0-99, special */
		11000, /* 1xx, special, should never be used */
		0,	   /* 2xx, high priority (not used, 2xx are immediately
					 * forwarded and t_pick_branch will never be called if
					 * a 2xx was received) */
		3000,  /* 3xx */
		4000,  /* 4xx */
		5000,  /* 5xx */
		1000   /* 6xx, highest priority */
};

/* How to prioritize faked replies
 * The value will be added to the default prio
 * - 0 disabled
 * - < 0 increase prio
 * - > 0 decrease prio
 */
int faked_reply_prio = 0;


int t_get_reply_totag(struct sip_msg *msg, str *totag)
{
	if(msg == NULL || totag == NULL) {
		return -1;
	}

	calc_crc_suffix(msg, tm_tag_suffix);
	*totag = tm_tag;

	return 1;
}

static int picked_branch = -1;

/*! \brief returns the picked branch */
int t_get_picked_branch(void)
{
	return picked_branch;
}


/* we store the reply_route # in private memory which is
 * then processed during t_relay; we cannot set this value
 * before t_relay creates transaction context or after
 * t_relay when a reply may arrive after we set this
 * value; that's why we do it how we do it, i.e.,
 * *inside*  t_relay using hints stored in private memory
 * before t_relay is called
*/


void t_on_failure(unsigned int go_to)
{
	struct cell *t = get_t();

	/* in REPLY_ROUTE and FAILURE_ROUTE T will be set to current transaction;
	 * in REQUEST_ROUTE T will be set only if the transaction was already
	 * created; if not -> use the static variable */
	if(!t || t == T_UNDEFINED)
		goto_on_failure = go_to;
	else
		t->on_failure = go_to;
}


void t_on_branch_failure(unsigned int go_to)
{
	struct cell *t = get_t();

	/* in REPLY_ROUTE and FAILURE_ROUTE T will be set to current transaction;
	 * in REQUEST_ROUTE T will be set only if the transaction was already
	 * created; if not -> use the static variable */
	if(!t || t == T_UNDEFINED)
		goto_on_branch_failure = go_to;
	else
		t->on_branch_failure = go_to;
}


void t_on_reply(unsigned int go_to)
{
	struct cell *t = get_t();

	/* in REPLY_ROUTE and FAILURE_ROUTE T will be set to current transaction;
	 * in REQUEST_ROUTE T will be set only if the transaction was already
	 * created; if not -> use the static variable */
	if(!t || t == T_UNDEFINED)
		goto_on_reply = go_to;
	else
		t->on_reply = go_to;
}


int get_on_failure()
{
	return goto_on_failure;
}

int get_on_branch_failure()
{
	return goto_on_branch_failure;
}

int get_on_reply()
{
	return goto_on_reply;
}

void tm_init_tags()
{
	init_tags(tm_tags, &tm_tag_suffix, "SER-TM/tags", TM_TAG_SEPARATOR);
}

/* returns 0 if the message was previously acknowledged
 * (i.e., no E2EACK callback is needed) and one if the
 * callback shall be executed */
int unmatched_totag(struct cell *t, struct sip_msg *ack)
{
	struct totag_elem *i;
	str *tag;

	if(parse_headers(ack, HDR_TO_F, 0) == -1 || !ack->to) {
		LM_ERR("To header is invalid\n");
		return 1;
	}
	tag = &get_to(ack)->tag_value;
	i = t->fwded_totags;
	while(i) {
		membar_depends(); /* make sure we don't see some old i content
							(needed on CPUs like Alpha) */
		if(i->tag.len == tag->len && memcmp(i->tag.s, tag->s, tag->len) == 0) {
			LM_DBG("totag for e2e ACK found: %d\n", i->acked);
			/* mark totag as acked and return 1 if this was the first ack
			 * and 0 otherwise */
			return (atomic_get_and_set_int(&i->acked, 1) == 0);
		}
		i = i->next;
	}
	/* surprising: to-tag never sighted before */
	return 1;
}

static inline void update_local_tags(struct cell *trans, struct bookmark *bm,
		char *dst_buffer, char *src_buffer /* to which bm refers */)
{
	if(bm->to_tag_val.s) {
		trans->uas.local_totag.s = bm->to_tag_val.s - src_buffer + dst_buffer;
		trans->uas.local_totag.len = bm->to_tag_val.len;
	}
}


/* append a newly received tag from a 200/INVITE to
 * transaction's set; (only safe if called from within
 * a REPLY_LOCK); it returns 1 if such a to tag already
 * exists
 */
inline static int update_totag_set(struct cell *t, struct sip_msg *ok)
{
	struct totag_elem *i, *n;
	str *tag;
	char *s;

	if(!ok->to || !ok->to->parsed) {
		LM_ERR("to header not parsed\n");
		return 0;
	}
	tag = &get_to(ok)->tag_value;
	if(!tag->s) {
		LM_DBG("no tag in to header\n");
		return 0;
	}

	for(i = t->fwded_totags; i; i = i->next) {
		if(i->tag.len == tag->len && i->tag.s
				&& memcmp(i->tag.s, tag->s, tag->len) == 0) {
			/* to tag already recorded */
			LM_DBG("to-tag retransmission\n");
			return 1;
		}
	}
	/* that's a new to-tag -- record it */
	n = (struct totag_elem *)shm_malloc(sizeof(struct totag_elem));
	s = (char *)shm_malloc(tag->len);
	if(!s || !n) {
		SHM_MEM_ERROR;
		if(n)
			shm_free(n);
		if(s)
			shm_free(s);
		return 0;
	}
	memset(n, 0, sizeof(struct totag_elem));
	memcpy(s, tag->s, tag->len);
	n->tag.s = s;
	n->tag.len = tag->len;
	n->next = t->fwded_totags;
	membar_write(); /* make sure all the changes to n are visible on all cpus
					 * before we update t->fwded_totags. This is needed for
					 * three reasons: the compiler might reorder some of the
					 * writes, the cpu/cache could also reorder them with
					 * respect to the visibility on other cpus
					 * (e.g. some of the changes to n could be visible on
					 * another cpu _after_ seeing t->fwded_totags=n) and
					 * the "readers" (unmatched_tags()) do not use locks and
					 * can be called simultaneously on another cpu.*/
	t->fwded_totags = n;
	LM_DBG("new totag [%.*s]\n", tag->len, tag->s);
	return 0;
}


/*
 * Build an ACK to a negative reply
 */
static char *build_ack(struct sip_msg *rpl, struct cell *trans, int branch,
		unsigned int *ret_len)
{
	str to;

	if(parse_headers(rpl, HDR_TO_F, 0) == -1 || !rpl->to) {
		LM_ERR("cannot generate a HBH ACK if key HFs in reply missing\n");
		return NULL;
	}
	to.s = rpl->to->name.s;
	to.len = rpl->to->len;

	if(cfg_get(tm, tm_cfg, reparse_invite)) {
		/* build the ACK from the INVITE which was sent out */
		return build_local_reparse(
				trans, branch, ret_len, ACK, ACK_LEN, &to, NULL, 0);
	} else {
		/* build the ACK from the reveived INVITE */
		return build_local(trans, branch, ret_len, ACK, ACK_LEN, &to, NULL, 0);
	}
}


/*
 * The function builds an ACK to 200 OK of local transactions, honoring the
 * route set.
 * The destination to which the message should be sent will be returned
 * in the dst parameter.
 * returns 0 on error and a pkg_malloc'ed buffer with length in ret_len
 *  and intended destination in dst on success.
 */
static char *build_local_ack(struct sip_msg *rpl, struct cell *trans,
		int branch, unsigned int *ret_len, struct dest_info *dst)
{
	struct retr_buf *local_ack, *old_lack;

	/* do we have the ACK cache, previously build? */
	if((local_ack = trans->uac[0].local_ack) && local_ack->buffer_len) {
		LM_DBG("reusing ACK retr. buffer.\n");
		*ret_len = local_ack->buffer_len;
		*dst = local_ack->dst;
		return local_ack->buffer;
	}

	/* the ACK will be built (and cached) by the AS (ack_local_uac()) */
	if(trans->flags & T_NO_AUTO_ACK)
		return NULL;

	if(!(local_ack = local_ack_rb(rpl, trans, branch, /*hdrs*/ NULL,
				 /*body*/ NULL))) {
		LM_ERR("failed to build local ACK retransmission buffer (T@%p).\n",
				trans);
		return NULL;
	}

	/* set the new buffer, but only if not already set (concurrent 2xx) */
	/* a memory write barrier is needed to make sure the local_ack
	 * content is fully written, before we try to add it to the transaction
	 * -- andrei */
	membar_write_atomic_op();
	if((old_lack = (struct retr_buf *)atomic_cmpxchg_long(
				(void *)&trans->uac[0].local_ack, 0, (long)local_ack))) {
		/* buffer already set: trash current and use the winning one */
		LM_INFO("concurrent 2xx to local INVITE detected (T@%p).\n", trans);
		free_local_ack(local_ack);
		local_ack = old_lack;
	}

	*ret_len = local_ack->buffer_len;
	*dst = local_ack->dst;
	return local_ack->buffer;
}


inline static void start_final_repl_retr(struct cell *t)
{
	if(unlikely(!is_local(t) && t->uas.request->REQ_METHOD == METHOD_INVITE)) {
		/* crank timers for negative replies */
		if(t->uas.status >= 300) {
			if(start_retr(&t->uas.response) != 0)
				LM_CRIT("BUG: start retr failed for %p\n", &t->uas.response);
			return;
		}
		/* local UAS retransmits too */
		if(t->relayed_reply_branch == -2 && t->uas.status >= 200) {
			/* we retransmit 200/INVs regardless of transport --
			 * even if TCP used, UDP could be used upstream and
			 * loose the 200, which is not retransmitted by proxies
			*/
			if(force_retr(&t->uas.response) != 0)
				LM_CRIT("BUG: force retr failed for %p\n", &t->uas.response);
			return;
		}
	}
}


static int _tm_local_response_sent_evrt = -2;

static int _reply_light(struct cell *trans, char *buf, unsigned int len,
		unsigned int code, char *to_tag, unsigned int to_tag_len, int lock,
		struct bookmark *bm)
{
	struct retr_buf *rb;
	unsigned int buf_len;
	struct cancel_info cancel_data;
	struct tmcb_params onsend_params;
	int rt, backup_rt;
	struct run_act_ctx ctx;
	struct run_act_ctx *bctx;
	struct sip_msg pmsg;
	sr_kemi_eng_t *keng = NULL;
	str evname = str_init("tm:local-response-sent");

	init_cancel_info(&cancel_data);
	if(!buf) {
		LM_ERR("response building failed\n");
		/* determine if there are some branches to be canceled */
		if(is_invite(trans)) {
			prepare_to_cancel(trans, &cancel_data.cancel_bitmap, 0);
		}
		/* and clean-up, including cancellations, if needed */
		goto error;
	}

	if(lock)
		LOCK_REPLIES(trans);
	if(trans->uas.status >= 200) {
		LM_INFO("can't generate %d reply when a final %d was sent out\n", code,
				trans->uas.status);
		goto error2;
	}

	rb = &trans->uas.response;
	rb->rbtype = code;

	trans->uas.status = code;
	if(len <= 0) {
		LM_ERR("invalid new buffer len\n");
		goto error3;
	}
	buf_len = rb->buffer ? len : len + REPLY_OVERBUFFER_LEN;
	rb->buffer = (char *)shm_resize(rb->buffer, buf_len);
	/* puts the reply's buffer to uas.response */
	if(!rb->buffer) {
		LM_ERR("cannot allocate shmem buffer\n");
		goto error3;
	}
	update_local_tags(trans, bm, rb->buffer, buf);

	rb->buffer_len = len;
	memcpy(rb->buffer, buf, len);
	/* needs to be protected too because what timers are set depends
	 * on current transactions status */
	/* t_update_timers_after_sending_reply( rb ); */
	update_reply_stats(code);
	trans->relayed_reply_branch = -2;
	t_stats_rpl_generated();
	t_stats_rpl_sent();
	if(lock)
		UNLOCK_REPLIES(trans);

	/* do UAC cleanup procedures in case we generated
	 * a final answer whereas there are pending UACs */
	if(code >= 200) {
		if(unlikely(is_local(trans))) {
			if(unlikely(has_tran_tmcbs(trans, TMCB_LOCAL_COMPLETED)))
				run_trans_callbacks(
						TMCB_LOCAL_COMPLETED, trans, 0, FAKED_REPLY, code);
		} else {
			if(unlikely(has_tran_tmcbs(trans, TMCB_RESPONSE_READY))) {
				run_trans_callbacks_with_buf(TMCB_RESPONSE_READY, rb,
						trans->uas.request, FAKED_REPLY, TMCB_NONE_F);
			}
		}
		cleanup_uac_timers(trans);
		if(is_invite(trans)) {
			prepare_to_cancel(trans, &cancel_data.cancel_bitmap, 0);
			cancel_data.reason.cause = code;
			cancel_uacs(trans, &cancel_data, F_CANCEL_B_KILL);
		}
		start_final_repl_retr(trans);
	}

	if(code == 100) {
		if(unlikely(has_tran_tmcbs(trans, TMCB_REQUEST_PENDING)))
			run_trans_callbacks_with_buf(TMCB_REQUEST_PENDING, rb,
					trans->uas.request, FAKED_REPLY, TMCB_NONE_F);
	}

	/* send it out */
	/* first check if we managed to resolve topmost Via
	 * -- if not yet, don't try to retransmit
	*/
	/*
	 * response.dst.send_sock might be unset if the process that created
	 * the original transaction has not finished initialising the
	 * retransmission buffer (see t_newtran/ init_rb).
	 * If reply_to_via is set and via contains a host name (and not an ip)
	 * the chances for this increase a lot.
	 */
	if(unlikely(!trans->uas.response.dst.send_sock)) {
		if(unlikely(is_local(trans))) {
			LM_DBG("local transaction reply [code: %u, t-flags: %x"
				   " buf: %.*s ...]\n",
					code, trans->flags, (len > 256) ? 256 : len, buf);
		} else {
			LM_ERR("no resolved dst to send reply to [code: %u, t-flags: %x"
				   " buf: %.*s ...]\n",
					code, trans->flags, (len > 256) ? 256 : len, buf);
		}
	} else {
		if(likely(SEND_PR_BUFFER(rb, buf, len) >= 0)) {
			if(unlikely(code >= 200 && !is_local(trans)
						&& has_tran_tmcbs(trans, TMCB_RESPONSE_OUT))) {
				INIT_TMCB_ONSEND_PARAMS(onsend_params, trans->uas.request,
						FAKED_REPLY, rb, &rb->dst, buf, len, TMCB_LOCAL_F,
						rb->branch, code);
				run_trans_callbacks_off_params(
						TMCB_RESPONSE_OUT, trans, &onsend_params);
			}
			if(unlikely(has_tran_tmcbs(trans, TMCB_RESPONSE_SENT))) {
				INIT_TMCB_ONSEND_PARAMS(onsend_params, trans->uas.request,
						FAKED_REPLY, rb, &rb->dst, buf, len, TMCB_LOCAL_F,
						rb->branch, code);
				run_trans_callbacks_off_params(
						TMCB_RESPONSE_SENT, trans, &onsend_params);
			}

			if(_tm_event_callback_lres_sent.len > 0
					&& _tm_event_callback_lres_sent.s != NULL) {
				keng = sr_kemi_eng_get();
			}
			rt = -1;
			if(likely(keng == NULL)) {
				if(_tm_local_response_sent_evrt == -2) {
					rt = route_lookup(&event_rt, "tm:local-response");
					if(rt < 0) {
						_tm_local_response_sent_evrt = -1;
					} else {
						_tm_local_response_sent_evrt = rt;
					}
				} else {
					rt = _tm_local_response_sent_evrt;
				}
			}
			if((rt >= 0 && event_rt.rlist[rt] != NULL) || (keng != NULL)
					|| sr_event_enabled(SREV_SIP_REPLY_OUT)) {
				if(likely(build_sip_msg_from_buf(&pmsg, buf, len, inc_msg_no())
						   == 0)) {
					struct onsend_info onsnd_info;

					onsnd_info.to = &(trans->uas.response.dst.to);
					onsnd_info.send_sock = trans->uas.response.dst.send_sock;
					onsnd_info.buf = buf;
					onsnd_info.len = len;

					if(sr_event_enabled(SREV_SIP_REPLY_OUT)) {
						sr_event_param_t evp;
						memset(&evp, 0, sizeof(sr_event_param_t));
						evp.obuf.s = buf;
						evp.obuf.len = len;
						evp.rcv = &trans->uas.request->rcv;
						evp.dst = &trans->uas.response.dst;
						evp.req = trans->uas.request;
						evp.rpl = &pmsg;
						evp.rplcode = code;
						evp.mode = 2;
						sr_event_exec(SREV_SIP_REPLY_OUT, &evp);
					}

					p_onsend = &onsnd_info;
					backup_rt = get_route_type();
					set_route_type(LOCAL_ROUTE);
					init_run_actions_ctx(&ctx);
					if(rt >= 0 && event_rt.rlist[rt] != NULL) {
						run_top_route(event_rt.rlist[rt], &pmsg, 0);
					} else if(keng != NULL) {
						bctx = sr_kemi_act_ctx_get();
						sr_kemi_act_ctx_set(&ctx);
						(void)sr_kemi_route(keng, &pmsg, EVENT_ROUTE,
								&_tm_event_callback_lres_sent, &evname);
						sr_kemi_act_ctx_set(bctx);
					}
					set_route_type(backup_rt);
					p_onsend = 0;

					free_sip_msg(&pmsg);
				} else {
					LM_ERR("failed to build sip msg structure\n");
				}
			}
		}
		LM_DBG("reply sent out - buf=%p: %.20s... shmem=%p: %.20s\n", buf, buf,
				rb->buffer, rb->buffer);
	}
	if(code >= 200) {
		/* start wait timer after finishing with t so that this function can
		 * be safely called from a fr_timer which allows quick timer dels
		 * (timer_allow_del()) (there's no chance of having the wait handler
		 *  executed while we still need t) --andrei */
		put_on_wait(trans);

		/* mark the request with final reply flag */
		if(trans->uas.request != NULL) {
			trans->uas.request->msg_flags |= FL_FINAL_REPLY;
		}
	}
	pkg_free(buf);
	LM_DBG("finished\n");
	return 1;

error3:
	prepare_to_cancel(trans, &cancel_data.cancel_bitmap, 0);
error2:
	if(lock)
		UNLOCK_REPLIES(trans);
	pkg_free(buf);
error:
	/* do UAC cleanup */
	cleanup_uac_timers(trans);
	if(is_invite(trans) && cancel_data.cancel_bitmap)
		cancel_uacs(trans, &cancel_data, F_CANCEL_B_KILL);
	/* we did not succeed -- put the transaction on wait */
	put_on_wait(trans);
	return -1;
}


/* send a UAS reply
 * returns 1 if everything was OK or -1 for error
 */
static int _reply(struct cell *trans, struct sip_msg *p_msg, unsigned int code,
		str *reason, int lock)
{
	unsigned int len;
	char *buf, *dset;
	struct bookmark bm;
	int dset_len;

	if(code >= 200)
		set_kr(REQ_RPLD);
	/* compute the buffer in private memory prior to entering lock;
	 * create to-tag if needed */

	/* if that is a redirection message, dump current message set to it */
	if(code >= 300 && code < 400) {
		dset = print_dset(p_msg, &dset_len, tm_rich_redirect);
		if(dset) {
			add_lump_rpl(p_msg, dset, dset_len, LUMP_RPL_HDR);
		}
	}

	if(code >= 180 && p_msg->to
			&& (get_to(p_msg)->tag_value.s == 0
					|| get_to(p_msg)->tag_value.len == 0)) {
		calc_crc_suffix(p_msg, tm_tag_suffix);
		buf = build_res_buf_from_sip_req(
				code, reason, &tm_tag, p_msg, &len, &bm);
		return _reply_light(
				trans, buf, len, code, tm_tag.s, TOTAG_VALUE_LEN, lock, &bm);
	} else {
		buf = build_res_buf_from_sip_req(
				code, reason, 0 /*no to-tag*/, p_msg, &len, &bm);
		return _reply_light(
				trans, buf, len, code, 0, 0, /* no to-tag */ lock, &bm);
	}
}

/**
 * structure to backup attributes for faked env
 */
typedef struct tm_faked_env
{
	int backup_route_type;
	struct cell *backup_t;
	int backup_branch;
	msg_ctx_id_t ctxid;
	avp_list_t *backup_user_from;
	avp_list_t *backup_user_to;
	avp_list_t *backup_domain_from;
	avp_list_t *backup_domain_to;
	avp_list_t *backup_uri_from;
	avp_list_t *backup_uri_to;
	sr_xavp_t **backup_xavps;
	sr_xavp_t **backup_xavus;
	sr_xavp_t **backup_xavis;
	struct socket_info *backup_si;
	struct lump *backup_add_rm;
	struct lump *backup_body_lumps;
	struct lump_rpl *backup_reply_lump;
} tm_faked_env_t;

#define TM_FAKED_ENV_SIZE 8
/**
 * stack of faked environments
 */
static tm_faked_env_t _tm_faked_env[TM_FAKED_ENV_SIZE];
static int _tm_faked_env_idx = -1;

/** create or restore a "fake environment" for running a failure_route,
 * OR an "async environment" depending on is_async_value (0=std failure-faked, 1=async)
 * if msg is set -> it will fake the env. vars conforming with the msg; if NULL
 * the env. will be restored to original.
 * Side-effect: mark_ruri_consumed() for faked env only.
 */
int faked_env(struct cell *t, struct sip_msg *msg, int is_async_env)
{
	if(msg) {
		if(_tm_faked_env_idx + 1 >= TM_FAKED_ENV_SIZE) {
			LM_ERR("too many faked environments on stack\n");
			return -1;
		}
		_tm_faked_env_idx++;
		/* remember we are back in request processing, but process
		 * a shmem-ed replica of the request; advertise it in route type;
		 * for example t_reply needs to know that
		 */
		_tm_faked_env[_tm_faked_env_idx].backup_route_type = get_route_type();

		if(is_async_env) {
			set_route_type(t->async_backup.backup_route);
			if(t->async_backup.ruri_new) {
				ruri_mark_new();
			}
		} else {
			set_route_type(FAILURE_ROUTE);
			/* don't bother backing up ruri state, since failure route
			 * is called either on reply or on timer and in both cases
			 * the ruri should not be used again for forking */
			ruri_mark_consumed(); /* in failure route we assume ruri
									* should not be used again for forking */
		}
		/* also, tm actions look in beginning whether transaction is
		 * set -- whether we are called from a reply-processing
		 * or a timer process, we need to set current transaction;
		 * otherwise the actions would attempt to look the transaction
		 * up (unnecessary overhead, refcounting)
		 */

		/* backup */
		_tm_faked_env[_tm_faked_env_idx].backup_t = get_t();
		_tm_faked_env[_tm_faked_env_idx].backup_branch = get_t_branch();
		_tm_faked_env[_tm_faked_env_idx].ctxid.msgid = tm_global_ctx_id.msgid;
		_tm_faked_env[_tm_faked_env_idx].ctxid.pid = tm_global_ctx_id.pid;
		/* fake transaction and message id */
		tm_global_ctx_id.msgid = msg->id;
		tm_global_ctx_id.pid = msg->pid;

		if(is_async_env) {
			set_t(t, t->async_backup.backup_branch);
		} else {
			set_t(t, T_BR_UNDEFINED);
		}

		/* make available the avp list from transaction */
		_tm_faked_env[_tm_faked_env_idx].backup_uri_from =
				set_avp_list(AVP_TRACK_FROM | AVP_CLASS_URI, &t->uri_avps_from);
		_tm_faked_env[_tm_faked_env_idx].backup_uri_to =
				set_avp_list(AVP_TRACK_TO | AVP_CLASS_URI, &t->uri_avps_to);
		_tm_faked_env[_tm_faked_env_idx].backup_user_from = set_avp_list(
				AVP_TRACK_FROM | AVP_CLASS_USER, &t->user_avps_from);
		_tm_faked_env[_tm_faked_env_idx].backup_user_to =
				set_avp_list(AVP_TRACK_TO | AVP_CLASS_USER, &t->user_avps_to);
		_tm_faked_env[_tm_faked_env_idx].backup_domain_from = set_avp_list(
				AVP_TRACK_FROM | AVP_CLASS_DOMAIN, &t->domain_avps_from);
		_tm_faked_env[_tm_faked_env_idx].backup_domain_to = set_avp_list(
				AVP_TRACK_TO | AVP_CLASS_DOMAIN, &t->domain_avps_to);
		_tm_faked_env[_tm_faked_env_idx].backup_xavps =
				xavp_set_list(&t->xavps_list);
		_tm_faked_env[_tm_faked_env_idx].backup_xavus =
				xavu_set_list(&t->xavus_list);
		_tm_faked_env[_tm_faked_env_idx].backup_xavis =
				xavi_set_list(&t->xavis_list);
		/* set default send address to the saved value */
		_tm_faked_env[_tm_faked_env_idx].backup_si = bind_address;
		bind_address = t->uac[0].request.dst.send_sock;
		/* backup lump lists */
		_tm_faked_env[_tm_faked_env_idx].backup_add_rm = t->uas.request->add_rm;
		_tm_faked_env[_tm_faked_env_idx].backup_body_lumps =
				t->uas.request->body_lumps;
		_tm_faked_env[_tm_faked_env_idx].backup_reply_lump =
				t->uas.request->reply_lump;
	} else {
		if(_tm_faked_env_idx < 0) {
			LM_ERR("no faked environments on stack\n");
			return -1;
		}
		/* restore original environment */
		set_t(_tm_faked_env[_tm_faked_env_idx].backup_t,
				_tm_faked_env[_tm_faked_env_idx].backup_branch);
		tm_global_ctx_id.msgid = _tm_faked_env[_tm_faked_env_idx].ctxid.msgid;
		tm_global_ctx_id.pid = _tm_faked_env[_tm_faked_env_idx].ctxid.pid;
		set_route_type(_tm_faked_env[_tm_faked_env_idx].backup_route_type);
		/* restore original avp list */
		set_avp_list(AVP_TRACK_FROM | AVP_CLASS_USER,
				_tm_faked_env[_tm_faked_env_idx].backup_user_from);
		set_avp_list(AVP_TRACK_TO | AVP_CLASS_USER,
				_tm_faked_env[_tm_faked_env_idx].backup_user_to);
		set_avp_list(AVP_TRACK_FROM | AVP_CLASS_DOMAIN,
				_tm_faked_env[_tm_faked_env_idx].backup_domain_from);
		set_avp_list(AVP_TRACK_TO | AVP_CLASS_DOMAIN,
				_tm_faked_env[_tm_faked_env_idx].backup_domain_to);
		set_avp_list(AVP_TRACK_FROM | AVP_CLASS_URI,
				_tm_faked_env[_tm_faked_env_idx].backup_uri_from);
		set_avp_list(AVP_TRACK_TO | AVP_CLASS_URI,
				_tm_faked_env[_tm_faked_env_idx].backup_uri_to);
		xavp_set_list(_tm_faked_env[_tm_faked_env_idx].backup_xavps);
		xavu_set_list(_tm_faked_env[_tm_faked_env_idx].backup_xavus);
		xavi_set_list(_tm_faked_env[_tm_faked_env_idx].backup_xavis);
		bind_address = _tm_faked_env[_tm_faked_env_idx].backup_si;
		/* restore lump lists */
		if(t != NULL) {
			t->uas.request->add_rm =
					_tm_faked_env[_tm_faked_env_idx].backup_add_rm;
			t->uas.request->body_lumps =
					_tm_faked_env[_tm_faked_env_idx].backup_body_lumps;
			t->uas.request->reply_lump =
					_tm_faked_env[_tm_faked_env_idx].backup_reply_lump;
		}
		_tm_faked_env_idx--;
	}
	return 0;
}

/**
 * helper function to clone back to pkg fields that can change in fake_req
 */
int fake_req_clone_str_helper(str *src, str *dst, char *txt)
{
	/* src string can change -- make a private copy */
	if(src->s != 0 && src->len != 0) {
		dst->s = pkg_malloc(src->len + 1);
		if(!dst->s) {
			PKG_MEM_ERROR;
			return -1;
		}
		dst->len = src->len;
		memcpy(dst->s, src->s, dst->len);
		dst->s[dst->len] = 0;
	} else {
		/* in case src->len==0, but src->s!=0 (extra safety) */
		dst->s = 0;
	}
	return 0;
}

/**
 * fake a private sip message using transaction's shared memory message
 */
struct sip_msg *fake_req(struct sip_msg *shmem_msg, int extra_flags,
		struct ua_client *uac, int *len)
{
	struct sip_msg *faked_req;
	/* make a clone so eventual new parsed headers in pkg are not visible
	 * to other processes -- other attributes should be already parsed,
	 * available in the req structure and propagated by cloning */
	faked_req = sip_msg_shm_clone(shmem_msg, len, 1);
	if(faked_req == NULL) {
		LM_ERR("failed to clone the request\n");
		return NULL;
	}

	/* if we set msg_id to something different from current's message
	 * id, the first t_fork will properly clean new branch URIs */
	faked_req->id = shmem_msg->id - 1;
	/* msg->parsed_uri_ok must be reset since msg_parsed_uri is
	 * not cloned (and cannot be cloned) */
	faked_req->parsed_uri_ok = 0;

	faked_req->msg_flags |= extra_flags; /* set the extra tm flags */

	/* path_vec was cloned in shm and can change -- make a private copy */
	if(fake_req_clone_str_helper(
			   &shmem_msg->path_vec, &faked_req->path_vec, "path_vec")
			< 0) {
		goto error00;
	}
	/* dst_uri was cloned in shm and can change -- make a private copy */
	if(fake_req_clone_str_helper(
			   &shmem_msg->dst_uri, &faked_req->dst_uri, "dst_uri")
			< 0) {
		goto error01;
	}
	/* new_uri was cloned in shm and can change -- make a private copy */
	if(fake_req_clone_str_helper(
			   &shmem_msg->new_uri, &faked_req->new_uri, "new_uri")
			< 0) {
		goto error02;
	}

	if(uac)
		setbflagsval(0, uac->branch_flags);
	else
		setbflagsval(0, 0);

	return faked_req;

error02:
	if(faked_req->dst_uri.s) {
		pkg_free(faked_req->dst_uri.s);
		faked_req->dst_uri.s = 0;
		faked_req->dst_uri.len = 0;
	}
error01:
	if(faked_req->path_vec.s) {
		pkg_free(faked_req->path_vec.s);
		faked_req->path_vec.s = 0;
		faked_req->path_vec.len = 0;
	}
error00:
	shm_free(faked_req);
	return NULL;
}

void free_faked_req(struct sip_msg *faked_req, int len)
{
	struct hdr_field *hdr;
	void *mstart = faked_req;
	void *mend = ((char *)faked_req) + len;

	reset_new_uri(faked_req);
	reset_dst_uri(faked_req);

	/* free all types of lump that were added in failure handlers */
	del_nonshm_lump(&(faked_req->add_rm));
	del_nonshm_lump(&(faked_req->body_lumps));
	del_nonshm_lump_rpl(&(faked_req->reply_lump));

	/* free header's parsed structures that were added by failure handlers */
	for(hdr = faked_req->headers; hdr; hdr = hdr->next) {
		if(hdr->parsed && hdr_allocs_parse(hdr)
				&& (hdr->parsed < mstart || hdr->parsed >= mend)) {
			/* header parsed filed doesn't point inside fake memory
			 * chunk -> it was added by failure funcs.-> free it as pkg */
			LM_DBG("removing hdr->parsed %d\n", hdr->type);
			clean_hdr_field(hdr);
			hdr->parsed = 0;
		}
	}
	/* free parsed body added by failure handlers */
	if(faked_req->body) {
		if(faked_req->body->free)
			faked_req->body->free(&faked_req->body);
		faked_req->body = 0;
	}

	/* free sip_msg_t fileds that can be set in pkg */
	reset_path_vector(faked_req);
	reset_instance(faked_req);
	reset_ruid(faked_req);
	reset_ua(faked_req);
	msg_ldata_reset(faked_req);

	/* free shared block */
	shm_free(faked_req);
}

/* return 1 if failure_route was processed
 *  0 - if unable to process failure_route
 * -1 - if execution was long and transaction is gone
 */
int run_failure_handlers(
		tm_cell_t *t, struct sip_msg *rpl, int code, int extra_flags)
{
	struct sip_msg *faked_req;
	int faked_req_len = 0;
	struct sip_msg *shmem_msg = t->uas.request;
	int on_failure;
	sr_kemi_eng_t *keng = NULL;
	struct timeval tvb = {0};
	struct timeval tve = {0};
	unsigned long tvd = 0;
	unsigned int t_hash_index = 0;
	unsigned int t_label = 0;
	tm_cell_t *t0 = NULL;

	on_failure = t->uac[picked_branch].on_failure;
	t_hash_index = t->hash_index;
	t_label = t->label;

	/* failure_route for a local UAC? */
	if(!shmem_msg) {
		LM_WARN("no UAC support (%d, %d) \n", on_failure, t->tmcb_hl.reg_types);
		return 0;
	}

	/* don't start faking anything if we don't have to */
	if(unlikely(!on_failure && !has_tran_tmcbs(t, TMCB_ON_FAILURE))) {
		LM_WARN("no failure handler (%d, %d)\n", on_failure,
				t->tmcb_hl.reg_types);
		return 1;
	}
	faked_req = fake_req(
			shmem_msg, extra_flags, &t->uac[picked_branch], &faked_req_len);
	if(faked_req == NULL) {
		LM_ERR("fake_req failed\n");
		return 0;
	}
	/* fake also the env. conforming to the fake msg */
	faked_env(t, faked_req, 0);
	/* DONE with faking ;-) -> run the failure handlers */

	if(unlikely(has_tran_tmcbs(t, TMCB_ON_FAILURE))) {
		if(tm_exec_time_check > 0) {
			gettimeofday(&tvb, NULL);
		}
		run_trans_callbacks(TMCB_ON_FAILURE, t, faked_req, rpl, code);
		if(tm_exec_time_check > 0) {
			gettimeofday(&tve, NULL);
			tvd = ((unsigned long)(tve.tv_sec - tvb.tv_sec)) * 1000000
				  + (tve.tv_usec - tvb.tv_usec);
			if(tvd >= tm_exec_time_check) {
				LM_WARN("failure callbacks execution took too long: %lu us\n",
						tvd);
				t0 = t_find_ident_filter(t_hash_index, t_label, 0);
				if(t0 == NULL || t0 != t) {
					LM_WARN("transaction %p missing - found %p\n", t, t0);
					goto tgone;
				}
			}
		}
	}
	if(on_failure) {
		/* avoid recursion -- if failure_route forwards, and does not
		 * set next failure route, failure_route will not be reentered
		 * on failure */
		t->on_failure = 0;
		/* if continuing on timeout of a suspended transaction, reset the flag */
		t->flags &= ~T_ASYNC_SUSPENDED;
		if(tm_exec_time_check > 0) {
			gettimeofday(&tvb, NULL);
		}
		log_prefix_set(faked_req);
		if(exec_pre_script_cb(faked_req, FAILURE_CB_TYPE) > 0) {
			/* run a failure_route action if some was marked */
			keng = sr_kemi_eng_get();
			if(unlikely(keng != NULL)) {
				if(sr_kemi_route(keng, faked_req, FAILURE_ROUTE,
						   sr_kemi_cbname_lookup_idx(on_failure), NULL)
						< 0) {
					LM_ERR("error running failure route kemi callback\n");
				}
			} else {
				if(run_top_route(failure_rt.rlist[on_failure], faked_req, 0)
						< 0)
					LM_ERR("error running run_top_route for failure handler\n");
			}
			exec_post_script_cb(faked_req, FAILURE_CB_TYPE);
		}
		log_prefix_set(NULL);
		if(tm_exec_time_check > 0) {
			gettimeofday(&tve, NULL);
			tvd = ((unsigned long)(tve.tv_sec - tvb.tv_sec)) * 1000000
				  + (tve.tv_usec - tvb.tv_usec);
			if(tvd >= tm_exec_time_check) {
				LM_WARN("failure route execution took too long: %lu us\n", tvd);
				t0 = t_find_ident_filter(t_hash_index, t_label, 0);
				if(t0 == NULL || t0 != t) {
					LM_WARN("transaction %p missing - found %p\n", t, t0);
					goto tgone;
				}
			}
		}
		/* update message flags, if changed in failure route */
		t->uas.request->flags = faked_req->flags;
	}

	/* restore original environment */
	faked_env(t, 0, 0);
	/* if failure handler changed flag, update transaction context */
	shmem_msg->flags = faked_req->flags;
	/* free the fake msg */
	free_faked_req(faked_req, faked_req_len);

	return 1;

tgone:
	/* restore original environment */
	faked_env(0, 0, 0);
	free_faked_req(faked_req, faked_req_len);
	return -1;
}


/* return 1 if a failure_route processes */
int run_branch_failure_handlers(
		struct cell *t, struct sip_msg *rpl, int code, int extra_flags)
{
	struct sip_msg *faked_req;
	int faked_req_len = 0;
	struct sip_msg *shmem_msg = t->uas.request;
	int on_branch_failure;
	sr_kemi_eng_t *keng = NULL;

	on_branch_failure = t->uac[picked_branch].on_branch_failure;

	/* failure_route for a local UAC? */
	if(!shmem_msg) {
		LM_WARN("no UAC support (%d, %d) \n", on_branch_failure,
				t->tmcb_hl.reg_types);
		return 0;
	}

	/* don't start faking anything if we don't have to */
	if(unlikely((on_branch_failure < 0)
				&& !has_tran_tmcbs(t, TMCB_ON_BRANCH_FAILURE))) {
		LM_WARN("no branch_failure handler (%d, %d)\n", on_branch_failure,
				t->tmcb_hl.reg_types);
		return 1;
	}

	faked_req = fake_req(
			shmem_msg, extra_flags, &t->uac[picked_branch], &faked_req_len);
	if(faked_req == NULL) {
		LM_ERR("fake_req failed\n");
		return 0;
	}
	/* fake also the env. conforming to the fake msg */
	faked_env(t, faked_req, 0);
	set_route_type(BRANCH_FAILURE_ROUTE);
	set_t(t, picked_branch);
	/* DONE with faking ;-) -> run the branch_failure handlers */

	if(unlikely(has_tran_tmcbs(t, TMCB_ON_BRANCH_FAILURE))) {
		run_trans_callbacks(TMCB_ON_BRANCH_FAILURE, t, faked_req, rpl, code);
	}
	if(on_branch_failure >= 0) {
		t->on_branch_failure = 0;
		if(exec_pre_script_cb(faked_req, BRANCH_FAILURE_CB_TYPE) > 0) {
			/* run a branch_failure_route action if some was marked */
			keng = sr_kemi_eng_get();
			if(unlikely(keng != NULL)) {
				if(sr_kemi_route(keng, faked_req, BRANCH_FAILURE_ROUTE,
						   sr_kemi_cbname_lookup_idx(on_branch_failure), NULL)
						< 0) {
					LM_ERR("error running branch failure route kemi "
						   "callback\n");
				}
			} else {
				if(run_top_route(
						   event_rt.rlist[on_branch_failure], faked_req, 0)
						< 0)
					LM_ERR("error in run_top_route\n");
			}
			exec_post_script_cb(faked_req, BRANCH_FAILURE_CB_TYPE);
		}
		/* update message flags, if changed in branch_failure route */
		t->uas.request->flags = faked_req->flags;
	}

	/* restore original environment */
	faked_env(t, 0, 0);
	/* if branch_failure handler changed flag, update transaction context */
	shmem_msg->flags = faked_req->flags;
	/* free the fake msg */
	free_faked_req(faked_req, faked_req_len);

	return 1;
}


/* 401, 407, 415, 420, and 484 have priority over the other 4xx*/
inline static short int get_4xx_prio(unsigned char xx)
{
	switch(xx) {
		case 1:
		case 7:
		case 15:
		case 20:
		case 84:
			return xx;
			break;
	}
	return 100 + xx;
}


/* returns response priority, lower number => highest prio
 *
 * responses                    priority val
 *  0-99                        32000+response        (special)
 *  1xx                         11000+response        (special)
 *  700-999                     10000+response        (very low)
 *  5xx                          5000+xx              (low)
 *  4xx                          4000+xx
 *  3xx                          3000+xx
 *  6xx                          1000+xx              (high)
 *  2xx                          0000+xx              (highest)
 */
inline static short int get_prio(unsigned int resp, struct sip_msg *rpl)
{
	int class;
	int xx;
	int prio;

	class = resp / 100;

	if(class < 7) {
		xx = resp % 100;
		prio = resp_class_prio[class] + ((class == 4) ? get_4xx_prio(xx) : xx);
	} else {
		prio = 10000
			   + resp; /* unknown response class => return very low prio */
	}
	if(rpl == FAKED_REPLY) {
		/* Add faked_reply penalty */
		return prio + faked_reply_prio;
	} else {
		return prio;
	}
}


/* select a branch for forwarding; returns:
 * 0..X ... branch number
 * -1   ... error
 * -2   ... can't decide yet -- incomplete branches present
 */
int t_pick_branch(int inc_branch, int inc_code, struct cell *t, int *res_code)
{
	int best_b, best_s, b;
	sip_msg_t *rpl, *best_rpl;

	best_b = -1;
	best_s = 0;
	best_rpl = NULL;
	for(b = 0; b < t->nr_of_outgoings; b++) {
		rpl = t->uac[b].reply;

		/* "fake" for the currently processed branch */
		if(b == inc_branch) {
			if(get_prio(inc_code, rpl) < get_prio(best_s, best_rpl)) {
				best_b = b;
				best_s = inc_code;
				best_rpl = rpl;
			}
			continue;
		}
		/* skip 'empty branches'
		 * An empty branch without a final response is still considered
		 * to be a pending, incomplete branch. */
		if((!t->uac[b].request.buffer) && (t->uac[b].last_received >= 200))
			continue;
		/* there is still an unfinished UAC transaction (we ignore unfinished
		 * blind UACs) wait now! */
		if(t->uac[b].last_received < 200
				&& !((t->flags & T_ASYNC_CONTINUE)
						&& b == t->async_backup.blind_uac))
			return -2;
		/* if reply is null => t_send_branch "faked" reply, skip over it */
		if(rpl
				&& get_prio(t->uac[b].last_received, rpl)
						   < get_prio(best_s, best_rpl)) {
			best_b = b;
			best_s = t->uac[b].last_received;
			best_rpl = rpl;
		}
	} /* find lowest branch */

	*res_code = best_s;
	return best_b;
}

/* The same as t_pick_branch(), but allows also
 * blind branches to be picked up.
 * This function should be used only in failure_route
 * to check which response has been
 * picked up by t_pick_branch().
 * returns:
 * 0..X ... branch number
 * -1   ... error
 * -2   ... can't decide yet -- incomplete branches present
 */
int t_pick_branch_blind(struct cell *t, int *res_code)
{
	int best_b, best_s, b;
	sip_msg_t *rpl;

	best_b = -1;
	best_s = 0;
	for(b = 0; b < t->nr_of_outgoings; b++) {
		/* there is still an unfinished UAC transaction; wait now! */
		if(t->uac[b].last_received < 200)
			return -2;
		/* if reply is null => t_send_branch "faked" reply, skip over it */
		rpl = t->uac[b].reply;
		if(rpl
				&& get_prio(t->uac[b].last_received, rpl)
						   < get_prio(best_s, rpl)) {
			best_b = b;
			best_s = t->uac[b].last_received;
		}
	} /* find lowest branch */

	*res_code = best_s;
	return best_b;
}

/* flag indicating whether it is requested
 * to drop the already saved replies or not */
static unsigned char drop_replies;

/* This is the neurological point of reply processing -- called
 * from within a REPLY_LOCK, t_should_relay_response decides
 * how a reply shall be processed and how transaction state is
 * affected.
 *
 * Checks if the new reply (with new_code status) should be sent or not
 *  based on the current
 * transaction status.
 *
 * @param cancel_data - initialized cancel_info structure.
 * Returns 	- branch number (0,1,...) which should be relayed
 *         -1 if nothing to be relayed
 * WARNING: cancel_data should be initialized prior to calling this function.
 */
static enum rps t_should_relay_response(struct cell *Trans, int new_code,
		int branch, int *should_store, int *should_relay,
		struct cancel_info *cancel_data, struct sip_msg *reply)
{
	int branch_cnt;
	int picked_code;
	int new_branch;
	int inv_through;
	int late_2xx;
	int extra_flags;
	int i;
	int replies_dropped;

	/* note: this code never lets replies to CANCEL go through;
	 * we generate always a local 200 for CANCEL; 200s are
	 * not relayed because it's not an INVITE transaction;
	 * >= 300 are not relayed because 200 was already sent out
	*/
	LM_DBG("->>>>>>>>> T_code=%d, new_code=%d\n", Trans->uas.status, new_code);
	inv_through = new_code >= 200 && new_code < 300 && is_invite(Trans);
	/* if final response sent out, allow only INVITE 2xx  */
	if(Trans->uas.status >= 200) {
		if(inv_through) {
			LM_DBG("200 INV after final sent\n");
			*should_store = 0;
			Trans->uac[branch].last_received = new_code;
			*should_relay = branch;
			return RPS_PUSHED_AFTER_COMPLETION;
		}
		/* Do not discard negative replies for forked REGISTER messages
		 * if 200 status for initial trasaction already been set.
		 * In case of REGISTER request is forked to multiple Registrars
		 * some of registrars may reply with AUTH response later than others.
		 * Without this code negative replies will be just discarded silently.
		 * This part lests late negative replies for forked REGISTERs being treated
		 * the same way negative replies for INVITE requests are treated
		 * However it won't be propagated to UAC, as transacton status already 200.
		 */
		if(!(strncmp(Trans->method.s, "REGISTER", 8) == 0 && new_code >= 300)) {
			/*Except the exceptions above, too late  messages will be discarded */
			LM_DBG("final reply already sent\n");
			goto discard;
		}
	}

	/* an INVITE 2xx on a branch that the local fr timer ended with a faked
	 * 408 is the callee answering while the CANCEL was in flight. No final
	 * reply has been sent upstream yet (checked above), so it must be
	 * forwarded (RFC 3261 16.7 step 5): on timer C a proxy whose branch had a
	 * provisional reply only cancels it (RFC 3261 16.8). Dropping it here
	 * leaves the 2xx neither relayed nor acknowledged, and the callee on a
	 * dead call until the UAS gives up */
	late_2xx = inv_through && (Trans->uac[branch].request.flags & F_RB_TIMEOUT)
			   && Trans->uac[branch].last_received == _tm_reply_408_code;
	if(late_2xx) {
		LM_INFO("forwarding %d received after local timeout on branch %d\n",
				new_code, branch);
	}

	/* if final response received at this branch, allow only INVITE 2xx */
	if(Trans->uac[branch].last_received >= 200
			&& !(inv_through && Trans->uac[branch].last_received < 300)
			&& !late_2xx) {
		/* don't report on retransmissions */
		if(Trans->uac[branch].last_received == new_code) {
			LM_DBG("final reply retransmission\n");
			goto discard;
		}
		/* if you FR-timed-out, faked a local 408  and 487 came or
		 *  faked a CANCEL on a non-replied branch don't
		 * report on it either */
		if((Trans->uac[branch].last_received == 487)
				|| (Trans->uac[branch].last_received == _tm_reply_408_code
						&& new_code == 487)) {
			LM_DBG("%d came for a %d branch (ignored)\n", new_code,
					Trans->uac[branch].last_received);
			goto discard;
		}
		/* this looks however how a very strange status rewrite attempt;
		 * report on it */
		LM_WARN("status rewrite by UAS: stored: %d, received: %d\n",
				Trans->uac[branch].last_received, new_code);
		goto discard;
	}


	/* no final response sent yet */
	/* negative replies subject to fork picking */
	if(new_code >= 300) {

		Trans->uac[branch].last_received = new_code;

		/* also append the current reply to the transaction to
		 * make it available in failure routes - a kind of "fake"
		 * save of the final reply per branch */
		if(unlikely(has_tran_tmcbs(Trans,
							TMCB_ON_BRANCH_FAILURE_RO | TMCB_ON_BRANCH_FAILURE)
					|| (Trans->uac[branch].on_branch_failure))) {
			Trans->uac[branch].reply = reply;
			extra_flags = ((Trans->uac[branch].request.flags & F_RB_TIMEOUT)
										  ? FL_TIMEOUT
										  : 0)
						  | ((Trans->uac[branch].request.flags & F_RB_REPLIED)
										  ? FL_REPLIED
										  : 0);
			tm_ctx_set_branch_index(branch);
			picked_branch = branch;
			run_branch_failure_handlers(
					Trans, Trans->uac[branch].reply, new_code, extra_flags);
			/* Don't do reset the reply if we are in a resume route,
			 * we need to free it at the end of the continue processing */
			if(!(Trans->flags & T_ASYNC_CONTINUE))
				Trans->uac[branch].reply = 0;
		}


		/* if all_final return lowest */
		picked_branch = t_pick_branch(branch, new_code, Trans, &picked_code);
		if(picked_branch == -2) { /* branches open yet */
			*should_store = 1;
			*should_relay = -1;
			if(new_code >= 600 && new_code <= 699) {
				if(!(Trans->flags & (T_6xx | T_DISABLE_6xx))) {
					/* cancel only the first time we get a 6xx and only
					 * if the 6xx handling is not disabled */
					prepare_to_cancel(Trans, &cancel_data->cancel_bitmap, 0);
					Trans->flags |= T_6xx;
					cancel_data->reason.cause = new_code;
				}
			}
			LM_DBG("store - other branches still active\n");
			return RPS_STORE;
		}
		if(picked_branch == -1) {
			LM_CRIT("error -- lowest==-1\n");
			goto error;
		}

		/* no more pending branches -- try if that changes after
		 * a callback; save branch count to be able to determine
		 * later if new branches were initiated */
		branch_cnt = Trans->nr_of_outgoings;
		/* also append the current reply to the transaction to
		 * make it available in failure routes - a kind of "fake"
		 * save of the final reply per branch */
		Trans->uac[branch].reply = reply;
		Trans->flags &= ~T_6xx; /* clear the 6xx flag , we want to
								 * allow new branches from the failure route */

		drop_replies = failure_reply_mode;
		replies_dropped = 0;
		tm_ctx_set_branch_index(picked_branch);
		/* run ON_FAILURE handlers ( route and callbacks) */
		if(unlikely(has_tran_tmcbs(Trans, TMCB_ON_FAILURE_RO | TMCB_ON_FAILURE)
					|| Trans->uac[picked_branch].on_failure)) {
			extra_flags =
					((Trans->uac[picked_branch].request.flags & F_RB_TIMEOUT)
									? FL_TIMEOUT
									: 0)
					| ((Trans->uac[picked_branch].request.flags & F_RB_REPLIED)
									? FL_REPLIED
									: 0);
			tm_ctx_set_branch_index(picked_branch);
			if(run_failure_handlers(Trans, Trans->uac[picked_branch].reply,
					   picked_code, extra_flags)
					== -1) {
				/* transaction gone */
				goto tgone;
			}
			if(unlikely((drop_replies == 3
								&& branch_cnt < Trans->nr_of_outgoings)
						|| (drop_replies != 0 && drop_replies != 3))) {
				/* drop all the replies that we have already saved */
				i = 0;
				if(drop_replies == 2) {
					for(i = branch_cnt - 1; i >= 0; i--)
						if(Trans->uac[i].flags & TM_UAC_FLAG_FB)
							break;
					if(i < 0)
						i = 0;
				}
				for(; i < branch_cnt; i++) {
					if(Trans->uac[i].reply
							&& (Trans->uac[i].reply != FAKED_REPLY)
							&& (Trans->uac[i].reply->msg_flags & FL_SHM_CLONE)
							/* t_continue_helper() owns the suspended reply and
						 * frees its pkg additions after relay_reply() */
							&& !(Trans->flags & T_ASYNC_CONTINUE
									&& Trans->async_backup.backup_route
											   == TM_ONREPLY_ROUTE
									&& i == Trans->async_backup.backup_branch
									&& Trans->uac[i].reply == reply
									&& Trans->uac[i].end_reply)) {
						/* we have to drop the reply
						 * which is already in shm mem */
						sip_msg_free(Trans->uac[i].reply);
					}

					Trans->uac[i].reply = 0;
				}
				/* make sure that the selected reply is not relayed even if
				there is not any new branch added -- should not happen */
				picked_branch = -1;
				replies_dropped = 1;
			}
		}

		/* now reset it; after the failure logic, the reply may
		 * not be stored any more and we don't want to keep into
		 * transaction some broken reference. Don't do it if we
		 * are in a resume route, we need to free it at the end
		 * of the continue processing */
		if(!(Trans->flags & T_ASYNC_CONTINUE))
			Trans->uac[branch].reply = 0;

		/* look if the callback perhaps replied transaction; it also
		 * covers the case in which a transaction is replied locally
		 * on CANCEL -- then it would make no sense to proceed to
		 * new branches below
		*/
		if(Trans->uas.status >= 200) {
			*should_store = 0;
			*should_relay = -1;
			/* this might deserve an improvement -- if something
			 * was already replied, it was put on wait and then,
			 * returning RPS_COMPLETED will make t_on_reply
			 * put it on wait again; perhaps splitting put_on_wait
			 * from send_reply or a new RPS_ code would be healthy
			*/
			LM_DBG("rps completed - uas status: %d\n", Trans->uas.status);
			return RPS_COMPLETED;
		}
		/* look if the callback/failure_route introduced new branches ... */
		if(branch_cnt < Trans->nr_of_outgoings) {
			/* the new branches might be already "finished" => we
			 * must use t_pick_branch again */
			new_branch = t_pick_branch((replies_dropped == 0)
											   ? branch
											   : -1, /* make sure we do not pick
								the current branch */
					new_code, Trans, &picked_code);

			if(new_branch < 0) {
				if(likely(replies_dropped == 0)) {
					if(new_branch == -2) { /* branches open yet */
						*should_store = 1;
						*should_relay = -1;
						LM_DBG("rps store - uas status: %d\n",
								Trans->uas.status);
						return RPS_STORE;
					}
					/* error, use the old picked_branch */
				} else {
					if(new_branch == -2) { /* branches open yet */
						/* we are not allowed to relay the reply */
						*should_store = 0;
						*should_relay = -1;
						LM_DBG("rps discarded - uas status: %d\n",
								Trans->uas.status);
						return RPS_DISCARDED;
					} else {
						/* There are no open branches,
						and all the newly created branches failed
						as well. We are not allowed to send back
						the previously picked-up branch, thus,
						let us reply with an error instead. */
						goto branches_failed;
					}
				}
			} else {
				/* found a new_branch */
				picked_branch = new_branch;
			}
		} else if(unlikely(replies_dropped)) {
			/* Either the script writer did not add new branches
			after calling t_drop_replies(), or tm was unable
			to add the new branches to the transaction. */
			goto branches_failed;
		}

		/* really no more pending branches -- return lowest code */
		*should_store = 0;
		*should_relay = picked_branch;
		/* we don't need 'prepare_to_cancel' here -- all branches
		 * known to have completed */
		/* prepare_to_cancel( Trans, cancel_bitmap, 0 ); */
		LM_DBG("rps completed - uas status: %d branch: %d\n", Trans->uas.status,
				picked_branch);
		return RPS_COMPLETED;
	}

	/* not >=300 ... it must be 2xx or provisional 1xx */
	if(new_code >= 100) {
		/* need a copy of the message for ACK generation */
		*should_store = (inv_through && is_local(Trans)
								&& (Trans->uac[branch].last_received < 200)
								&& (Trans->flags & T_NO_AUTO_ACK))
								? 1
								: 0;
		/* By default, 1xx and 2xx (except 100) will be relayed. 100 relaying can be
		 * controlled via relay_100 parameter */
		Trans->uac[branch].last_received = new_code;
		*should_relay = (new_code == 100 && !cfg_get(tm, tm_cfg, relay_100))
								? -1
								: branch;
		if(new_code >= 200) {
			prepare_to_cancel(Trans, &cancel_data->cancel_bitmap, 0);
			/* still under REPLY_LOCK - mark INVITE branches without reply as
			 * canceled, to send the CANCEL on their first provisional reply */
			defer_cancel_unreplied(Trans, &cancel_data->cancel_bitmap);
			cancel_data->reason.cause = new_code;
			LM_DBG("rps completed - uas status: %d\n", Trans->uas.status);
			return RPS_COMPLETED;
		} else {
			LM_DBG("rps provisional - uas status: %d\n", Trans->uas.status);
			return RPS_PROVISIONAL;
		}
	}

error:
	/* reply_status didn't match -- it must be something weird */
	LM_CRIT("error - unable to decide whether to relay %d\n", new_code);
discard:
	*should_store = 0;
	*should_relay = -1;
	LM_DBG("finished with rps discarded - uas status: %d\n", Trans->uas.status);
	return RPS_DISCARDED;

tgone:
	*should_store = 0;
	*should_relay = -1;
	LM_DBG("finished with transaction gone\n");
	return RPS_TGONE;

branches_failed:
	*should_store = 0;
	if(is_local(Trans)) {
		/* for local transactions use the current reply */
		*should_relay = branch;
	} else {
		*should_relay = -1;
		/* We have hopefully set tm_error in failure_route when
			the branches failed. If not, reply with E_UNSPEC */
		if((kill_transaction_unsafe(Trans, tm_error ? tm_error : E_UNSPEC))
				<= 0) {
			LM_ERR("reply generation failed\n");
		}
	}
	LM_DBG("finished with rps completed - uas status: %d\n", Trans->uas.status);
	return RPS_COMPLETED;
}

/* Retransmits the last sent inbound reply.
 * input: p_msg==request for which I want to retransmit an associated reply
 * Returns  -1 - error
 *           1 - OK
 */
int t_retransmit_reply(struct cell *t)
{
	static char b[BUF_SIZE + 1];
	int len;

	/* first check if we managed to resolve topmost Via
	 * -- if not yet, don't try to retransmit
	*/
	/*
	 * response.dst.send_sock might be unset if the process that created
	 * the original transaction has not finished initialising the
	 * retransmission buffer (see t_newtran/ init_rb).
	 * If reply_to_via is set and via contains a host name (and not an ip)
	 * the chances for this increase a lot.
	 */
	if(!t->uas.response.dst.send_sock) {
		LOG(L_WARN, "no resolved dst to retransmit\n");
		return -1;
	}

	/* we need to lock the transaction as messages from
	 * upstream may change it continuously
	*/
	LOCK_REPLIES(t);

	if(!t->uas.response.buffer) {
		DBG("nothing to retransmit\n");
		goto error;
	}

	len = t->uas.response.buffer_len;
	if(len == 0 || len > BUF_SIZE) {
		DBG("zero length or too big to retransmit: %d\n", len);
		goto error;
	}
	memcpy(b, t->uas.response.buffer, len);
	UNLOCK_REPLIES(t);
	if(SEND_PR_BUFFER(&t->uas.response, b, len) < 0) {
		LM_WARN("send pr buffer failed\n");
	}
	if(unlikely(has_tran_tmcbs(t, TMCB_RESPONSE_SENT))) {
		/* we don't know if it's a retransmission of a local reply or a
		 * forwarded reply */
		run_trans_callbacks_with_buf(
				TMCB_RESPONSE_SENT, &t->uas.response, 0, 0, TMCB_RETR_F);
	}
	LM_DBG("reply retransmitted. buf=%p: %.9s..., shmem=%p: %.9s\n", b, b,
			t->uas.response.buffer, t->uas.response.buffer);
	return 1;

error:
	UNLOCK_REPLIES(t);
	return -1;
}


int t_reply(
		struct cell *t, struct sip_msg *p_msg, unsigned int code, char *text)
{
	str reason;

	reason.s = text;
	reason.len = strlen(text);

	return _reply(t, p_msg, code, &reason, 1 /* lock replies */);
}

int t_reply_str(
		struct cell *t, struct sip_msg *p_msg, unsigned int code, str *reason)
{
	return _reply(t, p_msg, code, reason, 1 /* lock replies */);
}

int t_reply_unsafe(
		struct cell *t, struct sip_msg *p_msg, unsigned int code, char *text)
{
	str reason;

	reason.s = text;
	reason.len = strlen(text);

	return _reply(t, p_msg, code, &reason, 0 /* don't lock replies */);
}

int t_reply_str_unsafe(
		struct cell *t, struct sip_msg *p_msg, unsigned int code, str *reason)
{
	return _reply(t, p_msg, code, reason, 0 /* don't lock replies */);
}

void set_final_timer(struct cell *t)
{
	start_final_repl_retr(t);
	put_on_wait(t);
}


void cleanup_uac_timers(struct cell *t)
{
	int i;

	/* reset FR/retransmission timers */
	for(i = 0; i < t->nr_of_outgoings; i++) {
		stop_rb_timers(&t->uac[i].request);
	}
	LM_DBG("RETR/FR timers reset\n");
}

static int store_reply(struct cell *trans, int branch, struct sip_msg *rpl)
{
	/* on reply resume, rpl is the suspended clone - the caller keeps
	 * it for cleanup, while this function stores a separate branch clone */
	if((trans->flags & T_ASYNC_CONTINUE)
			&& trans->async_backup.backup_route == TM_ONREPLY_ROUTE
			&& branch == trans->async_backup.backup_branch
			&& trans->uac[branch].reply == rpl
			&& trans->uac[branch].end_reply) {
		trans->uac[branch].reply = NULL;
	}
#ifdef EXTRA_DEBUG
	if(trans->uac[branch].reply) {
		LM_ERR("replacing stored reply; aborting\n");
		abort();
	}
#endif

	/* when we later do things such as challenge aggregation,
		 * we should parse the message here before we conserve
		 * it in shared memory; -jiri
		*/
	if(rpl == FAKED_REPLY)
		trans->uac[branch].reply = FAKED_REPLY;
	else
		trans->uac[branch].reply = sip_msg_cloner(rpl, 0);

	if(!trans->uac[branch].reply) {
		LM_ERR("can't alloc' clone memory\n");
		return 0;
	}

	return 1;
}


/* returns the number of authenticate replies (401 and 407) received so far
 *  (FAKED_REPLYes are excluded)
 *  It must be called with the REPLY_LOCK held */
inline static int auth_reply_count(struct cell *t, struct sip_msg *crt_reply)
{
	int count;
	int r;

	count = 0;
	if(crt_reply && (crt_reply != FAKED_REPLY)
			&& (crt_reply->REPLY_STATUS == 401
					|| crt_reply->REPLY_STATUS == 407))
		count = 1;
	for(r = 0; r < t->nr_of_outgoings; r++) {
		if(t->uac[r].reply && (t->uac[r].reply != FAKED_REPLY)
				&& (t->uac[r].last_received == 401
						|| t->uac[r].last_received == 407))
			count++;
	}
	return count;
}


/* must be called with the REPLY_LOCK held */
inline static char *reply_aggregate_auth(int code, char *txt, str *new_tag,
		struct cell *t, unsigned int *res_len, struct bookmark *bm)
{
	int r;
	struct hdr_field *hdr;
	struct lump_rpl **first;
	struct lump_rpl **crt;
	struct lump_rpl *lst;
	struct lump_rpl *lst_end;
	struct sip_msg *req;
	char *buf;
	str reason;

	first = 0;
	lst_end = 0;
	req = t->uas.request;

	for(r = 0; r < t->nr_of_outgoings; r++) {
		if(t->uac[r].reply && (t->uac[r].reply != FAKED_REPLY)
				&& (t->uac[r].last_received == 401
						|| t->uac[r].last_received == 407)) {
			for(hdr = t->uac[r].reply->headers; hdr; hdr = hdr->next) {
				if(hdr->type == HDR_WWW_AUTHENTICATE_T
						|| hdr->type == HDR_PROXY_AUTHENTICATE_T) {
					crt = add_lump_rpl2(req, hdr->name.s, hdr->len,
							LUMP_RPL_HDR | LUMP_RPL_NODUP | LUMP_RPL_NOFREE);
					if(crt == 0) {
						/* some kind of error, better stop */
						LM_ERR("add_lump_rpl2 failed\n");
						goto skip;
					}
					lst_end = *crt;
					if(first == 0)
						first = crt;
				}
			}
		}
	}
skip:
	reason.s = txt;
	reason.len = strlen(txt);
	buf = build_res_buf_from_sip_req(code, &reason, new_tag, req, res_len, bm);
	/* clean the added lumps */
	if(first) {
		lst = *first;
		*first = lst_end->next; /* "detach" the list of added rpl_lumps */
		lst_end->next = 0;		/* terminate lst */
		del_nonshm_lump_rpl(&lst);
		if(lst) {
			LM_CRIT("rpl_lump list contains shm alloc'ed lumps\n");
			abort();
		}
	}
	return buf;
}


/* this is the code which decides what and when shall be relayed
 * upstream; note well -- it assumes it is entered locked with
 * REPLY_LOCK and it returns unlocked!
 * If do_put_on_wait==1 and this is the final reply, the transaction
 * wait timer will be started (put_on_wait(t)).
 *
 * @param cancel_data - initialized cancel_info structure.
 *
 * WARNING: cancel_data should be initialized prior to calling this function.
*/
enum rps relay_reply(struct cell *t, struct sip_msg *p_msg, int branch,
		unsigned int msg_status, struct cancel_info *cancel_data,
		int do_put_on_wait)
{
	int relay;
	int save_clone;
	char *buf;
	/* length of outbound reply */
	unsigned int res_len;
	int relayed_code;
	struct sip_msg *relayed_msg;
	struct sip_msg *reply_bak;
	struct bookmark bm;
	int totag_retr;
	enum rps reply_status;
	/* retransmission structure of outbound reply and request */
	struct retr_buf *uas_rb;
	str *to_tag;
	str reason;
	struct tmcb_params onsend_params;
	struct ip_addr ip;

	/* keep compiler warnings about use of uninit vars silent */
	res_len = 0;
	buf = 0;
	relayed_msg = 0;
	relayed_code = 0;
	totag_retr = 0;

	/* remember, what was sent upstream to know whether we are
	 * forwarding a first final reply or not */

	/* *** store and relay message as needed *** */
	reply_status = t_should_relay_response(
			t, msg_status, branch, &save_clone, &relay, cancel_data, p_msg);
	if(reply_status == RPS_TGONE) {
		LM_DBG("reply handling failure - t is gone\n");
		/* failure */
		return RPS_TGONE;
	}
	LM_DBG("reply status=%d branch=%d, save=%d, relay=%d icode=%d msg "
		   "status=%u\n",
			reply_status, branch, save_clone, relay, t->uac[branch].icode,
			msg_status);

	/* store the message if needed */
	if(save_clone) {
		/* save for later use, typically branch picking */
		if(!store_reply(t, branch, p_msg))
			goto error01;
	}

	/* initialize for outbound reply */
	uas_rb = &t->uas.response;
	if(relay >= 0) {
		/* only messages known to be relayed immediately will be
		 * be called on; we do not evoke this callback on messages
		 * stored in shmem -- they are fixed and one cannot change them
		 * anyway */
		if(unlikely(msg_status < 300 && branch == relay
					&& has_tran_tmcbs(t, TMCB_RESPONSE_FWDED))) {
			run_trans_callbacks(
					TMCB_RESPONSE_FWDED, t, t->uas.request, p_msg, msg_status);
		}
		/* try building the outbound reply from either the current
		 * or a stored message */
		relayed_msg = (branch == relay) ? p_msg : t->uac[relay].reply;
		if(relayed_msg == FAKED_REPLY) {
			if(t->flags & T_CANCELED) {
				/* transaction canceled - send 487 */
				relayed_code = 487;
			} else {
				relayed_code = (branch == relay) ? msg_status
												 : t->uac[relay].last_received;
			}
			/* use to_tag from the original request, or if not present,
			 * generate a new one */
			if(relayed_code >= 180 && t->uas.request->to
					&& (get_to(t->uas.request)->tag_value.s == 0
							|| get_to(t->uas.request)->tag_value.len == 0)) {
				calc_crc_suffix(t->uas.request, tm_tag_suffix);
				to_tag = &tm_tag;
			} else {
				to_tag = 0;
			}
			if(cfg_get(tm, tm_cfg, tm_aggregate_auth)
					&& (relayed_code == 401 || relayed_code == 407)
					&& (auth_reply_count(t, p_msg) > 1)) {
				/* aggregate 401 & 407 www & proxy authenticate headers in
				 *  a "FAKE" reply*/

				/* temporarily "store" the current reply */
				reply_bak = t->uac[branch].reply;
				t->uac[branch].reply = p_msg;
				buf = reply_aggregate_auth(relayed_code,
						error_text(relayed_code), to_tag, t, &res_len, &bm);
				/* revert the temporary "store" reply above */
				t->uac[branch].reply = reply_bak;
			} else {
				if(relayed_code == _tm_reply_408_code) {
					reason = _tm_reply_408_reason;
				} else {
					reason.s = error_text(relayed_code);
					reason.len = strlen(reason.s);
				}
				buf = build_res_buf_from_sip_req(relayed_code, &reason, to_tag,
						t->uas.request, &res_len, &bm);
			}
		} else {
			relayed_code = relayed_msg->REPLY_STATUS;
			if(relayed_code == 503 && tm_remap_503_500) {
				/* replace a final 503 with a 500:
				 * generate a "FAKE" reply and a new to_tag (for easier
				 *  debugging)*/
				relayed_msg = FAKED_REPLY;
				if((get_to(t->uas.request)->tag_value.s == 0
						   || get_to(t->uas.request)->tag_value.len == 0)) {
					calc_crc_suffix(t->uas.request, tm_tag_suffix);
					to_tag = &tm_tag;
				} else {
					to_tag = 0;
				}
				/* don't relay a 503, replace it w/ 500 (rfc3261) */
				reason.s = error_text(relayed_code);
				reason.len = strlen(reason.s);
				buf = build_res_buf_from_sip_req(
						500, &reason, to_tag, t->uas.request, &res_len, &bm);
				relayed_code = 500;
			} else if(cfg_get(tm, tm_cfg, tm_aggregate_auth)
					  && (relayed_code == 401 || relayed_code == 407)
					  && (auth_reply_count(t, p_msg) > 1)) {
				/* aggregate 401 & 407 www & proxy authenticate headers in
				 *  a "FAKE" reply*/
				if((get_to(t->uas.request)->tag_value.s == 0
						   || get_to(t->uas.request)->tag_value.len == 0)) {
					calc_crc_suffix(t->uas.request, tm_tag_suffix);
					to_tag = &tm_tag;
				} else {
					to_tag = 0;
				}
				/* temporarily "store" the current reply */
				reply_bak = t->uac[branch].reply;
				t->uac[branch].reply = p_msg;
				buf = reply_aggregate_auth(relayed_code,
						error_text(relayed_code), to_tag, t, &res_len, &bm);
				/* revert the temporary "store" reply above */
				t->uac[branch].reply = reply_bak;
				;
				relayed_msg =
						FAKED_REPLY; /* mark the relayed_msg as a "FAKE" */
			} else {
				buf = build_res_buf_from_sip_res(relayed_msg, &res_len, 0);
				/* if we build a message from shmem, we need to remove
				 * via delete lumps which are now stirred in the shmem-ed
				 * structure
				*/
				if(branch != relay) {
					free_via_clen_lump(&relayed_msg->add_rm);
				}
				/* update send_flags with possible additions from the
				 * reply route */
				SND_FLAGS_OR(&uas_rb->dst.send_flags, &uas_rb->dst.send_flags,
						&relayed_msg->rpl_send_flags);
			}
		}
		update_reply_stats(relayed_code);
		t_stats_rpl_sent();
		if(!buf) {
			LM_ERR("no mem for outbound reply buffer\n");
			goto error02;
		}

		if(tm_reply_relay_mode == 0
				|| reply_status != RPS_PUSHED_AFTER_COMPLETION) {
			/* attempt to copy the message to UAS's shmem:
			 * - copy to-tag for ACK matching as well
			 *   -  allocate little a bit more for provisional as
			 *   larger messages are likely to follow and we will be
			 *   able to reuse the memory frag
			*/
			if(res_len <= 0) {
				LM_ERR("invalid new buffer len\n");
				goto error03;
			}
			uas_rb->buffer = (char *)shm_resize(uas_rb->buffer,
					res_len + (msg_status < 200 ? REPLY_OVERBUFFER_LEN : 0));
			if(!uas_rb->buffer) {
				LM_ERR("cannot alloc reply shmem\n");
				goto error03;
			}
			uas_rb->rbtype = relayed_code;
			uas_rb->buffer_len = res_len;
			memcpy(uas_rb->buffer, buf, res_len);
			if(relayed_msg == FAKED_REPLY) { /* to-tags for local replies */
				update_local_tags(t, &bm, uas_rb->buffer, buf);
				t_stats_rpl_generated();
			}

			/* update the status ... */
			t->uas.status = relayed_code;
			t->relayed_reply_branch = relay;

			if(unlikely(is_invite(t) && relayed_msg != FAKED_REPLY
						&& relayed_code >= 200 && relayed_code < 300
						&& has_tran_tmcbs(t, TMCB_RESPONSE_OUT
													 | TMCB_RESPONSE_READY
													 | TMCB_E2EACK_IN
													 | TMCB_E2EACK_RETR_IN))) {
				totag_retr = update_totag_set(t, relayed_msg);
			}
		}
	} /* if relay ... */

	UNLOCK_REPLIES(t);

	/* send it now (from the private buffer) */
	if(relay >= 0) {
		if(unlikely(!totag_retr && has_tran_tmcbs(t, TMCB_RESPONSE_READY))) {
			run_trans_callbacks_with_buf(TMCB_RESPONSE_READY, uas_rb,
					t->uas.request, relayed_msg, TMCB_NONE_F);
		}
		/* Set retransmission timer before the reply is sent out to avoid
		* race conditions
		*
		* Call start_final_repl_retr/put_on_wait() only if we really send out
		* the reply. It can happen that the reply has been already sent from
		* failure_route or from a callback and the timer has been already
		* started. (Miklos)
		*/
		if(reply_status == RPS_COMPLETED) {
			start_final_repl_retr(t);
		}
		if(likely(uas_rb->dst.send_sock)) {
			if(onsend_route_enabled(SIP_REPLY) && p_msg
					&& (p_msg != FAKED_REPLY)
					&& (tm_reply_relay_mode == 0
							|| reply_status != RPS_PUSHED_AFTER_COMPLETION)) {
				if(run_onsend(p_msg, &uas_rb->dst, buf, res_len) == 0) {
					su2ip_addr(&ip, &(uas_rb->dst.to));
					LM_ERR("reply to %s:%d(%d) dropped"
						   " (onsend_route)\n",
							ip_addr2a(&ip), su_getport(&(uas_rb->dst.to)),
							uas_rb->dst.proto);
					/* workaround for drop - reset send_sock to skip sending out */
					uas_rb->dst.send_sock = 0;
				}
			}
		}

		if(likely(uas_rb->dst.send_sock)) {
			if(SEND_PR_BUFFER(uas_rb, buf, res_len) >= 0) {
				LM_DBG("reply buffer sent out\n");
				if(unlikely(
						   !totag_retr && has_tran_tmcbs(t, TMCB_RESPONSE_OUT)
						   && (tm_reply_relay_mode == 0
								   || reply_status
											  != RPS_PUSHED_AFTER_COMPLETION))) {
					LOCK_REPLIES(t);
					if(relayed_code == uas_rb->rbtype) {
						run_trans_callbacks_with_buf(TMCB_RESPONSE_OUT, uas_rb,
								t->uas.request, relayed_msg, TMCB_NONE_F);
					} else {
						LM_DBG("skip tm callback %d - relay code %d active "
							   "%d\n",
								TMCB_RESPONSE_OUT, relayed_code,
								uas_rb->rbtype);
					}
					UNLOCK_REPLIES(t);
				}
				if(unlikely(
						   has_tran_tmcbs(t, TMCB_RESPONSE_SENT)
						   && (tm_reply_relay_mode == 0
								   || reply_status
											  != RPS_PUSHED_AFTER_COMPLETION))) {
					INIT_TMCB_ONSEND_PARAMS(onsend_params, t->uas.request,
							relayed_msg, uas_rb, &uas_rb->dst, buf, res_len,
							(relayed_msg == FAKED_REPLY) ? TMCB_LOCAL_F : 0,
							uas_rb->branch, relayed_code);
					LOCK_REPLIES(t);
					run_trans_callbacks_off_params(
							TMCB_RESPONSE_SENT, t, &onsend_params);
					UNLOCK_REPLIES(t);
				}
			}
		} else {
			LM_NOTICE("dst no longer set - skipped sending the reply out\n");
		}
		/* Call put_on_wait() only if we really send out
		* the reply. It can happen that the reply has been already sent from
		* failure_route  or from a callback and the timer has been already
		* started. (Miklos)
		*
		* put_on_wait() should always be called after we finished dealing
		* with t, because otherwise the wait timer might fire before we
		*  finish with t, and by the time we want to use t it could
		*  be already deleted. This could happen only if this function is
		*  called from timer (fr_timer) (the timer doesn't refcnt) and the
		*  timer allows quick dels (timer_allow_del()). --andrei
		*/
		if(do_put_on_wait && (reply_status == RPS_COMPLETED)) {
			put_on_wait(t);
		}
		pkg_free(buf);
	}

	/* success */
	return reply_status;

error03:
	pkg_free(buf);
error02:
	if(save_clone) {
		if(t->uac[branch].reply != FAKED_REPLY)
			sip_msg_free(t->uac[branch].reply);
		t->uac[branch].reply = NULL;
	}
error01:
	t_reply_unsafe(t, t->uas.request, 500, "Reply processing error");
	cancel_data->cancel_bitmap = 0; /* t_reply_unsafe already canceled
									* everything needed */
	UNLOCK_REPLIES(t);
	/* if (is_invite(t)) cancel_uacs( t, *cancel_bitmap, 0);
	 *  -- not needed, t_reply_unsafe took care of this */

	/* a serious error occurred -- attempt to send an error reply;
	 * it will take care of clean-ups  */

	LM_DBG("reply relay failure\n");
	/* failure */
	return RPS_ERROR;
}

/* this is the "UAC" above transaction layer; if a final reply
 * is received, it triggers a callback; note well -- it assumes
 * it is entered locked with REPLY_LOCK and it returns unlocked!
 *
 * @param cancel_data - initialized cancel_info structure.
 *
 * WARNING: cancel_data should be initialized prior to calling this function.
*/
enum rps local_reply(struct cell *t, struct sip_msg *p_msg, int branch,
		unsigned int msg_status, struct cancel_info *cancel_data)
{
	/* how to deal with replies for local transaction */
	int local_store, local_winner;
	enum rps reply_status;
	struct sip_msg *winning_msg;
	int winning_code;
	int totag_retr;

	/* keep warning 'var might be used un-inited' silent */
	winning_msg = 0;
	winning_code = 0;
	totag_retr = 0;

	cancel_data->cancel_bitmap = 0;

	reply_status = t_should_relay_response(t, msg_status, branch, &local_store,
			&local_winner, cancel_data, p_msg);
	if(reply_status == RPS_TGONE) {
		LM_DBG("reply handling failure - t is gone\n");
		/* failure */
		return RPS_TGONE;
	}
	LM_DBG("branch=%d, save=%d, winner=%d\n", branch, local_store,
			local_winner);
	if(local_store) {
		if(!store_reply(t, branch, p_msg))
			goto error;
	}
	if(local_winner >= 0) {
		winning_msg =
				branch == local_winner ? p_msg : t->uac[local_winner].reply;
		if(winning_msg == FAKED_REPLY) {
			t_stats_rpl_generated();
			winning_code = branch == local_winner
								   ? msg_status
								   : t->uac[local_winner].last_received;
		} else {
			winning_code = winning_msg->REPLY_STATUS;
		}
		t->uas.status = winning_code;
		update_reply_stats(winning_code);
		t_stats_rpl_sent();
		if(unlikely(is_invite(t) && winning_msg != FAKED_REPLY
					&& winning_code >= 200 && winning_code < 300
					&& has_tran_tmcbs(t, TMCB_LOCAL_COMPLETED))) {
			totag_retr = update_totag_set(t, winning_msg);
		}
	}
	UNLOCK_REPLIES(t);

	if(local_winner >= 0 && cfg_get(tm, tm_cfg, pass_provisional_replies)
			&& winning_code < 200) {
		/* no retr. detection for provisional replies &
			 * TMCB_LOCAL_RESPONSE_OUT */
		if(unlikely(has_tran_tmcbs(t, TMCB_LOCAL_RESPONSE_OUT))) {
			run_trans_callbacks(
					TMCB_LOCAL_RESPONSE_OUT, t, 0, winning_msg, winning_code);
		}
	}

	if(local_winner >= 0 && winning_code >= 200) {
		LM_DBG("local transaction completed %d/%d (totag retr: %d/%d)\n",
				winning_code, local_winner, totag_retr, t->tmcb_hl.reg_types);
		if(!totag_retr) {
			if(unlikely(has_tran_tmcbs(t, TMCB_LOCAL_COMPLETED)))
				run_trans_callbacks(
						TMCB_LOCAL_COMPLETED, t, 0, winning_msg, winning_code);
		}
	}
	return reply_status;

error:
	prepare_to_cancel(t, &cancel_data->cancel_bitmap, 0);
	UNLOCK_REPLIES(t);
	cleanup_uac_timers(t);
	if(p_msg && p_msg != FAKED_REPLY
			&& get_cseq(p_msg)->method.len == INVITE_LEN
			&& memcmp(get_cseq(p_msg)->method.s, INVITE, INVITE_LEN) == 0) {
		cancel_uacs(t, cancel_data, F_CANCEL_B_KILL);
	}
	cancel_data->cancel_bitmap = 0; /* we've already took care of everything */
	put_on_wait(t);
	return RPS_ERROR;
}


/*  This function is called whenever a reply for our module is received;
 *  we need to register  this function on module initialization;
 *  Returns :   0 - core router stops
 *              1 - core router relay statelessly
 */
int reply_received(struct sip_msg *p_msg)
{
	int msg_status;
	int last_uac_status;
	char *ack;
	unsigned int ack_len;
	int branch;
	/* has the transaction completed now and we need to clean-up? */
	int reply_status;
	int onreply_route;
	struct cancel_info cancel_data;
	struct ua_client *uac;
	struct cell *t;
	struct dest_info lack_dst;
	avp_list_t *backup_user_from, *backup_user_to;
	avp_list_t *backup_domain_from, *backup_domain_to;
	avp_list_t *backup_uri_from, *backup_uri_to;
	sr_xavp_t **backup_xavps;
	sr_xavp_t **backup_xavus;
	sr_xavp_t **backup_xavis;
	int replies_locked = 0;
#ifdef USE_DNS_FAILOVER
	int branch_ret;
	int prev_branch;
	int failover_continue = 0;
#endif
#ifdef USE_DST_BLOCKLIST
	int blst_503_timeout;
	struct hdr_field *hf;
#endif
	struct tmcb_params onsend_params;
	struct run_act_ctx ctx;
	struct run_act_ctx *bctx;
	sr_kemi_eng_t *keng = NULL;
	int ret;
	int rt, backup_rt;
	struct sip_msg ack_msg;
	str evname_lr = str_init("tm:local-request");
	str evname = str_init("on_sl_reply");

	/* make sure we know the associated transaction ... */
	branch = T_BR_UNDEFINED;
	if(t_check(p_msg, &branch) == -1)
		goto trans_not_found;
	/*... if there is none, tell the core router to fwd statelessly */
	t = get_t();
	if((t == 0) || (t == T_UNDEFINED)) {
		LM_DBG("transaction not found - (branch %d)\n", branch);
		goto trans_not_found;
	}
	if(unlikely(branch == T_BR_UNDEFINED)) {
		LM_CRIT("BUG: transaction found, but no branch matched\n");
		/* t_check() referenced the transaction */
		t_unref(p_msg);
		goto trans_not_found;
	}

	/* if transaction found, increment the rpl_received counter */
	t_stats_rpl_received();

	LM_DBG("transaction found - T:%p branch:%d\n", t, branch);

	/* lock -- onreply_route, safe avp usage, ... */
	/* - it is a recurrent mutex, so it is safe if a function executed
	 * down here does another lock/unlock */
	LOCK_REPLIES(t);
	replies_locked = 1;

	tm_ctx_set_branch_index(branch);
	init_cancel_info(&cancel_data);
	msg_status = p_msg->REPLY_STATUS;

	uac = &t->uac[branch];
	LM_DBG("original status uas=%d, uac[%d]=%d local=%d is_invite=%d)\n",
			t->uas.status, branch, uac->last_received, is_local(t),
			is_invite(t));
	last_uac_status = uac->last_received;

	/* it's a cancel ... ? */
	if(get_cseq(p_msg)->method.len == CANCEL_LEN
			&& memcmp(get_cseq(p_msg)->method.s, CANCEL, CANCEL_LEN) == 0
			/* .. which is not e2e ? ... */
			&& is_invite(t)) {
		/* ... then just stop timers */
		if(msg_status >= 200)
			stop_rb_timers(&uac->local_cancel); /* stop retr & fr */
		else
			stop_rb_retr(&uac->local_cancel); /* stop only retr */
		LM_DBG("reply to local CANCEL processed\n");
		goto done;
	}

	onreply_route = uac->on_reply;
	if(msg_status >= 200) {
#ifdef TM_ONREPLY_FINAL_DROP_OK
#warning Experimental tm onreply_route final reply DROP support active
		if(onreply_route)
			/* stop only retr., but leave the final reply timers on,
			 * in case the final reply is dropped in the on_reply route */
			stop_rb_retr(&uac->request);
		else
#endif /* TM_ONREPLY_FINAL_DROP_OK */
			/* stop final response timer  & retr. if I got a final response */
			stop_rb_timers(&uac->request);
		/* acknowledge negative INVITE replies (do it before detailed
		 * on_reply processing, which may take very long, like if it
		 * is attempted to establish a TCP connection to a fail-over dst */
		if(is_invite(t)) {
			if(msg_status >= 300) {
				ack = build_ack(p_msg, t, branch, &ack_len);
				if(ack) {
					if(SEND_PR_BUFFER(&uac->request, ack, ack_len) >= 0) {
						if(unlikely(has_tran_tmcbs(t, TMCB_REQUEST_SENT))) {
							INIT_TMCB_ONSEND_PARAMS(onsend_params,
									t->uas.request, p_msg, &uac->request,
									&uac->request.dst, ack, ack_len,
									TMCB_LOCAL_F, branch, TYPE_LOCAL_ACK);
							run_trans_callbacks_off_params(
									TMCB_REQUEST_SENT, t, &onsend_params);
						}
/* trigger tm:local-request event route for negative reply ACK --- */
#ifdef WITH_EVENT_LOCAL_REQUEST
						if(_tm_evlreq_mode & TM_EVLREQ_ACK_HBH) {
							rt = -1;
							if(tm_event_callback.s == NULL
									|| tm_event_callback.len <= 0) {
								rt = route_lookup(&event_rt, evname_lr.s);
								if(rt < 0 || event_rt.rlist[rt] == NULL) {
									LM_DBG("tm:local-request not found\n");
								}
							} else {
								keng = sr_kemi_eng_get();
								if(keng == NULL) {
									LM_DBG("event callback (%s) set, but no "
										   "cfg "
										   "engine\n",
											tm_event_callback.s);
								}
							}

							memset(&ack_msg, 0, sizeof(struct sip_msg));

							if(build_sip_msg_from_buf(&ack_msg, ack, ack_len, 0)
									< 0) {
								LM_ERR("failed to build sip msg structure for "
									   "negative reply ACK event route\n");
							}

							/* Call event */
							backup_rt = get_route_type();
							set_route_type(REQUEST_ROUTE);
							init_run_actions_ctx(&ctx);

							if(rt >= 0) {
								LM_DBG("tm:local-request found [%d]\n", rt);
								run_top_route(event_rt.rlist[rt], &ack_msg, 0);
							} else {
								if(keng != NULL) {
									if(sr_kemi_route(keng, &ack_msg,
											   EVENT_ROUTE, &tm_event_callback,
											   &evname_lr)
											< 0) {
										LM_ERR("error running event route kemi "
											   "callback\n");
									}
								}
							}
							set_route_type(backup_rt);
							free_sip_msg(&ack_msg);
						}
#endif /* WITH_EVENT_LOCAL_REQUEST */

						/* trigger tm:local-request event route for negative reply ACK --- */
					}
					shm_free(ack);
				}
				/* The upstream transaction is already complete. This reply was
				 * matched only to ACK the negative final response on the canceled
				 * branch; do not run normal reply processing for it. */
				if(msg_status < 700 && t->uas.status >= 200
						&& (uac->request.flags & F_RB_CANCELED)) {
					LM_DBG("negative final reply for canceled branch consumed "
						   "after "
						   "ACK handling\n");
					goto done;
				}
			} else if(is_local(t) /*&& 200 <= msg_status < 300*/) {
				ack = build_local_ack(p_msg, t, branch, &ack_len, &lack_dst);
				if(ack) {
					if(msg_send(&lack_dst, ack, ack_len) < 0) {
						LM_ERR("error while sending local ACK\n");
					} else {
						if(unlikely(has_tran_tmcbs(t, TMCB_REQUEST_SENT))) {
							INIT_TMCB_ONSEND_PARAMS(onsend_params,
									t->uas.request, p_msg, &uac->request,
									&lack_dst, ack, ack_len, TMCB_LOCAL_F,
									branch, TYPE_LOCAL_ACK);
							run_trans_callbacks_off_params(
									TMCB_REQUEST_SENT, t, &onsend_params);
						}
						if(msg_status >= 200 && msg_status < 300) {
							uac_evrt_local_ack_sent(p_msg);
						}
					}
				}
			}
		}
	} else {
		/* if branch already canceled re-transmit or generate cancel
		 * TODO: check if it really makes sense to do it for non-invites too */
		if(uac->request.flags & F_RB_CANCELED) {
			if(uac->local_cancel.buffer_len) {
				membar_read(); /* make sure we get the current value of
								* local_cancel */
				/* re-transmit if cancel already built */
				DBG("branch CANCEL retransmit\n");
				if(SEND_BUFFER(&uac->local_cancel) >= 0) {
					if(unlikely(has_tran_tmcbs(t, TMCB_REQUEST_SENT)))
						run_trans_callbacks_with_buf(TMCB_REQUEST_SENT,
								&uac->local_cancel, 0, 0, TMCB_LOCAL_F);
				}
				/* retrs. should be already started so do nothing */
			} else if(atomic_cmpxchg_long((void *)&uac->local_cancel.buffer, 0,
							  (long)BUSY_BUFFER)
					  == 0) {
				/* try to rebuild it if empty (not set or marked as BUSY).
				 * if BUSY or set just exit, a cancel will be (or was) sent
				 * shortly on this branch */
				LM_DBG("branch CANCEL created\n");
				if(t->uas.cancel_reas) {
					/* cancel reason was saved, use it */
					cancel_branch(t, branch, NULL, t->uas.cancel_reas,
							F_CANCEL_B_FORCE_C);
				} else {
					/* note that in this case we do not know the reason,
					 * we only know it's a final reply (either locally
					 * generated via script t_reply(), timeout, a received
					 * 2xx or 6xx) => try to use t->uas.status as the reason */
					cancel_data.reason.cause = (t->uas.status >= 200)
													   ? t->uas.status
													   : CANCEL_REAS_UNKNOWN;
					/* same reason text as for cancel_uacs() */
					cancel_reason_text(&cancel_data);
					cancel_branch(t, branch, NULL, &cancel_data.reason,
							F_CANCEL_B_FORCE_C);
				}
			}
			goto done; /* nothing to do */
		}
		if(is_invite(t)) {
			/* stop only retr. (and not fr) */
			stop_rb_retr(&uac->request);
		} else {
			/* non-invite: increase retransmissions interval (slow now) */
			switch_rb_retr_to_t2(&uac->request);
		}
	}
	/* pre-set the ignore BLST_503 flag in the message, if the
	 * corresponding branch had it set on send */
	p_msg->fwd_send_flags.blst_imask |=
			uac->request.dst.send_flags.blst_imask & BLST_503;
	/* processing of on_reply block */
	if(onreply_route || sr_event_enabled(SREV_SIP_REPLY_OUT)) {
		set_route_type(TM_ONREPLY_ROUTE);
		/* transfer transaction flag to message context */
		if(t->uas.request) {
			p_msg->flags = t->uas.request->flags;
			memcpy(p_msg->xflags, t->uas.request->xflags,
					KSR_XFLAGS_SIZE * sizeof(flag_t));
		}
		/* set the as avp_list the one from transaction */

		backup_uri_from =
				set_avp_list(AVP_TRACK_FROM | AVP_CLASS_URI, &t->uri_avps_from);
		backup_uri_to =
				set_avp_list(AVP_TRACK_TO | AVP_CLASS_URI, &t->uri_avps_to);
		backup_user_from = set_avp_list(
				AVP_TRACK_FROM | AVP_CLASS_USER, &t->user_avps_from);
		backup_user_to =
				set_avp_list(AVP_TRACK_TO | AVP_CLASS_USER, &t->user_avps_to);
		backup_domain_from = set_avp_list(
				AVP_TRACK_FROM | AVP_CLASS_DOMAIN, &t->domain_avps_from);
		backup_domain_to = set_avp_list(
				AVP_TRACK_TO | AVP_CLASS_DOMAIN, &t->domain_avps_to);
		backup_xavps = xavp_set_list(&t->xavps_list);
		backup_xavus = xavu_set_list(&t->xavus_list);
		backup_xavis = xavi_set_list(&t->xavis_list);
		setbflagsval(0, uac->branch_flags);
		if(msg_status > last_uac_status) {
			/* current response (msg) status is higher that the last received
			 * on the same branch - set it temporarily so functions in onreply_route
			 * can access it (e.g., avoid sending CANCEL by forcing another t_relply()
			 * in onreply_route when a negative sip response was received) */
			uac->last_received = msg_status;
		}

		/* Pre- and post-script callbacks have already
		 * been executed by the core. (Miklos)
		 */
		keng = sr_kemi_eng_get();
		if(unlikely(keng != NULL)) {
			bctx = sr_kemi_act_ctx_get();
			init_run_actions_ctx(&ctx);
			sr_kemi_act_ctx_set(&ctx);
			if(sr_kemi_route(keng, p_msg, TM_ONREPLY_ROUTE,
					   sr_kemi_cbname_lookup_idx(onreply_route), NULL)
					< 0) {
				LM_DBG("negative return from on-reply kemi callback\n");
			}
			sr_kemi_act_ctx_set(bctx);
		} else {
			run_top_route(onreply_rt.rlist[onreply_route], p_msg, &ctx);
		}


		if((!(ctx.run_flags & DROP_R_F))
				&& sr_event_enabled(SREV_SIP_REPLY_OUT)) {
			sr_event_param_t evp;
			memset(&evp, 0, sizeof(sr_event_param_t));
			evp.obuf.s = p_msg->buf;
			evp.obuf.len = p_msg->len;
			evp.rcv = (t->uas.request) ? &t->uas.request->rcv : 0;
			evp.dst = &t->uas.response.dst;
			evp.req = t->uas.request;
			evp.rpl = p_msg;
			evp.rplcode = msg_status;
			evp.mode = 2;
			sr_event_exec(SREV_SIP_REPLY_OUT, &evp);
		}

		/* restore branch last_received as before executing onreply_route */
		uac->last_received = last_uac_status;
		/* transfer current message context back to t */
		if(t->uas.request) {
			t->uas.request->flags = p_msg->flags;
			memcpy(t->uas.request->xflags, p_msg->xflags,
					KSR_XFLAGS_SIZE * sizeof(flag_t));
		}
		getbflagsval(0, &uac->branch_flags);

		/* restore original avp list */
		set_avp_list(AVP_TRACK_FROM | AVP_CLASS_URI, backup_uri_from);
		set_avp_list(AVP_TRACK_TO | AVP_CLASS_URI, backup_uri_to);
		set_avp_list(AVP_TRACK_FROM | AVP_CLASS_USER, backup_user_from);
		set_avp_list(AVP_TRACK_TO | AVP_CLASS_USER, backup_user_to);
		set_avp_list(AVP_TRACK_FROM | AVP_CLASS_DOMAIN, backup_domain_from);
		set_avp_list(AVP_TRACK_TO | AVP_CLASS_DOMAIN, backup_domain_to);
		xavp_set_list(backup_xavps);
		xavu_set_list(backup_xavus);
		xavi_set_list(backup_xavis);
		/* handle a possible DROP in the script, but only if this
		 * is not a final reply (final replies already stop the timers
		 * and dropping them might leave a transaction living forever) */
#ifdef TM_ONREPLY_FINAL_DROP_OK
		if(unlikely(ctx.run_flags & DROP_R_F))
#else
		if(unlikely((ctx.run_flags & DROP_R_F) && (msg_status < 200)))
#endif /* TM_ONREPLY_FINAL_DROP_OK */
		{
			goto done;
		}
#ifdef TM_ONREPLY_FINAL_DROP_OK
		if(msg_status >= 200) {
			/* stop final reply timers, now that we executed the onreply route
			 * and the reply was not DROPped */
			stop_rb_timers(&uac->request);
		}
#endif	/* TM_ONREPLY_FINAL_DROP_OK */
		/* Re-read the status code, it can be changed in the route block. */
#ifdef EXTRA_DEBUG
		/* The class of provisional and positive final replies
		 * cannot be changed. */
		if(((msg_status < 300) || (p_msg->REPLY_STATUS < 300))
				&& (msg_status / 100 != p_msg->REPLY_STATUS / 100)) {
			LM_ERR("the class of provisional and"
				   " positive final replies should not be changed!\n");
		}
#endif /* EXTRA_DEBUG */
		msg_status = p_msg->REPLY_STATUS;
	}
#ifdef USE_DST_BLOCKLIST
	/* add temporary to the blocklist the source of a 503 reply */
	if((msg_status == 503) && cfg_get(tm, tm_cfg, tm_blst_503) &&
			/* check if the request sent on the branch had the
				 * blst 503 ignore flags set or it was set in the onreply_r*/
			should_blocklist_su(BLST_503, &p_msg->fwd_send_flags,
					p_msg->rcv.proto, &p_msg->rcv.src_su)) {
		blst_503_timeout = cfg_get(tm, tm_cfg, tm_blst_503_default);
		if((parse_headers(p_msg, HDR_RETRY_AFTER_F, 0) == 0)
				&& (p_msg->parsed_flag & HDR_RETRY_AFTER_F)) {
			for(hf = p_msg->headers; hf; hf = hf->next)
				if(hf->type == HDR_RETRY_AFTER_T) {
					/* found */
					blst_503_timeout = (unsigned)(unsigned long)hf->parsed;
					blst_503_timeout = MAX_unsigned(blst_503_timeout,
							cfg_get(tm, tm_cfg, tm_blst_503_min));
					blst_503_timeout = MIN_unsigned(blst_503_timeout,
							cfg_get(tm, tm_cfg, tm_blst_503_max));
					break;
				}
		}
		if(blst_503_timeout) {
			dst_blocklist_force_su_to(BLST_503, p_msg->rcv.proto,
					&p_msg->rcv.src_su, p_msg, S_TO_TICKS(blst_503_timeout));
		}
	}
#endif /* USE_DST_BLOCKLIST */
#ifdef USE_DNS_FAILOVER
	/* if this is a 503 reply, and the destination resolves to more ips,
		 *  add another branch/uac.
		 *  This code is out of LOCK_REPLIES() to minimize the time the
		 *  reply lock is held (the lock won't be held while sending the
		 *   message)*/


	failover_continue = (failover_reply_codes_str.s != NULL
						 && failover_reply_codes_str.len > 0
						 && t_failover_check_reply_code(msg_status));

	if(cfg_get(core, core_cfg, use_dns_failover)
			&& (msg_status == 503 || failover_continue)) {
		branch_ret =
				add_uac_dns_fallback(t, t->uas.request, uac, !replies_locked);
		prev_branch = -1;
		while((branch_ret >= 0) && (branch_ret != prev_branch)) {
			prev_branch = branch_ret;
			branch_ret = t_send_branch(t, branch_ret, t->uas.request, 0, 1);
		}
	}
#endif

	if(t->flags & T_ASYNC_SUSPENDED) {
		LM_DBG("Reply for suspended transaction, done.\n");
		goto done;
	}

	if(unlikely(p_msg->msg_flags & FL_RPL_SUSPENDED)) {
		/* suspended the reply (async) - no error */
		goto done;
	}
	if(is_local(t)) {
		/* local_reply() does UNLOCK_REPLIES( t ) */
		reply_status = local_reply(t, p_msg, branch, msg_status, &cancel_data);
		replies_locked = 0;
		if(reply_status == RPS_COMPLETED) {
			/* no more UAC FR/RETR (if I received a 2xx, there may
			 * be still pending branches ...
			 */
			cleanup_uac_timers(t);
			if(is_invite(t))
				cancel_uacs(t, &cancel_data, F_CANCEL_B_KILL);
			/* There is no need to call set_final_timer because we know
			 * that the transaction is local */
			put_on_wait(t);
		} else if(unlikely(cancel_data.cancel_bitmap)) {
			/* cancel everything, even non-INVITEs (e.g in case of 6xx), use
			 * cancel_b_method for canceling unreplied branches */
			cancel_uacs(t, &cancel_data, cfg_get(tm, tm_cfg, cancel_b_flags));
		}
	} else {
		/* relay_reply() does UNLOCK_REPLIES( t ) */
		reply_status =
				relay_reply(t, p_msg, branch, msg_status, &cancel_data, 1);
		if(reply_status == RPS_TGONE) {
			/* let the reply be sent out stateless */
			return 1;
		}
		replies_locked = 0;
		if(reply_status == RPS_COMPLETED) {
			/* no more UAC FR/RETR (if I received a 2xx, there may
			 * be still pending branches ... */
			cleanup_uac_timers(t);
			/* 2xx is a special case: we can have a COMPLETED request
			 * with branches still open => we have to cancel them */
			if(is_invite(t) && cancel_data.cancel_bitmap)
				cancel_uacs(t, &cancel_data, F_CANCEL_B_KILL);
			/* FR for negative INVITES, WAIT anything else */
			/* Call to set_final_timer is embedded in relay_reply to avoid
			 * race conditions when reply is sent out and an ACK to stop
			 * retransmissions comes before retransmission timer is set.*/
		} else if(unlikely(cancel_data.cancel_bitmap)) {
			/* cancel everything, even non-INVITEs (e.g in case of 6xx), use
			 * cancel_b_method for canceling unreplied branches */
			cancel_uacs(t, &cancel_data, cfg_get(tm, tm_cfg, cancel_b_flags));
		}
	}
	uac->request.flags |= F_RB_REPLIED;

	if(reply_status == RPS_ERROR)
		goto done;

	/* update FR/RETR timers on provisional replies */
	if(is_invite(t) && msg_status < 200
			&& (cfg_get(tm, tm_cfg, restart_fr_on_each_reply)
					|| ((last_uac_status < msg_status)
							&& ((msg_status >= 180)
									|| (last_uac_status
											== 0))))) { /* provisional now */
#ifdef TIMER_DEBUG
		LM_DBG("updating FR/RETR timers, \"fr_inv_timeout\": %d\n",
				t->fr_inv_timeout);
#endif
		restart_rb_fr(&uac->request, t->fr_inv_timeout);
		uac->request.flags |= F_RB_FR_INV; /* mark fr_inv */
	} /* provisional replies */

done:
	if(unlikely(replies_locked)) {
		/* unlock replies if still locked coming via goto */
		UNLOCK_REPLIES(t);
		replies_locked = 0;
	}

	tm_ctx_set_branch_index(T_BR_UNDEFINED);
	/* done processing the transaction, so unref it
	 * - the reference counter was incremented by t_check() function */
	t_unref(p_msg);
	/* don't try to relay statelessly neither on success
	 * (we forwarded statefully) nor on error; on troubles,
	 * simply do nothing; that will make the other party to
	 * retransmit; hopefully, we'll then be better off */
	return 0;

trans_not_found:
	/* transaction context was not found */
	if(on_sl_reply_name.s != NULL && on_sl_reply_name.len > 0) {
		keng = sr_kemi_eng_get();
		if(keng == NULL) {
			if(goto_on_sl_reply) {
				/* The script writer has a chance to decide whether to
				 * forward the reply or not.
				 * Pre- and post-script callbacks have already
				 * been executed by the core. (Miklos)
			 */
				return run_top_route(
						onreply_rt.rlist[goto_on_sl_reply], p_msg, 0);
			} else {
				/* let the core forward the reply */
				return 1;
			}
		} else {
			bctx = sr_kemi_act_ctx_get();
			init_run_actions_ctx(&ctx);
			sr_kemi_act_ctx_set(&ctx);
			ret = sr_kemi_ctx_route(
					keng, &ctx, p_msg, EVENT_ROUTE, &on_sl_reply_name, &evname);
			sr_kemi_act_ctx_set(bctx);
			if(ret < 0) {
				LM_ERR("error running on sl reply callback\n");
				return -1;
			}
			if(unlikely(ctx.run_flags & DROP_R_F)) {
				LM_DBG("drop flag set - skip forwarding the reply\n");
				return 0;
			}
			/* let the core forward the reply */
			return 1;
		}
	}
	return 1;
}


int t_reply_with_body(struct cell *trans, unsigned int code, str *text,
		str *body, str *new_header, str *to_tag)
{
	struct lump_rpl *hdr_lump;
	struct lump_rpl *body_lump;
	str s_to_tag;
	str rpl;
	int ret;
	struct bookmark bm;

	if(to_tag) {
		s_to_tag.s = to_tag->s;
		s_to_tag.len = to_tag->len;
	} else {
		s_to_tag.len = 0;
	}

	/* mark the transaction as replied */
	if(code >= 200)
		set_kr(REQ_RPLD);

	/* add the lumps for new_header and for body (by bogdan) */
	if(new_header && new_header->len) {
		hdr_lump = add_lump_rpl(trans->uas.request, new_header->s,
				new_header->len, LUMP_RPL_HDR);
		if(!hdr_lump) {
			LM_ERR("cannot add hdr lump\n");
			goto error;
		}
	} else {
		hdr_lump = 0;
	}

	/* body lump */
	if(body && body->len) {
		body_lump = add_lump_rpl(
				trans->uas.request, body->s, body->len, LUMP_RPL_BODY);
		if(body_lump == 0) {
			LM_ERR("cannot add body lump\n");
			goto error_1;
		}
	} else {
		body_lump = 0;
	}

	rpl.s = build_res_buf_from_sip_req(code, text, &s_to_tag,
			trans->uas.request, (unsigned int *)&rpl.len, &bm);

	/* since the msg (trans->uas.request) is a clone into shm memory, to avoid
	 * memory leak or crashing (lumps are create in private memory) I will
	 * remove the lumps by myself here (bogdan) */
	if(hdr_lump) {
		unlink_lump_rpl(trans->uas.request, hdr_lump);
		free_lump_rpl(hdr_lump);
	}
	if(body_lump) {
		unlink_lump_rpl(trans->uas.request, body_lump);
		free_lump_rpl(body_lump);
	}

	if(rpl.s == 0) {
		LM_ERR("failed in doing build_res_buf_from_sip_req()\n");
		goto error;
	}

	LM_DBG("buffer computed\n");
	// frees 'res.s' ... no panic !
	ret = _reply_light(trans, rpl.s, rpl.len, code, s_to_tag.s, s_to_tag.len,
			1 /* lock replies */, &bm);
	/* this is ugly hack -- the function caller may wish to continue with
	 * transaction and I unref; however, there is now only one use from
	 * vm/fifo_vm_reply and I'm currently to lazy to export UNREF; -jiri
	 */
	UNREF(trans);

	return ret;
error_1:
	if(hdr_lump) {
		unlink_lump_rpl(trans->uas.request, hdr_lump);
		free_lump_rpl(hdr_lump);
	}
error:
	return -1;
}

/* drops all the replies to make sure
 * that none of them is picked up again
 */
void t_drop_replies(int v)
{
	/* It is too risky to free the replies that are in shm mem
	at the middle of failure_route block, because other functions might
	need them as well. And it can also happen that the current reply is not yet
	in shm mem, we are just going to clone it. So better to set a flag
	and check it after failure_route has ended. (Miklos) */
	drop_replies = v;
}

int t_get_this_branch_instance(struct sip_msg *msg, str *instance)
{
	struct cell *t;
	if(!msg || !instance) {
		LM_ERR("Invalid params\n");
		return -1;
	}
	if(get_route_type() != BRANCH_FAILURE_ROUTE) {
		LM_ERR("Called t_get_this_branch_instance not in a"
			   " branch_failure_route\n");
		return -1;
	}

	t = 0;
	/* first get the transaction */
	if(t_check(msg, 0) == -1)
		return -1;
	if((t = get_t()) == 0) {
		LM_ERR("cannot check status for a reply"
			   " which has no T-state established\n");
		return -1;
	}
	*instance = t->uac[get_t_branch()].instance;
	return 1;
}

int t_get_this_branch_ruid(struct sip_msg *msg, str *ruid)
{
	struct cell *t;
	if(!msg || !ruid) {
		LM_ERR("Invalid params\n");
		return -1;
	}
	if(get_route_type() != BRANCH_FAILURE_ROUTE) {
		LM_ERR("Called t_get_this_branch_ruid not in a branch_failure_route\n");
		return -1;
	}

	t = 0;
	/* first get the transaction */
	if(t_check(msg, 0) == -1)
		return -1;
	if((t = get_t()) == 0) {
		LM_ERR("cannot check status for a reply "
			   "which has no T-state established\n");
		return -1;
	}
	*ruid = t->uac[get_t_branch()].ruid;
	return 1;
}


/*
 * Syntax:
 *
 * ":tm.reply:[response file]\n
 * code\n
 * reason\n
 * trans_id\n
 * to_tag\n
 * [new headers]\n
 * \n
 * [Body]\n
 * .\n
 * \n"
 */
void rpc_reply(rpc_t *rpc, void *c)
{
	int ret;
	struct cell *trans;
	tm_cell_t *orig_t = NULL;
	int orig_branch;
	unsigned int hash_index, label, code;
	str ti, body, headers, tag, reason;

	if(rpc->scan(c, "d", &code) < 1) {
		rpc->fault(c, 400, "Reply code expected");
		return;
	}

	if(rpc->scan(c, "S", &reason) < 1) {
		rpc->fault(c, 400, "Reason phrase expected");
		return;
	}

	if(rpc->scan(c, "S", &ti) < 1) {
		rpc->fault(c, 400, "Transaction ID expected");
		return;
	}

	if(rpc->scan(c, "S", &tag) < 1) {
		rpc->fault(c, 400, "To tag expected");
		return;
	}

	if(rpc->scan(c, "S", &headers) < 0)
		return;
	if(rpc->scan(c, "S", &body) < 0)
		return;

	if(sscanf(ti.s, "%u:%u", &hash_index, &label) != 2) {
		ERR("Invalid trans_id (%s)\n", ti.s);
		rpc->fault(c, 400, "Invalid transaction ID");
		return;
	}
	LM_DBG("hash_index=%u label=%u\n", hash_index, label);

	tm_get_tb(&orig_t, &orig_branch);
	if(t_lookup_ident(&trans, hash_index, label) < 0) {
		ERR("Lookup failed\n");
		rpc->fault(c, 481, "No such transaction");
		return;
	}

	/* it's refcounted now, t_reply_with body unrefs for me -- I can
	 * continue but may not use T anymore  */
	ret = t_reply_with_body(trans, code, &reason, &body, &headers, &tag);
	tm_set_tb(orig_t, orig_branch);

	if(ret < 0) {
		LM_ERR("Reply failed\n");
		rpc->fault(c, 500, "Reply failed");
		return;
	}
}

/*
 * Syntax of "t_reply_callid" :
 * code
 * reason
 * callid
 * cseq
 * to_tag
 * new headers
 * [Body]
*/
void rpc_reply_callid(rpc_t *rpc, void *c)
{
	int code;
	tm_cell_t *trans;
	tm_cell_t *orig_t = NULL;
	int orig_branch;
	str reason = {0, 0};
	str totag = {0, 0};
	str hdrs = {0, 0};
	str body = {0, 0};
	str callid = {0, 0};
	str cseq = {0, 0};
	int n;

	if(rpc->scan(c, "d", &code) < 1) {
		rpc->fault(c, 400, "Reply code expected");
		return;
	}

	if(rpc->scan(c, "S", &reason) < 1) {
		rpc->fault(c, 400, "Reason phrase expected");
		return;
	}

	if(rpc->scan(c, "S", &callid) < 1) {
		rpc->fault(c, 400, "Call-ID expected");
		return;
	}

	if(rpc->scan(c, "S", &cseq) < 1) {
		rpc->fault(c, 400, "CSeq expected");
		return;
	}

	if(rpc->scan(c, "S", &totag) < 1) {
		rpc->fault(c, 400, "To tag expected");
		return;
	}

	if(rpc->scan(c, "S", &hdrs) < 0) {
		rpc->fault(c, 500, "Read error");
		return;
	}
	if(rpc->scan(c, "S", &body) < 0) {
		rpc->fault(c, 500, "Read error");
		return;
	}

	tm_get_tb(&orig_t, &orig_branch);
	if(t_lookup_callid(&trans, callid, cseq) < 0) {
		rpc->fault(c, 404, "Transaction not found");
		return;
	}

	/* it's refcounted now, t_reply_with body unrefs for me -- I can
	 * continue but may not use T anymore  */
	n = t_reply_with_body(trans, code, &reason, &body, &hdrs, &totag);
	tm_set_tb(orig_t, orig_branch);

	if(n < 0) {
		rpc->fault(c, 500, "Reply failed");
		return;
	}
}

/*
 * Syntax:
 *
 * ":tm.retransmit_reply:[response file]\n
 * callid
 * cseq
 * \n"
 */
void rpc_retransmit_reply_callid(rpc_t *rpc, void *c)
{
	int ret;
	tm_cell_t *trans;
	tm_cell_t *orig_t = NULL;
	int orig_branch;
	str callid = {0, 0};
	str cseq = {0, 0};

	if(rpc->scan(c, "S", &callid) < 1) {
		rpc->fault(c, 400, "Call-ID expected");
		return;
	}

	if(rpc->scan(c, "S", &cseq) < 1) {
		rpc->fault(c, 400, "CSeq expected");
		return;
	}

	tm_get_tb(&orig_t, &orig_branch);
	if(t_lookup_callid(&trans, callid, cseq) < 0) {
		rpc->fault(c, 404, "Transaction not found");
		return;
	}
	/* it is refcounted now */
	ret = t_retransmit_reply(trans);
	UNREF(trans);
	tm_set_tb(orig_t, orig_branch);

	if(ret < 0) {
		LM_ERR("Reply retransmission failed\n");
		rpc->fault(c, 500, "Reply retransmission failed");
		return;
	}
}

/*
 * Syntax:
 *
 * ":tm.retransmit_reply:[response file]\n
 * trans_id\n
 * \n"
 */
void rpc_retransmit_reply(rpc_t *rpc, void *c)
{
	int ret;
	tm_cell_t *trans;
	tm_cell_t *orig_t = NULL;
	int orig_branch;
	unsigned int hash_index, label;
	str ti;

	if(rpc->scan(c, "S", &ti) < 1) {
		rpc->fault(c, 400, "Transaction ID expected");
		return;
	}

	if(sscanf(ti.s, "%u:%u", &hash_index, &label) != 2) {
		ERR("Invalid trans_id (%s)\n", ti.s);
		rpc->fault(c, 400, "Invalid transaction ID");
		return;
	}
	LM_DBG("hash_index=%u label=%u\n", hash_index, label);

	tm_get_tb(&orig_t, &orig_branch);
	if(t_lookup_ident(&trans, hash_index, label) < 0) {
		ERR("Lookup failed\n");
		rpc->fault(c, 481, "No such transaction");
		return;
	}

	/* it is refcounted now */
	ret = t_retransmit_reply(trans);
	UNREF(trans);
	tm_set_tb(orig_t, orig_branch);

	if(ret < 0) {
		LM_ERR("Reply retransmission failed\n");
		rpc->fault(c, 500, "Reply retransmission failed");
		return;
	}
}

/**
 * re-entrant locking of reply mutex
 */
void tm_reply_mutex_lock(tm_cell_t *t)
{
	int mypid;

	mypid = my_pid();
	if(likely(atomic_get(&t->reply_locker_pid) != mypid)) {
		lock(&t->reply_mutex);
		atomic_set(&t->reply_locker_pid, mypid);
	} else {
		/* locked within the same process that called us*/
		t->reply_rec_lock_level++;
	}
}

/**
 * re-entrant unlocking of reply mutex
 */
void tm_reply_mutex_unlock(tm_cell_t *t)
{
	if(likely(t->reply_rec_lock_level == 0)) {
		atomic_set(&t->reply_locker_pid, 0);
		unlock(&t->reply_mutex);
	} else {
		/* recursive locked => decrease rec. lock count */
		t->reply_rec_lock_level--;
	}
}
