# wolfSSL TLS Module

**Authors**

- Shih-Ping Chan, <shihping.chan@gmail.com>

Copyright © 2022 Chan Shih-Ping

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Quick Start](#quick-start)
  - [Important Notes](#important-notes)
  - [Compiling the wolfSSL TLS Module](#compiling-the-wolfssl-tls-module)
  - [Support for externalized keys (PKCS#11)](#support-for-externalized-keys-pkcs11)
  - [Parameters](#parameters)
    - [`crl`](#crl)
    - [`verify_server_name`](#verify_server_name)
    - [`renegotiation`](#renegotiation)
  - [Additional RPC Commands](#additional-rpc-commands)
    - [`tls.domains`](#tlsdomains)

## Admin Guide

### Overview

This module implements the TLS transport for Kamailio using the [wolfSSL library](https://www.wolfssl.com) (https://www.wolfssl.com). To enable it, the module must be configured and loaded and the *enable_tls=yes* core setting must set. This module is mutually exclusive with the *tls* module.

The module no longer supports multi-process mode and requires the global config `tcp_main_threads = 1 or 2`. All wolfSSL functions run in the `PROC_TCP_MAIN` process. Shared memory and pthreads monkey-patching are not used.

This module is derived from the [tls](https://kamailio.org/docs/modules/stable/modules/tls.html) module and adapted to wolfSSL. Credit goes to the authors of the tls module.

This module builds from wolfSSL 5.2.0 onwards, against the wolfSSL library of the platform: see [Compiling the wolfSSL TLS Module](#compiling-the-wolfssl-tls-module).

This user is referred to the documentation of the [tls](https://kamailio.org/docs/modules/stable/modules/tls.html) module for configuration and other information. Not all configuration keys are implemented (e.g., protocol versions — defaults to 1.2+ and cipher suites). The event route `tls:connection-out` is not supported.

### Quick Start

The default kamailio.cfg file has basic TLS support included, it has to be enabled with "#!define WITH_TLS" directive.

**Example: Quick Start Basic Config**

```
...
#...
loadmodule "sl.so"
loadmodule "tls_wolfssl.so"
#... refer to Quick Start of tls module
#... for further configuration
...
```

### Important Notes

The wolfSSL TLS module is intended to be compiled with a recent version of wolfSSL - 5.8.4+ is recommended.

tls_method sets the TLS versions as in the tls module, with TLSv1.2 as the minimum when the method sets none. TLSv1.0 and TLSv1.1 need a wolfSSL build with them enabled: a minimum below the lowest version of the build is raised to it, and a method limited to versions outside the build fails at startup. A server profile matched by server_name is selected after the TLS version is negotiated, so the tls_method of the default server profile for the socket applies.

For reference the ideal build flags are:

```
...
# - --enable-cryptocb-rsa-pad (wolfSSL 5.9.4+) lets PKCS#11 use the RSA padding
#   mechanisms (PKCS#1 v1.5, OAEP, PSS) for HSMs that refuse raw RSA; older
#   wolfSSL: EXTRA_CFLAGS="-DWOLF_CRYPTO_CB_RSA_PAD" instead
# - Debian currently builds without it
./configure --enable-distro --enable-pkcs11 --enable-cryptocb-rsa-pad

# additional flags may be used: e.g. what Debian uses on forky for its libwolfssl44 / libwolfssl-dev
./configure \
    --enable-distro --enable-ech --enable-hpke --enable-jni \
    --enable-jobserver=no --enable-memcached --enable-quic --enable-qt --enable-pkcs11 \
    --enable-cryptocb-rsa-pad \
    --enable-writedup --disable-asm --disable-crl-monitor --disable-examples \
    --disable-silent-rules
...
```

### Compiling the wolfSSL TLS Module

The module builds against the wolfSSL library of the platform, found with pkg-config (`wolfssl.pc`): install its development package, e.g. *libwolfssl-dev* on Debian/Ubuntu (*wolfssl-devel* on RPM based distributions). The library must be built with PKCS#11 support (`-DHAVE_PKCS11`, configure option `--enable-pkcs11`), as Debian/Ubuntu do.

wolfSSL does not use semantic versioning: a release can change the soname of the library (e.g. wolfSSL 5.8.4 provides `libwolfssl.so.44`, 5.9.4 `libwolfssl.so.46`). The module links the soname it was built against, so rebuild it after a wolfSSL upgrade that changes the soname. Otherwise Kamailio does not start: “could not open module tls_wolfssl.so: libwolfssl.so.46: cannot open shared object file”. Packagers: rebuild the tls_wolfssl package with each such wolfSSL upgrade.

With the development package installed, compiling the module is as simple as:

```
...
make -C modules/tls_wolfssl
# cmake
cd build; make tls_wolfssl
...
```

If the platform has no wolfSSL package, or one without PKCS#11 support, build and install wolfSSL 5.9.4 (the version the module is tested with), using the flags from the notes above:

```
...
curl -LO https://github.com/wolfSSL/wolfssl/archive/refs/tags/v5.9.4-stable.tar.gz
tar xzf v5.9.4-stable.tar.gz
cd wolfssl-5.9.4-stable
./autogen.sh
./configure --prefix=/usr/local --enable-distro --enable-pkcs11 \
    --enable-cryptocb-rsa-pad --disable-examples
make -j$(nproc)
sudo make install
# add /usr/local/lib to the loader path where it is not there (e.g. RHEL)
echo /usr/local/lib | sudo tee /etc/ld.so.conf.d/wolfssl.conf
sudo ldconfig
...
```

The install provides `/usr/local/lib/pkgconfig/wolfssl.pc`. Point pkg-config at it when building Kamailio (with cmake, in a new build directory, so the search runs again):

```
...
export PKG_CONFIG_PATH=/usr/local/lib/pkgconfig
make -C modules/tls_wolfssl
# cmake
cmake -S . -B build -DINCLUDE_MODULES="tls_wolfssl"
cd build; make tls_wolfssl
...
```

### Support for externalized keys (PKCS#11)

The module supports loading keys from PKCS#11 and up to 8 tokens are supported. The key naming convention follows [RFC 7512 (PKCS#11 URI)](https://www.rfc-editor.org/rfc/rfc7512.html):

```
...
# - in tls.cfg these URIs to refer to PKCS#11 keys
# - this format is a subset of RFC 7512
#
private_key = pkcs11:token=MyToken;object=MyPrivateKey?module-path=/usr/lib64/libsoftokn3.so&pin-value=12345678[pin-source=....]
...
```

The string value itself cannot contain spaces so, e.g `token=NSS%20Certificate%20DB`, allows URL-encoding. The `pin-source` parameter supports redirection for security:

- `pin-source=file:/path/to/pin` (Read from file)
- `pin-source=env:MY_PIN_VAR` (Read from environment)

### Parameters

Important differences to the tls module

#### `crl`

The value is a *folder* containing PEM CRL files with extension `.pem`.

#### `verify_server_name`

Same as in the tls module, with two differences. wolfSSL accepts partial wildcards in the server certificate (e.g., a Subject Alternative Name `a*.example.com` matches `ab.example.com`), because it ignores the no-partial-wildcards flag during the handshake. Certificates from public CAs carry full left-most label wildcards only (`*.example.com`), so the difference concerns private CAs.

On a client profile with `verify_client` set to optional_no_ca, the name is still checked when the certificate chain verifies; the tls module accepts any name there.

#### `renegotiation`

Not supported; the parameter has no effect. wolfSSL as packaged by Debian (built with *--enable-distro*, see the flags above) and the bundled wolfSSL (*--enable-all*) are built without secure renegotiation, and the module does not request it. A renegotiation from the peer is refused:

- As TLS client: the connection stays on the original session (the server may close it).
- As TLS server: the connection is closed.

The connection information (`$tls_*` variables, `tls.list`) always matches the initial handshake.

### Additional RPC Commands

Supports the same RPC command as the tls module with some additions.

#### `tls.domains`

Lists internal domain configuration that was configured in `tls.cfg`. Complements [tls.options](https://kamailio.org/docs/modules/stable/modules/tls.html#tls.r.tls.options), see the [tls](https://kamailio.org/docs/modules/stable/modules/tls.html) module, which retrieves TLS settings directly from the Kamailio routing script.
