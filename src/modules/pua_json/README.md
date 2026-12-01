# PUA_JSON Module

**Authors**

- Emmanuel Schmidbauer, <eschmidbauer@gmail.com>

**Editors**

- Emmanuel Schmidbauer, <eschmidbauer@gmail.com>

Copyright © 2018 VoIPxSWITCH

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [How it works](#how-it-works)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Functions](#functions)
    - [`pua_json_publish(json_payload)`](#pua_json_publishjson_payload)

## Admin Guide

### Overview

The PUA_JSON module adds support to publish updates to the presence module through the pua_json_publish() function.

From a high-level perspective, the module may be used for:

- Providing a real-time presence updates.

### How it works

The module parses json data objects and inserts them into the presentity table for real-time presence updates.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *json* - its API is used to parse the JSON payload.
- *presence* - its API is used to store presentity updates. The presence module must be configured with a database, or for memory-only operation with “publ_cache=2” and “subs_db_mode=0”.

#### External Libraries or Applications

The following libraries or applications must be installed

- *libjson*.

### Functions

#### `pua_json_publish(json_payload)`

The function build presentity state from json_payload and updates presentity table.

Usage: presence related.

This function can be used from ANY ROUTE.

**Example: `pua_json_publish` usage**

```
...
event_route[xhttp:request] {
    $var(call-id) = $(rb{json.parse,Call-ID});
    if ($(rb{json.parse,Event-Package}) == "dialog") {
        xlog("L_INFO", "$var(call-id)|log|received $(rb{json.parse,Event-Package}) update for $(rb{json.parse,From})");
        pua_json_publish($rb);
    }
}
...
```
