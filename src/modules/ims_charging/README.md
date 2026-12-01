# The IMS Charging Module

**Authors**

- Jason Penton, Smile Communications, <jason.penton@smilecoms.com>
- Carsten Bock, ng-voice GmbH, <carsten@ng-voice.com>
- Carlos Ruiz Diaz, ng-voice GmbH, <carlos@ng-voice.com>

Copyright © 2013 Smile Communications

Copyright © 2013-2017 ng-voice GmbH

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Understanding Charging in the IP-Multimedia-Subsystem (IMS)](#understanding-charging-in-the-ip-multimedia-subsystem-ims)
    - [Offline Charging (Rf)](#offline-charging-rf)
    - [Online Charging (Ro)](#online-charging-ro)
    - [Online Charging (Ro): A practical example](#online-charging-ro-a-practical-example)
  - [Parameters](#parameters)
    - [`hash_size`(int)](#hash_sizeint)
    - [`db_mode` (int)](#db_mode-int)
    - [`db_url` (string)](#db_url-string)
    - [`interim_update_credits`(int)](#interim_update_creditsint)
    - [`timer_buffer`(int)](#timer_bufferint)
    - [`ro_forced_peer`(string)](#ro_forced_peerstring)
    - [`ro_auth_expiry`(integer)](#ro_auth_expiryinteger)
    - [`cdp_event_latency`(integer)](#cdp_event_latencyinteger)
    - [`cdp_event_threshold`(integer)](#cdp_event_thresholdinteger)
    - [`cdp_event_latency_log`(integer)](#cdp_event_latency_loginteger)
    - [`single_ro_session_per_dialog`(integer)](#single_ro_session_per_dialoginteger)
    - [`origin_host`(string)](#origin_hoststring)
    - [`origin_realm`(string)](#origin_realmstring)
    - [`destination_host`(string)](#destination_hoststring)
    - [`destination_realm`(string)](#destination_realmstring)
    - [`service_context_id_root`(string)](#service_context_id_rootstring)
    - [`service_context_id_ext`(string)](#service_context_id_extstring)
    - [`service_context_id_mnc`(string)](#service_context_id_mncstring)
    - [`voice_service_identifier`(string)](#voice_service_identifierstring)
    - [`voice_rating_group`(string)](#voice_rating_groupstring)
    - [`video_service_identifier`(string)](#video_service_identifierstring)
    - [`video_rating_group`(string)](#video_rating_groupstring)
    - [`service_context_id_mcc`(string)](#service_context_id_mccstring)
    - [`service_context_id_release`(string)](#service_context_id_releasestring)
    - [`custom_user_avp` (avp string)](#custom_user_avp-avp-string)
    - [`app_provided_party_avp` (avp string)](#app_provided_party_avp-avp-string)
    - [`vendor_specific_chargeinfo` (int)](#vendor_specific_chargeinfo-int)
    - [`vendor_specific_id` (int)](#vendor_specific_id-int)
    - [`strip_plus_from_e164` (int)](#strip_plus_from_e164-int)
    - [`use_pani_from_term_invite` (int)](#use_pani_from_term_invite-int)
    - [`node_func` (int)](#node_func-int)
  - [Functions](#functions)
    - [`Ro_CCR(route_name, direction, reservation_units, incoming_trunk_id, outgoing_trunk_id)`](#ro_ccrroute_name-direction-reservation_units-incoming_trunk_id-outgoing_trunk_id)
    - [`Ro_set_session_id_avp()`](#ro_set_session_id_avp)
  - [Statistics](#statistics)
    - [Initial CCRs (initial_ccrs)](#initial-ccrs-initial_ccrs)
    - [Interim CCRs (interim_ccrs)](#interim-ccrs-interim_ccrs)
    - [Final CCRs (final_ccrs)](#final-ccrs-final_ccrs)
    - [Successful initial CCRs (successful_initial_ccrs)](#successful-initial-ccrs-successful_initial_ccrs)
    - [Successful interim CCRs (successful_interim_ccrs)](#successful-interim-ccrs-successful_interim_ccrs)
    - [Successful final CCRs (successful_final_ccrs)](#successful-final-ccrs-successful_final_ccrs)
    - [Failed initial CCRs (failed_initial_ccrs)](#failed-initial-ccrs-failed_initial_ccrs)
    - [Failed interim CCRs (failed_interim_ccrs)](#failed-interim-ccrs-failed_interim_ccrs)
    - [Failed final CCRs (failed_final_ccrs)](#failed-final-ccrs-failed_final_ccrs)
    - [CCRs average response time (ccr_avg_response_time)](#ccrs-average-response-time-ccr_avg_response_time)
    - [CCRs responses time (ccr_responses_time)](#ccrs-responses-time-ccr_responses_time)
    - [CCRs requests, which ended with a timeout (ccr_timeouts)](#ccrs-requests-which-ended-with-a-timeout-ccr_timeouts)
    - [Billed seconds (billed_secs)](#billed-seconds-billed_secs)
    - [Killed calls (killed_calls)](#killed-calls-killed_calls)

## Admin Guide

### Overview

This module contains all methods related to the IMS charging control functions performed by a network element (e.g. a S-CSCF) over the Ro interface. This module is dependent on the CDP (C Diameter Peer) modules for communicating with a Charging-Server as specified in 3GPP specification TS xx.xxx.

Please also refer to RFC 4006 (Diameter Credit-Control Application)

### Dependencies

#### Kamailio Modules

The Following modules must be loaded before this module:

- ims_dialog
- TM - Transaction Manager
- CDP - C Diameter Peer
- CDP_AVP - CDP AVP Applications

#### External Libraries or Applications

This module requires the internal IMS library.

### Understanding Charging in the IP-Multimedia-Subsystem (IMS)

Before each service usage, the charging system must be asked for permission (credit authorization). The charging server must make a decision: Either authorize or deny the session. For postpaid scenarios this is fairly easy: The charging-server only needs to collect the usage data for processing it at the end of the month. As no realtime account updating is needed, this is often called "offline-charging". For prepaid scenarios the charging server needs to know the user's account balance and it will need to update the account in real-time. This is often referred to as "online-charging".

Question: What is the double of the Radius? Answer: It's the Diameter!

As quite often, we use the Diameter-Protocol to do the Charging in the IMS. And as quite often, IMS uses a huge bunch of acronyms to describe the different interfaces: We call the diameter-interface for offline-charging the "Rf"-interface and the interface for online charging the "Ro"-interface.

Each system, that needs this credit authorization, have to be equipped with a proper charging trigger, a so-called charging-trigger-function (CTF) in order to communicate with the charging-server (also called charging-function):

![](doc/images/charging1.png)

#### Offline Charging (Rf)

For the offline charging (Rf), we have the following two diameter-messages:

- ACR - Accounting Request
- ACA - Accounting Answer

Each request can have the following Accounting-Record-Type:

- START_RECORD - used to start an accounting session, typically when the application receives a SIP 200 OK acknowledging an initial SIP INVITE.
- INTERIM_RECORD - used to update a session, for example, in the case of SIP RE-INVITE and/or UPDATE in the current SIP dialog.
- STOP_RECORD - used to stop an accounting session, for example, when the application receives a SIP BYE message.
- EVENT_RECORD - used for event-based accounting, e.g. a short message or similar

#### Online Charging (Ro)

For online charging (Ro), this get's a little bit more complicated. The charging function needs to perform credit control before allowing resource usage. The prepaid subscriber needs to exist in the charging-server and all activities must be monitored by the charging-server. We must distinguish between the following two cases:

- Direct debiting - the amount is immediately deducted from the user's account in one single transaction. This could be for example a SMS or the ordering of a movie in case of Video-on-Demand.
- Unit reservation - an amount is reserved by the charging-server. This is done, because the charging-server does not know yet, how many units are needed to provide the service. During the session, the used amount may be deducted and more units can be requested; at the end of the session the used sessions are reported in the final request. These sessions could be typically a voice- or video-call or a Pay-TV session, if you pay per usage.

As a result, we have the following three scenarios:

- Immediate Event Charging (IEC) - used for simple Event-based charging
- Event Charging with Unit Reservation (ECUR) (of type Event-based charging)
- Session Charging with Unit Reservation (SCUR) (of type Session-based charging)

#### Online Charging (Ro): A practical example

But how does it look in reality? Let us make a more practical example:

Let us assume we have a subscriber, who has sufficient credit for 75 seconds of talking. The subscriber initiates a call; as we do not know, how long the call will take, we start with requesting credit for 30 seconds (CCR-Request, we could request any duration, e.g. 2 hours, but it would probably block other calls if we reserve all the required credit).

The call proceeds, so after 30 seconds we send another CCR-Request with the indication that we used the reserved 30 seconds and that we request another 30 seconds. We reduce the account of the subscriber by 30 seconds, so he has a credit of 45 seconds. Since 45 seconds is more than the requested 30 seconds, this second request can also easily be accepted and another 30 seconds can be granted. After this request, the account is at 45 seconds and we still (or again) have 30 seconds reserved.

Meanwhile the subscriber initiates a second call. We try to request again 30 seconds from the charging-server, but as our account is at 45 seconds of speaking time and since we reserved another 30 seconds for the first call, we can only grant 15 seconds for the second call. The last 15 seconds are now reserved for this subscriber; we have 45 seconds on the account of which 45 seconds are reserved.

Now the first call gets terminated: We only used 20 seconds from the granted 30 seconds. So we decrease the account of the subscriber by 20 seconds and we reduce the amount of reserved units by 30. We have 25 seconds in the account and we have still reserved 15 seconds for the second call.

As the second call is still proceeding, we will try to request another 30 seconds and we indicate, that we used the granted 15 seconds. The account is deducted by 15 seconds (the used units) and we can grant another 10 seconds for the second call, as this is the remains on the account.

After 10 seconds, no more units can be granted, so the call is teared down.

The following diagram is a graphical representation of the above example:

![](doc/images/charging2.png)

### Parameters

#### `hash_size`(int)

The size of the hash table internally used to keep the Diameter-Ro-Session. A larger table is much faster but consumes more memory. The hash size must be a power of two number.

IMPORTANT: If Ro-Session's information should be stored in a database, a constant hash_size should be used, otherwise the restoring process will not take place. If you really want to modify the hash_size you must delete all table's rows before restarting the server.

*Default value is 4096.*

**Example: `hash_size`parameter usage**

```
...
modparam("ims_charging", "hash_size", 1024)
...
```

#### `db_mode` (int)

Should a database be used to store dialog information.

Available database modes: 0 for no database, 1 for real-time mode and 2 for shutdown mode.

*Default value is 0 - no database is used.*

**Example: `db_mode`parameter usage**

```
...
modparam("ims_charging", "db_mode", 0)
...
```

#### `db_url` (string)

*Default value is “mysql://kamailio:kamailiorw@localhost/kamailio”*

**Example: `db_url`parameter usage**

```
...
modparam("ims_charging", "db_url", "dbdriver://username:password@dbhost/dbname")
...
```

#### `interim_update_credits`(int)

How much credit should be requested interim request? At the start of the call, we request the amount of seconds as per Command. For each interim request, we would request credit for "interim_update_credits".

*Default value is 30.*

**Example: `interim_update_credits`parameter usage**

```
...
modparam("ims_charging", "interim_update_credits", 600)
...
```

#### `timer_buffer`(int)

How many seconds before expiry of our credit should we request more credit?

*Default value is 8.*

**Example: `timer_buffer`parameter usage**

```
...
modparam("ims_charging", "timer_buffer", 10)
...
```

#### `ro_forced_peer`(string)

FQDN of Diameter Peer (OCS) to use for communication (CCR). If you use this, the routing defined in your diameter xml configuration file (CDP) will be ignored and as a result you will lose the benefits of load balancing and failover.

*Default value is ''.*

**Example: `ro_forced_peer`parameter usage**

```
...
modparam("ims_charging", "ro_forced_peer", "ocs.ims.smilecoms.com")
...
```

#### `ro_auth_expiry`(integer)

This is the expiry length in seconds of the initiated Diameter sessions.

*Default value is 7200.*

**Example: `ro_auth_expiry`parameter usage**

```
...
modparam("ims_charging", "ro_auth_expiry", 14400)
...
```

#### `cdp_event_latency`(integer)

This is a flag to determine whether or slow CDP responses should be reported in the log file. 1 is enabled and 0 is disabled.

*Default value is 1.*

**Example: `cdp_event_latency`parameter usage**

```
...
modparam("ims_charging", "cdp_event_latency", 1)
...
```

#### `cdp_event_threshold`(integer)

This time in milliseconds is the limit we should report a CDP response as slow. i.e. if a CDP response exceeds this limit it will be reported in the log file. This is only relevant is cdp_event_latency is enabled (set to 0).

*Default value is 500.*

**Example: `cdp_event_threshold`parameter usage**

```
...
modparam("ims_charging", "cdp_event_threshold", 500)
...
```

#### `cdp_event_latency_log`(integer)

This time log level at which we should report slow CDP responses. 0 is ERROR, 1 is WARN, 2 is INFO and 3 is DEBUG. This is only relevant is cdp_event_latency is enabled (set to 0)

*Default value is 0.*

**Example: `cdp_event_latency_log`parameter usage**

```
...
modparam("ims_charging", "cdp_event_latency_log", 1)
...
```

#### `single_ro_session_per_dialog`(integer)

This tells the module whether it should do a single ro session per dialog no matter how many times Ro_send_CCR is called from the config file or initiate an ro session each time Ro_send_CCR is called. It is useful for IMS charging where you might want to charge for on-net originating and off-net originating calls but always have only a single ro session.

*Default value is 0.*

**Example: `single_ro_session_per_dialog`parameter usage**

```
...
modparam("ims_charging", "single_ro_session_per_dialog", 1)
...
```

#### `origin_host`(string)

Origin host to be used in Diameter messages to charging-server.

*Default value is "".*

**Example: `origin_host`parameter usage**

```
...
modparam("ims_charging", "origin_host", "scscf.kamailio-ims.org")
...
```

#### `origin_realm`(string)

Origin Realm to be used in Diameter messages to charging-server.

*Default value is "".*

**Example: `origin_realm`parameter usage**

```
...
modparam("ims_charging", "origin_realm", "kamailio-ims.org")
...
```

#### `destination_host`(string)

Destination host to be used in Diameter messages to charging-server.

*Default value is "".*

**Example: `destination_host`parameter usage**

```
...
modparam("ims_charging", "destination_host", "ocs.kamailio-ims.org")
...
```

#### `destination_realm`(string)

Destination realm to be used in Diameter messages to charging-server.

*Default value is "".*

**Example: `destination_realm`parameter usage**

```
...
modparam("ims_charging", "destination_realm", "kamailio-ims.org")
...
```

#### `service_context_id_root`(string)

This defines a root-element of the Service-Context-Id AVP used in the diameter-message

The Service-Context-Id AVP is of type UTF8String (AVP Code 461) and contains a unique identifier of the Diameter credit-control service specific document that applies to the request (as defined in section RFC 4006 4.1.2). This is an identifier allocated by the service provider, by the service element manufacturer, or by a standardization body, and MUST uniquely identify a given Diameter credit-control service specific document. The format of the Service-Context-Id is:

```
"service-context" "@" "domain" service-context = Token
```

The Token is an arbitrary string of characters and digits.

'domain' represents the entity that allocated the Service-Context-Id. It can be ietf.org, 3gpp.org, etc., if the identifier is allocated by a standardization body, or it can be the FQDN of the service provider (e.g., provider.example.com) or of the vendor (e.g., vendor.example.com) if the identifier is allocated by a private entity.

Service-specific documents that are for private use only (i.e., to one provider's own use, where no interoperability is deemed useful) may define private identifiers without need of coordination. However, when interoperability is wanted, coordination of the identifiers via, for example, publication of an informational RFC is RECOMMENDED in order to make Service-Context-Id globally available.

*Default value is "32260@3gpp.org".*

**Example: `service_context_id_root`parameter usage**

```
...
modparam("ims_charging", "service_context_id_root", "calls@kamailio-ims.org")
...
```

#### `service_context_id_ext`(string)

This defines the extension of the Service-Context-Id AVP used in the diameter-message.

*Default value is "ext".*

**Example: `service_context_id_ext`parameter usage**

```
...
modparam("ims_charging", "service_context_id_ext", "ext2")
...
```

#### `service_context_id_mnc`(string)

This defines Mobile-Network-Code (MNC) of the Service-Context-Id AVP used in the diameter-message.

*Default value is "01".*

**Example: `service_context_id_mnc`parameter usage**

```
...
modparam("ims_charging", "service_context_id_mnc", "42")
...
```

#### `voice_service_identifier`(string)

This defines the service identifier to be used for charging voice.

*Default value is "1000".*

**Example: `voice_service_identifier`parameter usage**

```
...
modparam("ims_charging", "voice_service_identifier", "1000")
...
```

#### `voice_rating_group`(string)

This defines the rating group to be used for charging voice.

*Default value is "100".*

**Example: `voice_rating_group`parameter usage**

```
...
modparam("ims_charging", "voice_rating_group", "100")
...
```

#### `video_service_identifier`(string)

This defines the service identifier to be used for charging video.

*Default value is "1001".*

**Example: `video_service_identifier`parameter usage**

```
...
modparam("ims_charging", "video_service_identifier", "1000")
...
```

#### `video_rating_group`(string)

This defines the rating group to be used for charging video.

*Default value is "200".*

**Example: `video_rating_group`parameter usage**

```
...
modparam("ims_charging", "video_rating_group", "100")
...
```

#### `service_context_id_mcc`(string)

This defines Mobile-Country-Code (MCC) of the Service-Context-Id AVP used in the diameter-message.

see https://en.wikipedia.org/wiki/Mobile_country_code\_(MCC) for details.

*Default value is "001".*

**Example: `service_context_id_mcc`parameter usage**

```
...
modparam("ims_charging", "service_context_id_mcc", "262")
...
```

#### `service_context_id_release`(string)

This defines Release of the Service-Context-Id AVP used in the diameter-message.

*Default value is "8" (Release 8).*

**Example: `service_context_id_release`parameter usage**

```
...
modparam("ims_charging", "service_context_id_release", "262")
...
```

#### `custom_user_avp` (avp string)

When this parameter is set and the contents of the AVP is not empty, the User-AVP in the Ro-Charging-Request will be based on the this parameter rather than on the P-Asserted or From-Header.

This parameter allows you to set up an AVP with which you can customise the user to be used in the Diameter-Request.

*Default value: if not set, P-Asserted-Identity with a fallback to the From-Header is used.*

**Example: `custom_user_avp`parameter usage**

```
...
modparam("ims_charging", "custom_user_avp", "$avp(from_user)")
...
```

#### `app_provided_party_avp` (avp string)

When this parameter is set and the contents of the AVP is not empty, an Application-Provided-Called Party-Address AVP will be addedd to charging related requests. This is required for special cases e.g. related to roaming for some diameter server.

*Default value: if not set, the Application-Provided-Called-Party-Address AVP will be not set.*

**Example: `app_provided_party_avp`parameter usage**

```
...
modparam("ims_charging", "app_provided_party_avp", "$avp(app_user)")
...
```

#### `vendor_specific_chargeinfo` (int)

This parameter can be used to activate or deactivate the addition of Vendor-Specific-Termination-Clause and Vendor-Specific-Termination-Reason AVPs to the requests. To activate set this parameter to 1.

*Default value is "0" (deactivated).*

**Example: `vendor_specific_chargeinfo`parameter usage**

```
...
modparam("ims_charging", "vendor_specific_chargeinfo", 1)
...
```

#### `vendor_specific_id` (int)

To set the ID of the Vendor-Specific information, not implemented right now.

*Default value is "10".*

**Example: `vendor_specific_id`parameter usage**

```
...
modparam("ims_charging", "vendor_specific_id", 10)
...
```

#### `strip_plus_from_e164` (int)

Strip + from subscription id when E.164 format is used. This is according to spec, but this parameter is to keep existing behavior as the default.

*Default value is 0.*

**Example: `strip_plus_from_e164`parameter usage**

```
...
modparam("ims_charging", "strip_plus_from_e164", 1)
...
```

#### `use_pani_from_term_invite` (int)

P-Access-Network-Info is normally relevant for the "orig" scenario where it's extracted from INVITE. This setting instruct Kamailio to include it in "term" scenario too, where it might have been added to the INVITE based on info from a REGISTER. Normally used to start a charging session when the user is roaming.

*Default value is 0.*

**Example: `use_pani_from_term_invite`parameter usage**

```
...
modparam("ims_charging", "use_pani_from_term_invite", 1)
...
```

#### `node_func` (int)

Defines what should be sent as Node-Functionality (862) in the Diameter Ro request. Possible values are: 0 (S-CSCF), 1 (P-CSCF), 2 (I-CSCF), 3 (MRFC), 4 (MGCF), 5 (BFCF) or 6 (AS)

*Default value is 0 (S-CSCF).*

**Example: `node_func`parameter usage**

```
...
modparam("ims_charging", "node_func", 1)
...
```

### Functions

#### `Ro_CCR(route_name, direction, reservation_units, incoming_trunk_id, outgoing_trunk_id)`

Perform a CCR on Diameter Ro interface for Charging

Meaning of the parameters is as follows:

- *route_name* route to be executed upon reception of charging requests
- *direction* "orig"inating or "term"inating
- *reservation_units* how many units (at the moment seconds) should be reserved at the moment.
- *incoming_trunk_id* Identifies the trunk group from which this originates.
- *outgoing_trunk_id* Identifies the trunk group where this will be terminated.

This function can be used from REQUEST_ROUTE.

This method is executed asynchronously. See example on how to retrieve return value.

**Example: Ro_CCR**

```
...
  xlog("L_DBG","Sending initial CCR Request for call\n");
    Ro_CCR("RO_ASYNC_TERM_REPLY", "term", 30, "1", "1");
}

route[CHARGING_CCR_REPLY]
  xlog("L_DBG","cca_return code is $avp(s:cca_return_code)\n");
  switch ($avp(s:cca_return_code)) {
    case 1: #success
        xlog("L_DBG", "CCR success - will route message\n");
        route(Finalize_Orig);
        break;
    case -1: #failure
        xlog("L_ERR", "CCR failure - error response sent from module\n");
        sl_send_reply("402","Payment required");
        break;
    case -2: #error
        xlog("L_ERR", "CCR error - error response sent from module\n");
        sl_send_reply("500", "Charging Error");
        break;
    default:
        xlog("L_ERR", "Unknown return code from CCR: [$avp(s:cca_return_code)] \n");
        break;
  }
  exit;
  }
...
```

#### `Ro_set_session_id_avp()`

Sets the Ro session ID to an AVP for use in the config file

This function can be used from REQUEST_ROUTE or ONREPLY_ROUTE.

**Example: Ro_set_session_id_avp**

```
...
            Ro_set_session_id_avp();
            xlog("L_DBG","Ro session AVP has been set: $avp(ro_session_id)\n");
...
```

### Statistics

#### Initial CCRs (initial_ccrs)

The number of initial CCRs, i.e., the CCRs that were sent for the initial INVITEs.

#### Interim CCRs (interim_ccrs)

The number of CCRs sent within established sessions.

#### Final CCRs (final_ccrs)

The number of CCRs sent to terminate a session.

#### Successful initial CCRs (successful_initial_ccrs)

Initial CCRs that ended with DIAMETER_SUCCESS response code.

#### Successful interim CCRs (successful_interim_ccrs)

Interim CCRs that ended with DIAMETER_SUCCESS response code.

#### Successful final CCRs (successful_final_ccrs)

Final CCRs that ended with DIAMETER_SUCCESS response code.

#### Failed initial CCRs (failed_initial_ccrs)

Initial CCRs that ended with no DIAMETER_SUCCESS response or with some other error during processing.

#### Failed interim CCRs (failed_interim_ccrs)

Interim CCRs that ended with no DIAMETER_SUCCESS response or with some other error during processing.

#### Failed final CCRs (failed_final_ccrs)

Final CCRs that ended with no DIAMETER_SUCCESS response or with some other error during processing.

#### CCRs average response time (ccr_avg_response_time)

Average CCA arrival time in milliseconds.

#### CCRs responses time (ccr_responses_time)

Total CCA arrival time in milliseconds.

#### CCRs requests, which ended with a timeout (ccr_timeouts)

Number of CCR-Requests, which ran into a timeout.

#### Billed seconds (billed_secs)

Number of seconds billed in total.

#### Killed calls (killed_calls)

Number of calls that were killed by the module: due to lack of credit, because a CCR-Update timed out or failed and the reservation was used up, or because the charging server sent an Abort-Session-Request. A call is counted only if its dialog was actually terminated, so a call is not counted twice.
