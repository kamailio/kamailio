# SIPREPO Module

**Authors**

- Daniel-Constantin Mierla, <miconda@gmail.com>

**Editors**

- Daniel-Constantin Mierla, <miconda@gmail.com>

Copyright © 2022 asipto.com

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`hash_size (int)`](#hash_size-int)
    - [`expire (int)`](#expire-int)
    - [`timer_interval (int)`](#timer_interval-int)
    - [`timer_procs (int)`](#timer_procs-int)
  - [Functions](#functions)
    - [`sr_msg_push(msgid, rmode)`](#sr_msg_pushmsgid-rmode)
    - [`sr_msg_pull(callid, msgid, rname, rmode)`](#sr_msg_pullcallid-msgid-rname-rmode)
    - [`sr_msg_async_pull(callid, msgid, gname, rname, rmode)`](#sr_msg_async_pullcallid-msgid-gname-rname-rmode)
    - [`sr_msg_rm(callid, msgid)`](#sr_msg_rmcallid-msgid)
    - [`sr_msg_check()`](#sr_msg_check)
    - [`sr_msg_match(mode)`](#sr_msg_matchmode)

## Admin Guide

### Overview

This module can store and fetch SIP message content in an in-memory hash table.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *None*.

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *None*

### Parameters

#### `hash_size (int)`

Number of slots in the hash table. It should be power of 2.

Default value: 256.

**Example: `hash_size` usage**

```
...
modparam("siprepo", "hash_size", 1024)
...
```

#### `expire (int)`

Number of seconds until the stored message content expires.

Default value: 180.

**Example: `expire` usage**

```
...
modparam("siprepo", "expire", 240)
...
```

#### `timer_interval (int)`

Number of seconds to run the timer routine.

Default value: 10.

**Example: `timer_interval` usage**

```
...
modparam("siprepo", "timer_interval", 5)
...
```

#### `timer_procs (int)`

Number of timer processes.

Default value: 1.

**Example: `timer_procs` usage**

```
...
modparam("siprepo", "timer_procs", 2)
...
```

### Functions

#### `sr_msg_push(msgid, rmode)`

Push the message content to hash table and associate it with \`msgid\`. The Call-Id and msgid are needed to pull the message. The rmode is reserved for repo mode, use 0.

This function can be used from ANY_ROUTE.

**Example: `sr_msg_push()` usage**

```
...
request_route {
    ...
    $var(msgid) = $sruid;
    if(sr_msg_push("$var(msgid)", "0")) {
        ...
    }
    ...
}
...
```

#### `sr_msg_pull(callid, msgid, rname, rmode)`

Pull the message content and execute the route block 'rname'. If rmode is set to "1", the item of the message is removed from siprepo storage, use "0" to keep it.

This function can be used from ANY_ROUTE.

**Example: `sr_msg_pull()` usage**

```
...
request_route {
    ...
    if(sr_msg_pull("$var(callid)", "$var(msgid)", "REPOPULL", "1")) {
    }
    ...
}
...
```

#### `sr_msg_async_pull(callid, msgid, gname, rname, rmode)`

Pull the message content and execute the route block 'rname' via async group 'gname'. If rmode is set to "1", the item of the message is removed from siprepo storage, use "0" to keep it.

This function can be used from ANY_ROUTE.

**Example: `sr_msg_async_pull()` usage**

```
...
request_route {
    ...
    if(sr_msg_async_pull("$var(callid)", "$var(msgid)", "WG01", "REPOPULL", "1")) {
    }
    ...
}
...
```

#### `sr_msg_rm(callid, msgid)`

Remove the item of the message from the siprepo storage.

This function can be used from ANY_ROUTE.

**Example: `sr_msg_rm()` usage**

```
...
request_route {
    ...
    if(sr_msg_rm("$var(callid)", "$var(msgid)")) {
    }
    ...
}
...
```

#### `sr_msg_check()`

Check if the message is stored by matching the Call-Id.

This function can be used from ANY_ROUTE.

**Example: `sr_msg_check()` usage**

```
...
request_route {
    ...
    if(sr_msg_check()) {
    }
    ...
}
...
```

#### `sr_msg_match(mode)`

Check if the message is stored by matching first the Call-Id and then match first Via branch parameter if mode is 1 (if no Via branch was stored, then matching on Call-Id only returns success).

Return: negative (false) on error or not found; positive (true) on found (1 - matched on Call-Id; 2 - Matched on Call-Id and Via-branch).

This function can be used from ANY_ROUTE.

**Example: `sr_msg_match()` usage**

```
...
request_route {
    ...
    if(sr_msg_match("1")) {
    }
    ...
}
...
```
