# SMS-OPS Module

**Authors**

- Carsten Bock, ng-voice GmbH, <carsten@ng-voice.com>, <http://www.ng-voice.com>

**Editors**

- Carsten Bock, <carsten@ng-voice.com>

Copyright © 2015 Carsten Bock, ng-voice GmbH

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - 
  - [Functions](#functions)
    - [`isRPDATA()`](#isrpdata)
    - [`smsdump()`](#smsdump)
  - [Variables](#variables)

## Admin Guide

### Overview

This module collects the Transformations for 3GPP-SMS.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *No dependencies on other Kamailio modules*.

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *None*.

### Parameters

#### 

There are no configurable Parameters yet

### Functions

#### `isRPDATA()`

Returns true, if the message contains RP-Data in its body.

This function can be used from REQUEST_ROUTE.

**Example: `isRPDATA()` usage**

```
...
if (isRPDATA())
{
    ...
}
...
```

#### `smsdump()`

Dumps the content of a 3GPP-SMS message to the Debug-Log.

Please make sure, to have debug-Log enabled. Otherwise, you won't see anything.

This function can be used from REQUEST_ROUTE.

**Example: `smsdump()` usage**

```
...
smsdump();
...
```

### Variables

Several variables are exported by the module to access the attributes of the SMS.

- *\$smsack*

  *\$smsbody*

  *\$rpdata(key)*

  *\$tpdu(key)*

The text in *\$tpdu(payload)* is UTF-8. It is converted from and to the alphabet the data coding scheme (*\$tpdu(coding)*, 3GPP TS 23.038) names: the GSM 7 bit default alphabet with its extension table, UCS2 (UTF-16, any script, for example coding 8) or 8 bit data (no conversion). A coding with a message class 0, for example 16 or 24, makes a message that is shown at once ("flash").

Further keys:

- *\$rpdata(type)* - 0/1 RP-DATA, 2/3 RP-ACK, 4/5 RP-ERROR, 6 RP-SMMA. With type 3 or 5 set, *\$smsbody* is an RP-ACK or RP-ERROR.
- *\$rpdata(cause)* - cause value of an RP-ERROR (3GPP TS 24.011), for example 22 "memory capacity exceeded".
- *\$tpdu(alphabet)* - read only: 0 GSM 7 bit, 1 8 bit data, 2 UCS2. *\$tpdu(class)* - read only: message class 0 to 3, -1 for none.
- *\$tpdu(ud)*, *\$tpdu(udl)* - the user data as hex digits, user data header included, and its length field, both as on the wire. When *\$tpdu(ud)* is set, *\$smsbody* carries these octets unchanged instead of *\$tpdu(payload)*; copy bit 0x40 of *\$tpdu(flags)* along with them. This forwards any content: every part of a long message, any alphabet, port addressed and binary messages.
- *\$tpdu(single_shift)*, *\$tpdu(locking_shift)* - national language identifier (3GPP TS 23.038 6.2.1.2.4) of the single shift and of the locking shift table of a 7 bit text, 0 for none: 1 Turkish, 2 Spanish (single shift only), 3 Portuguese, 4 Bengali, 5 Gujarati, 6 Hindi, 7 Kannada, 8 Malayalam, 9 Oriya, 10 Punjabi, 11 Tamil, 12 Telugu, 13 Urdu. A received text is converted with the tables its user data header names. When they are set, *\$smsbody* converts *\$tpdu(payload)* with these tables and names them in the user data header.
- *\$tpdu(auto_alphabet)* - write only. When set to 1 and the text in *\$tpdu(payload)* has characters the 7 bit alphabet in use does not have, *\$smsbody* sends it as UCS2 and changes the data coding scheme accordingly, keeping the message class.
- *\$smsparts*, *\$tpdu(part)* - a text too long for one short message is sent as a concatenated short message (3GPP TS 23.040 9.2.3.24.1). *\$smsparts* is the number of short messages the text set for sending needs; with *\$tpdu(part)* set to 1 ... *\$smsparts*, *\$smsbody* is that part. The reference number is *\$tpdu(mp_id)*; above 255 the element with a 16 bit reference is used. A character is never cut in two.
- *\$tpdu(udh)* - the elements of the user data header as hex digits (identifier, length, data; repeated). Read: as received. Set: further elements *\$smsbody* writes after its own, for example port addressing. A value that is not a sequence of well formed elements, or that has more than 139 octets, is refused; the header with the elements *\$smsbody* adds has to fit into the 140 octets of user data (3GPP TS 23.040 9.2.3.24).
- *\$tpdu(mms)* - 1 when more messages are waiting for the receiver (TP-More-Messages-to-Send, 3GPP TS 23.040 9.2.3.2). Set it to 1 to say so in *\$smsbody*; the default says no more messages are waiting.
- *\$tpdu(command)*, *\$tpdu(number)* - read only, of an SMS-COMMAND (3GPP TS 23.040 9.2.2.4, *\$tpdu(type)* 2 with *\$rpdata(type)* 0): the command type (0 enquiry, 1 cancel status report request, 2 delete, 3 enable status report request) and the message number, the reference of the message the command is about. *\$tpdu(destination)* is the recipient of that message, *\$tpdu(ud)* the command data.
- *\$tpdu(fcs)* - failure cause (TP-FCS, 3GPP TS 23.040 9.2.3.22) of the report inside an RP-ERROR, 0 when there is none. When set, an RP-ERROR built by *\$smsbody* carries a submit report with this failure cause.
- Alphanumeric addresses (type-of-number 5, for example *\$tpdu(origen_flags)* 208): the address is text of the GSM 7 bit default alphabet, up to 11 characters, in UTF-8 like *\$tpdu(payload)*.
- *\$tpdu(scts)* - service centre time stamp in seconds since the epoch; not set or 0 when sending: now.
- *\$tpdu(type)* 2 with *\$rpdata(type)* 1 is an SMS-STATUS-REPORT (3GPP TS 23.040 9.2.2.3): *\$tpdu(reference)* is the reference of the message it reports on, *\$tpdu(destination)* its recipient, *\$tpdu(scts)* the time it was submitted, *\$tpdu(discharge)* the time of the outcome and *\$tpdu(status)* the outcome, for example 0 "received" or 70 "validity period expired".
