# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later
# WinSCP's shared SFTP engine and regular SDK109 plugin.
include(core/portable/EngineTargets.cmake)
winscp_add_engine()
winscp_add_local_files()

# Upstream uses global target names and CMAKE_SOURCE_DIR in its generators.
# Keep its build isolated so it cannot change Sally's flags, resources or targets.
include(ExternalProject)
set(_winscp_putty_args "-DCMAKE_POSITION_INDEPENDENT_CODE=ON")
list(APPEND _winscp_putty_args "-DSALLY_RETAIN_DEBUG_SYMBOLS=ON")
if(POLICY CMP0210)
    list(APPEND _winscp_putty_args "-DCMAKE_POLICY_DEFAULT_CMP0210=NEW")
endif()
list(APPEND _winscp_putty_args
    "-DCMAKE_PROJECT_putty_INCLUDE=${CMAKE_CURRENT_SOURCE_DIR}/putty/BridgeTargets.cmake")
if(WINSCP_ENGINE_DRIVER_SOURCE)
    list(APPEND _winscp_putty_args "-DWINSCP_ENGINE_DRIVER_SOURCE=${WINSCP_ENGINE_DRIVER_SOURCE}")
endif()
if(NOT CMAKE_CONFIGURATION_TYPES)
    list(APPEND _winscp_putty_args "-DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}")
endif()
if(UNIX)
    list(APPEND _winscp_putty_args "-DPUTTY_GTK_VERSION=NONE")
endif()
# The backend must use the host's selected compiler/SDK/architecture as well as
# its generator. LIST_SEPARATOR preserves multi-architecture toolchain values.
foreach(_option CMAKE_SYSTEM_NAME CMAKE_SYSTEM_PROCESSOR CMAKE_SYSTEM_VERSION
    CMAKE_TOOLCHAIN_FILE VCPKG_CHAINLOAD_TOOLCHAIN_FILE
    VCPKG_TARGET_TRIPLET VCPKG_HOST_TRIPLET CMAKE_SYSROOT
    CMAKE_C_COMPILER CMAKE_C_COMPILER_TARGET
    CMAKE_OSX_ARCHITECTURES CMAKE_OSX_SYSROOT CMAKE_OSX_DEPLOYMENT_TARGET
    CMAKE_MSVC_RUNTIME_LIBRARY)
    if(DEFINED ${_option} AND NOT "${${_option}}" STREQUAL "")
        string(REPLACE ";" "|" _value "${${_option}}")
        list(APPEND _winscp_putty_args "-D${_option}=${_value}")
    endif()
endforeach()
if(WINSCP_ENGINE_DRIVER_SOURCE MATCHES "\\.cpp$")
    foreach(_option CMAKE_CXX_COMPILER CMAKE_CXX_COMPILER_TARGET)
        if(DEFINED ${_option} AND NOT "${${_option}}" STREQUAL "")
            list(APPEND _winscp_putty_args "-D${_option}=${${_option}}")
        endif()
    endforeach()
endif()
if(DEFINED VCPKG_TARGET_TRIPLET OR CMAKE_TOOLCHAIN_FILE MATCHES "vcpkg")
    list(APPEND _winscp_putty_args "-DVCPKG_MANIFEST_INSTALL=OFF")
endif()
set(_winscp_library "${CMAKE_SHARED_LIBRARY_PREFIX}sally-winscp-ssh${CMAKE_SHARED_LIBRARY_SUFFIX}")
set(_winscp_import "${CMAKE_IMPORT_LIBRARY_PREFIX}sally-winscp-ssh${CMAKE_IMPORT_LIBRARY_SUFFIX}")
set(_winscp_output "<BINARY_DIR>")
if(CMAKE_CONFIGURATION_TYPES)
    string(APPEND _winscp_output "/$<CONFIG>")
endif()
set(_winscp_byproducts "${_winscp_output}/${_winscp_library}")
if(WIN32)
    list(APPEND _winscp_byproducts "${_winscp_output}/${_winscp_import}")
endif()
ExternalProject_Add(sally_winscp_putty
    SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/putty/upstream"
    BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/putty-backend"
    DOWNLOAD_COMMAND ""
    UPDATE_COMMAND ""
    LIST_SEPARATOR "|"
    CMAKE_ARGS ${_winscp_putty_args}
    BUILD_COMMAND "${CMAKE_COMMAND}" --build <BINARY_DIR> --config $<CONFIG>
        --target sally_winscp_putty_bridge
    BUILD_BYPRODUCTS ${_winscp_byproducts}
    INSTALL_COMMAND ""
    BUILD_ALWAYS TRUE
    EXCLUDE_FROM_ALL TRUE)
add_custom_target(sally_winscp_putty_backend DEPENDS sally_winscp_putty)

# The C ABI keeps PuTTY's private headers and flags out of the portable engine
# and both host frontends. All backend dependencies are resolved inside this DLL.
add_library(sally_winscp_ssh SHARED IMPORTED GLOBAL)
set(_winscp_backend "${CMAKE_CURRENT_BINARY_DIR}/putty-backend")
if(CMAKE_CONFIGURATION_TYPES)
    foreach(_config IN LISTS CMAKE_CONFIGURATION_TYPES)
        string(TOUPPER "${_config}" _CONFIG)
        set_property(TARGET sally_winscp_ssh PROPERTY "IMPORTED_LOCATION_${_CONFIG}"
            "${_winscp_backend}/${_config}/${_winscp_library}")
        if(WIN32)
            set_property(TARGET sally_winscp_ssh PROPERTY "IMPORTED_IMPLIB_${_CONFIG}"
                "${_winscp_backend}/${_config}/${_winscp_import}")
        endif()
    endforeach()
else()
    set_property(TARGET sally_winscp_ssh PROPERTY IMPORTED_LOCATION
        "${_winscp_backend}/${_winscp_library}")
    if(WIN32)
        set_property(TARGET sally_winscp_ssh PROPERTY IMPORTED_IMPLIB "${_winscp_backend}/${_winscp_import}")
    endif()
endif()
add_dependencies(sally_winscp_ssh sally_winscp_putty)
add_library(sally_winscp_transport STATIC EXCLUDE_FROM_ALL core/portable/SecureShell.cpp)
set_target_properties(sally_winscp_transport PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(sally_winscp_transport PUBLIC sally_winscp_engine sally_winscp_ssh)
winscp_compile_options(sally_winscp_transport)

if(COMMAND sal_add_plugin)
    sal_add_plugin(NAME winscp
        SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/salamander/portable"
        SOURCES
            "${CMAKE_CURRENT_SOURCE_DIR}/salamander/portable/Plugin.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/salamander/portable/Dialogs.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/salamander/portable/SiteDialogs.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/salamander/portable/SiteConfiguration.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/salamander/portable/TransferSettings.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/salamander/portable/DiagnosticSettings.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/salamander/portable/Help.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/salamander/portable/RegistrySites.cpp"
        RC "${CMAKE_CURRENT_SOURCE_DIR}/salamander/portable/Dialogs.rc"
        DEF "${CMAKE_CURRENT_SOURCE_DIR}/salamander/portable/winscp.def"
        NO_SHARED NO_PCH
        LIBS sally_winscp_transport sally_winscp_local_files)
    target_include_directories(plugin_winscp BEFORE PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/core/portable")
    add_custom_command(TARGET plugin_winscp POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_FILE:sally_winscp_ssh>" "$<TARGET_FILE_DIR:plugin_winscp>")
    # Refresh even when only the backend changed and the plugin did not relink.
    add_custom_target(sally_winscp_runtime ALL
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_FILE:sally_winscp_ssh>" "$<TARGET_FILE_DIR:plugin_winscp>"
        DEPENDS plugin_winscp sally_winscp_putty VERBATIM)
    set_property(GLOBAL APPEND PROPERTY SAL_EXTRA_POPULATE_DEPS sally_winscp_runtime)
    if(TARGET sally_qt_plugins)
        add_dependencies(sally_qt_plugins sally_winscp_runtime)
    endif()
    if(WIN32)
        if(MSVC)
            set(_winscp_symbols "${_winscp_backend}")
            if(CMAKE_CONFIGURATION_TYPES)
                string(APPEND _winscp_symbols "/$<CONFIG>")
            endif()
            # The backend is an isolated project; retain its matching final PDB too.
            add_custom_command(TARGET sally_winscp_runtime POST_BUILD
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${_winscp_symbols}/sally-winscp-ssh.pdb" "$<TARGET_FILE_DIR:plugin_winscp>"
                VERBATIM)
        endif()
        target_sources(plugin_winscp PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/../shared/plugindarkmode.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/../../combo_dark_paint.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/../../button_dark_paint.cpp")
        target_link_libraries(plugin_winscp PRIVATE sal_platform comctl32 gdi32 dwmapi uxtheme)
        set(_winscp_install_dir "plugins/winscp")
    else()
        set(_winscp_install_dir "bin/plugins/winscp")
    endif()
    install(FILES "$<TARGET_FILE:sally_winscp_ssh>" DESTINATION "${_winscp_install_dir}")
    if(UNIX)
        if(APPLE)
            set(_winscp_origin "@loader_path")
        else()
            set(_winscp_origin "$ORIGIN")
        endif()
        set_target_properties(plugin_winscp PROPERTIES
            BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "${_winscp_origin}")
    endif()
endif()
