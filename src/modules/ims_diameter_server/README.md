# IMS Diameter Server Module

**Authors**

- Carsten Bock, ng-voice GmbH, <carsten@ng-voice.com>

Copyright © 2016-2017 ng-voice GmbH

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Functions](#functions)
    - [`diameter_request([peer], appid, commandcode, message)`](#diameter_requestpeer-appid-commandcode-message)
    - [`diameter_request_async([peer], appid, commandcode, message)`](#diameter_request_asyncpeer-appid-commandcode-message)
  - [Exported Pseudo Variables](#exported-pseudo-variables)
    - [`$diameter_application`](#diameter_application)
    - [`$diameter_command`](#diameter_command)
    - [`$diameter_request`](#diameter_request)
    - [`$diameter_response`](#diameter_response)
  - [Event routes](#event-routes)
    - [`diameter:request`](#diameterrequest)
    - [`diameter:response`](#diameterresponse)

## Admin Guide

### Overview

This module implements a generic Diameter Server.

This module translates incoming Diameter Messages into a JSON structure and will pass this on to the routing engine for further operations.

The module expects a reply (again in JSON), which then is translated into a Diameter Response.

Additionally, it allows you to send Diameter-Requests to another peer.

The JSON contains an array with all AVP's in the Diameter-Message and its attributes. The format is identical for both requests and replies.

```
[
   {
      "avpCode":277,
      "vendorId":0,
      "Flags":64,
      "int32":0
   },
   {
      "avpCode":260,
      "vendorId":0,
      "Flags":64,
      "list":[
         {
            "avpCode":266,
            "vendorId":0,
            "Flags":64,
            "int32":10415
         },
         {
            "avpCode":258,
            "vendorId":0,
            "Flags":64,
            "int32":16777216
         }
      ]
   },
   {
      "avpCode":1,
      "vendorId":0,
      "Flags":64,
      "string":"alice@kamailio.org"
   },
   {
      "avpCode":618,
      "vendorId":10415,
      "Flags":64,
      "list":[
         {
            "avpCode":621,
            "vendorId":10415,
            "Flags":64,
            "string":"pcscf.kamailio.org"
         }
      ]
   },
   {
      "avpCode":268,
      "vendorId":0,
      "Flags":64,
      "int32":2001
   }
]
```

The module could be used (for example) for:

- a Home-Subscriber-Server (it was written do be used as one)
- a Charging-Server (Ro/Rf)
- for testing Diameter-Applications
- a PCRF/PCEF Emulator/Gateway
- a Diameter-Routing-Agent (DRA)
- ...

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- CDP - C Diameter Peer
- CDP_AVP - CDP AVP Applications

#### External Libraries or Applications

No external libraries are required.

### Functions

#### `diameter_request([peer], appid, commandcode, message)`

This method will send a Diameter Request.

Meaning of the parameters is as follows:

- *peer* - send the diameter request directly to a diameter peer \[optional\]. If this parameter is omitted, the default routing is used (see CDP).

- *appid* - Diameter-Application, e.g.:

  Typical App-ID's are:

  - 16777216 - Diameter Cx/Dx
  - 16777217 - Diameter Sh
  - 4 - Diameter Ro (Online Charging)
  - ...

- *commandcode* - Diameter-Command-Code, e.g.:

  - 300 - Diameter Cx/Dx User-Assignment Request (UAR)
  - 301 - Diameter Cx/Dx Server-Assignment Request (SAR)
  - ...

- *message* - the Diameter Message (as JSON), which should be sent.

This function can be used from any route.

**Example: `diameter_request` usage**

```
...
diameter_request("16777216", "300", "{ some json }");
...
```

#### `diameter_request_async([peer], appid, commandcode, message)`

This method will send a Diameter Request asynchronously. The Reply to this request will be visible in the event-route "diameter:response".

The meaning of the parameters are identical to the diameter_request function.

This function is only available, if the diameter:response event-route is defined.

### Exported Pseudo Variables

#### `$diameter_application`

This PV provides the requested Diameter Application, for example:

- 16777216 - Diameter Cx/Dx
- 16777217 - Diameter Sh
- 4 - Diameter Ro (Online Charging)
- ...

#### `$diameter_command`

This PV provides the requested Diameter Command, for example:

- 300 - Diameter Cx/Dx User-Assignment Request (UAR)
- 301 - Diameter Cx/Dx Server-Assignment Request (SAR)
- ...

#### `$diameter_request`

This PV provides the Diameter Request as JSON.

#### `$diameter_response`

The Response is read from the PVAR.

### Event routes

#### `diameter:request`

This route is called for any incoming Diameter Request

```
...
event_route[diameter:request] {
    $var(res) = http_connect("hss", "/application/$diameter_application/command/$diameter_command", "application/json", "$diameter_request", "$var(response)");
    if ($var(res) == 200) {
        $diameter_response = $var(response);
    }
}
...
```

#### `diameter:response`

This route is called for incoming Diameter replies, if the request was processed asynchronously.

```
...
event_route[diameter:response] {
    xlog("Reply to Diameter request $diameter_request is $diameter_response\n");
}
...
```
