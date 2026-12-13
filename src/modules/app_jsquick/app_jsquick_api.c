/**
 * Copyright (C) 2017 Daniel-Constantin Mierla (asipto.com)
 * Copyright (C) 2026 Victor Adascalitei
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
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *
 */

#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <limits.h>
#include <sys/stat.h>

#include "../../core/dprint.h"
#include "../../core/pvar.h"
#include "../../core/sr_module.h"
#include "../../core/mem/shm.h"
#include "../../core/rpc.h"
#include "../../core/rpc_lookup.h"

#include "quickjs.h"
#include "app_jsquick_modules.h"
#include "app_jsquick_kemi_export.h"
#include "app_jsquick_api.h"

static int jsquick_sr_kemi_register_libs(JSContext *J);

typedef struct _sr_jsquick_env
{
	JSRuntime *R;  /* runtime shared by the two contexts */
	JSContext *J;  /* context for jsquick_dostring()/jsquick_dofile() */
	JSContext *JJ; /* context for the loaded script */
	sip_msg_t *msg;
	unsigned int flags;
	unsigned int nload; /* number of scripts loaded */
} sr_jsquick_env_t;

static sr_jsquick_env_t _sr_J_env = {0};

str _sr_jsquick_load_file = STR_NULL;
str _sr_jsquick_load_dir = STR_NULL;
int _sr_jsquick_mode = 1;

static int *_sr_jsquick_reload_version = NULL;
static int _sr_jsquick_local_version = 0;

/**
 *
 */
sr_jsquick_env_t *jsquick_sr_env_get(void)
{
	return &_sr_J_env;
}

/**
 *
 */
int jsquick_sr_initialized(void)
{
	if(_sr_J_env.J == NULL)
		return 0;

	return 1;
}

/**
 *
 */
#define JSQUICK_SR_EXIT_THROW_STR "~~ksr~exit~~"

static str _sr_kemi_jsquick_exit_string = str_init(JSQUICK_SR_EXIT_THROW_STR);

/**
 *
 */
str *sr_kemi_jsquick_exit_string_get(void)
{
	return &_sr_kemi_jsquick_exit_string;
}

/**
 * return 1 if the exception value is the KSR.x.exit() marker
 */
static int jsquick_is_exit_exception(JSContext *ctx, JSValueConst exc)
{
	const char *s;
	size_t len = 0;
	int ret = 0;

	if(!JS_IsString(exc))
		return 0;
	s = JS_ToCStringLen(ctx, &len, exc);
	if(s == NULL)
		return 0;
	if(len == _sr_kemi_jsquick_exit_string.len
			&& memcmp(s, _sr_kemi_jsquick_exit_string.s, len) == 0) {
		ret = 1;
	}
	JS_FreeCString(ctx, s);
	return ret;
}

/**
 * log the pending exception of the context and clear it
 * - return 1 if it was the KSR.x.exit() marker, 0 otherwise
 */
static int jsquick_log_exception(JSContext *ctx, const char *prefix)
{
	JSValue exc;
	JSValue stack;
	const char *s = NULL;
	const char *ss = NULL;

	exc = JS_GetException(ctx);
	if(jsquick_is_exit_exception(ctx, exc)) {
		LM_DBG("ksr exit call from js\n");
		JS_FreeValue(ctx, exc);
		return 1;
	}
	s = JS_ToCString(ctx, exc);
	if(JS_IsError(exc)) {
		stack = JS_GetPropertyStr(ctx, exc, "stack");
		if(!JS_IsUndefined(stack)) {
			ss = JS_ToCString(ctx, stack);
		}
		JS_FreeValue(ctx, stack);
	}
	if(ss != NULL) {
		LM_ERR("%s: %s\n%s", prefix, (s) ? s : "unknown", ss);
	} else {
		LM_ERR("%s: %s\n", prefix, (s) ? s : "unknown");
	}
	if(ss)
		JS_FreeCString(ctx, ss);
	if(s)
		JS_FreeCString(ctx, s);
	JS_FreeValue(ctx, exc);
	/* a nested exception may be raised by to-string conversion */
	if(JS_HasException(ctx)) {
		JS_FreeValue(ctx, JS_GetException(ctx));
	}
	return 0;
}

/**
 * run pending promise jobs
 */
static void jsquick_run_jobs(JSContext *ctx)
{
	JSRuntime *rt;
	JSContext *jctx = NULL;

	rt = JS_GetRuntime(ctx);
	while(JS_IsJobPending(rt)) {
		if(JS_ExecutePendingJob(rt, &jctx) < 0) {
			jsquick_log_exception(jctx, "error in js pending job");
		}
	}
}

/**
 * evaluate a zero terminated buffer
 * - return 0 on success, 1 on KSR.x.exit(), -1 on error
 */
static int jsquick_eval_buf(
		JSContext *ctx, const char *buf, size_t len, const char *fname)
{
	JSValue r;

	r = JS_Eval(ctx, buf, len, fname, JS_EVAL_TYPE_GLOBAL);
	if(JS_IsException(r)) {
		if(jsquick_log_exception(ctx, "JS failed running") == 1)
			return 1;
		return -1;
	}
	JS_FreeValue(ctx, r);
	jsquick_run_jobs(ctx);
	return 0;
}

/**
 *
 */
static JSValue sr_kemi_jsquick_return_int(JSContext *J, sr_kemi_t *ket, int rc)
{
	if(ket->rtype == SR_KEMIP_INT) {
		return JS_NewInt32(J, rc);
	}
	if(ket->rtype == SR_KEMIP_BOOL && rc != SR_KEMI_FALSE) {
		return JS_TRUE;
	}
	return JS_FALSE;
}

/**
 *
 */
static JSValue sr_kemi_jsquick_return_xval(
		JSContext *J, sr_kemi_t *ket, sr_kemi_xval_t *rx)
{
	switch(rx->vtype) {
		case SR_KEMIP_NONE:
			return JS_UNDEFINED;
		case SR_KEMIP_INT:
			return JS_NewInt32(J, rx->v.n);
		case SR_KEMIP_LONG:
			return JS_NewInt64(J, (int64_t)rx->v.l);
		case SR_KEMIP_STR:
			return JS_NewStringLen(J, rx->v.s.s, rx->v.s.len);
		case SR_KEMIP_BOOL:
			return (rx->v.n != SR_KEMI_FALSE) ? JS_TRUE : JS_FALSE;
		case SR_KEMIP_ARRAY:
			LM_ERR("unsupported return type: array\n");
			sr_kemi_xval_free(rx);
			return JS_NULL;
		case SR_KEMIP_DICT:
			LM_ERR("unsupported return type: map\n");
			sr_kemi_xval_free(rx);
			return JS_NULL;
		case SR_KEMIP_XVAL:
			/* unknown content - return false */
			return JS_FALSE;
		case SR_KEMIP_NULL:
			return JS_NULL;
		default:
			/* unknown type - return false */
			return JS_FALSE;
	}
}


/**
 * KSR.x.exit()
 */
static JSValue jsquick_sr_exit(
		JSContext *J, JSValueConst this_val, int argc, JSValueConst *argv)
{
	return JS_Throw(J, JS_NewStringLen(J, _sr_kemi_jsquick_exit_string.s,
							   _sr_kemi_jsquick_exit_string.len));
}

/**
 * KSR.x.drop()
 */
static JSValue jsquick_sr_drop(
		JSContext *J, JSValueConst this_val, int argc, JSValueConst *argv)
{
	sr_kemi_core_set_drop(NULL);
	return JS_Throw(J, JS_NewStringLen(J, _sr_kemi_jsquick_exit_string.s,
							   _sr_kemi_jsquick_exit_string.len));
}


/**
 * KSR.x.modf(fname, ...)
 */
static JSValue jsquick_sr_modf(
		JSContext *J, JSValueConst this_val, int argc, JSValueConst *argv)
{
	int ret;
	const char *jsquickv[MAX_ACTIONS];
	char *mparams[MAX_ACTIONS];
	int i;
	int mod_type;
	struct run_act_ctx ra_ctx;
	struct action *act;
	ksr_cmd_export_t *expf;
	sr_jsquick_env_t *env_J;

	ret = 1;
	act = NULL;
	memset(jsquickv, 0, MAX_ACTIONS * sizeof(char *));
	memset(mparams, 0, MAX_ACTIONS * sizeof(char *));
	env_J = jsquick_sr_env_get();
	if(env_J->msg == NULL)
		goto error;

	if(argc == 0) {
		LM_ERR("name of module function not provided\n");
		goto error;
	}
	if(argc >= MAX_ACTIONS) {
		LM_ERR("too many parameters\n");
		goto error;
	}
	/* first is function name, then parameters */
	for(i = 0; i < argc; i++) {
		if(!JS_IsString(argv[i])) {
			LM_ERR("invalid parameter type (%d)\n", i);
			goto error;
		}
		jsquickv[i] = JS_ToCString(J, argv[i]);
		if(jsquickv[i] == NULL) {
			LM_ERR("failed to get parameter (%d)\n", i);
			goto error;
		}
	}
	LM_DBG("request to execute cfg function '%s'\n", jsquickv[0]);
	/* pkg copy only parameters */
	for(i = 1; i < argc; i++) {
		mparams[i] = (char *)pkg_malloc(strlen(jsquickv[i]) + 1);
		if(mparams[i] == NULL) {
			PKG_MEM_ERROR;
			goto error;
		}
		strcpy(mparams[i], jsquickv[i]);
	}

	expf = find_export_record((char *)jsquickv[0], argc - 1, 0);
	if(expf == NULL) {
		LM_ERR("function '%s' is not available\n", jsquickv[0]);
		goto error;
	}
	/* check fixups */
	if(expf->fixup != NULL && expf->free_fixup == NULL) {
		LM_ERR("function '%s' has fixup - cannot be used\n", jsquickv[0]);
		goto error;
	}
	switch(expf->param_no) {
		case 0:
			mod_type = MODULE0_T;
			break;
		case 1:
			mod_type = MODULE1_T;
			break;
		case 2:
			mod_type = MODULE2_T;
			break;
		case 3:
			mod_type = MODULE3_T;
			break;
		case 4:
			mod_type = MODULE4_T;
			break;
		case 5:
			mod_type = MODULE5_T;
			break;
		case 6:
			mod_type = MODULE6_T;
			break;
		case VAR_PARAM_NO:
			mod_type = MODULEX_T;
			break;
		default:
			LM_ERR("unknown/bad definition for function '%s' (%d params)\n",
					jsquickv[0], expf->param_no);
			goto error;
	}

	act = mk_action(mod_type, argc + 1 /* number of (type, value) pairs */,
			MODEXP_ST, expf,	   /* function */
			NUMBER_ST, argc - 1,   /* parameter number */
			STRING_ST, mparams[1], /* param. 1 */
			STRING_ST, mparams[2], /* param. 2 */
			STRING_ST, mparams[3], /* param. 3 */
			STRING_ST, mparams[4], /* param. 4 */
			STRING_ST, mparams[5], /* param. 5 */
			STRING_ST, mparams[6]  /* param. 6 */
	);

	if(act == NULL) {
		LM_ERR("action structure could not be created for '%s'\n", jsquickv[0]);
		goto error;
	}

	/* handle fixups */
	if(expf->fixup) {
		if(argc == 1) {
			/* no parameters */
			if(expf->fixup(0, 0) < 0) {
				LM_ERR("Error in fixup (0) for '%s'\n", jsquickv[0]);
				goto error;
			}
		} else {
			for(i = 1; i < argc; i++) {
				if(expf->fixup(&(act->val[i + 1].u.data), i) < 0) {
					LM_ERR("Error in fixup (%d) for '%s'\n", i, jsquickv[0]);
					goto error;
				}
				act->val[i + 1].type = MODFIXUP_ST;
			}
		}
	}
	init_run_actions_ctx(&ra_ctx);
	ret = do_action(&ra_ctx, act, env_J->msg);

	/* free fixups */
	if(expf->fixup) {
		for(i = 1; i < argc; i++) {
			if((act->val[i + 1].type == MODFIXUP_ST)
					&& (act->val[i + 1].u.data)) {
				expf->free_fixup(&(act->val[i + 1].u.data), i);
			}
		}
	}
	goto done;

error:
	ret = -1;

done:
	if(act != NULL)
		pkg_free(act);
	for(i = 0; i < MAX_ACTIONS; i++) {
		if(mparams[i] != NULL)
			pkg_free(mparams[i]);
		if(jsquickv[i] != NULL)
			JS_FreeCString(J, jsquickv[i]);
	}
	return JS_NewInt32(J, ret);
}


static const JSCFunctionListEntry _sr_kemi_x_J_Map[] = {
		JS_CFUNC_DEF("exit", 0, jsquick_sr_exit),
		JS_CFUNC_DEF("drop", 0, jsquick_sr_drop),
		JS_CFUNC_DEF("modf", 1, jsquick_sr_modf),
};

/**
 * load all .js files from a directory in a single zero terminated buffer
 */
static char *jsquick_read_dir(const char *path, size_t *plen)
{
	DIR *directory = NULL;
	struct dirent *dir_entry = NULL;
	char full_path_to_file[PATH_MAX];
	char *buf = NULL;
	char *fbuf = NULL;
	char *nbuf = NULL;
	size_t flen = 0;
	size_t total_len = 0;
	size_t name_len = 0;

	directory = opendir(path);
	if(directory == NULL) {
		LM_ERR("cannot open directory: %s\n", path);
		return NULL;
	}
	while((dir_entry = readdir(directory)) != NULL) {
		if(strcmp(dir_entry->d_name, ".") == 0
				|| strcmp(dir_entry->d_name, "..") == 0) {
			continue; /* skip current and parent directories */
		}
		/* check if the file has a .js extension */
		name_len = strlen(dir_entry->d_name);
		if(name_len < 3
				|| strcmp(dir_entry->d_name + name_len - 3, ".js") != 0) {
			continue;
		}
		snprintf(full_path_to_file, PATH_MAX, "%s/%s", path, dir_entry->d_name);
		LM_DBG("loading js script file: %s from folder %s\n", dir_entry->d_name,
				path);
		fbuf = jsquick_read_file(full_path_to_file, &flen);
		if(fbuf == NULL) {
			goto error;
		}
		/* +1 for new line separator, +1 for zero termination */
		nbuf = (char *)realloc(buf, total_len + flen + 2);
		if(nbuf == NULL) {
			LM_ERR("unable to allocate buffer memory to load javascript "
				   "files\n");
			free(fbuf);
			goto error;
		}
		buf = nbuf;
		memcpy(buf + total_len, fbuf, flen);
		total_len += flen;
		buf[total_len++] = '\n';
		buf[total_len] = '\0';
		free(fbuf);
	}
	closedir(directory);
	if(buf == NULL) {
		LM_ERR("no js files in directory: %s\n", path);
		return NULL;
	}
	*plen = total_len;
	return buf;

error:
	closedir(directory);
	if(buf != NULL)
		free(buf);
	return NULL;
}

/**
 *
 */
int jsquick_sr_init_mod(void)
{
	if(_sr_jsquick_reload_version == NULL) {
		_sr_jsquick_reload_version = (int *)shm_malloc(sizeof(int));
		if(_sr_jsquick_reload_version == NULL) {
			SHM_MEM_ERROR;
			return -1;
		}
		*_sr_jsquick_reload_version = 0;
	}
	memset(&_sr_J_env, 0, sizeof(sr_jsquick_env_t));

	return 0;
}

/**
 *
 */
static int jsquick_kemi_load_script(JSContext *ctx)
{
	char *buf = NULL;
	size_t len = 0;
	const char *fname = NULL;
	int ret;

	if(_sr_jsquick_load_dir.s != NULL && _sr_jsquick_load_dir.len > 0) {
		LM_DBG("loading js script directory: %.*s\n", _sr_jsquick_load_dir.len,
				_sr_jsquick_load_dir.s);
		buf = jsquick_read_dir(_sr_jsquick_load_dir.s, &len);
		if(buf == NULL) {
			LM_ERR("failed to load js directory file: %.*s\n",
					_sr_jsquick_load_dir.len, _sr_jsquick_load_dir.s);
			return -1;
		}
		fname = _sr_jsquick_load_dir.s;
	} else {
		LM_DBG("loading js script file: %.*s\n", _sr_jsquick_load_file.len,
				_sr_jsquick_load_file.s);
		buf = jsquick_read_file(_sr_jsquick_load_file.s, &len);
		if(buf == NULL) {
			LM_ERR("failed to load js script file: %.*s\n",
					_sr_jsquick_load_file.len, _sr_jsquick_load_file.s);
			return -1;
		}
		fname = _sr_jsquick_load_file.s;
	}
	ret = jsquick_eval_buf(ctx, buf, len, fname);
	free(buf);
	return (ret < 0) ? -1 : 0;
}

/**
 * create a new load context and evaluate the script in it
 * - a new context is needed for each (re)load, because the global
 *   lexical declarations (let, const, class) cannot be redeclared
 * - return the new context or NULL on error
 */
static JSContext *jsquick_load_ctx_new(void)
{
	char base[PATH_MAX];
	JSContext *ctx;

	ctx = JS_NewContext(_sr_J_env.R);
	if(ctx == NULL) {
		LM_ERR("cannot create load JS context (load)\n");
		return NULL;
	}
	if(_sr_jsquick_mode == 1) {
		/* require() resolves relative to the script file, or to
		 * a file inside the scripts directory */
		if(_sr_jsquick_load_dir.s != NULL && _sr_jsquick_load_dir.len > 0) {
			snprintf(base, PATH_MAX, "%.*s/-", _sr_jsquick_load_dir.len,
					_sr_jsquick_load_dir.s);
		} else {
			snprintf(base, PATH_MAX, "%.*s", _sr_jsquick_load_file.len,
					_sr_jsquick_load_file.s);
		}
		if(jsquick_modules_require_init(ctx, base) < 0) {
			LM_ERR("failed to initialize require()\n");
			goto error;
		}
	}
	if(jsquick_sr_kemi_register_libs(ctx) < 0) {
		goto error;
	}
	if(jsquick_kemi_load_script(ctx) < 0) {
		goto error;
	}
	return ctx;

error:
	JS_FreeContext(ctx);
	return NULL;
}

/**
 *
 */
int jsquick_sr_init_child(int rank)
{
	memset(&_sr_J_env, 0, sizeof(sr_jsquick_env_t));
	_sr_J_env.R = JS_NewRuntime();
	if(_sr_J_env.R == NULL) {
		LM_ERR("cannot create JS runtime\n");
		return -1;
	}
	jsquick_modules_esm_init(_sr_J_env.R);

	_sr_J_env.J = JS_NewContext(_sr_J_env.R);
	if(_sr_J_env.J == NULL) {
		LM_ERR("cannot create JS context (exec)\n");
		return -1;
	}
	if(jsquick_sr_kemi_register_libs(_sr_J_env.J) < 0) {
		return -1;
	}
	if((_sr_jsquick_load_file.s != NULL && _sr_jsquick_load_file.len > 0)
			|| (_sr_jsquick_load_dir.s != NULL
					&& _sr_jsquick_load_dir.len > 0)) {
		_sr_J_env.JJ = jsquick_load_ctx_new();
		if(_sr_J_env.JJ == NULL) {
			return -1;
		}
	}
	LM_DBG("JS initialized!\n");
	return 0;
}

/**
 *
 */
void jsquick_sr_destroy(void)
{
	if(_sr_J_env.J != NULL) {
		JS_FreeContext(_sr_J_env.J);
		_sr_J_env.J = NULL;
	}
	if(_sr_J_env.JJ != NULL) {
		JS_FreeContext(_sr_J_env.JJ);
		_sr_J_env.JJ = NULL;
	}
	if(_sr_J_env.R != NULL) {
		JS_FreeRuntime(_sr_J_env.R);
		_sr_J_env.R = NULL;
	}
	memset(&_sr_J_env, 0, sizeof(sr_jsquick_env_t));
}

/**
 *
 */
int jsquick_kemi_reload_script(void)
{
	int v;
	JSContext *ctx;

	if((_sr_jsquick_load_file.s == NULL && _sr_jsquick_load_file.len <= 0)
			&& (_sr_jsquick_load_dir.s == NULL
					&& _sr_jsquick_load_dir.len <= 0)) {
		LM_WARN("script file path not provided\n");
		return -1;
	}
	if(_sr_jsquick_reload_version == NULL) {
		LM_WARN("reload not enabled\n");
		return -1;
	}
	if(_sr_J_env.JJ == NULL) {
		LM_ERR("load JS context not created\n");
		return -1;
	}

	v = *_sr_jsquick_reload_version;
	if(v == _sr_jsquick_local_version) {
		/* same version */
		return 0;
	}
	LM_DBG("reloading js script file: %.*s (%d => %d)\n",
			_sr_jsquick_load_file.len, _sr_jsquick_load_file.s,
			_sr_jsquick_local_version, v);
	/* load in a new context, switch to it only if loading succeeded */
	ctx = jsquick_load_ctx_new();
	if(ctx == NULL) {
		LM_ERR("failed to reload js script, keeping the previous one\n");
	} else {
		JS_FreeContext(_sr_J_env.JJ);
		_sr_J_env.JJ = ctx;
	}
	_sr_jsquick_local_version = v;
	return 0;
}

/**
 *
 */
int app_jsquick_run_ex(
		sip_msg_t *msg, char *func, char *p1, char *p2, char *p3, int emode)
{
	int n;
	int ret;
	sip_msg_t *bmsg;
	JSContext *ctx;
	JSValue global;
	JSValue fn;
	JSValue r;
	JSValue argv[3];

	if(_sr_J_env.JJ == NULL) {
		LM_ERR("js loading state not initialized (call: %s)\n", func);
		return -1;
	}
	/* check the script version loaded */
	jsquick_kemi_reload_script();

	ctx = _sr_J_env.JJ;
	LM_DBG("executing js function: [[%s]]\n", func);
	global = JS_GetGlobalObject(ctx);
	fn = JS_GetPropertyStr(ctx, global, func);
	JS_FreeValue(ctx, global);
	if(!JS_IsFunction(ctx, fn)) {
		JS_FreeValue(ctx, fn);
		if(emode) {
			LM_ERR("no such function [%s] in js scripts\n", func);
			return -1;
		}
		return 1;
	}
	n = 0;
	if(p1 != NULL) {
		argv[n++] = JS_NewString(ctx, p1);
		if(p2 != NULL) {
			argv[n++] = JS_NewString(ctx, p2);
			if(p3 != NULL) {
				argv[n++] = JS_NewString(ctx, p3);
			}
		}
	}
	bmsg = _sr_J_env.msg;
	_sr_J_env.msg = msg;
	r = JS_Call(ctx, fn, JS_UNDEFINED, n, (JSValueConst *)argv);
	ret = 1;
	if(JS_IsException(r)) {
		if(jsquick_log_exception(ctx, "error from js") != 1) {
			LM_ERR("error executing: %s\n", func);
			ret = -1;
		}
	} else {
		JS_FreeValue(ctx, r);
		jsquick_run_jobs(ctx);
	}
	_sr_J_env.msg = bmsg;
	while(n > 0) {
		JS_FreeValue(ctx, argv[--n]);
	}
	JS_FreeValue(ctx, fn);

	return ret;
}

/**
 *
 */
int app_jsquick_run(sip_msg_t *msg, char *func, char *p1, char *p2, char *p3)
{
	return app_jsquick_run_ex(msg, func, p1, p2, p3, 1);
}

/**
 *
 */
int app_jsquick_runstring(sip_msg_t *msg, char *script)
{
	int ret;
	sip_msg_t *bmsg;

	if(_sr_J_env.JJ == NULL) {
		LM_ERR("js loading state not initialized (call: %s)\n", script);
		return -1;
	}

	jsquick_kemi_reload_script();

	LM_DBG("running js string: [[%s]]\n", script);
	bmsg = _sr_J_env.msg;
	_sr_J_env.msg = msg;
	ret = jsquick_eval_buf(_sr_J_env.JJ, script, strlen(script), "<runstring>");
	_sr_J_env.msg = bmsg;
	return (ret < 0) ? -1 : 1;
}

/**
 *
 */
int app_jsquick_dostring(sip_msg_t *msg, char *script)
{
	int ret;
	sip_msg_t *bmsg;

	LM_DBG("executing js string: [[%s]]\n", script);
	bmsg = _sr_J_env.msg;
	_sr_J_env.msg = msg;
	ret = jsquick_eval_buf(_sr_J_env.J, script, strlen(script), "<dostring>");
	_sr_J_env.msg = bmsg;
	return (ret < 0) ? -1 : 1;
}

/**
 *
 */
int app_jsquick_dofile(sip_msg_t *msg, char *script)
{
	int ret;
	sip_msg_t *bmsg;
	char *buf;
	size_t len = 0;

	LM_DBG("executing js file: [[%s]]\n", script);
	buf = jsquick_read_file(script, &len);
	if(buf == NULL) {
		LM_ERR("failed to load js script file: %s\n", script);
		return -1;
	}
	bmsg = _sr_J_env.msg;
	_sr_J_env.msg = msg;
	ret = jsquick_eval_buf(_sr_J_env.J, buf, len, script);
	_sr_J_env.msg = bmsg;
	free(buf);
	return (ret < 0) ? -1 : 1;
}

/**
 * line number of the js code calling the kemi function
 * - slow (builds an Error with backtrace), used only for latency logging
 */
static int jsquick_caller_line(JSContext *J)
{
	JSValue err;
	JSValue stack;
	const char *s;
	const char *p;
	const char *e;
	const char *c;
	int line = 0;

	err = JS_NewError(J);
	stack = JS_GetPropertyStr(J, err, "stack");
	s = JS_ToCString(J, stack);
	if(s != NULL) {
		/* frames: "    at fname (file:line:col)", skip native ones */
		for(p = s; p != NULL && *p != '\0'; p = (e) ? e + 1 : NULL) {
			e = strchr(p, '\n');
			c = (e) ? e : p + strlen(p);
			while(c > p && (*(c - 1) == ')' || *(c - 1) == ' '))
				c--;
			/* c points after "line:col" - go back over ":col" */
			while(c > p && *(c - 1) >= '0' && *(c - 1) <= '9')
				c--;
			if(c <= p || *(c - 1) != ':')
				continue;
			c--;
			while(c > p && *(c - 1) >= '0' && *(c - 1) <= '9')
				c--;
			if(c <= p || *(c - 1) != ':')
				continue;
			line = atoi(c);
			break;
		}
		JS_FreeCString(J, s);
	}
	JS_FreeValue(J, stack);
	JS_FreeValue(J, err);
	return line;
}

/**
 *
 */
static JSValue sr_kemi_jsquick_exec_func_ex(
		JSContext *J, sr_kemi_t *ket, int argc, JSValueConst *argv)
{
	int i;
	int ret;
	size_t slen;
	sr_kemi_xval_t *xret;
	str *fname;
	str *mname;
	sr_kemi_xval_t vps[SR_KEMI_PARAMS_MAX];
	const char *cstrs[SR_KEMI_PARAMS_MAX];
	sr_jsquick_env_t *env_J;
	JSValue rv;
	int32_t n32;
	int64_t n64;

	env_J = jsquick_sr_env_get();

	if(env_J == NULL || env_J->msg == NULL || ket == NULL) {
		LM_ERR("invalid JS environment attributes or parameters\n");
		return JS_FALSE;
	}

	fname = &ket->fname;
	mname = &ket->mname;

	if(ket->ptypes[0] == SR_KEMIP_NONE) {
		if(ket->rtype == SR_KEMIP_XVAL) {
			xret = ((sr_kemi_xfm_f)(ket->func))(env_J->msg);
			return sr_kemi_jsquick_return_xval(J, ket, xret);
		} else {
			ret = ((sr_kemi_fm_f)(ket->func))(env_J->msg);
			return sr_kemi_jsquick_return_int(J, ket, ret);
		}
	}

	if(argc > SR_KEMI_PARAMS_MAX) {
		LM_ERR("too many parameters for: %.*s.%.*s\n", mname->len, mname->s,
				fname->len, fname->s);
		return JS_FALSE;
	}

	memset(vps, 0, SR_KEMI_PARAMS_MAX * sizeof(sr_kemi_xval_t));
	memset(cstrs, 0, SR_KEMI_PARAMS_MAX * sizeof(char *));
	for(i = 0; i < SR_KEMI_PARAMS_MAX; i++) {
		if(ket->ptypes[i] == SR_KEMIP_NONE) {
			break;
		}
		if(i >= argc) {
			LM_ERR("invalid number of parameters for: %.*s.%.*s\n", mname->len,
					mname->s, fname->len, fname->s);
			rv = JS_FALSE;
			goto done;
		}
		if(ket->ptypes[i] == SR_KEMIP_STR) {
			cstrs[i] = JS_ToCStringLen(J, &slen, argv[i]);
			if(cstrs[i] == NULL) {
				rv = JS_EXCEPTION;
				goto done;
			}
			vps[i].vtype = SR_KEMIP_STR;
			vps[i].v.s.s = (char *)cstrs[i];
			vps[i].v.s.len = (int)slen;
			LM_DBG("param[%d] for: %.*s is str: %.*s\n", i, fname->len,
					fname->s, vps[i].v.s.len, vps[i].v.s.s);
		} else if(ket->ptypes[i] == SR_KEMIP_INT) {
			if(JS_ToInt32(J, &n32, argv[i]) < 0) {
				rv = JS_EXCEPTION;
				goto done;
			}
			vps[i].vtype = SR_KEMIP_INT;
			vps[i].v.n = n32;
			LM_DBG("param[%d] for: %.*s is int: %d\n", i, fname->len, fname->s,
					vps[i].v.n);
		} else if(ket->ptypes[i] == SR_KEMIP_LONG) {
			if(JS_ToInt64(J, &n64, argv[i]) < 0) {
				rv = JS_EXCEPTION;
				goto done;
			}
			vps[i].vtype = SR_KEMIP_LONG;
			vps[i].v.l = (long)n64;
			LM_DBG("param[%d] for: %.*s is long int: %ld\n", i, fname->len,
					fname->s, vps[i].v.l);
		} else {
			LM_ERR("unknown parameter type %d (%d)\n", ket->ptypes[i], i);
			rv = JS_FALSE;
			goto done;
		}
	}

	xret = sr_kemi_exec_func(ket, env_J->msg, i, vps);
	/* convert before releasing the parameters - the result may refer them */
	rv = sr_kemi_jsquick_return_xval(J, ket, xret);

done:
	for(i = 0; i < SR_KEMI_PARAMS_MAX; i++) {
		if(cstrs[i] != NULL)
			JS_FreeCString(J, cstrs[i]);
	}
	return rv;
}

/**
 * single C function for all kemi exports - magic is the export index
 */
static JSValue sr_kemi_jsquick_exec_func(JSContext *J, JSValueConst this_val,
		int argc, JSValueConst *argv, int magic)
{
	sr_kemi_t *ket;
	JSValue ret;
	struct timeval tvb = {0}, tve = {0};
	struct timezone tz;
	unsigned int tdiff;

	ket = sr_kemi_jsquick_export_get(magic);
	if(unlikely(cfg_get(core, core_cfg, latency_limit_action) > 0)
			&& is_printable(cfg_get(core, core_cfg, latency_log))) {
		gettimeofday(&tvb, &tz);
	}

	ret = sr_kemi_jsquick_exec_func_ex(J, ket, argc, argv);

	if(unlikely(cfg_get(core, core_cfg, latency_limit_action) > 0)
			&& is_printable(cfg_get(core, core_cfg, latency_log))) {
		gettimeofday(&tve, &tz);
		tdiff = (tve.tv_sec - tvb.tv_sec) * 1000000
				+ (tve.tv_usec - tvb.tv_usec);
		if(tdiff >= cfg_get(core, core_cfg, latency_limit_action)) {
			LOG(cfg_get(core, core_cfg, latency_log),
					"alert - action KSR.%s%s%s(...)"
					" took too long [%u us] (line: %d)\n",
					(ket->mname.len > 0) ? ket->mname.s : "",
					(ket->mname.len > 0) ? "." : "", ket->fname.s, tdiff,
					jsquick_caller_line(J));
		}
	}

	return ret;
}

/**
 * add the kemi exports from kexp as functions to obj
 */
static int jsquick_kemi_add_functions(
		JSContext *J, JSValueConst obj, const char *oname, sr_kemi_t *kexp)
{
	int i;
	int k;
	int idx;
	JSValue fn;

	for(i = 0; kexp[i].func != NULL; i++) {
		LM_DBG("exporting %s.%s(...)\n", oname, kexp[i].fname.s);
		idx = sr_kemi_jsquick_export_associate(&kexp[i]);
		if(idx < 0) {
			LM_ERR("failed to associate kemi function with js export\n");
			return -1;
		}
		for(k = 0; k < SR_KEMI_PARAMS_MAX && kexp[i].ptypes[k] != SR_KEMIP_NONE;
				k++)
			;
		/* the length makes QuickJS pass undefined for missing arguments */
		fn = JS_NewCFunctionMagic(J, sr_kemi_jsquick_exec_func, kexp[i].fname.s,
				k, JS_CFUNC_generic_magic, idx);
		if(JS_IsException(fn)) {
			return -1;
		}
		if(JS_SetPropertyStr(J, obj, kexp[i].fname.s, fn) < 0) {
			return -1;
		}
	}
	return 0;
}

/**
 * create the KSR object (and KSR_<module> aliases) in the global object
 */
static int jsquick_open_KSR(JSContext *J)
{
	sr_kemi_module_t *emods = NULL;
	int emods_size = 0;
	int k;
	char mname[128];
	JSValue global;
	JSValue ksr;
	JSValue obj;
	int ret = -1;

	emods_size = sr_kemi_modules_size_get();
	emods = sr_kemi_modules_get();

	if(emods_size == 0 || emods[0].kexp == NULL) {
		LM_ERR("no kemi exports registered\n");
		return -1;
	}

	global = JS_GetGlobalObject(J);
	ksr = JS_NewObject(J);
	if(jsquick_kemi_add_functions(J, ksr, "KSR", emods[0].kexp) < 0) {
		goto done;
	}

	/* KSR.x - also as KSR_x global for compatibility */
	obj = JS_NewObject(J);
	JS_SetPropertyFunctionList(J, obj, _sr_kemi_x_J_Map,
			sizeof(_sr_kemi_x_J_Map) / sizeof(_sr_kemi_x_J_Map[0]));
	JS_SetPropertyStr(J, ksr, "x", JS_DupValue(J, obj));
	JS_SetPropertyStr(J, global, "KSR_x", obj);

	/* registered kemi modules */
	for(k = 1; k < emods_size; k++) {
		snprintf(mname, 128, "KSR_%s", emods[k].kexp[0].mname.s);
		obj = JS_NewObject(J);
		if(jsquick_kemi_add_functions(J, obj, mname, emods[k].kexp) < 0) {
			JS_FreeValue(J, obj);
			goto done;
		}
		JS_SetPropertyStr(
				J, ksr, emods[k].kexp[0].mname.s, JS_DupValue(J, obj));
		JS_SetPropertyStr(J, global, mname, obj);
		LM_DBG("initializing kemi sub-module: %s (%s)\n", mname,
				emods[k].kexp[0].mname.s);
	}
	ret = 0;
	LM_DBG("module 'KSR' has been initialized\n");

done:
	if(ret == 0) {
		JS_SetPropertyStr(J, global, "KSR", ksr);
	} else {
		JS_FreeValue(J, ksr);
	}
	JS_FreeValue(J, global);
	return ret;
}

/**
 *
 */
static int jsquick_sr_kemi_register_libs(JSContext *J)
{
	if(jsquick_open_KSR(J) < 0) {
		LM_ERR("failed to initialize KSR module\n");
		return -1;
	}
	return 0;
}

static const char *app_jsquick_rpc_reload_doc[2] = {
		"Reload javascript file", 0};


static void app_jsquick_rpc_reload(rpc_t *rpc, void *ctx)
{
	int v;
	void *vh;

	if((_sr_jsquick_load_file.s == NULL && _sr_jsquick_load_file.len <= 0)
			&& (_sr_jsquick_load_dir.s == NULL
					&& _sr_jsquick_load_dir.len <= 0)) {
		LM_WARN("script file path not provided\n");
		rpc->fault(ctx, 500, "No script file");
		return;
	}
	if(_sr_jsquick_reload_version == NULL) {
		LM_WARN("reload not enabled\n");
		rpc->fault(ctx, 500, "Reload not enabled");
		return;
	}

	v = *_sr_jsquick_reload_version;
	LM_INFO("marking for reload js script file: %.*s (%d => %d)\n",
			_sr_jsquick_load_file.len, _sr_jsquick_load_file.s,
			_sr_jsquick_local_version, v);
	*_sr_jsquick_reload_version += 1;

	if(rpc->add(ctx, "{", &vh) < 0) {
		rpc->fault(ctx, 500, "Server error");
		return;
	}
	rpc->struct_add(vh, "dd", "old", v, "new", *_sr_jsquick_reload_version);
}

static const char *app_jsquick_rpc_api_list_doc[2] = {
		"List kemi exports to javascript", 0};

static void app_jsquick_rpc_api_list(rpc_t *rpc, void *ctx)
{
	int i;
	int n;
	sr_kemi_t *ket;
	void *th;
	void *sh;
	void *ih;

	if(rpc->add(ctx, "{", &th) < 0) {
		rpc->fault(ctx, 500, "Internal error root reply");
		return;
	}
	n = 0;
	for(i = 0; i < SR_KEMI_JSQUICK_EXPORT_SIZE; i++) {
		ket = sr_kemi_jsquick_export_get(i);
		if(ket == NULL)
			continue;
		n++;
	}

	if(rpc->struct_add(th, "d[", "msize", n, "methods", &ih) < 0) {
		rpc->fault(ctx, 500, "Internal error array structure");
		return;
	}
	for(i = 0; i < SR_KEMI_JSQUICK_EXPORT_SIZE; i++) {
		ket = sr_kemi_jsquick_export_get(i);
		if(ket == NULL)
			continue;
		if(rpc->struct_add(ih, "{", "func", &sh) < 0) {
			rpc->fault(ctx, 500, "Internal error internal structure");
			return;
		}
		if(rpc->struct_add(sh, "SSSS", "ret",
				   sr_kemi_param_map_get_name(ket->rtype), "module",
				   &ket->mname, "name", &ket->fname, "params",
				   sr_kemi_param_map_get_params(ket->ptypes))
				< 0) {
			LM_ERR("failed to add the structure with attributes (%d)\n", i);
			rpc->fault(ctx, 500, "Internal error creating dest struct");
			return;
		}
	}
}

rpc_export_t app_jsquick_rpc_cmds[] = {
		{"app_jsquick.reload", app_jsquick_rpc_reload,
				app_jsquick_rpc_reload_doc, 0},
		{"app_jsquick.api_list", app_jsquick_rpc_api_list,
				app_jsquick_rpc_api_list_doc, 0},
		{0, 0, 0, 0}};

/**
 * register RPC commands
 */
int app_jsquick_init_rpc(void)
{
	if(rpc_register_array(app_jsquick_rpc_cmds) != 0) {
		LM_ERR("failed to register RPC commands\n");
		return -1;
	}
	return 0;
}
