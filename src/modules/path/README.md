# path Module

**Authors**

- Andreas Granig, Inode GmbH, <andreas.granig@inode.info>

**Editors**

- Andreas Granig, <andreas.granig@inode.info>
- Richard Fuchs, <rfuchs@sipwise.com>

Copyright © 2006 Inode GmbH

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
    - [Path Insertion For Registrations](#path-insertion-for-registrations)
    - [Outbound routing to NAT'ed UACs](#outbound-routing-to-nated-uacs)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`use_received` (int)](#use_received-int)
    - [`received_format` (int)](#received_format-int)
    - [`received_name` (str)](#received_name-str)
    - [`enable_r2` (int)](#enable_r2-int)
    - [`sockname_mode` (int)](#sockname_mode-int)
  - [Functions](#functions)
    - [`add_path()`](#add_path)
    - [`add_path(user)`](#add_pathuser)
    - [`add_path(user, parameters)`](#add_pathuser-parameters)
    - [`add_path_received()`](#add_path_received)
    - [`add_path_received(user)`](#add_path_receiveduser)
    - [`add_path_received(user, parameters)`](#add_path_receiveduser-parameters)
    - [`add_path_advertised_address(address [, user [, parameters]])`](#add_path_advertised_addressaddress--user--parameters)
    - [`add_path_received_advertised_address(address [, user [, parameters]])`](#add_path_received_advertised_addressaddress--user--parameters)

## Admin Guide

### Overview

This module is designed to be used at intermediate sip proxies like loadbalancers in front of registrars and proxies. It provides functions for inserting a Path header including a parameter for passing forward the received-URI of a registration to the next hop. It also provides a mechanism for evaluating this parameter in subsequent requests and to set the destination URI according to it.

#### Path Insertion For Registrations

For registrations in a scenario like “\[UAC\] -\> \[P1\] -\> \[REG\]”, the "path" module can be used at the intermediate proxy P1 to insert a Path header into the message before forwarding it to the registrar REG. Two functions can be used to achieve this:

- *add_path(...)* adds a Path header in the form of “Path: \<sip:1.2.3.4;lr\>” to the message using the address of the outgoing interface. A port is only added if it's not the default port 5060.

  If a username is passed to the function, it is also included in the Path URI, like “Path: \<sip:username@1.2.3.4;lr\>”.

- *add_path_received(...)* also add a Path header in the same form as above, but also adds a parameter indicating the received-URI of the message, like “Path: \<sip:1.2.3.4;received=sip:2.3.4.5:1234;lr\>”. This is especially useful if the proxy does NAT detection and wants to pass the NAT'ed address to the registrar.

  If the function is called with a username, it's included in the Path URI too.

Note that some SIP registrars may check if header Supported includes 'path'. It can be added in kamailio.cfg using append_hf() from textops module.

**Example: Add Supported header**

```
...
append_hf("Supported: path\r\n");
...
```

#### Outbound routing to NAT'ed UACs

If the NAT'ed address of an UAC is passed to the registrar, the registrar routes back subsequent requests using the Path header of the registration as Route header of the current request. If the intermediate proxy had inserted a Path header including the “received” parameter during the registration, this parameter will show up in the Route header of the new request as well, allowing the intermediate proxy to route to this address instead of the one propagated in the Route URI for tunneling through NAT. This behaviour can be activated by setting the module parameter “use_received”.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- The "rr" module is needed for outbound routing according to the “received” parameter.
- The "outbound" module is needed for outbound routing as per RFC 5626.

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *None*.

### Parameters

#### `use_received` (int)

If set to 1, the “received” parameter of the first Route URI is evaluated and used as destination-URI if present.

*Default value is 0.*

**Example: Set `use_received` parameter**

```
...
modparam("path", "use_received", 1)
...
```

#### `received_format` (int)

If set to 0, the “received” parameter value will be in the escaped SIP URI format.

If set to 1, the “received” parameter value will be in the same format as the “alias” parameter added by set_contact_alias() from “nathelper” module (i.e., “ip~port~protid”). This is a solution with some SIP applications that incorrectly match the transport from received parameter instead of the one from the SIP URI.

*Default value is 0.*

**Example: Set `received_format` parameter**

```
...
modparam("path", "received_format", 1)
...
```

#### `received_name` (str)

Set the name of the header parameter to add the “received” value.

*Default value is "received".*

**Example: Set `received_name` parameter**

```
...
modparam("path", "received_name", "rcv")
...
```

#### `enable_r2` (int)

If set to 1, the module will add two Path headers, similar to the double Record-Route done by rr module. One Path headers corresponds to incoming network socket and the other to outgoing network socket. The URIs in the Path headers will have the 'r2=on' parameter as well.

Note: if enabled, the module adds the two Path headers even when the incoming socket is the same as outgoing socket. Improvements to skip the second Path header in this case may be introduced in the future, meanwhile, if you need to enable this parameter but also deal with same socket routing, use 'insert_hf("Path: \<\$Ru\>\r\n")'.

*Default value is 0.*

**Example: Set `enable_r2` parameter**

```
...
modparam("path", "enable_r2", 1)
...
```

#### `sockname_mode` (int)

If set to 1, the Path URI is built to contain socket name in 'sn' parameter.

*Default value is 0.*

**Example: Set `sockname_mode` parameter**

```
...
modparam("path", "sockname_mode", 1)
...
```

### Functions

#### `add_path()`

This function is used to insert a Path header in the form “Path: \<sip:1.2.3.4;lr\>”, where “1.2.3.4” is the address of the outgoing interface.

If the “outbound” module was loaded before this module, and outbound is required for this request, the header will be in the form “Path: \<sip:flowtoken@1.2.3.4;lr;ob\>”, where “flowtoken” is the RFC 5626 flow-token that can be used to identify the source and local address and transport the request was received on, and where “1.2.3.4” is the address of the outgoing interface.

This function can be used from REQUEST_ROUTE.

**Example: `add_path` usage**

```
...
if (!add_path()) {
    sl_send_reply("503", "Internal Path Error");
    ...
};
...
```

#### `add_path(user)`

This function adds a Path header in the form “Path: \<sip:user@1.2.3.4;lr\>”.

Meaning of the parameters is as follows:

- *user* - The username to be inserted as user part. SPVE is supported.

This function can be used from REQUEST_ROUTE.

**Example: `add_path(user)` usage**

```
...
if (!add_path("loadbalancer")) {
    sl_send_reply("503", "Internal Path Error");
    ...
};
...
```

#### `add_path(user, parameters)`

This function adds a Path header in the form “Path: \<sip:user@1.2.3.4;lr\>” and appends the given *parameters* as additional URI parameters.

Meaning of the parameters is as follows:

- *user* - The username to be inserted as user part. SPVE is supported.
- *parameters* - Additional URI parameters to be appended to the URI. The semicolon separator is added automatically. The script writer is responsible for proper URI escaping. SPVE is supported.

This function can be used from REQUEST_ROUTE.

**Example: `add_path(user, parameters)` usage**

```
...
if (!add_path("loadbalancer", "ob")) {
    sl_send_reply("503", "Internal Path Error");
    ...
};
...
```

#### `add_path_received()`

This function adds a Path header in the form “Path: \<sip:1.2.3.4;received=sip:2.3.4.5:1234;lr\>”, setting its own outgoing address as domain-part, and the address the request has been received from as received-parameter.

If the “outbound” module was loaded before this module, and outbound is required for this request, the header will be in the form “Path: \<sip:flowtoken@1.2.3.4;lr;received=sip:2.3.4.5:1234;ob\>”, where “flowtoken” is the RFC 5626 flow-token that can be used to identify the source and local address and transport the request was received on, and where “1.2.3.4” is the address of the outgoing interface.

This function can be used from REQUEST_ROUTE.

**Example: `add_path_received()` usage**

```
...
if (!add_path_received()) {
    sl_send_reply("503", "Internal Path Error");
    ...
};
...
```

#### `add_path_received(user)`

This function adds a Path header in the form “Path: \<sip:user@1.2.3.4;received=sip:2.3.4.5:1234;lr\>”, setting 'user' as username part of address, its own outgoing address as domain-part, and the address the request has been received from as received-parameter.

This function can be used from REQUEST_ROUTE.

**Example: `add_path_received(user)` usage**

```
...
if (!add_path_received("inbound")) {
    sl_send_reply("503", "Internal Path Error");
    ...
};
...
```

#### `add_path_received(user, parameters)`

This function adds a Path header in the form “Path: \<sip:user@1.2.3.4;received=sip:2.3.4.5:1234;lr\>”, setting 'user' as username part of address, its own outgoing address as domain-part, and the address the request has been received from as received-parameter.

This function can be used from REQUEST_ROUTE.

**Example: `add_path_received(user, parameters)` usage**

```
...
if (!add_path_received("inbound", "ob")) {
    sl_send_reply("503", "Internal Path Error");
    ...
};
...
```

#### `add_path_advertised_address(address [, user [, parameters]])`

This function behaves like `add_path()`, `add_path(user)` or `add_path(user, parameters)` depending on the number of arguments given, with one difference: the host part of the Path URI is built from the given *address* instead of the outgoing socket address (no socket/lump substitution is applied).

Meaning of the parameters is as follows:

- *address* - The host (and optional port) used as domain part of the Path URI, e.g. “proxy.example.com” or “1.2.3.4:5080”. SPVE is supported.
- *user* - The username to be inserted as user part. SPVE is supported. Optional.
- *parameters* - Additional parameters appended to the Path URI. SPVE is supported. Optional.

This function can be used from REQUEST_ROUTE.

**Example: `add_path_advertised_address` usage**

```
...
if (!add_path_advertised_address("proxy.example.com")) {
    sl_send_reply("503", "Internal Path Error");
    ...
};
# with user and parameters
add_path_advertised_address("1.2.3.4:5080", "inbound", "ob");
...
```

#### `add_path_received_advertised_address(address [, user [, parameters]])`

This function behaves like `add_path_received()`, `add_path_received(user)` or `add_path_received(user, parameters)` depending on the number of arguments given, with one difference: the host part of the Path URI is built from the given *address* instead of the outgoing socket address (no socket/lump substitution is applied). The address the request was received from is still appended as received-parameter.

Meaning of the parameters is as follows:

- *address* - The host (and optional port) used as domain part of the Path URI, e.g. “proxy.example.com” or “1.2.3.4:5080”. SPVE is supported.
- *user* - The username to be inserted as user part. SPVE is supported. Optional.
- *parameters* - Additional parameters appended to the Path URI. SPVE is supported. Optional.

This function can be used from REQUEST_ROUTE.

**Example: `add_path_received_advertised_address` usage**

```
...
if (!add_path_received_advertised_address("proxy.example.com")) {
    sl_send_reply("503", "Internal Path Error");
    ...
};
# with user and parameters
add_path_received_advertised_address("1.2.3.4:5080", "inbound", "ob");
...
```
