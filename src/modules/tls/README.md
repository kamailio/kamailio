# TLS Module

**Authors**

- Andrei Pelinescu-Onciul, iptelorg GmbH, <andrei@iptel.org>
- Carsten Bock, ng-voice GmbH, <carsten@ng-voice.com>
- Olle E. Johansson, Edvina AB, <oej@edvina.net>

Copyright © 2007 iptelorg GmbH

Copyright © 2014 ng-voice GmbH

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Quick Start](#quick-start)
  - [Important Notes](#important-notes)
  - [Compiling the TLS Module](#compiling-the-tls-module)
  - [TLS Debugging](#tls-debugging)
  - [Known Limitations](#known-limitations)
  - [Quick Certificate Howto](#quick-certificate-howto)
  - [HSM Howto](#hsm-howto)
  - [Parameters](#parameters)
    - [`tls_method` (string)](#tls_method-string)
    - [`certificate` (string)](#certificate-string)
    - [`private_key` (string)](#private_key-string)
    - [`private_key_password` (string)](#private_key_password-string)
    - [`certificate2` (string)](#certificate2-string)
    - [`private_key2` (string)](#private_key2-string)
    - [`private_key_password2` (string)](#private_key_password2-string)
    - [`key_password_mode` (int)](#key_password_mode-int)
    - [`ca_list` (string)](#ca_list-string)
    - [`ca_path` (str)](#ca_path-str)
    - [`crl` (string)](#crl-string)
    - [`verify_certificate` (boolean)](#verify_certificate-boolean)
    - [`verify_depth` (integer)](#verify_depth-integer)
    - [`require_certificate` (boolean)](#require_certificate-boolean)
    - [`cipher_list` (string)](#cipher_list-string)
    - [`server_name` (string)](#server_name-string)
    - [`connection_timeout` (int)](#connection_timeout-int)
    - [`tls_disable_compression` (boolean)](#tls_disable_compression-boolean)
    - [`ssl_release_buffers` (integer)](#ssl_release_buffers-integer)
    - [`ssl_freelist_max_len` (integer)](#ssl_freelist_max_len-integer)
    - [`ssl_max_send_fragment` (integer)](#ssl_max_send_fragment-integer)
    - [`ssl_read_ahead` (boolean)](#ssl_read_ahead-boolean)
    - [`send_close_notify` (boolean)](#send_close_notify-boolean)
    - [`con_ct_wq_max` (integer)](#con_ct_wq_max-integer)
    - [`ct_wq_max` (integer)](#ct_wq_max-integer)
    - [`ct_wq_blk_size` (integer)](#ct_wq_blk_size-integer)
    - [`tls_log` (int)](#tls_log-int)
    - [`tls_debug` (int)](#tls_debug-int)
    - [`tls_force_run` (boolean)](#tls_force_run-boolean)
    - [`session_cache` (boolean)](#session_cache-boolean)
    - [`session_id` (str)](#session_id-str)
    - [`renegotiation` (boolean)](#renegotiation-boolean)
    - [`init_mode` (int)](#init_mode-int)
    - [`use_shared_context` (int)](#use_shared_context-int)
    - [`config` (string)](#config-string)
    - [`xavp_cfg` (string)](#xavp_cfg-string)
    - [`event_callback` (str)](#event_callback-str)
    - [`rand_engine` (str)](#rand_engine-str)
    - [`engine` (string)](#engine-string)
    - [`engine_config` (string)](#engine_config-string)
    - [`engine_algorithms` (string)](#engine_algorithms-string)
    - [`verify_client` (string)](#verify_client-string)
    - [`provider_quirks` (integer)](#provider_quirks-integer)
    - [`provider_quirks_config` (string)](#provider_quirks_config-string)
    - [`keylog_mode` (int)](#keylog_mode-int)
    - [`keylog_file` (str)](#keylog_file-str)
    - [`keylog_peer` (str)](#keylog_peer-str)
  - [Functions](#functions)
    - [`is_peer_verified()`](#is_peer_verified)
    - [`tls_set_connect_server_id(srvid)`](#tls_set_connect_server_idsrvid)
    - [`tls_set_connect_server_name(sname)`](#tls_set_connect_server_namesname)
  - [RPC Commands](#rpc-commands)
    - [`tls.info`](#tlsinfo)
    - [`tls.list`](#tlslist)
    - [`tls.options`](#tlsoptions)
    - [`tls.kill`](#tlskill)
    - [`tls.reload`](#tlsreload)
  - [Status](#status)
    - [License](#license)
    - [History](#history)
  - [Event Routes](#event-routes)
    - [event_route\[tls:connection-out\]](#event_routetlsconnection-out)
  - [TLS With Database Backend](#tls-with-database-backend)

## Admin Guide

### Overview

This module implements the TLS transport for Kamailio using the [OpenSSL](https://www.openssl.org/) library. To enable the Kamailio TLS support this module must be loaded and *enable_tls=yes* core setting must be added to the Kamailio config file.

Read the "Important Notes" section because it has relevant information about configuring properly the module for various libssl versions, components and operating systems.

### Quick Start

The default kamailio.cfg file has basic tls support included, it has to be enabled with "#!define WITH_TLS" directive.

The most important parameters to set the path to the public certificate and private key files. You can either have them in different file or in the same file in PEM format. The parameters for them are `certificate` and `private_key`. They can be given as modparam or provided in the profiles of tls.cfg file.

For dual-cert support (e.g., serving both RSA and ECDSA certificates), set `certificate2` and `private_key2` in addition to the primary certificate. OpenSSL automatically selects the appropriate certificate during the TLS handshake based on the client's advertised signature algorithms.

When installing tls module of kamailio, a sample 'tls.cfg' file is deployed in the same folder with 'kamailio.cfg'. For freshly generated self signed certificates make must be called from tls folder

```
make install-tls-cert
```

HINT: be sure you have *enable_tls=yes* to your kamailio.cfg.

**Example: Quick Start Basic Config**

```
#...
loadmodule "sl.so"
loadmodule "tls.so"

modparam("tls", "private_key", "./server-test.pem")
modparam("tls", "certificate", "./server-test.pem")
modparam("tls", "ca_list", "./calist.pem")

enable_tls=yes

request_route {
    if(proto != TLS) {
        sl_send_reply("403", "Accepting TLS Only");
        exit;
    }
    ...
}
```

### Important Notes

The TLS module needs some special options enabled when compiling Kamailio. These options are enabled by default, however in case you are using a modified Kamailio version or Makefile, make sure that you enable -DUSE_TLS and -DTLS_HOOKS (or compile with make TLS_HOOKS=1 which will take care of both options).

To quickly check if your Kamailio version was compiled with these options, run kamailio -V and look for USE_TLS and TLS_HOOKS among the flags.

The module requires OpenSSL 1.1.1 or newer. It is recommended to compile this module on the same machine or a similar machine to where kamailio will be run or to link it statically with *libssl*. Kamailio refuses to start if the OpenSSL versions are too different (to force Kamailio startup anyway, see the `tls_force_run` module parameter).

Note 1: the tls module must be loaded before any other Kamailio module that uses libssl (OpenSSL library). A safe option is to have the tls module loaded first (be in the first "loadmodule" in kamailio.cfg).

Note 2: for libssl v3.x, the core parameter "tls_threads_mode" has to be set, see the Core Cookbook for possible values.

Note 3: using this module compiled with newer versions of libssl (e.g., v1.1+) may require Kamailio to be started with *--atexit=no* command line parameters to avoid calling C atexit callbacks inside the process ending during daemonize procedure as well as during shut down, which can lead to crashes because it destroys and then accesses shared memory. For example, such case has been reported for Ubuntu 20.04 or RedHat 8.

Note 4: with some particular combination of OS, openssl and mysql-client libraries, there were reports of random crashes, in such case try to set the db_mysql module parameter opt_ssl_mode to 1.

### Compiling the TLS Module

In most case compiling the TLS module is as simple as:

```
make -C modules/tls
```

or

```
make modules modules=modules/tls
```

or (compiling whole Kamailio and the tls module)

```
make all include_modules=tls
```

.

However in some cases the OpenSSL library requires linking with other libraries. In this case just add *TLS_EXTRA_LIBS*="library list" to make's command line. E.g.:

```
make TLS_EXTRA_LIBS="-lz" all include_modules=tls
```

In general, if Kamailio fails to start with a symbol not found error when trying to load the TLS module (check the log), it means some needed library was not linked and it must be added to *TLS_EXTRA_LIBS*

### TLS Debugging

Debugging messages can be selectively enabled by recompiling the TLS module with a combination of the following defines:

- TLS_WR_DEBUG - debug messages for the write/send part.
- TLS_RD_DEBUG - debug messages for the read/receive part.
- TLS_BIO_DEBUG - debug messages for the custom BIO.

**Example: Compiling TLS with Debug Messages**

```
make -C modules/tls extra_defs="-DTLS_WR_DEBUG -DTLS_RD_DEBUG"
```

To change the level at which the debug messages are logged, change the `tls_debug` module parameter.

### Known Limitations

The TLS certificate verifications ignores the certificate name, Subject Altname and IP extensions, it just checks if the certificate is signed by a recognized CA, except for client profiles with verify_server_name enabled (see the `config` parameter), where the server certificate name is checked against the server name of the connection during the TLS handshake. Otherwise one can use the select framework to try to overcome this limitation (check in the script for the contents of various certificate fields), but this is not only slow, but also not exactly standard conforming (the verification should happen during TLS connection establishment and not after).

This documentation is incomplete. The provided selects are not documented in this file. A list with all the ones implemented by the TLS module can be found in the Cookbook <https://www.kamailio.org/wikidocs/> in the section *Selects* for the respective version of Kamailio.

### Quick Certificate Howto

There are various ways to create, sign certificates and manage small CAs (Certificate Authorities). If you are in a hurry and everything you have are the installed OpenSSL libraries and utilities, read on.

Assumptions: we run our own CA.

Warning: in this example no key is encrypted. The client and server private keys must not be encrypted (Kamailio doesn't support encrypted keys), so make sure the corresponding files are readable only by trusted people. You should use a password to protect your CA private key.

```
Assumptions
------------

The default openssl configuration (usually /etc/ssl/openssl.cnf)
default_ca section is the one distributed with openssl and uses the default
directories:

...

default_ca      = CA_default            # The default ca section

[ CA_default ]

dir             = ./demoCA              # Where everything is kept
certs           = $dir/certs            # Where the issued certs are kept
crl_dir         = $dir/crl              # Where the issued crl are kept
database        = $dir/index.txt        # database index file.
#unique_subject = no                    # Set to 'no' to allow creation of
                                        # several certificates with same subject.
new_certs_dir   = $dir/newcerts         # default place for new certs.

certificate     = $dir/cacert.pem       # The CA certificate
serial          = $dir/serial           # The current serial number
crlnumber       = $dir/crlnumber        # the current CRL number
crl             = $dir/crl.pem          # The current CRL
private_key     = $dir/private/cakey.pem# The private key
RANDFILE        = $dir/private/.rand    # private random number file

...

If this is not the case create a new OpenSSL config file that uses the above
paths for the default CA and add to all the openssl commands:
 -config filename. E.g.:
    openssl ca -config my_openssl.cnf -in kamailio1_cert_req.pem -out kamailio1_cert.pem


Creating the CA certificate
---------------------------
1. Create the CA directory
    mkdir ca
    cd ca

2. Create the CA directory structure and files  (see ca(1))
    mkdir demoCA        #default CA name, edit /etc/ssl/openssl.cnf
    mkdir  demoCA/private
    mkdir demoCA/newcerts
    touch demoCA/index.txt
    echo 01 >demoCA/serial
    echo 01 >demoCA/crlnumber

2. Create CA private key
    openssl genrsa -out demoCA/private/cakey.pem 2048
    chmod 600 demoCA/private/cakey.pem

3. Create CA self-signed certificate
    openssl req -out demoCA/cacert.pem   -x509 -new -key demoCA/private/cakey.pem


Creating a server/client TLS certificate
----------------------------------------
1. Create a certificate request (and its private key in privkey.pem)

    openssl req -out kamailio1_cert_req.pem -new -nodes

    WARNING: the organization name should be the same as in the CA certificate.

2. Sign it with the CA certificate
    openssl ca -in kamailio1_cert_req.pem -out kamailio1_cert.pem

3. Copy kamailio1_cert.pem to your Kamailio configuration dir


Setting Kamailio to use the TLS certificate
---------------------------------------------
1. Create the CA list file:
    for each of your CA certificates that you intend to use do:
        cat cacert.pem >>calist.pem

2. Copy your Kamailio certificate, private key and ca list file to your
    intended machine (preferably in your Kamailio configuration directory,
     this is the default place Kamailio searches for).

3. Set up kamailio.cfg to use the certificate
    if your Kamailio certificate name is different from cert.pem or it is not
    placed in Kamailio config directory, add to your kamailio.cfg:
        modparam("tls", "certificate", "/path/cert_file_name")

4. Set up Kamailio to use the private key
    if your private key is not contained in the same file as the certificate
    (or the certificate name is not the default cert.pem), add to your
     kamailio.cfg:
        modparam("tls", "private_key", "/path/private_key_file")

5. Set up Kamailio to use the CA list (optional)
   The CA list is not used for your server certificate - it's used to approve other servers
   and clients connecting to your server with a client certificate or for approving
   a certificate used by a server your server connects to.
    add to your Kamailio.cfg:
        modparam("tls", "ca_list", "/path/ca_list_file")

6. Set up TLS authentication options:
        modparam("tls", "verify_certificate", 1)
        modparam("tls", "require_certificate", 1)
    (for more information see the module parameters documentation)


Revoking a certificate and using a CRL
--------------------------------------
1. Revoking a certificate:
    openssl ca -revoke bad_cert.pem

2. Generate/update the certificate revocation list:
    openssl ca -gencrl -out my_crl.pem

3. Copy my_crl.pem to your Kamailio config directory.

4. Set up kamailio.cfg to use the CRL:
        modparam("tls", "crl", "path/my_crl.pem")
```

### HSM Howto

This documents OpenSSL engine support for private keys in HSM.

Assumptions: an OpenSSL engine configured with private key. We still require the certificate file and list of CA certificates per a regular TLS configuration.

```
Thales Luna Example
--------------------

...
# Example for Thales Luna
modparam("tls", "engine", "gem")
modparam("tls", "engine_config", "/usr/local/etc/kamailio/thales.cnf")
modparam("tls", "engine_algorithms", "EC")
...

/usr/local/etc/kamailio/thales.cnf is an OpenSSL config format file used to
bootstrap the engine, e.g., pass the PIN.

...
# the key kamailio is mandatory
kamailio = openssl_init

[ openssl_init ]
engines = engine_section

[ engine_section ]
# gem is the name of the Thales Luna OpenSSL engine
gem = gem_section

[ gem_section ]
# from Thales documentation
dynamic_path = /usr/lib64/engines-1.1/gem.so
ENGINE_INIT = 0:20:21:password=1234-ABCD-5678-EFGH
...


Thales nShield Connect
----------------------

Place holder
```

### Parameters

#### `tls_method` (string)

Sets the TLS protocol method. Possible values are:

- *TLSv1.3+* - TLSv1.3 or newer (TLSv1.3, ...) connections are accepted (available starting with openssl/libssl v1.1.1)
- *TLSv1.3* - only TLSv1.3 connections are accepted (available starting with openssl/libssl v1.1.1)
- *TLSv1.2+* - TLSv1.2 or newer (TLSv1.3, ...) connections are accepted (available starting with openssl/libssl v1.1.1)
- *TLSv1.2* - only TLSv1.2 connections are accepted
- *TLSv1.1+* - TLSv1.1 or newer (TLSv1.2, ...) connections are accepted
- *TLSv1.1* - only TLSv1.1 connections are accepted
- *TLSv1+* - TLSv1.0 or newer (TLSv1.1, TLSv1.2, ...) connections are accepted.
- *TLSv1* - only TLSv1 (TLSv1.0) connections are accepted. This is the default value.
- *SSLv23* - any TLS version supported by the OpenSSL library (TLS_method()).

If RFC 3261 conformance is desired, at least TLSv1 must be used. For compatibility with older clients SSLv23 is the option, but again, be aware of security concerns, TLS v1.0 and v1.1 are being considered very insecure and are therefore deprecated since March 2021 (RFC 8996). SSLv2 and SSLv3 are not supported. For current information about what's considered secure, please consult, IETF BCP 195, currently RFC 9325 - "Recommendations for Secure Use of Transport Layer Security (TLS) and Datagram Transport Layer Security (DTLS)"

**Example: Set `tls_method` parameter**

```
...
modparam("tls", "tls_method", "TLSv1")
...
```

#### `certificate` (string)

Sets the certificate file name. The certificate file can also contain the private key in PEM format.

A value starting with `/engine:` (OpenSSL 1.1.1 ENGINE) or `/uri:` (OpenSSL 3 provider, e.g. `/uri:pkcs11:token=MYTOKEN;object=MYKEY;type=private`) selects a key held by an engine or provider (HSM). Such keys require tcp_main_threads = 1 or 2; with tcp_main_threads = 0 the module refuses to start.

If the file name starts with a '.' the path will be relative to the working directory (*at runtime*). If it starts with a '/' it will be an absolute path and if it starts with anything else the path will be relative to the main config file directory (e.g.: for kamailio -f /etc/kamailio/kamailio.cfg it will be relative to /etc/kamailio/).

The default value is /usr/local/etc/kamailio/cert.pem

**Example: Set `certificate` parameter**

```
...
modparam("tls", "certificate", "/usr/local/etc/kamailio/my_certificate.pem")
...
```

#### `private_key` (string)

Sets the private key file name. The private key can be in the same file as the certificate or in a separate file, specified by this configuration parameter.

If the file name starts with a '.' the path will be relative to the working directory (*at runtime*). If it starts with a '/' it will be an absolute path and if it starts with anything else the path will be relative to the main config file directory (e.g.: for kamailio -f /etc/kamailio/kamailio.cfg it will be relative to /etc/kamailio/).

Note: the private key can be contained in the same file as the certificate (just append it to the certificate file, e.g.: cat pkey.pem \>\> cert.pem)

The default value is /usr/local/etc/kamailio/cert.pem

**Example: Set `private_key` parameter**

```
...
modparam("tls", "private_key", "/usr/local/etc/kamailio/my_pkey.pem")
...
```

#### `private_key_password` (string)

The password for the private key.

The default value is empty.

**Example: Set `private_key_password` parameter**

```
...
modparam("tls", "private_key_password", "secret")
...
```

#### `certificate2` (string)

Sets the file name for a second certificate, enabling dual-cert support. This is typically used to configure both an RSA and an ECDSA certificate for the same TLS domain. OpenSSL will automatically select the appropriate certificate during the TLS handshake based on the client's advertised signature algorithms.

The path resolution rules are the same as for `certificate`.

The parameter is optional. When not set, the TLS domain serves only the certificate configured via `certificate`. It does not inherit from the parent domain.

The default value is empty (not set).

**Example: Set `certificate2` parameter**

```
...
modparam("tls", "certificate2", "/usr/local/etc/kamailio/my_ecdsa_cert.pem")
...
```

#### `private_key2` (string)

Sets the file name for the private key corresponding to the second certificate (`certificate2`).

The path resolution rules are the same as for `private_key`.

The default value is empty (not set).

**Example: Set `private_key2` parameter**

```
...
modparam("tls", "private_key2", "/usr/local/etc/kamailio/my_ecdsa_pkey.pem")
...
```

#### `private_key_password2` (string)

The password for the second private key (`private_key2`).

The default value is empty.

**Example: Set `private_key_password2` parameter**

```
...
modparam("tls", "private_key_password2", "secret")
...
```

#### `key_password_mode` (int)

The mode to get the password for the private key. If 0, take it from the config "private_key_password". If 1, promt for it at start up.

The default value is 0.

**Example: Set `key_password_mode` parameter**

```
...
modparam("tls", "key_password_mode", 0)
...
```

#### `ca_list` (string)

Sets the CA list file name. This file contains a list of all the trusted CAs certificates used when connecting to other SIP implementations. If a signature in a certificate chain belongs to one of the listed CAs, the verification of that certificate will succeed.

If the file name starts with a '.' the path will be relative to the working directory (*at runtime*). If it starts with a '/' it will be an absolute path and if it starts with anything else the path will be relative to the main config file directory (e.g.: for kamailio -f /etc/kamailio/kamailio.cfg it will be relative to /etc/kamailio/).

By default the CA file is not set.

An easy way to create the CA list is to append each trusted trusted CA certificate in the PEM format to one file, e.g.:

```
for f in trusted_cas/*.pem ; do cat "$f" >> ca_list.pem ; done
```

See also *verify_certificate*, *verify_depth*, *require_certificate* and *crl*.

**Example: Set `ca_list` parameter**

```
...
modparam("tls", "ca_list", "/usr/local/etc/kamailio/ca_list.pem")
...
```

#### `ca_path` (str)

Sets the path with the trusted CA files, to be given as parameter SSL_CTX_load_verify_locations(). The certificates in ca_path are only looked up when required, e.g. when building the certificate chain or when actually performing the verification of a peer certificate. They are not given to the client (not loaded to be provided to SSL_CTX_set_client_CA_list()), only the ones in ca_list files are sent to the client. It requires to use c_rehash to generate the hash map for certificate search, for more see the manual of libssl for SSL_CTX_load_verify_locations() function.

By default it is not set.

**Example: Set `ca_path` parameter**

```
...
modparam("tls", "ca_path", "/usr/local/etc/kamailio/ca")
...
```

#### `crl` (string)

Sets the certificate revocation list (CRL) file name. This file contains a list of revoked certificates. Any attempt to verify a revoked certificate will fail.

If not set, no CRL list will be used.

If the file name starts with a '.' the path will be relative to the working directory (*at runtime*). If it starts with a '/' it will be an absolute path and if it starts with anything else the path will be relative to the main config file directory (e.g.: for kamailio -f /etc/kamailio/kamailio.cfg it will be relative to /etc/kamailio/).

> [!NOTE]
> If set, `require_certificate` should also be set or it will not have any effect.

By default the CRL file name is not set.

To update the CRL in a running Kamailio, make sure you configure TLS via a separate TLS config file (the `config` modparam) and issue a tls.reload RPC call, e.g.:

```
 $ kamcmd tls.reload
```

A quick way to create the CRL in PEM format, using OpenSSL is:

```
 $ openssl ca -gencrl -keyfile cacert.key -cert cacert.pem -out my_crl.pem
```

my_crl.pem will contain the signed list of the revoked certificates.

To revoke a TLS certificate use something like:

```
 $ openssl ca -revoke bad_cert.pem -keyfile cacert.key -cert cacert.pem
```

and then refresh the crl file using the command above.

To display the CRL contents use:

```
 $ openssl crl -in crl.pem -noout -text
```

See also *ca_list*, *verify_certificate*, *verify_depth* and *require_certificate*.

**Example: Set `crl` parameter**

```
...
modparam("tls", "crl", "/usr/local/etc/kamailio/crl.pem")
...
```

#### `verify_certificate` (boolean)

If enabled it will force certificate verification when connecting to other SIP servers.. For more information see the [verify(1)](https://www.openssl.org/docs/manmaster/man1/verify.html) OpenSSL man page.

Note: the certificate verification will always fail if the ca_list is empty.

See also: `ca_list`, `require_certificate`, `verify_depth`.

By default the certificate verification is off.

**Example: Set `verify_certificate` parameter**

```
...
modparam("tls", "verify_certificate", 1)
...
```

#### `verify_depth` (integer)

Sets how far up the certificate chain will the certificate verification go in the search for a trusted CA.

See also: `ca_list`, `require_certificate`, `verify_certificate`,

The default value is 9.

**Example: Set `verify_depth` parameter**

```
...
modparam("tls", "verify_depth", 9)
...
```

#### `require_certificate` (boolean)

When enabled Kamailio will require a certificate from a client connecting to the TLS port. If the client does not offer a certificate and `verify_certificate` is on, certificate verification will fail.

The default value is off.

**Example: Set `require_certificate` parameter**

```
...
modparam("tls", "require_certificate", 1)
...
```

#### `cipher_list` (string)

Sets the list of accepted ciphers. The list consists of cipher strings separated by colons. For more information on the cipher list format see the [cipher(1)](https://www.openssl.org/docs/manmaster/man1/ciphers.html) OpenSSL man page.

The default value is not set (all the OpenSSL supported ciphers are enabled).

**Example: Set `cipher_list` parameter**

```
...
modparam("tls", "cipher_list", "HIGH")
...
```

#### `server_name` (string)

Sets the Server Name Indication (SNI) value.

This is a TLS extension enabling one TLS server to serve multiple host names with unique certificates.

The default value is empty (not set).

**Example: Set `server_name` parameter**

```
...
modparam("tls", "server_name", "kamailio.org")
...
```

#### `connection_timeout` (int)

Sets the amount of time after which an idle TLS connection will be closed, if no I/O ever occurred after the initial open. If an I/O event occurs, the timeout will be extended with tcp_connection_lifetime. The value is expressed in seconds.

The default value is 10 min.

If the value set is -1, the connection will never be close on idle.

This setting can be changed also at runtime, via the RPC interface and config framework. The config variable name is *tls.connection_timeout*.

**Example: Set `connection_timeout` parameter**

```
...
modparam("tls", "connection_timeout", 60)
...
```

**Example: Set `tls.connection_timeout` at runtime**

```
 $ kamcmd cfg.set_now_int tls connection_timeout 180
```

#### `tls_disable_compression` (boolean)

If set compression over TLS will be disabled. Note that compression uses a lot of memory (about 10x more than with the compression disabled), so if you want to minimize memory usage is a good idea to disable it. TLS compression also expose you for the [CRIME](https://en.wikipedia.org/wiki/CRIME_(security_exploit)) security vulnerability.

By default TLS compression is disabled. OpenSSL 1.1.0 and newer disable compression by default: the value has no effect.

**Example: Set `tls_disable_compression` parameter**

```
...
modparam("tls", "tls_disable_compression", 0) # enable
...
```

#### `ssl_release_buffers` (integer)

Release internal OpenSSL read or write buffers as soon as they are no longer needed. Combined with `ssl_freelist_max_len` has the potential of saving a lot of memory ( ~ 32k per connection in the default configuration, or 16k + `ssl_max_send_fragment`). For Kamailio versions \> 3.0 it makes little sense to disable it (0) since the tls module already has its own internal buffering.

A value of -1 would not change this option from its openssl default. Use 0 or 1 for enable/disable.

By default the value is 1 (enabled).

**Example: Set `ssl_release_buffers` parameter**

```
modparam("tls", "ssl_release_buffers", 1)
```

#### `ssl_freelist_max_len` (integer)

Sets the maximum number of free memory chunks, that OpenSSL will keep per connection. Setting it to 0 would cause any unused memory chunk to be immediately freed, reducing the memory footprint. A too large value would result in extra memory consumption.

Should be combined with `ssl_release_buffers`.

OpenSSL 1.1.0 and newer have no freelists: the value is accepted and has no effect.

**Example: Set `ssl_freelist_max_len` parameter**

```
modparam("tls", "ssl_freelist_max_len", 0)
```

#### `ssl_max_send_fragment` (integer)

Sets the maximum number of bytes (from the clear text) sent into one TLS record. Valid values are between 512 and 16384. Note however that even valid low values might not be big enough to allow a successful handshake (try minimum 1024).

Lower values would lead to less memory usage, but values lower than the typical Kamailio write size would incur a slight performance penalty. Good values are bigger than the size of the biggest SIP packet one normally expects to forward. For example in most setups 2048 would be a good value.

> [!NOTE]
> Values on the lower side, even if valid (\> 512), might not allow for a successful initial handshake. This happens if the certificate does not fit inside one send fragment. Values lower than 1024 should not be used. Even with higher values, if the handshake fails, try increasing the value.

A value of -1 has a special meaning: the OpenSSL default will be used (no attempt on changing the value will be made).

By default the value is -1 (the OpenSSL default, 16k).

**Example: Set `ssl_max_send_fragment` parameter**

```
modparam("tls", "ssl_max_send_fragment", 4096)
```

#### `ssl_read_ahead` (boolean)

Enables read ahead, reducing the number of internal OpenSSL BIO read() calls. This option has only debugging value, in normal circumstances it should not be changed from the default.

When disabled OpenSSL will make at least 2 BIO read() calls per received record: one to get the record header and one to get the rest of the record.

The TLS module buffers internally all read()s and defines its own fast BIO so enabling this option would only cause more memory consumption and a minor slow-down (extra memcpy).

A value of -1 has a special meaning: the OpenSSL default will be used (no attempt on changing the value will be made).

By default the value is 0 (disabled).

**Example: Set `ssl_read_ahead` parameter**

```
modparam("tls", "ssl_read_ahead", 1)
```

#### `send_close_notify` (boolean)

Enables/disables sending close notify alerts prior to closing the corresponding TCP connection. Sending the close notify prior to TCP shutdown is "nicer" from a TLS point of view, but it has a measurable performance impact. Default: off. Can be set at runtime (tls.send_close_notify).

The default value is 0 (off).

It can be changed also at runtime, via the RPC interface and config framework. The config variable name is tls.send_close_notify.

**Example: Set `send_close_notify` parameter**

```
...
modparam("tls", "send_close_notify", 1)
...
```

**Example: Set `tls.send_close_notify` at runtime**

```
 $ kamcmd cfg.set_now_int tls send_close_notify 1
```

#### `con_ct_wq_max` (integer)

Sets the maximum allowed per connection clear-text send queue size in bytes. This queue is used when data cannot be encrypted and sent immediately because of an ongoing TLS level renegotiation.

The default value is 65536 (64 Kb).

It can be changed also at runtime, via the RPC interface and config framework. The config variable name is tls.con_ct_wq_max.

**Example: Set `con_ct_wq_max` parameter**

```
...
modparam("tls", "con_ct_wq_max", 1048576)
...
```

**Example: Set `tls.con_ct_wq_max` at runtime**

```
 $ kamcmd cfg.set_now_int tls con_ct_wq_max 1048576
```

#### `ct_wq_max` (integer)

Sets the maximum total number of bytes queued in all the clear-text send queues. These queues are used when data cannot be encrypted and sent immediately because of an ongoing TLS level renegotiation.

The default value is 10485760 (10 Mb).

It can be changed also at runtime, via the RPC interface and config framework. The config variable name is `tls.ct_wq_max`.

**Example: Set `ct_wq_max` parameter**

```
...
modparam("tls", "ct_wq_max", 4194304)
...
```

**Example: Set `tls.ct_wq_max` at runtime**

```
 $ kamcmd cfg.set_now_int tls ct_wq_max 4194304
```

#### `ct_wq_blk_size` (integer)

Minimum block size for the internal clear-text send queues (debugging / advanced tuning). Good values are multiple of typical datagram sizes.

The default value is 4096.

It can be changed also at runtime, via the RPC interface and config framework. The config variable name is `tls.ct_wq_blk_size`.

**Example: Set `ct_wq_blk_size` parameter**

```
...
modparam("tls", "ct_wq_blk_size", 2048)
...
```

**Example: Set `tls.ct_wq_max` at runtime**

```
 $ kamcmd cfg.set_now_int tls ct_wq_blk_size 2048
```

#### `tls_log` (int)

Sets the log level at which TLS related messages will be logged.

The default value is 3 (L_DBG).

It can be changed also at runtime, via the RPC interface and config framework. The config variable name is `tls.log`.

**Example: Set `tls_log` parameter**

```
...
# ignore TLS messages if Kamailio is started with debug less than 10
modparam("tls", "tls_log", 10)
...
```

**Example: Set `tls.log` at runtime**

```
 $ kamcmd cfg.set_now_int tls log 10
```

#### `tls_debug` (int)

Sets the log level at which TLS debug messages will be logged. Note that TLS debug messages are enabled only if the TLS module is compiled with debugging enabled (e.g. -DTLS_WR_DEBUG, -DTLS_RD_DEBUG or -DTLS_BIO_DEBUG).

The default value is 3 (L_DBG).

It can be changed also at runtime, via the RPC interface and config framework. The config variable name is `tls.debug`.

**Example: Set `tls_debug` parameter**

```
...
# ignore TLS debug messages if Kamailio is started with debug less than 10
modparam("tls", "tls_debug", 10)
...
```

**Example: Set `tls.debug` at runtime**

```
 $ kamcmd cfg.set_now_int tls debug 10
```

#### `tls_force_run` (boolean)

If enabled Kamailio will start even if some of the OpenSSL sanity checks fail (turn it on at your own risk).

If any of the following sanity checks fail, Kamailio will not start:

- the version of the library the TLS module was compiled with is "too different" from the library used at runtime. The versions should have the same major, minor and fix level (e.g.: 1.1.1k and 1.1.1w are ok, but 1.1.1 and 3.0 are not)

By default tls_force_run is disabled.

**Example: Set `tls_force_run` parameter**

```
...
modparam("tls", "tls_force_run", 11)
...
```

#### `session_cache` (boolean)

If enabled Kamailio will do caching of the TLS sessions data, generation a session_id and sending it back to client.

By default TLS session caching is disabled (0).

**Example: Set `session_cache` parameter**

```
...
modparam("tls", "session_cache", 1)
...
```

#### `session_id` (str)

The value for session ID context, making sense when session caching is enabled.

By default TLS session_id is "kamailio-tls-5.x.y".

**Example: Set `session_id` parameter**

```
...
modparam("tls", "session_id", "my-session-id-context")
...
```

#### `renegotiation` (boolean)

If enabled Kamailio will allow renegotiations of TLS connection initiated by the client. This may expose to a security risk if the client is not a trusted peer and keeps renegotiating, consuming CPU and bandwidth resources.

By default TLS renegotiation is disabled (0).

**Example: Set `renegotiation` parameter**

```
...
modparam("tls", "renegotiation", 1)
...
```

#### `init_mode` (int)

Allow setting flags that control how the module is initialized and works at runtime. Many flags (bits) can be set at the same time (set the parameter to the sum of corresponding values). The flags are refered with 0-indexing.

Flag (bit) at index 0 (value 1) has no effect; it is accepted for compatibility.

If flag (bit) at index 1 is set (value 2), the module executes openssl fork prepare API functions (see <https://www.openssl.org/docs/man1.1.1/man3/OPENSSL_fork_prepare.html>).

Default value is 0.

**Example: Set `init_mode` parameter**

```
...
modparam("tls", "init_mode", 2)
...
```

#### `use_shared_context` (int)

With tcp_main_threads=0 (multi-process TLS), the module creates one SSL_CTX per TLS domain in every process: OpenSSL keeps RSA blinding state per thread and tells threads apart by pthread_self(), and the forked processes share that value. Each tls.reload builds and parses the domains (certificates, CA list, CRL) once per process.

If set to 1, the module creates one SSL_CTX per TLS domain for all processes. Kamailio then returns a per-process value of pthread_self() to libcrypto, so OpenSSL serializes the RSA blinding of a key used in several processes. This reduces the shared memory and the time of tls.reload by the number of processes.

With tcp_main_threads=1 or 2 there is one SSL_CTX per domain and the parameter has no effect.

Default value is 0.

**Example: Set `use_shared_context` parameter**

```
...
modparam("tls", "use_shared_context", 1)
...
```

#### `config` (string)

Sets the name of the TLS specific configuration file or configuration directory.

If set the TLS module will load a special configuration file or configuration files from configuration directory, in which different TLS parameters can be specified on a per role (server or client) and domain basis (for now only IPs). The corresponding module parameters will be ignored if a separate configuration file is used.

If the file or directory name starts with a '.' the path will be relative to the working directory (*at runtime*). If it starts with a '/' it will be an absolute path and if it starts with anything else the path will be relative to the main config file directory (e.g.: for kamailio -f /etc/kamailio/kamailio.cfg it will be relative to /etc/kamailio/).

By default no TLS configuration file is specified.

The following parameters can be set in the config file, for each domain:

- tls_method - (str) - TLS methods
- verify_certificate - (bool) - see modparam
- require_certificate - (bool) - see modparam
- verify_client - (str) - see modparam
- private_key - (str) - see modparam
- certificate - (str) - see modparam
- verify_depth - (int) - see modparam
- ca_list - (str) - see modparam
- crl - (str) - see modparam
- cipher_list - (str) - see modparam
- server_name - (str) - SNI (server name identification)
- server_name_mode - (int) - how to match server_name
- server_id - (str) - server id
- verify_server_name - (bool) - client profiles: check the name of the server certificate

The value for server_name_mode specifies how to match the server_name (SNI). If set to 1, match the domain and all its subdomains. If set to 2, match only the subdomains. If set to 0 (or anything else), match only the domain given in server_name.

A server profile matched by server_name is selected from the ClientHello, before the TLS version is negotiated, so its tls_method, cipher_list and verification attributes apply to the connection. This needs the ClientHello callback of OpenSSL 1.1.1 or newer, or AWS-LC; with AWS-LC before 5.14, the cipher_list of the default server profile for the socket applies. With a TLS library without the ClientHello callback, the server profile is selected after the version negotiation and the tls_method of the default server profile for the socket applies.

The value for server_id can be any string, being used to match TLS client config profile, overriding the match on ip:port and server_name. This is the recommended way for selecting a specific TLS client config profile, because the local or remote port is hard to predict for a stream connection - see parameter `xavp_cfg` to learn how to enable it.

The value for verify_server_name is used only by client profiles that also have verify_certificate enabled (default: off). When it is on, the server certificate must match the server name of the connection: the server_name of the `xavp_cfg` attributes if set (also sent as SNI), else the server_name of the profile. A DNS name is matched against the Subject Alternative Name DNS entries, else the Common Name (RFC 6125, no partial wildcards). An IP address is matched against the Subject Alternative Name IP entries only. The check is done by OpenSSL during the TLS handshake, so a mismatch fails the connection before any SIP message is sent. If no server name is available, the connection fails. A warning is printed at load time for a server profile or a client profile without verify_certificate, where the attribute is ignored; require_certificate alone does not enable it. On a client profile with verify_client set to optional_no_ca, any certificate is accepted, so a name mismatch is accepted too.

The check is done once, when the connection is established. An existing connection to the same address and port can be reused for later requests to a different server name, without a new check. Setting the core parameter `tls_connection_match_domain` with one client profile per server name avoids this reuse.

All the parameters that take filenames as values will be resolved using the same rules as for the tls config filename itself: starting with a '.' means relative to the working directory, a '/' means an absolute path and anything else a path relative to the directory of the current Kamailio main config file.

Kamailio acts as a server when it accepts a connection and as a client when it initiates a new connection by itself (it connects to something).

The tls.cfg consists on a set of server and client TLS domain profiles. A server TLS domain profile starts with \[server:domain\]. A client TLS domain profile starts with \[client:domain\]. The tokens 'server' and 'client' are static values. The 'domain' part can be: 'ip:port' - the IP address and port to match with the TLS connection; 'default' - (static string) for client and server profiles to be used when no other profile is matched; 'any' - (static string) for client and server profiles to be matched based on 'server_name', no matter of IP and port of the TLS connection.

There can be only one of each \[server:default\] and \[client:default\] profile definitions. Other profiles can be defined many times with the same domain ('ip:port' or 'any'), but in that case they must have 'server_name' set for matching SNI.

It is highly recommended to have \[server:default\] and \[client:default\] profile definitions. They are needed when SNI is not yet available. If SNI is provided, then the profile definition is searched again to match on 'server_name'.

**Example: Sample TLS Config File**

```
...
[server:default]
method = TLSv1
verify_certificate = yes
require_certificate = yes
private_key = default_key.pem
certificate = default_cert.pem
ca_list = default_ca.pem
crl = default_crl.pem

[client:default]
verify_certificate = yes
require_certificate = yes

# more relaxed for connection on the loopback interface
[server:127.0.0.1:5061]
method = TLSv1
verify_certificate = yes
require_certificate = no
private_key = local_kamailio_org_key.pem
certificate = local_kamailio_org_cert.pem
verify_depth = 3
ca_list = local_ca.pem
server_name = kamailio.org

[client:127.0.0.1:5061]
method = TLSv1
verify_certificate = yes
require_certificate = yes
private_key = default_key.pem
certificate = default_cert.pem
ca_list = default_ca.pem
crl = default_crl.pem
server_name = kamailio.org
server_id = kamailio.org
verify_server_name = yes

# server profile on any address
[server:any]
method = TLSv1
verify_certificate = yes
require_certificate = no
private_key = kamailio_net_key.pem
certificate = kamailio_net_cert.pem
verify_depth = 3
ca_list = local_ca.pem
server_name = kamailio.net
server_name_mode = 1
...
```

For a more complete example check the *tls.cfg* distributed with the Kamailio source (kamailio/modules/tls/tls.cfg).

**Example: Set `config` parameter**

```
...
modparam("tls", "config", "/usr/local/etc/kamailio/tls.cfg")
...
```

The file can be changed at runtime. The new config will not be loaded immediately, but after the first `tls.reload` RPC call.

**Example: Change and reload the TLS configuration at runtime**

```
 $ kamcmd cfg.set_now_string tls config "/usr/local/etc/kamailio/new_tls.cfg"
 $ kamcmd tls.reload
```

#### `xavp_cfg` (string)

Sets the name of XAVP that stores attributes for TLS connections.

The following (inner) attributes can be set:

- server_name - SNI to be used for outbound connections
- server_id - string value to be used to match TLS config profile for client (outbound) connections. If it is set, matching the TLS config profile is done first on server_id and then on ip:port and server_name. This is the recommended way for selecting a specific TLS client config profile as the local or remote port is hard to predict for a stream connection.

The default value is empty (not set).

**Example: Set `xavp_cfg` parameter**

```
...
  modparam("tls", "xavp_cfg", "tls")
 ...
  $xavp(tls=>server_name) = "kamailio.org";
  $xavp(tls[0]=>server_id) = "kamailio.org";
  $du = "sip:kamailio.org:5061;transport=tls";
  route(RELAY);
...
```

#### `event_callback` (str)

The name of the function in the kemi configuration file (embedded scripting language such as Lua, Python, ...) to be executed instead of event_route\[...\] blocks specific for tls module.

The function has one string parameter, the value is the name of the event_route block, respectively "tls:connection-out".

*Default value is 'empty' (no function is executed for events).*

**Example: Set `event_callback` parameter**

```
...
modparam("tls", "event_callback", "ksr_tls_event")
...
-- event callback function implemented in Lua
function ksr_tls_event(evname)
    KSR.info("===== tls module triggered event: " .. evname .. "\n");
    return 1;
end
...
```

#### `rand_engine` (str)

Set the random number generator engine for libssl. It applies only to OpenSSL 1.1.1; with OpenSSL 3 and AWS-LC the value is ignored.

Note: the default random number generator (PRNG) engine of OpenSSL 1.1.1 is not designed for multi-process applications and can result in a crash with the core parameter tls_threads_mode set to 0. In that case the PRNG engine is set to "cryptorand".

The following options are available:

- krand - use internal kam_rand() function
- fastrand - use internal fastrand (ISAAC) function
- cryptorand - use internal cryptorand (Fortuna) function
- kxlibssl - default libssl rand engine wrapped by a Kamailio mutex

Note: the krand and fastrand engines are not recommended for use on systems requiring strong security, as they may not generate numbers with enough randomness and are not cryptographically secure.

The default value is empty (not set): the libssl default, or "cryptorand" with OpenSSL 1.1.1 and tls_threads_mode set to 0.

**Example: Set `rand_engine` parameter**

```
...
modparam("tls", "rand_engine", "fastrand")
...
```

#### `engine` (string)

If OpenSSL is compiled with engine support this will allow algorithms to be offloaded and private keys from HSM to be used. Currently only a single global engine is supported. However, private keys can be specified per_domain.

To use private keys from the HSM, the name is the HSM key label prefixed by `/engine:`. The engine (offloaded algorithms and HSM keys) requires tcp_main_threads = 1 or 2; with tcp_main_threads = 0 the module refuses to start.

```
...
## example for the Gem engine
modparam("tls", "engine", "gem")
# can also be set per-domain in tls.cfg
modparam("tls", "private_key", "/engine:my_HSM_key_label")

## example for engine_pkcs11
modparam("tls", "engine", "pkcs11")
modparam("tls", "private_key", "/engine:pkcs11:token=MYTOKEN;object=MYKEYLABEL")

modparam("tls", "engine_config", "/usr/local/etc/kamailio/openssl.cnf")
modparam("tls", "engine_algorithms", "ALL")
...
```

By default OpenSSL engine support is disabled (NONE). This global param is not supported in the tls config file.

#### `engine_config` (string)

An OpenSSL configuration file to initialize the engine. Typically used to send PIN to HSMs to unlock private keys. See the HSM howto for an example. This global param is not supported in the tls config file.

#### `engine_algorithms` (string)

A list of cryptographic methods to be set as default in the engine. This is a comma-separated list of values from ALL RSA DSA DH EC RAND CIPHERS DIGESTS PKEY PKEY_CRYPTO PKEY_ASN1. Not all methods are supported by every engine.

The default is not to set any methods as default. This global param is not supported in the tls config file.

#### `verify_client` (string)

Provides an alternative to verify_certificate and require_certificate modparam and tls.cfg parameters, and creates an additional opportunistic connection establishment option for connections with with unverifiable certificates (optional_no_ca).

This is useful for allowing connections from SIP phones with self-signed certificates, signed by unrecognized root CAs, expired certificates, etc.

The following values have respective behaviors:

- off - no client certificate request performed.
- on - require a verified certificate from the client.
- optional - ask client for certificate. If one is provided, it must be verified. Allowing missing certificate.
- optional_no_ca - ask client for certificate. Opportunistically try to verify certificate. Allow connection regardless of whether there is no certificate or whether certificate is present (verified or not). Note that verification status can be retrieved via \$tls_peer_verified.

Default value is 'off' (no client certificate request performed).

Recommendation: when using this parameter, do not use verify_certificate or require_certificate parameters. Conversion table is as follows:

- verify_certificate=0, require_certificate=0 =\> verify_client="off"
- verify_certificate=1, require_certificate=0 =\> verify_client="optional"
- verify_certificate=1, require_certificate=1 =\> verify_client="on"

**Example: Set `verify_client` modparam parameter**

```
...
modparam("tls", "verify_client", "on")
...
```

**Example: Set `verify_client` tls.cfg parameter**

```
...
[server:1.2.3.4:5061]
method = TLSv1
verify_client = on
...

[server:5.6.7.8:5061]
method = TLSv1.2
verify_client = optional_no_ca
...
```

#### `provider_quirks` (integer)

*Deprecated, ignored since 6.2.* Engine/provider keys require tcp_main_threads = 1 or 2, where the provider is loaded once in PROC_TCP_MAIN; a value set here logs a warning.

Up to 6.1: reload a provider in the child - needed in MP-mode (tcp_main_threads = 0) for some providers. The configuration file for the provider is provided in the `provider_quirks_config` parameter.

- *0* - no reload (default)
- *1* - reloads a provider in a new library context in the child. pkcs11-provider is known to require this.

**Example: Set `provider_quirks` modparam parameter**

```
...
modparam("tls", "provider_quirks", 1)
# 1: provider_quirks_config parameter must be set
...
```

#### `provider_quirks_config` (string)

*Deprecated, ignored since 6.2* (see `provider_quirks`).

Up to 6.1: a file name of a OpenSSL configuration snippet that contains the provider configuration. The file must contain two mandatory keys: `quirks_sect` - section to load, `quirks_provider` - the provider to load.

**Example: Set `provider_quirks_config` modparam parameter**

```
...
modparam("tls", "provider_quirks_config", "/etc/kamailio/tls/pkcs11-provider.cnf")
...
```

A provider example:

```
# /etc/kamailio/tls/pkcs11-provider.cnf
quirks_sect = pkcs11_sect
quirks_provider = pkcs11

[pkcs11_sect]
module = pkcs11.so
pkcs11-module-path = /usr/lib64/libsoftokn3.so
pkcs11-module-init-args = configDir=/etc/kamailio/certs/tokens
pkcs11-module-token-pin = file:/etc/kamailio/certs/pinfile-softoken.txt
pkcs11-module-quirks = no-deinit no-operation-state
activate = 1
```

#### `keylog_mode` (int)

Control the TLS key logging functionality. Its value is composed from bitwise values (can be made as sum of them):

- *0* - keys logging not enabled
- *1 (bit 1)* - initialise keys logging
- *2 (bit 2)* - keys logging active
- *4 (bit 3)* - write keys to NOTICE log
- *8 (bit 4)* - write keys to file
- *16 (bit 5)* - send keys to udp peer
- *32 (bit 6)* - write before each key line a comment line "# TUPLE src=IP:PORT dst=IP:PORT sr=HEX cs=HEX v=HEX" with the TCP connection (peer on src, kamailio on dst; IPv6 as \[IP\]:PORT), the server random, the cipher suite and the protocol version. A tool decoding a capture that missed the TLS handshake needs this data to match the keys to the connection and to derive the record keys (TLS 1.2: server random and cipher suite, TLS 1.3: cipher suite). It provides necessary data only: recovery is still a non-trivial step and requires the external tool to perform a search for epoch and sequence number. The comment line and its key line are written to the file together and sent to the udp peer in the same datagram, separated by a newline, so that they stay paired when several processes log keys at the same time.
- *1024 (bit 11)* - enable filtering of keys logging. When set, filtering is done on: "CLIENT_RANDOM", "CLIENT_HANDSHAKE_TRAFFIC_SECRET", "SERVER_HANDSHAKE_TRAFFIC_SECRET", "EXPORTER_SECRET", "CLIENT_TRAFFIC_SECRET_0", "SERVER_TRAFFIC_SECRET_0"

Bit position is the index starting from 1 (practically a non-zero value is (2 power (bitpos - 1)) ).

The default value: 0.

**Example: Set `keylog_mode` parameter**

```
...
modparam("tls", "keylog_mode", 15)
...
```

#### `keylog_file` (str)

Path to the file where to write the TLS keys. The values are appended to the content of the file. The value 8 (bit 4) has to be set to keylog_mode parameter.

The default value: NULL.

**Example: Set `keylog_file` parameter**

```
...
modparam("tls", "keylog_file", "/tmp/kamailio-tls-keylog.txt")
...
```

#### `keylog_peer` (str)

Address of the peer where to send the keys log. It has to be in the format "proto:ip:port". Only "udp" protocol (proto) is supported. The value 16 (bit 5) has to be set to keylog_mode parameter.

Each key line is sent in its own datagram. If the value 32 (bit 6) is set to keylog_mode parameter, the datagram has two lines separated by a newline: the "# TUPLE" comment line followed by its key line.

The default value: NULL.

**Example: Set `keylog_peer` parameter**

```
...
modparam("tls", "keylog_peer", "udp:127.0.0.1:8020")
...
```

### Functions

#### `is_peer_verified()`

Returns true if the connection on which the message was received is TLS, the peer presented an X509 certificate and the certificate chain verified ok.

It can be used only in a request route.

**Example: `is_peer_verified` usage**

```
...
    if (proto==TLS && !is_peer_verified()) {
        sl_send_reply("400", "No certificate or verification failed");
        exit;
    }
...
```

#### `tls_set_connect_server_id(srvid)`

Set the server id of the tls profile to be used by next client connect, being reset after use. It is an alternative to the use of xavp to specify server id of a client profile for the cases when xavps are no longer available (e.g., after event_route\[tm:local-request\]).

If the parameter is an empty string, then the value is reset.

It can be used only in ANY_ROUTE.

**Example: `tls_set_connect_server_id` usage**

```
...
    tls_set_connect_server_id("clientone");
...
```

#### `tls_set_connect_server_name(sname)`

Set the server name (SNI) to be used by the next client connect, being reset after use. It is the server_name counterpart of `tls_set_connect_server_id()`, for the cases when xavps are no longer available (e.g., after event_route\[tm:local-request\]). It is also the name checked by the verify_server_name attribute of the client profile.

It is used only when the server id of the connection is the one set by `tls_set_connect_server_id()`, and only when the server_name attribute of the xavp is not set. A value left over by a request sent on an existing connection is not used by a new connection whose server id is given by the xavp.

If the parameter is an empty string, then the value is reset.

It can be used only in ANY_ROUTE.

**Example: `tls_set_connect_server_name` usage**

```
...
event_route[tm:local-request] {
    tls_set_connect_server_id("clientone");
    tls_set_connect_server_name("$dlg_var(tls_name)");
}
...
```

### RPC Commands

#### `tls.info`

List internal information related to the TLS module in a short list - max connections, open connections and the write queue size.

Parameters:

- None.

#### `tls.list`

List details about all active TLS connections.

Parameters:

- None.

#### `tls.options`

List the current TLS configuration.

Parameters:

- None.

#### `tls.kill`

Kill a TLS session by id.

Parameters:

- None.

#### `tls.reload`

Reload the external TLS configuration file (aka tls.cfg). It does not reload modparam() parameters. Note that existing active TLS connections are not terminated and they continue to use the old certificates. The new configuration will be used for new connections.

Reload is generally safe and usable in production environments. If possible should be done in a time where the service has lower usage/connections.

This RPC command is exported with "RPC_EXEC_DELTA" flag, therefore its execution rate can be restricted to specific time intervals by setting the "rpc_exec_delta" core parameter.

Parameters:

- None.

### Status

#### License

Most of the code for this module has been released under BSD by iptelorg. The GPL parts are released with an exception to link with OpenSSL toolkit software components.

#### History

For version 3.1 most of the TLS specific code was completely re-written to add support for asynchronous TLS and fix several long standing bugs.

The code is currently maintained by Andrei Pelinescu-Onciul <andrei@iptel.org>.

Install does not generate self-signed certificates by default anymore. In order to generate them now you should do "make install-tls-cert"

### Event Routes

#### event_route\[tls:connection-out\]

Event route to be executed when a TLS connection is opened by Kamailio. If drop() is executed in the event route, then the connection is closed. The route runs once the connection is established, so the message that opened the connection can already be sent.

With tcp_main_threads set to 2, the event route is executed in a SIP worker after the TLS handshake and the first message is always sent before drop() closes the connection.

**Example: Use of `event_route[tls:connection-out]`**

```
...
event_route[tls:connection-out] {
  if($sndto(ip)=="1.2.3.4") {
    drop;
  }
}
...
```

### TLS With Database Backend

The module does not connect to database to fetch the values for the TLS profile attributes. However the 'kamcli' tool can generate the tls.cfg from a database table. Once generated, the 'tls.cfg' can be reloaded with an RPC command.

The kamcli tool can be found at <https://github.com/kamailio/kamcli>.

The schema to create the database table can be seen with the command: "kamcli tls sqlprint". The default name for database table is 'tlscfg'.

The most of the column names matches the corresponding attribute names from a TLS profile.

The profile id in 'tls.cfg' is generated from '\[profile_type:profile_name\]'. The 'profile_type' has to be 'server' or 'client'. The 'profile_name' can be 'default', 'any' or the pair of IP address and port like 'ipaddr:port'.

The 'file_type' is specifying if the values for 'certificate', 'private_key', 'ca_list' and 'crl' are path to files on disc (when is set to 0) or the content of the files (when set to 1). If 'file_type' is 1, then 'kamcli' will create new files on disc and store the values from the database in them. The target folder for 'tls.cfg' and the certificates related files can be set via command options for 'kamcli tls', for more details see the output of 'kamcli tls --help' and 'kamcli tls cfgprint --help'.
