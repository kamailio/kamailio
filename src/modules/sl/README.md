# The SL Module - Stateless request handling

**Authors**

- Bogdan Iancu, FhG FOKUS, <iancu@fokus.fraunhofer.de>
- Daniel-Constantin Mierla, asipto.com, <miconda@gmail.com>

Copyright © 2003 FhG FOKUS

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Parameters](#parameters)
    - [`default_code` (int)](#default_code-int)
    - [`default_reason` (str)](#default_reason-str)
    - [`bind_tm` (int)](#bind_tm-int)
    - [`rich_redirect` (int)](#rich_redirect-int)
    - [`event_callback_fl_ack` (str)](#event_callback_fl_ack-str)
    - [`event_callback_lres_sent` (str)](#event_callback_lres_sent-str)
  - [Functions](#functions)
    - [`sl_send_reply(code, reason)`](#sl_send_replycode-reason)
    - [`send_reply(code, reason)`](#send_replycode-reason)
    - [`send_reply_mode(code, reason, mode)`](#send_reply_modecode-reason-mode)
    - [`sl_reply_error()`](#sl_reply_error)
    - [`sl_forward_reply([ code, [ reason ] ])`](#sl_forward_reply-code--reason--)
    - [`send_reply_error()`](#send_reply_error)
  - [Statistics](#statistics)
    - [`1xx_replies`](#1xx_replies)
    - [`200_replies`](#200_replies)
    - [`202_replies`](#202_replies)
    - [`2xx_replies`](#2xx_replies)
    - [`300_replies`](#300_replies)
    - [`301_replies`](#301_replies)
    - [`302_replies`](#302_replies)
    - [`3xx_replies`](#3xx_replies)
    - [`400_replies`](#400_replies)
    - [`401_replies`](#401_replies)
    - [`403_replies`](#403_replies)
    - [`404_replies`](#404_replies)
    - [`407_replies`](#407_replies)
    - [`408_replies`](#408_replies)
    - [`483_replies`](#483_replies)
    - [`4xx_replies`](#4xx_replies)
    - [`500_replies`](#500_replies)
    - [`5xx_replies`](#5xx_replies)
    - [`6xx_replies`](#6xx_replies)
    - [`xxx_replies`](#xxx_replies)
    - [`sent_replies`](#sent_replies)
    - [`sent_err_replies`](#sent_err_replies)
    - [`failures`](#failures)
    - [`received_ACKs`](#received_acks)
  - [Event routes](#event-routes)
    - [`sl:filtered-ack`](#slfiltered-ack)
    - [`sl:local-response`](#sllocal-response)

## Admin Guide

### Overview

The SL module allows the SIP server to act as a stateless UA server and generate replies to SIP requests without keeping state. That is beneficial in many scenarios, in which you wish not to burden server's memory and scale well.

The SL module needs to filter ACKs sent after a local stateless reply to an INVITE was generated. To recognize such ACKs, Kamailio adds a special "signature" in to-tags. This signature is sought for in incoming ACKs, and if included, the ACKs are absorbed.

To speed up the filtering process, the module uses a timeout mechanism. When a reply is sent, a timer is set. As long as the timer is valid, the incoming ACK requests will be checked using TO tag value. Once the timer expires, all the ACK messages are let through - a long time passed till it sent a reply, so it does not expect any ACK that have to be blocked.

The ACK filtering may fail in some rare cases. If you think these matter to you, better use stateful processing (TM module) for INVITE processing. Particularly, the problem happens when a UA sends an INVITE which already has a to-tag in it (e.g., a re-INVITE) and the server wants to reply to it. Then, it will keep the current to-tag, which will be mirrored in ACK. Kamailio will not see its signature and forward the ACK downstream. Caused harm is not bad, just a useless ACK is forwarded.

### Parameters

#### `default_code` (int)

Default reply status code.

Default value is 500.

**Example: default_code example**

```
...
modparam("sl", "default_code", 505)
...
```

#### `default_reason` (str)

Default reply reason phrase.

Default value is 'Internal Server Error'.

**Example: default_reason example**

```
...
modparam("sl", "default_reason", "Server Error")
...
```

#### `bind_tm` (int)

Controls if SL module should attempt to bind to TM module in order to send stateful reply when the transaction is created.

Default value is 1 (enabled).

**Example: bind_tm example**

```
...
modparam("sl", "bind_tm", 0)  # feature disabled
...
```

#### `rich_redirect` (int)

When sending a 3xx class reply, include additional branch info to the contacts such as path vector and branch flags.

- *0* - no extra info is added (default)
- *1* - include branch flags as contact header parameter
- *2* - include path as contact uri Route header

Values may be combined (added).

**Example: rich_redirect example**

```
...
modparam("sl", "rich_redirect", 3)
...
```

#### `event_callback_fl_ack` (str)

The name of the KEMI callback function to be executed instead of event_route\[sl:filtered-ack\]. This function receives a string parameter.

Default value: not set.

**Example: event_callback_fl_ack example**

```
...
modparam("sl", "event_callback_fl_ack", "ksr_event_sl_filtered_ack")
...
```

#### `event_callback_lres_sent` (str)

The name of the KEMI callback function to be executed instead of event_route\[sl:local-response\]. This function receives a string parameter.

Default value: not set.

**Example: event_callback_lres_sent example**

```
...
modparam("sl", "event_callback_lres_sent", "ksr_event_sl_local_response")
...
```

### Functions

#### `sl_send_reply(code, reason)`

For the current request, a reply is sent back having the given code and text reason. The reply is sent stateless, totally independent of the Transaction module and with no retransmission for the INVITE's replies.

If the code is in the range 300-399 (redirect reply), the current destination set is appended to the reply as Contact headers. The destination set contains the request URI (R-URI), if it is modified compared to the received one, plus the branches added to the request (e.g., after an append_branch() or lookup("location")). If the R-URI was changed but it is not desired to be part of the destination set, it can be reverted using the function revert_uri().

Custom headers to the reply can be added using append_to_reply() function from textops module.

Meaning of the parameters is as follows:

- *code* - Return code.
- *reason* - Reason phrase.

**Example: `sl_send_reply` usage**

```
...
sl_send_reply("404", "Not found");
...
```

#### `send_reply(code, reason)`

For the current request, a reply is sent back having the given code and text reason. The reply is sent stateful or stateless, depending of the TM module: if a transaction exists for the current request, then the reply is sent statefully, otherwise stateless.

Meaning of the parameters is as follows:

- *code* - Return code.
- *reason* - Reason phrase.

This function can be used from REQUEST_ROUTE and FAILURE_ROUTE. It can be used on ONREPLY_ROUTE executed by tm module (upon a t_on_reply() callback).

**Example: `send_reply` usage**

```
...
send_reply("404", "Not found");
...
send_reply("403", "Invalid user - $fU");
...
```

#### `send_reply_mode(code, reason, mode)`

Similar to send_reply() function, with additional third parameter mode, which can specify extra operations to be done along with sending the SIP response.

The parameter mode is a flag-based value and can be a combination of:

- *1* - do not connect to send the response (similar to set_reply_no_connect()).
- *2* - close the connection after sending the response (similar to set_reply_close()).

**Example: `send_reply_mode` usage**

```
...
send_reply_mode("404", "Not found", "3");
...
send_reply_mode("403", "Invalid user - $fU", "3");
...
```

#### `sl_reply_error()`

Sends back an error reply describing the nature of the last internal error. Usually this function should be used after a script function that returned an error code.

**Example: `sl_reply_error` usage**

```
...
sl_reply_error();
...
```

#### `sl_forward_reply([ code, [ reason ] ])`

Forward statelessly the current received SIP reply, with the option to change the status code and reason text. The new code has to be in the same class. The received reply is forwarded as well by core when the config execution ended, unless it is dropped from config.

Meaning of the parameters is as follows:

- *code* - Status code.
- *reason* - Reason phrase.

This function can be used from ONREPLY_ROUTE.

**Example: `send_reply` usage**

```
...
if(status=="408")
    sl_forward_reply("404", "Not found");
...
```

#### `send_reply_error()`

For the current request, the internal error code reply is sent back stateful or stateless, depending of the TM module: if a transaction exists for the current request, then the reply is sent statefully, otherwise stateless.

It can be used from REQUEST_ROUTE, ONREPLY_ROUTE and FAILURE_ROUTE.

**Example: `send_reply_error` usage**

```
...
send_reply_error();
...
```

### Statistics

#### `1xx_replies`

Number of 1xx replies.

#### `200_replies`

Number of 201 replies.

#### `202_replies`

Number of 202 replies.

#### `2xx_replies`

Number of 2xx replies.

#### `300_replies`

Number of 300 replies.

#### `301_replies`

Number of 301 replies.

#### `302_replies`

Number of 302 replies.

#### `3xx_replies`

Number of 3xx replies.

#### `400_replies`

Number of 400 replies.

#### `401_replies`

Number of 401 replies.

#### `403_replies`

Number of 403 replies.

#### `404_replies`

Number of 404 replies.

#### `407_replies`

Number of 407 replies.

#### `408_replies`

Number of 408 replies.

#### `483_replies`

Number of 483 replies.

#### `4xx_replies`

Number of 4xx replies.

#### `500_replies`

Number of 500 replies.

#### `5xx_replies`

Number of 5xx replies.

#### `6xx_replies`

Number of 6xx replies.

#### `xxx_replies`

Number of replies whose code don't match any above.

#### `sent_replies`

Number of all sent replies.

#### `sent_err_replies`

Number of sent error replies.

#### `failures`

Number of failures.

#### `received_ACKs`

Number of received ACKs filtered by SL module.

### Event routes

#### `sl:filtered-ack`

Executed when ACK to locally generated reply is recognized and absorbed.

```
...
event_route[sl:filtered-ack] {
    xlog("sl:filtered-ack ACK to local reply absorbed\n");
}
...
```

#### `sl:local-response`

Executed after sl module reply function has sent local reply.

```
...
event_route[sl:local-response] {
    xlog("sl:local-response replied locally\n");
}
...
```
