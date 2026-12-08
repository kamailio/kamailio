# perl Module

**Authors**

- Bastian Friedrich, Collax GmbH, <bastian.friedrich@collax.com>

**Editors**

- Bastian Friedrich, <bastian.friedrich@collax.com>

Copyright © 2007 Collax GmbH

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Installing the module](#installing-the-module)
  - [Using the module](#using-the-module)
  - [Dependencies](#dependencies)
    - [Kamailio Modules](#kamailio-modules)
    - [External Libraries or Applications](#external-libraries-or-applications)
  - [Parameters](#parameters)
    - [`filename` (string)](#filename-string)
    - [`modpath` (string)](#modpath-string)
    - [`reset_cycles` (int)](#reset_cycles-int)
    - [`perl_destroy_func` (string)](#perl_destroy_func-string)
    - [`parse_mode` (int)](#parse_mode-int)
    - [`warn_mode` (int)](#warn_mode-int)
  - [Functions](#functions)
    - [`perl_exec_simple(func, [param])`](#perl_exec_simplefunc-param)
    - [`perl_exec(func, [param])`](#perl_execfunc-param)
  - [RPC Commands](#rpc-commands)
    - [`app_perl.set_reset_cycles`](#app_perlset_reset_cycles)
    - [`app_perl.get_reset_cycles`](#app_perlget_reset_cycles)
- [Kamailio Perl API](#kamailio-perl-api)
  - [Kamailio](#kamailio)
    - [log(level,message)](#loglevelmessage)
  - [Kamailio::Message](#kamailiomessage)
    - [getType()](#gettype)
    - [getStatus()](#getstatus)
    - [getReason()](#getreason)
    - [getVersion()](#getversion)
    - [getRURI()](#getruri)
    - [getMethod()](#getmethod)
    - [getFullHeader()](#getfullheader)
    - [getBody()](#getbody)
    - [getMessage()](#getmessage)
    - [getHeader(name)](#getheadername)
    - [getHeaderNames()](#getheadernames)
    - [moduleFunction(func,string1,string2)](#modulefunctionfuncstring1string2)
    - [log(level,message) (deprecated type)](#loglevelmessage-deprecated-type)
    - [rewrite_ruri(newruri)](#rewrite_rurinewruri)
    - [setFlag(flag)](#setflagflag)
    - [resetFlag(flag)](#resetflagflag)
    - [isFlagSet(flag)](#isflagsetflag)
    - [pseudoVar(string)](#pseudovarstring)
    - [append_branch(branch,qval)](#append_branchbranchqval)
    - [getParsedRURI()](#getparsedruri)
  - [Kamailio::URI](#kamailiouri)
    - [user()](#user)
    - [host()](#host)
    - [passwd()](#passwd)
    - [port()](#port)
    - [params()](#params)
    - [headers()](#headers)
    - [transport()](#transport)
    - [ttl()](#ttl)
    - [user_param()](#user_param)
    - [maddr()](#maddr)
    - [method()](#method)
    - [lr()](#lr)
    - [r2()](#r2)
    - [transport_val()](#transport_val)
    - [ttl_val()](#ttl_val)
    - [user_param_val()](#user_param_val)
    - [maddr_val()](#maddr_val)
    - [method_val()](#method_val)
    - [lr_val()](#lr_val)
    - [r2_val()](#r2_val)
  - [Kamailio::AVP](#kamailioavp)
    - [add(name,val)](#addnameval)
    - [get(name)](#getname)
    - [destroy(name)](#destroyname)
  - [Kamailio::Utils::PhoneNumbers](#kamailioutilsphonenumbers)
    - [new(publicAccessPrefix,internationalPrefix,longDistancePrefix,countryCode,areaCode,pbxCode)](#newpublicaccessprefixinternationalprefixlongdistanceprefixcountrycodeareacodepbxcode)
    - [canonicalForm( number \[, context\] )](#canonicalform-number--context-)
    - [dialNumber( number \[, context\] )](#dialnumber-number--context-)
  - [Kamailio::LDAPUtils::LDAPConf](#kamailioldaputilsldapconf)
    - [Constructor new()](#constructor-new)
    - [Method base()](#method-base)
    - [Method host()](#method-host)
    - [Method port()](#method-port)
    - [Method uri()](#method-uri)
    - [Method rootbindpw()](#method-rootbindpw)
    - [Method rootbinddn()](#method-rootbinddn)
    - [Method binddn()](#method-binddn)
    - [Method bindpw()](#method-bindpw)
  - [Kamailio::LDAPUtils::LDAPConnection](#kamailioldaputilsldapconnection)
    - [Constructor new( \[config, \[authenticated\]\] )](#constructor-new-config-authenticated-)
    - [Function/Method search( conf, filter, base, \[requested_attributes ...\])](#functionmethod-search-conf-filter-base-requested_attributes-)
  - [Kamailio::VDB](#kamailiovdb)
  - [Kamailio::Constants](#kamailioconstants)
  - [Kamailio::VDB::Adapter::Speeddial](#kamailiovdbadapterspeeddial)
  - [Kamailio::VDB::Adapter::Alias](#kamailiovdbadapteralias)
    - [query(conds,retkeys,order)](#querycondsretkeysorder)
  - [Kamailio::VDB::Adapter::AccountingSIPtrace](#kamailiovdbadapteraccountingsiptrace)
  - [Kamailio::VDB::Adapter::Describe](#kamailiovdbadapterdescribe)
  - [Kamailio::VDB::Adapter::Auth](#kamailiovdbadapterauth)
  - [Kamailio::VDB::ReqCond](#kamailiovdbreqcond)
    - [new(key,op,type,name)](#newkeyoptypename)
    - [op()](#op)
  - [Kamailio::VDB::Pair](#kamailiovdbpair)
    - [new(key,type,name)](#newkeytypename)
    - [key()](#key)
  - [Kamailio::VDB::VTab](#kamailiovdbvtab)
    - [new()](#new)
    - [call(op,\[args\])](#callopargs)
  - [Kamailio::VDB::Value](#kamailiovdbvalue)
    - [stringification](#stringification)
    - [new(type,data)](#newtypedata)
    - [type()](#type)
    - [data()](#data)
  - [Kamailio::VDB::Column](#kamailiovdbcolumn)
    - [Stringification](#stringification-1)
    - [new(type,name)](#newtypename)
    - [type( )](#type-)
    - [name()](#name)
    - [Kamailio::VDB::Result](#kamailiovdbresult)
    - [new(coldefs,\[row, row, ...\])](#newcoldefsrow-row-)
    - [coldefs()](#coldefs)
    - [rows()](#rows)
- [Perl samples](#perl-samples)
  - [Sample directory](#sample-directory)
    - [Script descriptions](#script-descriptions)
- [Frequently Asked Questions](#frequently-asked-questions)

## Admin Guide

### Overview

The time needed when writing a new Kamailio module unfortunately is quite high, while the options provided by the configuration file are limited to the features implemented in the modules.

With this Perl module, you can easily implement your own Kamailio extensions in Perl. This allows for simple access to the full world of CPAN modules. SIP URI rewriting could be implemented based on regular expressions; accessing arbitrary data backends, e.g. LDAP files, is now extremely simple.

### Installing the module

This Perl module is loaded in kamailio.cfg (just like all the other modules) with loadmodule("/path/to/perl.so");.

For the Perl module to compile, you need a reasonably recent version of perl (tested with 5.8.8) linked dynamically. It is strongly advised to use a threaded version. The default binary packages from your favorite Linux distribution should work fine.

Cross compilation is supported by the Makefile. You need to set the environment variables PERLLDOPTS, PERLCCOPTS and TYPEMAP to values similar to the output of

```
PERLLDOPTS: perl -MExtUtils::Embed -e ldopts
PERLCCOPTS: perl -MExtUtils::Embed -e ccopts
TYPEMAP:    echo "`perl -MConfig -e 'print $Config{installprivlib}'`/ExtUtils/typemap"
```

The exact position of your (precompiled!) perl libraries depends on the setup of your environment.

### Using the module

The Perl module has two interfaces: The perl side, and the Kamailio side. Once a Perl function is defined and loaded via the module parameters (see below), it may be called in Kamailio's configuration at an arbitrary point. E.g., you could write a function "ldap_alias" in Perl, and then execute

```
...
if (perl_exec("ldap_alias")) {
    ...
}
...
```

just as you would have done with the current alias_db module.

The functions you can use are listed in the "Exported Functions" section below.

On the Perl side, there are a number of functions that let you read and modify the current SIP message, such as the RURI or the message flags. An introduction to the Perl interface and the full reference documentation can be found below.

### Dependencies

#### Kamailio Modules

The following modules must be loaded before this module:

- The "sl" module is needed for sending replies upon fatal errors. All other modules can be accessed from the Perl module, though.

#### External Libraries or Applications

The following libraries or applications must be installed before running Kamailio with this module loaded:

- *Perl 5.8.x or later*

Additionally, a number of perl modules should be installed. The Kamailio::LDAPUtils package relies on Net::LDAP to be installed. One of the sample scripts needs IPC::Shareable

This module has been developed and tested with Perl 5.8.8, but should work with any 5.8.x release. Compilation is possible with 5.6.x, but its behavior is unsupported. Earlier versions do not work.

On current Debian systems, at least the following packages should be installed:

- perl
- perl-base
- perl-modules
- libperl5.8
- libperl-dev
- libnet-ldap-perl
- libipc-shareable-perl

It was reported that other Debian-style distributions (such as Ubuntu) need the same packages.

On SuSE systems, at least the following packages should be installed:

- perl
- perl-ldap
- IPC::Shareable perl module from CPAN

Although SuSE delivers a lot of perl modules, others may have to be fetched from CPAN. Consider using the program “cpan2rpm” - which, in turn, is available on CPAN. It creates RPM files from CPAN.

### Parameters

#### `filename` (string)

This is the file name of your script. This may be set once only, but it may include an arbitrary number of functions and “use” as many Perl module as necessary.

*Must not be empty!*

**Example: Set `filename` parameter**

```
...
modparam("app_perl", "filename", "/home/test/kamailio/myperl.pl")
...
```

#### `modpath` (string)

The path to the Perl modules included (Kamailio.pm et.al). It is not absolutely crucial to set this path, as you *may* install the Modules in Perl's standard path, or update the “%INC” variable from within your script. Using this module parameter is the standard behavior, though. Multiple paths may be specified by separating them with a “:” character. The maximum is 10 paths.

**Example: Set `modpath` parameter**

```
...
modparam("app_perl", "modpath", "/usr/local/lib/kamailio/perl/")
...
```

#### `reset_cycles` (int)

The number of execution cycles after which the embedded perl interpreter is reset. Sometimes is hard to track the scope of variables in all used perl modules and that can result in leaks of system memory. Resetting the interpreter cleans the memory space.

When the interpreter is reset, the perl script is loaded again. Note that not all Kamailio processes will reset the interpreter at the same time. Each will do it when it has executed the script for the number of reset_cycles. Also, be aware that the reset of the interpreter is taking a bit of time (in the order of tens of milliseconds).

Default value is *0* - never reset the interpreter.

**Example: Set `reset_cycles` parameter**

```
...
modparam("app_perl", "reset_cycles", 100000)
...
```

#### `perl_destroy_func` (string)

The name of Perl function to be executed before the interpreter is re-initialized (reset -- see reset_cycles parameter) at runtime. This could be useful to clean global variables or file descriptors from the Perl script.

**Example: Set `perl_destroy_func` parameter**

```
...
modparam("app_perl", "perl_destroy_func", "my_perl_destroy")
...
```

#### `parse_mode` (int)

Control how to behave on perl_parse() return code - on some versions it is the value for application exit and can break reloading.

If set to 0, continue even of perl_parse() returns non-zero, logging a warning. If set to 1, reload fails on non-zero return code and triggers an exit.

Default value is *0*.

**Example: Set `parse_mode` parameter**

```
...
modparam("app_perl", "parse_mode", 1)
...
```

#### `warn_mode` (int)

Allows to enable warning for perl_parse(). If set to 1, "-w" is passed to perl_parse() and detected warnings in the Perl script should be printed to the log. If set to 1, then "-W" is passed to perl_parse().

Default value is *0*.

**Example: Set `warn_mode` parameter**

```
...
modparam("app_perl", "warn_mode", 1)
...
```

### Functions

#### `perl_exec_simple(func, [param])`

Calls a perl function *without* passing it the current SIP message. May be used for very simple simple requests that do not have to fiddle with the message themselves, but rather return information values about the environment.

The first parameter is the function to be called. An arbitrary string may optionally be passed as a parameter.

This function can be used from REQUEST_ROUTE, FAILURE_ROUTE, ONREPLY_ROUTE and BRANCH_ROUTE.

**Example: `perl_exec_simple()` usage**

```
...
if (method=="INVITE") {
    perl_exec_simple("dosomething", "on invite messages");
};
...
```

#### `perl_exec(func, [param])`

Calls a perl function *with* passing it the current SIP message. The SIP message is reflected by a Perl module that gives you access to the information in the current SIP message (Kamailio::Message).

The first parameter is the function to be called. An arbitrary string may be passed as a parameter.

This function can be used from REQUEST_ROUTE, FAILURE_ROUTE, ONREPLY_ROUTE and BRANCH_ROUTE.

**Example: `perl_exec()` usage**

```
...
if (perl_exec("ldapalias")) {
    ...
};
...
```

### RPC Commands

#### `app_perl.set_reset_cycles`

Set the value of the reset_cycle. The command has one integer parameter.

**Example: `app_perl.set_reset_cycles` usage**

```
...
kamctl rpc app_perl.set_reset_cycles 20000
...
```

#### `app_perl.get_reset_cycles`

Return the value of the reset_cycle.

**Example: `app_perl.get_reset_cycles` usage**

```
...
kamctl rpc app_perl.get_reset_cycles
...
```

## Kamailio Perl API

### Kamailio

This module provides access to a limited number of Kamailio core functions. As the most interesting functions deal with SIP messages, they are located in the Kamailio::Message class below.

#### log(level,message)

Logs the message with Kamailio's logging facility. The logging level is one of the following:

```
* L_ALERT
* L_CRIT
* L_ERR
* L_WARN
* L_NOTICE
* L_INFO
* L_DBG
```

Please note that this method is *NOT* automatically exported, as it collides with the perl function log (which calculates the logarithm). Either explicitly import the function (via `use Kamailio qw ( log );`), or call it with its full name:

```
Kamailio::log(L_INFO, "foobar");
```

### Kamailio::Message

This package provides access functions for a Kamailio `sip_msg` structure and its sub-components. Through its means it is possible to fully configure alternative routing decisions.

#### getType()

Returns one of the constants SIP_REQUEST, SIP_REPLY, SIP_INVALID stating the type of the current message.

#### getStatus()

Returns the status code of the current Reply message. This function is invalid in Request context!

#### getReason()

Returns the reason of the current Reply message. This function is invalid in Request context!

#### getVersion()

Returns the version string of the current SIP message.

#### getRURI()

This function returns the recipient URI of the present SIP message:

`my $ruri = $m->getRURI();`

getRURI returns a string. See [“getParsedRURI()”](#getparsedruri) below how to receive a parsed structure.

This function is valid in request messages only.

#### getMethod()

Returns the current method, such as `INVITE`, `REGISTER`, `ACK` and so on.

`my $method = $m->getMethod();`

This function is valid in request messages only.

#### getFullHeader()

Returns the full message header as present in the current message. You might use this header to further work with it with your favorite MIME package.

`my $hdr = $m->getFullHeader();`

#### getBody()

Returns the message body.

#### getMessage()

Returns the whole message including headers and body.

#### getHeader(name)

Returns the body of the first message header with this name.

`print $m->getHeader("To");`

**`"John" <sip:john@doe.example>`**

#### getHeaderNames()

Returns an array of all header names. Duplicates possible!

#### moduleFunction(func,string1,string2)

Search for an arbitrary function in module exports and call it with the parameters self, string1, string2.

`string1` and/or `string2` may be omitted.

As this function provides access to the functions that are exported to the Kamailio configuration file, it is autoloaded for unknown functions. Instead of writing

```
$m->moduleFunction("sl_send_reply", "500", "Internal Error");
$m->moduleFunction("xlog", "L_INFO", "foo");
```

you may as well write

```
$m->sl_send_reply("500", "Internal Error");
$m->xlog("L_INFO", "foo");
```

WARNING

In Kamailio 1.2, only a limited subset of module functions is available. This restriction will be removed in a later version.

Here is a list of functions that are expected to be working (not claiming completeness):

```
* alias_db_lookup
* consume_credentials
* is_rpid_user_e164
* append_rpid_hf
* bind_auth
* avp_print
* cpl_process_register
* cpl_process_register_norpl
* load_dlg
* ds_next_dst
* ds_next_domain
* ds_mark_dst
* ds_mark_dst
* is_from_local
* is_uri_host_local
* dp_can_connect
* dp_apply_policy
* enum_query (without parameters)
* enum_fquery (without parameters)
* is_from_user_enum (without parameters)
* i_enum_query (without parameters)
* imc_manager
* jab_* (all functions from the jabber module)
* load_gws (without parameters)
* next_gw
* from_gw (without parameters)
* to_gw (without parameters)
* load_contacts
* next_contacts
* sdp_mangle_ip
* sdp_mangle_port
* encode_contact
* decode_contact
* decode_contact_header
* fix_contact
* use_media_proxy
* end_media_session
* m_store
* m_dump
* fix_nated_contact
* unforce_rtp_proxy
* force_rtp_proxy
* fix_nated_register
* add_rcv_param
* options_reply
* checkospheader
* validateospheader
* requestosprouting
* checkosproute
* prepareosproute
* prepareallosproutes
* checkcallingtranslation
* reportospusage
* mangle_pidf
* mangle_message_cpim
* add_path (without parameters)
* add_path_received (without parameters)
* prefix2domain
* allow_routing (without parameters)
* allow_trusted
* pike_check_req
* handle_publish
* handle_subscribe
* stored_pres_info
* bind_pua
* send_publish
* send_subscribe
* pua_set_publish
* loose_route
* record_route
* load_rr
* sip_trace
* sl_reply_error
* sms_send_msg
* sd_lookup
* sstCheckMin
* append_time
* has_body (without parameters)
* is_peer_verified
* t_newtran
* t_release
* t_relay (without parameters)
* t_flush_flags
* t_check_trans
* t_was_cancelled
* t_load_contacts
* t_next_contacts
* uac_restore_from
* uac_auth
* has_totag
* tel2sip
* check_to
* check_from
* radius_does_uri_exist
* ul_* (All functions exported by the usrloc module for user access)
* xmpp_send_message
```

#### log(level,message) (deprecated type)

Logs the message with Kamailio's logging facility. The logging level is one of the following:

```
* L_ALERT
* L_CRIT
* L_ERR
* L_WARN
* L_NOTICE
* L_INFO
* L_DBG
```

The logging function should be accessed via the Kamailio module variant. This one, located in Kamailio::Message, is deprecated.

#### rewrite_ruri(newruri)

Sets a new destination (recipient) URI. Useful for rerouting the current message/call.

```
if ($m->getRURI() =~ m/\@somedomain.net/) {
  $m->rewrite_ruri("sip:dispatcher\@organization.net");
}
```

#### setFlag(flag)

Sets a message flag. The constants as known from the C API may be used, when Constants.pm is included.

#### resetFlag(flag)

Resets a message flag.

#### isFlagSet(flag)

Returns whether a message flag is set or not.

#### pseudoVar(string)

Returns a new string where all pseudo variables are substituted by their values. Can be used to receive the values of single variables, too.

**Please remember that you need to escape the '\$' sign in perl strings!**

#### append_branch(branch,qval)

Append a branch to current message.

#### getParsedRURI()

Returns the current destination URI as a Kamailio::URI object.

### Kamailio::URI

This package provides functions for access to sip_uri structures.

#### user()

Returns the user part of this URI.

#### host()

Returns the host part of this URI.

#### passwd()

Returns the passwd part of this URI.

#### port()

Returns the port part of this URI.

#### params()

Returns the params part of this URI.

#### headers()

Returns the headers part of this URI.

#### transport()

Returns the transport part of this URI.

#### ttl()

Returns the ttl part of this URI.

#### user_param()

Returns the user_param part of this URI.

#### maddr()

Returns the maddr part of this URI.

#### method()

Returns the method part of this URI.

#### lr()

Returns the lr part of this URI.

#### r2()

Returns the r2 part of this URI.

#### transport_val()

Returns the transport_val part of this URI.

#### ttl_val()

Returns the ttl_val part of this URI.

#### user_param_val()

Returns the user_param_val part of this URI.

#### maddr_val()

Returns the maddr_val part of this URI.

#### method_val()

Returns the method_val part of this URI.

#### lr_val()

Returns the lr_val part of this URI.

#### r2_val()

Returns the r2_val part of this URI.

### Kamailio::AVP

This package provides access functions for Kamailio's AVPs. These variables can be created, evaluated, modified and removed through this package.

Please note that these functions do NOT support the notation used in the configuration file, but directly work on strings or numbers. See documentation of add method below.

#### add(name,val)

Add an AVP.

Add a Kamailio AVP to its environment. name and val may both be integers or strings; this function will try to guess what is correct. Please note that

```
Kamailio::AVP::add("10", "10")
```

is something different than

```
Kamailio::AVP::add(10, 10)
```

due to this evaluation: The first will create \_string\_ AVPs with the name 10, while the latter will create a numerical AVP.

You can modify/overwrite AVPs with this function.

#### get(name)

get a Kamailio AVP:

```
my $numavp = Kamailio::AVP::get(5);
my $stravp = Kamailio::AVP::get("foo");
```

#### destroy(name)

Destroy an AVP.

```
Kamailio::AVP::destroy(5);
Kamailio::AVP::destroy("foo");
```

### Kamailio::Utils::PhoneNumbers

Kamailio::Utils::PhoneNumbers - Functions for canonical forms of phone numbers.

```
use Kamailio::Utils::PhoneNumbers;

my $phonenumbers = new Kamailio::Utils::PhoneNumbers(
     publicAccessPrefix => "0",
     internationalPrefix => "+",
     longDistancePrefix => "0",
     areaCode => "761",
     pbxCode => "456842",
     countryCode => "49"
   );

$canonical = $phonenumbers->canonicalForm("07612034567");
$number    = $phonenumbers->dialNumber("+497612034567");
```

A telephone number starting with a plus sign and containing all dial prefixes is in canonical form. This is usually not the number to dial at any location, so the dialing number depends on the context of the user/system.

The idea to canonicalize numbers were taken from hylafax.

Example: +497614514829 is the canonical form of my phone number, 829 is the number to dial at Pyramid, 4514829 is the dialing number from Freiburg are and so on.

To canonicalize any number, we strip off any dial prefix we find and then add the prefixes for the location. So, when the user enters the number 04514829 in context pyramid, we remove the publicAccessPrefix (at Pyramid this is 0) and the pbxPrefix (4514 here). The result is 829. Then we add all the general dial prefixes - 49 (country) 761 (area) 4514 (pbx) and 829, the number itself =\> +497614514829

To get the dialing number from a canonical phone number, we subtract all general prefixes until we have something

As said before, the interpretation of a phone number depends on the context of the location. For the functions in this package, the context is created through the `new` operator.

The following fields should be set:

```
'longDistancePrefix'
'areaCode'
'pbxCode'
'internationalPrefix'
'publicAccessPrefix'
'countryCode'
```

This module exports the following functions when `use`ed:

#### new(publicAccessPrefix,internationalPrefix,longDistancePrefix,countryCode,areaCode,pbxCode)

The new operator returns an object of this type and sets its locational context according to the passed parameters. See `Kamailio::Utils::PhoneNumbers` above.

#### canonicalForm( number \[, context\] )

Convert a phone number (given as first argument) into its canonical form. When no context is passed in as the second argument, the default context from the systems configuration file is used.

#### dialNumber( number \[, context\] )

Convert a canonical phone number (given in the first argument) into a number to to dial. WHen no context is given in the second argument, a default context from the systems configuration is used.

### Kamailio::LDAPUtils::LDAPConf

Kamailio::LDAPUtils::LDAPConf - Read openldap config from standard config files.

```
use Kamailio::LDAPUtils::LDAPConf;
my $conf = new Kamailio::LDAPUtils::LDAPConf();
```

This module may be used to retrieve the global LDAP configuration as used by other LDAP software, such as `nsswitch.ldap` and `pam-ldap`. The configuration is usually stored in `/etc/openldap/ldap.conf`

When used from an account with sufficient privileges (e.g. root), the ldap manager password is also retrieved.

#### Constructor new()

Returns a new, initialized `Kamailio::LDAPUtils::LDAPConf` object.

#### Method base()

Returns the servers base-dn to use when doing queries.

#### Method host()

Returns the ldap host to contact.

#### Method port()

Returns the ldap servers port.

#### Method uri()

Returns an uri to contact the ldap server. When there is no ldap_uri in the configuration file, an `ldap:` uri is constructed from host and port.

#### Method rootbindpw()

Returns the ldap "root" password.

Note that the `rootbindpw` is only available when the current account has sufficient privileges to access `/etc/openldap/ldap.secret`.

#### Method rootbinddn()

Returns the DN to use for "root"-access to the ldap server.

#### Method binddn()

Returns the DN to use for authentication to the ldap server. When no bind dn has been specified in the configuration file, returns the `rootbinddn`.

#### Method bindpw()

Returns the password to use for authentication to the ldap server. When no bind password has been specified, returns the `rootbindpw` if any.

### Kamailio::LDAPUtils::LDAPConnection

Kamailio::LDAPUtils::LDAPConnection - Perl module to perform simple LDAP queries.

OO-Style interface:

```
use Kamailio::LDAPUtils::LDAPConnection;
my $ldap = new Kamailio::LDAPUtils::LDAPConnection;
my @rows = $ldap-search("uid=andi","ou=people,ou=coreworks,ou=de");
```

Procedural interface:

```
use Kamailio::LDAPUtils::LDAPConnection;
my @rows = $ldap->search(
      new Kamailio::LDAPUtils::LDAPConfig(), "uid=andi","ou=people,ou=coreworks,ou=de");
```

This perl module offers a somewhat simplified interface to the `Net::LDAP` functionality. It is intended for cases where just a few attributes should be retrieved without the overhead of the full featured `Net::LDAP`.

#### Constructor new( \[config, \[authenticated\]\] )

Set up a new LDAP connection.

The first argument, when given, should be a hash reference pointing to to the connection parameters, possibly a `Kamailio::LDAPUtils::LDAPConfig` object. This argument may be `undef` in which case a new (default) `Kamailio::LDAPUtils::LDAPConfig` object is used.

When the optional second argument is a true value, the connection will be authenticated. Otherwise an anonymous bind is done.

On success, a new `LDAPConnection` object is returned, otherwise the result is `undef`.

#### Function/Method search( conf, filter, base, \[requested_attributes ...\])

perform an ldap search, return the dn of the first matching directory entry, unless a specific attribute has been requested, in which case the values(s) for this attribute are returned.

When the first argument (conf) is a `Kamailio::LDAPUtils::LDAPConnection`, it will be used to perform the queries. You can pass the first argument implicitly by using the "method" syntax.

Otherwise the `conf` argument should be a reference to a hash containing the connection setup parameters as contained in a `Kamailio::LDAPUtils::LDAPConf` object. In this mode, the `Kamailio::LDAPUtils::LDAPConnection` from previous queries will be reused.

##### Arguments:

conf  
configuration object, used to find host,port,suffix and use_ldap_checks

filter  
ldap search filter, eg '(mail=some@domain)'

base  
search base for this query. If undef use default suffix, concat base with default suffix if the last char is a ','

requested_attributes  
retrieve the given attributes instead of the dn from the ldap directory.

##### Result:

Without any specific `requested_attributes`, return the dn of all matching entries in the LDAP directory.

When some `requested_attributes` are given, return an array with those attributes. When multiple entries match the query, the attribute lists are concatenated.

### Kamailio::VDB

This package is an (abstract) base class for all virtual databases. Derived packages can be configured to be used by Kamailio as a database.

The base class itself should NOT be used in this context, as it does not provide any functionality.

### Kamailio::Constants

This package provides a number of constants taken from enums and defines of Kamailio header files. Unfortunately, there is no mechanism for updating the constants automatically, so check the values if you are in doubt.

### Kamailio::VDB::Adapter::Speeddial

This adapter can be used with the speeddial module.

### Kamailio::VDB::Adapter::Alias

This package is intended for usage with the alias_db module. The query VTab has to take two arguments and return an array of two arguments (user name/domain).

#### query(conds,retkeys,order)

Queries the vtab with the given arguments for request conditions, keys to return and sort order column name.

### Kamailio::VDB::Adapter::AccountingSIPtrace

This package is an Adapter for the acc and siptrace modules, featuring only an insert operation.

### Kamailio::VDB::Adapter::Describe

This package is intended for debug usage. It will print information about requested functions and operations of a client module.

Use this module to request schema information when creating new adapters.

### Kamailio::VDB::Adapter::Auth

This adapter is intended for usage with the auth_db module. The VTab should take a username as an argument and return a (plain text!) password.

### Kamailio::VDB::ReqCond

This package represents a request condition for database access, consisting of a column name, an operator (=, \<, \>, ...), a data type and a value.

This package inherits from Kamailio::VDB::Pair and thus includes its methods.

#### new(key,op,type,name)

Constructs a new Column object.

#### op()

Returns or sets the current operator.

### Kamailio::VDB::Pair

This package represents database key/value pairs, consisting of a key, a value type, and the value.

This package inherits from Kamailio::VDB::Value and thus has the same methods.

#### new(key,type,name)

Constructs a new Column object.

#### key()

Returns or sets the current key.

### Kamailio::VDB::VTab

This package handles virtual tables and is used by the Kamailio::VDB class to store information about valid tables. The package is not intended for end user access.

#### new()

```
Constructs a new VTab object
```

#### call(op,\[args\])

Invokes an operation on the table (insert, update, ...) with the given arguments.

### Kamailio::VDB::Value

This package represents a database value. Additional to the data itself, information about its type is stored.

#### stringification

When accessing a Kamailio::VDB::Value object as a string, it simply returns its data regardless of its type. =cut

use strict;

package Kamailio::VDB::Value;

use overload '""' =\> \\stringify;

sub stringify { shift-\>{data} }

use Kamailio; use Kamailio::Constants;

our @ISA = qw ( Kamailio::Utils::Debug );

#### new(type,data)

Constructs a new Value object. Its data type and the data are passed as parameters.

#### type()

Returns or sets the current data type. Please consider using the constants from Kamailio::Constants

#### data()

Returns or sets the current data.

### Kamailio::VDB::Column

This package represents database column definition, consisting of a column name and its data type.

#### Stringification

When accessing a Kamailio::VDB::Column object as a string, it simply returns its column name regardless of its type. =cut

package Kamailio::VDB::Column;

use overload '""' =\> \\stringify;

sub stringify { shift-\>{name} }

use Kamailio; use Kamailio::Constants;

our @ISA = qw ( Kamailio::Utils::Debug );

#### new(type,name)

Constructs a new Column object. Its type and the name are passed as parameters.

#### type( )

Returns or sets the current type. Please consider using the constants from Kamailio::Constants

#### name()

Returns or sets the current column name.

#### Kamailio::VDB::Result

This class represents a VDB result set. It contains a column definition, plus an array of rows. Rows themselves are simply references to arrays of scalars.

#### new(coldefs,\[row, row, ...\])

The constructor creates a new Result object. Its first parameter is a reference to an array of Kamailio::VDB::Column objects. Additional parameters may be passed to provide initial rows, which are references to arrays of scalars.

#### coldefs()

```
Returns or sets the column definition of the object.
```

#### rows()

```
Returns or sets the rows of the object.
```

## Perl samples

### Sample directory

There are a number of example scripts in the “samples/”. They are documented well. Read them, it will explain a lot to you :)

If you want to use any of these scripts directly in your implementation, you can use Perl's “require” mechanism to import them (just remember that you need to use quotes when require'ing .pl files).

#### Script descriptions

The included sample scripts are described below:

##### branches.pl

The minimal function in branches.pl demonstrates that you can access the "append_branch" function from within perl, just as you would have done from your normal configuration file. You'll find documentation on the concepts of branching in the Kamailio documentation.

##### firstline.pl

Message's first_line structure may be evaluated. Message can be either of SIP_REQUEST or SIP_REPLY. Depending on that, different information can be received. This script demonstrates these functions.

##### flags.pl

The perl module provides access to Kamailio's flagging mechanism. The flag names available for Kamailio modules are made available through the Kamailio::Constants package, so you can flag messages as "green", "magenta" etc.

The first function, setflag, demonstrates how the "green" flag is set. In the second function, readflag, the "green" and "magenta" flags are evaluated.

##### functions.pl

This sample script demonstrates different things related to calling functions from within perl, and the different types of functions you can offer for Kamailio access.

“exportedfuncs” simply demonstrates that you can use the moduleFunction method to call functions offered by other modules. The results are equivalent to calling these functions from your config file. In the demonstrated case, telephone calls with a destination number beginning with 555... are rejected with an internal server error. Other destination addresses are passed to the alias_db module.

Please note that the moduleFunction method is not fully available in Kamailio 1.2. See the method's documentation for details.

“paramfunc” shows that you can pass arbitrary strings to perl functions. Do with them whatever you want :)

“autotest” demonstrates that unknown functions in Kamailio::Message objects are automatically transformed into calls to module functions.

The “diefunc”s show that dying perl scripts - by "manual" dying, or because of script errors - are handled by the Kamailio package. The error message is logged through Kamailio's logging mechanism. Please note that this only works correctly if you do NOT overwrite the default die handler. Oh, yes, that works for warnings, too.

##### headers.pl

Header extraction is among the most crucial functionalities while processing SIP messages. This sample script demonstrates access to header names and values within two sample functions.

“headernames” extracts all header names and logs their names.

“someheaders” logs the contents of the two headers, “To” and “WWW-Contact”. As you can see, headers that occur more than once are retrieved as an array, which may be accessed by Perl's array accessing methods.

##### logging.pl

For debugging purposes, you probably want to write messages to the syslog. The “logdemo” shows three ways to access the Kamailio log function: it is available through the Kamailio class as well as through the Kamailio::Message class.

Remember that you can use exported functions from other modules. You may thus as well use the “xlog” module and it's xlog function.

The L_INFO, L_DBG, L_ERR, L_CRIT... constants are available through the Kamailio::Constants package.

##### messagedump.pl

This script demonstrates how to access the whole message header of the current message. Please note that modifications on the message made by earlier function calls in your configuration script may NOT be reflected in this dump.

##### persistence.pl

When processing SIP messages, you may want to use persistent data across multiple calls to your Perl functions. Your first option is to use global variables in your script. Unfortunately, these globals are not visible from the multiple instances of Kamailio. You may want to use a mechanism such as the IPC::Shareable shared memory access package to correct this.

##### phonenumbers.pl

The Kamailio::Utils::PhoneNumbers package provides two methods for the transformation of local to canonical telephone numbers, and vice versa. This script demonstrates its use.

##### pseudovars.pl

This script demonstrates the Perl module's “pseudoVar” method. It may be used to retrieve the values of current pseudo variables.

You might notice that there is no particular function for setting pseudo variables; you may use the exported functions from the avpops module, though.

## Frequently Asked Questions

**Q:** Are there known bugs in the Perl module?

**A:** The Perl module does have a few shortcomings that may be regarded as bugs.

- Missing module functions. Not all functions of other modules are available for Perl access. The reason for this is a design property of Kamailio. Making available more functions is work in progress.

- Perl and threads. Perl itself is, when compiled with the correct parameters, thread safe; unfortunately, not all Perl modules are. The DBI modules, especially (but not restricted to) DBI::ODBC are known NOT to be thread safe.

  Using DBI::ODBC -- and possibly other non-thread-safe Perl extensions -- may result in erroneous behavior of Kamailio, including (but not restricted to) server crashes and wrong routing.

**Q:** Where can I find more about Kamailio?

**A:** Take a look at <https://www.kamailio.org/>.

**Q:** Where can I post a question about this module?

**A:** First at all check if your question was already answered on one of our mailing lists:

- User Mailing List - <https://lists.kamailio.org/mailman3/postorius/lists/sr-users.lists.kamailio.org/>
- Developer Mailing List - <https://lists.kamailio.org/mailman3/postorius/lists/sr-dev.lists.kamailio.org/>

E-mails regarding any stable Kamailio release should be sent to <sr-users@lists.kamailio.org> and e-mails regarding development versions should be sent to <sr-dev@lists.kamailio.org>.

**Q:** How can I report a bug?

**A:** Please follow the guidelines provided at: <https://github.com/kamailio/kamailio/issues>.
