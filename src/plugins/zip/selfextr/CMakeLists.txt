# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.21)
project(SallyZipSelfExtractor LANGUAGES CXX RC)
if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "The historical ZIP SFX executable format requires an x86 MSVC build")
endif()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(CMAKE_CXX_STANDARD 17)
set(SFX_OUTPUT_DIR "${CMAKE_BINARY_DIR}/packages" CACHE PATH "Generated SFX packages")
set(languages english czech german spanish french hungarian dutch romanian russian slovak chinesesimplified)
foreach(language IN LISTS languages)
    string(TOUPPER "${language}" language_define)
    if(language STREQUAL "chinesesimplified")
        set(language_define CHINESESIMPL)
    endif()
    set(code_page 1252)
    if(language MATCHES "^(czech|slovak|hungarian|romanian)$")
        set(code_page 1250)
    elseif(language STREQUAL "russian")
        set(code_page 1251)
    elseif(language STREQUAL "chinesesimplified")
        set(code_page 936)
    endif()
    foreach(flavor small big)
        set(target "sfx_${language}_${flavor}")
        set(sources selfextr.cpp extract.cpp inflate.cpp dialog.cpp selfextr.rc)
        if(flavor STREQUAL "big")
            list(APPEND sources extended.cpp)
        endif()
        add_executable(${target} WIN32 ${sources})
        target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
        target_compile_definitions(${target} PRIVATE "${language_define}_VERSION" WIN32 _WINDOWS _CRT_SECURE_NO_WARNINGS)
        if(flavor STREQUAL "big")
            target_compile_definitions(${target} PRIVATE EXT_VER)
        endif()
        # A separate encoded-format executable, never compiled into Sally or
        # exposed through its Unicode SDK. Its existing entry point bypasses CRT.
        target_compile_options(${target} PRIVATE /GS- /Oi /J /U_DEBUG
            "$<$<COMPILE_LANGUAGE:CXX>:/source-charset:utf-8>"
            "$<$<COMPILE_LANGUAGE:CXX>:/execution-charset:.${code_page}>")
        target_link_options(${target} PRIVATE /ENTRY:?WinMainCRTStartup@@YAXXZ /NODEFAULTLIB /MANIFEST:NO)
        target_link_libraries(${target} PRIVATE kernel32 user32 gdi32 shell32 advapi32 comdlg32 ole32 uuid libcmt libvcruntime libucrt)
    endforeach()
    set(package "${SFX_OUTPUT_DIR}/${language}.sfx")
    add_custom_command(OUTPUT "${package}"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/pack_sfx.py"
            --small "$<TARGET_FILE:sfx_${language}_small>"
            --big "$<TARGET_FILE:sfx_${language}_big>"
            --texts "${CMAKE_CURRENT_SOURCE_DIR}/language/${language}/texts.txt"
            --output "${package}"
        DEPENDS sfx_${language}_small sfx_${language}_big pack_sfx.py "language/${language}/texts.txt"
        VERBATIM)
    list(APPEND packages "${package}")
endforeach()
add_custom_target(sfx_packages ALL DEPENDS ${packages})
