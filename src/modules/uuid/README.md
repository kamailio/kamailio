# UUID Module

**Authors**

- Daniel-Constantin Mierla, <miconda@gmail.com>

**Editors**

- Daniel-Constantin Mierla, <miconda@gmail.com>

Copyright © 2014 asipto.com

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Usage](#usage)

## Admin Guide

### Overview

This module exports the \$uuid(type) class of variables that return unique values using functions from the libuuid library. UUIDs are used in the +sip.instance media feature tag in SIP, but can also be used for other purposes, like defining a unique session ID for a group of SIP dialogs.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *none*.

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *libuuid* - OSSP uuid - Universally Unique Identifier (UUID) Library

### Usage

The following variables can be used:

- *\$uuid(g)* - return the UUID value using uuid_generate().
- *\$uuid(r)* - return the UUID value using uuid_generate_random().
- *\$uuid(t)* - return the UUID value using uuid_generate_time().
- *\$uuid(s)* - return the UUID value using uuid_generate_time_safe(). If the generation was not safe, the variable returns \$null. The function is not available on Mac OS X - the value is the one returned by uuid_generate_time().
- *\$uuid(7)* - return a UUID version 7 value (RFC 9562). The value is generated with uuid_generate_time_v7(), which requires libuuid from util-linux 2.41 or newer. If the module was built against an older libuuid, the variable returns \$null and an error is logged.

**Example: `$uuid(type)` usage**

```
...
$var(uuid) = $uuid(g);
xdbg("generated uuid is [$var(uuid)]\n");
add_rr_param(";uuid=$var(uuid)");
...
```
