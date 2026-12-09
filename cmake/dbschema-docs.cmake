# Generate the database DocBook chapters and their combined HTML document.
# These targets correspond to `make docbook-xml` in src/lib/srdb1/schema and
# `make html` in doc/databases/kamailio.
if(NOT XSLTPROC_EXECUTABLE)
  message(STATUS "xsltproc is not found. Skip database documentation targets.")
  return()
endif()

set(DBDOC_OUTPUT_DIR "${CMAKE_BINARY_DIR}/doc/databases/${MAIN_NAME}")
set(DBDOC_SCHEMA_DIR "${CMAKE_SOURCE_DIR}/src/lib/srdb1/schema")
set(DBDOC_SCHEMA_XSL_DIR "${CMAKE_SOURCE_DIR}/doc/stylesheets/dbschema_k/xsl")
set(DBDOC_SCHEMA_XSL "${DBDOC_SCHEMA_XSL_DIR}/docbook.xsl")
set(DBDOC_SCHEMA_CATALOG "${CMAKE_SOURCE_DIR}/doc/stylesheets/dbschema_k/catalog.xml")
set(DBDOC_BOOKINFO "${CMAKE_SOURCE_DIR}/doc/stylesheets/dbschema_k/bookinfo.xml")
set(DBDOC_ENTITIES "${CMAKE_SOURCE_DIR}/doc/docbook/entities.xml")
set(DBDOC_HTML_XSL "${CMAKE_SOURCE_DIR}/doc/docbook/html.xsl")
set(DBDOC_INDEX_SCRIPT "${CMAKE_SOURCE_DIR}/cmake/dbschema-docbook-index.cmake")

file(GLOB DBDOC_SCHEMAS CONFIGURE_DEPENDS "${DBDOC_SCHEMA_DIR}/kamailio-*.xml")
file(GLOB DBDOC_SCHEMA_XSLS CONFIGURE_DEPENDS "${DBDOC_SCHEMA_XSL_DIR}/*.xsl")
file(GLOB DBDOC_HTML_XSLS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/doc/docbook/*.xsl")
set(DBDOC_CHAPTERS "")
set(DBDOC_TABLE_NAMES "")

foreach(schema IN LISTS DBDOC_SCHEMAS)
  get_filename_component(schema_name "${schema}" NAME_WE)
  string(REGEX REPLACE "^kamailio-" "" table_name "${schema_name}")
  set(chapter "${DBDOC_OUTPUT_DIR}/${table_name}-dbschema.xml")
  list(APPEND DBDOC_CHAPTERS "${chapter}")
  list(APPEND DBDOC_TABLE_NAMES "${table_name}")

  add_custom_command(
    OUTPUT "${chapter}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${DBDOC_OUTPUT_DIR}"
    COMMAND
      ${CMAKE_COMMAND} -E env XML_CATALOG_FILES=${DBDOC_SCHEMA_CATALOG} ${XSLTPROC_EXECUTABLE}
      --novalid --xinclude --stringparam dir "${DBDOC_OUTPUT_DIR}" --stringparam prefix
      "${table_name}-" "${DBDOC_SCHEMA_XSL}" "${schema}"
    DEPENDS "${schema}" ${DBDOC_SCHEMA_XSLS} "${DBDOC_SCHEMA_CATALOG}"
    COMMENT "Generating DocBook chapter for ${table_name}"
    VERBATIM
  )
endforeach()

string(JOIN "," DBDOC_TABLE_NAMES_CSV ${DBDOC_TABLE_NAMES})
add_custom_command(
  OUTPUT "${DBDOC_OUTPUT_DIR}/tables.xml"
  COMMAND
    ${CMAKE_COMMAND} "-DOUTPUT=${DBDOC_OUTPUT_DIR}/tables.xml" "-DBOOKINFO=${DBDOC_BOOKINFO}"
    "-DENTITIES=${DBDOC_ENTITIES}" "-DTABLE_NAMES_CSV=${DBDOC_TABLE_NAMES_CSV}" -P
    "${DBDOC_INDEX_SCRIPT}"
  DEPENDS ${DBDOC_CHAPTERS} "${DBDOC_BOOKINFO}" "${DBDOC_ENTITIES}" "${DBDOC_INDEX_SCRIPT}"
  COMMENT "Assembling database DocBook document"
  VERBATIM
)
add_custom_target(dbschema_docbook_xml DEPENDS "${DBDOC_OUTPUT_DIR}/tables.xml")

add_custom_command(
  OUTPUT "${DBDOC_OUTPUT_DIR}/tables.html"
  COMMAND
    ${XSLTPROC_EXECUTABLE} --novalid --xinclude --stringparam base.dir "${DBDOC_OUTPUT_DIR}/"
    --stringparam root.filename tables --stringparam html.stylesheet /css/sr-doc.css --stringparam
    html.ext .html "${DBDOC_HTML_XSL}" tables.xml
  DEPENDS "${DBDOC_OUTPUT_DIR}/tables.xml" ${DBDOC_HTML_XSLS}
  WORKING_DIRECTORY "${DBDOC_OUTPUT_DIR}"
  COMMENT "Generating database HTML documentation"
  VERBATIM
)
add_custom_target(dbschema_docbook_html DEPENDS "${DBDOC_OUTPUT_DIR}/tables.html")
