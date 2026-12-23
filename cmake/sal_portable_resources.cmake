# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Portable resources of a module for platforms without PE resources.
# Generated from the same sources the Windows build compiles, never maintained by hand:
#   - its language catalogs (sally/lang/<MODULE>/<language>.json, the source of truth for
#     strings, dialogs and menus) installed as OUTPUT_DIR/lang/<language>.json -
#     src/common/lang/LanguageCatalog.h, cmake/sal_language_catalog.cmake;
#   - a blob table (RCDATA and custom resource types of BLOB_RC) compiled into TARGET,
#     exported as SalModuleResources() - src/common/SalModuleResources.h.
# The version record is one SAL_DEFINE_*_MODULE_VERSION() line in the module's sources
# (src/common/SalModuleVersion.h).
#
#   sal_portable_resources(TARGET t MODULE name OUTPUT_DIR dir
#       [BLOB_RC files... BLOB_RH headers... BLOB_BASE dir])
#
# Creates the custom target <TARGET>_catalogs, a dependency of TARGET.

include_guard(GLOBAL)

get_filename_component(_SAL_PORTABLE_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
include("${CMAKE_CURRENT_LIST_DIR}/sal_language_catalog.cmake")

function(sal_portable_resources)
    cmake_parse_arguments(A "" "TARGET;MODULE;OUTPUT_DIR;BLOB_BASE" "BLOB_RC;BLOB_RH" ${ARGN})
    if(NOT A_TARGET OR NOT A_MODULE OR NOT A_OUTPUT_DIR)
        message(FATAL_ERROR "sal_portable_resources: TARGET, MODULE and OUTPUT_DIR are required")
    endif()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(blob_tool "${_SAL_PORTABLE_ROOT}/cmake/scripts/gen_resource_blobs.py")
    sal_install_language_catalog(TARGET ${A_TARGET} MODULE ${A_MODULE} OUTPUT_DIR "${A_OUTPUT_DIR}/lang")

    if(A_BLOB_RC)
        set(blob_rh_args)
        foreach(rh IN LISTS A_BLOB_RH)
            list(APPEND blob_rh_args --rh "${rh}")
        endforeach()
        if(NOT A_BLOB_BASE)
            list(GET A_BLOB_RC 0 first_rc)
            get_filename_component(A_BLOB_BASE "${first_rc}" DIRECTORY)
        endif()
        set(blobs "${CMAKE_CURRENT_BINARY_DIR}/${A_TARGET}_blobs.cpp")
        add_custom_command(OUTPUT "${blobs}"
            COMMAND "${Python3_EXECUTABLE}" "${blob_tool}" --out "${blobs}" --base "${A_BLOB_BASE}"
                    ${blob_rh_args} ${A_BLOB_RC}
            DEPENDS "${blob_tool}" ${A_BLOB_RC} ${A_BLOB_RH}
            COMMENT "Resource blobs ${A_MODULE}" VERBATIM)
        target_sources(${A_TARGET} PRIVATE "${blobs}")
        target_include_directories(${A_TARGET} PRIVATE "${_SAL_PORTABLE_ROOT}/src")
    endif()
endfunction()
