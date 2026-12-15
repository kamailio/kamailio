# matrix Module

**Authors**

- Hardy Kahl, 1&1 Internet AG

**Editors**

- Henning Westerholt, 1&1 Internet AG, <henning.westerholt@1und1.de>

Copyright © 2008 1&1 Internet AG

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`db_url` (string)](#db_url-string)
    - [`matrix_table` (string)](#matrix_table-string)
    - [`matrix_first_col` (string)](#matrix_first_col-string)
    - [`matrix_second_col` (string)](#matrix_second_col-string)
    - [`matrix_res_col` (string)](#matrix_res_col-string)
  - [Functions](#functions)
    - [`matrix (string first, string second, string dstavp)`](#matrix-string-first-string-second-string-dstavp)
  - [RPC Commands](#rpc-commands)
    - [`matrix.reload`](#matrixreload)
  - [Installation and Running](#installation-and-running)
    - [Database setup](#database-setup)
- [Module parameter for database access.](#module-parameter-for-database-access)
  - [`db_url` (String)](#db_url-string-1)
  - [`matrix_table` (String)](#matrix_table-string-1)
  - [`matrix_first_col` (string)](#matrix_first_col-string-1)
  - [`matrix_second_col` (string)](#matrix_second_col-string-1)
  - [`matrix_res_col` (string)](#matrix_res_col-string-1)

## Admin Guide

### Overview

The matrix module can be used to arbitrary lookup operations over an array. One possible use-case is to define which routing tree should be used depending on the preferred carrier of the source number and the carrier id of the destination number. The matrix cells are read from a database and can be reloaded using a FIFO command. You do not have to define all matrix cells. The matrix can be sparse. Currently, the implementation is designed for a small number of columns (they are stored in a linked list). This does not scale well and has to be replaced by more an efficient data data structure when needed.

### Dependencies

#### Kamailio Modules

The module depends on the following modules (in other words the listed modules must be loaded before this module):

- *none*

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *none*

### Parameters

#### `db_url` (string)

The URL for the database connection.

*Default value is “mysql://kamailioro:kamailioro@localhost/kamailio”.*

**Example: Set `db_url` parameter**

```
...
modparam("matrix", "db_url", "mysql://kamailioro:kamailioro@localhost/kamailio")
...
```

#### `matrix_table` (string)

The name of the table containing the matrix data.

*Default value is “matrix”.*

**Example: Set `matrix_table` parameter**

```
...
modparam("matrix", "matrix_table", "matrix")
...
```

#### `matrix_first_col` (string)

The name of the column containing the first row in the matrix.

*Default value is “first”.*

**Example: Set `matrix_first_col` parameter**

```
...
modparam("matrix", "matrix_first_col", "first")
...
```

#### `matrix_second_col` (string)

The name of the column containing the second row in the matrix.

*Default value is “second”.*

**Example: Set `matrix_second_col` parameter**

```
...
modparam("matrix", "matrix_second_col", "second")
...
```

#### `matrix_res_col` (string)

The name of the column containing the result ID to be used.

*Default value is “res”.*

**Example: Set `matrix_res_col` parameter**

```
...
modparam("matrix", "matrix_res_col", "res")
...
```

### Functions

#### `matrix (string first, string second, string dstavp)`

Looks up the desired result ID in the matrix for the given column and value and saves the result in dstavp. Returns false if the cell is not defined or when an error occurred. Pseudo-variables or AVPs can be used for first and second.

**Example: `matrix` usage**

```
...
if (!matrix("$avp(first)", "$avp(second)", "$avp(route_tree)"))
  $avp(route_tree) = $avp(frst); # default routing as defined for source number
}
cr_route("$avp(route_tree)", "$rd", "$rU", "$rU", "call_id");
...
```

### RPC Commands

#### `matrix.reload`

Reloads the internal matrix representation from the database. This is necessary after entries in the database have been changed.

**Example: `matrix.reload` usage**

```
...
kamctl rpc matrix.reload
...
```

### Installation and Running

#### Database setup

Before running Kamailio with matrix, you have to set up the database table where the module will read the matrix data. For that, if the table was not created by the installation script or you choose to install everything by yourself you can use the matrix-create.sql SQL script in the database directories in the kamailio/scripts folder as template. Database, table, and column names can be set with module parameters so they can be changed. You can also find the complete database documentation on the project webpage, https://www.kamailio.org/docs/db-tables/kamailio-db-devel.html.

**Example: Example database content - matrix table**

```
...
+---------+--------------+---------+
|  first  |    second    |   res   |
+---------+--------------+---------+
|       1 |            9 |       2 |
|       2 |           69 |       1 |
|       2 |           13 |       3 |
+---------+--------------+---------+
...
```

## Module parameter for database access.

### `db_url` (String)

URL to the database containing the data.

*Default value is “mysql://kamailioro:kamailioro@localhost/kamailio”.*

**Example: Set `db_url` parameter**

```
...
modparam("matrix", "db_url", "dbdriver://username:password@dbhost/dbname")
...
```

### `matrix_table` (String)

Name of the matrix table for the matrix module.

*Default value is “matrix”.*

**Example: Set `matrix_table` parameter**

```
...
modparam("matrix", "matrix_table", "matrix")
...
```

### `matrix_first_col` (string)

The row index in the matrix

**Example: Set `matrix_first_col` parameter**

```
...
modparam("matrix", "matrix_first_col", "first")
...
```

### `matrix_second_col` (string)

The column index in the matrix

**Example: Set `matrix_second_col` parameter**

```
...
modparam("matrix", "matrix_second_col", "second")
...
```

### `matrix_res_col` (string)

The resource contained in the matrix

**Example: Set `matrix_res_col` parameter**

```
...
modparam("matrix", "matrix_res_col", "res")
...
```
