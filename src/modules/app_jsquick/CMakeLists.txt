file(GLOB MODULE_SOURCES "*.c")

option(JSQUICK_SYSTEM_QUICKJS
       "app_jsquick: link against system QuickJS-ng instead of the embedded amalgamation" OFF
)

if(JSQUICK_SYSTEM_QUICKJS)
  list(FILTER MODULE_SOURCES EXCLUDE REGEX ".*/quickjs-amalgam\\.c$")
endif()

add_library(${module_name} SHARED ${MODULE_SOURCES})

find_package(Threads REQUIRED)

if(JSQUICK_SYSTEM_QUICKJS)
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    pkg_check_modules(QJS QUIET quickjs-ng)
  endif()
  if(QJS_FOUND)
    target_include_directories(${module_name} PRIVATE ${QJS_INCLUDE_DIRS})
    target_link_libraries(${module_name} PRIVATE ${QJS_LINK_LIBRARIES})
  else()
    find_path(QJS_INCLUDE_DIR quickjs.h PATH_SUFFIXES quickjs quickjs-ng REQUIRED)
    find_library(QJS_LIBRARY NAMES qjs quickjs-ng REQUIRED)
    target_include_directories(${module_name} PRIVATE ${QJS_INCLUDE_DIR})
    target_link_libraries(${module_name} PRIVATE ${QJS_LIBRARY})
  endif()
  target_compile_definitions(${module_name} PRIVATE JSQUICK_SYSTEM_QUICKJS)
else()
  # embedded QuickJS-ng amalgamation: keep its warnings out of the module build
  set_source_files_properties(
    ${CMAKE_CURRENT_SOURCE_DIR}/quickjs-amalgam.c PROPERTIES COMPILE_OPTIONS "-w;-D_GNU_SOURCE"
  )
endif()

target_link_libraries(${module_name} PRIVATE m Threads::Threads)
