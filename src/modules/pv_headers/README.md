# pv_headers Module

**Authors**

- Kirill Solomko, Sipwise GmbH, <ksolomko@sipwise.com>

**Editors**

- Victor Seva, Sipwise GmbH, <vseva@sipwise.com>
- Fabricio Santolin da Silva, Alcatel-Lucent Enterprise, <fabricio.santolin-da-silva@al-enterprise.com>

Copyright © 2018 Sipwise GmbH

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`xavi_name` (string)](#xavi_name-string)
    - [`header_value_size` (int)](#header_value_size-int)
    - [`header_collect_flag` (int)](#header_collect_flag-int)
    - [`header_apply_flag` (int)](#header_apply_flag-int)
    - [`skip_headers` (string)](#skip_headers-string)
    - [`split_headers` (string)](#split_headers-string)
    - [`auto_msg` (int)](#auto_msg-int)
  - [Functions](#functions)
    - [`pvh_collect_headers()`](#pvh_collect_headers)
    - [`pvh_apply_headers()`](#pvh_apply_headers)
    - [`pvh_reset_headers()`](#pvh_reset_headers)
    - [`pvh_check_header(hname)`](#pvh_check_headerhname)
    - [`pvh_append_header(hname, hvalue)`](#pvh_append_headerhname-hvalue)
    - [`pvh_modify_header(hname, hvalue, [idx])`](#pvh_modify_headerhname-hvalue-idx)
    - [`pvh_remove_header(hname, [idx])`](#pvh_remove_headerhname-idx)
    - [`pvh_remove_all_headers()`](#pvh_remove_all_headers)
    - [`pvh_header_param_exists(hname, hparameter)`](#pvh_header_param_existshname-hparameter)
    - [`pvh_remove_header_param(hname, hparameter)`](#pvh_remove_header_paramhname-hparameter)
  - [Exported Variables](#exported-variables)

## Admin Guide

### Overview

The main goal of the module is to offload the intermediate header processing into the XAVI dynamic container as well as provide with high level methods and pseudovariables to simplify SIP message header modifications.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *uac*.

- *tm*.

  Needed only if “auto_msg” parameter is set to 1.

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *None*.

### Parameters

#### `xavi_name` (string)

Name of the XAVI where the collected headers are stored.

*Default value is “headers”.*

**Example: Set `xavi_name` parameter**

```
...
modparam("pv_headers", "xavi_name", "headers")
...
```

Result: \$xavi(headers\[0\]=\>From) \$xavi(headers\[0\]=\>To) \$xavi(headers\[0\]=\>Call-ID)

#### `header_value_size` (int)

Defines an internal maximum SIP header value size. Header values longer than this setting will be stripped down when collected or applied.

*Default value is 1024.*

**Example: Set `header_value_size` parameter**

```
...
modparam("pv_headers", "header_value_size", 512)
...
```

#### `header_collect_flag` (int)

Used to mark that headers are collected for the SIP message, leading to subsequent headers collection on this message to be declined with an error. Should be used only in branches and replies.

*Default value is 27.*

**Example: Set `header_collect_flag` parameter**

```
...
modparam("pv_headers", "header_collect_flag", 17)
...
```

#### `header_apply_flag` (int)

Used to mark that headers are applied for the SIP message, leading to subsequent headers applies on this message to be declined with an error. Should be used only in branches and replies.

*Default value is 28.*

**Example: Set `header_apply_flag` parameter**

```
...
modparam("pv_headers", "header_apply_flag", 18)
...
```

#### `skip_headers` (string)

A comma separated headers list that must be excluded from processing (they are skipped when pvh_apply_headers() changes the SIP message headers).

If the parameter is set to an empty string then all the SIP message headers are processed.

*Default value is “Record-Route,Via,Route,Content-Length,Max-Forwards,CSeq”.*

**Example: Set `skip_headers` parameter**

```
...
modparam("pv_headers", "skip_headers", "Record-Route,Via,Route")
...
```

#### `split_headers` (string)

A comma separated headers list that must be split into multi headers if their value is a comma separated list.

If the parameter is set to an empty string then no headers are split.

*Default value is “”.*

**Example: Set `split_headers` parameter**

```
...
modparam("pv_headers", "split_headers", "Diversion")
...
```

Result: Received Diversion header: Diversion: \<user1@test.local\>,\<user2@test.local\>,\<user3@test.local\> After split: Diversion: \<user1@test.local\> Diversion: \<user2@test.local\> Diversion: \<user3@test.local\>

Becomes handy if used together with pvh_modify_header() or pvh_remove_header() to change or remove value 2 for instance.

#### `auto_msg` (int)

Defines whether the headers are automatically collected for incoming messages, as well as automatically applied for forwarded messages.

It is enabled by default and requires the 'tm' module to be loaded, otherwise the mode is disabled and manual invocation of pvh_collect_headers()/pvh_apply_headers() is required.

*Default value is 1 (enabled).*

**Example: Set `auto_msg` parameter**

```
...
modparam("pv_headers", "auto_msg", 1)
...
```

### Functions

#### `pvh_collect_headers()`

Collects all headers from the message into the XAVP. It should be used preferably just when the SIP message is received by Kamailio.

This function can be used from ANY_ROUTE.

#### `pvh_apply_headers()`

Applies the current XAVP headers state to the real headers. Should be called only once per branch when the message is about to leave Kamailio.

The following rules apply:

- all headers in the XAVP except for ones provided in the
  skip_headers
  parameter and From/To are recreated in the
  SIP
  message.
- From/To headers are processed by the uac module if it is loaded.
- From/To headers are not changed in the reply messages.
- headers with NULL value are removed if exist in the
  SIP
  message.
- the initial order of the
  SIP
  headers is preserved.

This function can be used from ANY_ROUTE.

#### `pvh_reset_headers()`

Collects all headers from the message into the XAVP. It should be used preferably just when the SIP message is received by \>Kamailio.

This function can be used from ANY_ROUTE.

#### `pvh_check_header(hname)`

Checks if the header “hname” already exists in the XAVP.

This function can be used from ANY_ROUTE but only after pvh_collect_headers() or with “auto_msg” parameter enabled.

#### `pvh_append_header(hname, hvalue)`

Appends a new header “hname” with the value “hvalue” into the XAVP. Please note that subsequent "pv_append_header" calls will result in multiple headers.

If the provided “hvalue” is \$null then the header is added into the XAVP but it is not going to be added into the message.

This function can be used from ANY_ROUTE but only after pvh_collect_headers() or with “auto_msg” parameter enabled.

#### `pvh_modify_header(hname, hvalue, [idx])`

Modifies an existing header in the XAVP “hname” with the value “hvalue” into the XAVP. Index order is top to bottom. Please note that subsequent pvh_append_header calls will result in multiple headers.

Please note that if the header “hname”does not exist it will be explicitly appended. If there are multiple headers with the same name and “idx” is omitted, only the first one will be affected.

This function can be used from ANY_ROUTE but only after pvh_collect_headers() or with “auto_msg” parameter enabled.

#### `pvh_remove_header(hname, [idx])`

Removes an existing header “hname” from the XAVP. Index order is top to bottom.

If there are multiple headers with the same name and “idx” is omitted, all of them will be removed.

This function can be used from ANY_ROUTE but only after pvh_collect_headers() or with “auto_msg” parameter enabled.

#### `pvh_remove_all_headers()`

Removes all sip message headers.

This function can be used from ANY_ROUTE but only after pvh_collect_headers() or with “auto_msg” parameter enabled.

#### `pvh_header_param_exists(hname, hparameter)`

Checks if the parameter “hparameter” is present in the header “hname” from XAVP.

This function can be used from ANY_ROUTE but only after pvh_collect_headers() have been called or with “auto_msg” parameter enabled.

#### `pvh_remove_header_param(hname, hparameter)`

Removes an existing parameter “hparameter” in the header “hname” from the XAVP.

If there are multiple headers, only the one containing the parameter will be modified.

The parameter can be located in any position (beginning, middle or end) of the list of parameters.

If the parameter is the only one present, the header will be removed.

This function can be used from ANY_ROUTE but only after pvh_collect_headers() have been called or with “auto_msg” parameter enabled.

### Exported Variables

- *\$x_hdr*
- *\$x_fu*
- *\$x_fU*
- *\$x_fd*
- *\$x_fn*
- *\$x_ft*
- *\$x_tu*
- *\$x_tU*
- *\$x_td*
- *\$x_tn*
- *\$x_tt*
- *\$x_rs*
- *\$x_rr*

Exported pseudo-variables are documented at <https://www.kamailio.org/wikidocs/>.
