# NDB_TARANTOOL Module

**Authors**

- Andrei Lashchinskii, <koorwork+kamailio@gmail.com>

**Editors**

- Andrei Lashchinskii, <koorwork+kamailio@gmail.com>

Copyright © 2026 Andrei Lashchinskii

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`server` (string)](#server-string)
    - [`init_without_tarantool` (integer)](#init_without_tarantool-integer)
    - [`connect_timeout` (integer)](#connect_timeout-integer)
    - [`cmd_timeout` (integer)](#cmd_timeout-integer)
    - [`disable_time` (integer)](#disable_time-integer)
    - [`allowed_timeouts` (integer)](#allowed_timeouts-integer)
    - [`max_response_size` (integer)](#max_response_size-integer)
    - [`max_response_percent` (integer)](#max_response_percent-integer)
    - [`probe_interval` (integer)](#probe_interval-integer)
    - [`tcp_keepalive_idle` (integer)](#tcp_keepalive_idle-integer)
    - [`tcp_keepalive_interval` (integer)](#tcp_keepalive_interval-integer)
    - [`tcp_keepalive_count` (integer)](#tcp_keepalive_count-integer)
    - [`json_buffer_size` (integer)](#json_buffer_size-integer)
  - [Functions](#functions)
    - [`tarantool_call(proc_name, params_json, result_pvar)`](#tarantool_callproc_name-params_json-result_pvar)
    - [`tarantool_call_srv(srv_name, proc_name, params_json, result_pvar)`](#tarantool_call_srvsrv_name-proc_name-params_json-result_pvar)
    - [`tarantool_eval(expr, params_json, result_pvar)`](#tarantool_evalexpr-params_json-result_pvar)
    - [`tarantool_eval_srv(srv_name, expr, params_json, result_pvar)`](#tarantool_eval_srvsrv_name-expr-params_json-result_pvar)
  - [KEMI Exports](#kemi-exports)
    - [`KSR.tarantool.call(proc_name, params_json, result_pvar)`](#ksrtarantoolcallproc_name-params_json-result_pvar)
    - [`KSR.tarantool.call_srv(srv_name, proc_name, params_json, result_pvar)`](#ksrtarantoolcall_srvsrv_name-proc_name-params_json-result_pvar)
    - [`KSR.tarantool.eval(expr, params_json, result_pvar)`](#ksrtarantoolevalexpr-params_json-result_pvar)
    - [`KSR.tarantool.eval_srv(srv_name, expr, params_json, result_pvar)`](#ksrtarantooleval_srvsrv_name-expr-params_json-result_pvar)
  - [End-to-End Routing Examples](#end-to-end-routing-examples)

## Admin Guide

### Overview

The *ndb_tarantool* module provides a high-performance, non-blocking connector for the Tarantool In-Memory Computing Platform and Database. It connects Kamailio SIP workers directly to Tarantool instances (compatible with 1.10+, 2.x, and 3.x) using the native binary IProto protocol.

Key features include:

- Native binary IProto protocol with MessagePack serialization via standard *libmsgpack-c* (compatible with Tarantool 1.10+, 2.x, and 3.x).
- Multi-process worker isolation: TCP connections are initialized strictly per worker process via Kamailio *child_init()* hooks, eliminating pre-fork socket sharing.
- Strict Kamailio memory management using *pkg_malloc* and *pkg_free* allocators.
- Binary Greeting handshake and SHA-1 scramble authentication (CHAP-SHA1).
- Built-in failover and cooldown engine: automatic error tracking, threshold-based node disabling, and automatic retry after cooldown.
- Automatic serialization of returned MessagePack tuples into strict RFC-8259 JSON format and assignment into Kamailio pseudo-variables.
- Rich KEMI exports for Lua, Python, JavaScript, and native Kamailio routing scripts.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *none* (optional: *jansson* if parsing returned JSON in routing scripts, *pv* for pseudo-variable support).

#### External Libraries or Applications

The following libraries must be installed on the system:

- *libmsgpack-c / libmsgpack-dev* (version 3.x or 4.x/6.x C library) - MessagePack serialization library.

### Parameters

#### `server` (string)

Defines a Tarantool server connection. This parameter can be specified multiple times to define multiple Tarantool instances for clustering, sharding, or failover.

The parameter value is a semicolon-separated list of key-value attributes:

- *name* (or *srv*) - identifier alias for this server instance. If not set, defaults to “default”.
- *addr* (or *host*) - IP address or hostname of the Tarantool node (default: “127.0.0.1”).
- *port* - TCP port of the Tarantool IProto service (default: 3301).
- *user* - username for authentication (optional, default: guest access without auth).
- *pass* - password for authentication (optional).
- *connect_timeout* - TCP connection timeout in milliseconds for this node (overrides module default).
- *cmd_timeout* - read/write command timeout in milliseconds for this node (overrides module default).
- *disable_time* - duration in seconds to keep node disabled after reaching error threshold (overrides module default).
- *allowed_timeouts* - number of consecutive errors before node enters cooldown (overrides module default).
- *keepalive_idle* (or *tcp_keepalive_idle*) - TCP keepalive idle time in seconds for this node (0 disables keepalive, overrides module default).
- *keepalive_interval* (or *tcp_keepalive_interval*) - TCP keepalive probe interval in seconds (overrides module default).
- *keepalive_count* (or *tcp_keepalive_count*) - TCP keepalive probe count (overrides module default).

**Example: Set `server` parameter**

```
...
# Default cluster server
modparam("ndb_tarantool", "server", "name=default;addr=10.0.0.1;port=3301;user=kamailio;pass=secret123")

# Secondary dedicated billing server with custom timeouts
modparam("ndb_tarantool", "server", "name=billing;addr=10.0.0.2;port=3301;user=billing_usr;pass=topsecret;connect_timeout=500;cmd_timeout=800;disable_time=30;allowed_timeouts=2")
...
```

#### `init_without_tarantool` (integer)

If set to 1, Kamailio will continue starting up even if configured Tarantool instances are temporarily offline or unreachable at boot time. Connections will be retried on first routing use.

*Default value is 0 (fail startup if Tarantool is unreachable).*

**Example: Set `init_without_tarantool` parameter**

```
...
modparam("ndb_tarantool", "init_without_tarantool", 1)
...
```

#### `connect_timeout` (integer)

Default TCP connect timeout in milliseconds for all Tarantool servers (unless overridden in the server specification).

*Default value is 1000 ms.*

**Example: Set `connect_timeout` parameter**

```
...
modparam("ndb_tarantool", "connect_timeout", 500)
...
```

#### `cmd_timeout` (integer)

Default read and write socket timeout in milliseconds for executing IProto commands.

*Default value is 1000 ms.*

**Example: Set `cmd_timeout` parameter**

```
...
modparam("ndb_tarantool", "cmd_timeout", 800)
...
```

#### `disable_time` (integer)

Duration in seconds to temporarily disable an unreachable or failing Tarantool node before attempting reconnection. During cooldown, calls fail immediately without blocking worker threads.

*Default value is 10 seconds.*

**Example: Set `disable_time` parameter**

```
...
modparam("ndb_tarantool", "disable_time", 15)
...
```

#### `allowed_timeouts` (integer)

Number of consecutive command timeouts or network errors required before triggering failover cooldown on the server.

*Default value is 3.*

**Example: Set `allowed_timeouts` parameter**

```
...
modparam("ndb_tarantool", "allowed_timeouts", 2)
...
```

#### `max_response_size` (integer)

Maximum allowed IProto response body size in bytes. If set to 0 (default), auto mode is enabled where the maximum response size is calculated dynamically as a percentage of worker private memory (pkg pool) via `max_response_percent`, with an upper safety cap of 32 MB. Set to a positive integer to enforce a fixed maximum byte limit (e.g. 4194304 for 4 MB). Responses exceeding this limit are rejected safely and the connection is reset.

*Default value is 0 (auto mode).*

**Example: Set `max_response_size` parameter**

```
...
modparam("ndb_tarantool", "max_response_size", 4194304)
...
```

#### `max_response_percent` (integer)

Percentage of worker package memory pool (pkg) allocated for a single response when `max_response_size` is in auto mode (0). Values range from 1 to 100.

*Default value is 25 (25% of pkg memory pool).*

**Example: Set `max_response_percent` parameter**

```
...
modparam("ndb_tarantool", "max_response_percent", 20)
...
```

#### `probe_interval` (integer)

Interval in seconds between active probe reconnection attempts while a node is in failover cooldown (`disable_time`). This allows instantaneous traffic restoration (typically ~1s) following sub-second server restarts without waiting for the full cooldown window.

*Default value is 1 second.*

**Example: Set `probe_interval` parameter**

```
...
modparam("ndb_tarantool", "probe_interval", 1)
...
```

#### `tcp_keepalive_idle` (integer)

Idle time in seconds after which TCP keepalive probes will be sent over persistent Tarantool worker sockets. Set to 0 to disable `SO_KEEPALIVE`.

*Default value is 60 seconds.*

**Example: Set `tcp_keepalive_idle` parameter**

```
...
modparam("ndb_tarantool", "tcp_keepalive_idle", 60)
...
```

#### `tcp_keepalive_interval` (integer)

Interval in seconds between individual TCP keepalive probes when waiting for confirmation from a Tarantool instance.

*Default value is 10 seconds.*

**Example: Set `tcp_keepalive_interval` parameter**

```
...
modparam("ndb_tarantool", "tcp_keepalive_interval", 10)
...
```

#### `tcp_keepalive_count` (integer)

Maximum number of unacknowledged TCP keepalive probes sent before the kernel drops the connection.

*Default value is 3 probes.*

**Example: Set `tcp_keepalive_count` parameter**

```
...
modparam("ndb_tarantool", "tcp_keepalive_count", 3)
...
```

#### `json_buffer_size` (integer)

Initial pre-allocated buffer size in bytes for serializing MessagePack responses into JSON strings in worker package memory. When set to 0 (default), an adaptive auto-scaler dynamically calculates the buffer based on response wire size (2x for payloads \< 1 KB, 1.5x for larger payloads, min 128 bytes) to eliminate intermediate memory reallocations during high-throughput SIP routing.

*Default value is 0 (auto-scaled pre-allocation).*

**Example: Set `json_buffer_size` parameter**

```
...
modparam("ndb_tarantool", "json_buffer_size", 0)
...
```

### Functions

All routing functions accept *params_json* as a JSON array of parameters (e.g., “\[1, "abc", true\]”) or an empty array “\[\]” for parameterless procedures. Dynamic Kamailio pseudo-variables can be embedded directly in the parameter string (e.g., “\["\$ci", "\$si", 60\]”). If a bare string not beginning with “\[” is passed (such as “\$ci” or “\$var(val)”), it is strictly treated and packed as exactly one string argument, preventing Call-ID quote injection. When embedding dynamic variables containing arbitrary user characters inside a JSON array format, standard Kamailio string escaping transformation “\$(var{s.escape.common})” should be used (e.g., “\["\$(ci{s.escape.common})"\]”).

The response data returned by Tarantool is serialized into a strict RFC-8259 compliant JSON string (with boolean true/false and null literals) and automatically assigned into the specified Kamailio pseudo-variable (*result_pvar*, e.g., “\$var(res)” or “\$avp(tnt_data)”). This allows direct processing with the *jansson* module (e.g., via `jansson_get`).

Functions return:

- *1* - on successful execution and response parsing.
- *-1* - on network failure, connection refused, or memory allocation error (request not executed).
- *-2* - on Tarantool server error (TNT_IPROTO_ERROR, e.g. Lua runtime error).
- *-3* - on command response timeout (cmd_timeout exceeded while waiting for reply; request dispatched, outcome unknown).

#### `tarantool_call(proc_name, params_json, result_pvar)`

Executes a stored procedure (IPROTO_CALL) on the default Tarantool server instance.

**Example: `tarantool_call` usage**

```
...
# Select optimal RTPEngine node with dynamic Call-ID parameter
if (!tarantool_call("rtpe_select_node", "[\"$ci\"]", "$var(node_info)")) {
    xlog("L_ERR", "Failed to query Tarantool node for Call-ID: $ci\n");
    send_reply("500", "Media Server Unavailable");
    exit;
}
xlog("L_INFO", "Tarantool returned: $var(node_info)\n");
...
```

#### `tarantool_call_srv(srv_name, proc_name, params_json, result_pvar)`

Executes a stored procedure (IPROTO_CALL) on a specific named Tarantool server instance.

**Example: `tarantool_call_srv` usage**

```
...
# Query dedicated billing instance for prepaid balance authorization
if (!tarantool_call_srv("billing", "authorize_subscriber", "[\"$fU\", \"$rU\", 60]", "$var(auth)")) {
    xlog("L_WARN", "Billing node unreachable, applying fallback policy\n");
    route(BILLING_FALLBACK);
}
...
```

#### `tarantool_eval(expr, params_json, result_pvar)`

Evaluates an arbitrary Lua expression (IPROTO_EVAL) on the default Tarantool server.

**Example: `tarantool_eval` usage**

```
...
# Count active media sessions in Tarantool space
tarantool_eval("return box.space.rtpe_calls:count()", "[]", "$var(active_calls)");
xlog("L_INFO", "Current active calls in cluster: $var(active_calls)\n");
...
```

#### `tarantool_eval_srv(srv_name, expr, params_json, result_pvar)`

Evaluates an arbitrary Lua expression (IPROTO_EVAL) on a specific named Tarantool server instance.

**Example: `tarantool_eval_srv` usage**

```
...
tarantool_eval_srv("srv1", "return box.info.version", "[]", "$var(version)");
xlog("L_INFO", "Tarantool server version: $var(version)\n");
...
```

### KEMI Exports

The module exports native Tarantool functions to the KEMI framework under the “tarantool” sub-module. All functions return an integer (1 on success, -1 on network failure, -2 on Lua error, -3 on timeout) and write the JSON-formatted result into the specified pseudo-variable.

#### `KSR.tarantool.call(proc_name, params_json, result_pvar)`

Executes a stored procedure on the default Tarantool server.

#### `KSR.tarantool.call_srv(srv_name, proc_name, params_json, result_pvar)`

Executes a stored procedure on a specific named Tarantool server.

#### `KSR.tarantool.eval(expr, params_json, result_pvar)`

Executes an expression on the default Tarantool server.

#### `KSR.tarantool.eval_srv(srv_name, expr, params_json, result_pvar)`

Executes an expression on a specific named Tarantool server.

**Example: KEMI Lua Example**

```
-- Lua KEMI routing script
function ksr_tarantool_dispatch()
    local call_id = KSR.pv.get("$ci")
    local caller_ip = KSR.pv.get("$si")
    local params = string.format('["%s", "%s"]', call_id, caller_ip)

    -- Execute stored procedure on default server
    local rc = KSR.tarantool.call("rtpe_select_node", params, "$var(node_info)")
    if rc > 0 then
        local node_json = KSR.pv.get("$var(node_info)")
        KSR.info("Selected RTPEngine node: " .. tostring(node_json) .. "\n")
        return 1
    else
        KSR.err("Failed to query Tarantool node selection\n")
        return -1
    end
end
```

**Example: KEMI Python Example**

```
# Python KEMI routing script
import json

def ksr_tarantool_dispatch():
    call_id = KSR.pv.get("$ci")
    caller_ip = KSR.pv.get("$si")
    params = json.dumps([call_id, caller_ip])

    # Execute stored procedure on default server
    rc = KSR.tarantool.call("rtpe_select_node", params, "$var(node_info)")
    if rc > 0:
        node_raw = KSR.pv.get("$var(node_info)")
        KSR.info("Selected RTPEngine node: %s\n" % node_raw)
        return 1
    else:
        KSR.err("Failed to query Tarantool node selection\n")
        return -1
```

### End-to-End Routing Examples

The following example shows an end-to-end Kamailio routing script integrating *ndb_tarantool* with the *jansson* module to parse the response and direct media sessions to the chosen RTPEngine instance:

**Example: Native Kamailio Script Routing Integration**

```
loadmodule "ndb_tarantool.so"
loadmodule "jansson.so"

modparam("ndb_tarantool", "server", "name=default;addr=127.0.0.1;port=3301;user=rtpe;pass=secret")
modparam("ndb_tarantool", "connect_timeout", 500)
modparam("ndb_tarantool", "cmd_timeout", 800)
modparam("ndb_tarantool", "allowed_timeouts", 2)
modparam("ndb_tarantool", "disable_time", 15)

route[DISPATCH_MEDIA] {
    if (is_method("INVITE") && !has_totag()) {
        # Query Tarantool cluster for optimal RTPEngine node
        if (!tarantool_call("rtpe_select_node", "[\"$ci\", \"$si\"]", "$var(tnt_res)")) {
            xlog("L_ERR", "Tarantool cluster unreachable or returned error\n");
            send_reply("503", "Service Unavailable");
            exit;
        }

        # Parse JSON response: {"node_id": "rtpe1", "ip": "10.0.0.10", "port": 22222}
        jansson_get("node_id", "$var(tnt_res)", "$var(node_id)");
        xlog("L_INFO", "Directing Call-ID $ci to RTPEngine set $var(node_id)\n");

        # Engage RTPEngine on selected node
        rtpengine_manage("set-id=$var(node_id) replace-origin replace-session-connection");
    }

    if (is_method("BYE")) {
        # Notify Tarantool of call teardown
        tarantool_call("rtpe_call_delete", "[\"$ci\"]", "$var(del_res)");
        rtpengine_manage();
    }
}
```
