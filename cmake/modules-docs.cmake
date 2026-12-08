option(DOCS_XSL_VAIDATION "Docbook document validation" OFF)
option(DOCS_HTML_PANDOC "Generate the HTML documentation with pandoc instead of docbook XSL" OFF)

set(DOCS_SOURCES
    "index.html"
    CACHE STRING "Documentation files list"
)

set(DOCS_README
    ${DOCS_SOURCES}
    CACHE STRING "Readme Documentation files list"
)

set(DOCS_HTML
    ${DOCS_SOURCES}
    CACHE STRING "HTML Documentation files list"
)

set(DOCS_TXT
    ${DOCS_SOURCES}
    CACHE STRING "TXT Documentation files list"
)

set(DOCS_OUTPUT_DIR
    ${CMAKE_BINARY_DIR}/doc/docbook
    CACHE STRING "Path to build HTML docs"
)

set(DOCBOOK_DIR ${CMAKE_SOURCE_DIR}/doc/docbook)
set(STYLESHEET_DIR ${CMAKE_SOURCE_DIR}/doc/stylesheets)
set(DEPS_XSL ${DOCBOOK_DIR}/dep.xsl)
set(SINGLE_HTML_XSL ${DOCBOOK_DIR}/html.xsl)
set(CHUNKED_HTML_XSL ${DOCBOOK_DIR}/html.chunked.xsl)
set(README_XSL ${DOCBOOK_DIR}/readme.xsl)
set(README_MD_XSL ${DOCBOOK_DIR}/readme.md.xsl)
set(README_MD_LUA ${DOCBOOK_DIR}/readme.md.lua)

set(DOCS_HTML_CSS
    "/css/sr-doc.css"
    CACHE STRING "Path to the CSS file"
)

set(DOCS_XML_CATALOG
    ""
    CACHE FILEPATH "Optional XML catalog for module documentation (empty uses the system catalog)"
)
set(DOCS_XSLTPROC_COMMAND ${XSLTPROC_EXECUTABLE})
if(DOCS_XML_CATALOG)
  if(NOT EXISTS "${DOCS_XML_CATALOG}")
    message(FATAL_ERROR "DOCS_XML_CATALOG does not exist: ${DOCS_XML_CATALOG}")
  endif()
  set(DOCS_XSLTPROC_COMMAND ${CMAKE_COMMAND} -E env "XML_CATALOG_FILES=${DOCS_XML_CATALOG}"
                            ${XSLTPROC_EXECUTABLE}
  )
endif()

# Set flags for xtproc for generating documentation and allow user defined
set(DOCS_XSLTPROC_FLAGS
    ""
    CACHE STRING "Xsltransform processor flags"
)
if(NOT DOCS_XSL_VAIDATION)
  if(VERBOSE)
    message(STATUS "DOCS_XSL_VAIDATION=OFF"
                   "Disabling xsl validation when generating documentation"
    )
  endif()
  list(APPEND DOCS_XSLTPROC_FLAGS --novalid)
endif()

# Set pandoc flags for generating README.md files and allow user defined
set(DOCS_PANDOC_FLAGS
    --from=docbook --to=gfm --wrap=none
    CACHE STRING "Pandoc README.md generator flags"
)

# Set pandoc flags for generating HTML files (DOCS_HTML_PANDOC) and allow user
# defined
set(DOCS_PANDOC_HTML_FLAGS
    --from=docbook --to=html5 --standalone
    CACHE STRING "Pandoc HTML generator flags"
)

# Function to add a module docs entry
function(docs_add_module group_name module_name)
  # message(STATUS "Adding documentation for module ${MODULE_NAME}")
  set(module_path "${MODULES_DIR}/${module_name}")
  set(module_doc_path "${module_path}/doc")

  add_custom_target(
    ${module_name}_doc_md
    DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/${module_name}/${module_name}.md
    COMMENT "Processing target ${module_name}_doc_md"
  )

  # This is essentialy an alias of doc_md target but with extra copy command
  # to copy the markdown file to the source tree directory.
  add_custom_target(${module_name}_readme COMMENT "Processing target ${module_name}_readme")
  add_dependencies(${module_name}_readme ${module_name}_doc_md)

  add_custom_target(
    ${module_name}_doc_html
    DEPENDS ${DOCS_OUTPUT_DIR}/${module_name}.html
    COMMENT "Processing target ${module_name}_doc_html"
  )

  add_custom_target(${module_name}_doc COMMENT "Processing target ${module_name}_doc")
  add_dependencies(${module_name}_doc ${module_name}_doc_html)

  # Each version has seperate custon commands for not recompiling all if 1 gets
  # changed.
  # Markdown version used for the README.md of the module. The docbook
  # document is preprocessed with xsltproc and then converted by pandoc.
  add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${module_name}/${module_name}.md
    COMMAND
      ${DOCS_XSLTPROC_COMMAND} ${DOCS_XSLTPROC_FLAGS} --xinclude ${README_MD_XSL} ${module_name}.xml
      | ${PANDOC_EXECUTABLE} ${DOCS_PANDOC_FLAGS} --lua-filter=${README_MD_LUA}
      --output=${CMAKE_CURRENT_BINARY_DIR}/${module_name}/${module_name}.md
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${module_name}/doc/${module_name}.xml ${README_MD_XSL}
            ${README_MD_LUA}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/${module_name}/doc
    COMMENT "Generating markdown documentation for ${module_name}"
  )

  # Add custom command to copy the README.md file after the readme target is
  # built. The readme target depends on doc_md so it will regenerate if
  # it's input changed.
  add_custom_command(
    TARGET ${module_name}_readme
    POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_BINARY_DIR}/${module_name}/${module_name}.md
            ${CMAKE_CURRENT_SOURCE_DIR}/${module_name}/README.md
    COMMENT "Copying README.md file to source tree for ${module_name}"
  )

  if(DOCS_HTML_PANDOC)
    # HTML version generated with pandoc, same preprocessing and lua filter as
    # for the README.md
    add_custom_command(
      OUTPUT ${DOCS_OUTPUT_DIR}/${module_name}.html
      COMMAND ${CMAKE_COMMAND} -E make_directory ${DOCS_OUTPUT_DIR}
      COMMAND
        ${DOCS_XSLTPROC_COMMAND} ${DOCS_XSLTPROC_FLAGS} --xinclude ${README_MD_XSL} ${module_name}.xml
        | ${PANDOC_EXECUTABLE} ${DOCS_PANDOC_HTML_FLAGS} --css=${DOCS_HTML_CSS}
        --lua-filter=${README_MD_LUA} --output=${DOCS_OUTPUT_DIR}/${module_name}.html
      DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${module_name}/doc/${module_name}.xml ${README_MD_XSL}
              ${README_MD_LUA}
      WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/${module_name}/doc
      COMMENT "Generating html documentation with pandoc for ${module_name}"
    )
  else()
    add_custom_command(
      OUTPUT ${DOCS_OUTPUT_DIR}/${module_name}.html
      COMMAND
        # HTML version
        ${DOCS_XSLTPROC_COMMAND} ${DOCS_XSLTPROC_FLAGS} --xinclude --stringparam base.dir
        ${DOCS_OUTPUT_DIR} --stringparam root.filename ${module_name} --stringparam html.stylesheet
        ${DOCS_HTML_CSS} --stringparam html.ext ".html" ${SINGLE_HTML_XSL} ${module_name}.xml
      DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${module_name}/doc/${module_name}.xml ${SINGLE_HTML_XSL}
      WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/${module_name}/doc
      COMMENT "Generating html documentation for ${module_name}"
    )
  endif()
endfunction()

function(docs_install_module module_name group_name)
  install(
    FILES ${CMAKE_CURRENT_SOURCE_DIR}/${module_name}/README.md
    RENAME README.${module_name}.md
    DESTINATION ${CMAKE_INSTALL_DOCDIR}/modules
    COMPONENT ${group_name}
  )
endfunction()
