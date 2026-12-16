# PUA Bridged Line Appearances

**Authors**

- Anca-Maria Vamanu, Voice Sistem SRL, <anca@voice-system.ro>

**Editors**

- Anca-Maria Vamanu, <anca@voice-system.ro>

Copyright © 2007 Voice Sistem SRL

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`default_domain`(str)](#default_domainstr)
    - [`header_name`(str)](#header_namestr)
    - [`outbound_proxy`(str)](#outbound_proxystr)
    - [`server_address`(str)](#server_addressstr)
  - [Functions](#functions)
    - [`bla_set_flag`](#bla_set_flag)
    - [`bla_handle_notify`](#bla_handle_notify)

## Admin Guide

### Overview

The pua_bla module enables Bridged Line Appearances support according to the specifications in draft-anil-sipping-bla-03.txt.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *usrloc*.
- *pua*.
- *presence*.

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *libxml*.

### Parameters

#### `default_domain`(str)

The default domain for the registered users to be used when constructing the uri for the registrar callback.

*Default value is “NULL”.*

**Example: Set `default_domain` parameter**

```
...
modparam("pua_bla", "default_domain", "kamailio.org")
...
```

#### `header_name`(str)

The name of the header to be added to Publish requests. It will contain the uri of the user agent that sent the Notify that is transformed into Publish. It stops sending a Notification with the same information to the sender.

*Default value is “NULL”.*

**Example: Set `header_name` parameter**

```
...
modparam("pua_bla", "header_name", "Sender")
...
```

#### `outbound_proxy`(str)

The outbound_proxy uri to be used when sending Subscribe requests.

*Default value is “NULL”.*

**Example: Set `outbound_proxy` parameter**

```
...
modparam("pua_bla", "outbound_proxy", "sip:proxy@kamailio.org")
...
```

#### `server_address`(str)

The IP address of the server.

**Example: Set `server_address` parameter**

```
...
modparam("pua_bla", "server_address", "sip:bla@160.34.23.12")
...
```

### Functions

#### `bla_set_flag`

The function is used to mark REGISTER requests made to a BLA AOR. The module subscribes to the registered contacts for dialog;sla event.

**Example: `bla_set_flag` usage**

```
...
if(is_method("REGISTER") && to_uri=~"bla_aor@kamailio.org")
    bla_set_flag();
...
```

#### `bla_handle_notify`

The function handles Notify requests sent from phones on the same BLA to the server. The message is transformed in Publish request and passed to presence module for further handling. in case of a successful processing a 2xx reply should be sent.

**Example: `bla_handle_notify` usage**

```
...
if(is_method("NOTIFY") && to_uri=~"bla_aor@kamailio.org")
{
        if( bla_handle_notify() )
            t_reply("200", "OK");
}
...
```
