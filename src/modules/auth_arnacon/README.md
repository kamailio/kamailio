# The Arnacon Authentication Module

**Authors**

- Jonathan Kandel, Cellact B.V., <jonathan@cellact.com>

Copyright © 2025 Cellact B.V.

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [Technical Details](#technical-details)
    - [ENS Resolution](#ens-resolution)
    - [Signature Verification](#signature-verification)
    - [Multi-Network Support](#multi-network-support)
    - [Security Features](#security-features)
  - [Dependencies](#dependencies)
  - [Parameters](#parameters)
    - [`ens_registry_address` (string)](#ens_registry_address-string)
    - [`rpc_url` (string)](#rpc_url-string)
    - [`signature_timeout` (integer)](#signature_timeout-integer)
    - [`debug_mode` (integer)](#debug_mode-integer)
  - [Functions](#functions)
    - [`arnacon_authenticate(ens, x_data, x_sign)`](#arnacon_authenticateens-x_data-x_sign)
    - [`arnacon_user_exists(ens)`](#arnacon_user_existsens)
- [Frequently Asked Questions](#frequently-asked-questions)

## Admin Guide

### Overview

The Arnacon Authentication module provides ENS-based authentication for Kamailio by verifying ENS domain ownership through cryptographic signature validation. This module enables users to authenticate using their ENS domains (e.g., user.cellact.global) instead of traditional username/password combinations.

The module implements a secure authentication flow where clients sign a message containing a UUID and timestamp, and the module verifies that the signature comes from the current owner of the specified ENS domain. This provides strong cryptographic authentication while maintaining compatibility with existing SIP infrastructure.

Key features:

- ENS domain-based authentication
- ECDSA signature verification using secp256k1
- Support for both traditional and wrapped ENS domains
- Automatic ENS Name Wrapper detection and handling
- Configurable signature timeout for replay attack prevention
- Multi-network support (Polygon, Ethereum, custom networks)

### Technical Details

The module implements a comprehensive ENS-based authentication system with the following technical features:

#### ENS Resolution

The module supports both traditional ENS ownership and wrapped domain ownership:

- Direct ownership via ENS Registry contract
- Wrapped domain ownership via ENS Name Wrapper contract
- Automatic detection of wrapped vs traditional domains
- Zero address detection for unregistered domains

#### Signature Verification

Implements Ethereum-style message signing and verification:

- Ethereum message prefix handling (\x19Ethereum Signed Message:\n)
- ECDSA signature recovery using secp256k1
- Address recovery from signature for ownership verification
- Timestamp validation to prevent replay attacks

#### Multi-Network Support

- Primary support for Polygon network
- Configurable for Ethereum mainnet, testnets, or custom networks
- Custom RPC endpoint configuration
- Flexible contract address configuration for different networks

#### Security Features

Comprehensive security measures to ensure authentication integrity:

- Replay attack protection via timestamp validation
- Cryptographic signature verification
- ENS ownership verification against blockchain state
- Configurable signature timeout (default 30 seconds)

### Dependencies

The following modules must be loaded before this module:

- none

External dependencies:

- *libcurl* - HTTP client library for blockchain RPC calls
- *libsecp256k1* - cryptographic library for ECDSA signature operations

### Parameters

#### `ens_registry_address` (string)

ENS Registry contract address for the target blockchain network. This contract is used to resolve ENS domain ownership and handle the initial ownership lookup.

*Common Addresses:*

- Polygon: 0x16742E546bF92118F7dfdbEF5170E44C47ae254b
- Ethereum Mainnet: 0x00000000000C2E074eC69A0dFb2997BA6C7d2e1e
- Ethereum Sepolia: 0x00000000000C2E074eC69A0dFb2997BA6C7d2e1e

*Default:* "0x16742E546bF92118F7dfdbEF5170E44C47ae254b" (Polygon)

**Example: Setting the `ens_registry_address` parameter**

```
...
modparam("auth_arnacon", "ens_registry_address", "0x16742E546bF92118F7dfdbEF5170E44C47ae254b")
...
```

#### `rpc_url` (string)

RPC endpoint URL for blockchain network communication. Used for all ENS registry and contract calls via JSON-RPC eth_call method. The module automatically detects and interacts with Name Wrapper contracts when needed.

*Common Endpoints:*

- Polygon Mainnet: https://polygon-rpc.com
- Ethereum Mainnet: https://eth.drpc.org
- Ethereum Sepolia: https://ethereum-sepolia-rpc.publicnode.com

*Default:* "https://polygon-rpc.com"

**Example: Setting the `rpc_url` parameter**

```
...
modparam("auth_arnacon", "rpc_url", "https://polygon-rpc.com")
...
```

#### `signature_timeout` (integer)

Timeout in seconds for signature validation. Signatures older than this timeout will be rejected to prevent replay attacks. The timestamp is extracted from the X-Data header and compared against the current system time.

*Recommended Values:*

- 30s - Default, balanced security and usability
- 60s - More lenient for slower networks
- 15s - Stricter security for high-security environments

*Default:* 30

**Example: Setting the `signature_timeout` parameter**

```
...
modparam("auth_arnacon", "signature_timeout", 30)
...
```

#### `debug_mode` (integer)

Enable debug logging for authentication operations. When enabled, detailed information about ENS resolution, signature verification, and authentication steps will be logged. *Warning:* May log sensitive authentication data.

*Values:*

- 0 - Debug disabled
- 1 - Debug enabled

*Default:* 0

**Example: Setting the `debug_mode` parameter**

```
...
modparam("auth_arnacon", "debug_mode", 1)
...
```

### Functions

#### `arnacon_authenticate(ens, x_data, x_sign)`

Authenticates a user by verifying ENS domain ownership through cryptographic signature validation. This function implements the core authentication logic by resolving ENS ownership, recovering the signer's address from the provided signature, and validating that the signer owns the specified ENS domain.

*Authentication Flow:*

1.  Resolve ENS domain ownership (handling both traditional and wrapped domains)
2.  Extract and validate timestamp from X-Data header
3.  Recover Ethereum address from ECDSA signature
4.  Compare recovered address with ENS domain owner

*Parameters:*

- *user_identifier* (string) - ENS domain name (e.g., "user.cellact.global") or plain Ethereum address (e.g., "0x1234...abcd")
- *x_data* (string) - X-Data header value in format "UUID:TIMESTAMP" (can be empty to extract from headers)
- *x_sign* (string) - X-Sign header value containing Ethereum signature (can be empty to extract from headers)

*Return Type:* integer

*Return codes:*

- *1* - Authentication successful
- *-1* - Authentication failed (invalid signature, ENS ownership mismatch, timeout, or error)

This function can be used from REQUEST_ROUTE.

**Example: arnacon_authenticate usage**

```
...
# Basic authentication with explicit parameters
if (arnacon_authenticate("$fU", "$hdr(X-Data)", "$hdr(X-Sign)")) {
    xlog("L_INFO", "User $fU authenticated successfully\n");
    # Allow registration/call
} else {
    xlog("L_ERR", "Authentication failed for $fU\n");
    sl_send_reply("403", "Forbidden");
    exit;
}
...

...
# Automatic header extraction (pass empty strings)
if (arnacon_authenticate("$fU", "", "")) {
    xlog("L_INFO", "ENS domain $fU authenticated\n");
    # Proceed with request processing
} else {
    sl_send_reply("403", "Forbidden");
    exit;
}
...

...
# Complete authentication flow with error handling
route[AUTH] {
    # Check if user exists first
    if (!arnacon_user_exists("$fU")) {
        xlog("L_ERR", "User $fU does not exist\n");
        sl_send_reply("404", "User Not Found");
        exit;
    }
    
    # Authenticate with headers
    if (arnacon_authenticate("$fU", "$hdr(X-Data)", "$hdr(X-Sign)")) {
        xlog("L_INFO", "User $fU authenticated successfully\n");
        return;
    } else {
        xlog("L_ERR", "Authentication failed for $fU\n");
        sl_send_reply("403", "Forbidden");
        exit;
    }
}
...
```

#### `arnacon_user_exists(ens)`

Checks if an ENS domain has an owner, effectively verifying if the user exists in the ENS system. This function performs ENS resolution to determine if the domain is registered and has a valid owner address (not the zero address).

*Use Case:* This function is useful for pre-authentication checks to provide better error messages to clients and avoid unnecessary authentication attempts for non-existent ENS domains.

*ENS Resolution:* The function handles both traditional ENS ownership through the ENS Registry and wrapped domain ownership through the ENS Name Wrapper contract, automatically detecting the appropriate resolution method.

*Parameters:*

- *ens* (string) - ENS domain name to check

*Return Type:* integer

*Return codes:*

- *1* - User exists (ENS has a valid owner)
- *-1* - User does not exist (ENS unregistered, zero owner, or error)

This function can be used from REQUEST_ROUTE.

**Example: arnacon_user_exists usage**

```
...
# Basic user existence check
if (arnacon_user_exists("$fU")) {
    xlog("L_INFO", "User $fU exists\n");
    # Proceed with authentication
} else {
    xlog("L_ERR", "User $fU does not exist\n");
    sl_send_reply("404", "User Not Found");
    exit;
}
...

...
# Pre-authentication validation
route[PREAUTH] {
    if (!arnacon_user_exists("$fU")) {
        xlog("L_WARN", "Authentication attempt for non-existent user: $fU\n");
        sl_send_reply("404", "User Not Found");
        exit;
    }
    xlog("L_INFO", "User $fU exists, proceeding with authentication\n");
}
...

...
# Registration flow with user existence check
if (is_method("REGISTER")) {
    if (!arnacon_user_exists("$fU")) {
        sl_send_reply("404", "ENS domain not registered");
        exit;
    }
    # Continue with authentication
    route(AUTH);
}
...
```

## Frequently Asked Questions

**Q:** How does ENS-based authentication work?

**A:** The module uses cryptographic signatures to verify ENS domain ownership. Clients sign a message containing a UUID and timestamp with their private key, then the module recovers the signer's address and verifies it matches the current owner of the specified ENS domain.

**Q:** What networks are supported?

**A:** *Primary Network:* Polygon mainnet (default configuration)

*Other Supported Networks:* Ethereum mainnet, Ethereum Sepolia testnet, or any EVM-compatible network with ENS contracts deployed.

*Configuration:* Set the appropriate RPC URL and contract addresses for your target network in the module parameters.

**Q:** What are the X-Data and X-Sign headers?

**A:** *X-Data:* Contains authentication data in format "UUID:TIMESTAMP" where UUID is a unique identifier and TIMESTAMP is Unix timestamp when the signature was created.

*X-Sign:* Contains the Ethereum ECDSA signature of the X-Data value, signed with the private key corresponding to the ENS domain owner's address.

Example: X-Data: "550e8400-e29b-41d4-a716-446655440000:1640995200", X-Sign: "0x1b2c3d4e5f6789abcdef..."

**Q:** How does the module handle wrapped ENS domains?

**A:** The module automatically detects wrapped ENS domains by first querying the ENS Registry. If the owner is the Name Wrapper contract address, it then queries the Name Wrapper contract to find the actual NFT owner. This ensures compatibility with both traditional and wrapped ENS domains.

**Q:** What happens if the blockchain network is unavailable?

**A:** Authentication will fail if the RPC endpoint is unreachable or returns errors. For production deployments, use reliable RPC providers and consider implementing fallback authentication mechanisms. The module logs detailed error information when debug mode is enabled.

**Q:** Do SIP clients need special modifications?

**A:** Yes, clients need to be modified to generate the required X-Data and X-Sign headers. Clients must implement Ethereum message signing functionality and include the cryptographic signature in SIP requests. Standard SIP digest authentication is not used.

**Q:** How do I troubleshoot authentication failures?

1.  Enable debug mode: modparam("auth_arnacon", "debug_mode", 1)
2.  Check Kamailio logs for detailed error information
3.  Verify ENS domain ownership on blockchain explorer
4.  Test RPC endpoint connectivity and response times
5.  Verify contract addresses are correct for your network
6.  Check signature format and timestamp validity

**Q:** What are the signature timeout considerations?

**A:** The signature timeout prevents replay attacks by rejecting signatures older than the configured timeout (default 30 seconds). Consider network latency and client clock synchronization when setting this value. Shorter timeouts provide better security but may cause issues with slow networks or unsynchronized clocks.

**Q:** Is this suitable for production use?

**A:** Yes, but consider these factors: blockchain network reliability (use enterprise RPC providers), latency (blockchain calls add 100-500ms), client implementation complexity (requires cryptographic capabilities), and monitoring (implement comprehensive health checks).

*Security Considerations:* Ensure clients securely manage private keys, use HTTPS for all RPC endpoints, implement proper timestamp validation, and consider backup authentication for critical services.

**Q:** What are the performance implications?

**A:** Each authentication requires 1-2 blockchain RPC calls (ENS Registry + potentially Name Wrapper), adding 100-500ms latency compared to database authentication. The module performs cryptographic operations locally (signature verification) which adds minimal overhead. Use connection pooling and reliable RPC providers to minimize network impact.

**Q:** Can I use free RPC providers?

**A:** Free providers work for development and testing but have rate limits and no SLA guarantees. For production, use paid providers (Infura, Alchemy, QuickNode) for better reliability, higher rate limits, and support. Polygon mainnet has several reliable free options for low-volume production use.

*Recommended Providers:*

*Polygon Mainnet:* https://polygon-rpc.com (free), https://rpc.ankr.com/polygon (free)

*Ethereum Mainnet:* https://mainnet.infura.io/v3/YOUR_KEY (paid), https://eth.drpc.org (free tier)
