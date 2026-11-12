# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later
# The legacy PE resource writer consumes x86 SFX stubs, even in x64/ARM64 Sally.
if(CMAKE_GENERATOR MATCHES "^Visual Studio ")
    set(sfx_generator "${CMAKE_GENERATOR}")
else()
    # clang-cl/Ninja builds still use the installed MSVC x86 tools for this
    # frozen-format companion. Derive the generator from the actual installation.
    set(program_files_x86 "ProgramFiles(x86)")
    set(vswhere "$ENV{${program_files_x86}}/Microsoft Visual Studio/Installer/vswhere.exe")
    execute_process(COMMAND "${vswhere}" -latest -products *
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationVersion
        OUTPUT_VARIABLE vs_version OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    string(REGEX MATCH "^[0-9]+" vs_major "${vs_version}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E capabilities OUTPUT_VARIABLE capabilities COMMAND_ERROR_IS_FATAL ANY)
    string(JSON generator_count LENGTH "${capabilities}" generators)
    math(EXPR generator_last "${generator_count} - 1")
    foreach(index RANGE 0 ${generator_last})
        string(JSON name GET "${capabilities}" generators ${index} name)
        if(name MATCHES "^Visual Studio ${vs_major} ")
            set(sfx_generator "${name}")
        endif()
    endforeach()
    if(NOT sfx_generator)
        message(FATAL_ERROR "No CMake generator supports the installed x86 MSVC toolchain")
    endif()
endif()
set(sfx_source "${CMAKE_CURRENT_LIST_DIR}/selfextr")
set(sfx_build "${CMAKE_CURRENT_BINARY_DIR}/selfextr-x86")
set(sfx_packages "${CMAKE_CURRENT_BINARY_DIR}/sfx-packages")
set(sfx_names english czech german spanish french hungarian dutch romanian russian slovak chinesesimplified)
foreach(language IN LISTS sfx_names)
    list(APPEND sfx_outputs "${sfx_packages}/${language}.sfx")
endforeach()
file(GLOB_RECURSE sfx_inputs CONFIGURE_DEPENDS
    "${sfx_source}/*.cpp" "${sfx_source}/*.h"
    "${sfx_source}/*.rc" "${sfx_source}/*.txt"
    "${sfx_source}/*.ico" "${sfx_source}/*.cur")
add_custom_command(OUTPUT ${sfx_outputs}
    COMMAND "${CMAKE_COMMAND}" -S "${sfx_source}" -B "${sfx_build}"
        -G "${sfx_generator}" -A Win32 "-DSFX_OUTPUT_DIR=${sfx_packages}"
    COMMAND "${CMAKE_COMMAND}" --build "${sfx_build}" --config Release --target sfx_packages --parallel 8
    DEPENDS ${sfx_inputs} "${sfx_source}/CMakeLists.txt"
        "${sfx_source}/pack_sfx.py" "${CMAKE_CURRENT_LIST_FILE}"
    COMMENT "Building source ZIP self-extractor packages" VERBATIM)
add_custom_target(zip_sfx_packages DEPENDS ${sfx_outputs})
add_dependencies(plugin_zip zip_sfx_packages)
install(FILES ${sfx_outputs} DESTINATION "plugins/zip/sfx")
