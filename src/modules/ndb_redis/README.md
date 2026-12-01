# NDB_REDIS Module

**Authors**

- Daniel-Constantin Mierla, <miconda@gmail.com>
- Vicente Hernando, <vhernando@systemonenoc.com>
- Morten Isaksen, <misak@uni-tel.dk>
- Carsten Bock, <carsten@ng-voice.com>
- Joel Centelles Martin, <joel_centellesmartin@baxter.com>

**Editors**

- Daniel-Constantin Mierla, <miconda@gmail.com>

Copyright © 2011 asipto.com

Copyright © 2012 www.systemonenoc.com

Copyright © 2017 ng-voice GmbH

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`server` (str)](#server-str)
    - [`init_without_redis` (integer)](#init_without_redis-integer)
    - [`connect_timeout` (int)](#connect_timeout-int)
    - [`cmd_timeout` (int)](#cmd_timeout-int)
    - [`cluster` (integer)](#cluster-integer)
    - [`allowed_timeouts` (integer)](#allowed_timeouts-integer)
    - [`disable_time` (integer)](#disable_time-integer)
    - [`flush_on_reconnect` (integer)](#flush_on_reconnect-integer)
    - [`allow_dynamic_nodes` (integer)](#allow_dynamic_nodes-integer)
    - [`debug` (integer)](#debug-integer)
    - [`ca_path` (string)](#ca_path-string)
  - [Functions](#functions)
    - [`redis_cmd(srvname, command, ..., replyid)`](#redis_cmdsrvname-command--replyid)
    - [`redis_pipe_cmd(srvname, command, ..., replyid)`](#redis_pipe_cmdsrvname-command--replyid)
    - [`redis_execute(srvname)`](#redis_executesrvname)
    - [`redis_free(replyid)`](#redis_freereplyid)

## Admin Guide

### Overview

This module provides a connector to interact with REDIS NoSQL Database from configuration file. You can read more about REDIS at http://redis.io.

It can connect to many REDIS servers and store the results in different containers.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *none*.

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *hiredis* - available at <https://github.com/redis/hiredis>.

### Parameters

#### `server` (str)

Specify the details to connect to REDIS server. It takes a list of attribute=value separated by semicolon, the attributes can be:

- name - is a generic identifier to be used with module functions.
- unix - is the path to the unix domain socket to connect to REDIS server.
- addr - is the IP address to connect to REDIS server.
- port - is the port to connect to REDIS server.
- db - is the DB number to use (defaults to 0 if not specified).
- pass - is the server password.
- tls - is to enable TLS connectivity (value 1 to connect to server via tls; value 2 to connect to sentinel via tls; value 3 to connect to both via tls).
- connect_timeout - is to set connect timeout to REDIS server.
- command_timeout - is to set command timeout to REDIS server.

Thr unix and (addr, port) are mutually exclusive, if both appear in same server settings unix domain socket is configured.

You can set this parameter many times, in case you want to connect to many REDIS servers, just give different attributes and use the specific server name when querying the REDIS instance.

If tls is enabled, the module will validate the REDIS server certificate against the ca_path. There is currently no way to connect with a specified client certificate, the [corresponding configuration](https://redis.io/docs/management/security/encryption/#client-certificate-authentication) to check client certificates in the REDIS server must therefore be turned off.

*Default value is NULL.*

**Example: Set `server` parameter**

```
...
modparam("ndb_redis", "server", "name=srvN;addr=127.0.0.1;port=6379;db=1")
modparam("ndb_redis", "server", "name=srvX;addr=127.0.0.2;port=6379;db=4;"
    "pass=mypassword")
modparam("ndb_redis", "server", "name=srvY;addr=127.0.0.3;port=6379;db=5;"
    "pass=mypassword;tls=1")

# Unix domain socket
modparam("ndb_redis", "server", "name=srvY;unix=/tmp/redis.sock;db=3")

# sentinel (for a redis slave)
modparam("ndb_redis", "server", "name=srvZ;sentinel_group=group_name;"
    "sentinel_master=0;sentinel=1.2.3.4:26379;sentinel=1.2.3.5:26379")

# sentinel (for a redis master)
modparam("ndb_redis", "server", "name=srvZ;sentinel_group=group_name;"
    "sentinel_master=1;sentinel=1.2.3.4:26379;sentinel=1.2.3.5:26379")
...
```

#### `init_without_redis` (integer)

If set to 1, the module will correctly initialize even if redis is not available at start up.

*Default value is “0”.*

**Example: Set `init_without_redis` parameter**

```
...
modparam("ndb_redis", "init_without_redis", 1)
...
```

#### `connect_timeout` (int)

The timeout when connecting to the redis server

*Default value is 1000 ms.*

**Example: Set `connect_timeout` parameter**

```
...
modparam("ndb_redis", "connect_timeout", 500)
...
```

#### `cmd_timeout` (int)

The timeout for each query to the redis server. If the redis server does not reply within the timeout value, the command will fail and kamailio will continue executing the cfg file.

*Default value is 1000 ms.*

**Example: Set `cmd_timeout` parameter**

```
...
modparam("ndb_redis", "cmd_timeout", 500)
...
```

#### `cluster` (integer)

If set to 1, the module will connect to servers indicated in the "MOVED" reply.

The module needs to know all existing REDIS-Nodes at startup. The nodes are searched by the name "ip:port", e.g. if REDIS replies with "MOVED 127.0.0.1:4711", ndb_redis needs to know the databases "127.0.0.1:4711".

*Default value is “0” (disabled).*

**Example: Set `cluster` parameter**

```
...
modparam("ndb_redis", "server", "name=127.0.0.1:26001;addr=127.0.0.1;port=26001")
modparam("ndb_redis", "server", "name=127.0.0.1:26004;addr=127.0.0.1;port=26004")
modparam("ndb_redis", "server", "name=127.0.0.1:26008;addr=127.0.0.1;port=26008")
...
modparam("ndb_redis", "cluster", 1)
...
```

#### `allowed_timeouts` (integer)

If this is set to a non-negative value, it sets the number of consecutive REDIS commands that can fail before temporarily disabling the REDIS server. This is similar to rtpengine_disable_tout parameter from the rtpengine module.

When communicating with a REDIS server, if redis_cmd or redis_execute will fail for more than “allowed_timeouts” consecutive times, the server will be temporary disabled for a number of seconds configured by the “disable_time” parameter.

Disabling a server means that further redis_cmd and redis_execute commands will not do anything and return a negative value “-2”. Messages are also logged when disabling and re-enabling a server.

The number of consecutive fails are counted by each Kamailio process, so when disabling a server this is done just for that process, not globally.

*Default value is “-1” (disabled).*

**Example: Set `allowed_timeouts` parameter**

```
...
modparam("ndb_redis", "allowed_timeouts", 3)
...
```

#### `disable_time` (integer)

If allowed_timeouts is set to a non negative value this determines the number of seconds the REDIS server will be disabled

*Default value is “0”.*

**Example: Set `disable_time` parameter**

```
...
modparam("ndb_redis", "allowed_timeouts", 0)
modparam("ndb_redis", "disable_time", 30)
...
```

#### `flush_on_reconnect` (integer)

If this is set to a non zero value, a "FLUSHALL" command is issued after reconnecting to a REDIS server, to clear the entire database.

When a command to a REDIS server fails, a reconnection to that server is made, so with this parameter each failed command will result in a flush of the database.

This is useful in scenarios when a REDIS server does not respond to commands, but the commands might have been issued, and the responses lost. If this leaves the data in the db in an uncertain state, a flush might fix any issues that may occur.

*Default value is “0” (disabled).*

**Example: Set `flush_on_reconnect` parameter**

```
...
modparam("ndb_redis", "flush_on_reconnect", 1)
...
```

#### `allow_dynamic_nodes` (integer)

If set to 1, the module will connect to servers indicated in the "MOVED" reply, even if they are not specified at startup.

When “cluster” is enabled the module supports redirections ("MOVED") replies. Set “allow_dynamic_nodes” to 1 to avoid listing all the nodes at startup. You can only list one node, e.g. by using a DNS name for the cluster instead of an IP address. The module will add dynamically the new nodes as the MOVED replies are received. Only works if “cluster” is set to 1.

*Default value is “0” (disabled).*

**Example: Set `allow_dynamic_nodes` parameter**

```
...
modparam("ndb_redis", "server", "name=redis_cluster;addr=127.0.0.1;port=26008")
...
modparam("ndb_redis", "cluster", 1)
modparam("ndb_redis", "allow_dynamic_nodes", 1)
...
```

#### `debug` (integer)

Set the verbosity level for some of the log messages. It has to be a log level value.

*Default value is “3” (L_DBG).*

**Example: Set `debug` parameter**

```
...
modparam("ndb_redis", "debug", 1)
...
```

#### `ca_path` (string)

Sets the path where Certificates Authorities certs for the REDIS server certificate are stored.

Default value: "" (empty).

**Example: Setting CA path**

```
...
modparam("db_redis", "ca_path", "/etc/ssl/certs")
...
```

### Functions

#### `redis_cmd(srvname, command, ..., replyid)`

Send a command to REDIS server identified by srvname. The reply will be stored in a local container identified by replyid. All the parameters can be strings with pseudo-variables that are evaluated at runtime.

Minimum required arguments are srvname, command and replyid. Command argument can be separated into several ones using %s token. (See examples) Total number of arguments cannot exceed six.

The reply can be accessed via pseudo-variable \$redis(key). The key can be: type - type of the reply (as in hiredis.h); value - the value returned by REDIS server; info - in case of error from REDIS, it will contain an info message.

If reply type is an array (as in hiredis.h), there are other keys available:

- size - returns number of elements in the array.
- type\[n\] - returns the type of the nth element in the array. type - returns array type.
- value\[n\] - returns value of the nth element. value - returns null for an array. You need to get each element by index.

In case one of the members of the array is also an array (for example calling SMEMBERS in a MULTI/EXEC transaction), the members of the array can be accessed by adding any of the above keys, after a value\[n\] key. The first value\[n\] references the element in the first array, while the next key references an element of the referenced array.

The result type can be compared with \$redisd(key) variable to test its value. The key can be: rpl_str, rpl_arr, rpl_int, rpl_err, rpl_sts, rpl_nil.

**Example: `redis_cmd` usage**

```
...
if(redis_cmd("srvN", "INCR cnt", "r")) {
    # success - the incremented value is in $redis(r=>value)
    xlog("===== $redis(r=>type) * $redis(r=>value)\n");
}

# set a value
redis_cmd("srvN", "SET foo bar", "r");

redis_cmd("srvN", "SET ruri $ru", "r");

# get a value
redis_cmd("srvN", "GET foo", "r");

# same command separated into two arguments:
redis_cmd("srvN", "GET %s", "foo", "r");

# if we have a key with spaces within it:
redis_cmd("srvN", "GET %s", "foo bar", "r");

# several values substitution:
redis_cmd("srvN", "HMGET %s %s %s", "key1", "field1", "field2", "r");


# array example
if(redis_cmd("srvN", "HMGET foo_key field1 field3", "r")) {
    xlog("array size: $redis(r=>size)\n");
    xlog("first values: $redis(r=>value[0]) , $redis(r=>value[1])\n");
}


# array as element of an array example
redis_cmd("srvN", "MULTI", "r1");
redis_cmd("srvN", "SMEMBERS foo", "r2");
if (redis_cmd("srvN", "EXEC", "r")) {
    xlog("array size: $redis(r=>value[0]=>size)\n");
    xlog("first member of the set:$redis(r=>value[0]=>value[0])\n");
    xlog("type of the second member of the set:$redis(r=>value[0]=>type[1])\n");
}
...
```

#### `redis_pipe_cmd(srvname, command, ..., replyid)`

Add a command to be sent to REDIS server identified by srvname. All the commands will be stored in a buffer until a call to redis_execute is made. When calling redis_execute the stored commands are sent using the pipelining functionality of redis. The replies will be stored in local containers identified by the replyid of each added command. All the parameters can be strings with pseudo-variables that are evaluated at runtime.

This command is similar in syntax with redis_cmd, the only difference is that it does not send the command but instead appends it to a buffer.

See examples from redis_execute.

Note: Pipelining feature is incompatible with the clustering feature. If cluster parameter is set to 1, this function will log an error and do nothing.

#### `redis_execute(srvname)`

Sends commands to REDIS server identified by srvname. Commands are added with redis_pipe_cmd function, and will be stored for an existing REDIS server. When this function is called all the commands will be sent in a single message to the REDIS server.

When using redis_cmd together with redis_pipe_cmd it is recommended that a call to redis_execute is made before calling redis_cmd in case there are pipelined commands, otherwise when calling redis_cmd, if pipelined messages exist, a call to redis_execute is made automatically and a warning message is logged.

Note: Pipelining feature is incompatible with the clustering feature. If cluster parameter is set to 1, this function will log an error and do nothing.

**Example: `redis_execute` usage**

```
...
After several redis command calls:
    redis_pipe_cmd("srvA", "SET foo bar", "r1");

    redis_pipe_cmd("srvB", "SET ruri $ru", "r2");

    redis_pipe_cmd("srvB", "GET foo", "r3");

Send the data and retrieve the results:
    redis_execute("srvA"); //send command to srvA and wait for reply. Store the reply in r1

    redis_execute("srvB"); //send command to srvA and wait for reply. Store the replies in r2 (for SET ruri $ru) and r3 (for GET foo)

Using both redis_cmd and redis_pipe_cmd:
    redis_pipe_cmd("srvA", "SET foo bar", "r1");

    redis_pipe_cmd("srvA", "SET ruri $ru", "r2");

    redis_execute("srvA"); //send commands to srvA and wait for reply. Store replies in r1 and r2

    redis_cmd("srvA", "GET foo", "r3"); //send command, wait for reply and store it in r3


    redis_pipe_cmd("srvA", "SET foo bar", "r1");

    redis_pipe_cmd("srvA", "SET ruri $ru", "r2");

    redis_cmd("srvA", "GET foo", "r3"); //first call redis execute (replies are stored in r1 and r2), log warning and execute redis_cmd

    redis_execute("srvA"); //this does nothing as there are no more pipelined commands. The call is not necessary
...
```

#### `redis_free(replyid)`

Frees data in a previous reply from memory. After this function call, accessing to a freed replyid returns null value.

It is not necessary to free a reply to use it again in a new redis_cmd function. When ndb_redis module closes, all pending replies are freed automatically.

**Example: `redis_free` usage**

```
...
After a redis command call:
    redis_cmd("srvN", "INCR cnt", "r");

free reply data:
    redis_free("r");
...
```
