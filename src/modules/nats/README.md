# NATS Module

**Authors**

- Emmanuel Schmidbauer, <eschmidbauer@gmail.com>
- Joe Mordica, <joe@voxo.co>

**Editors**

- Emmanuel Schmidbauer, <eschmidbauer@gmail.com>

Copyright © 2021 Voxcom Inc

Copyright © 2021 VOXO

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [How it works](#how-it-works)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`nats_url` (str)](#nats_url-str)
    - [`tls` (int)](#tls-int)
    - [`tls_ca_file` (str)](#tls_ca_file-str)
    - [`tls_cert_file` (str)](#tls_cert_file-str)
    - [`tls_key_file` (str)](#tls_key_file-str)
    - [`tls_expected_hostname` (str)](#tls_expected_hostname-str)
    - [`num_publish_workers` (int)](#num_publish_workers-int)
    - [`subject_queue_group` (str)](#subject_queue_group-str)
    - [`event_callback` (str)](#event_callback-str)
  - [Functions](#functions)
    - [`nats_publish(subject, payload, reply)`](#nats_publishsubject-payload-reply)
  - [Pseudo Variables](#pseudo-variables)
  - [Event Routes](#event-routes)

## Admin Guide

### Overview

The module provides an NATS consumer for Kamailio. NATS is a real time distributed messaging platform, more details about it can be found at [nats.io](https://nats.io) .

From a high-level perspective, the module may be used for:

- Provide a real-time distributed messaging layer in Kamailio

Supported NATS operations are:

- Subscribe to a Subject and Queue Group

### How it works

The module creates invokes a consumer process for each defined \`subject_queue_group\`. The messages are visible in event routes matching the "subject" name.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *none* .

#### External Libraries or Applications

The following libraries or applications must be installed

- *libuv*
- *nats.c* - <https://github.com/nats-io/nats.c/releases>

### Parameters

#### `nats_url` (str)

The nats url.

Usage: nats related.

*Default value is nats://127.0.0.1:4222*

**Example: Set `nats_url` parameter**

```
...
modparam("nats", "nats_url", "nats://127.0.0.1:4222")
modparam("nats", "nats_url", "nats://user1:pass1@127.0.1.2:4222") // with auth
modparam("nats", "nats_url", "nats://127.1.2.3:4222")
...
```

#### `tls` (int)

Enable TLS for all configured NATS servers.

When enabled, `tls_ca_file` must also be set. If client authentication is required, `tls_cert_file` and `tls_key_file` must be set together.

*Default value is “0”.*

**Example: Set `tls` parameter**

```
...
modparam("nats", "tls", 1)
...
```

#### `tls_ca_file` (str)

Path to the CA certificate bundle used to validate the NATS server certificate.

This parameter is required when `tls` is enabled.

*Default value is not set.*

**Example: Set `tls_ca_file` parameter**

```
...
modparam("nats", "tls_ca_file", "/etc/kamailio/nats/ca.crt")
...
```

#### `tls_cert_file` (str)

Path to the client certificate presented to the NATS server for mTLS.

If set, `tls_key_file` must also be set.

*Default value is not set.*

**Example: Set `tls_cert_file` parameter**

```
...
modparam("nats", "tls_cert_file", "/etc/kamailio/nats/client.crt")
...
```

#### `tls_key_file` (str)

Path to the client private key used with `tls_cert_file`.

If set, `tls_cert_file` must also be set.

*Default value is not set.*

**Example: Set `tls_key_file` parameter**

```
...
modparam("nats", "tls_key_file", "/etc/kamailio/nats/client.key")
...
```

#### `tls_expected_hostname` (str)

Expected hostname in the NATS server certificate. Use it when the server certificate hostname should be pinned explicitly.

*Default value is not set.*

**Example: Set `tls_expected_hostname` parameter**

```
...
modparam("nats", "tls_expected_hostname", "nats.internal")
...
```

#### `num_publish_workers` (int)

The number of worker threads for publishing messages.

Usage: nats related.

*Default value is “2”.*

**Example: Set `num_publish_workers` parameter**

```
...
modparam("nats", "num_publish_workers", 4)
...
```

**Example: TLS configuration example**

```
...
modparam("nats", "nats_url", "nats://nats-1:4222")
modparam("nats", "nats_url", "nats://nats-2:4222")
modparam("nats", "tls", 1)
modparam("nats", "tls_ca_file", "/etc/kamailio/nats/ca.crt")
modparam("nats", "tls_cert_file", "/etc/kamailio/nats/client.crt")
modparam("nats", "tls_key_file", "/etc/kamailio/nats/client.key")
modparam("nats", "tls_expected_hostname", "nats.internal")
...
```

#### `subject_queue_group` (str)

The NATS Subject and Queue Group. Separated by ":"

Usage: nats related.

*Default value is not set.*

**Example: Set `subject_queue_group` parameter**

```
...
modparam("nats", "subject_queue_group", "Kamailio-World:2020")
modparam("nats", "subject_queue_group", "Kamailio-World:2021") // this will create two processes for the Kamailio-World subject
modparam("nats", "subject_queue_group", "MyQueue1:2021")
modparam("nats", "subject_queue_group", "MyQueue2:2021")
...
```

#### `event_callback` (str)

Name of the KEMI function to be executed instead of the event route.

*Default value is not set.*

**Example: Set `event_callback` parameter**

```
...
modparam("nats", "event_callback", "ksr_nats_event")

-- event callback function implemented in Lua
function ksr_nats_event(evname)
    KSR.info("===== nats module received event: " .. evname ..
        ", data:" .. KSR.pv.gete('$natsData') .. "\n");
    return 1;
end
...
```

### Functions

#### `nats_publish(subject, payload, reply)`

Publishes the payload to subject, with an optional reply subject.

**Example: `nats_publish` usage**

```
...
$var(my_info) = "$ci=" + $ci + " $fU=" + $fU;
nats_publish("mysubject", "$var(my_info)"); # publish $var(my_info) to "mysubject"

# publish $var(my_info) to "mysubject" with a reply.topic topic, so a response
# can be published back from the other side, like the NATS Request-Reply mode.
nats_publish("mysubject", "$var(my_info)", "reply.topic");
...
```

### Pseudo Variables

- *\$natsData* Contains the payload of a consumed message

- ```
      ...
      xlog("L_INFO", "received payload $natsData");
  }
  ```

### Event Routes

The worker process issues an event-route where we can act on the received payload. The name of the event-route name must match the subject of the message.

**Example: Define the event routes**

```
...
modparam("nats", "subject_queue_group", "Kamailio-World:2021")
modparam("nats", "subject_queue_group", "MyQueue1:2021")
...

event_route[nats:Kamailio-World]
{
    if ($(natsData{json.parse,Event-Package}) == "dialog") {
        xlog("L_INFO", "received $(natsData{json.parse,Event-Package}) update for $(natsData{json.parse,From})");
        pua_json_publish($natsData);
    }
}

event_route[nats:MyQueue1]
{
    xlog("L_INFO", "received $(natsData{json.parse,Event-Package}) update for $(natsData{json.parse,From})");
    ...
}
```
