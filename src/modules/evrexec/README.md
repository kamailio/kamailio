# EvRExec Module

**Authors**

- Daniel-Constantin Mierla, asipto.com, <miconda@gmail.com>, <http://www.asipto.com>

**Editors**

- Daniel-Constantin Mierla, <miconda@gmail.com>

Copyright © 2017 http://www.asipto.com

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`exec` (str)](#exec-str)
  - [RPC Commands](#rpc-commands)
    - [evrexec.run](#evrexecrun)

## Admin Guide

### Overview

The module executes event route blocks or KEMI functions on dedicated processes at startup, upon an RPC command or data received on a custom UDP socket.

For startup event route, the execution can be delayed for a specified interval of time. The actions in the event route should be a loop or other tasks that run forever.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *No dependencies on other Kamailio modules*.

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *None*.

### Parameters

#### `exec` (str)

The definition of an exec task. The value of the parameter must have the following format:

- "name=\_string\_;wait=\_number\_;workers=\_number\_;sockaddr=\_udp_socket\_;watch=\_file_path\_"

The parameter can be set multiple times to get more exec tasks in same configuration file.

- *name* - name of the event route to be executed. When used with a KEMI embedded language, this has to be the name of a function from the KEMI script. The function must have a string parameter. It receives the worker index for a startup task, the local socket for a UDP task, or the watched file path for a file watch task.
- *workers* - if set to 0 or 1 the task is executed in a dedicated process. Any number \> 1 will create more dedicated processes, each of them executing the startup task. For UDP data execution (when 'sockaddr' is set) and file watch execution (when 'watch' is set), only 1 worker process is created.
- *wait* - timer interval in micro-seconds to wait inside the dedicated process before executing the task. When *watch* is set, it specifies the interval between checks and must be greater than 0.
- *watch* - path of a file to monitor. Its initial metadata is recorded at startup and the event route is executed when the file changes. It cannot be used together with *sockaddr*.
- *sockaddr* - full UDP socket address in format 'udp:ip:port' (example: 'udp:127.0.0.1:54321'). Received data is made available in the event route via \$evr(data).

*Default value is NULL.*

**Example: Set `exec` parameter**

```
...
modparam("evrexec", "exec", "name=evrexec:timer;wait=1000;workers=1;")
modparam("evrexec", "exec", "name=evrexec:udp;sockaddr=udp:127.0.0.1:4444;workers=1;")
modparam("evrexec", "exec", "name=evrexec:watch;watch=/tmp/evrexec.watch;wait=1000000;")
...
event_route[evrexec:timer] {
  $var(x) = 0;
  while(1) {
    xlog("$$var(x) is $var(x)\n");
    $var(x) = $var(x) + 1;
    sleep("600");
  }
}

event_route[evrexec:udp] {
  xinfo("udp socket data: [$evr(data)] from [$evr(srcip)]\n");
}

event_route[evrexec:watch] {
  xinfo("watched file changed\n");
}

...
```

### RPC Commands

#### evrexec.run

Run an event_route block or a KEMI function upon an RPC command.

Name: *evroute.run*

Parameters:

- evname

  \- the name of the event route block or the KEMI function.

- evdata

  \- (optional) - arbitrary data passed as a string, which is made available inside event route block as \$evr(data).

RPC Command Format:

```
...
event_route[evrexec:test] {
   xlog("rpc command data: $evr(data)\n");
}
...
kamctl rpc evroute.run evroute:test
kamctl rpc evroute.run evroute:test mydata
...
```
