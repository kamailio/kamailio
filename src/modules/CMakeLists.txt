# Modules
set(MODULES_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

# Initialize a global property to track added modules
set_property(GLOBAL PROPERTY ADDED_MODULES_LIST "")
set_property(GLOBAL PROPERTY ALL_MODULE_DOC_README_TARGETS "")
set_property(GLOBAL PROPERTY ALL_MODULE_DOC_HTML_TARGETS "")
set_property(GLOBAL PROPERTY EXCLUDED_MODULES_LIST "")

include(${CMAKE_SOURCE_DIR}/cmake/groups.cmake)

# AVAIABLE_GROUPS is defined in groups.cmake
set(AVAILABLE_GROUP_NAMES ${AVAILABLE_GROUPS})
set(MODULE_GROUP_NAME
    "DEFAULT"
    CACHE STRING "Groups of modules to build (one or multiple space seperated group)"
)

# User may provide multiple groups seperated by space
separate_arguments(MODULE_GROUP_LIST UNIX_COMMAND "${MODULE_GROUP_NAME}")

# Deduplicate the list
list(REMOVE_DUPLICATES MODULE_GROUP_LIST)
list(FIND MODULE_GROUP_LIST "ALL_PACKAGED" INDEX)

if(INDEX GREATER -1)
  # Remove it from the lists
  list(REMOVE_AT MODULE_GROUP_LIST ${INDEX})
  list(APPEND MODULE_GROUP_LIST ${MODULE_GROUP_PACKAGE_GROUPS})
  message(STATUS "Building all packaged modules along with other provided groups.")
endif()

# Check if elements in MODULE_GROUP_LIST are valid by checking against
# AVAILABLE_GROUP_NAMES
set(FULL_MODULE_GROUP_NAMES "")
foreach(group_name IN LISTS MODULE_GROUP_LIST)
  list(FIND AVAILABLE_GROUP_NAMES "${group_name}" INDEX)
  if(INDEX EQUAL -1)
    message(FATAL_ERROR "Invalid module group specified: ${group_name}.
        Available groups: ${AVAILABLE_GROUPS}"
    )
  else()
    list(APPEND FULL_MODULE_GROUP_NAMES "MODULE_GROUP_${group_name}")
    # get_property(MODULE_GROUP VARIABLE PROPERTY "MODULE_GROUP_${GROUP_NAME}")
    # message(STATUS "Building module group: MODULE_GROUP_${GROUP_NAME}")
    # message(STATUS "Modules: ${MODULE_GROUP}")
  endif()
endforeach()
message(STATUS "Building groups: ${MODULE_GROUP_LIST}")
# message(STATUS "Expanded module groups: ${FULL_MODULE_GROUP_NAMES}")

# Allow users to specify extra modules to build
set(INCLUDE_MODULES
    ""
    CACHE STRING "List of extra modules to build (space-separated)"
)

set(EXCLUDE_MODULES
    ""
    CACHE STRING "List of modules to exclude from building (space-separated)"
)

include(${CMAKE_SOURCE_DIR}/cmake/modules-docs.cmake)

# Select modules without configuring their build targets.
function(select_module_group group_name group_modules)
  foreach(module_name IN LISTS group_modules)
    get_property(ALREADY_ADDED GLOBAL PROPERTY ADDED_MODULES_LIST)
    if("${module_name}" IN_LIST ALREADY_ADDED)
      message(STATUS "Module ${module_name} has already been added. Skipping...")
      continue()
    endif()
    if("${module_name}" IN_LIST EXCLUDED_MODULES_LIST)
      message(STATUS "Module ${module_name} is excluded. Skipping...")
      continue()
    endif()

    set(module_path "${MODULES_DIR}/${module_name}")
    if(NOT IS_DIRECTORY "${module_path}" OR NOT EXISTS "${module_path}/CMakeLists.txt")
      message(
        FATAL_ERROR "Module directory ${module_path} does not exist or CMakeLists.txt is missing."
      )
    endif()

    set_property(GLOBAL APPEND PROPERTY ADDED_MODULES_LIST "${module_name}")
    set_property(GLOBAL PROPERTY "MODULE_GROUP_${module_name}" "${group_name}")
  endforeach()
endfunction()

# Configure build targets for an already selected module. No docs here.
function(build_selected_module module_name)
  get_property(group_name GLOBAL PROPERTY "MODULE_GROUP_${module_name}")
  set(module_path "${MODULES_DIR}/${module_name}")

  add_subdirectory(${module_path})
  # Remove the 'lib' prefix from the module name
  set_target_properties(${module_name} PROPERTIES PREFIX "")
  # Set suffix to .so always
  set_target_properties(${module_name} PROPERTIES SUFFIX ".so")

  # Add this policy to new so we can use target_link_libraries(... PRIVATE ...)
  # to link against targets defined in children directories
  if(POLICY CMP0079)
    cmake_policy(SET CMP0079 NEW)
  endif()

  target_link_libraries(${module_name} PRIVATE common_modules)
  target_compile_definitions(
    ${module_name} PRIVATE MOD_NAMEID=${module_name} "MOD_NAME=\"${module_name}\""
  )
  target_compile_options(
    ${module_name} PRIVATE "-ffile-prefix-map=${CMAKE_SOURCE_DIR}/src/modules/${module_name}/="
  )

  # Set the RPATH of the module to include the installation directory
  set_target_properties(
    ${module_name} PROPERTIES INSTALL_RPATH "${CMAKE_INSTALL_FULL_LIBDIR}/${MAIN_NAME}"
  )

  install(
    TARGETS ${module_name}
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/${MAIN_NAME}/modules
    COMPONENT ${group_name}
  )
endfunction()

# Register docs independently of build targets and dependency checks.
function(register_module_docs module_name group_name)
  if(NOT EXISTS "${MODULES_DIR}/${module_name}/doc/${module_name}.xml")
    message(WARNING "No documentation found for module ${module_name}.")
    return()
  endif()

  # Without add_subdirectory() for building the module, this directory is not created
  # but the markdown doc command writes its output into it, so create it either way.
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/${module_name}")
  docs_add_module("${group_name}" "${module_name}")
  set_property(GLOBAL APPEND PROPERTY ALL_MODULE_DOC_README_TARGETS "${module_name}_readme")
  set_property(GLOBAL APPEND PROPERTY ALL_MODULE_DOC_HTML_TARGETS "${module_name}_doc_html")
endfunction()

add_custom_target(kamailio_docs_man COMMENT "Generating man pages")

# Parse and add extra modules specified by the user
separate_arguments(INCLUDE_MODULES_LIST UNIX_COMMAND "${INCLUDE_MODULES}")
message(STATUS "Extra modules (if module already included already from group is ignored):
    ${INCLUDE_MODULES_LIST}"
)
list(APPEND USER_MODULES_LIST ${INCLUDE_MODULES_LIST})

separate_arguments(EXCLUDED_MODULES_LIST UNIX_COMMAND "${EXCLUDE_MODULES}")
message(STATUS "Excluded modules (exlcude even if in included modules):
    ${EXCLUDED_MODULES_LIST}"
)

# Select modules from all requested groups
foreach(group IN LISTS FULL_MODULE_GROUP_NAMES)
  get_property(MODULES_IN_GROUP VARIABLE PROPERTY "${group}")
  if(VERBOSE)
    list(SORT MODULES_IN_GROUP)
    message(STATUS "Modules in ${group}: ${MODULES_IN_GROUP}")
  endif()
  # remove module_group_prefix.
  # TODO: This feels like a hack since user already provided
  # the group name. Move the check above in these for maybe?
  string(REPLACE "MODULE_GROUP_" "" group_name "${group}")
  select_module_group("${group_name}" "${MODULES_IN_GROUP}")
endforeach()

# Function need first argument to be a string (empty string is fine)
# Name of group_name (cmake component name) to add user specified modules
select_module_group("user_specified_list" "${USER_MODULES_LIST}")

get_property(SELECTED_MODULES GLOBAL PROPERTY ADDED_MODULES_LIST)
list(SORT SELECTED_MODULES)

message(STATUS "Modules to be built: ${SELECTED_MODULES}")

# Configure compile targets before the ALL union so only selected ones build.
foreach(module_name IN LISTS SELECTED_MODULES)
  build_selected_module("${module_name}")
endforeach()

add_custom_target(modules COMMENT "Building modules")
if(NOT SELECTED_MODULES)
  message(WARNING "No modules to build. Did you forget to add a module group or include module?")
else()
  add_dependencies(modules ${SELECTED_MODULES})
endif()

foreach(module_name IN LISTS SELECTED_MODULES)
  get_property(group_name GLOBAL PROPERTY "MODULE_GROUP_${module_name}")
  register_module_docs("${module_name}" "${group_name}")
  docs_install_module("${module_name}" "${group_name}")
endforeach()

# Make docs generation available for all modules even not selected ones but not excluded for the all_modules_docs target.
foreach(module_name IN LISTS MODULE_GROUP_ALL)
  if("${module_name}" IN_LIST SELECTED_MODULES OR "${module_name}" IN_LIST EXCLUDED_MODULES_LIST)
    continue()
  endif()
  register_module_docs("${module_name}" "ALL")
endforeach()

get_property(ALL_MODULE_DOC_README_TARGETS GLOBAL PROPERTY ALL_MODULE_DOC_README_TARGETS)
get_property(ALL_MODULE_DOC_HTML_TARGETS GLOBAL PROPERTY ALL_MODULE_DOC_HTML_TARGETS)

# Snapshot the group-based lists before the every-directory pass below, so
# modules_list_* can cover excluded modules without adding them to all_modules_*.
set(GROUP_ALL_DOC_README_TARGETS ${ALL_MODULE_DOC_README_TARGETS})
set(GROUP_ALL_DOC_HTML_TARGETS ${ALL_MODULE_DOC_HTML_TARGETS})

# Now only the selected moudules docs popoulation
set(SELECTED_DOC_README_TARGETS "")
set(SELECTED_DOC_HTML_TARGETS "")
foreach(module_name IN LISTS SELECTED_MODULES)
  if("${module_name}_readme" IN_LIST ALL_MODULE_DOC_README_TARGETS)
    list(APPEND SELECTED_DOC_README_TARGETS "${module_name}_readme")
  endif()
  if("${module_name}_doc_html" IN_LIST ALL_MODULE_DOC_HTML_TARGETS)
    list(APPEND SELECTED_DOC_HTML_TARGETS "${module_name}_doc_html")
  endif()
endforeach()

# Include every module directory, even if it is excluded from compilation or
# absent from the maintained module groups. Keep the existing all_modules_*
# targets scoped to their current group-based lists.
file(
  GLOB ALL_MODULE_DIRECTORIES CONFIGURE_DEPENDS
  LIST_DIRECTORIES true
  "${MODULES_DIR}/*"
)
foreach(module_dir IN LISTS ALL_MODULE_DIRECTORIES)
  if(NOT IS_DIRECTORY "${module_dir}")
    continue()
  endif()
  get_filename_component(module_name "${module_dir}" NAME)
  if("${module_name}_doc_html" IN_LIST ALL_MODULE_DOC_HTML_TARGETS)
    continue()
  endif()
  register_module_docs("${module_name}" "ALL")
endforeach()
get_property(ALL_EXISTING_MODULE_DOC_README_TARGETS GLOBAL PROPERTY ALL_MODULE_DOC_README_TARGETS)
get_property(ALL_EXISTING_MODULE_DOC_HTML_TARGETS GLOBAL PROPERTY ALL_MODULE_DOC_HTML_TARGETS)

add_custom_target(
  print-modules
  COMMAND ${CMAKE_COMMAND} -E echo
          "----------------------------------------------------------------"
  COMMAND ${CMAKE_COMMAND} -E echo "Module Selection Summary:"
  COMMAND ${CMAKE_COMMAND} -E echo
          "----------------------------------------------------------------"
  COMMAND ${CMAKE_COMMAND} -E cmake_echo_color --green
          "The following modules were chosen to be included:${INCLUDE_MODULES_LIST}"
  COMMAND ${CMAKE_COMMAND} -E cmake_echo_color --red
          "The following modules will be excluded: ${EXCLUDED_MODULES_LIST}"
  COMMAND ${CMAKE_COMMAND} -E echo "The following modules will be built: ${SELECTED_MODULES}"
  VERBATIM
)

add_custom_target(
  modules_readme
  DEPENDS ${SELECTED_DOC_README_TARGETS}
  COMMENT
    "Generating modules readme. Note: This will overwrite README.md files found in source tree"
)

add_custom_target(
  modules_html
  DEPENDS ${SELECTED_DOC_HTML_TARGETS}
  COMMENT "Generating HTML docs for selected modules"
)

add_custom_target(
  modules_list_html
  DEPENDS ${ALL_EXISTING_MODULE_DOC_HTML_TARGETS}
  COMMENT "Generating HTML docs for every module directory"
)

add_custom_target(
  modules_list_readme
  DEPENDS ${ALL_EXISTING_MODULE_DOC_README_TARGETS}
  COMMENT "Generating README.md files for every module directory"
)

add_custom_target(
  modules_docs
  ${docs_in_all_target}
  DEPENDS modules_readme modules_html
  COMMENT "Generating markdown and HTML docs for selected modules"
)

add_custom_target(
  all_modules_readme
  DEPENDS ${GROUP_ALL_DOC_README_TARGETS}
  COMMENT "Generating markdown docs for all modules"
)

add_custom_target(
  all_modules_html
  DEPENDS ${GROUP_ALL_DOC_HTML_TARGETS}
  COMMENT "Generating HTML docs for all modules"
)

add_custom_target(
  all_modules_docs
  DEPENDS all_modules_readme all_modules_html
  COMMENT "Generating markdown and HTML docs for all modules"
)

# No component kamailio_docs is defined after component based installation
# TODO: Fix if possible
add_custom_target(
  install_kamailio_docs
  COMMAND ${CMAKE_COMMAND} --install ${CMAKE_BINARY_DIR} --component kamailio_docs
  DEPENDS modules_docs
  COMMENT "Installing Kamailio documentation"
)
