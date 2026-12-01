# app_jsquick Module

**Authors**

- Daniel-Constantin Mierla, asipto.com
- Victor Adascalitei, Parisera SRL

**Editors**

- Daniel-Constantin Mierla, <miconda@gmail.com>
- Victor Adascalitei, <victor@parisera.ro>

Copyright © 2017 Daniel-Constantin Mierla (asipto.com)

Copyright © 2026 Victor Adascalitei (Parisera SRL)

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`load` (str)](#load-str)
    - [`loaddir` (str)](#loaddir-str)
    - [`mode` (int)](#mode-int)
  - [Functions](#functions)
    - [`jsquick_dofile(path)`](#jsquick_dofilepath)
    - [`jsquick_dostring(script)`](#jsquick_dostringscript)
    - [`jsquick_run(function, params)`](#jsquick_runfunction-params)
    - [`jsquick_runstring(script)`](#jsquick_runstringscript)
  - [RPC Commands](#rpc-commands)
    - [`app_jsquick.reload`](#app_jsquickreload)
    - [`app_jsquick.api_list`](#app_jsquickapi_list)
  - [Example of usage](#example-of-usage)

## Admin Guide

### Overview

This module allows executing JavaScript scripts from the Kamailio configuration file. It exports all KEMI functions to JavaScript in order to access the currently processed SIP message. These functions are named within the JavaScript object 'KSR'.

The module is based on the QuickJS-ng JavaScript engine (https://quickjs-ng.github.io/quickjs/), a small and fast embeddable JavaScript engine supporting ES2023. The engine is embedded in the module (QuickJS-ng v0.18.0 amalgamation), no external library is needed. The exported API from Kamailio to JavaScript is documented in the wiki.

The module is derived from the app_jsdt module (based on the Duktape ES5.1 engine) and offers the same KSR API, with the same functions, parameters and RPC commands, prefixed by 'jsquick' instead of 'jsdt'. The KEMI config engine name is 'jsquick'. Scripts written for app_jsdt are expected to run unchanged, while newer JavaScript syntax (let/const, arrow functions, classes, template literals, destructuring, Promise, async/await, ...) can be used as well. The two modules can be loaded at the same time.

The module has two JavaScript contexts:

- *first* is used for functions jsquick_dofile() and jsquick_dostring().
- *second* is used for function jsquick_run() and parameter 'load' and 'loaddir'. Therefore jsquick_run() cannot execute functions from scripts loaded via jsquick_dofile() in config. This is kind of caching mode, avoiding reading file every time, but you must be sure you do not have something that is executed by default and requires access to SIP message. This environment is also used by KEMI framework for the config SIP routing functions.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *none*.

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *libm* and *libpthread* - part of standard system libraries, needed by the embedded QuickJS-ng engine.
- *libqjs (QuickJS-ng)* - optional, only when the module is built with the CMake option JSQUICK_SYSTEM_QUICKJS=ON to link against the system library instead of the embedded engine.

### Parameters

#### `load` (str)

Set the path to the JavaScript file to be loaded at startup. Then you can use jsquick_run(function, params) to execute a function from the script at runtime. If you use it for KEMI configuration, then it has to include the required functions.

*Default value is “null”.*

**Example: Set `load` parameter**

```
...
modparam("app_jsquick", "load", "/usr/local/etc/kamailio/js/myscript.js")
...
```

#### `loaddir` (str)

Set the path to the folder containing JavaScript files to be loaded at startup. All .js files in the folder will be loaded and combined into a single javascript script. Then you can use jsquick_run(function, params) to execute a function from the script at runtime. If you use it for KEMI configuration, then it has to include the required functions.

*Default value is “null”.*

**Example: Set `loaddir` parameter**

```
...
modparam("app_jsquick", "loaddir", "/usr/local/etc/kamailio/js")
...
```

#### `mode` (int)

Control if the API to load JavaScript modules (nodejs CommonJS interface) is initialized or not. If set to 1, the global function require(id) is available in the scripts loaded with 'load' or 'loaddir'. The module id is resolved relative to the file calling require() (or relative to the 'load' file, respectively 'loaddir' directory, for the top level script); the extension '.js' is added if missing. Inside the required file, the variables module, exports, require, \_\_filename and \_\_dirname are available. The modules are cached and reloaded with the app_jsquick.reload RPC command.

ES modules can be loaded with dynamic import(), for example import("./lib/util.js").then(m =\> ...), using the same path resolution (the module name is relative to the importing file). The loaded scripts are not ES modules themselves, so static import statements cannot be used at their top level. This works regardless of the 'mode' value.

*Default value is “1” (initialize).*

**Example: Set `mode` parameter**

```
...
modparam("app_jsquick", "mode", 0)
...
```

### Functions

#### `jsquick_dofile(path)`

Execute the JavaScript script stored in 'path'. The parameter can be a string with pseudo-variables evaluated at runtime.

**Example: `jsquick_dofile` usage**

```
...
jsquick_dofile("/usr/local/etc/kamailio/js/myscript.js");
...
```

#### `jsquick_dostring(script)`

Execute the JavaScript script stored in parameter. The parameter can be a string with pseudo-variables.

**Example: `jsquick_dostring` usage**

```
...
if(!jsquick_dostring('KSR.dbg("test message\n")'))
{
    xdbg("SCRIPT: failed to execute js script!\n");
}
...
```

#### `jsquick_run(function, params)`

Execute the JS function 'func' giving params as parameters. There can be up to 3 string parameters. The function must exist in the script loaded at startup via parameter 'load'. Parameters can be strings with pseudo-variables that are evaluated at runtime.

**Example: `jsquick_run` usage**

```
...
if(!jsquick_run("js_append_fu_to_reply"))
{
    xdbg("SCRIPT: failed to execute js function!\n");
}
...
jsquick_run("js_funcx", "$rU", "2");
...
```

#### `jsquick_runstring(script)`

Execute the JS script stored in parameter. The parameter can be a string with pseudo-variables. The script is executed in JS context specific to loaded JS files at startup.

**Example: `jsquick_runstring` usage**

```
...
if(!jsquick_runstring('KSR.dbg("Hello World from $fU\n")'))
{
    xdbg("failed to execute js script!\n");
}
...
```

### RPC Commands

#### `app_jsquick.reload`

Marks the need to reload the js script. The actual reload is done by every working process when the next call to jsquick_run() function or KEMI config is executed.

Each reload evaluates the script in a new JavaScript context, so the global state of the previous script (including the cache of modules loaded with require()) is discarded. If loading the new script fails, the process keeps running the previous one.

Name: *app_jsquick.reload*

Parameters: *none*

Example:

```
...
kamctl rpc app_jsquick.reload
...
```

#### `app_jsquick.api_list`

List the functions available via Kemi framework.

Name: *app_jsquick.api_list*

Parameters: *none*

Example:

```
...
kamctl rpc app_jsquick.api_list
...
```

### Example of usage

Create your JS script and store it on the file system, say: '/usr/local/etc/kamailio/js/myscript.js'.

```
...
function sr_append_fu_to_reply()
{
    KSR.hdr.append_to_reply("P-From: " + KSR.pv.get("$fu") + "\r\n");
}
...
```

Load the script via parameter 'load' and execute function via jsquick_run(...).

```
...
modparam("app_jsquick", "load", "/usr/local/etc/kamailio/js/myscript.js")
...
request_route {
    ...
    if(!jsquick_run("sr_append_fu_to_reply"))
    {
        xdbg("SCRIPT: failed to execute js function!\n");
    }
    ...
}
...
```
