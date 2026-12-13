cmake_minimum_required(VERSION 3.13)

# Use cmake -DCMAKE_SYSTEM_NAME .. for cross-compiling (inside build directory)

# Set the project name
project(
  kamailio
  VERSION 6.2.0
  DESCRIPTION "Kamailio SIP Server"
  HOMEPAGE_URL "https://www.kamailio.org"
)

# ---- Include guards ----

if(PROJECT_SOURCE_DIR STREQUAL PROJECT_BINARY_DIR)
  message(
    FATAL_ERROR
      "In-source builds not allowed. Please make a new directory (called a build directory) \
and run CMake again accordingly."
  )
endif()

# ---- Project settings ----

# Set the version number
set(EXTRAVERSION "-dev1")
set(RELEASE "${PROJECT_VERSION}${EXTRAVERSION}")

message(STATUS "PROJECT_VERSION: ${PROJECT_VERSION}")
message(STATUS "RELEASE:  ${RELEASE}")

# cmake-format: off
# Set the version number as a single integer
math(EXPR VERSIONVAL
  "${PROJECT_VERSION_MAJOR}*1000000
    + ${PROJECT_VERSION_MINOR}*1000
    + ${PROJECT_VERSION_PATCH}"
)
message(STATUS "VERSIONVAL: ${VERSIONVAL}")
# cmake-format: on

# Specify the C standard if non provided by user
if(NOT CMAKE_C_STANDARD)
  set(CMAKE_C_STANDARD 11)
  set(CMAKE_C_STANDARD_REQUIRED True)
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake/modules")

include(${CMAKE_SOURCE_DIR}/cmake/BuildType.cmake)
# -----------------------
# Main project name
# -----------------------
# main binary name
set(MAIN_NAME
    "kamailio"
    CACHE STRING "Main binary name"
)

# use kamailio config
set(CFG_NAME
    "kamailio"
    CACHE STRING "Config name"
)

include(GNUInstallDirs)
include(${CMAKE_SOURCE_DIR}/cmake/defs.cmake)

# Export selected project values for reuse by CMake scripts and print-var.
set(_variables_script
    [=[
cmake_minimum_required(VERSION 3.13)
set(PROJECT_NAME [==[@PROJECT_NAME@]==])
set(PROJECT_VERSION [==[@PROJECT_VERSION@]==])
set(EXTRAVERSION [==[@EXTRAVERSION@]==])
set(MAIN_NAME [==[@MAIN_NAME@]==])
set(CFG_NAME [==[@CFG_NAME@]==])
set(RELEASE [==[@RELEASE@]==])
set(CMAKE_SYSTEM_NAME [==[@CMAKE_SYSTEM_NAME@]==])
set(CMAKE_INSTALL_FULL_SBINDIR [==[@CMAKE_INSTALL_FULL_SBINDIR@]==])
set(CMAKE_INSTALL_FULL_SYSCONFDIR [==[@CMAKE_INSTALL_FULL_SYSCONFDIR@]==])
set(TARGET_ARCH [==[@TARGET_ARCH@]==])
if(CMAKE_SCRIPT_MODE_FILE STREQUAL CMAKE_CURRENT_LIST_FILE)
  if(NOT DEFINED ENV{varname} OR "$ENV{varname}" STREQUAL "")
    message(FATAL_ERROR "Set varname to a CMake variable name")
  endif()
  set(_print_var_name "$ENV{varname}")
  if(NOT _print_var_name MATCHES "^[A-Za-z_][A-Za-z0-9_]*$" OR NOT DEFINED ${_print_var_name})
    message(FATAL_ERROR "Unknown CMake variable: ${_print_var_name}")
  endif()
  if(DEFINED ENV{outfile} AND NOT "$ENV{outfile}" STREQUAL "")
    file(WRITE "$ENV{outfile}" "${${_print_var_name}}\n")
  else()
    execute_process(COMMAND "@CMAKE_COMMAND@" -E echo
                    "print-var:${_print_var_name}\n${${_print_var_name}}")
  endif()
endif()
]=]
)
string(CONFIGURE "${_variables_script}" _variables_script @ONLY)
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/cmake")
file(
  GENERATE
  OUTPUT "${CMAKE_BINARY_DIR}/cmake/cmake-variables.cmake"
  CONTENT "${_variables_script}"
)

# Add the source directory
add_subdirectory(src)

# Add utils
# add_subdirectory(utils)
add_subdirectory(utils/kamctl)
add_subdirectory(utils/kamcmd)

# ----------
# Db schema files
# Include it here due to calling a script where we need the base binary dir
# and scirpts are using {CMAKE_BINARY_DIR} from where they where first included.
include(${CMAKE_SOURCE_DIR}/cmake/dbschema.cmake)
include(${CMAKE_SOURCE_DIR}/cmake/dbschema-docs.cmake)

# ----------
# SBOM (CycloneDX) generation, on demand: cmake --build <dir> --target sbom-cyclonedx
# Included after add_subdirectory(src) so module targets and the
# ADDED_MODULES_LIST global property are populated.
include(${CMAKE_SOURCE_DIR}/cmake/sbom-cyclonedx.cmake)

# ----------
# Packaging
# ----------
include(${CMAKE_SOURCE_DIR}/cmake/deb-packaging.cmake)

# Add uninstall target
if(NOT TARGET uninstall)
  configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/cmake-uninstall.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/cmake/cmake-uninstall.cmake" IMMEDIATE @ONLY
  )

  add_custom_target(
    uninstall
    COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_BINARY_DIR}/cmake/cmake-uninstall.cmake
    COMMENT "Uninstalling ${PROJECT_NAME}-${PROJECT_VERSION} from ${CMAKE_INSTALL_PREFIX}"
  )
endif()

# Usage: varname=RELEASE cmake --build <build-dir> --target print-var
add_custom_target(
  print-var
  COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_BINARY_DIR}/cmake/cmake-variables.cmake"
  COMMENT "Printing the CMake variable named by varname"
)
