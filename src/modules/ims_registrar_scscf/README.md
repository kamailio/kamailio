# IMS Registrar SCSCF Module

**Authors**

- Jason Penton, Smile Communications, <jason.penton@smilecoms.com>

**Editors**

- Richard Good, Smile Communications, <richard.good@smilecoms.com>

Copyright © 2012 Smile Communications

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [default_expires (int)](#default_expires-int)
    - [default_expires_range (int)](#default_expires_range-int)
    - [min_expires (int)](#min_expires-int)
    - [max_expires (int)](#max_expires-int)
    - [subscription_default_expires (int)](#subscription_default_expires-int)
    - [subscription_expires_range (int)](#subscription_expires_range-int)
    - [subscription_allow_ifc_as (int)](#subscription_allow_ifc_as-int)
    - [subscription_min_expires (int)](#subscription_min_expires-int)
    - [subscription_max_expires (int)](#subscription_max_expires-int)
    - [ue_unsubscribe_on_dereg (int)](#ue_unsubscribe_on_dereg-int)
    - [user_data_dtd (string)](#user_data_dtd-string)
    - [user_data_xsd (string)](#user_data_xsd-string)
    - [support_wildcardPSI (int)](#support_wildcardpsi-int)
    - [scscf_name (string)](#scscf_name-string)
    - [store_profile_dereg (int)](#store_profile_dereg-int)
    - [sar_on_unreg_expiry (int)](#sar_on_unreg_expiry-int)
    - [cxdx_dest_realm (string)](#cxdx_dest_realm-string)
    - [cxdx_forced_peer (string)](#cxdx_forced_peer-string)
    - [append_branches (integer)](#append_branches-integer)
    - [method_filtering (integer)](#method_filtering-integer)
    - [user_data_always (integer)](#user_data_always-integer)
    - [error_reply_code (int)](#error_reply_code-int)
    - [skip_multiple_bindings_on_reg_resp (int)](#skip_multiple_bindings_on_reg_resp-int)
    - [scscf_restoration_info_enabled (int)](#scscf_restoration_info_enabled-int)
  - [Functions](#functions)
    - [`save(async_reply_route, domain, mode, flags)`](#saveasync_reply_route-domain-mode-flags)
    - [`lookup(domain)`](#lookupdomain)
    - [`lookup_path_to_contact(uri)`](#lookup_path_to_contacturi)
    - [`unregister(domain)`](#unregisterdomain)
    - [`assign_server_unreg(aysnc_reply_route, domain, direction)`](#assign_server_unregaysnc_reply_route-domain-direction)
    - [`assign_server(async_reply_route, domain, direction, assignment_type)`](#assign_serverasync_reply_route-domain-direction-assignment_type)
    - [`orig_impu_has_contact(domain)`](#orig_impu_has_contactdomain)
    - [`impu_registered(domain)`](#impu_registereddomain)
    - [`term_impu_registered(domain)`](#term_impu_registereddomain)
    - [`reg_fetch_contacts(domain, uri, profile)`](#reg_fetch_contactsdomain-uri-profile)
    - [`reg_free_contacts(profile)`](#reg_free_contactsprofile)
    - [`can_subscribe_to_reg(domain)`](#can_subscribe_to_regdomain)
    - [`subscribe_to_reg(domain)`](#subscribe_to_regdomain)
    - [`can_publish_reg(domain)`](#can_publish_regdomain)
    - [`publish_reg(domain)`](#publish_regdomain)
  - [RPC Commands](#rpc-commands)
    - [regscscf.dereg_impu](#regscscfdereg_impu)
  - [Statistics](#statistics)
    - [registered contacts](#registered-contacts)
    - [impus](#impus)
    - [expired contacts](#expired-contacts)
- [Frequently Asked Questions](#frequently-asked-questions)

## Admin Guide

### Overview

This module contains REGISTER processing logic for the S-CSCF. The 'storage engine' of this module is provided by the ims_usrloc_scscf module:

The module handles HSS-initiated Cx Push-Profile-Requests (PPR) carrying User-Data, charging information, SIP Digest password updates, or a combination of these. Profile replacement preserves existing registrations and contacts. Added public identities inherit the implicit set's registration state and contacts; omitted identities lose their cached profile and bindings. A registered set's default identity cannot be changed by PPR, and removing the entire set requires RTR. Charging-only updates do not require User-Data.

PPR and RTR recognize Supported-Features and validate its grouped contents before applying updates. These command pairs advertise no additional feature bits: shared iFC sets and explicit alias groups are not supported. An unsupported feature required by an M-bit-set group returns the 3GPP experimental result DIAMETER_ERROR_FEATURE_UNSUPPORTED (5011), with an empty supported feature mask. Optional feature discovery does not require those features to be implemented. Supported-Features in answers has the M bit cleared (TS 29.229, clauses 6.3.29 and 7.2.1).

SIP Digest password updates require ims_auth to be loaded, with `av_check_only_impu` set to 0. SIP Digest using MD5 and the auth quality of protection is supported; AKA vector updates and other digest algorithms are rejected. Wildcard profiles are not supported. WebRTC authorization is not advertised; optional WebRTC data is ignored according to the Diameter AVP rules. Requests that cannot be applied leave existing user information unchanged.

Cx Registration-Termination-Requests (RTR) support public-identity, IMPI-only and Associated-Identities scopes. A public identity selects its complete implicit registration set. Contact ownership preserves bindings registered by an untargeted private identity. A surviving private identity is retained for later server assignments. Shared legacy contacts whose IMPI ownership is ambiguous are rejected. Cached profiles and charging information are removed when no registration remains. The NEW_SERVER_ASSIGNED reason requires a public identity.

PERMANENT_TERMINATION and REMOVE_S-CSCF preserve emergency registrations and report their private/public identity pairs in RTA. Complete termination returns 2001; partial termination due to protected emergency identities returns 2002; protection of every targeted identity returns 5012. Normal bindings on an emergency-registered identity are still removed. SERVER_CHANGE and reference-location changes request re-registration using the deactivated registration event. Other network terminations use rejected; ordinary explicit removal keeps unregistered. Successful reg-event unsubscription queues a final terminated NOTIFY before deleting the subscription.

These Cx cache operations require the ims_usrloc_scscf module's `db_mode` to be 0. Persistent database backends are not updated by these operations. To reject ordinary originating calls after deregistration, use `orig_impu_has_contact()` after verifying the trusted access peer in the routing script.

Registration-event SUBSCRIBE responses advertise the configured S-CSCF URI as Contact. P-CSCFs using PUA for reginfo must disable remote Contact matching, since the watched IMPU and the notifier Contact are different URIs:

```
modparam("pua", "check_remote_contact", 0)
```

Notification workers use dialog-based queues. Notifications for the same subscription dialog are dispatched by one worker in CSeq and reginfo version order; unrelated dialogs can be processed concurrently.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- *CDP*
- *CDP_AVP*
- *TM*
- *ims_usrloc_scscf*

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *LibXML2 - used for parsing the XML Subscription information obtained from the HSS (Home Subscriber Server)*

### Parameters

#### default_expires (int)

If the processed message contains neither Expires HFs nor expires contact parameters, this value will be used for newly created S-CSCF usrloc records. The parameter contains number of second to expire (for example use 3600 for one hour). If it is set to a lower value than the min_expires parameter then it will be ignored. This parameter can be modified via ser config framework. A random value in a specific interval can be selected by using the default_expires_range parameter

*Default value is 3600.*

**Example: Set `default_expires` parameter**

```
...
        modparam("ims_registrar_scscf", "default_expires", 3600)
...
```

#### default_expires_range (int)

This parameter specifies that the expiry used for newly created S-CSCF usrloc records are not fixed(when default_expires applies), but a random value in the intervalrdq \[default_expires-default_expires_range%, default_expires+default_expires_range%\]. The value is between 0 and 100 and represent the maximum percentage from default_expires that will be subtracted or added when computing the value. Default in 0, meaning default_expires is left unmodified. This parameter can be modified via ser config framework.

*Default value is 0.*

**Example: Set `default_expires_range`parameter**

```
...
        modparam("ims_registrar_scscf", "default_expires_range", 30) # +- 30% from default_expires
...
```

#### min_expires (int)

The minimum expires value of a Contact, values lower than this minimum will be automatically set to the minimum. Value 0 disables the checking. This parameter can be modified via ser config framework.

*Default value is 60.*

**Example: Set `min_expires`parameter**

```
...
        modparam("ims_registrar_scscf", "min_expires", 1800)
...
```

#### max_expires (int)

The maximum expires value of a Contact, values higher than this maximum will be automatically set to the maximum. Value 0 disables the checking. This parameter can be modified via ser config framework.

*Default value is 0.*

**Example: Set `max_expires`parameter**

```
...
        modparam("ims_registrar_scscf", "max_expires", 3600)
...
```

#### subscription_default_expires (int)

If the processed message contains neither Expires HFs nor expires contact parameters, this value will be used for newly created subscriptions. The parameter contains number of second to expire (for example use 3600 for one hour). If it is set to a lower value than the subscription_min_expires parameter then it will be ignored. A random value in a specific interval can be selected by using the subscription_expires_range parameter

*Default value is 3600.*

**Example: Set `subscription_default_expires` parameter**

```
...
        modparam("ims_registrar_scscf", "subscription_default_expires", 3600)
...
```

#### subscription_expires_range (int)

This parameter specifies that the expiry used for newly created subscriptions are not fixed(when subscription_default_expires applies), but a random value in the interval \[subscription_default_expires-subscription_expires_range%, subscription_default_expires+subscription_expires_range%\]. The value is between 0 and 100 and represent the maximum percentage from subscription_default_expires that will be subtracted or added when computing the value. Default in 0, meaning subscription_default_expires is left unmodified.

*Default value is 0.*

**Example: Set `subscription_expires_range`parameter**

```
...
        modparam("ims_registrar_scscf", "subscription_expires_range", 30) # +- 30% from subscription_expires_range
...
```

#### subscription_allow_ifc_as (int)

If set to 1, can_subscribe_to_reg() also accepts a subscriber whose P-Asserted-Identity is the server name of an application server in the initial filter criteria of the user. 3GPP TS 24.229 5.4.2.1.1 lists the application servers of the initial filter criteria that are part of the trust domain among the authorized subscribers. Set it to 0 if application servers outside the trust domain are provisioned in the initial filter criteria. The URIs are compared by user, host and port (a missing port is 5060); their parameters are not compared.

*Default value is 1.*

**Example: Set `subscription_allow_ifc_as`parameter**

```
...
        modparam("ims_registrar_scscf", "subscription_allow_ifc_as", 0)
...
```

#### subscription_min_expires (int)

The minimum expires value of a subscription, values lower than this minimum will be automatically set to the minimum. Value 0 disables the checking.

*Default value is 10.*

**Example: Set `subscription_min_expires`parameter**

```
...
        modparam("subscription_min_expires", "min_expires", 1800)
...
```

#### subscription_max_expires (int)

The maximum expires value of a subscription, values higher than this maximum will be automatically set to the maximum. Value 0 disables the checking.

*Default value is 1000000.*

**Example: Set `subscription_max_expires`parameter**

```
...
        modparam("ims_registrar_scscf", "subscription_max_expires", 3600)
...
```

#### ue_unsubscribe_on_dereg (int)

Many UEs do not unsubscribe on de-register, therefor if the parameter is set to 0, the default, any subscription of that subscriber will be removed and NOTIFY will be not sent. To disable this behaviour set this parameter to 1.

*Default value is 0 (disabled)*

**Example: Set `user_data_dtd`parameter**

```
...
        modparam("ims_registrar_scscf", "ue_unsubscribe_on_dereg", 1)
...
```

#### user_data_dtd (string)

DTD to check the user data received in SAA (Server Assignment Answer).

*Default value is NULL (none).*

**Example: Set `user_data_dtd`parameter**

```
...
        modparam("ims_registrar_scscf", "user_data_dtd", "/usr/local/etc/kamailio/CxDataType_Rel7.dtd")
...
```

#### user_data_xsd (string)

XSD to check the user data received in SAA (Server Assignment Answer).

*Default value is NULL (none).*

**Example: Set `user_data_xsd`parameter**

```
...
        modparam("ims_registrar_scscf", "user_data_xsd", "/usr/local/etc/kamailio/CxDataType_Rel7.xsd")
...
```

#### support_wildcardPSI (int)

indicate support for wildcard PSI is subscription profile (SAA)

*Default value is 0.*

**Example: Set `support_wildcardPSI`parameter**

```
...
        modparam("ims_registrar_scscf", "support_wildcardPSI", 1)
...
```

#### scscf_name (string)

The name of the S-CSCF

*Default value is sip:scscf.ims.smilecoms.com:6060.*

**Example: Set `scscf_name`parameter**

```
...
        modparam("ims_registrar_scscf", "scscf_name", "sip:scscf2.ims.smilecoms.com:6060")
...
```

#### store_profile_dereg (int)

Should the subscription profile be stored on de-registration

*Default value 0.*

**Example: Set `store_profile_dereg`parameter**

```
...
        modparam("ims_registrar_scscf", "store_profile_dereg", 1)
...
```

#### sar_on_unreg_expiry (int)

When the S-CSCF drops the profile it stored for an unregistered identity (after an UNREGISTERED_USER server assignment, see `unreg_validity` of ims_usrloc_scscf), send a SAR with Server-Assignment-Type ADMINISTRATIVE_DEREGISTRATION, so that the HSS moves the identity to Not Registered and clears the S-CSCF name (3GPP TS 29.228 6.1.2.1). With 0 the profile is dropped without a SAR and the HSS keeps the S-CSCF name assigned to the unregistered identity.

*Default value 0.*

**Example: Set `sar_on_unreg_expiry`parameter**

```
...
        modparam("ims_registrar_scscf", "sar_on_unreg_expiry", 1)
...
```

#### cxdx_dest_realm (string)

Destination realm to be used in Diameter messages

*Default value "ims.smilecoms.com"*

**Example: Set `cxdx_dest_realm`parameter**

```
...
        modparam("ims_registrar_scscf", "cxdx_dest_realm", "my.domain,org")
...
```

#### cxdx_forced_peer (string)

FQDN of Diameter Peer (HSS) to use for communication (SAR). If you use this, the routing defined in your diameter xml configuration file (CDP) will be ignored and as a result you will lose the benefits of load balancing and failover.

*Default value NULL (none)*

**Example: Set `cxdx_forced_peer`parameter**

```
...
        modparam("ims_registrar_scscf", "cxdx_forced_peer", "hss.ims.smilecoms.com")
...
```

#### append_branches (integer)

The parameter controls how lookup function processes multiple contacts. If there are multiple contacts for the given username in usrloc and this parameter is set to 1, Request-URI will be overwritten with the highest-q rated contact and the rest will be appended to sip_msg structure and can be later used by tm for forking. If the parameter is set to 0, only Request-URI will be overwritten with the highest-q rated contact and the rest will be left unprocessed. This parameter can be modified via Kamailio config framework.

*Default value is 0 (disabled)*

**Example: Set `cxdx_forced_peer`parameter**

```
...
        modparam("ims_registrar_scscf", "append_branches", 1)
...
```

#### method_filtering (integer)

Tells if the contact filtering based on supported methods should be performed during lookup. It's enabled only if it has a non zero value.

*Default value is 0 (disabled)*

**Example: Set `cxdx_forced_peer`parameter**

```
...
        modparam("ims_registrar_scscf", "method_filtering", 1)
...
```

#### user_data_always (integer)

If specified this will make the S-CSCF always request user data from HSS.

*Default value is 0 (disabled)*

**Example: Set `user_data_always`parameter**

```
...
        modparam("ims_registrar_scscf", "user_data_always", 1)
...
```

#### error_reply_code (int)

In certain error conditions, the S-CSCF may not be able to process the request (e.g. in case of database failures). Per default and according to the Specs, the S-CSCF would return a 500 error in this case. However, according to the SIP-Specs for DNS-SRV, this won't trigger a failover, which may be desired.

This parameter let's you override the default 500 with another return-code (e.g. 503) in order to get the desired behaviour.

*Default value is 500.*

**Example: Set `error_reply_code` parameter**

```
...
        modparam("ims_registrar_scscf", "error_reply_code", 503)
...
```

#### skip_multiple_bindings_on_reg_resp (int)

If set to 1 - on Re-Registration registrar sends in 200 OK reply only current contact in case of multiple bindings. If set to 0 - on Re-Registration registrar sends in 200 OK reply all contacts in case of multiple bindings according to RFC3261.

*Default value is 0.*

**Example: Set `skip_multiple_bindings_on_reg_resp` parameter**

```
...
        modparam("ims_registrar_scscf", "skip_multiple_bindings_on_reg_resp", 1)
...
```

#### scscf_restoration_info_enabled (int)

If set to 1, the S-CSCF takes part in the S-CSCF restoration procedures of 3GPP TS 23.380 using the HSS rather than a database: every Cx Server-Assignment-Request carries a Supported-Features AVP naming IMSRestorationInd (3GPP TS 29.229 table 7.1.1), and those sent for a REGISTRATION or RE_REGISTRATION also back up the contact at the HSS in an SCSCF-Restoration-Info AVP: the whole Contact header field value, its Path and the Call-ID of the REGISTER. The HSS hands them back in the answer to a NO_ASSIGNMENT or UNREGISTERED_USER request sent by assign_server() for a user it holds as registered, and the S-CSCF then binds that contact again and serves the user as registered.

Only the contact of the first Contact header is backed up, and only when the REGISTER has a Path (see use_path). The restored binding is granted the registration time of the REGISTER it was backed up from, counted from the moment it is restored.

Enable it only towards an HSS that supports IMSRestorationInd. The Supported-Features AVP goes out with the M bit set on a request that carries SCSCF-Restoration-Info (3GPP TS 29.229 7.2.1), so an HSS without the feature rejects every REGISTRATION and RE_REGISTRATION request, and with it the REGISTER.

*Default value is 0 (disabled).*

**Example: Set `scscf_restoration_info_enabled` parameter**

```
...
modparam("ims_registrar_scscf", "scscf_restoration_info_enabled", 1)
...
```

### Functions

#### `save(async_reply_route, domain, mode, flags)`

The function processes a REGISTER message. It can add, remove or modify usrloc records depending on Contact and Expires HFs in the REGISTER message. On success and when called from the REQUEST_ROUTE, 200 OK will be returned listing all contacts that are currently in usrloc. On an error, error message will be sent with a short description in reason phrase. In case of internal errors the function will return FALSE, otherwise a force to exit the cfg is file is actioned by returning 0 (asynchronous processing)

Meaning of the parameters is as follows:

- *async_reply_route*- the route to execute after the save has completed. This is required because the save function is executed asynchronously (Diameter).
- *domain*- Logical domain within registrar.
- *mode*- Optional and unused legacy parameter.
- *flags*- Optional parameter. Valid values: 0x01 - Realm is not used when extracting Private Identity from the Authorization header.

This function can be used from REQUEST_ROUTE, ONREPLY_ROUTE

**Example: `save` usage**

```
...
if (!impu_registered("location")) {
   save("PRE_REG_SAR_REPLY","location");
}
...
```

#### `lookup(domain)`

This function extract the IMPU from the Request-URI and tries to find all registered contacts in usrloc. If there are no such contacts, -1 is returned. If there are, Request-URI will be rewritten with the contact that has the highest q value. The rest of the contacts will be appended to the sip msg structure (if append_branches is set) and can be later used by TM module for forking for example...

If the method filtering option is enabled, the lookup function will only return contacts that support the method of the request being processed (see allows header)

Meaning of the parameters is as follows:

- *domain* - Logical domain within registrar.

Return codes:

- *-1* - Not found
- -2 - Found, but method not allowed (check Allows header for INVITE, MESSAGE, etc).
- -3 - Error occurred internally during processing

This function can be used from REQUEST_ROUTE, FAILURE_ROUTE

**Example: `lookup` usage**

```
...
lookup("location");
switch ($retcode) {
    case -1:
    case -3:
        sl_send_reply("404", "Not Found");
        exit;
    case -2:
        sl_send_reply("405", "Not Found");
        exit;
};
...
```

#### `lookup_path_to_contact(uri)`

This function take a URI and tries to find the contact in usrloc. If the contact is found and has a path set, then a path header is added to the SIP message so it can be loose routed.

Meaning of the parameters is as follows:

- uri - URI of contact to lookup

Return codes:

- *1* - Success
- -1 - Failure

This function can be used from REQUEST_ROUTE, FAILURE_ROUTE

**Example: `lookup` usage**

```
...
lookup_path_to_contact($ruri);
...
```

#### `unregister(domain)`

This function will remove all bindings for the IMPU found in the Request-URI.

Meaning of the parameters is as follows:

- *Domain*- Logical domain within registrar.

This function can be used in REQUEST_ROUTE, FAILURE_ROUTE

**Example: `unregister` usage**

```
...
unregister("location");
...
```

#### `assign_server_unreg(aysnc_reply_route, domain, direction)`

Same as assign_server() with a Server-Assignment-Type of 3 (UNREGISTERED_USER).

used in REQUEST_ROUTE

#### `assign_server(async_reply_route, domain, direction, assignment_type)`

Sends a Cx Server-Assignment-Request on behalf of a request other than REGISTER, downloading the served user's profile into usrloc. The transaction is suspended and resumed in async_reply_route once the SAA arrives, with \$avp(saa_return_code) set to 1 when a profile was stored and to a negative value otherwise. No reply is sent by the module; that is left to the route.

Meaning of the parameters is as follows:

- *async_reply_route* - route to resume in when the SAA arrives.

- *domain* - Logical domain within registrar.

- *direction* - "orig" takes the served user from the P-Asserted-Identity, "term" from the Request-URI.

- *assignment_type* - the Server-Assignment-Type, an integer or a variable holding one:

  - 0 (NO_ASSIGNMENT) - fetch the profile without changing anything at the HSS. The HSS answers DIAMETER_UNABLE_TO_COMPLY when another S-CSCF is assigned to the user. An IMPU already in usrloc keeps its registration state and bindings; a new one is stored as unregistered. This is the S-CSCF restoration procedure for an originating request (3GPP TS 23.380 4.4.2).
  - 3 (UNREGISTERED_USER) - fetch the unregistered profile and tell the HSS the user is unregistered here (3GPP TS 29.228 6.1.2.1).

  With scscf_restoration_info_enabled, either answer can carry the restoration information backed up at REGISTER, for a user the HSS holds as registered. Each IMPU of the profile is then stored as registered with that contact bound to it; a contact still bound in usrloc is linked to the IMPU as it is.

  Any other type is refused: REGISTRATION and RE_REGISTRATION are sent by save(), and the de-registration types would leave usrloc out of step with the HSS.

This function can be used in REQUEST_ROUTE.

**Example: `assign_server` usage**

```
...
assign_server("ORIG_SAA", "location", "orig", 0);
...
route[ORIG_SAA] {
    if($avp(saa_return_code) != 1) {
        t_reply("504", "Server Time-out");
        exit;
    }
    # continue as for a registered user
}
...
```

#### `orig_impu_has_contact(domain)`

Checks the originating identity in P-Asserted-Identity. Returns 1 only if an unbarred IMPU has a stored profile, registered state and a valid linked contact. Returns -1 otherwise. Use only after verifying that the request comes from a trusted P-CSCF. It does not rewrite the Request-URI or check the To identity.

The KEMI export is `ims_registrar_scscf.orig_impu_has_contact(domain)`. The domain must already be registered with ims_usrloc_scscf. Native configuration functions that use the domain, such as save(), register it during configuration fixup. The KEMI export returns the same integer result as the native function.

**Example: Originating admission after trusted-peer validation**

```
if (!orig_impu_has_contact("location")) {
    send_reply("403", "Originating registration required");
    exit;
}
```

**Example: KEMI Lua admission after trusted-peer validation**

```
if KSR.ims_registrar_scscf.orig_impu_has_contact("location") < 0 then
    KSR.sl.send_reply(403, "Originating registration required")
    KSR.x.exit()
end
```

#### `impu_registered(domain)`

This function checks if the IMPU in the To header is registered in usrloc.

Meaning of the parameters is as follows:

- *domain*- Logical domain within registrar.

Return codes:

- 1 - True, IMPU exists in registered state in usrloc
- *-1 - False, IMPU not registered*

This function can be used in REQUEST_ROUTE, FAILURE_ROUTE

**Example: `impu_registered` usage**

```
...
impu_registered("location");
switch ($retcode) {
    case -1:
        sl_send_reply("404", "Not Found");
        exit;
    case 1:
        #true, continue with normal processing
};
...
```

#### `term_impu_registered(domain)`

This function checks if the IMPU in the Request-URI is registered in usrloc.

Meaning of the parameters is as follows:

- *domain*- Logical domain within registrar.

Return codes:

- 1 - True, IMPU exists in registered state in usrloc
- *-1 - False, IMPU not registered*

This function can be used in REQUEST_ROUTE, FAILURE_ROUTE

**Example: `term_impu_registered` usage**

```
...
term_impu_registered("location");
switch ($retcode) {
     case -1:
          sl_send_reply("404", "Not Found");
          exit;
     case 1:
          #true, continue with normal processing
};
...
```

#### `reg_fetch_contacts(domain, uri, profile)`

The function fetches the contacts for 'uri' from table 'domain' to pseudo-variable \$ulc(profile) \[ulc = ims scscf ulc\].

Meaning of the parameters is as follows:

- *domain* - Name of table that should be used for the lookup of contact addresses.
- *uri* - The SIP URI address of the user which to fetch the contact addresses for. It can contain pseudo-variables that are evaluated at runtime.
- *profile* - Name of \$ulc pseudo-variable profile that will store the fetched contacts. It is a static string.

This function can be used in REQUEST_ROUTE, FAILURE_ROUTE

**Example: `reg_fetch_contacts` usage**

```
...
reg_fetch_contacts("location", "$ru", "callee");
reg_fetch_contacts("location", "sip:user@kamailio.org", "caller");
...
```

#### `reg_free_contacts(profile)`

The function frees the contacts from pseudo-variable \$ulc(profile). Should be called to release the content of a profile. Anyhow, fetching a new contact addresses set over a profile will release any existing data in that profile.

Meaning of the parameters is as follows:

- *profile* - Name of \$ulc pseudo-variable profile that stores the contacts. It is a static string.

This function can be used in REQUEST_ROUTE, FAILURE_ROUTE

**Example: `reg_free_contacts` usage**

```
...
reg_free_contacts("callee");
...
```

#### `can_subscribe_to_reg(domain)`

This function checks to see that a SUBSCRIBE request is authorised to subscribe to the particular identity. Only 3 entities can subscribe:

- *The user agent to its own state*
- The P-CSCF specified in the path header for that user
- Application Server (AS) not yet implemented

Meaning of the parameters is as follows:

- *domain - Logical domain within registrar.*

This function can be used in REQUEST_ROUTE

**Example: `can_subscribe_to_reg` usage**

```
...
if (can_subscribe_to_reg("location")){
     $var(ret)= subscribe_to_reg("location");
}
...
```

#### `subscribe_to_reg(domain)`

Save the subscription to the REG event for the UAC or the appropriate P-CSCF (in the path to the UAC).

Meaning of the parameters is as follows:

- *domain - Logical domain within registrar.*

This function can be used in REQUEST_ROUTE

Return codes:

- *1* - success, 200 (OK) sent
- *-1* - failure, no reply sent
- *-2* - error after the 200 (OK) was sent
- *-3* - SUBSCRIBE within a dialog for which no subscription exists (any more), 481 (Call/Transaction Does Not Exist) sent

A SUBSCRIBE within a dialog should not be checked with `can_subscribe_to_reg` first: it returns false for a dialog without subscription, so the 481 would not be sent.

**Example: `subscribe_to_reg` usage**

```
...
if (has_totag() || can_subscribe_to_reg("location")){
     $var(ret)= subscribe_to_reg("location");
}
...
```

#### `can_publish_reg(domain)`

This function checks to see that a PUBLISH request is authorised to publish for a particular identity. Only 3 entities can publish:

- *The user agent to its own state*
- The P-CSCF specified in the path header for that user
- Application Server (AS) not yet implemented

Meaning of the parameters is as follows:

- *domain - Logical domain within registrar.*

This function can be used in REQUEST_ROUTE

**Example: `can_publish_reg` usage**

```
...
if (can_publish_reg("location")){
    $var(ret)= publish_reg("location");
}
...
```

#### `publish_reg(domain)`

Save the publish to the REG event for the UAC or the appropriate P-CSCF (in the path to the UAC).

Meaning of the parameters is as follows:

- *domain - Logical domain within registrar.*

This function can be used in REQUEST_ROUTE

**Example: `publish_reg` usage**

```
...
if (can_publish_reg("location")){
    $var(ret)= publish_reg("location");
}
...
```

### RPC Commands

exported RPC commands.

#### regscscf.dereg_impu

Initiate network de-register of IMPU

### Statistics

Exported statistics are listed in the next sections.

#### registered contacts

Number of AOR contacts in registered state - cannot be reset.

#### impus

Number of IMPUs - cannot be reset.

#### expired contacts

Number of expired contacts - can be reset.

## Frequently Asked Questions

**Q:** Where can I find more about Kamailio?

**A:** Take a look at <https://www.kamailio.org/>.

**Q:** Where can I post a question about this module?

**A:** First at all check if your question was already answered on one of our mailing lists:

- User Mailing List - <https://lists.kamailio.org/mailman3/postorius/lists/sr-users.lists.kamailio.org/>
- Developer Mailing List - <https://lists.kamailio.org/mailman3/postorius/lists/sr-dev.lists.kamailio.org/>

E-mails regarding any stable Kamailio release should be sent to <sr-users@lists.kamailio.org> and e-mails regarding development versions should be sent to <sr-dev@lists.kamailio.org>.

**Q:** How can I report a bug?

**A:** Please follow the guidelines provided at: <https://github.com/kamailio/kamailio/issues>.
