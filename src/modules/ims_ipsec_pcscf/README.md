# The IMS IPSec-Registrar Module

**Authors**

- Dragos Vingarzan, FhG Fokus, <Dragos.Vingarzan@fokus.fraunhofer.de>
- Jason Penton, Smile Communications, <jason.penton@smilecoms.com>
- Richard Good, Smile Communications, <richard.good@smilecoms.com>
- Carsten Bock, ng-voice GmbH, <carsten@ng-voice.com>
- Tsvetomir Dimitrov, <tsv.dimitrov@gmail.com>

Copyright © 2007 FhG FOKUS

Copyright © 2012 Smile Communications

Copyright © 2015 ng-voice GmbH

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`ipsec_listen_addr` (string)](#ipsec_listen_addr-string)
    - [`ipsec_listen_addr6` (string)](#ipsec_listen_addr6-string)
    - [`ipsec_client_port` (int)](#ipsec_client_port-int)
    - [`ipsec_server_port` (int)](#ipsec_server_port-int)
    - [`ipsec_listen_name` (string)](#ipsec_listen_name-string)
    - [`ipsec_listen_agname` (string)](#ipsec_listen_agname-string)
    - [`ipsec_max_connections` (int)](#ipsec_max_connections-int)
    - [`ipsec_reuse_server_port` (int)](#ipsec_reuse_server_port-int)
    - [`ipsec_spi_id_start` (int)](#ipsec_spi_id_start-int)
    - [`ipsec_spi_id_range` (int)](#ipsec_spi_id_range-int)
    - [`ipsec_preferred_alg` (string)](#ipsec_preferred_alg-string)
    - [`ipsec_preferred_ealg` (string)](#ipsec_preferred_ealg-string)
  - [Functions](#functions)
    - [`ipsec_create(domain)`](#ipsec_createdomain)
    - [`ipsec_forward(domain, flags)`](#ipsec_forwarddomain-flags)
    - [`ipsec_destroy(domain [, aor])`](#ipsec_destroydomain--aor)
    - [`ipsec_destroy_by_contact(domain, aor, recv_host, recv_port)`](#ipsec_destroy_by_contactdomain-aor-recv_host-recv_port)

## Admin Guide

### Overview

This module contains methods for IPSec initialisation/deinitialisation related for usage of Kamailio as a Proxy-CSCF.

Kamailio process needs specific permssions in order to manage IPSec tunnels, if executed by non-root user be sure to allow needed capabilities.

**Example: Systemd override configuration**

```
[Service]
AmbientCapabilities=CAP_NET_ADMIN CAP_NET_RAW
```

Supported algorithms (3GPP TS 33.203), as alg/ealg pairs from the Security-Client header:

- *hmac-md5-96* or *hmac-sha-1-96* with *aes-cbc*, *des-ede3-cbc* or *null*.
- *null* with *aes-gcm* (RFC 4106, kernel algorithm rfc4106(gcm(aes))).
- *aes-gmac* with *null* (RFC 4543, kernel algorithm rfc4543(gcm(aes))).

For aes-gcm and aes-gmac the 128 bit key is CK, respectively IK, and the salt is derived from CK and IK as specified in TS 33.203 Annex I. The kernel must provide the gcm crypto module.

When ims_usrloc_pcscf writes its contacts through to the database and preloads them (db_mode 1), the IPSec tunnels survive a P-CSCF restart along with the registrations: the SAs and policies are not flushed at startup and shutdown, a tunnel still installed in the network namespace is taken over as it is, one that is missing - all of them after a restart into a new namespace - is installed again from the contact's security parameters, their SPI pairs are marked used, and SAs and policies no preloaded contact accounts for are removed. The UEs keep their registrations and tunnels across the restart. This needs the same ipsec_listen_addr as before the restart: the UE's SAs are bound to it. The restore runs in the first SIP worker, and the others must only be started once it is done: the module refuses to start unless the core parameter wait_worker1_mode is set to 1 and wait_worker1_time is at least 60000000 (60 seconds, in microseconds). With any other db_mode the SAs and policies are flushed at startup and shutdown.

### Dependencies

#### Kamailio Modules

The Following modules must be loaded before this module:

- Usrloc PCSCF
- TM

#### External Libraries or Applications

This module requires the internal IMS library and libmnl for operating with netlink sockets.

### Parameters

#### `ipsec_listen_addr` (string)

IP address which the Proxy-CSCF will use for incoming/outgoing SIP traffic over IPSec.

*Default value is empty string (null) - IPv4 listen interface will not be added*

**Example: `ipsec_listen_addr` parameter usage**

```
...
modparam("ims_ipsec_pcscf", "ipsec_listen_addr", "")
...
```

#### `ipsec_listen_addr6` (string)

IPv6 address which the Proxy-CSCF will use for incoming/outgoing SIP traffic over IPSec.

*Default value is empty string (null) - IPv6 listen interface will not be added*

**Example: `ipsec_listen_addr6` parameter usage**

```
...
modparam("ims_ipsec_pcscf", "ipsec_listen_addr6", "")
...
```

#### `ipsec_client_port` (int)

Port number which will be bound for incoming (server) IPSec traffic.

*Default value is 5062.*

**Example: `ipsec_client_port` parameter usage**

```
...
modparam("ims_ipsec_pcscf", "ipsec_client_port", 5062)
...
```

#### `ipsec_server_port` (int)

Port number which will be bound for incoming (server) IPSec traffic.

*Default value is 5063.*

**Example: `ipsec_server_port` parameter usage**

```
...
modparam("ims_ipsec_pcscf", "ipsec_server_port", 5063)
...
```

#### `ipsec_listen_name` (string)

Set a common prefix to build listen socket names. Default value: not set.

**Example: `ipsec_listen_name` parameter usage**

```
...
modparam("ims_ipsec_pcscf", "ipsec_listen_name", "ims")
...
```

#### `ipsec_listen_agname` (string)

Set async (action) workers group name for udp sockets for multi-threaded reading. Default value: not set.

**Example: `ipsec_listen_agname` parameter usage**

```
...
modparam("ims_ipsec_pcscf", "ipsec_listen_agname", "imsudp")
...
```

#### `ipsec_max_connections` (int)

Maximum simultaneous IPSec connections

On re-registration, the tunnel offered in the 401 is set up on different P-CSCF ports from the registered one. If ipsec_max_connections leaves too few free ports for this, the new tunnel replaces the registered one as soon as the 401 is sent, and a warning is logged at startup.

*Default value is 2.*

**Example: `ipsec_max_connections` parameter usage**

```
...
modparam("ims_ipsec_pcscf", "ipsec_max_connections", 10)
...
```

#### `ipsec_reuse_server_port` (int)

Reuse (1) or not (0) the P-CSCF IPSec information for Re-registration for one UA. When set to 0 - During Re-registration P-CSCF will create new IPSec tunnels. When set to 1 - During Re-registration P-CSCF will reuse the old IPSec tunnels.

*Default value is 1.*

**Example: `ipsec_reuse_server_port` parameter usage**

```
...
modparam("ims_ipsec_pcscf", "ipsec_reuse_server_port", 1)
...
```

#### `ipsec_spi_id_start` (int)

Each IPSec tunnel has a unique system-wide identifier. This and the following option allows to tune the SPIs used by Kamailio in order to avoid collisions with other IPSec useres. If Kamailio is the only process on the system which uses IPSec, don't bother with this option.

*Default value is 100.*

**Example: `ipsec_spi_id_start` parameter usage**

```
...
modparam("ims_ipsec_pcscf", "ipsec_spi_id_start", 100)
...
```

#### `ipsec_spi_id_range` (int)

How many SPIs to be allocated for the process. E.g. if ipsec_spi_id_start = 100 and ipsec_spi_id_range = 1000, SPIs between 100 and 1100 will be used.

*Default value is 1000.*

**Example: `ipsec_spi_id_range` parameter usage**

```
...
modparam("ims_ipsec_pcscf", "ipsec_spi_id_range", 1000)
...
```

#### `ipsec_preferred_alg` (string)

A name of an authentication algorithm which the Proxy-CSCF will *prefer* when creating IPSec tunnels.

*Default value is empty string (null) - the last algorithm in the Sec-Agree header will be used.*

**Example: `ipsec_preferred_alg` parameter usage**

```
...
modparam("ims_ipsec_pcscf", "ipsec_preferred_alg", "hmac-sha-1-96")
...
```

#### `ipsec_preferred_ealg` (string)

A name of an encrytion algorithm which the Proxy-CSCF will *prefer* when creating IPSec tunnels.

*Default value is empty string (null) - the last algorithm in the Sec-Agree header will be used. Note that the possibility of it being the "null" algorithm is not insignificant.*

**Example: `ipsec_preferred_ealg` parameter usage**

```
...
modparam("ims_ipsec_pcscf", "ipsec_preferred_ealg", "aes-cbc")
...
```

### Functions

#### `ipsec_create(domain)`

This function creates IPSec SA and Policy based on the parameters sent in Security-Client header in the REGISTER message. It's called when OK is received. The function also adds Security-Server header to the REGISTER.

Meaning of the parameters is as follows:

- *domain* - Logical domain within the registrar. If a database is used then this must be name of the table which stores the contacts.

  *flags* - bitwise flag: 0x01 - if set - delete unused tunnels before every registration. This is an optional parameter, default value - 0.

**Example: ipsec_create**

```
...
ipsec_create("location");
# or
ipsec_create("location", "1");
...
```

#### `ipsec_forward(domain, flags)`

The function processes redirects outgoing message via the IPSec tunnel initiated with ipsec_create().

Meaning of the parameters is as follows:

- *domain* - Logical domain within the registrar. If a database is used then this must be name of the table which stores the contacts.

  *flags* - bitwise flag:

  - *0x01* (1) - set force socket for request messages. Useful for ipsec and TCP/TLS.
  - *0x02* (2) - reverse search for a contact in the memory. Useful when contact alias is disabled.
  - *0x04* (4) - use destination URI for IPSec tunnel search. Useful for routing requests within dialog.
  - *0x08* (8) - use new R-URI for IPSec tunnel search.
  - *0x10* (16) - do not look for alias parameter to set received details.
  - *0x20* (32) - do not reset the destination URI.
  - *0x40* (64) - use user equipment client port as target for TCP/TLS requests (try to reuse the UE client connection).
  - *0x80* (128) - set transport parameter in the new dst uri for TCP/TLS requests.
  - *0x100* (256) - use Via attributes (port and protocol) for routing UDP reply, and protocol from next hop address for request (otherwise it taken from saved contact).
  - *0x200* (512) - try TCP if corresponding UDP socket is not found.

  This is an optional parameter, default value - 0.

The function can also be used in event_route\[tm:local-request\], for requests Kamailio generates itself, such as the BYE sent by dlg_terminate() of ims_dialog. Such a request leaves from the socket its dialog was set up on, which for a call from the UE is the protected server port of the P-CSCF, outside the security associations. There the function acts only on a request that leaves from an IPSec socket, finds the tunnel by the next hop (as with flag 0x04), and changes only the send socket: tm does not take a new destination from the local-request route. Other requests are left unchanged and the function returns -1.

**Example: ipsec_forward**

```
...
ipsec_forward("location");
# or
ipsec_forward("location", "1");
...
event_route[tm:local-request] {
    ipsec_forward("location", "897");
}
...
```

#### `ipsec_destroy(domain [, aor])`

The function destroys IPSec tunnel, created with ipsec_create.

Meaning of the parameters is as follows:

- *domain* - Logical domain within the registrar. If a database is used then this must be name of the table which stores the contacts.

  *aor* - SIP URI to match the record. If not provided, then R-URI is used.

**Example: ipsec_destroy**

```
...
ipsec_destroy("location");
...
```

#### `ipsec_destroy_by_contact(domain, aor, recv_host, recv_port)`

The function destroys IPSec tunnel, created with ipsec_create.

Meaning of the parameters is as follows:

- *domain* - Logical domain within the registrar. If a database is used then this must be name of the table which stores the contacts.

  *aor* - SIP URI to match the record.

  *recv_host* - received host to match the record.

  *recv_port* - received port to match the record.

The last three parameters have to be string values and can contain variables.

**Example: ipsec_destroy_by_contact()**

```
...
ipsec_destroy_by_contact("location", "...", "...", "...");
...
```
