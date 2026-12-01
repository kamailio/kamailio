# Statistics Module

**Authors**

- Bogdan Iancu, Voice Sistem SRL, <bogdan@voice-system.ro>

**Editors**

- Bogdan Iancu, <bogdan@voice-system.ro>

Copyright © 2006 Voice Sistem SRL

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`variable` (string)](#variable-string)
  - [Functions](#functions)
    - [`update_stat(variable,value)`](#update_statvariablevalue)
    - [`reset_stat(variable)`](#reset_statvariable)

## Admin Guide

### Overview

The Statistics module is a wrapper over the internal statistics manager, allowing the script writer to dynamically define and use of statistic variables.

By bringing the statistics support into the script, it takes advantage of the script flexibility in defining logics, making possible implementation of any kind of statistic scenario.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *No dependencies on other Kamailio modules*.

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *None*.

### Parameters

#### `variable` (string)

Name of a new statistic variable. The name may be followed by additional flag which describe the variable behavior:

- *no_reset* : variable cannot be reset.

**Example: variable example**

```
modparam("statistics", "variable", "register_counter")
modparam("statistics", "variable", "active_calls/no_reset")
```

### Functions

#### `update_stat(variable,value)`

Updates the value of the statistic variable with the new value.

Meaning of the parameters is as follows:

- *variable* - variable to be updated (it can be a string or a pseudovariable);
- *value* - value to update with; it may be also negative (it can be a string or pseudovariable).

This function can be used from ANY_ROUTE.

**Example: `update_stat` usage**

```
...
update_stat("register_counter", "+1");
...
$var(a_calls) = "active_calls";
update_stat("$var(a_calls)", "-1");
...
```

#### `reset_stat(variable)`

Resets to zero the value of the statistic variable.

Meaning of the parameters is as follows:

- *variable* - variable to be reset (it can be a string or a pseudovariable).

This function can be used from REQUEST_ROUTE, BRANCH_ROUTE, FAILURE_ROUTE and ONREPLY_ROUTE.

**Example: `reset_stat` usage**

```
...
reset_stat("register_counter");
...
$var(reg_counter) = "register_counter";
update_stat("$var(reg_counter)");
...
```
