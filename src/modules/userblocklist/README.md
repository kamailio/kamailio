# userblocklist Module

**Editors**

- Henning Westerholt, 1&1 Internet AG, <henning.westerholt@1und1.de>
- Pawel Kuzak, 1&1 Internet AG, <pawel.kuzak@1und1.de>

Copyright © 2008 1&1 Internet AG

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`use_domain` (integer)](#use_domain-integer)
    - [`match_mode` (integer)](#match_mode-integer)
    - [`db_url` (String)](#db_url-string)
    - [`userblocklist_table` (String)](#userblocklist_table-string)
    - [`userblocklist_id_col` (string)](#userblocklist_id_col-string)
    - [`userblocklist_username_col` (string)](#userblocklist_username_col-string)
    - [`userblocklist_domain_col` (string)](#userblocklist_domain_col-string)
    - [`userblocklist_prefix_col` (string)](#userblocklist_prefix_col-string)
    - [`userblocklist_allowlist_col` (string)](#userblocklist_allowlist_col-string)
    - [`globalblocklist_table` (String)](#globalblocklist_table-string)
    - [`globalblocklist_id_col` (string)](#globalblocklist_id_col-string)
    - [`globalblocklist_prefix_col` (string)](#globalblocklist_prefix_col-string)
    - [`globalblocklist_allowlist_col` (string)](#globalblocklist_allowlist_col-string)
    - [`globalblocklist_description_col` (string)](#globalblocklist_description_col-string)
  - [Functions](#functions)
    - [`check_user_blocklist (string user, string domain, string number, string table)`](#check_user_blocklist-string-user-string-domain-string-number-string-table)
    - [`check_user_allowlist (string user, string domain, string number, string table)`](#check_user_allowlist-string-user-string-domain-string-number-string-table)
    - [`check_blocklist ([string table])`](#check_blocklist-string-table)
    - [`check_allowlist (string table)`](#check_allowlist-string-table)
  - [RPC Commands](#rpc-commands)
    - [`userblocklist.reload_blocklist`](#userblocklistreload_blocklist)
    - [`userblocklist.dump_blocklist`](#userblocklistdump_blocklist)
    - [`userblocklist.check_blocklist prefix`](#userblocklistcheck_blocklist-prefix)
    - [`userblocklist.check_allowlist prefix`](#userblocklistcheck_allowlist-prefix)
    - [`userblocklist.check_userblocklist prefix user [domain]`](#userblocklistcheck_userblocklist-prefix-user-domain)
    - [`userblocklist.check_userallowlist prefix user [domain]`](#userblocklistcheck_userallowlist-prefix-user-domain)
  - [Installation and Running](#installation-and-running)
    - [Database setup](#database-setup)

## Admin Guide

### Overview

The userblocklist module allows Kamailio to handle blocklists on a per user basis. This information is stored in a database table, which is queried to decide if the number (more exactly, the request URI user) is blocklisted or not.

An additional functionality that this module provides is the ability to handle global blocklists. These lists are loaded on startup into memory, thus providing a better performance than the userblocklist case. These global blocklists are useful to allow only calls to certain international destinations, i.e. block all not allowlisted numbers. They could also be used to prevent the blocklisting of important numbers, as allowlisting is supported too. This is useful for example to prevent the customer from blocking emergency call number or service hotlines.

The module exports four functions, `check_blocklist`, `check_allowlist`, `check_user_blocklist` and `check_user_allowlist` for usage in the configuration file. Furthermore it provides a RPC function to reload the global blocklist cache.

Please note that only numerical strings for matching are supported at the moment (the used library supports this already, but it is not yet implemented in the module). Non-digits on the beginning of the matched string are skipped, any later non-digits will stop the matching on this position.

### Dependencies

#### Kamailio Modules

The module depends on the following modules (in other words the listed modules must be loaded before this module):

- *database* -- Any db\_\* database module

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *none*

### Parameters

#### `use_domain` (integer)

If set to non-zero value, the domain column in the userblocklist table is used.

*Default value is “0”.*

**Example: Set `use_domain` parameter**

```
...
modparam("userblocklist", "use_domain", 1)
...
```

#### `match_mode` (integer)

The number of individual characters that are used for matching. Valid values are 10 or 128. When you specify 10, only digits will be used for matching, this operation mode is equivalent to the old behaviour. When configured with 128, all standard ASCII chars are available for matching. Please be aware that memory requirements for storing the routing tree in shared memory will also increase by a factor of 12.8.

*Default value is “10”.*

**Example: Set `match_mode` parameter**

```
...
modparam("userblocklist", "match_mode", 128)
...
```

#### `db_url` (String)

URL to the database containing the data.

*Default value is “mysql://kamailioro:kamailioro@localhost/kamailio”.*

**Example: Set `db_url` parameter**

```
...
modparam("userblocklist", "db_url", "dbdriver://username:password@dbhost/dbname")
...
```

#### `userblocklist_table` (String)

Name of the userblocklist table for the userblocklist module.

*Default value is “userblocklist”.*

**Example: Set `userblocklist_table` parameter**

```
...
modparam("userblocklist", "userblocklist_table", "userblocklist")
...
```

#### `userblocklist_id_col` (string)

unique ID

**Example: Set `userblocklist_id_col` parameter**

```
...
modparam("userblocklist", "userblocklist_id_col", "id")
...
```

#### `userblocklist_username_col` (string)

The user that is used for the blocklist lookup.

**Example: Set `userblocklist_username_col` parameter**

```
...
modparam("userblocklist", "userblocklist_username_col", "username")
...
```

#### `userblocklist_domain_col` (string)

The domain that is used for the blocklist lookup.

**Example: Set `userblocklist_domain_col` parameter**

```
...
modparam("userblocklist", "userblocklist_domain_col", "domain")
...
```

#### `userblocklist_prefix_col` (string)

The prefix that is matched for the blocklist.

**Example: Set `userblocklist_prefix_col` parameter**

```
...
modparam("userblocklist", "userblocklist_prefix_col", "prefix")
...
```

#### `userblocklist_allowlist_col` (string)

Specify if this is a blocklist (0) or an allowlist (1) entry.

**Example: Set `userblocklist_allowlist_col` parameter**

```
...
modparam("userblocklist", "userblocklist_allowlist_col", "allowlist")
...
```

#### `globalblocklist_table` (String)

Name of the globalblocklist table for the userblocklist module. Please note that this table is used when the check_blocklist function is called with no parameters.

*Default value is “globalblocklist”.*

**Example: Set `globalblocklist_table` parameter**

```
...
modparam("userblocklist", "globalblocklist_table", "globalblocklist")
...
```

#### `globalblocklist_id_col` (string)

unique ID

**Example: Set `globalblocklist_id_col` parameter**

```
...
modparam("userblocklist", "globalblocklist_id_col", "id")
...
```

#### `globalblocklist_prefix_col` (string)

The prefix that is matched for the blocklist.

**Example: Set `globalblocklist_prefix_col` parameter**

```
...
modparam("userblocklist", "globalblocklist_prefix_col", "prefix")
...
```

#### `globalblocklist_allowlist_col` (string)

Specify if this is a blocklist (0) or an allowlist (1) entry.

**Example: Set `globalblocklist_allowlist_col` parameter**

```
...
modparam("userblocklist", "globalblocklist_allowlist_col", "allowlist")
...
```

#### `globalblocklist_description_col` (string)

A comment for the entry.

**Example: Set `globalblocklist_description_col` parameter**

```
...
modparam("userblocklist", "globalblocklist_description_col", "description")
...
```

### Functions

#### `check_user_blocklist (string user, string domain, string number, string table)`

Finds the longest prefix that matches the request URI user (or the number parameter) for the given user and domain name in the database. If a match is found and it is not set to allowlist, false is returned. Otherwise, true is returned. Pseudo-variables or AVPs can be used for the user, domain and number parameters. The number and table variables are optional, the defaults are used if they are omitted. The number parameter can be used to check for example against the from URI user.

**Example: `check_user_blocklist` usage**

```
...
$avp(i:80) = $rU;
# rewrite the R-URI
if (!check_user_blocklist("$avp(i:80)", "$avp(i:82)")) {
    sl_send_reply("403", "Forbidden");
    exit;
}
...
```

#### `check_user_allowlist (string user, string domain, string number, string table)`

Finds the longest prefix that matches the request URI user (or the number parameter) for the given user and domain name in the database. If a match is found and it is set to allowlist, true is returned. Otherwise, false is returned. Pseudo-variables or AVPs can be used for the user, domain and number parameters. The number and table variables are optional, the defaults are used if they are omitted. The number parameter can be used to check for example against the from URI user.

**Example: `check_user_allowlist` usage**

```
...
$avp(i:80) = $rU;
# rewrite the R-URI
if (!check_user_allowlist("$avp(i:80)", "$avp(i:82)")) {
    # process request
    exit;
}
...
```

#### `check_blocklist ([string table])`

Finds the longest prefix that matches the request URI for the given table. If a match is found and it is not set to allowlist, false is returned. Otherwise, true is returned. If no table is given, then globalblocklist_table is used.

**Example: `check_blocklist` usage**

```
...
if (!check_blocklist("globalblocklist")) {
    sl_send_reply("403", "Forbidden");
    exit;
}
...
```

#### `check_allowlist (string table)`

Finds the longest prefix that matches the request URI for the given table. If a match is found and it is set to allowlist, true is returned. Otherwise, false is returned.

**Example: `check_allowlist` usage**

```
...
if (!check_allowlist("globalblocklist")) {
    sl_send_reply("403", "Forbidden");
    exit;
}
...
```

### RPC Commands

#### `userblocklist.reload_blocklist`

Reload the internal global blocklist cache. This is necessary after the database tables for the global blocklist have been changed.

**Example: `userblocklist.reload_blocklist` usage**

```
...
kamctl rpc userblocklist.reload_blocklist
...
```

#### `userblocklist.dump_blocklist`

Dumps the default, in memory, global_blocklist content to stdout. Note that a reload_blocklist should be issued before, in order to see the latest content of the database.

**Example: `userblocklist.dump_blocklist` usage**

```
...
kamctl rpc userblocklist.reload_blocklist
kamctl rpc userblocklist.dump_blocklist
...
```

#### `userblocklist.check_blocklist prefix`

Searches in the default, in memory, global list. Finds the longest prefix that matches the given prefix parameter. Returns true if the prefix is found and the allowlist is *not* set. Returns false otherwise - either prefix found and allowlist set or prefix not found. Note that a reload_blocklist should be issued before, in order to check through the latest content of the database.

**Example: `userblocklist.check_blocklist` usage**

```
...
kamctl rpc userblocklist.check_blocklist s:1234
...
```

#### `userblocklist.check_allowlist prefix`

Searches in the default, in memory, global list. Finds the longest prefix that matches the given prefix parameter. Returns true if the prefix is found and the allowlist is set. Returns false otherwise - either prefix found and allowlist *not* set or prefix not found. Note that a reload_blocklist should be issued before, in order to check through the latest content of the database.

**Example: `userblocklist.check_allowlist` usage**

```
...
kamctl rpc userblocklist.check_allowlist s:1234
...
```

#### `userblocklist.check_userblocklist prefix user [domain]`

Searches in the default user list table. Finds the longest prefix for the given user@domain that matches the given prefix parameter. Returns true if the prefix is found and the allowlist is *not* set. Returns false otherwise - either prefix found and allowlist set or prefix not found. Note that the domain parameter is optional. If not given, the second parameter is the considered to be the prefix.

**Example: `userblocklist.check_userblocklist` usage**

```
...
kamctl rpc userblocklist.check_userblocklist s:1234 s:49721123456788
...
```

#### `userblocklist.check_userallowlist prefix user [domain]`

Searches in the default user list table. Finds the longest prefix for the given user@domain that matches the given prefix parameter. Returns true if the prefix is found and the allowlist is set. Returns false otherwise - either prefix found and allowlist *not* set or prefix not found. Note that the domain parameter is optional. If not given, the second parameter is the considered to be the prefix.

**Example: `userblocklist.check_userallowlist` usage**

```
...
kamctl rpc userblocklist.check_userallowlist s:1234 s:49721123456788
...
```

### Installation and Running

#### Database setup

Before running Kamailio with the userblocklist module, you have to set up the database table where the module will read the blocklist data. For that, if the table was not created by the installation script or you choose to install everything by yourself you can use the *userblocklist-create.sql* SQL script in the database directories in the kamailio/scripts folder as template. Database and table name can be set with module parameters so they can be changed, but the name of the columns must be as they are in the SQL script. You can also find the complete database documentation on the project webpage, https://www.kamailio.org/docs/db-tables/kamailio-db-devel.html.

**Example: Example database content - globalblocklist table**

```
...
+----+-----------+-----------+
| id | prefix    | allowlist |
+----+-----------+-----------+
|  1 |           |         0 |
|  2 | 1         |         1 |
|  3 | 123456    |         0 |
|  4 | 123455787 |         0 |
+----+-----------+-----------+
...
```

This table will set up a global blocklist for all numbers, only allowing calls starting with “1”. Numbers that starts with “123456” and “123455787” are also blocklisted, because the longest prefix will be matched.

**Example: Example database content - userblocklist table**

```
...
+----+----------------+-------------+-----------+-----------+
| id | username       | domain      | prefix    | allowlist |
+----+----------------+-------------+-----------+-----------+
| 23 | 49721123456788 |             | 1234      |         0 |
| 22 | 49721123456788 |             | 123456788 |         1 |
| 21 | 49721123456789 |             | 12345     |         0 |
| 20 | 494675231      |             | 499034133 |         1 |
| 19 | 494675231      | test        | 499034132 |         0 |
| 18 | 494675453      | test.domain | 49901     |         0 |
| 17 | 494675454      |             | 49900     |         0 |
+----+----------------+-------------+-----------+-----------+
...
```

This table will set up user specific blocklists for certain usernames. For example for user “49721123456788” the prefix “1234” will be not allowed, but the number “123456788” is allowed. Additionally a domain could be specified that is used for username matching if the “use_domain” parameter is set.
