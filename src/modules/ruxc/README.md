# RUXC Module

**Authors**

- Daniel-Constantin Mierla, asipto.com, <miconda@gmail.com>, <http://www.asipto.com>

**Editors**

- Daniel-Constantin Mierla, <miconda@gmail.com>

Copyright © 2021 http://www.asipto.com

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`http_timeout` (int)](#http_timeout-int)
    - [`http_timeout_connect` (int)](#http_timeout_connect-int)
    - [`http_timeout_read` (int)](#http_timeout_read-int)
    - [`http_timeout_write` (int)](#http_timeout_write-int)
    - [`http_tlsmode` (int)](#http_tlsmode-int)
    - [`http_reuse` (int)](#http_reuse-int)
    - [`http_retry` (int)](#http_retry-int)
    - [`http_logtype` (int)](#http_logtype-int)
    - [`http_debug` (int)](#http_debug-int)
  - [Functions](#functions)
    - [`ruxc_http_get(url, hdrs, respv)`](#ruxc_http_geturl-hdrs-respv)
    - [`ruxc_http_post(url, body, hdrs, respv)`](#ruxc_http_posturl-body-hdrs-respv)
    - [`ruxc_http_delete(url, body, hdrs, respv)`](#ruxc_http_deleteurl-body-hdrs-respv)
  - [Installation](#installation)

## Admin Guide

### Overview

The module exports utility functions based on libruxc.

Among them are function to perform HTTP GET and POST queries.

The ruxc project is available at: <https://github.com/miconda/ruxc>.

### Dependencies

#### Kamailio Modules

The following modules must be installed (but not loaded) to use this module:

- *none*.

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *libruxc*.

### Parameters

#### `http_timeout` (int)

The interval in milliseconds after which the HTTP GET or POST query times out. It is the overall timeout, including DNS resolution, connecting time, redirects, and reading the response body. Slow DNS resolution may cause a request to exceed the timeout, because the DNS request cannot be interrupted with the available APIs. It takes precedence over http_timeout_read() and http_timeout_write(), but not http_timeout_connect. See also the comments in 'https://github.com/algesten/ureq/blob/main/src/agent.rs'.

Use 0 to disable setting it in the library.

*Default value is 5000 (5 secs).*

**Example: Set `http_timeout` parameter**

```
...
modparam("ruxc", "http_timeout", 2000)
...
```

#### `http_timeout_connect` (int)

The interval in milliseconds after which to give up on connecting to the HTTP/S server. If http_timeout is set, this one takes precedence. The library beneath has a default 30 seconds connect timeout.

Use 0 to disable setting it in the library.

*Default value is 5000 (5 secs).*

**Example: Set `http_timeout_connect` parameter**

```
...
modparam("ruxc", "http_timeout_connect", 2000)
...
```

#### `http_timeout_read` (int)

The interval in milliseconds after which the read on HTTP/S connection socket timeouts. If http_timeout is set, it takes precedence.

Use 0 to disable setting it in the library.

*Default value is 5000 (5 secs).*

**Example: Set `http_timeout_read` parameter**

```
...
modparam("ruxc", "http_timeout_read", 2000)
...
```

#### `http_timeout_write` (int)

The interval in milliseconds after which the write on HTTP/S connection socket timeouts. If http_timeout is set, it takes precedence.

Use 0 to disable setting it in the library.

*Default value is 5000 (5 secs).*

**Example: Set `http_timeout_write` parameter**

```
...
modparam("ruxc", "http_timeout_write", 2000)
...
```

#### `http_tlsmode` (int)

The mode to connect over TLS to HTTPS sites: 0 accept all certificates; 1 - accept trusted certificates.

*Default value is 0 (accept all certificates).*

**Example: Set `http_tlsmode` parameter**

```
...
modparam("ruxc", "http_tlsmode", 1)
...
```

#### `http_reuse` (int)

Set to 1 in order to reuse the connection for all requests (each Kamailio process has its own connection). Useful to avoid TCP connect (and TLS handshake) when all requests are performed against the same HTTP/S server.

Set to 2 in order to keep connections per base URL (scheme://host:port) indexed in a hash map. Useful when doing HTTP/S requests to many servers.

*Default value is 0 (new connection for each request).*

**Example: Set `http_reuse` parameter**

```
...
modparam("ruxc", "http_reuse", 1)
...
```

#### `http_retry` (int)

How many times to retry if the HTTP request does not get a 200 OK response.

*Default value is 0 (no retry).*

**Example: Set `http_retry` parameter**

```
...
modparam("ruxc", "http_retry", 2)
...
```

#### `http_logtype` (int)

Set the log type for libruxc http functions: 0 - stdout; 1 - syslog.

*Default value is 0.*

**Example: Set `http_logtype` parameter**

```
...
modparam("ruxc", "http_logtype", 1)
...
```

#### `http_debug` (int)

Set the debug mode for libruxc http functions: 0 - no debug; 1 - errors; 2 - debug.

*Default value is 0.*

**Example: Set `http_debug` parameter**

```
...
modparam("ruxc", "http_debug", 1)
...
```

### Functions

#### `ruxc_http_get(url, hdrs, respv)`

Perform a HTTP GET request to "url", storing the response body in the "respv" variable. The "hdrs" can be empty string to skip setting them. The first two parameters can contain variables that are evaluated at runtime. The "respv" has to be the name of a writable variable.

The function returns response code of HTTP reply or negative value if something went wrong.

This function can be used from ANY_ROUTE.

**Example: `ruxc_http_get()` usage**

```
...
ruxc_http_get("http://api.com/index.php?r_uri=$(ru{s.escape.param})&f_uri=$(fu{s.escape.param})",
       "", "X-Token: abc", "$var(result)");
switch ($rc) {
    ...
}
...
```

#### `ruxc_http_post(url, body, hdrs, respv)`

Perform a HTTP POST request to "url", storing the response body in the "respv" variable. The "body" and "hdrs" can be empty strings to skip setting them. The first three parameters can contain variables that are evaluated at runtime. The "respv" has to be the name of a writable variable.

The function returns response code of HTTP reply or negative value if something went wrong.

This function can be used from ANY_ROUTE.

**Example: `ruxc_http_post()` usage**

```
...
ruxc_http_post("http://api.com/index.php?r_uri=$(ru{s.escape.param})&f_uri=$(fu{s.escape.param})",
       "", "X-Token: abc", "$var(result)");
switch ($rc) {
    ...
}
...
```

#### `ruxc_http_delete(url, body, hdrs, respv)`

Perform a HTTP DELETE request to "url", storing the response body in the "respv" variable. The "body" and "hdrs" can be empty strings to skip setting them. The first three parameters can contain variables that are evaluated at runtime. The "respv" has to be the name of a writable variable.

The function returns response code of HTTP reply or negative value if something went wrong.

This function can be used from ANY_ROUTE.

**Example: `ruxc_http_delete()` usage**

```
...
ruxc_http_delete("http://api.com/index.php?r_uri=$(ru{s.escape.param})&f_uri=$(fu{s.escape.param})",
       "", "X-Token: abc", "$var(result)");
switch ($rc) {
    ...
}
...
```

### Installation

The module needs "libruxc" library, which is provided by "ruxc" project from https://github.com/miconda/ruxc/. The library is implemented in Rust language, with generated C API and library. Until the libruxc is going to be packaged in OS distributions, the ruxc module can be compiled by copying ruxc.h and libruxc.a files in the folder of the module.

To generate the libruxc.a file, it requires to have Rust language installed and its environment configured, then run the following commands:

**Example: Libruxc Usage**

```
...
git clone https://github.com/miconda/ruxc
cd ruxc
cargo build --release
cp include/ruxc.h target/release/libruxc.a \
    /path/to/kamailio/src/modules/ruxc/

cd /path/to/kamailio/
make include_modules="ruxc ..." cfg
make all
make install

## or compiling individual module for use inside source tree
# make modules modules=src/modules/ruxc
...
```

For more details about compilation and installation of libruxc, see: <https://github.com/miconda/ruxc>.
