# oracle Module

**Authors**

- Iouri Kharon, <yjh@styx.cabel.net>
- Yury Skandarov, <kandman@trunkmobile.com>
- Iakov Kharon, <jyh@trunkmobile.com>

**Editors**

- Iouri Kharon, <yjh@styx.cabel.net>

Copyright © 2007,2008 TRUNK MOBILE, INC.

## Table of Contents

- [User's Guide](#users-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`timeout` (fixedpoint)](#timeout-fixedpoint)
    - [`reconnect` (fixedpoint)](#reconnect-fixedpoint)
  - [Functions](#functions)
  - [Installation](#installation)
  - [Utility kamailio_orasel](#utility-kamailio_orasel)

## User's Guide

### Overview

This is a module which provides Oracle connectivity for Kamailio. It implements the DB API defined in Kamailio. If you want to use the nathelper module, or any other modules that calls the get_all_ucontacts API export from usrloc, then you need to set the *DORACLE_USRLOC* define in the Makefile.defs file before compilation.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *No dependencies on other Kamailio modules*.

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *instantclient-sdk-10.2.0.3* - the development headers and libraries of OCI.

### Parameters

#### `timeout` (fixedpoint)

Timeout value for any operation with BD.

Possible values is from 0.1 to 10.0 seconds.

*Default value is 3.0 (3 second).*

If the value of timeout parameter is set to 0, the module uses synchronous mode (without timeout).

**Example: Set `timeout` parameter**

```
...
modparam("db_oracle", "timeout", 1.5)
...
```

**Example: Disable asynchronous mode**

```
...
modparam("db_oracle", "timeout", 0)
...
```

#### `reconnect` (fixedpoint)

Timeout value for connect (create session) operation.

Possible values is from 0.1 to 10.0 seconds.

*Default value is 0.2 (200 milliseconds).*

**Example: Set `reconnect` parameter**

```
...
modparam("db_oracle", "reconnect", 0.5)
...
```

### Functions

No function exported to be used from configuration file.

### Installation

Because it depends on an external library, the oracle module is not compiled and installed by default. You can use one of the next options.

- \- edit the "Makefile" and remove "db_oracle" from "excluded_modules" list. Then follow the standard procedure to install Kamailio: "make all; make install".
- \- from command line use: 'make all include_modules="db_oracle"; make install include_modules="db_oracle"'.

### Utility kamailio_orasel

For working with kamctl script, should be able to print the 'query' results to the terminal in a user-readable form. The standard command-line Oracle client (sqlplus) is not quite suitable for this, as it cannot align row width to real (received) data's (it always prints a cell width as described in the db scheme). This problem has been solved by inclusion the utility kamailio_oracle, which formats printing approximately in the same way as the 'mysql' client utility. In addition, this utility known about the "agreements and types" in DB that are used in Kamailio for the work with Oracle and formats printing taking these into account.
