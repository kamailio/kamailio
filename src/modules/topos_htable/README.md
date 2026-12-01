# TOPOS_HTABLE Module

**Editors**

- Stefan Mititelu, <stefan.mititelu@net2phone.com>

Copyright © 2024 kamailio.org

Copyright © 2024 net2phone.com

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`topos_htable_dialog` (string)](#topos_htable_dialog-string)
    - [`topos_htable_transaction` (string)](#topos_htable_transaction-string)

## Admin Guide

### Overview

This module offers storage support for topos module using htable module.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *topos module* - to bind to as a storage engine.
- *htable module* - to bind to as a shm storage engine.

#### External Libraries or Applications

No libraries or applications must be installed before running Kamailio with this module loaded.

### Parameters

#### `topos_htable_dialog` (string)

Definition of dialog htable, with all parameters.

*Default value is “topos_dialog=\>size=4;autoexpire=7200;updateexpire=0;dmqreplicate=1”.*

The “updateexpire=0” setting preserves the explicit dialog lifetime assigned by the *topos* module when the stored dialog data is updated. Custom table definitions should keep this setting unless resetting the expiry on every update is intended.

**Example: Set `topos_htable_dialog` parameter**

```
...
modparam("topos_htable", "topos_htable_dialog", "my_dialogs=>size=4;autoexpire=7200;updateexpire=0;dmqreplicate=1")
...
```

#### `topos_htable_transaction` (string)

Definition of transaction htable, with all parameters.

*Default value is “topos_transaction=\>size=4;autoexpire=7200”.*

**Example: Set `topos_htable_transaction` parameter**

```
...
modparam("topos_htable", "topos_htable_transaction", "my_transactions=>size=4;autoexpire=7200")
...
```
