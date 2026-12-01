# EVAPI Module

**Authors**

- Daniel-Constantin Mierla, <miconda@gmail.com>

**Editors**

- Daniel-Constantin Mierla, <miconda@gmail.com>

Copyright © 2014 asipto.com

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`workers` (int)](#workers-int)
    - [`bind_addr` (str)](#bind_addr-str)
    - [`netstring_format` (int)](#netstring_format-int)
    - [`event_callback` (str)](#event_callback-str)
    - [`max_clients` (int)](#max_clients-int)
    - [`wait_idle` (int)](#wait_idle-int)
    - [`wait_increase` (int)](#wait_increase-int)
    - [`send_task_timeout` (int)](#send_task_timeout-int)
    - [`send_data_timeout` (int)](#send_data_timeout-int)
    - [`context_mlimit` (int)](#context_mlimit-int)
  - [Functions](#functions)
    - [`evapi_relay(evdata)`](#evapi_relayevdata)
    - [`evapi_async_relay(evdata)`](#evapi_async_relayevdata)
    - [`evapi_multicast(evdata, etag)`](#evapi_multicastevdata-etag)
    - [`evapi_async_multicast(evdata, etag)`](#evapi_async_multicastevdata-etag)
    - [`evapi_unicast(evdata, etag)`](#evapi_unicastevdata-etag)
    - [`evapi_async_unicast(evdata, etag)`](#evapi_async_unicastevdata-etag)
    - [`evapi_close()`](#evapi_close)
    - [`evapi_set_tag(tname)`](#evapi_set_tagtname)
  - [Event routes](#event-routes)
    - [`evapi:connection-new`](#evapiconnection-new)
    - [`evapi:connection-closed`](#evapiconnection-closed)
    - [`evapi:message-received`](#evapimessage-received)
  - [Exported pseudo-variables](#exported-pseudo-variables)

## Admin Guide

### Overview

The EVAPI module can be used to create an event message flow from Kamailio to any application that can connect to a TCP socket. The remote application can also issue messages received by Kamailio.

There is no protocol definition, it is all up to the author of the routing script. Events can be generated for any event in Kamailio. For 3rd party transaction control, a transaction can be automatically suspended when sending the event, to be resumed at a later point, maybe triggered by an incoming message on the event socket.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *tm* - (optional) needed only by evapi_async_relay()

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *libevent* - <https://github.com/libevent/libevent>

### Parameters

#### `workers` (int)

Number of worker processes to be started to handle incoming messages from remote applications. If the value is 0, the handling of the incoming message is done by the evapi dispatcher process.

*Default value is 1.*

**Example: Set `workers` parameter**

```
...
modparam("evapi", "workers", 2)
...
```

#### `bind_addr` (str)

Local IP and port to listen on for incoming TCP connections.

*Default value is "127.0.0.1:8448".*

**Example: Set `bind_addr` parameter**

```
...
modparam("evapi", "bind_addr", "1.2.3.4:8228")
...
```

#### `netstring_format` (int)

Control if messages on the socket (to and from clients) are encapsulated in netstring format.

*Default value is 1 (netstring format).*

**Example: Set `netstring_format` parameter**

```
...
modparam("evapi", "netstring_format", 0)
...
```

#### `event_callback` (str)

The name of the function in the kemi configuration file (embedded scripting language such as Lua, Python, ...) to be executed instead of event_route\[...\] blocks.

The function receives a string parameter with the name of the event, the values are: 'evapi:connection-new', 'evapi:connection-closed', 'evapi:message-received'.

*Default value is 'empty' (no function is executed for events).*

**Example: Set `event_callback` parameter**

```
...
modparam("evapi", "event_callback", "ksr_evapi_event")
...
-- event callback function implemented in Lua
function ksr_evapi_event(evname)
    KSR.info("===== evapi module triggered event: " .. evname .. "\n");
    return 1;
end
...
```

#### `max_clients` (int)

Maximum number of clients that can connect to evapi socket.

*Default value is 8.*

**Example: Set `max_clients` parameter**

```
...
modparam("evapi", "max_clients", 4)
...
```

#### `wait_idle` (int)

How many micro-seconds to wait on idle, when no evapi messages are in the processing queue.

*Default value is 500 000 (0.5 seconds).*

**Example: Set `wait_idle` parameter**

```
...
modparam("evapi", "wait_idle", 100000)
...
```

#### `wait_increase` (int)

Increase wait_idle by itself till its value becomes initial value multiplied with wait_increase. The increase is done only consecutive cycles without any evapi message. When a new evapi message is received, wait_idle is reset to initial value. If wait_increase is set to 1, then wait_idle is used with its initial value always.

*Default value is 3.*

**Example: Set `wait_increase` parameter**

```
...
modparam("evapi", "wait_increase", 1)
...
```

#### `send_task_timeout` (int)

Set the timeout in microseconds to send the task internally to evapi workers. If set to 0, no timeout is set.

*Default value is 0.*

**Example: Set `send_task_timeout` parameter**

```
...
modparam("evapi", "send_task_timeout", 200000)
...
```

#### `send_data_timeout` (int)

Set the timeout in microseconds to send the data to evapi clients. If set to 0, no timeout is set.

*Default value is 0.*

**Example: Set `send_data_timeout` parameter**

```
...
modparam("evapi", "send_data_timeout", 400000)
...
```

#### `context_mlimit` (int)

How many messages are allowed to be in the internal queue used to propagate messages from config towards the dispatcher for evapi clients.

*Default value is 0 (limit check disabled).*

**Example: Set `context_mlimit` parameter**

```
...
modparam("evapi", "context_mlimit", 100)
...
```

### Functions

#### `evapi_relay(evdata)`

Relay the event data given as parameter to connected applications.

The format on the network is netstring with evdata payload if netstring_format parameter is set to 1 or bare evdata if netstring_format parameter is set to 0.

The function is passing the task to evapi dispatcher process, therefore the SIP worker process is not blocked executing the task. Also, it does not wait for any response, therefore the processing of the configuration usually continues very fast when executing evapi_relay(). Note that passing the task is done internally via an inter-process communication channel that is designed to be reliable and can block if the reading of the tasks is slow.

This function can be used from ANY_ROUTE.

**Example: `evapi_relay` usage**

```
...
evapi_relay("{ \"event\": \"test\",\n \"data\": { \"fU\": \"$fU\" }\n}");
...
```

The above example will send the following message over tcp:

**Example: TCP message**

```
...
47:{
 "event": "test",
 "data": { "fU": "test" }
},
...
```

#### `evapi_async_relay(evdata)`

Relay the event data given as parameter to connected applications. Before evaluating the parameter, the request processing is suspended using tm module (using the t_suspend()/t_continue() framework). The routing of the SIP request can be continued once event_route\[evapi:message-received\] is triggered. After evapi_async_relay() returns true, no relaying should happen in request_route(), it should be followed by exit;.

The format on the network is netstring with evdata payload if netstring_format parameter is set to 1 or bare evdata if netstring_format parameter is set to 0.

This function can be used from REQUEST_ROUTE.

**Example: `evapi_async_relay` usage**

```
...
evapi_async_relay("{ \"event\": \"suspend\",\n \"data\":"
        " { \"index\": \"$T(id_index)\", \"label\": \"$T(id_label)\" }\n}");
...
```

#### `evapi_multicast(evdata, etag)`

Relay the event data given as parameter to connections that match the tag provided by etag value. The etag can be a variable. For more see evapi_relay() and evapi_set_tag().

**Example: `evapi_multicast` usage**

```
...
evapi_multicast("{ \"event\": \"test\",\n \"data\": { \"fU\": \"$fU\" }\n}", "tagx");
...
```

#### `evapi_async_multicast(evdata, etag)`

Async relay the event data given as parameter to connections that match the tag provided by etag value. The etag can be a variable. For more see evapi_async_relay() and evapi_set_tag().

**Example: `evapi_async_multicast` usage**

```
...
evapi_async_multicast("{ \"event\": \"suspend\",\n \"data\":"
    " { \"index\": \"$T(id_index)\", \"label\": \"$T(id_label)\" }\n}", "tagx");
...
```

#### `evapi_unicast(evdata, etag)`

Relay the event data given as parameter to the first connection that match the tag provided by etag value. The etag can be a variable. For more see evapi_relay() and evapi_set_tag().

**Example: `evapi_unicast` usage**

```
...
evapi_unicast("{ \"event\": \"test\",\n \"data\": { \"fU\": \"$fU\" }\n}", "tagx");
...
```

#### `evapi_async_unicast(evdata, etag)`

Async relay the event data given as parameter to the first connection that match the tag provided by etag value. The etag can be a variable. For more see evapi_async_relay() and evapi_set_tag().

**Example: `evapi_async_unicast` usage**

```
...
evapi_async_unicast("{ \"event\": \"suspend\",\n \"data\":"
    " { \"index\": \"$T(id_index)\", \"label\": \"$T(id_label)\" }\n}", "tagx");
...
```

#### `evapi_close()`

Close evapi current client connection.

This function can be used from ANY_ROUTE.

**Example: `evapi_close` usage**

```
...
event_route[evapi:connection-new] {
  if($evapi(srcaddr)!="127.0.0.1") {
    evapi_close();
    exit;
  }
}
...
```

#### `evapi_set_tag(tname)`

Set tag name for current client connection. The parameters has to be a string up to 64 characters. It can also be a variable holding such string.

This function can be used from ANY_ROUTE.

**Example: `evapi_set_tag` usage**

```
...
event_route[evapi:connection-new] {
  if($evapi(srcaddr)=="127.0.0.1") {
    evapi_set_tag("local");
    exit;
  }
}
...
```

### Event routes

#### `evapi:connection-new`

If defined, the module calls event_route\[evapi:connection-new\] when a new client is connected.

```
...
event_route[evapi:connection-new] {
    xlog("new connection from $evapi(srcaddr):$evapi(srcport)\n");
}
...
```

#### `evapi:connection-closed`

If defined, the module calls event_route\[evapi:connection-closed\] when a client connection is closed.

```
...
event_route[evapi:connection-closed] {
    xlog("connection closed by $evapi(srcaddr):$evapi(srcport)\n");
}
...
```

#### `evapi:message-received`

If defined, the module calls event_route\[evapi:message-received\] when a message is received from a client.

```
...
event_route[evapi:message-received] {
    xlog("received [$evapi(msg)] from $evapi(srcaddr):$evapi(srcport)\n");
}
...
```

### Exported pseudo-variables

- *\$evapi(srcaddr)* - source ip
- *\$evapi(srcport)* - source port
- *\$evapi(msg)* - received event message
- *\$evapi(conidx)* - internal connection index

Exported pseudo-variables are documented at <https://www.kamailio.org/wikidocs/>.
