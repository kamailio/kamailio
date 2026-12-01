# Presence_MWI Module

**Authors**

- Juha Heinanen, <jh@tutpro.com>

**Editors**

- Juha Heinanen, <jh@tutpro.com>

Copyright © 2007 Juha Heinanen

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`default_expires` (int)](#default_expires-int)
  - [Functions](#functions)

## Admin Guide

### Overview

The module does specific handling for notify-subscribe message-summary (message waiting indication) events as specified in RFC 3842. It is used with the general event handling module, presence. It constructs and adds message-summary event to it.

The module does not currently implement any authorization rules. It assumes that publish requests are only issued by a voicemail application and subscribe requests only by the owner of voicemail box. Authorization can thus be easily done by Kamailio configuration file before calling handle_publish() and handle_subscribe() functions.

The module implements a simple check of content type “application/simple-message-summary:” Content must start with “Messages-Waiting” status line followed by zero or more lines that consist of tabs and printable ASCII characters.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *presence*.

#### External Libraries or Applications

None.

### Parameters

#### `default_expires` (int)

The default expires value used when missing from SUBSCRIBE message (in seconds).

*Default value is “3600”.*

**Example: Set `default_expires` parameter**

```
            ...
            modparam("presence_mwi", "default_expires", 3600)
            ...
```

### Functions

None to be used in configuration file.
