# RABBITMQ Module

**Authors**

- Carsten Bock, ng-voice GmbH, <carsten@ng-voice.com>

**Editors**

- Stefan-Cristian Mititelu, <stefan.mititelu@onem.com>

Copyright © 2016 ONEm Communications Ltd.

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio modules](#kamailio-modules)
    - [External libraries or applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`url` (string)](#url-string)
    - [`timeout_sec` (int)](#timeout_sec-int)
    - [`timeout_usec` (int)](#timeout_usec-int)
    - [`direct_reply_to` (int)](#direct_reply_to-int)
  - [Functions](#functions)
    - [`rabbitmq_publish(exchange, routing_key, content_type, messagebody)`](#rabbitmq_publishexchange-routing_key-content_type-messagebody)
    - [`rabbitmq_publish_consume(exchange, routing_key, content_type, messagebody, reply)`](#rabbitmq_publish_consumeexchange-routing_key-content_type-messagebody-reply)

## Admin Guide

### Overview

This module offers amqp communication using librabbitmq. This module was created using *rabbitmq-c* C client (<https://github.com/alanxz/rabbitmq-c>). A new amqp connection is set up on a per-children basis, when Kamailio starts. If connection is lost, the process tries to re-establish it when a new amqp action is required.

Currently librabbitmq offers no async API, but sync API, with a timeout. See below link for updates on this issue:

- *https://github.com/alanxz/rabbitmq-c/issues/370*.

### Dependencies

#### Kamailio modules

The following modules must be loaded before this module:

- *none*.

#### External libraries or applications

The following libraries or applications must be installed before running Kamailio with this module:

- *librabbitmq-dev* - (<https://github.com/alanxz/rabbitmq-c>).

### Parameters

#### `url` (string)

The amqp connection url.

*Default value is “amqp://guest:guest@localhost:5672/%2F”.*

**Example: Set the “url” parameter**

```
...
modparam("rabbitmq", "url", "amqp://kamailio:kamailio@localhost:5672/%2Fkamailio")
...
```

#### `timeout_sec` (int)

The timeout in seconds. The timeout_sec + timeout_usec combination gives the time to wait for an amqp reply, when rabbitmq_publish_consume() is used.

*Default value is “1”.*

**Example: Set the “timeout_sec” parameter**

```
...
modparam("rabbitmq", "timeout_sec", 1)
...
```

#### `timeout_usec` (int)

The timeout in micro seconds. The timeout_sec + timeout_usec combination gives the time to wait for an amqp reply, when rabbitmq_publish_consume() is used.

*Default value is “0”.*

**Example: Set the “timeout_usec” parameter**

```
...
modparam("rabbitmq", "timeout_usec", 0)
...
```

#### `direct_reply_to` (int)

Setting this parameter to 1, enables rabbitmq direct reply-to feature. More info about this, can be found at https://www.rabbitmq.com/direct-reply-to.html.

*Default value is “0”.*

**Example: Set the “direct_reply_to” parameter**

```
...
modparam("rabbitmq", "direct_reply_to", 1)
...
```

### Functions

#### `rabbitmq_publish(exchange, routing_key, content_type, messagebody)`

The function publishes messagebody without waiting for a reply.

Meaning of the parameters is as follows:

- *exchange* - the amqp exchange.
- *routing_key* - the amqp routing_key.
- *content_type* - the content_type of the messagebody.
- *messagebody* - the messagebody to be published.

This function can be used from any route.

**Example: `rabbitmq_publish` usage**

```
rabbitmq_publish("exchange", "routing_key", "application/json", "$avp(json_request)");
```

#### `rabbitmq_publish_consume(exchange, routing_key, content_type, messagebody, reply)`

The function publishes messagebody and waits timeoute_sec + timeout_usec for a reply. If the reply comes, one can read it in the *reply* avp.

Meaning of the parameters is as follows:

- *exchange* - the amqp exchange.
- *routing_key* - the amqp routing_key.
- *content_type* - the content_type of the messagebody.
- *messagebody* - the messagebody to be published.
- *reply* - the consumed reply.

This function can be used from REQUEST_ROUTE.

**Example: `rabbitmq_publish_consume` usage**

```
rabbitmq_publish_consume("exchange", "routing_key", "application/json", "$avp(json_request)", "$avp(json_reply)");
```
