# cfg_rpc Module

**Authors**

- Miklos Tirpak, <miklos@iptel.org>

Copyright © 2007 iptelorg GmbH

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [SIP Router Modules](#sip-router-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Functions](#functions)
    - [`cfg_rpc_seti(gname, vname, ival)`](#cfg_rpc_setigname-vname-ival)
    - [`cfg_rpc_sets(gname, vname, sval)`](#cfg_rpc_setsgname-vname-sval)
  - [RPC Commands](#rpc-commands)
    - [cfg.list](#cfglist)
    - [cfg.get](#cfgget)
    - [cfg.seti](#cfgseti)
    - [cfg.set_now_int](#cfgset_now_int)
    - [cfg.sets](#cfgsets)
    - [cfg.reset](#cfgreset)
    - [cfg.set_now_string](#cfgset_now_string)
    - [cfg.set](#cfgset)
    - [cfg.del](#cfgdel)
    - [cfg.set_delayed_int](#cfgset_delayed_int)
    - [cfg.set_delayed_string](#cfgset_delayed_string)
    - [cfg.set_delayed](#cfgset_delayed)
    - [cfg.del_delayed](#cfgdel_delayed)
    - [cfg.commit](#cfgcommit)
    - [cfg.rollback](#cfgrollback)
    - [cfg.help](#cfghelp)
    - [cfg.diff](#cfgdiff)
    - [cfg.add_group_inst](#cfgadd_group_inst)
    - [cfg.del_group_inst](#cfgdel_group_inst)

## Admin Guide

### Overview

The module implements RPC commands to set and get configuration variables on-the-fly, that are declared by Kamailio core and by the modules.

For example, it can be used to fine-tune values for global parameters such as debug, tcp/sctp/dns attributes, without the need of restart.

RPC connector modules, such as “ctl” or “xmlrpc”, although not a dependency, should be loaded in order to execute the RPC commands exported by this module. When the ctl module is loaded, the tool 'kamcmd' can be used to execute the RPC commands implemented in this module.

### Dependencies

#### SIP Router Modules

The following modules must be loaded before this module:

- *No dependencies on other SIP Router modules*.

#### External Libraries or Applications

The following libraries or applications must be installed before running SIP Router with this module loaded:

- *None*.

### Functions

#### `cfg_rpc_seti(gname, vname, ival)`

Set the int value for a cfg framework variable identified by group and its name. The parameters can contain config variables.

The function can be used in ANY_ROUTE.

**Example: `cfg_rpc_seti` usage**

```
...
cfg_rpc_seti("core", "corelog", "1");
...
```

#### `cfg_rpc_sets(gname, vname, sval)`

Set the str value for a cfg framework variable identified by group and its name. The parameters can contain config variables.

The function can be used in ANY_ROUTE.

**Example: `cfg_rpc_sets` usage**

```
...
cfg_rpc_sets("tm", "auto_inv_100_reason", "Trying");
...
```

### RPC Commands

The module implements the RPC commands documented in the next sections.

#### cfg.list

*cfg.list* - List the configuration variables. The function has one optional parameter: group name.

**Example: Use `cfg.get` RPC command**

```
...
# kamcmd cfg.list
...
```

#### cfg.get

*cfg.get* - Get the value of a configuration variable. The function accepts two parameters: group name, variable name, but if all the elements belonging to a certain group is wanted to be retrieved then only the group name would suffice as the function parameter. The group name can optionally contain the group instance id, for example foo\[5\].

**Example: Use `cfg.get` RPC command**

```
...
# kamcmd cfg.get core debug
# kamcmd cfg.get tm
...
```

#### cfg.seti

*cfg.seti* - Set the value of a configuration variable and commit the change immediately. The function accepts three parameters: group name, variable name, integer value. The group name can optionally contain the group instance id, for example foo\[5\].

**Example: Use `cfg.seti` RPC command**

```
...
# kamctl rpc cfg.seti core debug 1
...
```

#### cfg.set_now_int

*cfg.set_now_int* - This is an alias to the command *cfg.seti*.

#### cfg.sets

*cfg.sets* - Set the value of a configuration variable and commit the change immediately. The function accepts three parameters: group name, variable name, string value. The group name can optionally contain the group instance id, for example foo\[5\].

**Example: Use `cfg.sets` RPC command**

```
...
# kamctl rpc cfg.sets voicemail srv_ip "1.2.3.4"
...
```

#### cfg.reset

*cfg.reset* - Reset the variable values of a configuration group. The function accepts only one parameter: group name.

**Example: Use `cfg.reset` RPC command**

```
...
# kamcmd cfg.reset core
...
```

#### cfg.set_now_string

*cfg.set_now_string* - This is an alias to the command *cfg.sets*.

#### cfg.set

*cfg.set* - Set the value of a configuration variable and commit the change immediately. This is a wrapper command for cfg.set_now_int and cfg.set_now_string depending on the type of the value provided. The function accepts three parameters: group name, variable name, int/string value. The group name can optionally contain the group instance id, for example foo\[5\].

#### cfg.del

*cfg.del* - Delete the value of a configuration variable from a group instance and commit the change immediately. The value is reset to the default value and it follows the changes of that. The function accepts two parameters: group name, variable name. The group name must contain the group instance id, for example foo\[5\].

#### cfg.set_delayed_int

*cfg.set_delayed_int* - Prepare the change of a configuration variable, but does not commit the new value yet. The function accepts three parameters: group name, variable name, integer value. The group name can optionally contain the group instance id, for example foo\[5\].

#### cfg.set_delayed_string

*cfg.set_delayed_string* - Prepare the change of a configuration variable, but does not commit the new value yet. The function accepts three parameters: group name, variable name, string value. The group name can optionally contain the group instance id, for example foo\[5\].

#### cfg.set_delayed

*cfg.set_delayed* - Prepare the change of a configuration variable, but does not commit the new value yet. This is a wrapper command for cfg.set_delayed_int and cfg.set_delayed_string depending on the type of the value provided. The function accepts three parameters: group name, variable name, int/string value. The group name can optionally contain the group instance id, for example foo\[5\].

#### cfg.del_delayed

*cfg.del_delayed* - Prepare the deletion of the value of a configuration variable from a group instance, but does not commit the change yet. The value is reset to the default value and it follows the changes of that. The function accepts two parameters: group name, variable name. The group name must contain the group instance id, for example foo\[5\].

#### cfg.commit

*cfg.commit* - Commit the previously prepared configuration changes. The function does not have any parameters.

#### cfg.rollback

*cfg.rollback* - Drop the prepared configuration changes. The function does not have any parameters.

#### cfg.help

*cfg.help* - Print the description of a configuration variable. The function accepts two parameters: group name, variable name.

#### cfg.diff

*cfg.diff* - List the pending configuration changes that have not been committed yet. The function does not have any parameters.

#### cfg.add_group_inst

*cfg.add_group_inst* - Add a new instance to an existing configuration group. The function accepts one parameter: group name\[instance id\], for example foo\[5\].

#### cfg.del_group_inst

*cfg.del_group_inst* - Delete an instance of an existing configuration group. The function accepts one parameter: group name\[instance id\], for example foo\[5\].
