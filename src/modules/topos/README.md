# TOPOS Module

**Authors**

- Daniel-Constantin Mierla, <miconda@gmail.com>

**Editors**

- Daniel-Constantin Mierla, <miconda@gmail.com>
- Frederic Gaisnon, <frederic.gaisnon@gmail.com>

Copyright © 2016 FhG FOKUS

Copyright © 2021 MomentTech

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`storage` (str)](#storage-str)
    - [`db_url` (str)](#db_url-str)
    - [`mask_callid` (int)](#mask_callid-int)
    - [`sanity_checks` (int)](#sanity_checks-int)
    - [`branch_expire` (int)](#branch_expire-int)
    - [`dialog_expire` (int)](#dialog_expire-int)
    - [`clean_interval` (int)](#clean_interval-int)
    - [`event_callback` (str)](#event_callback-str)
    - [`event_mode` (int)](#event_mode-int)
    - [`contact_host` (str)](#contact_host-str)
    - [`key_location` (int)](#key_location-int)
    - [`cparam_name` (str)](#cparam_name-str)
    - [`uuid_prefix` (str)](#uuid_prefix-str)
    - [`xavu_cfg` (str)](#xavu_cfg-str)
    - [`xavu_field_a_contact_user` (str)](#xavu_field_a_contact_user-str)
    - [`xavu_field_b_contact_user` (str)](#xavu_field_b_contact_user-str)
    - [`xavu_field_a_contact_host` (str)](#xavu_field_a_contact_host-str)
    - [`xavu_field_b_contact_host` (str)](#xavu_field_b_contact_host-str)
    - [`xavu_field_contact_host` (str)](#xavu_field_contact_host-str)
    - [`rr_update` (int)](#rr_update-int)
    - [`sn_refresh_topology` (int)](#sn_refresh_topology-int)
    - [`dlg_mode` (int)](#dlg_mode-int)
    - [`context` (str)](#context-str)
    - [`methods_nocontact` (str)](#methods_nocontact-str)
    - [`header_mode` (int)](#header_mode-int)
    - [`methods_noinitial` (str)](#methods_noinitial-str)
    - [`version_table` (integer)](#version_table-integer)
    - [`methods_update_time` (str)](#methods_update_time-str)
  - [Functions](#functions)
    - [`tps_set_context(ctx)`](#tps_set_contextctx)
  - [Event Routes](#event-routes)
    - [event_route\[topos:msg-outgoing\]](#event_routetoposmsg-outgoing)
    - [event_route\[topos:msg-sending\]](#event_routetoposmsg-sending)
    - [event_route\[topos:msg-incoming\]](#event_routetoposmsg-incoming)
    - [event_route\[topos:msg-receiving\]](#event_routetoposmsg-receiving)

## Admin Guide

### Overview

This module offers topology hiding for INVITE-based dialogs, by stripping the SIP routing headers that show topology details . The script interpreter gets the SIP messages with full content, so all existing functionality is preserved.

The module is transparent for the configuration writer. It only needs to be loaded (tune the module parameters if needed).

It also works for SIP MESSAGE or other requests that do not create a dialog (e.g., OPTIONS) -- record_route() must be used for them as well, the headers are not going to be in the messages sent to the network, they are needed to know local addresses used to communicate with each side. This module is designed to work for presence (SUBSCRIBE-based) dialogs too.

The REGISTER and PUBLISH requests are skipped from processing by this module, expected to be terminated on a local SIP server.

If received SIP contains any internal headers like P-SR-XUID or P-SR-XBranch, all of them are stripped from the received SIP message. If any error happens on this operation, SIP message is completely dropped.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *rr module* - server must perform record routing to ensure in-dialog requests are encoded/decoded (it must be done for all initial requests).
- *database module* - to store the data for topology stripping and restoring.
- *topoh module* - in case of Call-ID mask for Call-ID masking.

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *none*.

### Parameters

#### `storage` (str)

Type of storage, valid types are:

- *db* - Database Backend
- *redis* - Redis Backend
- *htable* - htable module Backend

*Default value is “db”.*

**Example: Set `storage` parameter**

```
...
modparam("topos", "storage", "redis")
...
```

#### `db_url` (str)

Database URL.

*Default value is “mysql://kamailio:kamailiorw@localhost/kamailio”.*

**Example: Set `db_url` parameter**

```
...
modparam("topos", "db_url", "dbdriver://username:password@dbhost/dbname")
...
```

#### `mask_callid` (int)

Whether to encode the Call-id: header. Some SIP extensions include the Call-id in the SIP message payload or header, so it is safe to not encode Call-id in such cases. Well-known extensions such as call transfer or conference join will be added to work with encoded Call-id. Topoh module should be loaded with use_mode parameter set to 1

*Default value is 0 (do not mask).*

**Example: Set `mask_callid` parameter**

```
...
modparam("topos", "mask_callid", 1)
...
```

#### `sanity_checks` (int)

If set to 1, topos module will bind to sanity module in order to perform sanity checks over received SIP request. Default sanity checks are done. It is useful to check if received request is well formatted before proceeding to encoding/decoding.

*Default value is 0 (do not bind to sanity module).*

**Example: Set `sanity_checks` parameter**

```
...
modparam("topos", "sanity_checks", 1)
...
```

#### `branch_expire` (int)

Interval in seconds after which the branch records are deleted.

This value also bounds the lifetime of a dialog record that has not been confirmed yet: the record created for an initial request is only kept for branch_expire, and is extended to dialog_expire when the dialog is confirmed by a 2xx reply. Calls that are never answered (negative reply, CANCEL or timeout) therefore do not occupy storage for dialog_expire. Set this value above the longest time you expect between the initial request and its final reply.

*Default value is 180 (3 min).*

**Example: Set `branch_expire` parameter**

```
...
modparam("topos", "branch_expire", 300)
...
```

#### `dialog_expire` (int)

Interval in seconds after which the dialog records are deleted. Keep in mind that the module does not update the dialog timestamp after the initial call setup on re-INVITEs or other in-dialog messages. So set a large enough value (according your longest call duration) to prevent problems in re-writing messages. This key is only relevant for INVITE dialog. SUBSCRIBE dialog records lifetime are based on value set in expires header. Moreover each re-SUBSCRIBEs update the dialog timestamp.

This interval starts when the dialog is confirmed. Until then the record is kept for branch_expire only.

*Default value is 10800 (3 hours).*

**Example: Set `dialog_expire` parameter**

```
...
modparam("topos", "dialog_expire", 3600)
...
```

#### `clean_interval` (int)

Interval in seconds to run the clean up of stored records.

*Default value is 60 (1 min).*

**Example: Set `clean_interval` parameter**

```
...
modparam("topos", "clean_interval", 30)
...
```

#### `event_callback` (str)

The name of the function in the KEMI configuration file (embedded scripting language such as Lua, Python, ...) to be executed instead of event_route\[...\] blocks.

The function receives a string parameter with the name of the event.

*Default value is 'empty' (no function is executed for events).*

**Example: Set `event_callback` parameter**

```
...
modparam("topos", "event_callback", "ksr_topos_event")
...
-- event callback function implemented in Lua
function ksr_topos_event(evname)
    KSR.info("===== topos module triggered event: " .. evname .. "\n");
    return 1;
end
...
```

#### `event_mode` (int)

Control what event_route blocks to be executed. It is a bitmask of:

- 1 - execute event_route\[topos:msg-outgoing\]
- 2 - execute event_route\[topos:msg-sending\]
- 4 - execute event_route\[topos:msg-incoming\]
- 8 - execute event_route\[topos:msg-receiving\]

*Default value is 15 (execute all event_route blocks).*

**Example: Set `event_mode` parameter**

```
...
modparam("topos", "event_mode", 2)
...
```

#### `contact_host` (str)

You may need to control the host part of the Contact header added by topos. A non-empty per-side or shared host XAVU takes precedence. Accepts host\[:port\]\[;transport=protocol\]. Omitted port and transport inherit the original URI values; For IPv6, use hosts in brackets. For example when using TLS with TOPOS the remote UAS must be able to open a new TLS socket to the contact header. In this case, the contact header must contain a domain name with a trusted CA signed certitificate.

*Default value is taken from the Record-Route URI.*

**Example: Set `contact_host` parameter**

```
...
modparam("topos", "contact_host", "proxy.domain.com")
...
```

#### `key_location` (int)

Controls where the topology lookup key is stored in the generated Contact URI: 0 uses the user part, 1 uses the URI parameter named by *cparam_name* (default “tps”). For example, \<sip:atpsh-KEY@proxy.example.org\> with value 0, or \<sip:alice@proxy.example.org;tps=atpsh-KEY\> with value 1. Other values are rejected during module initialization.

With value 1, the default A-side contact user comes from the initial Request-URI and the B-side user from the initial request Contact URI. The host, port and transport default to the Record-Route-derived URI, as with value 0. Host overrides work with either value. A always means as_contact (upstream, key prefix a); B always means bs_contact (downstream, key prefix b), for both user and host overrides.

| contact_mode | key_location | Notes                                             |
|--------------|--------------|---------------------------------------------------|
| 0            | 0            | Use User part for key (default)                   |
| 1            | 1            | Use URI parameter for key                         |
| 2            | 1            | Use URI parameter for key                         |
| 3            | 0            | Use host overrides (port and transport inherited) |
| 4            | 0            | Use host overrides (port and transport inherited) |

*Migration of contact modes and key location*

Old mode 0 becomes key_location=0; modes 1 and 2 become key_location=1. Rename xavu_field_a_contact and xavu_field_b_contact to xavu_field_a_contact_user and xavu_field_b_contact_user. Their side selection now follows A/upstream and B/downstream; adjust field values accordingly. Old modes 3 and 4 become key_location=0 with host overrides. Unlike old mode 3, omitted port and transport now inherit the original values from the SIP messages.

*Default value is 0.*

**Example: Set `key_location` parameter**

```
...
modparam("topos", "key_location", 1)
...
```

#### `cparam_name` (str)

Name of the Contact URI parameter to store the database or redis server key for message lookup.

This parameter is only used when *key_location* is set to *1*.

*Default value is “tps”.*

**Example: Set `cparam_name` parameter**

```
...
modparam("topos", "cparam_name", "xyz")
...
```

#### `uuid_prefix` (str)

*Set the prefix of the uuid that topos generates for the masked values. Only the first 4 characters are used. A shorter value gets the missing ones from “srid”, e.g. “ab” becomes “abid”. Default value is “tpsh”.*

**Example: Set `uuid_prefix` parameter**

```
...
modparam("topos", "uuid_prefix", "abcd")
...
```

#### `xavu_cfg` (str)

Name of root XAVU to hold config-specific values to be used by module at runtime.

Note: this parameter must be set if any other parameter prefixed with \`xavu_field\_\` is used.

*Default value is “NULL” (disabled).*

**Example: Set `xavu_cfg` parameter**

```
...
modparam("topos", "xavu_cfg", "_tps_")
modparam("topos", "key_location", 1)
modparam("topos", "xavu_field_a_contact_user", "a_contact_user")
...
    $xavu(_tps_=>a_contact_user) = "...";
...
```

#### `xavu_field_a_contact_user` (str)

Name of the field inside the root XAVU specified by *xavu_cfg* used to override the A-side Contact URI user (upstream). Each side is independently optional. Unconfigured, missing, null or empty values use the default. The default user comes from the initial Request-URI. Requires key_location=1; The value must contain only a URI user part; malformed non-empty values cause contact construction to fail.

*Default value is NULL (disabled).*

**Example: Set `xavu_field_a_contact_user` parameter**

```
...
modparam("topos", "key_location", 1)
modparam("topos", "xavu_cfg", "_tps_")
modparam("topos", "xavu_field_a_contact_user", "a_contact_user")
...
    $xavu(_tps_=>a_contact_user) = "alice";
...
```

#### `xavu_field_b_contact_user` (str)

Name of the field inside the root XAVU specified by *xavu_cfg* used to override the B-side Contact URI user (downstream). Each side is independently optional. Unconfigured, missing, null or empty values use the default. The default user comes from the initial request Contact URI. Requires key_location=1; The value must contain only a URI user part; malformed non-empty values cause contact construction to fail.

*Default value is NULL (disabled).*

**Example: Set `xavu_field_b_contact_user` parameter**

```
...
modparam("topos", "key_location", 1)
modparam("topos", "xavu_cfg", "_tps_")
modparam("topos", "xavu_field_b_contact_user", "b_contact_user")
...
    $xavu(_tps_=>b_contact_user) = "alice";
...
```

#### `xavu_field_a_contact_host` (str)

Name of the field inside the root XAVU specified by *xavu_cfg* used to override the A-side Contact URI host (upstream). Each side is independently optional. Unconfigured, missing, null or empty values use the default. Works with either key_location. Accepted syntax is host\[:port\]\[;transport=protocol\], without a scheme or user part. IPv6 hosts must be in brackets. A supplied port or transport replaces the original component; omitted components inherit the original Record-Route-derived URI values. The SIP/SIPS scheme is preserved. Malformed non-empty values cause contact construction to fail. Host fallback order is the per-side XAVU, the shared xavu_field_contact_host XAVU, static contact_host module paramater, then the original URI.

*Default value is NULL (disabled).*

**Example: Set `xavu_field_a_contact_host` parameter**

```
...
modparam("topos", "xavu_cfg", "_tps_")
modparam("topos", "xavu_field_a_contact_host", "a_contact_host")
...
    $xavu(_tps_=>a_contact_host) = "upstream.example.org:5080;transport=tcp";
    # Or inherit both port and transport:
...
```

#### `xavu_field_b_contact_host` (str)

Name of the field inside the root XAVU specified by *xavu_cfg* used to override the B-side Contact URI host (downstream). Each side is independently optional. Unconfigured, missing, null or empty values use the default. Works with either key_location. Accepted syntax is host\[:port\]\[;transport=protocol\], without a scheme or user part. IPv6 hosts must be in brackets. A supplied port or transport replaces the original component; omitted components inherit the original Record-Route-derived URI values. The SIP/SIPS scheme is preserved. Malformed non-empty values cause contact construction to fail. Host fallback order is the per-side XAVU, the shared xavu_field_contact_host XAVU, static contact_host module paramater, then the original URI.

*Default value is NULL (disabled).*

**Example: Set `xavu_field_b_contact_host` parameter**

```
...
modparam("topos", "xavu_cfg", "_tps_")
modparam("topos", "xavu_field_b_contact_host", "b_contact_host")
...
    $xavu(_tps_=>b_contact_host) = "downstream.example.org:5080;transport=tcp";
    # Or inherit both port and transport:
...
```

#### `xavu_field_contact_host` (str)

Control from where to take the host part of the Contact header added by topos. This parameter allows to take the value from an XAVU during run-time, it specifies the field inside XAVU "xavu_cfg". A non-empty per-side host XAVU takes precedence over this shared value. Missing, null or empty values fall back to contact_host, then the original URI. Accepts host\[:port\]\[;transport=protocol\], with omitted port and transport inherited from the original URI. For example when using TLS with TOPOS the remote UAS must be able to open a new TLS socket to the contact header. In this case, the contact header must contain a domain name with a trusted CA signed certitificate.

*Default value is empty, not set.*

**Example: Set `xavu_field_contact_host` parameter**

```
...
modparam("topos", "xavu_cfg", "_tps_")
modparam("topos", "xavu_field_contact_host", "contact_host")
...
    $xavu(_tps_=>contact_host) = "kamailio.org";
...
```

#### `rr_update` (int)

If set to 1, topos module will track and update record route changes on re-invite.

*Default value is 0 (do not update record route changes within dialog).*

**Example: Set `rr_update` parameter**

```
...
modparam("topos", "rr_update", 1)
...
```

#### `sn_refresh_topology` (int)

When set to 1, topos module will get local IPs based on *;sn=\<sockname\>* embedded in the already stored s_rr. Will compare them with the host:port part of the as\_/bs\_/s_rr. Will do this for ANY in-dialog method except *OPTIONS*. Will write to storage only if client "roamed" to different topos node. (e.g. when "sn=" local IPs differ from what is already stored)

The masked user part (*atpsh-/btpsh-\<uuid\>* for the as\_/bs_contact) and all original URI parameters (e.g. *;sn=* or *;transport=*) are preserved verbatim; only the host:port slice is updated.

Also, if FQDN is found among as\_/bs\_/s_rr, refresh is skipped for them and same FQDN used. This is useful in deployments where listen advertised address is IP (needed for Via), but as\_/bs\_/s_rr host part is FQDN.

*Default value is 0 (no refresh on in-dialog requests).*

**Example: Set `sn_refresh_topology` parameter**

```
...
modparam("topos", "sn_refresh_topology", 1)
...
```

#### `dlg_mode` (int)

This modparam controls how in-dialog requests are handled when the topos dialog data on the local instance is incomplete (e.g. has no contact to send the request to). In an active-active cluster with topos_htable storage, the topos dialog data can be only partially synced: an in-dialog request can roam to another node before the topos dialog data is synced via KDMQ.

If set to 0 (default), it relies more on client retransmissions (e.g., ACK routing is recovered only by the 200 OK retransmissions). If set to 1, *P-TPS-Owner* header is added with the address of the topos dialog "owner". The topos dialog "owner" is the node that handled the initial INVITE request and its reply, having the complete topos dialog data.

When set to 1, the configuration must, in the within-dialog route and *before* `loose_route()`, use *P-TPS-Owner* as *\$du*, and relay the still-masked request to the owner, for example:

```
...
if ($rU =~ "^[ab]tpsh-") {             # topos left it masked
    if (is_present_hf("P-TPS-Owner")) {
        $du = $hdr(P-TPS-Owner);       # forced dst, masked ruri preserved
        remove_hf("P-TPS-Owner");
        t_relay();
    }
    exit;
}
loose_route();
...
```

*P-TPS-Owner* is a topos-internal header. When this modparam is set to 1, any headers with same name arriving from the wire are stripped on the receiving path, so the value read by the configuration is always the one topos generated locally. This prevents a spoofed *P-TPS-Owner* from being used as a forced destination.

WARNING: if an error happens while stripping that header, the received SIP message is dropped entirely and does not enter routing logic!

WARNING: if one already uses "incoming" event route to skip some traffic from topos, he MUST switch to "receiving" event route; otherwise spoofing of this header is still possible!

*Default value is 0.*

**Example: Set `dlg_mode` parameter**

```
...
modparam("topos", "dlg_mode", 1)
...
```

#### `context` (str)

Set the global context for topos instance.

The value has to be maximum 12 characters.

*Default value is “NULL” (disabled).*

**Example: Set `context` parameter**

```
...
modparam("topos", "context", "srvone")
...
```

#### `methods_nocontact` (str)

List of SIP methods to skip adding Contact header for.

*Default value is “BYE,CANCEL,PRACK”.*

**Example: Set `methods_nocontact` parameter**

```
...
modparam("topos", "methods_nocontact", "CANCEL,PRACK")
...
```

#### `header_mode` (int)

List of headers to disable multiple comma separated values inserted in compact form. Altough compact form is RFC compliant this parameter gives possibilty to disable compact form header values for UA that don't support or can't handle it. The following options are available: (1) - disable multiple comma separated values for Via header (2) - disable multiple comma separated values for Record-Route header (4) - disable multiple comma separated values for Route header

*Default value is “0”.*

**Example: Set `header_mode` parameter**

```
...
modparam("topos", "header_mode", 1)
...
```

#### `methods_noinitial` (str)

List of SIP methods to skip doing topos if it is an initial request (no To-tag).

*Default value is “” (no method).*

**Example: Set `methods_noinitial` parameter**

```
...
modparam("topos", "methods_noinitial", "OPTIONS,NOTIFY")
...
```

#### `version_table` (integer)

If set to 0, the module will skip checking the version of the tables.

Default value is “1 (check for table version)”.

**Example: `version_table` parameter usage**

```
...
modparam("topos", "version_table", 0)
...
```

#### `methods_update_time` (str)

List of SIP methods (comma separated) for which the dialog timestamp (rectime) should be updated in the topos_d table when processing in-dialog requests. This allows extending the dialog lifetime for specific methods beyond the initial INVITE.

*Default value is “SUBSCRIBE”.*

**Example: Set `methods_update_time` parameter**

```
...
modparam("topos", "methods_update_time", "SUBSCRIBE,UPDATE,INVITE")
...
```

### Functions

#### `tps_set_context(ctx)`

Update the context at runtime. If the value is empty string, then the runtime context is reset.

This function can be used from ANY_ROUTE.

**Example: `tps_set_context` usage**

```
...
request_route {
    ...
    tps_set_context("srvone");
    ...
}
...
```

### Event Routes

#### event_route\[topos:msg-outgoing\]

It is executed before doing topology stripping processing for an outgoing SIP message. If 'drop' is executed inside the event route, then the module skips doing the *outbound part of* topology stripping.

The event route is executed with an internal fake SIP message for the purpose of performace (i.e., no parsing of the outgoing message is done), therefore the R-URI, headers and body do not reflect the content of the outgoing message. However, inside the event route the variables \$sndto(ip), \$sndto(port) and \$sndto(proto) point to the real destination of the SIP message.

**Example: Usage of event_route\[topos:msg-outgoing\]**

```
...
event_route[topos:msg-outgoing] {
  if($sndto(ip)=="10.1.1.10") {
    drop;
  }
}
...
```

#### event_route\[topos:msg-sending\]

It is executed before doing topology stripping processing for a SIP message to be sent out, being executed after event_route\[topos:msg-outgoing\]. If 'drop' is executed inside the event route, then the module skips doing the *outbound part of* topology stripping.

A copy of the SIP message to be sent out is made available in this event route, thefore the R-URI, headers and body reflect the content of the outgoing SIP message. Inside the event route the variables \$sndto(ip), \$sndto(port) and \$sndto(proto) point to the real destination of the SIP message.

**Example: Usage of event_route\[topos:msg-sending\]**

```
...
event_route[topos:msg-sending] {
  if(is_request() and $fU=="alice") {
    drop;
  }
}
...
```

#### event_route\[topos:msg-incoming\]

It is executed before doing topology stripping processing for an incoming SIP message. If 'drop' is executed inside this event route, then the module skips doing the *inbound part of* topology stripping.

The event route is executed with an internal fake SIP message for the purpose of performace (i.e., no parsing of the incoming message is done), therefore the R-URI, headers and body do not reflect the content of the incoming message. However, inside the event route the variables \$si, \$sp and \$proto point to the real source address of the SIP message, as well as the keywords src_port and dst_port.

**Example: Usage of event_route\[topos:msg-incoming\]**

```
...
event_route[topos:msg-incoming] {
  if($si=="10.1.1.10") {
    drop;
  }
}
...
```

#### event_route\[topos:msg-receiving\]

It is executed before doing topology stripping processing for a SIP message that was received, being executed after event_route\[topos:msg-incoing\]. If 'drop' is executed inside this event route, then the module skips doing the *inbound part of* topology hiding.

A copy of the incoming SIP message is made available in this event route, thefore the R-URI, headers and body reflect the content of the incoming SIP message. Inside the event route the variables \$si, \$sp and \$proto point to the real source address of the SIP message, as well as the keywords src_port and dst_port.

**Example: Usage of event_route\[topos:msg-receiving\]**

```
...
event_route[topos:msg-receiving] {
  if(is_request() and $fU=="alice") {
    drop;
  }

  if($sp==5555 || $si=="1.2.3.4") {
    drop;
  }

  if(src_port==1234 || dst_port==5678) {
    drop;
  }
}
...
```
