# The Web3 Auth Module

**Authors**

- Jonathan Kandel, Cellact B.V., <jonathan@cellact.com>

Copyright © 2025 Cellact B.V.

## Table of Contents

- [Admin Guide](#admin-guide)
  - [Overview](#overview)
  - [ENS Technical Details](#ens-technical-details)
    - [Namehash Calculation](#namehash-calculation)
    - [Address Resolution](#address-resolution)
    - [Multi-Network Support](#multi-network-support)
    - [Smart Contract Requirements](#smart-contract-requirements)
  - [Dependencies](#dependencies)
  - [Parameters](#parameters)
    - [`authentication_rpc_url` (string)](#authentication_rpc_url-string)
    - [`authentication_contract_address` (string)](#authentication_contract_address-string)
    - [`ens_rpc_url` (string)](#ens_rpc_url-string)
    - [`ens_registry_address` (string)](#ens_registry_address-string)
    - [`contract_debug_mode` (integer)](#contract_debug_mode-integer)
    - [`rpc_timeout` (integer)](#rpc_timeout-integer)
  - [Functions](#functions)
    - [`web3_www_authenticate(realm, method)`](#web3_www_authenticaterealm-method)
    - [`web3_proxy_authenticate(realm, method)`](#web3_proxy_authenticaterealm-method)
    - [Authentication Function Comparison](#authentication-function-comparison)
    - [`bind_web3_auth(api)`](#bind_web3_authapi)
- [Frequently Asked Questions](#frequently-asked-questions)

## Admin Guide

### Overview

The Web3 Auth module provides blockchain-based authentication for Kamailio with integrated ENS (Ethereum Name Service) support. This module replaces traditional password-based verification with Web3 smart contract calls while maintaining full SIP digest authentication compatibility.

The module maintains full compatibility with standard *SIP* digest authentication while using blockchain smart contracts to verify user credentials. It supports all standard auth functions including *WWW-Authenticate*, *Proxy-Authenticate*, and various authentication challenges.

Key features:

- Blockchain authentication via Oasis Sapphire smart contracts
- ENS domain support (alice.eth authentication)
- Multi-network support (ENS on Ethereum, auth on Oasis)
- RFC2617/7616 digest authentication compliance
- Environment variable configuration for containers

### ENS Technical Details

The module implements comprehensive ENS integration with the following technical features:

#### Namehash Calculation

Implements proper ENS namehash calculation according to EIP-137 for converting human-readable names like "alice.eth" into bytes32 hashes used by ENS contracts.

#### Address Resolution

Implements comprehensive ENS address resolution following EIP-137 standards:

- Direct ownership resolution via ENS Registry owner() function
- Dynamic Name Wrapper detection by calling name() on owner contract
- Resolver-based address resolution for wrapped domains (resolver() → addr())
- Fallback to registry owner for non-wrapped domains
- Zero address detection for unregistered domains
- Custom resolver support (respects domain owner's resolver configuration)

For wrapped ENS domains, the module uses the standard ENS resolver pattern instead of directly querying the Name Wrapper contract. This ensures consistent behavior with other ENS-enabled applications and respects the resolver configuration set by the domain owner.

#### Multi-Network Support

- ENS queries on Ethereum mainnet/testnet
- Authentication contracts on Oasis Sapphire (required)
- Automatic RPC endpoint selection
- Fallback to single-network mode when ens_rpc_url not configured

#### Smart Contract Requirements

To use this module, you must deploy and configure a smart contract on Oasis Sapphire:

- Deploy authentication contract on Oasis Sapphire network
- Implement required interface functions (see Functions section for details)
- Configure contract address in Kamailio parameters

### Dependencies

The following modules must be loaded before this module:

- none

External dependencies:

- *libcurl* - HTTP client library for blockchain RPC calls
- *OpenSSL* - cryptographic library for digest calculations

### Parameters

#### `authentication_rpc_url` (string)

RPC URL for the Oasis Sapphire network endpoint. Used for authentication contract calls via eth_call method.

Supported Networks:

- Oasis Sapphire Testnet: https://testnet.sapphire.oasis.dev
- Oasis Sapphire Mainnet: https://sapphire.oasis.io

*Environment Variable:* AUTHENTICATION_RPC_URL

*Default:* "https://testnet.sapphire.oasis.dev"

**Example: Setting the `authentication_rpc_url` parameter**

```
...
modparam("auth_web3", "authentication_rpc_url", "https://sapphire.oasis.io")
...
```

#### `authentication_contract_address` (string)

Smart contract address on Oasis Sapphire that handles authentication. Must implement authenticateUser() and getWalletAddress() functions.

*Required Contract Interface:*

```
function authenticateUser(
    string memory username,
    string memory realm, 
    string memory method,
    string memory uri,
    string memory nonce,
    uint8 algorithm,
    bytes memory response
) public view returns (bool)

function getWalletAddress(
    string memory username
) public view returns (address)
```

*Environment Variable:* AUTHENTICATION_CONTRACT_ADDRESS

*Default:* "0xE773BB79689379d32Ad1Db839868b6756B493aea"

**Example: Setting the `authentication_contract_address` parameter**

```
...
modparam("auth_web3", "authentication_contract_address", "0x1234567890abcdef1234567890abcdef12345678")
...
```

#### `ens_rpc_url` (string)

RPC URL for ENS queries. Enables multi-network authentication where ENS is on Ethereum while authentication contracts are on Oasis Sapphire. If not set, uses authentication_rpc_url for ENS queries.

*Common Endpoints:*

- Ethereum Mainnet: https://eth.drpc.org
- Ethereum Sepolia: https://ethereum-sepolia-rpc.publicnode.com

*Environment Variable:* ENS_RPC_URL

*Default:* "https://ethereum-sepolia-rpc.publicnode.com"

**Example: Setting the `ens_rpc_url` parameter**

```
...         
modparam("auth_web3", "ens_rpc_url", "https://eth.drpc.org")
...
```

#### `ens_registry_address` (string)

ENS Registry contract address. Standard address on Ethereum mainnet and testnets.

*Environment Variable:* ENS_REGISTRY_ADDRESS

*Default:* "0x00000000000C2E074eC69A0dFb2997BA6C7d2e1e"

**Example: Setting the `ens_registry_address` parameter**

```
...
modparam("auth_web3", "ens_registry_address", "0x00000000000C2E074eC69A0dFb2997BA6C7d2e1e")
...
```

#### `contract_debug_mode` (integer)

Enable debug logging for authentication and ENS operations. *Warning:* May log sensitive authentication data.

*Values:*

- 0 - Debug disabled
- 1 - Debug enabled

*Environment Variable:* CONTRACT_DEBUG_MODE

*Default:* 0

**Example: Setting the `contract_debug_mode` parameter**

```
...
modparam("auth_web3", "contract_debug_mode", 1)
...
```

#### `rpc_timeout` (integer)

Timeout in seconds for RPC calls to blockchain networks. Includes both authentication and ENS queries.

*Recommended Values:*

- 5-10s - Development/testing
- 15-30s - Production

*Environment Variable:* RPC_TIMEOUT

*Default:* 10

**Example: Setting the `rpc_timeout` parameter**

```
...
modparam("auth_web3", "rpc_timeout", 15)
...
```

### Functions

#### `web3_www_authenticate(realm, method)`

Verifies credentials using blockchain-based authentication via Web3 smart contract calls with integrated ENS support. Automatically detects ENS names and performs domain ownership validation when applicable. This function operates on *Authorization* headers and serves as a drop-in replacement for traditional www_authenticate functions.

*Use Case:* Standard SIP user authentication scenarios including REGISTER, INVITE, and other direct client-to-server authentication flows.

*ENS Integration:* For usernames containing "." (dot), performs ENS owner validation by querying ENS Registry, handling wrapped domains, and cross-validating with authentication contract wallet addresses.

*Parameters:*

- *realm* (string) - Authentication realm. Use \$td for REGISTER, \$fd for other methods
- *method* (string, optional) - SIP method. Defaults to request-line method if not set

*Return Type:* integer

*Return codes:*

- *Positive value* - Authentication successful
- *-1* - Generic error
- *-2* - Invalid credentials/blockchain verification failed
- *-3* - Stale nonce
- *-4* - No credentials
- *-5* - Network timeout

This function can be used from REQUEST_ROUTE.

**Example: web3_www_authenticate usage**

```
...
# Basic Web3 + ENS authentication
if (!web3_www_authenticate("$fd", "$rm")) {
    www_challenge("$fd", "0");
    exit;
}
...

...
# Enhanced error handling with specific responses
if (!web3_www_authenticate("$td", "$rm")) {
    switch ($retcode) {
        case -2:
            xlog("L_INFO", "Auth failed for $fU\n");
            www_challenge("$td", "16"); # stale=true
            break;
        case -5:
            xlog("L_ERR", "Network timeout for $fU\n");
            sl_send_reply("503", "Service Unavailable");
            exit;
        default:
            www_challenge("$td", "0");
    }
    exit;
}
... 

...
# Log ENS domain authentication
if ($(fU{s.contains,"."})) {
    xlog("L_INFO", "ENS domain $fU authenticated\n");
}
...
```

#### `web3_proxy_authenticate(realm, method)`

Verifies credentials using blockchain-based authentication via Web3 smart contract calls with ENS support for proxy authentication scenarios. This function operates on *Proxy-Authorization* headers instead of Authorization headers, making it suitable for proxy server authentication flows. Includes the same ENS integration capabilities as `web3_www_authenticate` and serves as a drop-in replacement for traditional proxy_authenticate functions.

*Use Case:* Proxy server authentication scenarios where your Kamailio instance acts as a proxy requiring authentication, or when routing through authenticated proxies.

*Technical Note:* Both functions use the same core authentication logic but differ in the HTTP header type they process - Authorization vs. Proxy-Authorization headers.

*Parameters:*

- *realm* (string) - Authentication realm. Use \$td for REGISTER, \$fd for other methods
- *method* (string, optional) - SIP method. Defaults to request-line method if not set

*Return Type:* integer

*Return codes:* Identical to `web3_www_authenticate`

This function can be used from REQUEST_ROUTE.

**Example: web3_proxy_authenticate usage**

```
...
# Basic proxy authentication
if (!web3_proxy_authenticate("proxy.domain.com", "$rm")) {
    proxy_challenge("proxy.domain.com", "0");
    exit;
}
...

...
# Proxy routing with ENS awareness and error handling
route[RELAY] {
    if (!web3_proxy_authenticate("$fd", "$rm")) {
        switch ($retcode) {
            case -5:
                sl_send_reply("503", "Service Unavailable");
                exit;
        }
        proxy_challenge("$fd", "0");
        exit;
    }
    
    # Log ENS user authentication
    if ($(fU{s.contains,"."})) {
        xlog("L_INFO", "ENS user $fU authenticated via proxy\n");
    }
    t_relay();
}
...
```

#### Authentication Function Comparison

Both `web3_www_authenticate` and `web3_proxy_authenticate` provide identical Web3 blockchain authentication and ENS integration capabilities, but differ in their intended use cases and HTTP header processing:

| Aspect             | web3_www_authenticate        | web3_proxy_authenticate     |
|--------------------|------------------------------|-----------------------------|
| HTTP Header Type   | Authorization                | Proxy-Authorization         |
| Challenge Function | www_challenge()              | proxy_challenge()           |
| Use Case           | Direct client authentication | Proxy server authentication |
| SIP Methods        | REGISTER, INVITE, etc.       | Proxy routing scenarios     |
| Implementation     | HDR_AUTHORIZATION_T          | HDR_PROXYAUTH_T             |

*Note:* Both functions share identical parameters, return codes, ENS integration features, and Web3 blockchain authentication logic.

#### `bind_web3_auth(api)`

Allows other modules to bind to the Web3 authentication API with integrated ENS support. This function provides programmatic access to Web3 authentication functions for other Kamailio modules. The API structure contains core authentication functions that handle both standard Web3 blockchain authentication and automatic ENS validation internally.

Note: This function is intended for use by other Kamailio modules, not configuration scripts.

*Parameters:*

- *api* (web3_auth_api_t\*) - Pointer to API structure to be populated

*API Functions Available:*

- *digest_authenticate(msg, realm, hdr_type, method)* - Core authentication function with ENS support

  Parameters: msg (sip_msg_t\*), realm (str\*), hdr_type (hdr_types_t), method (str\*)

  Return: int (authentication result code - same as web3_www_authenticate)

- *check_response(cred, method)* - Low-level credential verification function

  Parameters: cred (dig_cred_t\*), method (str\*)

  Return: int (verification result code)

*Note:* ENS validation is automatically integrated within the digest_authenticate function when usernames contain "." (dot) characters. Separate ENS functions are not exposed in the current API.

*Return Type:* integer

*Return codes:* Identical to `web3_www_authenticate`

This function can be used from MODULE_INIT.

**Example: API usage in C modules**

```
...
#include "modules/auth_web3/api.h"

web3_auth_api_t auth_web3_api;

// Module initialization
if (web3_auth_load_api(&auth_web3_api) != 0) {
    LM_ERR("cannot bind auth_web3 api\n");
    return -1;
}

// Use authentication API for WWW authentication
result = auth_web3_api.digest_authenticate(msg, &realm, 
                                          HDR_AUTHORIZATION_T, &method);

// Use authentication API for Proxy authentication  
result = auth_web3_api.digest_authenticate(msg, &realm, 
                                          HDR_PROXYAUTH_T, &method);

// Low-level credential checking
result = auth_web3_api.check_response(&credentials, &method);
...
```

## Frequently Asked Questions

**Q:** How does ENS integration work?

**A:** ENS integration allows authentication using domain names like "alice.eth". The module detects ENS names (containing "."), queries ENS Registry for ownership, handles wrapped domains, and validates that the ENS owner matches the wallet address in your authentication contract.

**Q:** Which networks are supported?

**A:** *Authentication:* Only Oasis Sapphire (testnet/mainnet) due to confidential smart contract requirements.

*ENS:* Ethereum mainnet, Sepolia testnet, or any network with ENS contracts deployed.

*Network Configuration Options:*

*Production (Mainnet) Configuration:* Use Oasis Sapphire Mainnet for authentication contracts and Ethereum Mainnet for ENS queries. This setup is ideal for production deployments with real ENS domains.

*Testing (Testnet) Configuration:* Use Oasis Sapphire Testnet for authentication contracts and Ethereum Sepolia for ENS queries. This setup is perfect for development and testing with test ENS domains.

*Single Network Configuration:* Use the same network for both authentication and ENS queries. This simplified setup is suitable when you don't need cross-chain ENS functionality.

*Custom Network Configuration:* Use custom RPC endpoints for both authentication and ENS queries. This setup is useful for private networks or alternative providers.

**Q:** What smart contract interface is required?

**A:** Your contract must implement:

```
...                    
function authenticateUser(
    string memory username, string memory realm, string memory method,
    string memory uri, string memory nonce, uint8 algorithm,
    bytes memory response
) public view returns (bool)
...

...
function getWalletAddress(string memory username) 
    public view returns (address)
...
```

**Q:** What happens if networks are down?

**A:** Authentication fails after the configured timeout. Use reliable RPC providers, appropriate timeout values, and implement fallback authentication for high availability production environments.

**Q:** Do SIP clients need modifications?

**A:** No. The module maintains full RFC 2617/7616 compatibility. Clients use standard digest authentication. ENS validation happens transparently on the server side.

**Q:** How do I troubleshoot authentication failures?

1.  Enable debug mode: modparam("auth_web3", "contract_debug_mode", 1)
2.  Check Kamailio logs for detailed error information
3.  Verify ENS domain ownership on etherscan.io
4.  Test RPC endpoints manually
5.  Verify contract addresses and function signatures

**Q:** Is this suitable for production?

**A:** Yes, but consider: network reliability (use reliable RPC providers), latency (blockchain calls add 100-1000ms), security (audit smart contracts), and monitoring (implement comprehensive network status monitoring).

*Security Considerations:* Smart contract audits should be conducted thoroughly for authentication contracts. Leverage Oasis Sapphire's confidential computing capabilities for enhanced security. Use HTTPS for all RPC endpoints to ensure network security. Verify that ENS ownership matches wallet addresses during validation. Implement backup authentication mechanisms for emergency situations.

**Q:** Are there any known limitations with blockchain authentication?

**A:** Yes, the main limitation is dependency on external blockchain network availability and response times. Authentication will fail if the blockchain RPC endpoint is unreachable or if the smart contract is not properly deployed.

Blockchain calls add 100-1000ms latency compared to traditional database queries. Set appropriate RPC timeouts (10-30s recommended) to handle network delays. Furthermore, ENS resolution may require 2 RPC calls, adding additional overhead. Use reliable RPC providers for production environments to minimize performance impact.

**Q:** How do I configure for containers?

**A:** All parameters can be configured via environment variables for containerized deployments. Environment variables take precedence over modparam configurations. Use environment variables for all parameters:

```
...
# Environment variables
AUTHENTICATION_RPC_URL="https://testnet.sapphire.oasis.dev"
AUTHENTICATION_CONTRACT_ADDRESS="0xYourContract"
ENS_RPC_URL="https://ethereum-sepolia-rpc.publicnode.com"
CONTRACT_DEBUG_MODE="0"
RPC_TIMEOUT="15"
...

...
# Minimal Kamailio config
loadmodule "auth_web3.so"
...
```

**Q:** Can I use free RPC providers?

**A:** Free providers work for development and low-volume production but have rate limits and no SLA. For production, use paid providers (Infura, Alchemy) for better reliability. For Oasis Sapphire, use official endpoints.

The following RPC endpoints are commonly used with the auth_web3 module:

*Oasis Sapphire Mainnet:* https://sapphire.oasis.io (Production network)

*Oasis Sapphire Testnet:* https://testnet.sapphire.oasis.dev (Testing network)

*Ethereum Mainnet:* https://mainnet.infura.io/v3/YOUR_KEY OR https://eth.drpc.org (Production network)

*Ethereum Sepolia:* https://ethereum-sepolia-rpc.publicnode.com (Testing network)
