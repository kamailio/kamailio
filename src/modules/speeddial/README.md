# SpeedDial Module

**Authors**

- Elena-Ramona Modroiu, <ramona@rosdev.ro>, <http://www.rosdev.ro>

**Editors**

- Elena-Ramona Modroiu, <ramona@rosdev.ro>

Copyright © 2004 Voice Sistem SRL

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`db_url` (string)](#db_url-string)
    - [`user_column` (string)](#user_column-string)
    - [`domain_column` (string)](#domain_column-string)
    - [`sd_user_column` (string)](#sd_user_column-string)
    - [`sd_domain_column` (string)](#sd_domain_column-string)
    - [`new_uri_column` (string)](#new_uri_column-string)
    - [`domain_prefix` (string)](#domain_prefix-string)
    - [`use_domain` (int)](#use_domain-int)
  - [Functions](#functions)
    - [`sd_lookup(table [, owner])`](#sd_lookuptable--owner)
  - [Installation and Running](#installation-and-running)
    - [Kamailio config file](#kamailio-config-file)

## Admin Guide

### Overview

This module provides on-server speed dial facilities. A user can store records consisting of pairs short numbers (2 digits) and SIP addresses into a table of Kamailio. Then it can dial the two digits whenever it wants to call the SIP address associated with them.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *database module (mysql, dbtext, ...)*.

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *None*.

### Parameters

#### `db_url` (string)

The URL of database where the table containing speed dial records.

*Default value is DEFAULT_RODB_URL.*

**Example: Set `db_url` parameter**

```
...
modparam("speeddial", "db_url", "mysql://kamailio:kamailiorw@localhost/kamailio")
...
```

#### `user_column` (string)

The name of column storing the user name of the owner of the speed dial record.

*Default value is “username”.*

**Example: Set `user_column` parameter**

```
...
modparam("speeddial", "user_column", "userid")
...
```

#### `domain_column` (string)

The name of column storing the domain of the owner of the speed dial record.

*Default value is “domain”.*

**Example: Set `domain_column` parameter**

```
...
modparam("speeddial", "domain_column", "userdomain")
...
```

#### `sd_user_column` (string)

The name of the column storing the user part of the short dial address.

*Default value is “sd_username”.*

**Example: Set `sd_user_column` parameter**

```
...
modparam("speeddial", "sd_user_column", "short_user")
...
```

#### `sd_domain_column` (string)

The name of the column storing the domain of the short dial address.

*Default value is “sd_domain”.*

**Example: Set `sd_domain_column` parameter**

```
...
modparam("speeddial", "sd_domain_column", "short_domain")
...
```

#### `new_uri_column` (string)

The name of the column containing the URI that will be use to replace the short dial URI.

*Default value is “new_uri”.*

**Example: Set `new_uri_column` parameter**

```
...
modparam("speeddial", "new_uri_column", "real_uri")
...
```

#### `domain_prefix` (string)

If the domain of the owner (From URI) starts with the value of this parameter, then it is stripped before performing the lookup of the short number.

*Default value is NULL.*

**Example: Set `domain_prefix` parameter**

```
...
modparam("speeddial", "domain_prefix", "tel.")
...
```

#### `use_domain` (int)

The parameter specifies whether or not to use the domain when searching a speed dial record (0 - no domain, 1 - use domain from From URI, 2 - use both domains, from From URI and from request URI).

*Default value is 0.*

**Example: Set `use_domain` parameter**

```
...
modparam("speeddial", "use_domain", 1)
...
```

### Functions

#### `sd_lookup(table [, owner])`

The function lookups the short dial number from R-URI in 'table' and replaces the R-URI with associated address.

Meaning of the parameters is as follows:

- *table* - The name of the table storing the speed dial records.
- *owner* - The SIP URI of the owner of short dialing codes. If not present, URI of From header is used.

This function can be used from REQUEST_ROUTE.

**Example: `sd_lookup` usage**

```
...
# 'speed_dial' is the default table name created by kamailio db script
if(uri=~"sip:[0-9]{2}@.*")
    sd_lookup("speed_dial");
# use auth username
if(uri=~"sip:[0-9]{2}@.*")
    sd_lookup("speed_dial", "sip:$au@$fd");
...
```

### Installation and Running

#### Kamailio config file

Next picture displays a sample usage of speeddial.

**Example: Kamailio config script - sample speeddial usage**

```
...
#
# sample config script to use speeddial module
#

# ----------- global configuration parameters ------------------------

check_via=no    # (cmd. line: -v)
dns=no          # (cmd. line: -r)
rev_dns=no      # (cmd. line: -R)

# ------------------ module loading ----------------------------------

loadmodule "sl.so"
loadmodule "tm.so"
loadmodule "rr.so"
loadmodule "maxfwd.so"
loadmodule "usrloc.so"
loadmodule "registrar.so"
loadmodule "textops.so"
loadmodule "mysql.so"
loadmodule "speeddial.so"
loadmodule "jsonrpcs.so"

# ----------------- setting module-specific parameters ---------------

# -- usrloc params --

modparam("usrloc", "db_mode",   0)

# -- rr params --
# add value to ;lr param to make some broken UAs happy
modparam("rr", "enable_full_lr", 1)

# -------------------------  request routing logic -------------------

# main routing logic
route{

    # initial sanity checks 
    if (!mf_process_maxfwd_header("10"))
    {
        sl_send_reply("483","Too Many Hops");
        exit;
    };

    if (!method=="REGISTER") record_route();

    if (loose_route())
    {
        if (!t_relay())
        {
            sl_reply_error();
        };
        exit;
    };

    if (!uri==myself)
    {
        if (!t_relay())
        {
            sl_reply_error();
        };
        exit;
    };

    if (uri==myself)
    {
        if (method=="REGISTER")
        {
            save("location");
            exit;
        };

        if(uri=~"sip:[0-9]{2}@.*")
            sd_lookup("speeddial");

        lookup("aliases");
        if (!uri==myself)
        {
            if (!t_relay())
            {
                sl_reply_error();
            };
            exit;
        };

        if (!lookup("location"))
        {
            sl_send_reply("404", "Not Found");
            exit;
        };
    };

    if (!t_relay())
    {
        sl_reply_error();
    };
}


...
```
