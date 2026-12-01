# SYSTEMDOPS Module

**Authors**

- Daniel-Constantin Mierla, <miconda@gmail.com>

**Editors**

- Daniel-Constantin Mierla, <miconda@gmail.com>

Copyright © 2019 asipto.com

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Systemd Notifications](#systemd-notifications)

## Admin Guide

### Overview

It provides a collection of features to make easier the integration with systemd.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *none*.

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *libsystemd*

### Systemd Notifications

If loaded, the module will generate systemd notifications when Kamailio starts and when Kamailio shuts down. The content of these notifications (sent with sd_notify(...)) are shown in the next example (\_PID\_ is replaced by the PID of the main process).

**Example: `Systemd Notifications`**

```
...
READY=1\nMAINPID=_PID_
...
STOPPING=1
...
```
