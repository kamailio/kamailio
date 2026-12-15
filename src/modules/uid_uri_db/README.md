# UID Uri_db Module

**Authors**

- Jan Janak, FhG FOKUS, <jan@iptel.org>

Copyright © 2003 FhG FOKUS

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
  - [Parameters](#parameters)
    - [`db_url` (string)](#db_url-string)
    - [`uri_table` (string)](#uri_table-string)
    - [`username_column` (string)](#username_column-string)
    - [`uri_domain_column` (string)](#uri_domain_column-string)
    - [`uri_uriuser_column` (string)](#uri_uriuser_column-string)
    - [`subscriber_table` (string)](#subscriber_table-string)
    - [`subscriber_user_column` (string)](#subscriber_user_column-string)
    - [`subscriber_domain_column` (string)](#subscriber_domain_column-string)
  - [Functions](#functions)
    - [`check_to()`](#check_to)
    - [`check_from()`](#check_from)
    - [`does_uri_exist()`](#does_uri_exist)

## Admin Guide

### Overview

Various checks related to SIP URI.

### Dependencies

The following modules must be loaded before this module:

- A SER database module.

### Parameters

#### `db_url` (string)

URL of the database to be used.

Default value is "mysql://serro:47serro11@localhost/ser".

**Example: Set `db_url` parameter**

```
...
modparam("module", "db_url", "mysql://username:password@localhost/ser")
...
```

#### `uri_table` (string)

Table containing list of allowed URIs for each user.

Default value is "uri".

**Example: Set `uri_table` parameter**

```
...
modparam("module", "uri_table", "uri")
...
```

#### `username_column` (string)

Column holding usernames in the URI table.

Default value is "username".

**Example: Set `username_column` parameter**

```
...
modparam("module", "username_column", "username")
...
```

#### `uri_domain_column` (string)

Column holding domain in the URI table.

Default value is "domain".

**Example: Set `uri_domain_column` parameter**

```
...
modparam("module", "uri_domain_column", "domain")
...
```

#### `uri_uriuser_column` (string)

Column holding URI username in the URI table.

Default value is "uri_user".

**Example: Set `uri_uriuser_column` parameter**

```
...
modparam("module", "uri_uriuser_column", "uri_user")
...
```

#### `subscriber_table` (string)

Name of the subscriber table.

Default value is "subscriber".

**Example: Set `subscriber_table` parameter**

```
...
modparam("module", "subscriber_table", "subscriber")
...
```

#### `subscriber_user_column` (string)

Column holding username in subscriber table.

Default value is "username".

**Example: Set `subscriber_user_column` parameter**

```
...
modparam("module", "subscriber_user_column", "username")
...
```

#### `subscriber_domain_column` (string)

Column holding domains in the subscriber table.

Default value is "domain".

**Example: Set `subscriber_domain_column` parameter**

```
...
modparam("module", "subscriber_domain_column", "domain")
...
```

### Functions

#### `check_to()`

Check To username against URI table or digest credentials.

**Example: `check_to` usage**

```
...
if (check_to()) {
    ...
};
...
```

#### `check_from()`

Check From username against URI table or digest credentials.

**Example: `check_from` usage**

```
...
if (check_from()) {
    ...
};
...
```

#### `does_uri_exist()`

Check if username in the request URI belongs to an existing user.

**Example: `does_uri_exist` usage**

```
...
if (does_uri_exist()) {
    ...
};
...
```
