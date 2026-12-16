# UID Gflags Module

**Authors**

- Jiri Kuthan, <jiri@iptel.org>

Copyright © 2004 FhG FOKUS

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Parameters](#parameters)
    - [`initial` (integer)](#initial-integer)
  - [Functions](#functions)
    - [`set_gflag(flag_num)`](#set_gflagflag_num)
    - [`reset_ugflag(flag_num)`](#reset_ugflagflag_num)
    - [`is_ugflag(flag_num)`](#is_ugflagflag_num)
  - [FIFO Interface](#fifo-interface)
  - [RPC Commands](#rpc-commands)
    - [gflags.set](#gflagsset)
    - [gflags.reset](#gflagsreset)
    - [gflags.is_set](#gflagsis_set)
    - [gflags.flush](#gflagsflush)
    - [gflags.dump](#gflagsdump)
    - [global.reload](#globalreload)

## Admin Guide

### Overview

The module implements global flags. The difference between the global flags and flags that can be used in the configuration file or AVPs is that they the scope of the global flags is not limited to the SIP message or transaction being processed. Global flags are always available, their contents is not forgotten when a SIP transaction gets destroyed in Kamailio.

Global flags can be accessed from the configuration script, for example:

```
if (is_ugflag("1")) {
    t_relay_to_udp("10.0.0.1", "5060");
} else {
    t_relay_to_udp("10.0.0.2", "5060");
};
```

The value of the global flags can be manipulated by external tools such as the web interface of Kamailio or cmd line administration tools. One particular application of global flags could be runtime configuration changes without the need to restart Kamailio.

### Parameters

#### `initial` (integer)

The initial value of global flags. Each bit in the integer represents one flag.

Default value is 0.

### Functions

#### `set_gflag(flag_num)`

Set the flag identified by flag_num to 1. The range of flag_num is 0 to 31.

**Example: `set_ugflag` usage**

```
...
set_ugflag("2");
...
```

#### `reset_ugflag(flag_num)`

Set the flag identified by flag_num to 0. The range of flag_num is 0 to 31.

**Example: `reset_ugflag` usage**

```
...
reset_ugflag("2");
...
```

#### `is_ugflag(flag_num)`

Returns 1 when flag identified by flag_num is set, 0 otherwise. The range of flag_num parameter is 0 to 31.

### FIFO Interface

The state of the global flags can be read and modified over the FIFO interface of Kamailio. This module implements the following FIFO interface functions:

- *set_gflag* - Set the value of a flag to 1. The function accepts one parameter which is the number of the flag to be set.
- *reset_gflag* - Reset the value of a flag to 0. The function accepts one parameter which is the number of the flag to be reset.
- *is_gflag* - Return the status of a flag. The FIFO function would return TRUE if the flag is set and FALSE if it is not set. The only parameter of this function is the number of the flag.

### RPC Commands

The state of the global flags can be read and modified over the RPC interface. This module implements the following RPC interface commands:

#### gflags.set

*gflags.set* - Set the value of a flag to 1. The function accepts one parameter which is the number of the flag to be set.

#### gflags.reset

*gflags.reset* - Reset the value of a flag to 0. The function accepts one parameter which is the number of the flag to be reset.

#### gflags.is_set

*gflags.is_set* - Return the status of a flag. The FIFO function would return TRUE if the flag is set and FALSE if it is not set. The only parameter of this function is the number of the flag.

#### gflags.flush

*gflags.flush* - Flush the state of global flags into database.

#### gflags.dump

*gflags.dump* - Return the status of all flags. The value is TRUE if the flag is set and FALSE if the flag is not set. The function has no parameters.

#### global.reload

*global.reload* - Reload values from global_attrs DB table. This function does not have any parameters. There is no return value on success.
