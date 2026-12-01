# HTTP_ASYNC_CLIENT Module

**Authors**

- Federico Cabiddu, <federico.cabiddu@gmail.com>
- Giacomo Vacca, <giacomo.vacca@gmail.com>
- Camille Oudot, Orange, <camille.oudot@orange.com>

**Editors**

- Federico Cabiddu, <federico.cabiddu@gmail.com>

Copyright © 2016 Federico Cabiddu

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`workers` (integer)](#workers-integer)
    - [`connection_timeout` (integer)](#connection_timeout-integer)
    - [`hash_size` (integer)](#hash_size-integer)
    - [`tls_version` (integer)](#tls_version-integer)
    - [`tls_verify_host` (integer)](#tls_verify_host-integer)
    - [`tls_verify_peer` (integer)](#tls_verify_peer-integer)
    - [`curl_verbose` (integer)](#curl_verbose-integer)
    - [`curl_follow_redirect` (integer)](#curl_follow_redirect-integer)
    - [`memory_manager` (string)](#memory_manager-string)
    - [`tls_client_cert` (string)](#tls_client_cert-string)
    - [`tls_client_key` (string)](#tls_client_key-string)
    - [`tls_ca_path` (string)](#tls_ca_path-string)
    - [`tcp_keepalive` (integer)](#tcp_keepalive-integer)
    - [`tcp_ka_idle` (integer)](#tcp_ka_idle-integer)
    - [`tcp_ka_interval` (integer)](#tcp_ka_interval-integer)
    - [`max_reply_size` (integer)](#max_reply_size-integer)
  - [Functions](#functions)
    - [`http_async_query(url, route_name)`](#http_async_queryurl-route_name)
    - [`http_async_send(url, route_name)`](#http_async_sendurl-route_name)
    - [`http_async_send_xdata(url, route_name, xdata)`](#http_async_send_xdataurl-route_name-xdata)
  - [Pseudo Variables](#pseudo-variables)
  - [Statistics](#statistics)
    - [`requests`](#requests)
    - [`replies`](#replies)
    - [`errors`](#errors)
    - [`timeouts`](#timeouts)
  - [Remarks](#remarks)

## Admin Guide

### Overview

This module performs asynchronous HTTP queries.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *tm* - Transaction module
- *pv* - Pseudo-Variables module

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *libcurl* - https://curl.se/libcurl/
- *libevent* - https://libevent.org/

### Parameters

#### `workers` (integer)

Number of worker processes to be started to send HTTP requests and asynchronously handle responses.

*Default value is 1.*

**Example: Set `workers` parameter**

```
...
modparam("http_async_client", "workers", 2)
...
```

#### `connection_timeout` (integer)

Defines in milliseconds how long Kamailio waits for a response from HTTP server.

*Default value is 500ms.*

**Example: Set `connection_timeout` parameter**

```
...
modparam("http_async_client", "connection_timeout", 1000)
...
```

#### `hash_size` (integer)

The size of the hash table internally used to keep the requests. A larger table is much faster but consumes more memory. The hash size must be a power of two, otherwise it will be rounded down to the nearest power of two.

*Default value is 2048.*

**Example: Set `hash_size` parameter**

```
...
modparam("http_async_client", "hash_size", 1024)
...
```

#### `tls_version` (integer)

For HTTPS connections, what's the preferred SSL version. http://curl.haxx.se/libcurl/c/CURLOPT_SSLVERSION.html

*Default value is 0 (default SSL version).*

**Example: Set `tls_version` parameter**

```
...
modparam("http_async_client", "tls_version", 6)
...
```

#### `tls_verify_host` (integer)

For HTTPS connections, whether the client should verify the server host. http://curl.haxx.se/libcurl/c/CURLOPT_SSL_VERIFYHOST.html

*Default value is 2 (enabled).*

**Example: Set `tls_verify_host` parameter**

```
...
modparam("http_async_client", "tls_verify_host", 0)
...
```

#### `tls_verify_peer` (integer)

For HTTPS connections, whether the client should verify the server identity. http://curl.haxx.se/libcurl/c/CURLOPT_SSL_VERIFYPEER.html

*Default value is 1 (enabled).*

**Example: Set `tls_verify_peer` parameter**

```
...
modparam("http_async_client", "tls_verify_peer", 0)
...
```

#### `curl_verbose` (integer)

If defined to a non-zero value, extra information from cURL (request and response headers) will be included in the kamailio logs, with LM_INFO priority.

*Default value is 0 (disabled).*

**Example: Set `curl_verbose` parameter**

```
...
modparam("http_async_client", "curl_verbose", 1)
...
```

#### `curl_follow_redirect` (integer)

If defined to a non-zero value, will tell curl to follow HTTP 3xx redirects.

*Default value is 0 (disabled).*

**Example: Set `curl_follow_redirect` parameter**

```
...
modparam("http_async_client", "curl_follow_redirect", 1)
...
```

#### `memory_manager` (string)

Choose the memory manager used by curl:

- *shm*: curl will use kamailio's SHM pool and memory manager
- *sys*: curl will use the system memory and memory manager (malloc, free, ...)

*Note:* if this module is used in conjunction with another module using libcurl (http_client, utils, xcap, xcap_client), it must be loaded as first one for this parameter to have effect, otherwise curl will likely use the system memory allocator by default. On the other hand if the module is loaded before any other module using libcurl, all the modules will use the memory manager specified by this parameter.

*Default value "shm"*

**Example: Set `memory_manager` parameter**

```
...
modparam("http_async_client", "memory_manager", "sys")
...
```

#### `tls_client_cert` (string)

For HTTPS connections, the file path of the TLS client certificate to be used. http://curl.haxx.se/libcurl/c/CURLOPT_SSLCERT.html

*Default value is NULL (not used). Default type is PEM.*

**Example: Set `tls_client_cert` parameter**

```
...
modparam("http_async_client", "tls_client_cert", "/etc/kamailio/ssl/clientcert.pem")
...
```

#### `tls_client_key` (string)

For HTTPS connections, the file path of the TLS client certificate key. http://curl.haxx.se/libcurl/c/CURLOPT_SSLKEY.html

*Default value is NULL (not used).*

**Example: Set `tls_client_key` parameter**

```
...
modparam("http_async_client", "tls_client_key", "/etc/kamailio/ssl/clientcert.key")
...
```

#### `tls_ca_path` (string)

The path of the directory holding the CA certificates. http://curl.haxx.se/libcurl/c/CURLOPT_CAPATH.html

*Default value is NULL..*

**Example: Set `tls_ca_path` parameter**

```
...
modparam("http_async_client", "tls_ca_path", "/etc/kamailio/ssl/ca/")
...
```

#### `tcp_keepalive` (integer)

If defined to a non-zero value, TCP keepalive will be enabled on cURL connections.

*Requires libcurl \>= 7.25.0*

*Default value is 0 (disabled).*

**Example: Set `tcp_keepalive` parameter**

```
...
modparam("http_async_client", "tcp_keepalive", 1)
...
```

#### `tcp_ka_idle` (integer)

TCP keep-alive idle time wait value (in seconds).

*Default value is 0 (use cURL default value, 60s).*

**Example: Set `tcp_ka_idle` parameter**

```
...
modparam("http_async_client", "tcp_ka_idle", 30)
...
```

#### `tcp_ka_interval` (integer)

TCP keep-alive interval (in seconds).

*Default value is 0 (use cURL default value, 60s).*

**Example: Set `tcp_ka_interval` parameter**

```
...
modparam("http_async_client", "tcp_ka_interval", 120)
...
```

#### `max_reply_size` (integer)

Maximum allowed HTTP reply size in bytes. It's the limit for the whole reply, including the status line and headers, not only for the reply body. Exceeding the limit aborts the HTTP request, sets *\$http_ok* to false and *\$http_err* to the generic cURL write error. In comparison, the similar `maxdatasize` parameter in the http_client module limits only the returned body and doesn't abort reception of the full response.

*Default value is 0 (no limit on the reply size).*

**Example: Set `max_reply_size` parameter**

```
...
modparam("http_async_client", "max_reply_size", 8192)
...
```

### Functions

#### `http_async_query(url, route_name)`

Sends HTTP(S) request asynchronously to the URL given in “url” parameter, which is a string that may contain pseudo variables.

Parameter “route_name” defines the route to be executed upon reception of HTTP reply, on error or on timeout. If a transaction exists before calling *http_async_query()*, it will be paused and resumed in this route, while the routing script execution will be stopped. If executed in a transactionless context, or if *\$http_req(suspend)* is used not to suspend the transaction, the routing script execution will continue and the query result will be available in “route_name”.

Return value: 0 (stop script execution) on success in transaction context, 1 (continue script execution) in transaction-less context (or if \$http_req(suspend) is used), -1 on error.

This function can be used from ANY_ROUTE.

This method is executed asynchronously. The HTTP return code, body and error are returned in the module-specific \$http\_\* PVs (see below). See example on how to retrieve return values.

**Example: `http_async_query()` usage**

```
...
# create a transaction to be paused, and resumed in route[HTTP_REPLY]
t_newtran();
# GET
http_async_query("http://example.com/test.php?r_uri=$rU&f_uri=$fU", "HTTP_REPLY");
...
# POST
$http_req(body) = "{'r_uri':'" + $rU + "', 'f_uri':'" + $fU + "'}";
http_async_query("http://example.com/test.php", "HTTP_REPLY");
...
route[HTTP_REPLY] {
    if ($http_ok) {
        xlog("L_INFO", "route[HTTP_REPLY]: status $http_rs\n");
        xlog("L_INFO", "route[HTTP_REPLY]: body   $http_rb\n");
    } else {
        xlog("L_INFO", "route[HTTP_REPLY]: error  $http_err)\n");
    }
}
...
```

#### `http_async_send(url, route_name)`

Sends HTTP(S) request asynchronously to the URL given in “url” parameter, which is a string that may contain pseudo variables.

Parameter “route_name” defines the route to be executed upon reception of HTTP reply, on error or on timeout. Unlike *http_async_query()*, this function never suspends the current SIP transaction. The routing script execution continues immediately after the function call and, when the HTTP response is received, “route_name” is executed using an internal faked SIP request message.

Return value: 1 (continue script execution) on success, -1 on error.

This function can be used from ANY_ROUTE.

This method is executed asynchronously by the module worker processes. The HTTP return code, body and error are returned in the module-specific \$http\_\* PVs (see below) and are available inside the callback route.

**Example: `http_async_send()` usage**

```
...
http_async_send("https://example.com/test.php?r_uri=$rU", "HTTP_REPLY");

xinfo("HTTP query queued, SIP routing continues\n");

route[HTTP_REPLY] {
    xinfo("async callback for query $http_req_id\n");
    if ($http_ok) {
        xinfo("route[HTTP_REPLY]: status $http_rs\n");
        xinfo("route[HTTP_REPLY]: body   $http_rb\n");
    } else {
        xinfo("route[HTTP_REPLY]: error  $http_err\n");
    }
}
...
```

#### `http_async_send_xdata(url, route_name, xdata)`

Sends HTTP(S) request asynchronously to the URL given in “url” parameter, which is a string that may contain pseudo variables.

Parameter “route_name” defines the route to be executed upon reception of HTTP reply, on error or on timeout. Parameter “xdata” is a string that may contain pseudo variables and its evaluated value is propagated to the callback route via `$http_xdata`.

Like *http_async_send()*, this function never suspends the current SIP transaction. The routing script execution continues immediately after the function call and, when the HTTP response is received, “route_name” is executed using an internal faked SIP request message.

Return value: 1 (continue script execution) on success, -1 on error.

This function can be used from ANY_ROUTE.

**Example: `http_async_send_xdata()` usage**

```
...
http_async_send_xdata("https://example.com/test.php?r_uri=$rU",
    "HTTP_REPLY", "callid=" + $ci + ";from=" + $fu);

route[HTTP_REPLY] {
    xinfo("async callback for query $http_req_id xdata=$http_xdata\n");
}
...
```

### Pseudo Variables

The `$http_req_id` read-only variable can be used in REQUEST_ROUTE to retrieve the unique identifier for a query after sending it or in the HTTP callback route to retrieve the id of the query the reply belongs to. Useful mainly in non-transactional context.

**Example: `$http_req_id` variable usage**

```
...
$http_req(suspend) = 0;

http_async_query("https://example.com/test.php", "HTTP_REPLY");

xlog("L_INFO", "Query id: $http_req_id");
...
route[HTTP_REPLY] {
xlog("L_INFO", "received reply for query $http_req_id\n");
}
...
```

The `$http_req(key)` write-only variable can be used to set custom parameters before sending a HTTP query

`key` can be one of:

- *all*: if set to `$null`, resets all the parameters to their default value (the ones defined in modparam)

- *hdr*: sets/modifies/removes a HTTP header. N.B.: setting this variable multiple times will add several headers to the query.

- *body*: sets/modifies/removes the request body

- *method*: sets the HTTP method: either "GET", "POST", "PUT", "DELETE" or "PATCH" (these are the supported methods). (Note: if the method is not set, curl will use GET, or POST if a body is specified)

- *timeout*: sets the HTTP timeout. (Note, this timeout should be normally less than `tm.fr_timer` timeout, because transaction timeout has a higher priority over HTTP timeout)

- *tls_client_cert*: sets the client certificate to use

- *tls_client_key*: sets the client certificate key to use

- *tls_ca_path*: sets the CA certificate path to use

- *authmethod*: Sets the preferred authentication mode for HTTP/HTTPS requests. The value is a bitmap and multiple methods can be used. Note that in this case, the CURL library will make an extra request to discover server-supported authentication methods. You may want to use a specific value.

  Valid values are:

  - 1 - BASIC authentication
  - 2 - HTTP Digest authentication
  - 4 - GSS-Negotiate authentication
  - 8 - NTLM authentication
  - 16 - HTTP Digest with IE flavour

  Default value is 3 - BASIC and Digest authentication.

- *username*: sets the username to use for authenticated requests

- *password*: sets the password to use for authenticated requests

- *suspend*: if set to 0 it doesn't suspend the current transaction before performing the query

- *tcp_keepalive*: enable TCP keepalive

- *tcp_ka_idle*: set TCP keepalive idle time wait

- *tcp_ka_interval*: set TCP keepalive interval

- *follow_redirect*: if defined to a non-zero value, will tell curl to follow HTTP 3xx redirects. Defaults to curl_follow_redirect global parameter.

- *http_version*: sets the HTTP protocol version used by cURL (`CURLOPT_HTTP_VERSION`). Valid values are:

  - 0 - default (let cURL choose, typically HTTP/1.1)
  - 1 - HTTP/2 with upgrade (`CURL_HTTP_VERSION_2`): attempt to upgrade to HTTP/2, fall back to HTTP/1.1 if not supported
  - 2 - HTTP/2 prior knowledge (`CURL_HTTP_VERSION_2_PRIOR_KNOWLEDGE`): use HTTP/2 directly without upgrade negotiation (h2c, cleartext)

  Setting to `$null` resets to 0 (default).

- *max_reply_size*: set the maximum allowed reply size (0 disables the limit, `$null` restores the module default; see the corresponding `max_reply_size` modparam)

**Example: `$http_req(key)` variable usage**

```
...
$http_req(all) = $null;                    # reset the parameters
$http_req(timeout) = 100;                  # 100 ms
$http_req(method) = "DELETE";
$http_req(hdr) = "X-Sip-Call-Id: " + $ci;
$http_req(hdr) = "X-Foo: bar";             # add a 2nd header
$http_req(suspend) = 0;             # don't suspend the transaction, continue routing script's execution
$http_req(http_version) = 2;        # use HTTP/2 prior knowledge (h2c)
# the following request will use the above parameters
http_async_query("https://example.com/test.php", "HTTP_REPLY");
...
```

The `$http_xdata` read-only variable can be used in callback routes executed by `http_async_send_xdata()` to retrieve the extra application data attached to the asynchronous query. If no extra data was provided, it evaluates to `$null`.

The following read-only pseudo variables can only be used in the callback routes executed by `http_async_query()`, `http_async_send()` or `http_async_send_xdata()`

- *\$http_ok*: 1 if cURL executed the request successfully, 0 otherwise (check \$http_err for details)

- *\$http_err*: cURL error string if an error occurred, \$null otherwise

- *\$http_rs*: http status

- *\$http_rr*: http reason phrase

- *\$http_hdr(Name)*: value of the *Name* header (the *\$(http_hdr(Name)\[N\])* syntax can also be used, check the SIP \$hdr() PV documentation for details)

- *\$http_mb* and *\$http_ml*: HTTP response buffer (including headers) and length

- *\$http_rb* and *\$http_bs*: HTTP response body and body length

- *\$http_time(name)*: provides access to broken-down transfer time in microseconds calculated by cURL (https://curl.se/libcurl/c/curl_easy_getinfo.html).

  *'name'* can be:

  - total - total time for the transfer
  - lookup - name lookup time
  - connect - time from the start until the connection to the remote host (or proxy) was completed.
  - appconnect - time from start until SSL/SSH handshake completed
  - pretransfer - time from start until just before the transfer begins
  - starttransfer - time from start until just when the first byte is received
  - redirect - time taken for all redirect steps before the final transfer.

### Statistics

#### `requests`

The number of http requests sent.

#### `replies`

The number of received http replies.

#### `errors`

The number of errors.

#### `timeouts`

The number of timed out requests.

### Remarks

Note: libcurl leak in CentOS 6 - this module uses libcurl library and in case if you are using CentOS 6, be aware that standard libcurl-7.19.7-52 has a memory leak. To fix this memory, install libcurl from city-fan repository. More details at: <https://www.digitalocean.com/community/questions/how-to-upgrade-curl-in-centos6>
