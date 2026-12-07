#
# TLS module makefile
#
#
# WARNING: do not run this directly, it should be run by the main Makefile

include ../../Makefile.defs
auto_gen=
NAME=tls_wolfssl.so

# the platform wolfssl (pkg-config)
WOLFSSL_LIBS ?= $(shell pkg-config wolfssl --libs)
WOLFSSL_INCLUDES ?= $(shell pkg-config wolfssl --cflags)

LIBS += $(WOLFSSL_LIBS)
INCLUDES += $(WOLFSSL_INCLUDES)

include ../../Makefile.modules
