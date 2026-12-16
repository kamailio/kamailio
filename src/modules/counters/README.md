# Counters Module

**Authors**

- Andrei Pelinescu-Onciul, iptelorg GmbH, <andrei@iptel.org>

Copyright © 2010 iptelorg GmbH

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Parameters](#parameters)
    - [`script_counter`](#script_counter)
    - [`script_cnt_grp_name`](#script_cnt_grp_name)
  - [Functions](#functions)
    - [`cnt_inc([group.]name)`](#cnt_incgroupname)
    - [`cnt_add([group.]name, number)`](#cnt_addgroupname-number)
    - [`cnt_reset([group.]name)`](#cnt_resetgroupname)
  - [RPC Commands](#rpc-commands)
    - [`cnt.get`](#cntget)
    - [`cnt.reset`](#cntreset)
    - [`cnt.list_groups`](#cntlist_groups)
    - [`cnt.grps_list`](#cntgrps_list)
    - [`cnt.list_vars`](#cntlist_vars)
    - [`cnt.var_list`](#cntvar_list)
    - [`cnt.get_vars`](#cntget_vars)
    - [`cnt.grp_get_all`](#cntgrp_get_all)
    - [`cnt.help`](#cnthelp)

## Admin Guide

### Overview

This module exports counters/statistics manipulating script functions and RPCs.

### Parameters

#### `script_counter`

Define a new counter that can be used from the script. The declaration might include a group in front of the counter name, separated with '.'. It might also include a counter description string (help message), separated from the name with a ' ' or ':'. If the group is missing, the group defined in the `script_cnt_grp_name` module parameter will be used (the default is "script"). If the description is missing, the default is "custom script counter". The format of the declaration is: \[group.\]name\[( \|:)description\].

**Example: Create a new `script_counter`**

```
modparam("counters", "script_counter", "foo")  # script.foo
modparam("counters", "script_counter", "test.bar")  # test.bar
modparam("counters", "script_counter", "baz example counter")  # script.baz
modparam("counters", "script_counter", "test.x:another example") # test.x
```

#### `script_cnt_grp_name`

Group name that will be used for the counters defined via the `script_counter` module parameter which do not have a specified group.

Default: "script".

**Example: Set `script_cnt_grp_name` in the config file**

```
modparam("counters", "script_cnt_grp_name", "my_counters")
```

### Functions

#### `cnt_inc([group.]name)`

Increments the counter *group.name*. The counter must be defined using the `script_counter` module parameter. If the group name is missing, the group specified by the `script_cnt_grp_name` modparam will be used.

**Example: `cnt_inc` usage**

```
...
modparam("counters", "script_counter", "reqs")
modparam("counters", "script_counter", "out.reqs  forwarded requests")
...
route {
    cnt_inc("reqs");
    if (forward(uri:host, uri:port))
        cnt_inc("out.reqs");
...
}
```

#### `cnt_add([group.]name, number)`

Adds *number* the counter *group.name*. The counter must be defined using the `script_counter` module parameter. If the group name is missing, the group specified by the `script_cnt_grp_name` modparam will be used.

**Example: `cnt_add` usage**

```
...
modparam("counters", "script_counter", "reqs10  reqs times 10")
...
route {
    cnt_add("reqs10", 10);
...
}
```

#### `cnt_reset([group.]name)`

Resets the counter *group.name*. The counter must be defined using the `script_counter` module parameter. If the group name is missing, the group specified by the `script_cnt_grp_name` modparam will be used.

**Example: `cnt_reset` usage**

```
...
modparam("counters", "script_counter", "reqs")
...
route {
    if (...)
        cnt_reset("reqs");
...
}
```

### RPC Commands

#### `cnt.get`

Get the value of the counter identified by group.counter_name.

Prototype: cnt.get group counter_name

**Example: `cnt.get grp counter_name` usage**

```
 $ kamcmd cnt.get script foo
```

#### `cnt.reset`

Resets the counter identified by group.counter_name.

Prototype: cnt.reset group counter_name

**Example: `cnt.reset grp name` usage**

```
 $ kamcmd cnt.reset script foo
```

#### `cnt.list_groups`

Lists all the declared counter groups.

Prototype: cnt.list_groups

**Example: `cnt.list_groups` usage**

```
 $ kamcmd cnt.list_groups
```

#### `cnt.grps_list`

Alias to cnt.list_groups.

#### `cnt.list_vars`

Lists all the names of all the counters belonging to the specified group.

Prototype: cnt.list_vars group

**Example: `cnt.list_vars group` usage**

```
 $ kamcmd cnt.list_vars tmx
```

#### `cnt.var_list`

Alias to cnt.list_vars.

#### `cnt.get_vars`

Lists all the counter names and their values in the specified group.

Prototype: cnt.get_vars group

**Example: `cnt.get_vars group` usage**

```
 $ kamcmd cnt.get_vars script
```

#### `cnt.grp_get_all`

Alias to cnt.get_vars.

#### `cnt.help`

Displays the counter description.

Prototype: cnt.help group counter_name

**Example: `cnt.help grp name` usage**

```
 $ kamcmd cnt.help script foo
```
