# pua_reginfo Module

**Authors**

- Carsten Bock, <carsten@ng-voice.com>

**Editors**

- Carsten Bock, <carsten@ng-voice.com>

Copyright © 2011 Carsten Bock, carsten@ng-voice.com, http://www.ng-voice.com

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`default_domain`(str)](#default_domainstr)
    - [`publish_reginfo`(int)](#publish_reginfoint)
    - [`outbound_proxy`(str)](#outbound_proxystr)
    - [`server_address`(str)](#server_addressstr)
  - [Functions](#functions)
    - [`reginfo_handle_notify(uldomain)`](#reginfo_handle_notifyuldomain)
    - [`reginfo_subscribe(uri[, expires])`](#reginfo_subscribeuri-expires)
    - [`reginfo_disable_publish()`](#reginfo_disable_publish)

## Admin Guide

### Overview

This module publishes information about "reg"-events according to to RFC 3680. This can be used distribute the registration-info status to the subscribed watchers.

This module "PUBLISH"es information when a new user registers at this server (e.g. when "save()" is called) to users, which have subscribed for the reg-info for this user.

This module can "SUBSCRIBE" for information at another server, so it will receive "NOTIFY"-requests, when the information about a user changes.

And finally, it can process received "NOTIFY" requests and it will update the local registry accordingly.

Use cases for this might be:

- Keeping different Servers in Sync regarding the location database
- Get notified, when a user registers: A presence-server, which handles offline message storage for an account, would get notified, when the user comes online.
- A client could subscribe to its own registration-status, so he would get notified as soon as his account gets administratively unregistered.
- ...

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *pua*.
- *usrloc*.

#### External Libraries or Applications

None.

### Parameters

#### `default_domain`(str)

The default domain for the registered users to be used when constructing the uri for the registrar callback.

*Default value is “NULL”.*

**Example: Set `default_domain` parameter**

```
...
modparam("pua_reginfo", "default_domain", "kamailio.org")
...
```

#### `publish_reginfo`(int)

Whether or not to generate PUBLISH requests.

*Default value is “1” (enabled).*

**Example: Set `publish_reginfo` parameter**

```
...
modparam("pua_reginfo", "publish_reginfo", 0)
...
```

#### `outbound_proxy`(str)

The outbound_proxy uri to be used when sending Subscribe and Publish requests.

*Default value is “NULL”.*

**Example: Set `outbound_proxy` parameter**

```
...
modparam("pua_reginfo", "outbound_proxy", "sip:proxy@kamailio.org")
...
```

#### `server_address`(str)

The IP address of the server.

**Example: Set `server_address` parameter**

```
...
modparam("pua_reginfo", "server_address", "sip:reginfo@160.34.23.12")
...
```

### Functions

#### `reginfo_handle_notify(uldomain)`

This function processes received "NOTIFY"-requests and updates the local registry accordingly.

This method does not create any SIP-Response, this has to be done by the script-writer.

The parameter has to correspond to user location table (domain) where to store the record.

Return codes:

- *2* - contacts successfully updated, but no more contacts online now.

  *1* - contacts successfully updated and at at least one contact still registered.

  *-1* - Invalid NOTIFY or other error (see log-file)

**Example: `reginfo_handle_notify` usage**

```
...
if(is_method("NOTIFY"))
    if (reginfo_handle_notify("location"))
        send_reply("202", "Accepted");
...
```

#### `reginfo_subscribe(uri[, expires])`

This function will subscribe for reginfo-information at the given server URI.

Meaning of the parameters is as follows:

- *uri* - SIP-URI of the server, where to subscribe, may contain pseudo-variables.

  *expires* - Expiration date for this subscription, in seconds (default 3600)

**Example: `reginfo_subscribe` usage**

```
...
route {
    t_on_reply("1");
    t_relay();
}

reply_route[1] {
    if (t_check_status("200"))
        reginfo_subscribe("$ru");
}
...
```

#### `reginfo_disable_publish()`

This function disables sending the PUBLISH request in the registrar callback invocation, for the current message only.

**Example: `reginfo_disable_publish` usage**

```
...
if(is_method("REGISTER")) {
    if (dmq_is_from_node())
        # coming from a DMQ node, just save without triggering PUBLISH
        # which may be replicated differently, like with presence DMQ support
        reginfo_disable_publish();
        save("location");
    } else {
        # coming from end point - authenticate, save contact, etc...
    }
}
...
```
