# mysql Module

**Authors**

- Daniel-Constantin Mierla, <miconda@gmail.com>

**Editors**

- Daniel-Constantin Mierla, <miconda@gmail.com>

Copyright © 2006 Voice Sistem SRL

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`ping_interval` (integer)](#ping_interval-integer)
    - [`connect_timeout` (integer)](#connect_timeout-integer)
    - [`send_timeout` (integer)](#send_timeout-integer)
    - [`receive_timeout` (integer)](#receive_timeout-integer)
    - [`retries` (integer)](#retries-integer)
    - [`server_timezone` (integer)](#server_timezone-integer)
    - [`timeout_interval` (integer)](#timeout_interval-integer)
    - [`auto_reconnect` (integer)](#auto_reconnect-integer)
    - [`insert_delayed` (integer)](#insert_delayed-integer)
    - [`update_affected_found` (integer)](#update_affected_found-integer)
    - [`unsigned_type` (integer)](#unsigned_type-integer)
    - [`opt_ssl_mode` (integer)](#opt_ssl_mode-integer)
    - [`opt_ssl_ca` (string)](#opt_ssl_ca-string)
  - [Functions](#functions)
  - [Installation](#installation)
  - [Reading configuration from my.cnf](#reading-configuration-from-mycnf)

## Admin Guide

### Overview

This is a module which provides MySQL connectivity for Kamailio. It implements the DB API defined in Kamailio.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *No dependencies on other Kamailio modules*.

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *mysql* - the development libraries for the MySQL database. In some Linux distributions named "libmysqlclient-dev". *MariaDB* - the development libraries for the MariaDB database. In some Linux distributions named "libmariadbclient-dev".

### Parameters

#### `ping_interval` (integer)

Time interval in seconds to send ping messages to MySQL server in order to keep the connection open.

*Default value is 300 (5 min).*

**Example: Set `ping_interval` parameter**

```
...
modparam("db_mysql", "ping_interval", 600)
...
```

#### `connect_timeout` (integer)

Connection timeout in seconds for MySQL server connection attempts.

*Default value is 2 (2 sec).*

**Example: Set `connect_timeout` parameter**

```
...
modparam("db_mysql", "connect_timeout", 5)
...
```

#### `send_timeout` (integer)

Send timeout in seconds for MySQL server operations. This option is only enabled for MySQL client library versions \>= 5.0.25 or \>= 4.1.22. If set to 0 and the client library supports it, the default value is 2 seconds.

*Default value is 0 (0 - use default 2 sec if supported).*

**Example: Set `send_timeout` parameter**

```
...
modparam("db_mysql", "send_timeout", 5)
...
```

#### `receive_timeout` (integer)

Receive timeout in seconds for MySQL server operations. This option is only enabled for MySQL client library versions \>= 5.0.25 or \>= 4.1.22. If set to 0 and the client library supports it, the default value is 4 seconds.

*Default value is 0 (0 - use default 4 sec if supported).*

**Example: Set `receive_timeout` parameter**

```
...
modparam("db_mysql", "receive_timeout", 10)
...
```

#### `retries` (integer)

Number of retries when a MySQL command fails.

*Default value is 1 (1 retry).*

**Example: Set `retries` parameter**

```
...
modparam("db_mysql", "retries", 3)
...
```

#### `server_timezone` (integer)

Control if kamailio converts a time to string using the local timezone or if MySQL will convert it using FROM_UNIXTIME. This option is useful if kamailio and the database are configured for different timezones.

*Default value is 0 (use local conversion)*

**Example: Set `server_timezone` parameter**

```
...
modparam("db_mysql", "server_timezone", 1)
...
```

#### `timeout_interval` (integer)

Time interval (in seconds) after that a connection attempt, read or write request is aborted. The value counts three times, as several retries are done from the driver before it gives up.

The read timeout parameter is ignored on MySQL driver versions prior to “5.1.12”, “5.0.25” and “4.1.22”. The write timeout parameter is ignored on versions prior to “5.1.12” and “5.0.25”, the “4.1” release don't support it at all.

*Default value is 2 (6 sec).*

**Example: Set `timeout_interval` parameter**

```
...
modparam("db_mysql", "timeout_interval", 2)
...
```

#### `auto_reconnect` (integer)

Configure whether the module should automatically reconnect to MySQL server if the connection was lost.

*Default value is 1 (1 - on / 0 - off).*

**Example: Set `auto_reconnect` parameter**

```
...
modparam("db_mysql", "auto_reconnect", 0)
...
```

#### `insert_delayed` (integer)

If set to 1, all INSERT SQL queries will be sent to MySQL server as INSERT DELAYED.

*Default value is 0 (1 - on / 0 - off).*

**Example: Set `insert_delayed` parameter**

```
...
modparam("db_mysql", "insert_delayed", 1)
...
```

#### `update_affected_found` (integer)

If set to 1, all UPDATE SQL queries will return the number of matched rows instead of the number of "updated" rows.

*Default value is 0 (1 - on / 0 - off).*

**Example: Set `update_affected_found` parameter**

```
...
modparam("db_mysql", "update_affected_found", 1)
...
```

#### `unsigned_type` (integer)

If set to 1, unsigned integer types from MySQL are mapped to unsigned types in the internal DB API.

*Default value is 0 (0 - off).*

**Example: Set `unsigned_type` parameter**

```
...
modparam("db_mysql", "unsigned_type", 1)
...
```

#### `opt_ssl_mode` (integer)

Control how the connection to MySQL server is done in regards to SSL/TLS. If set to 1, SSL/TLS mode is disabled.

The 'include/mysql.h' starting with MySQL 5.7.11 defines the values for this option as enum: 'mysql_ssl_mode { SSL_MODE_DISABLED=1, SSL_MODE_PREFERRED, SSL_MODE_REQUIRED, SSL_MODE_VERIFY_CA, SSL_MODE_VERIFY_IDENTITY}'.

Note: if the value of this parameter is 1, it enforces SSL_MODE_DISABLED, any other value is passed to the mysql_options(), not checking if it is defined.

MariaDB client configuration uses the following values: 0, 1 use plain, 2/3/4 for MYSQL_OPT_SSL_ENFORCE, 5 for MYSQL_OPT_SSL_VERIFY_SERVER_CERT (see MariaDB Connector/C documentation) Other values are ignored.

*Default value is 0 (0 - off).*

**Example: Set `opt_ssl_mode` parameter**

```
...
modparam("db_mysql", "opt_ssl_mode", 1)
...
```

#### `opt_ssl_ca` (string)

Configures the CA certs used to verify the MySQL server cert when SSL is enabled.

Required when opt_ssl_mode = 4 or 5 and db_mysql is built with libmysqlclient.

*Default value is NULL (NULL - not configured).*

**Example: Set `opt_ssl_ca` parameter**

```
...
modparam("db_mysql", "opt_ssl_ca", "/etc/ssl/certs/mysql-ca.pem")
...
```

### Functions

No function exported to be used from configuration file.

### Installation

Because it depends on an external library, the mysql module is not compiled and installed by default. You can use one of these options.

- \- edit the "Makefile" and remove "db_mysql" from "excluded_modules" list. Then follow the standard procedure to install Kamailio: "make all; make install".
- \- from command line use: 'make all include_modules="db_mysql"; make install include_modules="db_mysql"'.

### Reading configuration from my.cnf

In order to take into account specific mysql client options, a my.cnf config group can be passed using the *db_url* module parameter. This is done by setting *\[group\]* in front of or instead of the host part. The following examples are valid *db_url* definitions, which include a my.cnf group:

- mysql://user:pass@\[group\]host:port/db
- mysql://user:pass@\[group\]:port/db
- mysql://user:pass@\[group\]/db
- mysql://\[group\]/db

**Example: Set a my.cnf group in `db_url` parameter**

```
...
modparam("usrloc", "db_url", "mysql://[kamailio]/kamailio)
...
```

**Example: Adding a kamailio group to my.cnf**

```
...
[kamailio]
socket = /path/to/mysql.sock
user = kamailiouser
password = kamailiopass
default-character-set = utf8
...
```

In addition to the given group, also the *\[client\]* section is read, in the order given in my.cnf. So if you for example specify a *socket* in both your specific group and the client group, then the value is taken from the last one.

**Example: Using \[client\] and specific group**

```
...
[client]
socket = /run/mysql/mysqld.sock

[kamailio]
socket = /path/to/mysqld.sock
user = kamailiouser
password = kamailiopass
default-character-set = utf8
...
```

In the example given above, the socket */path/to/mysqld.sock* is used by Kamailio because both *\[kamailio\]* and *\[client\]* define this option, and the latter overwrites the first.
