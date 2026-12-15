# DBTEXT Module

**Authors**

- Daniel-Constantin Mierla, <miconda@gmail.com>

**Editors**

- Ovidiu Sas, <osas@voipembedded.com>
- Daniel-Constantin Mierla, <miconda@gmail.com>
- Olle E. Johansson, <oej@edvina.net>

Copyright © 2003, 2004 FhG FOKUS

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
    - [Design of dbtext engine](#design-of-dbtext-engine)
    - [Internal format of a dbtext table](#internal-format-of-a-dbtext-table)
  - [Known limitations](#known-limitations)
  - [Dependencies](#dependencies)
    - [Kamailio modules](#kamailio-modules)
    - [External libraries or applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`db_mode` (integer)](#db_mode-integer)
    - [`db_delim` (string)](#db_delim-string)
    - [`default_connection` (string)](#default_connection-string)
    - [`emptystring` (integer)](#emptystring-integer)
    - [`file_buffer_size` (integer)](#file_buffer_size-integer)
    - [`max_result_rows` (integer)](#max_result_rows-integer)
  - [Exported RPC Functions](#exported-rpc-functions)
    - [`db_text.dump`](#db_textdump)
    - [`db_text.query`](#db_textquery)
  - [Installation and Running](#installation-and-running)
    - [Using db_text with a basic Kamailio configuration](#using-db_text-with-a-basic-kamailio-configuration)
- [Developer Guide](#developer-guide)

## Admin Guide

### Overview

The module implements a simplified database engine based on text files. It can be used by Kamailio DB interface instead of other database module (like MySQL).

The module is meant for use in demos or small devices that do not support other DB modules. It keeps everything in memory and if you deal with large amount of data you may run out of memory quickly. Also, it does not implement all standard database facilities (like order by), it includes minimal functionality to work properly (who knows ?!?) with Kamailio.

NOTE: the timestamp is printed in an integer value from time_t structure. If you use it in a system that cannot do this conversion, it will fail (support for such situation is in to-do list).

NOTE: even when db_text is in non-caching mode, the module does not write back to hard drive after changes. In this mode, the module checks if the corresponding file on disk has changed, and reloads it. The write to disk happens at Kamailio shut down. If db_text is in caching mode, many "reload" functions in various modules will not work.

#### Design of dbtext engine

The dbtext database system architecture:

- A database is represented by a directory in the local file system.

  NOTE: when you use *dbtext* in Kamailio, the database URL for modules must be the path to the directory where the table-files are located, prefixed by “text://”, e.g., “text:///var/dbtext/ser”. If there is no “/” after “text://” then “CFG_DIR/” is inserted at the beginning of the database path. So, either you provide an absolute path to database directory or a relative one to “CFG_DIR” directory.

  Do not forget that all databases in Kamailio needs the “version” table.

- A table is represented by a text file inside database directory.

#### Internal format of a dbtext table

The first line is the definition of the columns. Each column must be declared in the following format:

- the name of column must not include white spaces.

- the format of a column definition is: *name(type,attr)*.

- between two column definitions must be a white space, e.g., “first_name(str) last_name(str)”.

- the type of a column can be:

  - *int* - integer numbers.
  - *double* - real numbers with two decimals.
  - *str* - strings with maximum size of 4KB.

- a column can have one of the attributes:

  - *auto* - only for 'int' columns, the maximum value in that column is incremented and stored in this field if it is not provided in queries.
  - *null* - accept null values in column fields.
  - if no attribute is set, the fields of the column cannot have null value.

- each other line is a row with data. The line ends with “\n”.

- the fields are separated by “:”.

- no value between two ':' (or between ':' and start/end of a row) means “null” value. If the parameter "emptystring" is enabled, db_text sets a NULL string to an empty string value.

- next characters must be escaped in strings: “\n”, “\r”, “\t”, “:”.

- *0* -- the zero value must be escaped too.

**Example: Sample of a dbtext table**

```
...
id(int,auto) name(str) flag(double) desc(str,null)
1:nick:0.34:a\tgood\: friend
2:cole:-3.75:colleague
3:bob:2.50:
...
```

**Example: Minimal Kamailio location dbtext table definition**

```
...
username(str) contact(str) expires(int) q(double) callid(str) cseq(int)
...
```

**Example: Minimal Kamailio subscriber dbtext table example**

```
...
username(str) password(str) ha1(str) domain(str) ha1b(str)
suser:supasswd:xxx:alpha.org:xxx
...
```

### Known limitations

This database interface does not support data insertion with default values. All such values specified in the database template are ignored. So it is advisable to specify all data for a column at insertion operations.

> [!NOTE]
> **Query Information using sqlops module**
>
> When a function accepts a raw query string and the input may include a “where” clause, the values of each key can be either an int or a double quoted string. For string comparisons, use double quotes around the literal value always. Numeric values should be written without quotes. You can use either a single-quoted query string or a double-quoted query string but for double-quoted strings you need to escape the double quotes for each value inside the string with a backslash. For example:
>
> ```
> modparam("db_text", "db_url", "text:///var/dbtext/ser")
>
> route {
>     # Single quoted query string with double quoted values
>     if (sql_xquery("ca", 'select * from domain where l_uuid = "abc123"', "ra") == 1) {
>         xlog("L_INFO", "domain: $xavp(ra=>domain)\n");
>     }
> }
> ```
> ```
> modparam("db_text", "db_url", "text:///var/dbtext/ser")
>
> route {
>     # Double quoted query string with escaped double quotes for values
>     if (sql_xquery("ca", "select * from domain where l_uuid = \"abc123\"", "ra") == 1) {
>         xlog("L_INFO", "domain: $xavp(ra=>domain)\n");
>     }
> }
> ```
>
> Single-quoted literals for values, for example *l_uuid ='abc123'*, are not accepted by the parser used for these queries and should be avoided.

### Dependencies

#### Kamailio modules

These modules must be loaded before this module:

- *none*.

#### External libraries or applications

These libraries or applications must be installed before running Kamailio with this module:

- *none*.

### Parameters

#### `db_mode` (integer)

Set caching mode (0) or non-caching mode (1). In caching mode, data is loaded at startup. In non-caching mode, the module checks every time a table is requested whether the corresponding file on disk has changed, and if yes, will re-load the table from file.

*Default value is “0”.*

**Example: Set `db_mode` parameter**

```
...
modparam("db_text", "db_mode", 1)
...
```

#### `db_delim` (string)

Set the delimiter inside the db_text file.

*Default value is “:”.*

**Example: Set `db_mode` parameter**

```
...
modparam("db_text", "db_delim", "|")
...
```

#### `default_connection` (string)

connection for use with rpc query command.

*Default value is “none” (off).*

**Example: Set `default_connection` parameter**

```
                    ...
                    modparam("db_text", "default_connection", "text:///var/db/kamailio/dbtext")
                    ...
```

#### `emptystring` (integer)

db_text by default handles an empty string as a NULL value. Some modules, like the dialplan module, does not accept NULL strings. If you enable emptystring an empty string will not be NULL, but an empty string.

*Default value is “0” (off).*

**Example: Set `emptystring` parameter**

```
...
modparam("db_text", "emptystring", 1)
...
```

#### `file_buffer_size` (integer)

size of the buffer used to read the text file. Some presence tables have columns with large content.

*Default value is “16384”.*

**Example: Set `file_buffer_size` parameter**

```
...
modparam("db_text", "file_buffer_size", 8192)
...
```

#### `max_result_rows` (integer)

number of rows to read from the text file.

*Default value is “100000”.*

**Example: Set `max_result_rows` parameter**

```
...
modparam("db_text", "max_result_rows", 1000000)
...
```

### Exported RPC Functions

#### `db_text.dump`

Write back to hard drive all modified tables.

Name: *db_text.dump*

Parameters: *none*

RPC Command Format:

```
            kamctl rpc db_text.dump
```

#### `db_text.query`

run sql command

Name: *db_text.query*

Parameters: *sqlcmd*

RPC Command Format:

```
            kamctl rpc db_text.query 'select * from location where username="xxx"'
```

### Installation and Running

Compile the module and load it instead of mysql or other DB modules.

REMINDER: when you use *text* in Kamailio, the database URL for modules must be the path to the directory where the table-files are located, prefixed by “text://”, e.g., “text:///var/dbtext/ser”. If there is no “/” after “text://” then “CFG_DIR/” is inserted at the beginning of the database path. So, either you provide an absolute path to database directory or a relative one to “CFG_DIR” directory.

**Example: Load the dbtext module**

```
...
loadmodule "/path/to/kamailio/modules_k/db_text.so"
...
modparam("module_name", "db_url", "text:///path/to/dbtext/database")
...
```

#### Using db_text with a basic Kamailio configuration

Here are definitions for the most important tables as well as a basic configuration file to use db_text with Kamailio. The table structures may change in time and you will have to adjust these examples. Check the source code directory “utils/kamctl/dbtext/kamailio” for current definitions.

You have to populate the table 'subscriber' by hand with user profiles in order to have authentication. To use with the given configuration file, the table files must be placed in the '/tmp/serdb' directory.

**Example: Definition of 'subscriber' table (one line)**

```
...
username(str) domain(str) password(str) first_name(str) last_name(str) phone(str) email_address(str) datetime_created(int) datetime_modified(int) confirmation(str) flag(str) sendnotification(str) greeting(str) ha1(str) ha1b(str) perms(str) allow_find(str) timezone(str,null) rpid(str,null)
...
```

**Example: Definition of 'location' and 'aliases' tables (one line)**

```
...
username(str) domain(str,null) contact(str,null) received(str) expires(int,null) q(double,null) callid(str,null) cseq(int,null) last_modified(str) flags(int) user_agent(str) socket(str)
...
```

**Example: Definition of 'version' table and sample records**

```
...
table_name(str) table_version(int)
subscriber:3
location:6
aliases:6
...
```

**Example: Configuration file**

```
...
#
#
# simple quick-start config script with dbtext
#

# ----------- global configuration parameters ------------------------

#debug=3         # debug level (cmd line: -ddd)
#fork=yes
#log_stderror=no        # (cmd line: -E)

check_via=no    # (cmd. line: -v)
dns=no          # (cmd. line: -r)
rev_dns=no      # (cmd. line: -R)
children=4

listen=10.100.100.1
port=5060

# ------------------ module loading ----------------------------------

# use dbtext database
loadmodule "modules/dbtext/dbtext.so"

loadmodule "modules/sl/sl.so"
loadmodule "modules/tm/tm.so"
loadmodule "modules/rr/rr.so"
loadmodule "modules/maxfwd/maxfwd.so"
loadmodule "modules/usrloc/usrloc.so"
loadmodule "modules/registrar/registrar.so"
loadmodule "modules/textops/textops.so"
loadmodule "modules/jonrpcs/jsonrpcs.so"

# modules for digest authentication
loadmodule "modules/auth/auth.so"
loadmodule "modules/auth_db/auth_db.so"

# ----------------- setting module-specific parameters ---------------

# -- usrloc params --

# use dbtext database for persistent storage
modparam("usrloc", "db_mode", 2)
modparam("usrloc|auth_db", "db_url", "text:///tmp/kamailiodb")

# -- auth params --
#
modparam("auth_db", "calculate_ha1", 1)
modparam("auth_db", "password_column", "password")
modparam("auth_db", "user_column", "username")
modparam("auth_db", "domain_column", "domain")

# -- rr params --
# add value to ;lr param to make some broken UAs happy
modparam("rr", "enable_full_lr", 1)

# -------------------------  request routing logic -------------------

# main routing logic

route{
    # initial sanity checks -- messages with
    # max_forwards==0, or excessively long requests
    if (!mf_process_maxfwd_header("10")) {
        sl_send_reply("483","Too Many Hops");
        exit;
    };
    if (msg:len >=  max_len ) {
        sl_send_reply("513", "Message too big");
        exit;
    };

    # we record-route all messages -- to make sure that
    # subsequent messages will go through our proxy; that's
    # particularly good if upstream and downstream entities
    # use different transport protocol
    if (!method=="REGISTER") record_route();

    # subsequent messages within a dialog should take the
    # path determined by record-routing
    if (loose_route()) {
        # mark routing logic in request
        append_hf("P-hint: rr-enforced\r\n");
        route(1);
        exit;
    };

    if (!uri==myself) {
        # mark routing logic in request
        append_hf("P-hint: outbound\r\n");
        route(1);
        exit;
    };

    # if the request is for other domain use UsrLoc
    # (in case, it does not work, use the following command
    # with proper names and addresses in it)
    if (uri==myself) {
        if (method=="REGISTER") {
            # digest authentication
            if (!www_authorize("", "subscriber")) {
                www_challenge("", "0");
                exit;
            };

            save("location");
            exit;
        };

        lookup("aliases");
        if (!uri==myself) {
            append_hf("P-hint: outbound alias\r\n");
            route(1);
            exit;
        };

        # native SIP destinations are handled using our USRLOC DB
        if (!lookup("location")) {
            sl_send_reply("404", "Not Found");
            exit;
        };
    };
    append_hf("P-hint: usrloc applied\r\n");
    route(1);
}

route[1]
{
    # send it out now; use stateful forwarding as it works reliably
    # even for UDP2TCP
    if (!t_relay()) {
        sl_reply_error();
    };
}


...
```

## Developer Guide

Once you have the module loaded, you can use the API specified by Kamailio DB interface.
