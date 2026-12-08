# Presence Module

**Authors**

- Anca-Maria Vamanu, Voice Sistem SRL, <anca@voice-system.ro>
- Juha Heinanen, TutPro Inc., <jh@tutpro.com>

**Editors**

- Anca-Maria Vamanu, <anca@voice-system.ro>
- Juha Heinanen, <jh@tutpro.com>

Copyright © 2006 Voice Sistem SRL

Copyright © 2009 Juha Heinanen

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`db_url`(str)](#db_urlstr)
    - [`presentity_table`(str)](#presentity_tablestr)
    - [`active_watchers_table`(str)](#active_watchers_tablestr)
    - [`watchers_table`(str)](#watchers_tablestr)
    - [`clean_period` (int)](#clean_period-int)
    - [`cseq_offset` (int)](#cseq_offset-int)
    - [`db_update_period` (int)](#db_update_period-int)
    - [`waitn_time` (int)](#waitn_time-int)
    - [`notifier_poll_rate` (int)](#notifier_poll_rate-int)
    - [`notifier_processes` (int)](#notifier_processes-int)
    - [`notifier_cluster_size` (int)](#notifier_cluster_size-int)
    - [`notifier_cluster_id` (int)](#notifier_cluster_id-int)
    - [`force_delete` (int)](#force_delete-int)
    - [`startup_mode` (int)](#startup_mode-int)
    - [`expires_offset` (int)](#expires_offset-int)
    - [`max_expires` (int)](#max_expires-int)
    - [`min_expires` (int)](#min_expires-int)
    - [`min_expires_action` (int)](#min_expires_action-int)
    - [`server_address` (str)](#server_address-str)
    - [`subs_db_mode` (int)](#subs_db_mode-int)
    - [`publ_cache` (int)](#publ_cache-int)
    - [`subs_htable_size` (int)](#subs_htable_size-int)
    - [`pres_htable_size` (int)](#pres_htable_size-int)
    - [`send_fast_notify` (int)](#send_fast_notify-int)
    - [`enable_sphere_check` (int)](#enable_sphere_check-int)
    - [`timeout_rm_subs` (int)](#timeout_rm_subs-int)
    - [`refresh_record_route` (int)](#refresh_record_route-int)
    - [`subs_iterative_search` (int)](#subs_iterative_search-int)
    - [`fetch_rows` (integer)](#fetch_rows-integer)
    - [`db_table_lock_type` (integer)](#db_table_lock_type-integer)
    - [`local_log_level` (int)](#local_log_level-int)
    - [`local_log_facility` (int)](#local_log_facility-int)
    - [`subs_remove_match` (int)](#subs_remove_match-int)
    - [`xavp_cfg` (str)](#xavp_cfg-str)
    - [`retrieve_order` (int)](#retrieve_order-int)
    - [`retrieve_order_by` (str)](#retrieve_order_by-str)
    - [`sip_uri_match` (int)](#sip_uri_match-int)
    - [`enable_dmq` (integer)](#enable_dmq-integer)
    - [`enable_pres_dmq` (integer)](#enable_pres_dmq-integer)
    - [`enable_pres_sync_dmq` (integer)](#enable_pres_sync_dmq-integer)
    - [`enable_subs_dmq` (integer)](#enable_subs_dmq-integer)
    - [`enable_subs_sync_dmq` (integer)](#enable_subs_sync_dmq-integer)
    - [`batch_msg_pres` (integer)](#batch_msg_pres-integer)
    - [`batch_msg_subs` (integer)](#batch_msg_subs-integer)
    - [`batch_msg_size` (integer)](#batch_msg_size-integer)
    - [`batch_size` (integer)](#batch_size-integer)
    - [`batch_usleep` (integer)](#batch_usleep-integer)
    - [`skip_notify_dmq` (integer)](#skip_notify_dmq-integer)
    - [`default_socket` (str)](#default_socket-str)
    - [`pres_subs_mode` (integer)](#pres_subs_mode-integer)
    - [`delete_same_subs` (integer)](#delete_same_subs-integer)
    - [`timer_mode` (integer)](#timer_mode-integer)
    - [`subs_respond_200` (integer)](#subs_respond_200-integer)
    - [`dmq_peer_id` (string)](#dmq_peer_id-string)
  - [Functions](#functions)
    - [`handle_publish([sender_uri])`](#handle_publishsender_uri)
    - [`handle_subscribe([watcher_uri])`](#handle_subscribewatcher_uri)
    - [`pres_auth_status(watcher_uri, presentity_uri)`](#pres_auth_statuswatcher_uri-presentity_uri)
    - [`pres_has_subscribers(presentity_uri, event)`](#pres_has_subscriberspresentity_uri-event)
    - [`pres_refresh_watchers(uri, event, type[, file_uri, filename])`](#pres_refresh_watchersuri-event-type-file_uri-filename)
    - [`pres_update_watchers(uri, event)`](#pres_update_watchersuri-event)
  - [Statistics](#statistics)
    - [`subscriptions`](#subscriptions)
    - [`presentities`](#presentities)
  - [RPC Commands](#rpc-commands)
    - [presence.cleanup](#presencecleanup)
    - [presence.publish_cache_sync](#presencepublish_cache_sync)
    - [presence.refreshWatchers](#presencerefreshwatchers)
    - [presence.updateWatchers](#presenceupdatewatchers)
    - [presence.presentity_list](#presencepresentity_list)
    - [presence.presentity_show](#presencepresentity_show)
    - [presence.watcher_list](#presencewatcher_list)
  - [Exported Variables](#exported-variables)
    - [`$subs(attr)`](#subsattr)
    - [`$notify_reply(attr)`](#notify_replyattr)
  - [Events](#events)
    - [`presence:notify-reply`](#presencenotify-reply)
  - [Installation](#installation)
  - [MariaDB 11.6.2 or newer](#mariadb-1162-or-newer)
- [Developer Guide](#developer-guide)
  - [`bind_presence(presence_api_t* api)`](#bind_presencepresence_api_t-api)
  - [`add_event`](#add_event)
  - [`get_rules_doc`](#get_rules_doc)
  - [`get_auth_status`](#get_auth_status)
  - [`apply_auth_nbody`](#apply_auth_nbody)
  - [`agg_nbody`](#agg_nbody)
  - [`free_body`](#free_body)
  - [`aux_body_processing`](#aux_body_processing)
  - [`aux_free_body`](#aux_free_body)
  - [`evs_publ_handl`](#evs_publ_handl)
  - [`evs_subs_handl`](#evs_subs_handl)
  - [`contains_event`](#contains_event)
  - [`get_event_list`](#get_event_list)
  - [`update_watchers_status`](#update_watchers_status)
  - [`get_sphere`](#get_sphere)
  - [`get_presentity`](#get_presentity)
  - [`free_presentity`](#free_presentity)

## Admin Guide

### Overview

The Presence module implements the core functionality of SIP event notification. It handles PUBLISH and SUBSCRIBE messages and generates NOTIFY messages in a general, event independent way. It is extensible and allows registering events to it from other Kamailio modules. Supported SIP event packages are presence, presence.winfo, dialog;sla from the presence_xml module and message-summary from the presence_mwi module.

The module can use database and memory storage (to improve performance). For subscriptions it supports the 4 storage modes: Memory Only, Write Back, Write Through and DB Only. For publishes, it stores the state documents in database only (because of the large size) and it can store a publish cache in memory to avoid unnecessary database queries. Read the *subs_db_mode* and *publ_cache* parameter sections to decide which is the best storage configuration for you.

The module implements several API functions, that can be used by other modules. In fact, it can be used only as a resource module, or "library". This mode of operation is enabled if the db_url parameter is not set to any value.

The Kamailio Presence module implements the specifications in: RFC3265, RFC3856, RFC3857, RFC3858.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *a database module*.
- *sl*.
- *tm*.
- *dmq (only if replication is enabled)*.

#### External Libraries or Applications

- *libxml*.

### Parameters

#### `db_url`(str)

The database url.

If set, the module is a fully operational presence server. Otherwise, it is used as a 'library', for its exported functions.

*Default value is “NULL”.*

**Example: Set `db_url` parameter**

```
...
modparam("presence", "db_url",
    "mysql://kamailio:kamailiorw@localhost/kamailio")
...
```

#### `presentity_table`(str)

The name of the db table where PUBLISH presence information is stored.

*Default value is “presentity”.*

**Example: Set `presentity_table` parameter**

```
...
modparam("presence", "presentity_table", "presentity")
...
```

#### `active_watchers_table`(str)

The name of the db table where active subscription information is stored.

*Default value is “active_watchers”.*

**Example: Set `active_watchers_table` parameter**

```
...
modparam("presence", "active_watchers_table", "active_watchers")
...
```

#### `watchers_table`(str)

The name of the db table where subscription states are stored.

*Default value is “watchers”.*

**Example: Set `watchers_table` parameter**

```
...
modparam("presence", "watchers_table", "watchers")
...
```

#### `clean_period` (int)

The period in seconds between checks if there are expired messages stored in the database.

*Default value is “100”. A zero or negative value disables this activity.*

**Example: Set `clean_period` parameter**

```
...
modparam("presence", "clean_period", 100)
...
```

#### `cseq_offset` (int)

The allowed offset between server and client cseq.

*Default value is “0”.*

**Example: Set `cseq_offset` parameter**

```
...
modparam("presence", "cseq_offset", 1)
...
```

#### `db_update_period` (int)

The period at which to synchronize cached subscriber info with the database.

*Default value is “100”. A zero or negative value disables synchronization.*

**Example: Set `db_update_period` parameter**

```
...
modparam("presence", "db_update_period", 100)
...
```

#### `waitn_time` (int)

The maximum time period that NOTIFY requests will be buffered for. The server will attempt to send NOTIFY requests within many seconds of a change occurring.

Note: this parameter is only used when notifier_processes is greater than 0. When notifier_processes is less than or equal to 0 NOTIFY requests are sent immediately.

*Default value is “5”.*

**Example: Set `waitn_time` parameter**

```
...
modparam("presence", "waitn_time", 10)
...
```

#### `notifier_poll_rate` (int)

The number of times per second that the notifier processes should check for work. Approximately 1/(waitn_time \* notifier_poll_rate \* notifier_processes) of the pending updates will be sent each time a notifier process runs.

Separate notifier processes are only run when subs_db_mode is 3 (DB only mode).

*Default value is “10”.*

**Example: Set `notifier_poll_rate` parameter**

```
...
modparam("presence", "notifier_poll_rate", 20)
...
```

#### `notifier_processes` (int)

The number of notifier processes that should be started.

Separate notifier processes are only run when subs_db_mode is 3 (DB only mode).

Note: setting this parameter to 0 when subs_db_mode is 3 keeps the old behaviour (sending NOTIFY requests immediately). This (old) behaviour is disabled by default in DB only mode because under load, when lots of NOTIFY requests can be sent on a dialog at the same time, there are race conditions which result in CSeq re-use.

*Default value is “1”.*

**Example: Set `notifier_processes` parameter**

```
...
modparam("presence", "notifier_processes", 2)
...
```

#### `notifier_cluster_size` (int)

The number of Kamailio instances that share the same presence database and run notifier processes. The notifier rounds are split between the instances, so that each pending update is processed by only one of them and the same watcher is not notified more than once.

All the instances in the cluster must use the same value for this parameter and for waitn_time, notifier_poll_rate and notifier_processes. Each instance must have a different notifier_cluster_id.

Separate notifier processes are only run when subs_db_mode is 3 (DB only mode).

*Default value is “1”.*

**Example: Set `notifier_cluster_size` parameter**

```
...
modparam("presence", "notifier_cluster_size", 2)
...
```

#### `notifier_cluster_id` (int)

The index of the current Kamailio instance in the cluster that shares the presence database (see notifier_cluster_size). It must be in the range \[0, notifier_cluster_size), otherwise the module fails to load.

*Default value is “0”.*

**Example: Set `notifier_cluster_id` parameter**

```
...
# second of two instances sharing the presence database
modparam("presence", "notifier_cluster_size", 2)
modparam("presence", "notifier_cluster_id", 1)
...
```

#### `force_delete` (int)

Enabling this parameter will delete expired presentity records without updating watchers.

Set this parameter to “1” to enable.

*Default value is “0”.*

**Example: Set `force_delete` parameter**

```
...
modparam("presence", "force_delete", 1)
...
```

#### `startup_mode` (int)

Setting this parameter to 0 will provide startup related backward compatibility for some modules. Setting to 0 fixes presentity requests with low expires (e.g. time() + 1)

Set this parameter to “0” to enable backward compatibility.

*Default value is “1”.*

**Example: Set `startup_mode` parameter**

```
...
modparam("presence", "startup_mode", 0)
...
```

#### `expires_offset` (int)

The value in seconds that should be subtracted from the expires value when sending a 200OK for a publish. It is used for forcing the client to send an update before the old publish expires.

*Default value is “0”.*

**Example: Set `expires_offset` parameter**

```
...
modparam("presence", "expires_offset", 10)
...
```

#### `max_expires` (int)

The maximum admissible expires value for PUBLISH/SUBSCRIBE message (in seconds).

*Default value is “3600”.*

**Example: Set `max_expires` parameter**

```
...
modparam("presence", "max_expires", 3600)
...
```

#### `min_expires` (int)

The minimum admissible expires value for PUBLISH/SUBSCRIBE message (in seconds).

If \> 0 then min_expires_action parameter determines the response.

*Default value is “0”.*

**Example: Set `min_expires` parameter**

```
...
modparam("presence", "min_expires", 1800)
...
```

#### `min_expires_action` (int)

The action to take when UA sends an expires value less than min_expires.

**Possible Values**

- 1 : RFC Compliant, returns “423 Interval Too Brief”
- 2 : forces the min_expires value in the subscription

If \> 0 then min_expires_action parameter determines the response.

*Default value is “1”.*

**Example: Set `min_expires` parameter**

```
            ...
            modparam("presence", "min_expires", 1800)
            ...
```

#### `server_address` (str)

The presence server address which will become the value of Contact header filed for 200 OK replies to SUBSCRIBE and PUBLISH and in NOTIFY messages.

**Example: Set `server_address` parameter**

```
...
modparam("presence", "server_address", "sip:10.10.10.10:5060")
...
```

#### `subs_db_mode` (int)

The presence module can utilize database for persistent subscription storage. If you use database, your subscriptions will survive machine restarts or SW crashes. The disadvantage is that accessing the database can be time consuming. Therefore, presence module implements four database accessing modes:

- 0 - This disables database completely. Only memory will be used. Subscriptions will not survive restart. Use this value if you need a really fast presence module and subscription persistence is not necessary or is provided by other means.
- 1 - Write-Through scheme. Subscriptions are updated synchronously in database and in memory(used for read operations). Use this scheme if speed is not top priority, but it's important that no subscriptions will be lost during crash or reboot or if you have an external application that reads the state of the subscriptions from database and they need to be updated synchronously.
- 2 - Write-Back scheme. This is a combination of previous two schemes. All changes are made to memory and database synchronization is done in the timer. The timer deletes all expired contacts and flushes all modified or new subscriptions to database. Use this scheme if you encounter high-load peaks and want them to process as fast as possible. Latency of this mode is much lower than latency of mode 1, but slightly higher than latency of mode 0. To control the interval at which data is flushed to database, set the *db_update_period* parameter.
- 3 - DB-Only scheme. No memory cache is kept, all operations being directly performed with the database. The timer deletes all expired subscriptions from database. The mode is useful if you configure more servers sharing the same DB without any replication at SIP level. The mode may be slower due the high number of DB operation.

*Default value is 2 (Write-Back scheme).*

**Example: Set `subs_db_mode` parameter**

```
...
modparam("presence", "subs_db_mode", 1)
...
```

#### `publ_cache` (int)

To improve performance, the presence module can operate in a couple of modes related to how PUBLISH data is stored. If publ_cache is 0, then no information is stored in memory.

If publ_cache is 1, then the module keeps in memory an index of the records stored in database, In this mode it keeps only the list of URIs and events, so it does not use much memory. The cache is used when a Subscription is received to check if there is any published state in database. This way unnecessary queries in presentity table are avoided.

If publ_cache is 2, then the module keeps everything related to PUBLISH requests in memory, not storing anything in the database.

Setting this parameter to 0 will disable the usage of the publish cache. This is desirable when you have more servers sharing the same database or there are other external entities inserting data into the presentity table.

*Default value is “1”.*

**Example: Set `publ_cache` parameter**

```
...
modparam("presence", "publ_cache", 0)
...
```

#### `subs_htable_size` (int)

The size of the in-memory hash table to store subscription dialogs. This parameter will be used as the power of 2 when computing table size.

*Default value is “9 (512)”.*

**Example: Set `subs_htable_size` parameter**

```
...
modparam("presence", "subs_htable_size", 11)
...
```

#### `pres_htable_size` (int)

The size of the in-memory hash table to store publish records. This parameter will be used as the power of 2 when computing table size.

*Default value is “9 (512)”.*

**Example: Set `pres_htable_size` parameter**

```
...
modparam("presence", "pres_htable_size", 11)
...
```

#### `send_fast_notify` (int)

This parameter enables or disables the sending of an initial empty NOTIFY after a SUBSCRIBE/reSUBSCRIBE. This caused problems for MWI application, because some CPEs (like Samsung) fail to understand an empty NOTIFY to a message-summary event. This parameter is enabled by default, thus adhering to the standard.

*Default value is “1 ”.*

**Example: Set `send_fast_notify` parameter**

```
...
modparam("presence", "send_fast_notify", 0)
...
```

#### `enable_sphere_check` (int)

This parameter is a flag that should be set if permission rules include sphere checking. The sphere information is expected to be present in the RPID body published by the presentity. The flag is introduced as this check requires extra processing that should be avoided if this feature is not supported by the clients.

*Default value is “0 ”.*

**Example: Set `enable_sphere_check` parameter**

```
...
modparam("presence", "enable_sphere_check", 1)
...
```

#### `timeout_rm_subs` (int)

This parameter is a flag that should be set if subscriptions should be removed from the active_watchers when a NOTIFY times out. RFC3265 section 3.2.2 defines this behaviour as a SHOULD, so by default it is on. Disabling this will keep subscriptions active on unreliable networks.

*Default value is “1”.*

**Example: Set `timeout_rm_subs` parameter**

```
...
modparam("presence", "timeout_rm_subs", 0)
...
```

#### `refresh_record_route` (int)

If set to 1, the route set stored for a subscription is refreshed from the Record-Route headers of every in-dialog SUBSCRIBE. An in-dialog SUBSCRIBE without Record-Route headers does not change the stored route set.

*Default value is “0”.*

**Example: Set `refresh_record_route` parameter**

```
...
modparam("presence", "refresh_record_route", 1)
...
```

#### `subs_iterative_search` (int)

An in-dialog SUBSCRIBE is first looked up in the subs hash table using hash(to_user@domain). If it is not found there and this parameter is set to 1, every slot is searched by Call-ID and tags, which finds a subscription stored under an initial Request-URI that differs from its To header. The cost is looking into the entire subs hash table for every subscription that does not exist. If set to 0, the SUBSCRIBE gets a 481 reply without that search.

*Default value is “1”.*

**Example: Set `subs_iterative_search` parameter**

```
...
modparam("presence", "subs_iterative_search", 0)
...
```

#### `fetch_rows` (integer)

Number of rows to be loaded in one step from database.

*Default value is 500.*

**Example: Set `fetch_rows` parameter**

```
...
modparam("presence", "fetch_rows", 1000)
...
```

#### `db_table_lock_type` (integer)

Enable (=1) or disable (=0) the Locks for table during a transaction. Locking only the "current" table causes problems with a MySQL-Databases in "DB-Only" mode.

In order to use the Presence-Module in "DB_ONLY"-mode with a MySQL-Backend, set this parameter to "0", otherwise the MySQL-Operations will fail. The Presence-Module will generate a "500 Server error" due to the failed MySQL-queries.

*Default value is 1 (Write Lock for the Tables).*

**Example: Set `db_table_lock_type` parameter**

```
...
modparam("presence", "db_table_lock_type", 0)
...
```

#### `local_log_level` (int)

Control log level for some debug messages inside the module.

*Default value is 2 (L_INFO).*

**Example: Set `local_log_level` parameter**

```
...
modparam("presence", "local_log_level", 3)
...
```

#### `local_log_facility` (int)

Control syslog facility for some debug messages inside the module.

*Default value is taken from the core log_facility configuration parameter.*

**Example: Set `local_log_facility` parameter**

```
...
modparam("presence", "local_log_facility", "LOG_LOCAL3")
...
```

#### `subs_remove_match` (int)

Control how to match the subscriptions to remove from memory. If set to 0, then the match is done on To-Tag (local generated), if set to 1, then the match is done on all dialog attributes (Call-Id, From-Tag, To-Tag).

*Default value is 0.*

**Example: Set `subs_remove_match` parameter**

```
...
modparam("presence", "subs_remove_match", 1)
...
```

#### `xavp_cfg` (str)

The name of the xavp to be used to specify attributes for internal processing of presence module.

Inner attributes inside xavp can be:

- *priority* - integer value to set the priority of the presence document (higher value, higher priority). It can set the order of the aggregated presence documents sent by NOTIFY (first the document with higher priority). If xavp_cfg parameter is set but this attribute is not in the avp, the priority of the presence document is based on timestamp, so newer documents have higher priority.
- *delete_subscription* - integer value to give extra control of deleting the subscription after processing of event_route\[presence:notify-reply\]. If value = 1, it deletes the subscription. If xavp_cfg parameter is set but this attribute is not in the avp, the subscription is not deleted. This does not apply for codes 404, 481 and 408 (when timeout_rm_subs = 1) where subscription is deleted.

Default value is *empty* (not set).

**Example: Set `xavp_cfg` parameter**

```
...
modparam("presence", "xavp_cfg", "pres")
...
if(is_method("PUBLISH")) {
    $xavp(pres=>priority) = 100;
}
...
```

#### `retrieve_order` (int)

If set to 0, presentity records are retrieved by received_time order. If set to 1, presentity records are retrieved by the value of retrieve_order_by parameter.

*Default value is 0.*

**Example: Set `retrieve_order` parameter**

```
...
modparam("presence", "retrieve_order", 1)
...
```

#### `retrieve_order_by` (str)

Used to set the order-by of the db query for fetching the presence records when retrieve_order is set to 1.

*Default value is “priority”.*

**Example: Set `retrieve_order_by` parameter**

```
...
modparam("presence", "retrieve_order_by", "priority, received_time")
...
```

#### `sip_uri_match` (int)

The mode used when comparing uris.

**Possible Values**

- 0 : case sensitive
- 1 : case insensitive

*Default value is “0”.*

**Example: Set `sip_uri_match` parameter**

```
...
modparam("presence", "sip_uri_match", 1)
...
```

#### `enable_dmq` (integer)

If set to 1, will enable DMQ replication of presence data between nodes. Use this instead of a shared DB to share state across a cluster and update local watchers in realtime (subs_db_mode \< 3) or on next notifier run (subs_db_mode = 3).

*If this parameter is enabled, the DMQ module must be loaded first - otherwise, startup will fail.*

*Default value is 0.*

**Example: Set `enable_dmq` parameter**

```
...
modparam("presence", "enable_dmq", 1)
...
```

#### `enable_pres_dmq` (integer)

If set to 1, will enable DMQ replication of presentities.

*Make sure that enable_dmq is set to 1.*

*Default value is 1.*

**Example: Set `enable_pres_dmq` parameter**

```
...
modparam("presence", "enable_pres_dmq", 1)
...
```

#### `enable_pres_sync_dmq` (integer)

If set to 1, will enable initial synchronization of presentities state.

*Make sure that enable_dmq and enable_pres_dmq are set to 1.*

*Default value is 1.*

**Example: Set `enable_pres_sync_dmq` parameter**

```
...
modparam("presence", "enable_pres_sync_dmq", 1)
...
```

#### `enable_subs_dmq` (integer)

If set to 1, will enable DMQ replication of subscriptions.

*Make sure that enable_dmq is set to 1.*

*Default value is 0.*

**Example: Set `enable_subs_dmq` parameter**

```
...
modparam("presence", "enable_subs_dmq", 1)
...
```

#### `enable_subs_sync_dmq` (integer)

If set to 1, will enable initial synchronization of subscriptions state.

*Make sure that enable_dmq and enable_subs_dmq are set to 1.*

*Default value is 1.*

**Example: Set `enable_subs_sync_dmq` parameter**

```
...
modparam("presence", "enable_subs_sync_dmq", 1)
...
```

#### `batch_msg_pres` (integer)

Maximum number of presentities a full DMQ sync puts in one message. Batching is off at 1, the maximum is 150. All DMQ nodes must support batched messages.

*Default value is 1.*

**Example: Set `batch_msg_pres` parameter**

```
...
modparam("presence", "batch_msg_pres", 150)
...
```

#### `batch_msg_subs` (integer)

Maximum number of subscriptions a full DMQ sync puts in one message. Batching is off at 1, the maximum is 150. All DMQ nodes must support batched messages.

*Default value is 1.*

**Example: Set `batch_msg_subs` parameter**

```
...
modparam("presence", "batch_msg_subs", 150)
...
```

#### `batch_msg_size` (integer)

Size in bytes after which a batched full DMQ sync message is sent, even with fewer items than `batch_msg_pres` or `batch_msg_subs`. The maximum is 60000. A batched message can be a few KB larger than this value, and the receiving nodes must accept it: set the core parameters `msg_recv_max_size` and, for TCP, `tcp_rd_buf_size` high enough, for example to 65536.

*Default value is 60000.*

**Example: Set `batch_msg_size` parameter**

```
...
modparam("presence", "batch_msg_size", 60000)
...
```

#### `batch_size` (integer)

Number of messages a full DMQ sync sends before it sleeps `batch_usleep`, between hash table slots. Pacing is off unless both are above 0.

*Default value is 0.*

**Example: Set `batch_size` parameter**

```
...
modparam("presence", "batch_size", 10)
...
```

#### `batch_usleep` (integer)

Microseconds a full DMQ sync sleeps after each `batch_size` messages.

*Default value is 0.*

**Example: Set `batch_usleep` parameter**

```
...
modparam("presence", "batch_usleep", 25000)
...
```

#### `skip_notify_dmq` (integer)

Skip sending Notify messages if presentity was received by DMQ.

*Default value is 0.*

**Example: Set `skip_notify_dmq` parameter**

```
...
modparam("presence", "skip_notify_dmq", 1)
...
```

#### `default_socket` (str)

Default socket name to rewrite socket info in subcription that was received by DMQ.

*By default is not defined. Socket info will be original value from DMQ message.*

**Example: Set `default_socket` parameter**

```
...
modparam("presence", "default_socket", "udp:192.168.0.125:5060")
...
```

#### `pres_subs_mode` (integer)

Allow disabling cloning subscription structure for pv \$subs(...), saving the pkg memory and copy operations for all its fields. If 1 the cloning is done; if 0, no cloning and \$subs(...) returns \$null.

*Default value is 1.*

**Example: Set `pres_subs_mode` parameter**

```
...
modparam("presence", "pres_subs_mode", 0)
...
```

#### `delete_same_subs` (integer)

Enable deleting of subscriptions with the same presence uri and callid.

*Default value is 0 (disabled behavior).*

**Example: Set `delete_same_subs` parameter**

```
...
modparam("presence", "delete_same_subs", 1)
...
```

#### `timer_mode` (integer)

Specify what timer process to be used. If set to 0, the core main timer is used. If set to 1, the core secondary timer is used.

*Default value is 1.*

**Example: Set `timer_mode` parameter**

```
...
modparam("presence", "timer_mode", 0)
...
```

#### `subs_respond_200` (integer)

Specify the response code for accepted SUBSCRIBE requests. If set to 0, "202 Accepted" will be returned (default behaviour till version 5.5). If set to 1, "200 OK" will be returned instead, in conformance to RFC6665, which prohibits 202 responses.

*Default value is 1.*

**Example: Set `subs_respond_200` parameter**

```
...
modparam("presence", "subs_respond_200", 0)
...
```

#### `dmq_peer_id` (string)

The DMQ peer identifier for presence replication. This allows customizing the peer name used in DMQ communication, which can be useful to avoid compatibility conflicts, and for a better partitioning.

*Default value is “presence”.*

**Example: Set `dmq_peer_id` parameter**

```
...
modparam("presence", "dmq_peer_id", "presence_6.1.1")
...
```

### Functions

#### `handle_publish([sender_uri])`

Handles PUBLISH requests by storing and updating published information in memory cache and database, then calls functions to send NOTIFY messages when changes in the published information occur. It takes one argument -\> sender_uri. The parameter was added for enabling BLA implementation. If present, notification of a change in published state is not sent to the respective uri even though a subscription exists. It should be taken from the Sender header. It was left at the decision of the administrator whether or not to transmit the content of this header as parameter for handle_publish, to prevent security problems.

This function can be used from REQUEST_ROUTE.

*Return code:*

- *1 - if success*.
- *-1 - if error*.

The module sends an appropriate stateless reply in all cases.

**Example: `handle_publish` usage**

```
...
    if(is_method("PUBLISH"))
    {
        if($hdr(Sender)!= NULL)
            handle_publish("$hdr(Sender)");
        else
            handle_publish();
        t_release();
    }
...
```

#### `handle_subscribe([watcher_uri])`

The function which handles SUBSCRIBE requests. It stores or updates information in memory and database and calls functions to send NOTIFY messages when a SUBSCRIBE which initiate a dialog is received.

By default this function uses the From: URI from the SUBSCRIBE request as the Watcher URI. The optional watcher_uri parameter can be used to specify a different Watcher URI, possibly taken from a SIP header like P-Asserted-Identity:.

This function can be used from REQUEST_ROUTE.

*Return code:*

- *1 - if success*.
- *-1 - if error*.

The module sends an appropriate stateless reply in all cases.

**Example: `handle_subscribe` usage**

```
...
if(method=="SUBSCRIBE")
    handle_subscribe();
...
```

#### `pres_auth_status(watcher_uri, presentity_uri)`

The function checks if watcher URI is authorized to subscribe event 'presence' of presentity URI. Both watcher_uri and presentity_uri can be static strings or contain pseudo variables.

The function returns ACTIVE_STATUS, if subscription is allowed, and PENDING_STATUS, TERMINATED_STATUS, or WAITING_STATUS otherwise. See presence/subscribe.h for the corresponding integer codes. In case of error, function returns -1.

This function can be used from REQUEST_ROUTE.

**Example: `pres_auth_status` usage**

```
...
if (method=="MESSAGE") {
    pres_auth_status("$fu", $ru");
    if ($retcode == 1) {
        t_relay();
    } else {
        send_reply("403", "Forbidden");
    }
}
...
```

#### `pres_has_subscribers(presentity_uri, event)`

Allows to check if presentity has any subscribers of event.

This function can be used from ANY_ROUTE.

**Example: `pres_has_subscribers` usage**

```
...
if(pres_has_subscribers($var(uri), "message-summary"))
    # do something...;
...
```

#### `pres_refresh_watchers(uri, event, type[, file_uri, filename])`

The function can be used in configuration to trigger notifies to watchers if a change in watchers authorization or in published state occurred (i.e., updates of xcap documents).

Parameters:

- uri - the uri of the user who made the change and whose watchers should be informed.

- event - the event package.

- type - it distinguishes between the three different types of events that can trigger the refresh, depending on its value:

  - 0 - a change in watchers authentication.
  - 1 - a statical update in published state through direct update in db table.
  - 2 - a statical update in published state by modifying the pidf manipulation document.

- file_uri - the uri of the pidf-manipulation file on the XCAP server (only used for type 2).

- filename - the name of the pidf-manipulation file on the XCAP server (only used for type 2).

This function can be used from ANY_ROUTE.

**Example: `pres_refresh_watchers` usage**

```
...
pres_refresh_watchers("sip:test@kamailio.org", "presence", 1);
...
```

#### `pres_update_watchers(uri, event)`

The function can be used in configuration to trigger updates to watchers status if a change in watchers authorization state occurred (i.e., updates of xcap documents change state from pending to active).

Parameters:

- uri - the uri of the user who made the change and whose watchers should be informed. Can be PV.
- event - the event package (e.g., presence).

This function can be used from ANY_ROUTE.

**Example: `pres_update_watchers` usage**

```
...
pres_update_watchers("sip:test@kamailio.org", "presence");
...
```

### Statistics

#### `subscriptions`

Number of subscriptions in the in-memory subscriptions table (`subs_db_mode` other than 3).

#### `presentities`

Number of presentity records in the in-memory presentity table (`publ_cache` 2).

### RPC Commands

#### presence.cleanup

Manually triggers the cleanup functions for the active_watchers, presentity, and watchers tables. Useful if you have set `clean_period` and/or `db_update_period` to zero or less.

Name: *presence.cleanup*

Parameters: *none*

RPC Command Format:

```
...
kamctl rpc presence.cleanup
...
```

#### presence.publish_cache_sync

Synchronize changes made to the presentity table with the publish cache.

Name: *presence.publish_cache_sync*

Parameters: *none*

RPC Command Format:

```
...
kamctl rpc presence.publish_cache_sync
...
```

#### presence.refreshWatchers

Triggers sending Notify messages to watchers if a change in watchers authorization or in published state occurred.

Name: *presence.refreshWatchers*

Parameters:

- uri - the uri of the user who made the change and whose watchers should be informed

- event - the event package.

- type - it distinguishes between the three different types of events that can trigger the refresh, depending on its value:

  - 0 - a change in watchers authentication.
  - 1 - a statical update in published state through direct update in db table.
  - 2 - a statical update in published state by modifying the pidf manipulation document.

- file_uri - the uri of the pidf-manipulation file on the XCAP server (only used for type 2).

- filename - the name of the pidf-manipulation file on the XCAP server (only used for type 2).

RPC Command Format:

```
...
kamctl rpc presence.refreshWatchers sip:test@kamailio.org presence 1
...
```

#### presence.updateWatchers

Manually triggers updates to watchers (for example, after the contents of XCAP docs has been updated).

Name: *presence.updateWatchers*

Parameters:

- uri - the uri of the user who made the changes and whose watchers should be updated.
- event - the event package (e.g. presence).

RPC Command Format:

```
...
kamctl rpc presence.updateWatchers sip:alice@domain.com presence
...
```

#### presence.presentity_list

List the presentity records stored in memory.

Name: *presence.presentity_list*

Parameters:

- mode - (optional) it can be 'full' to print all the fields of presentity record. If missing, only a selected set of fields are printed in the response.

RPC Command Format:

```
...
kamctl rpc presence.presentity_list
kamctl rpc presence.presentity_list full
...
```

#### presence.presentity_show

Return the presentity records stored in memory by filtering with username and/or domain.

Name: *presence.presentity_show*

Parameters:

- mode - it can be 'basic' or 'full' to print a selection or all the fields of presentity record.
- user - username to match presentity records, use '\*' to match any username.
- domain - the value to match the domain of the presentity records, use '\*' to match any domain.

RPC Command Format:

```
...
kamctl rpc presence.presentity_show basic alice sipserver.com
kamctl rpc presence.presentity_show full * sipserver.com
...
```

#### presence.watcher_list

Return the watcher records for a specific presentity uri.

Name: *presence.watcher_list*

Parameters:

- mode - it can be 'basic' or 'full' to print a selection or all the fields of watcher record.
- uri - the presentity uri.

RPC Command Format:

```
...
kamctl rpc presence.watcher_list basic sip:alice@sipserver.com
...
```

### Exported Variables

#### `$subs(attr)`

Access the attributes of handled subscription. It must be used after a successful call of “handle_subscription()” or in the following events.

- *tm:local-request* - before notify is sent
- *presence:notify-reply* - after notify is sent

The “attr” can be:

- *uri* - subscription presentity uri
- *pres_uri* - alias for presentity uri
- *to_user*
- *to_domain*
- *from_user*
- *from_domain*
- *watcher_username*
- *watcher_domain*
- *event*
- *event_id*
- *to_tag*
- *from_tag*
- *callid*
- *remote_cseq*
- *local_cseq*
- *contact*
- *local_contact*
- *record_route*
- *expires*
- *status*
- *reason*
- *version*
- *flags*
- *user_agent*

**Example: `$subs(name)` usage**

```
...
if(handle_subscription())
{
  xlog("presentity=$subs(uri)\n");
}
...
```

#### `$notify_reply(attr)`

Access the reply message received when notifying subscriber. It must be used in the following events.

- *presence:notify-reply* - after notify is sent

The “attr” can be any pseudo var that accesses attributes of msg

**Example: `$notify_reply(name)` usage**

```
...
event_route[presence:notify-reply]
{
  xlog("received message = $notify_reply($mb)\n");
}
...
```

### Events

#### `presence:notify-reply`

Fired after notify reply is received or timeout.

**Example: `$notify_reply(name)` usage**

```
...
event_route[presence:notify-reply]
{
  xlog("received message = $notify_reply($mb)\n");
}
...
```

### Installation

The module requires 3 tables in the Kamailio database: "presentity", "active_watchers" and "watchers". The SQL syntax to create them can be found in presence-create.sql script in the database directories in the kamailio/scripts folder. You can also find the complete database documentation on the project webpage, <https://www.kamailio.org/docs/db-tables/kamailio-db-devel.html>.

### MariaDB 11.6.2 or newer

Since MariaDB 11.6.2 the *innodb_snapshot_isolation* variable is enabled by default (it exists, disabled by default, since 10.6.18, 10.11.8, 11.0.6, 11.1.5, 11.2.4 and 11.4.2). With it enabled, two concurrent requests for the same watcher (e.g., two PUBLISH requests, with `notifier_processes` enabled) can make the presence transaction fail with error 1020 (“Record has changed since last read in table 'active_watchers'”). The whole transaction is rolled back, including the *presentity* update, although the PUBLISH was already answered with 200 OK: the stored state stays old and watchers miss the NOTIFY.

It is recommended to disable the variable for the presence connections, using a dedicated my.cnf group with an *init-command* (see [Reading configuration from my.cnf](https://www.kamailio.org/docs/modules/devel/modules/db_mysql.html#db_mysql.r.my_cnf) in the *db_mysql* module documentation). Use it only with servers that have this variable, otherwise the connection fails.

**Example: Disable innodb_snapshot_isolation for presence**

```
...
# my.cnf
[kamailio-presence]
user = kamailiouser
password = kamailiopass
host = localhost
database = kamailio
init-command = SET SESSION innodb_snapshot_isolation=OFF

# kamailio.cfg
modparam("presence", "db_url", "mysql://[kamailio-presence]/kamailio")
...
```

## Developer Guide

The module provides the following functions that can be used in other Kamailio modules.

### `bind_presence(presence_api_t* api)`

This function binds the presence modules and fills the structure with one exported function -\> add_event, which when called adds a new event to be handled by presence.

**Example: `presence_api_t` structure**

```
...
typedef struct presence_api {
    add_event_t add_event;
    contains_event_t contains_event;
    search_event_t search_event;
    get_event_list_t get_event_list;

    update_watchers_t update_watchers_status;

    /* subs hash table handling functions */
    new_shtable_t new_shtable;
    destroy_shtable_t destroy_shtable;
    insert_shtable_t insert_shtable;
    search_shtable_t search_shtable;
    delete_shtable_t delete_shtable;
    update_shtable_t update_shtable;
    /* function to duplicate a subs structure*/
    mem_copy_subs_t  mem_copy_subs;
    /* function used for update in database*/
    update_db_subs_t update_db_subs_timer;
    /* function to extract dialog information from a
    SUBSCRIBE message */
    extract_sdialog_info_t extract_sdialog_info;
    /* function to request sphere definition for a presentity */
    pres_get_sphere_t get_sphere;

}presence_api_t;
...
```

### `add_event`

Field type:

```
...
typedef int (*add_event_t)(pres_ev_t* event);
...
```

This function receives as a parameter a structure with event specific information and adds it to presence event list.

The structure received as a parameter:

```
...
typedef struct pres_ev
{
    str name;
    event_t* evp;
    str content_type;
    int default_expires;
    int type;
    int etag_not_new;
    /*
     *  0 - the standard mechanism (allocating new etag
            for each Publish)
     *  1 - allocating an etag only
            for an initial Publish
    */
    int req_auth;
    get_rules_doc_t* get_rules_doc;
    apply_auth_t*  apply_auth_nbody;
    is_allowed_t*  get_auth_status;

    /* an agg_body_t function should be registered
     * if the event permits having multiple published
     * states and requires an aggregation of the information
     * otherwise, this field should be NULL and the last
     * published state is taken when constructing Notify msg
     */
    agg_nbody_t* agg_nbody;
    publ_handling_t  * evs_publ_handl;
    subs_handling_t  * evs_subs_handl;
    free_body_t* free_body;
    /* sometimes it is necessary that a module make changes for a body for each
     * active watcher (e.g. setting the "version" parameter in an XML document.
     * If a module registers the aux_body_processing callback, it gets called for
     * each watcher. It either gets the body received by the PUBLISH, or the body
     * generated by the agg_nbody function.
     * The module can decide if it makes a copy of the original body, which is then
     * manipulated, or if it works directly in the original body. If the module makes a
     * copy of the original body, it also has to register the aux_free_body() to
     * free this "per watcher" body.
     */
    aux_body_processing_t* aux_body_processing;
    free_body_t* aux_free_body;
    struct pres_ev* wipeer;
    struct pres_ev* next;

}pres_ev_t;
...
```

### `get_rules_doc`

Filed type:

```
...
typedef int (get_rules_doc_t)(str* user, str* domain, str** rules_doc);
...
```

This function returns the authorization rules document that will be used in obtaining the status of the subscription and processing the notified body. A reference to the document should be put in the auth_rules_doc of the subs_t structure given as a parameter to the functions described below.

### `get_auth_status`

This filed is a function to be called for a subscription request to return the state for that subscription according to authorization rules. In the auth_rules_doc field of the subs_t structure received as a parameter should contain the rules document of the presentity in case, if it exists.

It is called only if the req_auth field is not 0.

Filed type:

```
...
typedef int (is_allowed_t)(struct subscription* subs);
...
```

### `apply_auth_nbody`

This parameter should be a function to be called for an event that requires authorization, when constructing final body. The authorization document is taken from the auth_rules_doc field of the subs_t structure given as a parameter. It is called only if the req_auth field is not 0.

Filed type:

```
...
typedef int (apply_auth_t)(str* , struct subscription*, str** );
...
```

### `agg_nbody`

If present, this field marks that the events requires aggregation of states. This function receives a body array and should return the final body. If not present, it is considered that the event does not require aggregation and the most recent published information is used when constructing Notifies.

Filed type:

```
...
typedef str* (agg_nbody_t)(str* pres_user, str* pres_domain,
str** body_array, int n, int off_index);
..
```

### `free_body`

This field must be field in if subsequent processing is performed on the info from database before being inserted in Notify message body(if agg_nbody or apply_auth_nbody fields are filled in). It should match the allocation function used when processing the body.

Filed type:

```
...
typedef void(free_body_t)(char* body);
..
```

### `aux_body_processing`

This field must be set if the module needs to manipulate the NOTIFY body for each watcher. E.g. if the XML body includes a 'version' parameter which will be increased for each NOTIFY, on a "per watcher" basis. The module can either allocate a new buffer for the new body and return it (aux_free_body function must be set too) or it manipulates the original body directly and returns NULL.

Filed type:

```
...
typedef str* (aux_body_processing_t)(struct subscription *subs, str* body);
..
```

### `aux_free_body`

This field must be set if the module registers the aux_body_processing function and allocates memory for the new modified body. Then, this function will be used to free the pointer returned by the aux_body_processing function. If the module does use the aux_body_processing, but does not allocate new memory, but manipulates directly the original body buffer, then the aux_body_processing must return NULL and this field should not be set.

Filed type:

```
...
typedef void(free_body_t)(char* body);
..
```

### `evs_publ_handl`

This function is called when handling Publish requests. Most contain body correctness check.

```
...
typedef int (publ_handling_t)(struct sip_msg*);
..
```

### `evs_subs_handl`

It is not compulsory. Should contain event specific handling for Subscription requests.

Filed type:

```
...
typedef int (subs_handling_t)(struct sip_msg*);
..
```

### `contains_event`

Field type:

```
..
typedef pres_ev_t* (*contains_event_t)(str* name,
event_t* parsed_event);
...
```

The function parses the event name received as a parameter and searches the result in the list. It returns the found event or NULL, if not found. If the second argument is an allocated event_t\* structure it fills it with the result of the parsing.

### `get_event_list`

Field type:

```
...
typedef int (*get_event_list_t) (str** ev_list);
...
```

This function returns a string representation of the events registered in presence module (used for Allowed-Events header).

### `update_watchers_status`

Field type:

```
...
typedef int (*update_watchers_t)(str pres_uri, pres_ev_t* ev,
str* rules_doc);
...
```

This function is an external command that can be used to announce a change in authorization rules for a presentity. It updates the stored status and sends a Notify to the watchers whose status has changes. (used by presence_xml module when notified through an RPC command of a change in an xcap document).

### `get_sphere`

Field type:

```
...
typedef char* (*pres_get_sphere_t)(str* pres_uri);
...
```

This function searches for a sphere definition in the published information if this has type RPID. If not found returns NULL. (the return value is allocated in private memory and should be freed)

### `get_presentity`

Field type:

```
...
typedef str* (*pres_get_presentity_t)(str pres_uri, pres_ev_t *ev, str *etag, str *contact);
...
```

This function returns a pointer to a *str* containing an XML document with all of the matching presentities. If no matching presentities are found the function returns NULL.

The *etag* and *contact* parameters are optional and may be set to NULL. Once you are finished with the presentity document you must call *free_presentity* to free the allocated memory.

### `free_presentity`

Field type:

```
...
typedef void (*pres_free_presentity_t)(str *presentity, pres_ev_t *ev);
...
```

This function frees memory allocated by a call to *get_presentity*. The *ev* parameter MUST point to the same *pres_ev_t* data-structure that was used in the call to *get_presentity*.
