if(NOT DEFINED OUTPUT
   OR NOT DEFINED BOOKINFO
   OR NOT DEFINED ENTITIES
   OR NOT DEFINED TABLE_NAMES_CSV
)
  message(FATAL_ERROR "Missing database DocBook index input")
endif()

file(READ "${BOOKINFO}" bookinfo)
# The fragment starts with <book>; tables.xml provides the book element.
string(REGEX REPLACE "^[^\n]*\n" "" bookinfo "${bookinfo}")
string(REPLACE "," ";" table_names "${TABLE_NAMES_CSV}")

set(document "<?xml version=\"1.0\" encoding=\"ISO-8859-1\"?>\n")
string(APPEND document "<!DOCTYPE book PUBLIC \"-//OASIS//DTD DocBook XML V4.4//EN\"\n")
string(APPEND document "  \"http://www.oasis-open.org/docbook/xml/4.4/docbookx.dtd\" [\n")
string(APPEND document "  <!ENTITY % docentities SYSTEM \"file://${ENTITIES}\">\n")
string(APPEND document "  %docentities;\n]>\n")
string(APPEND document "<book xmlns:xi=\"http://www.w3.org/2001/XInclude\">\n")
string(APPEND document "${bookinfo}")
foreach(table_name IN LISTS table_names)
  string(APPEND document "  <xi:include href=\"${table_name}-dbschema.xml\" />\n")
endforeach()
string(APPEND document "</book>\n")

file(WRITE "${OUTPUT}" "${document}")
