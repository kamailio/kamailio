/**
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

/**
 * Module loading for QuickJS-ng:
 * - CommonJS require() in the style of node.js (module, exports,
 *   __filename, __dirname, caching, cyclic dependencies), compatible
 *   with the require() of the app_jsdt module
 * - ES module loader (import) using the same path resolution
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <sys/stat.h>

#include "../../core/dprint.h"

#include "app_jsquick_modules.h"

#define JSQUICK_MODCACHE_NAME "__ksr_module_cache__"
#define JSQUICK_CJS_PREFIX \
	"(function(exports,require,module,__filename,__dirname){"
#define JSQUICK_CJS_SUFFIX "\n})"

/**
 * load a file in a malloc'ed, zero terminated buffer
 */
char *jsquick_read_file(const char *filename, size_t *plen)
{
	FILE *f = NULL;
	struct stat st;
	char *buf = NULL;
	size_t len = 0;

	if(stat(filename, &st) != 0) {
		LM_ERR("unable to get file length: %s\n", filename);
		return NULL;
	}
	buf = (char *)malloc(st.st_size + 1);
	if(buf == NULL) {
		LM_ERR("unable to allocate buffer memory to load javascript file\n");
		return NULL;
	}
	f = fopen(filename, "rb");
	if(f == NULL) {
		LM_ERR("cannot open file: %s\n", filename);
		free(buf);
		return NULL;
	}
	len = fread((void *)buf, 1, st.st_size, f);
	fclose(f);
	if(len == 0) {
		LM_ERR("empty content: %s\n", filename);
		free(buf);
		return NULL;
	}
	buf[len] = '\0';
	if(plen)
		*plen = len;
	return buf;
}

/**
 * resolve module id against parent path; out must have PATH_MAX size
 * - absolute ids are used as they are
 * - other ids are relative to the directory of the parent
 * - '.js' extension is added if missing
 */
int jsquick_resolve_path(const char *req, const char *parent, char *out)
{
	char rpath[PATH_MAX];
	char *ptr = NULL;
	size_t rlen;

	if(req == NULL || req[0] == '\0')
		return -1;
	if(strlen(req) >= PATH_MAX)
		return -1;

	rpath[0] = '\0';
	if(req[0] == '/') {
		strcpy(rpath, req);
	} else {
		if(parent != NULL && parent[0] != '\0') {
			if(strlen(parent) >= PATH_MAX)
				return -1;
			strcpy(rpath, parent);
			ptr = strrchr(rpath, '/');
			if(ptr) {
				ptr[1] = '\0';
			} else {
				rpath[0] = '\0';
			}
		}
		if(strlen(rpath) + strlen(req) >= PATH_MAX)
			return -1;
		strcat(rpath, req);
	}
	rlen = strlen(rpath);
	if(rlen < 3 || strcmp(rpath + rlen - 3, ".js") != 0) {
		if(rlen + 3 >= PATH_MAX)
			return -1;
		strcat(rpath, ".js");
	}
	if(realpath(rpath, out) == NULL)
		return -1;
	return 0;
}

/**
 * get (create if needed) the modules cache object
 */
static JSValue jsquick_modcache_get(JSContext *ctx)
{
	JSValue global;
	JSValue cache;

	global = JS_GetGlobalObject(ctx);
	cache = JS_GetPropertyStr(ctx, global, JSQUICK_MODCACHE_NAME);
	if(!JS_IsObject(cache)) {
		JS_FreeValue(ctx, cache);
		cache = JS_NewObject(ctx);
		/* writable + configurable, not enumerable */
		JS_DefinePropertyValueStr(ctx, global, JSQUICK_MODCACHE_NAME,
				JS_DupValue(ctx, cache),
				JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
	}
	JS_FreeValue(ctx, global);
	return cache;
}

static JSValue jsquick_require(JSContext *ctx, JSValueConst this_val, int argc,
		JSValueConst *argv, int magic, JSValueConst *data);

/**
 * build a require() function bound to the given parent file path
 */
static JSValue jsquick_require_new(JSContext *ctx, const char *parent)
{
	JSValue pval;
	JSValue fn;

	pval = JS_NewString(ctx, parent);
	fn = JS_NewCFunctionData2(ctx, jsquick_require, "require", 1, 0, 1, &pval);
	JS_FreeValue(ctx, pval);
	return fn;
}

/**
 * CommonJS require(id)
 */
static JSValue jsquick_require(JSContext *ctx, JSValueConst this_val, int argc,
		JSValueConst *argv, int magic, JSValueConst *data)
{
	const char *id = NULL;
	const char *parent = NULL;
	char resolved[PATH_MAX];
	char dname[PATH_MAX];
	char *src = NULL;
	char *wsrc = NULL;
	char *p = NULL;
	size_t slen = 0;
	size_t wlen = 0;
	JSValue cache = JS_UNDEFINED;
	JSValue module = JS_UNDEFINED;
	JSValue exports = JS_UNDEFINED;
	JSValue fn = JS_UNDEFINED;
	JSValue req = JS_UNDEFINED;
	JSValue r = JS_UNDEFINED;
	JSValue fargs[5];
	JSValue ret = JS_EXCEPTION;

	if(argc < 1 || !JS_IsString(argv[0])) {
		return JS_ThrowTypeError(ctx, "invalid module id");
	}
	id = JS_ToCString(ctx, argv[0]);
	if(id == NULL)
		return JS_EXCEPTION;
	parent = JS_ToCString(ctx, data[0]);
	if(parent == NULL) {
		JS_FreeCString(ctx, id);
		return JS_EXCEPTION;
	}
	if(jsquick_resolve_path(id, parent, resolved) < 0) {
		JS_ThrowReferenceError(ctx, "could not resolve module '%s'", id);
		goto done;
	}

	cache = jsquick_modcache_get(ctx);
	module = JS_GetPropertyStr(ctx, cache, resolved);
	if(JS_IsObject(module)) {
		/* already loaded or being loaded (cyclic dependency) */
		ret = JS_GetPropertyStr(ctx, module, "exports");
		goto done;
	}
	JS_FreeValue(ctx, module);

	src = jsquick_read_file(resolved, &slen);
	if(src == NULL) {
		module = JS_UNDEFINED;
		JS_ThrowReferenceError(ctx, "could not load module '%s'", resolved);
		goto done;
	}
	wlen = sizeof(JSQUICK_CJS_PREFIX) - 1 + slen + sizeof(JSQUICK_CJS_SUFFIX)
		   - 1;
	wsrc = (char *)malloc(wlen + 1);
	if(wsrc == NULL) {
		module = JS_UNDEFINED;
		JS_ThrowOutOfMemory(ctx);
		goto done;
	}
	p = wsrc;
	memcpy(p, JSQUICK_CJS_PREFIX, sizeof(JSQUICK_CJS_PREFIX) - 1);
	p += sizeof(JSQUICK_CJS_PREFIX) - 1;
	memcpy(p, src, slen);
	p += slen;
	memcpy(p, JSQUICK_CJS_SUFFIX, sizeof(JSQUICK_CJS_SUFFIX) - 1);
	p += sizeof(JSQUICK_CJS_SUFFIX) - 1;
	*p = '\0';

	module = JS_NewObject(ctx);
	exports = JS_NewObject(ctx);
	JS_SetPropertyStr(ctx, module, "exports", JS_DupValue(ctx, exports));
	JS_SetPropertyStr(ctx, module, "id", JS_NewString(ctx, resolved));
	JS_SetPropertyStr(ctx, module, "filename", JS_NewString(ctx, resolved));
	JS_SetPropertyStr(ctx, module, "loaded", JS_FALSE);
	/* cache before evaluation to support cyclic dependencies */
	JS_SetPropertyStr(ctx, cache, resolved, JS_DupValue(ctx, module));

	fn = JS_Eval(ctx, wsrc, wlen, resolved, JS_EVAL_TYPE_GLOBAL);
	if(JS_IsException(fn)) {
		goto failed;
	}
	req = jsquick_require_new(ctx, resolved);
	strcpy(dname, resolved);
	p = strrchr(dname, '/');
	if(p != NULL) {
		if(p == dname)
			p[1] = '\0';
		else
			*p = '\0';
	}
	fargs[0] = exports;
	fargs[1] = req;
	fargs[2] = module;
	fargs[3] = JS_NewString(ctx, resolved);
	fargs[4] = JS_NewString(ctx, dname);
	r = JS_Call(ctx, fn, exports, 5, (JSValueConst *)fargs);
	JS_FreeValue(ctx, fargs[3]);
	JS_FreeValue(ctx, fargs[4]);
	if(JS_IsException(r)) {
		goto failed;
	}
	JS_FreeValue(ctx, r);
	JS_SetPropertyStr(ctx, module, "loaded", JS_TRUE);
	/* module.exports may have been replaced */
	ret = JS_GetPropertyStr(ctx, module, "exports");
	goto done;

failed:
	/* remove from cache so a later require() retries */
	{
		JSAtom a = JS_NewAtom(ctx, resolved);
		JSValue exc = JS_GetException(ctx);
		JS_DeleteProperty(ctx, cache, a, 0);
		JS_FreeAtom(ctx, a);
		JS_Throw(ctx, exc);
	}
	ret = JS_EXCEPTION;

done:
	JS_FreeValue(ctx, req);
	JS_FreeValue(ctx, fn);
	JS_FreeValue(ctx, exports);
	JS_FreeValue(ctx, module);
	JS_FreeValue(ctx, cache);
	if(wsrc)
		free(wsrc);
	if(src)
		free(src);
	JS_FreeCString(ctx, parent);
	JS_FreeCString(ctx, id);
	return ret;
}

/**
 *
 */
int jsquick_modules_require_init(JSContext *ctx, const char *base)
{
	JSValue global;
	JSValue req;
	int ret;

	global = JS_GetGlobalObject(ctx);
	req = jsquick_require_new(ctx, (base != NULL) ? base : "");
	ret = JS_SetPropertyStr(ctx, global, "require", req);
	JS_FreeValue(ctx, global);
	return (ret < 0) ? -1 : 0;
}

/**
 * ES modules - normalize specifier to an absolute path
 */
static char *jsquick_esm_normalize(
		JSContext *ctx, const char *base_name, const char *name, void *opaque)
{
	char resolved[PATH_MAX];

	if(jsquick_resolve_path(name, base_name, resolved) < 0) {
		JS_ThrowReferenceError(ctx, "could not resolve module '%s'", name);
		return NULL;
	}
	return js_strdup(ctx, resolved);
}

/**
 * ES modules - load and compile
 */
static JSModuleDef *jsquick_esm_loader(
		JSContext *ctx, const char *module_name, void *opaque)
{
	char *buf;
	size_t len = 0;
	JSValue fval;
	JSModuleDef *m;

	buf = jsquick_read_file(module_name, &len);
	if(buf == NULL) {
		JS_ThrowReferenceError(ctx, "could not load module '%s'", module_name);
		return NULL;
	}
	fval = JS_Eval(ctx, buf, len, module_name,
			JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY);
	free(buf);
	if(JS_IsException(fval))
		return NULL;
	m = (JSModuleDef *)JS_VALUE_GET_PTR(fval);
	JS_FreeValue(ctx, fval);
	return m;
}

/**
 *
 */
void jsquick_modules_esm_init(JSRuntime *rt)
{
	JS_SetModuleLoaderFunc(rt, jsquick_esm_normalize, jsquick_esm_loader, NULL);
}
