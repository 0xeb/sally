# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Language catalogs: a language module's strings, dialogs and menus live in
# sally/lang/<module>/<language>.json and are installed next to the module as
# <output>/lang/<language>.json, where the module loader finds them
# (src/common/lang/LanguageCatalog.h).
#
#   sal_install_language_catalog(TARGET <target> MODULE <name> OUTPUT_DIR <dir>
#                                [INSTALL_DIR <relative dir>])
#
# Adds <target>_catalogs (copies every catalog of the module), a dependency of <target>,
# and with INSTALL_DIR the install rule that ships them (populate, cmake --install).

include_guard(GLOBAL)

get_filename_component(_SAL_LANGUAGE_CATALOG_ROOT "${CMAKE_CURRENT_LIST_DIR}/../src/lang" ABSOLUTE)

function(sal_install_language_catalog)
  cmake_parse_arguments(A "" "TARGET;MODULE;OUTPUT_DIR;INSTALL_DIR" "" ${ARGN})
  file(GLOB catalogs CONFIGURE_DEPENDS "${_SAL_LANGUAGE_CATALOG_ROOT}/${A_MODULE}/*.json")
  if(NOT catalogs)
    return()
  endif()
  add_custom_target(${A_TARGET}_catalogs
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${A_OUTPUT_DIR}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${catalogs} "${A_OUTPUT_DIR}"
    COMMENT "Language catalogs ${A_MODULE}"
    VERBATIM)
  add_dependencies(${A_TARGET} ${A_TARGET}_catalogs)
  if(A_INSTALL_DIR)
    install(FILES ${catalogs} DESTINATION "${A_INSTALL_DIR}")
  endif()
endfunction()
