# MicroHTTPd Module

**Authors**

- Daniel-Constantin Mierla, <miconda@gmail.com>

**Editors**

- Daniel-Constantin Mierla, <miconda@gmail.com>
- Igor Ponomarenko, DIDWW, <igor.p@didww.com>

Copyright © 2023 asipto.com

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`listen_addr` (str)](#listen_addr-str)
    - [`listen_port` (int)](#listen_port-int)
    - [`listen_socket` (str)](#listen_socket-str)
    - [`allowed_ips` (str)](#allowed_ips-str)
    - [`event_callback` (str)](#event_callback-str)
  - [Functions](#functions)
    - [`mhttpd_reply(code, reason, ctype, body)`](#mhttpd_replycode-reason-ctype-body)
  - [Event Routes](#event-routes)
    - [`microhttpd:request`](#microhttpdrequest)

## Admin Guide

### Overview

This module implements an embedded HTTP server using libmicrohttpd.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *none*.

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *libmicrohttpd* - libmicrohttpd library

### Parameters

#### `listen_addr` (str)

IPv4 address to listen for HTTP connection. If not set, then it listens on all local addresses (port has to be specified by listen_port parameter).

*Default value is "" (empty - not set).*

**Example: Set `listen_addr` parameter**

```
...
modparam("microhttpd", "listen_addr", "127.0.0.1")
...
```

#### `listen_port` (int)

Port to listen for HTTP connection.

*Default value is 8280.*

**Example: Set `listen_port` parameter**

```
...
modparam("microhttpd", "listen_port", 8284)
...
```

#### `listen_socket` (str)

One or more address:port pairs the embedded HTTP server should bind to. Unlike `listen_addr` / `listen_port` (which define a single IPv4 binding), this parameter accepts multiple sockets and supports both IPv4 and IPv6.

Each entry has the form *host:port*. IPv6 addresses must be enclosed in square brackets, e.g. *\[::1\]:8280*. Multiple entries can be given either as a comma-separated list in a single `modparam` call, or by setting `listen_socket` several times - all entries are accumulated. Whitespace around the comma separator is ignored.

When `listen_socket` is set (one or more times), it takes precedence over `listen_addr` and `listen_port`, which are then ignored. A separate HTTP daemon is started for each listed socket.

IPv6 listeners require a libmicrohttpd version that supports binding an IPv6 *struct sockaddr*. With older libmicrohttpd releases, the length-aware bind API is unavailable and the daemon relies on the *MHD_USE_IPv6* flag to interpret the address - which is set automatically when the entry parses as IPv6.

*Default value is "" (empty - not set).*

**Example: Set `listen_socket` parameter**

```
...
# single IPv4 socket
modparam("microhttpd", "listen_socket", "127.0.0.1:8280")

# multiple sockets in one parameter (IPv4 + IPv6)
modparam("microhttpd", "listen_socket", "127.0.0.1:8280, [::1]:8280")

# or by setting the parameter multiple times
modparam("microhttpd", "listen_socket", "127.0.0.1:8280")
modparam("microhttpd", "listen_socket", "[2001:db8::1]:8284")
...
```

#### `allowed_ips` (str)

A comma-separated list of IP subnets allowed to connect to the embedded HTTP server. Each entry can be specified as a plain IP address, an IP address with a prefix length in CIDR notation (e.g. *192.168.1.0/24*), or an IP address paired with a dotted-decimal netmask (e.g. *10.0.0.0/255.0.0.0*). Both IPv4 and IPv6 addresses are supported. Whitespace around the comma separator and around the slash is ignored.

When this parameter is set, incoming TCP connections whose source address does not match any of the listed subnets are rejected before any HTTP processing takes place. When the parameter is not set (default), all source addresses are accepted.

*Default value is "" (empty - all ips are allowed).*

**Example: Set `allowed_ips` parameter**

```
...
modparam("microhttpd", "allowed_ips", "127.0.0.1")
modparam("microhttpd", "allowed_ips", "192.168.1.0/24, 10.0.0.0/8")
modparam("microhttpd", "allowed_ips", "::1/128, 2001:db8::/32")
...
```

#### `event_callback` (str)

The name of the function in the kemi configuration file (embedded scripting language such as Lua, Python, ...) to be executed instead of event_route\[microhttpd:request\] block.

The function has one string parameter with the value "microhttpd:request".

*Default value is 'empty' (no function is executed for events).*

**Example: Set `event_callback` parameter**

```
...
modparam("microhttpd", "event_callback", "ksr_microhttpd_event")
...
-- event callback function implemented in Lua
function ksr_microhttpd_event(evname)
    KSR.info("===== microhttpd module triggered event: " .. evname .. "\n");
    return 1;
end
...
```

### Functions

#### `mhttpd_reply(code, reason, ctype, body)`

Send back a reply with content-type and body.

**Example: `mhttpd_reply` usage**

```
...
event_route[microhttpd:request] {
    mhttpd_reply("200", "OK", "text/html",
        "<html><body>OK</body></html>");
}
...
```

### Event Routes

#### `microhttpd:request`

The event route is executed when a new HTTP request is received.

Inside it, the \$mhttpd(...) group of variables is available, giving access to several attributes of the HTTP request, such as method, URL, data (body) or headers.

```
...
...
loadmodule "microhttpd.so"
...
event_route[microhttpd:request] {
    xinfo("request: $mhttpd(method) - url: $mhttpd(url) - data: [$mhttpd(data)]\n");
    mhttpd_reply("200", "OK", "text/html",
        "<html><body>OK</body></html>");
}
...
```
