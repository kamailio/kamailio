#!/usr/bin/env python3
"""
url_mask_lint.py -- flag log calls that print a connection URL plain.

Proposed CI check (separable follow-up to the url_mask_password series):
scan the C sources for LM_* log macro calls whose arguments carry a
database or connection URL value (a db_url-style variable, an ->url
field, a NATS server string, ...) and report every call that does not
pass the value through url_mask_password() from src/core/url_mask.h.

Deliberate exclusions (allowlisted below): components whose URL cannot
carry a password by design or that offer a separate credential field --
db_redis (db_pass parameter), db_text (file paths), cluster:// names,
websocket and media-node URLs (no credentials), and the kazoo AMQP
client URLs, which are a separate mechanism outside this census.

Usage: url_mask_lint.py [srcdir]   (default: src)
Exit code: number of flagged call sites, capped at 125; 0 means clean.
"""

import os
import re
import sys

LOG_MACRO = re.compile(r"\b(LM_ERR|LM_INFO|LM_DBG|LM_WARN|LM_NOTICE|LM_CRIT)\s*\(")
URL_VALUE = re.compile(
    r"(db_url\b|_dburl\b|pdb_url\b|->url\b|url->|\.url\.(s|len)\b)"
)
STRING_LITERALS = re.compile(r'"(?:\\.|[^"\\])*"')

ALLOWLIST_PREFIXES = (
    "src/modules/db_redis/",
    "src/modules/db_text/",
    "src/modules/websocket/",
    "src/modules/lwsc/",
    "src/modules/lost/",
    "src/modules/lrkproxy/",
    "src/modules/http_client/",
    "src/modules/jwt3/",
    "src/modules/ldap/",
    "src/modules/kazoo/kz_amqp.c",
    "src/modules/log_http/",
    "src/modules/db_cluster/dbcl_api.c",
)
# media node URLs carry no credentials
ALLOWLIST_ARG = re.compile(r"(rn_url|ln_url|wsurl)")


def iter_calls(text):
    for m in LOG_MACRO.finditer(text):
        start = m.end()
        depth = 1
        i = start
        while i < len(text) and depth:
            ch = text[i]
            if ch == '"' or ch == "'":
                # skip over string/char literals so parens inside
                # them do not unbalance the call scan
                i += 1
                while i < len(text) and text[i] != ch:
                    if text[i] == "\\":
                        i += 1
                    i += 1
            elif ch == "(":
                depth += 1
            elif ch == ")":
                depth -= 1
            i += 1
        yield m.start(), text[start : i - 1]


def main():
    srcdir = sys.argv[1] if len(sys.argv) > 1 else "src"
    flagged = 0
    for dirpath, _dirs, files in os.walk(srcdir):
        for name in sorted(files):
            if not name.endswith(".c"):
                continue
            path = os.path.join(dirpath, name)
            rel = os.path.relpath(path, os.path.dirname(srcdir.rstrip("/")) or ".")
            if rel.startswith(ALLOWLIST_PREFIXES):
                continue
            text = open(path, errors="replace").read()
            for pos, args in iter_calls(text):
                if "url_mask_password" in args:
                    continue
                values = STRING_LITERALS.sub('""', args)
                if not URL_VALUE.search(values):
                    # the nats startup line prints its server string
                    # through a plain local variable
                    if not (name == "nats_mod.c"
                            and re.search(r"\b(sc|url)\b", values)):
                        continue
                if ALLOWLIST_ARG.search(values):
                    continue
                line = text[:pos].count("\n") + 1
                flat = " ".join(args.split())[:110]
                print(f"{path}:{line}: {flat}")
                flagged += 1
    print(f"url_mask_lint: {flagged} unmasked URL log site(s)", file=sys.stderr)
    return min(flagged, 125)


if __name__ == "__main__":
    sys.exit(main())
