file(GLOB MODULE_SOURCES "*.c")
add_library(${module_name} SHARED ${MODULE_SOURCES})

# the platform wolfssl (pkg-config); the module needs it built with PKCS#11
find_package(PkgConfig REQUIRED)
pkg_check_modules(WOLFSSL REQUIRED IMPORTED_TARGET wolfssl)
target_link_libraries(${module_name} PRIVATE PkgConfig::WOLFSSL)

# OPENSSL_EXTRA: the module uses wolfssl's OpenSSL-compatible API
target_compile_definitions(${module_name} PRIVATE OPENSSL_EXTRA WOLFSSL_DES_ECB)
