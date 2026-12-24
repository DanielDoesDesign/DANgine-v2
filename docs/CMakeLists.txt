# `docs` target: HTML documentation (doxygen) in ${CMAKE_BINARY_DIR}/docs/html. Not part of ALL.
#   cmake --build --preset debug --target docs
# Graphviz (dot) is optional: with it you get call graphs and nicer diagrams.
# dot: PATH first, then the default Graphviz install folders.
find_program(DOXY_DOT_EXE dot HINTS "C:/Program Files/Graphviz/bin" "C:/Program Files (x86)/Graphviz/bin")
find_package(Doxygen)
find_package(Python3 COMPONENTS Interpreter)

if(DOXYGEN_FOUND AND Python3_FOUND)
    set(DOXY_SRC ${PROJECT_SOURCE_DIR})
    set(DOXY_OUT ${CMAKE_BINARY_DIR}/docs)
    file(MAKE_DIRECTORY ${DOXY_OUT})
    # Doxygen runs "<filter> <file>"; a wrapper keeps paths with spaces and two-part commands simple.
    if(WIN32)
        set(DOXY_FILTER ${DOXY_OUT}/doxy_filter.cmd)
        file(WRITE ${DOXY_FILTER} "@\"${Python3_EXECUTABLE}\" \"${PROJECT_SOURCE_DIR}/docs/tools/doxy_filter.py\" %1
")
    else()
        set(DOXY_FILTER ${DOXY_OUT}/doxy_filter.sh)
        file(WRITE ${DOXY_FILTER} "#!/bin/sh
exec \"${Python3_EXECUTABLE}\" \"${PROJECT_SOURCE_DIR}/docs/tools/doxy_filter.py\" \"$1\"
")
        file(CHMOD ${DOXY_FILTER} PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
    endif()
    if(DOXY_DOT_EXE)
        set(DOXY_HAVE_DOT YES)
        get_filename_component(DOXY_DOT_PATH "${DOXY_DOT_EXE}" DIRECTORY)
    else()
        set(DOXY_HAVE_DOT NO)
        set(DOXY_DOT_PATH "")
    endif()
    configure_file(${CMAKE_CURRENT_SOURCE_DIR}/Doxyfile.in ${DOXY_OUT}/Doxyfile @ONLY)
    add_custom_target(docs
        COMMAND ${DOXYGEN_EXECUTABLE} ${DOXY_OUT}/Doxyfile
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        COMMENT "Generating documentation (warnings: ${DOXY_OUT}/doxygen-warnings.log)"
        VERBATIM)
else()
    message(STATUS "docs target disabled: Doxygen and Python 3 are needed")
endif()
