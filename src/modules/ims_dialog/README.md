# IMS_DIALOG Module

**Authors**

- Bogdan-Andrei Iancu, Voice Sistem SRL, <bogdan@voice-system.ro>
- Carsten Bock, ng-voice GmbH, <carsten@ng-voice.com>
- Jason Penton, Smile Communications, <jason.penton@smilecoms.com>
- Richard Good, Smile Communications, <richard.good@smilecoms.com>

**Editors**

- Bogdan-Andrei Iancu, <bogdan@voice-system.ro>
- Carsten Bock, <carsten@ng-voice.com>
- Jason Penton, <jason.penton@smilecoms.com>
- Richard Good, <richard.good@smilecoms.com>

Copyright © 2006 Voice Sistem SRL

Copyright © 2011-2013 Carsten Bock, http://www.ng-voice.com

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [How it works](#how-it-works)
  - [Dialog profiling](#dialog-profiling)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`enable_stats` (integer)](#enable_stats-integer)
    - [`hash_size` (integer)](#hash_size-integer)
    - [`rr_param` (string)](#rr_param-string)
    - [`dlg_flag` (integer)](#dlg_flag-integer)
    - [`timeout_avp` (string)](#timeout_avp-string)
    - [`default_timeout` (integer)](#default_timeout-integer)
    - [`dlg_extra_hdrs` (string)](#dlg_extra_hdrs-string)
    - [`dlg_match_mode` (integer)](#dlg_match_mode-integer)
    - [`detect_spirals` (integer)](#detect_spirals-integer)
    - [`db_url` (string)](#db_url-string)
    - [`db_mode` (integer)](#db_mode-integer)
    - [`db_update_period` (integer)](#db_update_period-integer)
    - [`db_fetch_rows` (integer)](#db_fetch_rows-integer)
    - [`profiles_with_value` (string)](#profiles_with_value-string)
    - [`profiles_no_value` (string)](#profiles_no_value-string)
    - [`bridge_controller` (string)](#bridge_controller-string)
    - [`dbg_list` (integer)](#dbg_list-integer)
    - [`initial_cbs_inscript` (string)](#initial_cbs_inscript-string)
  - [Functions](#functions)
    - [`set_dlg_profile(profile[, value])`](#set_dlg_profileprofile-value)
    - [`unset_dlg_profile(profile[, value])`](#unset_dlg_profileprofile-value)
    - [`is_in_profile(profile[, value])`](#is_in_profileprofile-value)
    - [`get_profile_size(profile[, value], size)`](#get_profile_sizeprofile-value-size)
    - [`dlg_isflagset(flag)`](#dlg_isflagsetflag)
    - [`dlg_setflag(flag)`](#dlg_setflagflag)
    - [`dlg_resetflag(flag)`](#dlg_resetflagflag)
    - [`dlg_terminate`](#dlg_terminate)
    - [`dlg_refer(side, address)`](#dlg_referside-address)
    - [`dlg_manage()`](#dlg_manage)
    - [`dlg_bridge(from, to, op)`](#dlg_bridgefrom-to-op)
    - [`dlg_get(callid, ftag, ttag)`](#dlg_getcallid-ftag-ttag)
    - [`is_known_dlg()`](#is_known_dlg)
  - [Exported statistics](#exported-statistics)
    - [`active_dialogs`](#active_dialogs)
    - [`early_dialogs`](#early_dialogs)
    - [`processed_dialogs`](#processed_dialogs)
    - [`expired_dialogs`](#expired_dialogs)
    - [`failed_dialogs`](#failed_dialogs)
  - [RPC Commands](#rpc-commands)
    - [`dlg.list`](#dlglist)
    - [`dlg.list_ctx`](#dlglist_ctx)
    - [`dlg.dlg_list`](#dlgdlg_list)
    - [`dlg.dlg_list_ctx`](#dlgdlg_list_ctx)
    - [`dlg.end_dlg`](#dlgend_dlg)
    - [`dlg.profile_get_size`](#dlgprofile_get_size)
    - [`dlg.profile_list`](#dlgprofile_list)
    - [`dlg.bridge_dlg`](#dlgbridge_dlg)
  - [Exported pseudo-variables](#exported-pseudo-variables)
    - [`$DLG_count`](#dlg_count)
    - [`$DLG_status`](#dlg_status)
    - [`$DLG_lifetime`](#dlg_lifetime)
    - [`$dlg(...)`](#dlg)
    - [`$dlg_ctx(...)`](#dlg_ctx)
    - [`$dlg_var(key)`](#dlg_varkey)
- [Developer Guide](#developer-guide)
  - [Available Functions](#available-functions)
    - [`register_dlgcb (dialog, type, cb, param, free_param_cb)`](#register_dlgcb-dialog-type-cb-param-free_param_cb)
    - [`terminate_dlg (str callid, str ftag, str ttag, hdrs)`](#terminate_dlg-str-callid-str-ftag-str-ttag-hdrs)
    - [`lookup_terminate_dlg (unsigned int h_entry, unsigned int h_id, hdrs)`](#lookup_terminate_dlg-unsigned-int-h_entry-unsigned-int-h_id-hdrs)
    - [`set_dlg_var (dlg, key, val)`](#set_dlg_var-dlg-key-val)
    - [`get_dlg_var (dlg, key)`](#get_dlg_var-dlg-key)
    - [`get_current_dialog ()`](#get_current_dialog-)
- [Frequently Asked Questions](#frequently-asked-questions)

## Admin Guide

### Overview

The ims_dialog module provides dialog awareness to the Kamailio proxy. Its functionality is to keep track of the current dialogs, to offer information about them (like how many dialogs are active) or to manage them. The module exports several functions that could be used directly from scripts. The ims_dialog module extends the original dialog module by providing support for forked calling and early dialog termination. It is the intention that the ims_dialog module will eventually replace the dialog module.

The module, via an internal API, also provide the foundation to build on top of it more complex dialog-based functionalities via other Kamailio modules.

### How it works

To create the dialog associated to an initial request, the flag “dlg_flag” ( [ (integer) ](#dlg_flag-integer)) must be set before creating the corresponding transaction.

The dialog is automatically destroyed when a “BYE” is received. In case of no “BYE”, the dialog lifetime is controlled via the default timeout (see “default_timeout” - [ (integer) ](#default_timeout-integer)) and custom timeout (see “timeout_avp” - [ (string) ](#timeout_avp-string)). The dialog timeout is reset each time a sequential request passes.

### Dialog profiling

Dialog profiling is a mechanism that helps in classifying, sorting and keeping trace of certain types of dialogs, using whatever properties of the dialog (like caller, destination, type of calls, etc). Dialogs can be dynamically added in different (and several) profile tables - logically, each profile table can have a special meaning (like dialogs outside the domain, dialogs terminated to PSTN, etc).

There are two types of profiles:

- *with no value* - a dialog simply belongs to a profile. (like outbound calls profile). There is no other additional information to describe the dialog's belonging to the profile;
- *with value* - a dialog belongs to a profile having a certain value (like in caller profile, where the value is the caller ID). The belonging of the dialog to the profile is strictly related to the value.

A dialog can be added to multiple profiles in the same time.

Profiles are visible (at the moment) in the request route (for initial and sequential requests) and in the branch, failure and reply routes of the original request.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *TM* - Transaction module
- *RR* - Record-Route module

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *None*.

### Parameters

#### `enable_stats` (integer)

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

#### `hash_size` (integer)

The size of the hash table internally used to keep the dialogs. A larger table is much faster but consumes more memory. The hash size must be a power of two number.

IMPORTANT: If dialogs' information should be stored in a database, a constant hash_size should be used, otherwise the restoring process will not take place. If you really want to modify the hash_size you must delete all table's rows before restarting the server.

*Default value is “4096”.*

**Example: Set `hash_size` parameter**

```
...
modparam("ims_dialog", "hash_size", 1024)
...
```

#### `rr_param` (string)

Name of the Record-Route parameter to be added with the dialog cookie. It is used for the fast dialog matching of sequential requests.

*Default value is “did”.*

**Example: Set `rr_param` parameter**

```
...
modparam("ims_dialog", "rr_param", "xyz")
...
```

#### `dlg_flag` (integer)

Flag to be used for marking if a dialog should be constructed for the current request (this makes sense only for initial requests).

*Default value is “none”.*

**Example: Set `dlg_flag` parameter**

```
...
modparam("ims_dialog", "dlg_flag", 4)
...
```

#### `timeout_avp` (string)

The specification of an AVP that contain a custom timeout (in seconds) for the dialog. It may be used only in a request (initial or sequential) context

*Default value is “none”.*

**Example: Set `timeout_avp` parameter**

```
...
modparam("ims_dialog", "timeout_avp", "$avp(i:10)")
...
```

#### `default_timeout` (integer)

The default dialog timeout (in seconds) if no custom one is set.

*Default value is “43200 (12 hours)”.*

**Example: Set `default_timeout` parameter**

```
...
modparam("ims_dialog", "default_timeout", 21600)
...
```

#### `dlg_extra_hdrs` (string)

A string containing the extra headers (full format, with EOH) to be added in the requests generated by the module (like BYEs).

*Default value is “NULL”.*

**Example: Set `dlf_extra_hdrs` parameter**

```
...
modparam("ims_dialog", "dlg_extra_hdrs", "Hint: credit expired\r\n")
...
```

#### `dlg_match_mode` (integer)

Deprecated - in the new dialog module we always match using DID ONLY

#### `detect_spirals` (integer)

Whether spirals (i.e., messages routed through the proxy multiple times) should be detected or not.

If set to 0, spirals will not be detected and result in the generation of a new, possibly dangling dialog structure per occurring spiral. If set to 1, spirals are detected and internally mapped to existing dialog structures.

Default value is 1.

**Example: Set `detect_spirals` parameter**

```
...
modparam("ims_dialog", "detect_spirals", 1)
...
```

#### `db_url` (string)

In order to store information about dialogs in a database, a database URL must be specified.

*Default value is “mysql://kamailio:kamailiorw@localhost/kamailio”.*

**Example: Set `db_url` parameter**

```
    ...
    modparam("ims_dialog", "db_url", "dbdriver://username:password@dbhost/dbname")
    ...
```

#### `db_mode` (integer)

This is the database mode to be used for dialog persistent storage.

- *0 - NO_DB* - the memory content is not flushed into DB;
- *1 - REALTIME* - any dialog information changes will be reflected into the database immediately.
- *2 - DELAYED* - the dialog information changes will be flushed into DB periodically, based on a timer routine.
- *3 - SHUTDOWN* - the dialog information will be flushed into DB only at shutdown - no runtime updates.

*Default value is “0”.*

**Example: Set `db_mode` parameter**

```
    ...
    modparam("ims_dialog", "db_mode", 1)
    ...
```

#### `db_update_period` (integer)

The interval (seconds) at which to update dialogs' information, if the server is configured to store the dialog information at a given interval. A too short interval will generate intensive database operations, while an excessively long one will miss dialogs with a short lifetime.

*Default value is “60” seconds.*

**Example: Set `db_update_period` parameter**

```
    ...
    modparam("ims_dialog", "db_update_period", 120)
    ...
```

#### `db_fetch_rows` (integer)

The number of the rows to be fetched at once from database when loading the dialog records at startup from the database. This value can be used to tune the load time at startup. For 1MB of private memory (default), it should be below 400. The database driver must support the fetch_result() capability. A value of 0 means the database fetch is not limited.

*Default value is “200”.*

**Example: Set `db_fetch_rows` parameter**

```
    ...
    modparam("ims_dialog", "db_fetch_rows", 500)
    ...
```

#### `profiles_with_value` (string)

List of names for profiles with values.

*Default value is “empty”.*

**Example: Set `profiles_with_value` parameter**

```
...
modparam("ims_dialog", "profiles_with_value", "caller ; my_profile")
...
```

#### `profiles_no_value` (string)

List of names for profiles without values.

*Default value is “empty”.*

**Example: Set `profiles_no_value` parameter**

```
...
modparam("ims_dialog", "profiles_no_value", "inbound ; outbound")
...
```

#### `bridge_controller` (string)

SIP address to be used in From header when initiating a call bridge.

*Default value is “sip:controller@kamailio.org”.*

**Example: Set `bridge_controller` parameter**

```
...
modparam("ims_dialog", "bridge_controller", "sip:ctd@kamailio.org")
...
```

#### `dbg_list` (integer)

Print internal list of dialogs. This output is only visible at debug log level and should only be used for debugging. By default it iss disabled.

*Default value is “0” (disabled).*

**Example: Set `bridge_controller` parameter**

```
... modparam("ims_dialog", "dbg_list", 1) ...
```
```
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2066]: print_all_dlgs(): ********************
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2067]: print_all_dlgs(): printing 4096 dialogs
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:1992]: internal_print_all_dlg(): Trying to get lock for printing
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:1998]: internal_print_all_dlg(): ----------------------------
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:1999]: internal_print_all_dlg(): Dialog h_entry:h_id = [13 : 1205]
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2000]: internal_print_all_dlg(): Dialog age: 3
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2002]: internal_print_all_dlg(): Dialog call-id: PHkdmevTqxWmRmNrR1RHHMer
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2003]: internal_print_all_dlg(): Dialog state: 1
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2004]: internal_print_all_dlg(): Dialog ref counter: 1
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2005]: internal_print_all_dlg(): Dialog did: d.5b4
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2006]: internal_print_all_dlg(): Dialog from_tag: QNRtb5XTpM
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2007]: internal_print_all_dlg(): Dialog from_uri: sip:999888@ims.mnc001.mcc001.3gppnetwork.org
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2008]: internal_print_all_dlg(): Dialog caller contact: sip:10.46.0.3:50880;alias=10.46.0.3~50330~2
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2010]: internal_print_all_dlg(): Dialog first request cseq: 1
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2012]: internal_print_all_dlg(): Dialog caller route set: <sip:mo@192.168.6.21:6101;r2=on;lr=on;ftag=QNRtb5XTpM;rm=8;did=d.1c51>,<sip:mo@192.168.6.21:6101;transport=tcp;r2=on;lr=on;ftag=QNRtâ
                    b5XTpM;rm=8;did=d.1c51>
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2014]: internal_print_all_dlg(): Dialog lifetime: 43200
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2015]: internal_print_all_dlg(): Dialog bind_address: tcp:192.168.6.21:6060
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2018]: internal_print_all_dlg(): Dialog-creating transaction pointer [0x7fc6918083a0]
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2046]: internal_print_all_dlg(): Releasing lock for dlgout
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2049]: internal_print_all_dlg(): ----------------------------
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:1992]: internal_print_all_dlg(): Trying to get lock for printing
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:1998]: internal_print_all_dlg(): ----------------------------
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:1999]: internal_print_all_dlg(): Dialog h_entry:h_id = [13 : 1206]
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2000]: internal_print_all_dlg(): Dialog age: 3
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2002]: internal_print_all_dlg(): Dialog call-id: PHkdmevTqxWmRmNrR1RHHMer
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2003]: internal_print_all_dlg(): Dialog state: 1
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2004]: internal_print_all_dlg(): Dialog ref counter: 1
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2005]: internal_print_all_dlg(): Dialog did: d.6b4
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2006]: internal_print_all_dlg(): Dialog from_tag: QNRtb5XTpM
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2007]: internal_print_all_dlg(): Dialog from_uri: sip:999888@ims.mnc001.mcc001.3gppnetwork.org
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2008]: internal_print_all_dlg(): Dialog caller contact: sip:10.46.0.3:50880;alias=10.46.0.3~50330~2
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2010]: internal_print_all_dlg(): Dialog first request cseq: 1
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2012]: internal_print_all_dlg(): Dialog caller route set: <sip:mo@192.168.6.21:6060;r2=on;lr=on;ftag=QNRtb5XTpM;did=d.5b4>,<sip:mo@192.168.6.21:6060;transport=tcp;r2=on;lr=on;ftag=QNRtb5XTpMâ
                    ;did=d.5b4>,<sip:mo@192.168.6.21:6101;r2=on;lr=on;ftag=QNRtb5XTpM;rm=8;did=d.1c51>,<sip:mo@192.168.6.21:6101;transport=tcp;r2=on;lr=on;ftag=QNRtb5XTpM;rm=8;did=d.1c51>
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2014]: internal_print_all_dlg(): Dialog lifetime: 43200
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2015]: internal_print_all_dlg(): Dialog bind_address: udp:192.168.6.21:6060
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2018]: internal_print_all_dlg(): Dialog-creating transaction pointer [0x7fc6917eb760]
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2046]: internal_print_all_dlg(): Releasing lock for dlgout
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2049]: internal_print_all_dlg(): ----------------------------
                    scscf[1125]: DEBUG: ims_dialog [dlg_handlers.c:2077]: print_all_dlgs(): ********************
```

#### `initial_cbs_inscript` (string)

This has been deprecated since dlg_manage has been removed.

### Functions

#### `set_dlg_profile(profile[, value])`

Inserts the current dialog into a profile. Note that if the profile does not supports values, this will be silently discarded. Also, there is no check for inserting the same dialog in the same profile for multiple times.

Meaning of the parameters is as follows:

- *profile* - name of the profile to be added to;
- *value* (optional) - string value to define the belonging of the dialog to the profile - note that the profile must support values. Pseudo-variables are supported.

This function can be used from REQUEST_ROUTE, BRANCH_ROUTE, REPLY_ROUTE and FAILURE_ROUTE.

**Example: `set_dlg_profile` usage**

```
...
set_dlg_profile("inbound_call");
set_dlg_profile("caller","$fu");
...
```

#### `unset_dlg_profile(profile[, value])`

Removes the current dialog from a profile.

Meaning of the parameters is as follows:

- *profile* - name of the profile to be removed from;
- *value* (optional) - string value to define the belonging of the dialog to the profile - note that the profile must support values. Pseudo-variables are supported.

This function can be used from BRANCH_ROUTE, REPLY_ROUTE and FAILURE_ROUTE.

**Example: `unset_dlg_profile` usage**

```
...
unset_dlg_profile("inbound_call");
unset_dlg_profile("caller","$fu");
...
```

#### `is_in_profile(profile[, value])`

Checks if the current dialog belongs to a profile. If the profile supports values, the check can be reinforced to take into account a specific value - if the dialog was inserted into the profile for a specific value. If no value is passed, only the simply belonging of the dialog to the profile is checked. Note that if the profile does not supports values, this will be silently discarded.

Meaning of the parameters is as follows:

- *profile* - name of the profile to be checked against;
- *value* (optional) - string value to further restrict the check. Pseudo-variables are supported.

This function can be used from REQUEST_ROUTE, BRANCH_ROUTE, REPLY_ROUTE and FAILURE_ROUTE.

**Example: `is_in_profile` usage**

```
...
if (is_in_profile("inbound_call")) {
    log("this request belongs to an inbound call\n");
}
...
if (is_in_profile("caller","XX")) {
    log("this request belongs to a call of user XX\n");
}
...
```

#### `get_profile_size(profile[, value], size)`

Returns the number of dialogs belonging to a profile. If the profile supports values, the check can be reinforced to take into account a specific value - how many dialogs were inserted into the profile with a specific value. If no value is passed, only simply belonging of the dialog to the profile is checked. Note that if the profile does not supports values, this will be silently discarded.

Meaning of the parameters is as follows:

- *profile* - name of the profile to get the size for;
- *value* (optional) - string value to further restrict the check. Pseudo-variables are supported;
- *size* - an AVP or script variable to return the profile size in.

This function can be used from REQUEST_ROUTE, BRANCH_ROUTE, REPLY_ROUTE and FAILURE_ROUTE.

**Example: `get_profile_size` usage**

```
...
if(get_profile_size("inbound_call","$avp(size)"))
    xlog("currently there are $avp(size) inbound calls\n");
...
if(get_profile_size("caller","$fu","$avp(size)"))
    xlog("currently, the user $fu has $avp(size) active outgoing calls\n");
...
```

#### `dlg_isflagset(flag)`

Check if the dialog flag is set or not.

Meaning of the parameters is as follows:

- *flag* - index of the flag - can be pseudo-variable.

This function can be used from BRANCH_ROUTE, REQUEST_ROUTE, ONREPLY_ROUTE and FAILURE_ROUTE.

**Example: `dlg_isflagset` usage**

```
...
if(dlg_isflagset("1"))
{
    ...
}
...
```

#### `dlg_setflag(flag)`

Set the dialog flag.

Meaning of the parameters is as follows:

- *flag* - index of the flag - can be pseudo-variable.

This function can be used from BRANCH_ROUTE, REQUEST_ROUTE, ONREPLY_ROUTE and FAILURE_ROUTE.

**Example: `dlg_setflag` usage**

```
...
dlg_setflag("1");
...
```

#### `dlg_resetflag(flag)`

Reset the dialog flag.

Meaning of the parameters is as follows:

- *flag* - index of the flag - can be pseudo-variable.

This function can be used from BRANCH_ROUTE, REQUEST_ROUTE, ONREPLY_ROUTE and FAILURE_ROUTE.

**Example: `dlg_resetflag` usage**

```
...
dlg_resetflag("1");
...
```

#### `dlg_terminate`

Terminates a dialog. In ims_dialog module this function now includes support for early as well as confirmed dialogs.

Meaning of the parameters is as follows:

- *side* - which side to terminate. It can be: caller, callee or both of them.
- *reason* - reason for termination.

This function can be used from BRANCH_ROUTE, REQUEST_ROUTE, ONREPLY_ROUTE and FAILURE_ROUTE.

**Example: `dlg_terminate` usage**

```
...
dlg_terminate("all", "Insufficient QoS");
...
```

#### `dlg_refer(side, address)`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

#### `dlg_manage()`

This has been deprecated in ims_dialog. Instead set dialog flag for initial INVITE and Route-parameter-callback execution for within-dialog requests.

#### `dlg_bridge(from, to, op)`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

#### `dlg_get(callid, ftag, ttag)`

Search and set current dialog based on Call-ID, From-Tag and To-Tag parameters.

Meaning of the parameters is as follows:

- *callid* - SIP call-id.
- *ftag* - SIP From tag.
- *ttag* - SIP To tag.

This function can be used from BRANCH_ROUTE, REQUEST_ROUTE, ONREPLY_ROUTE and FAILURE_ROUTE.

**Example: `dlg_get` usage**

```
...
if(dlg_get("abcdef", "123", "456"))
{
    dlg_bye("all");
}
...
```

#### `is_known_dlg()`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

### Exported statistics

#### `active_dialogs`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

#### `early_dialogs`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

#### `processed_dialogs`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

#### `expired_dialogs`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

#### `failed_dialogs`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

### RPC Commands

#### `dlg.list`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

#### `dlg.list_ctx`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

#### `dlg.dlg_list`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

#### `dlg.dlg_list_ctx`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

#### `dlg.end_dlg`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

#### `dlg.profile_get_size`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

#### `dlg.profile_list`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

#### `dlg.bridge_dlg`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

### Exported pseudo-variables

#### `$DLG_count`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

#### `$DLG_status`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

#### `$DLG_lifetime`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

#### `$dlg(...)`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

#### `$dlg_ctx(...)`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

#### `$dlg_var(key)`

This function is currently not supported by the ims_dialog module. To be incorporated in the future.

## Developer Guide

### Available Functions

#### `register_dlgcb (dialog, type, cb, param, free_param_cb)`

Register a new callback to the dialog.

Meaning of the parameters is as follows:

- *struct dlg_cell\* dlg* - dialog to register callback to. It may be NULL only for DLGCB_CREATED callback type, which is not a per dialog type.

- *int type* - types of callbacks; more types may be registered for the same callback function; only DLGCB_CREATED must be registered alone. Possible types:

  - *DLGCB_LOADED*
  - *DLGCB_CREATED* - called when a new dialog is created - it's a global type (not associated to any dialog)
  - *DLGCB_FAILED* - called when the dialog was negatively replied (non-2xx) - it's a per dialog type.
  - *DLGCB_CONFIRMED_NA* - called when the dialog is confirmed (2xx replied) but the setup-concluding ACK message from the caller is yet pending - it's a per dialog type.
  - *DLGCB_CONFIRMED* - called when the dialog is confirmed (2xx replied) and the setup-concluding ACK message from the caller has been seen - it's a per dialog type.
  - *DLGCB_REQ_WITHIN* - called when the dialog matches a sequential request (excluding setup-concluding ACK messages which are handled in DLGCB_CONFIRMED) - it's a per dialog type.
  - *DLGCB_TERMINATED* - called when the dialog is terminated via BYE - it's a per dialog type.
  - *DLGCB_TERMINATED_CONFIRMED* - called when response to a BYE request is received - it's a per dialog type.
  - *DLGCB_EXPIRED* - called when the dialog expires without receiving a BYE - it's a per dialog type.
  - *DLGCB_EARLY* - called when the dialog is created in an early state (18x replied) - it's a per dialog type.
  - *DLGCB_RESPONSE_FWDED* - called when the dialog matches a reply to the initial INVITE request - it's a per dialog type.
  - *DLGCB_RESPONSE_WITHIN* - called when the dialog matches a reply to a subsequent in dialog request - it's a per dialog type.
  - *DLGCB_MI_CONTEXT* - called when the mi dlg_list_ctx command is invoked - it's a per dialog type.
  - *DLGCB_SPIRALED* - called when the dialog matches a spiraling request - it's a per dialog type.
  - *DLGCB_DESTROY*

- *dialog_cb cb* - callback function to be called. Prototype is: “void (dialog_cb) (struct dlg_cell\* dlg, int type, struct dlg_cb_params \* params); ”

- *void \*param* - parameter to be passed to the callback function.

- *param_free callback_param_free* - callback function to be called to free the param. Prototype is: “void (param_free_cb) (void \*param);”

#### `terminate_dlg (str callid, str ftag, str ttag, hdrs)`

Terminate a Dialog identified by callid, ftag and ttag in early or confirmed state.

Meaning of parameters is as follows:

- *str\* callid* - callid of dialog to terminate.
- *str\* ftag* - from_tag of dialog to terminate.
- *str\* ttag* - to tag of dialog to terminate.
- *str\* hdrs* - string containing extra headers (full format) to be added to the BYE requests of the dialog.

#### `lookup_terminate_dlg (unsigned int h_entry, unsigned int h_id, hdrs)`

Terminate a Dialog identified by h_entry and h_id (similar to dlg_end_dlg command via XMLRPC).

Meaning of parameters is as follows:

- *unsigned int h_entry* - Number of the table, where to find the dialog
- *unsigned int h_id* - Number of the entry in the table, where to find the dialog terminate.
- *str\* hdrs* - string containing extra headers (full format) to be added to the BYE requests of the dialog.

#### `set_dlg_var (dlg, key, val)`

Add a variable to the dialog structure

Meaning of parameters is as follows:

- *struct dlg_cell\* dlg* - dialog to add to.
- *str\* key* - Name of the variable.
- *str\* val* - Value of the variable.

#### `get_dlg_var (dlg, key)`

Retrieves a variable attached to the dialog structure

Meaning of parameters is as follows:

- *struct dlg_cell\* dlg* - dialog to get the variable from.
- *str\* key* - Name of the variable.

#### `get_current_dialog ()`

Get the current dialog for a message, if exists

## Frequently Asked Questions

**Q:** What happened with “use_tight_match” parameter?

**A:** The parameter was removed with version 1.3 as the option of tight matching became mandatory and not configurable. Now, the tight matching is done all the time (when using DID matching).

**Q:** Why is there an ims_dialog module and a dialog module?

**A:** The ims_dialog module addresses shortcomings in the initial dialog module design. It makes some large changes to the API and therefore must be introduced slowly. It is currently in the early development stages. Eventually the ims_dialog module should replace the dialog module.

**Q:** Where can I find more about Kamailio?

**A:** Take a look at <https://www.kamailio.org/>.

**Q:** Where can I post a question about this module?

**A:** First at all check if your question was already answered on one of our mailing lists:

- User Mailing List - <https://lists.kamailio.org/mailman3/postorius/lists/sr-users.lists.kamailio.org/>
- Developer Mailing List - <https://lists.kamailio.org/mailman3/postorius/lists/sr-dev.lists.kamailio.org/>

E-mails regarding any stable Kamailio release should be sent to <sr-users@lists.kamailio.org> and e-mails regarding development versions should be sent to <sr-dev@lists.kamailio.org>.

**Q:** How can I report a bug?

**A:** Please follow the guidelines provided at: <https://github.com/kamailio/kamailio/issues>.
