# SIPREC Module

**Authors**

- Torrey Searle

Copyright © 2026 Torrey Searle

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Functions](#functions)
    - [`siprec_start_recording(sip_uri, nexthop, headers[, flags])`](#siprec_start_recordingsip_uri-nexthop-headers-flags)
  - [Parameters](#parameters)
    - [`event_callback` (string)](#event_callback-string)
  - [Pseudo-Variables](#pseudo-variables)
    - [Recording metadata (read and write)](#recording-metadata-read-and-write)
    - [The failed attempt (read only)](#the-failed-attempt-read-only)
  - [Event Routes](#event-routes)
    - [`event_route[siprec:failed]`](#event_routesiprecfailed)

## Admin Guide

### Overview

This module records calls with SIPREC (RFC 7866), using rtpengine as the media source. A recording session is a child call of the recorded dialog: the module subscribes to the media of both parties in rtpengine, sends an INVITE with the offered SDP and the recording metadata (RFC 7865) to the recording server and hands its answer to rtpengine. The recording session ends with the recorded call.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *dialog*.
- *rtpengine*.

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *libxml2* - for compilation from source, the development headers of this library are needed as well.

### Functions

#### `siprec_start_recording(sip_uri, nexthop, headers[, flags])`

Start recording the call of the dialog in context. The call has to be anchored on rtpengine and the message has to have a To tag, so it is typically used in an onreply_route for the 2xx reply to the INVITE.

- *sip_uri* - URI of the recording server.
- *nexthop* - where to send the INVITE, may be empty.
- *headers* - extra headers of the INVITE, may be empty. To, From, Call-ID and Contact are generated if not given: To from sip_uri, From from the URI of the recorded caller, Contact by the dialog module from the socket the INVITE is sent from, and Call-ID as "siprec-\<uuid\>-\<Call-ID of the recorded call\>". Content-Type and Content-Length must not be given.
- *flags* - rtpengine flags added to the subscribe request. The module sets "from-tags" for the two parties (or "all" if a tag contains "--" or "..") and "siprec".

Returns true once the INVITE is handed over for sending; a failure to send it or to get it accepted is reported by event_route\[siprec:failed\]. It returns false, without running the event route, if the recording could not be set up, or if the INVITE could not be sent and there is no event route. The identifier of the child call is stored in \$dlg_var(siprec_child), usable with dlg_child_bye(), and the tag of the rtpengine subscription in \$dlg_var(siprec_to_tag). If the recording server cannot be reached or rejects the session, the module unsubscribes and removes the two variables.

**Example: `siprec_start_recording` usage**

```
onreply_route[RECORD] {
    if($rs == 200) {
        rtpengine_answer();
        siprec_start_recording("sip:rec@recorder.example.com", "", "");
    }
}
```

### Parameters

#### `event_callback` (string)

Name of the function of the KEMI script to run instead of event_route\[siprec:failed\]. It receives the event name.

**Example: Set `event_callback`**

```
modparam("siprec", "event_callback", "ksr_siprec_event")
```

### Pseudo-Variables

#### Recording metadata (read and write)

Optional parts of the recording metadata, to be set before calling siprec_start_recording(). They apply to the next recording started for the same message.

- `$siprec(caller)` and `$siprec(callee)` - XML content of a participant element, or the participant element itself, whose participant_id is then kept. If not set, the participant is a nameID built from the From header (caller) or the To header (callee).
- `$siprec(extensiondata)` - XML to put in the extensiondata element, which is left out if not set.
- `$siprec(session_id)` - session_id of the recorded session, a random UUID if not set.

In event_route\[siprec:failed\] they return what the failed attempt used, and a retry keeps those not assigned again. Assigning \$null or an empty string leaves a field blank.

The XML can be built with the `$xml()` variable of the xmlops module: load a template, then set its elements and attributes through XPath. Setting a value does not create missing nodes, so the template needs all of them. A raw “&” in a value has to be replaced with “&amp;”, as done below, otherwise the value is lost; other characters are escaped automatically.

**Example: Building the metadata with \$xml()**

```
loadmodule "xmlops.so"
...
# participant of the caller
$xml(caller=>doc) = '<nameID aor=""><name/></nameID>';
$xml(caller=>xpath:/nameID/@aor) = $(fu{s.replace,&,&amp;});
$xml(caller=>xpath:/nameID/name) = $(fU{s.replace,&,&amp;});
$siprec(caller) = $xml(caller=>doc);

# extension data
$xml(ext=>doc) = '<callInfo><callingNumber/><dialedNumber/></callInfo>';
$xml(ext=>xpath:/callInfo/callingNumber) = $(fU{s.replace,&,&amp;});
$xml(ext=>xpath:/callInfo/dialedNumber) = $(tU{s.replace,&,&amp;});
$siprec(extensiondata) = $xml(ext=>doc);

siprec_start_recording("sip:rec@recorder.example.com", "", "");
```

#### The failed attempt (read only)

Available in event_route\[siprec:failed\], \$null elsewhere:

- `$siprec(status)` - SIP status code, 408 if there was no reply.
- `$siprec(reason)` - reason phrase.
- `$siprec(timeout)` - 1 if there was no reply, 0 otherwise.
- `$siprec(uri)` and `$siprec(nexthop)` - those of the failed attempt.
- `$siprec(callid)` - Call-ID of the failed recording session.
- `$siprec(attempt)` - number of the failed attempt, starting with 1.

### Event Routes

#### `event_route[siprec:failed]`

Run when the recording server replies with an error to the INVITE or does not reply, and when the INVITE cannot be sent, for example to an unresolvable host (status 503, reason "Send Failure"). In the last case it runs from within siprec_start_recording(). No more than 10 attempts are made for one recording. The recorded dialog is the current one, so its \$dlg_var() variables are available. Calling siprec_start_recording() here records the same call with another server; the metadata of the failed attempt is used again, except for the \$siprec() fields assigned again. The headers and flags have to be given again. The event is not run if the recorded call has ended or the script has stopped the recording by removing \$dlg_var(siprec_to_tag).

**Example: Failover to a second recording server**

```
event_route[siprec:failed] {
    xlog("recording by $siprec(uri) failed with $siprec(status)\n");
    if($siprec(attempt) == 1) {
        siprec_start_recording("sip:rec@backup.example.com", "", "");
    }
}
```
