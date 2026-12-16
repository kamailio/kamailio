# misc_radius Module

**Authors**

- Juha Heinanen, <jh@tutpro.com>

**Editors**

- Daniel-Constantin Mierla, <miconda@gmail.com>

Copyright © 2004-2008 Juha Heinanen

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`radius_config` (string)](#radius_config-string)
    - [`caller_service_type` (integer)](#caller_service_type-integer)
    - [`callee_service_type` (integer)](#callee_service_type-integer)
    - [`group_service_type` (integer)](#group_service_type-integer)
    - [`uri_service_type` (integer)](#uri_service_type-integer)
    - [`caller_extra` (string)](#caller_extra-string)
    - [`callee_extra` (string)](#callee_extra-string)
    - [`group_extra` (string)](#group_extra-string)
    - [`uri_extra` (string)](#uri_extra-string)
    - [`use_sip_uri_host` (integer)](#use_sip_uri_host-integer)
    - [`common_response` (integer)](#common_response-integer)
  - [Functions](#functions)
    - [`radius_load_caller_avps(caller)`](#radius_load_caller_avpscaller)
    - [`radius_load_callee_avps(callee)`](#radius_load_callee_avpscallee)
    - [`radius_is_user_in(user, group)`](#radius_is_user_inuser-group)
    - [`radius_does_uri_exist([uri])`](#radius_does_uri_existuri)
    - [`radius_does_uri_user_exist([user])`](#radius_does_uri_user_existuser)

## Admin Guide

### Overview

The *misc_radius* module implements various RADIUS related functions. Functions exist for loading caller's or callee's attributes into AVPs, checking if user belongs to a group, and checking if a specific URI belongs to a user. It thus replaces old avp_radius, group_radius, and uri_radius modules.

All functions of this module load AVPs from SIP-AVP reply items received from RADIUS upon a successful request. Value of the SIP-AVP reply item must be a string of form:

- *value = SIP_AVP_NAME SIP_AVP_VALUE*
- *SIP_AVP_NAME = STRING_NAME \| '#'ID_NUMBER*
- *SIP_AVP_VALUE = ':'STRING_VALUE \| '#'NUMBER_VALUE*

**Example: “SIP-AVP” RADIUS AVP examples**

```
....
"email:joe@yahoo.com"
    -> STRING NAME AVP (email) with STRING VALUE (joe@yahoo.com)
"#14:joe@yahoo.com"
    -> ID AVP (14) with STRING VALUE (joe@yahoo.com)
"age#28"
    -> STRING NAME AVP (age) with INTEGER VALUE (28)
"#14#28"
    -> ID AVP (14) with INTEGER VALUE (28)
....
```

Unlike in old avp_radius module, functions radius_load_calle\[re\]\_avps() do not prefix string names of AVPs by string “caller\_” or “callee\_” depending if caller's or callee's attributes were loaded. If you need these prefixes, make your RADIUS server to prepend them into attribute names when it constructs reply items.

A new feature of misc_radius module is that it is now possible to include user defined extra RADIUS attributes in all requests send by functions of this module.

### Dependencies

#### Kamailio Modules

The module depends on the following modules (in other words the listed modules must be loaded before this module):

- *none*

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *radiusclient-ng* 0.5.0 or higher, *freeradius-client* <https://github.com/FreeRADIUS/freeradius-client/> or *radcli* <http://radcli.github.io/radcli/>.
- *freeradius-client* library can be used after setting FREERADIUS variable in source code with *'export FREERADIUS=1'* before compile.
- *radcli* library can be used after setting RADCLI variable in source code with *'export RADCLI=1'* before compile.

### Parameters

#### `radius_config` (string)

This is the location of the configuration file of radius client libraries.

Default value is “/usr/local/etc/radiusclient-ng/radiusclient.conf”.

**Example: `radius_config` parameter usage**

```
...
modparam("misc_radius", "radius_config", "/etc/radiusclient.conf")
...
```

#### `caller_service_type` (integer)

This is the value of the Service-Type radius attribute to be used, when caller's attributes are loaded.

Default value is dictionary value of “SIP-Caller-AVPs” Service-Type.

**Example: `caller_service_type` parameter usage**

```
...
modparam("misc_radius", "caller_service_type", 18)
...
```

#### `callee_service_type` (integer)

This is the value of the Service-Type radius attribute to be used, when callee's attributes are loaded.

Default value is dictionary value of “SIP-Callee-AVPs” Service-Type.

**Example: `callee_service_type` parameter usage**

```
...
modparam("misc_radius", "callee_service_type", 19)
...
```

#### `group_service_type` (integer)

This is the value of Service-Type RADIUS attribute to be used, when radius_is_user_in() function is called.

Default value is dictionary value of “Group-Check” Service-Type.

**Example: `group_service_type` parameter usage**

```
...
modparam("misc_radius", "group_service_type", 20)
...
```

#### `uri_service_type` (integer)

This is the value of Service-Type RADIUS attribute to be used, when radius_does_uri\[\_user\]\_exist() function is called.

Default value is dictionary value of “Call-Check” Service-Type.

**Example: `uri_service_type` parameter usage**

```
...
modparam("misc_radius", "uri_service_type", 21)
...
```

#### `caller_extra` (string)

Semi-colon separated list of extra RADIUS attribute name=pseudo variable pairs. When radius_load_caller_avps() is called, the listed extra attributes are included RADIUS request with current values of corresponding pseudo variables.

There is no default value, i.e., by default no extra attributes are included.

**Example: `caller_extra` parameter usage**

```
...
modparam("misc_radius", "caller_extra", "Calling-Station-Id=$fu")
...
```

#### `callee_extra` (string)

Semi-colon separated list of extra RADIUS attribute name=pseudo variable pairs. When radius_load_callee_avps() is called, the listed extra attributes are included RADIUS request with current values of corresponding pseudo variables.

There is no default value, i.e., by default no extra attributes are included.

**Example: `callee_extra` parameter usage**

```
...
modparam("misc_radius", "callee_extra", "SIP-URI-User=$rU;SIP-URI-Host=$rd")
...
```

#### `group_extra` (string)

Semi-colon separated list of extra RADIUS attribute name=pseudo variable pairs. When radius_is_user_in() is called, the listed extra attributes are included RADIUS request with current values of corresponding pseudo variables.

There is no default value, i.e., by default no extra attributes are included.

**Example: `group_extra` parameter usage**

```
...
modparam("misc_radius", "group_extra", "My-Special=$avp(i:100)")
...
```

#### `uri_extra` (string)

Semi-colon separated list of extra RADIUS attribute name=pseudo variable pairs. When radius_does_uri\[\_user\]\_exist() function is called, the listed extra attributes are included in RADIUS request with current values of corresponding pseudo variables.

There is no default value, i.e., by default no extra attributes are included.

**Example: `uri_extra` parameter usage**

```
...
modparam("misc_radius", "uri_extra", "Called-Station-Id=$tu")
...
```

#### `use_sip_uri_host` (integer)

If zero, radius_does_uri_exist() function sends to RADIUS server userpart@hostpart in UserName attribute. If non-zero, radius_does_uri_exist() function sends to RADIUS server userpart in UserName attribute and hostpart in SIP-URI-Host attribute.

Default value is 0 (only use UserName attribute).

**Example: `use_sip_uri_host` parameter usage**

```
...
modparam("misc_radius", "use_sip_uri_host", 1)
...
```

#### `common_response` (integer)

Set it to 1 if you need common radius response attributes to be added as AVPs in `radius_load_caller_avps` and `radius_load_callee_avps` with name as radius attribute name and value as radius attribute value.

Default value is “0”.

**Example: `common_response` parameter usage**

```
...
modparam("misc_radius", "common_response", 1)
...
radius_load_caller_avps($fU);
...
```

**Example: radius response with `common_response` value 1**

```
...
    Sending Access-Accept of id 60 to 192.168.25.32 port 59736
    Session-Timeout = 4261674
    next-hop-ip = "SIP/00111222333444@cisco-out"
    SIP-AVP = "email:sr-users@lists.kamailio.org session-timeout#161 next-hop-ip:h323/0001111@myvoip-gate.kamailio.org"
    session-protocol = "SIP"
...

$avp(Session-Timeout) has integer value 4261674
$avp(next-hop-ip) has string value "SIP/005555777888@cisco-out"
$avp(session-protocol) has string value "SIP"
$avp(SIP-AVP) has string value  "email:sr-users@lists.kamailio.org session-timeout#161 next-hop-ip:h323/0001111@myvoip-gate.kamailio.org"

...
    When receiving negative response, check appropriate avp's:
    $avp(Reply-Message) = "Not enough money on deposit '-89.83'. Rejected"
    $avp(Filter-Id) = "neg_deposit"
...
```

### Functions

#### `radius_load_caller_avps(caller)`

The functions loads caller's attributes from radius and stores them into AVPs. Parameter “caller” is a string that may contain pseudo variables. It indicates the user, whose attributes are loaded.

This function can be used from REQUEST_ROUTE, FAILURE_ROUTE.

**Example: `radius_load_caller_avps()` usage**

```
...
radius_load_caller_avps("$fU@$fd"); # take caller from From URI
...
radius_load_caller_avps("$au@$ar"); # take caller from Authorization
...                 # or Proxy-Authorization header
```

#### `radius_load_callee_avps(callee)`

The functions loads callee's attributes from radius and stores them into AVPs. Parameter “callee” is a string that may contain pseudo variables. It indicates the user, whose attributes are loaded.

This function can be used from REQUEST_ROUTE, FAILURE_ROUTE.

**Example: `radius_load_callee_avps()` usage**

```
...
radius_load_callee_avps("$rU@$rd"); # take callee from Request-URI
...
```

#### `radius_is_user_in(user, group)`

The functions checks from RADIUS, if user given in first argument belongs to group given in second argument. Both arguments are strings, but user string may also contain pseudo variables. In case of positive result, loads AVPs from SIP-AVP reply items, if any.

This function can be used from REQUEST_ROUTE, FAILURE_ROUTE, BRANCH_ROUTE, and LOCAL_ROUTE.

**Example: `radius_is_user_in()` usage**

```
...
radius_is_user_in("$rU@$rd", "1");  # take user from Request-URI
...
radius_is_user_in("$au@$ar", "group_x");# take user from credentials
...
```

#### `radius_does_uri_exist([uri])`

Checks from RADIUS if userpart@hostpart of Request-URI or of an URI stored in optional pseudo variable argument belongs to a local user. In case of positive result, loads AVPs from SIP-AVP reply items, if any.

This function can be used from REQUEST_ROUTE and LOCAL_ROUTE.

**Example: `radius_does_uri_exist()` usage**

```
...
if (radius_does_uri_exist()) ...    # check Request-URI
...
if (radius_does_uri_exist("$avp(i:99)")) ...    # check URI in $avp(i:99)
...
```

#### `radius_does_uri_user_exist([user])`

Similar to radius_does_uri_exist, but check is done based only on Request-URI userpart or userpart stored in optional pseudo variable argument. Userpart should thus be unique among all user URIs, such as an E.164 number. In case of positive result, loads AVPs from SIP-AVP reply items, if any.

This function can be used from REQUEST_ROUTE and LOCAL_ROUTE.

**Example: `radius_does_uri_user_exist()` usage**

```
...
if (radius_does_uri_user_exist()) ...   # check Request-URI userpart
...
if (radius_does_uri_exist("$fU")) ...   # check From URI userpart
...
```
