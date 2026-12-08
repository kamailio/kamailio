# presence_dfks Module

**Authors**

- Maja Stanislawska, <maja.stanislawska@yahoo.com>
- Victor Seva, Sipwise GmbH, <vseva@sipwise.com>

**Editors**

- Victor Seva, Sipwise GmbH, <vseva@sipwise.com>

Copyright © 2014 Maja Stanislawska

Copyright © 2024 Victor Seva

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)

## Admin Guide

### Overview

This module for handling as-feature-event presence messages Provides support for 'Device FeatureKey Synchronization', as described in http://community.polycom.com/polycom/attachments/polycom/VoIP/2233/1/DeviceFeatureKeySynchronizationFD.pdf This 'protocol' was developed at Broadsoft, and is used in Linksys/Cisco and Polycom phones and probably some other too. It allows to set up features like dnd (No Not Disturb) and call forwarding using phone interface and have that status updated on aplication server/ proxy or otherway, set those features on aplication server using some gui, and have this data provisioned on phone. For Shared Line Appreance application this let You share status on all phones.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *sl*
- *presence*
- *pua*

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *libxml2* - xml handling library.

### Parameters
