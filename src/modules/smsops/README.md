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
- *\$tpdu(scts)* - service centre time stamp in seconds since the epoch; not set or 0 when sending: now.
- *\$tpdu(type)* 2 with *\$rpdata(type)* 1 is an SMS-STATUS-REPORT (3GPP TS 23.040 9.2.2.3): *\$tpdu(reference)* is the reference of the message it reports on, *\$tpdu(destination)* its recipient, *\$tpdu(scts)* the time it was submitted, *\$tpdu(discharge)* the time of the outcome and *\$tpdu(status)* the outcome, for example 0 "received" or 70 "validity period expired".
