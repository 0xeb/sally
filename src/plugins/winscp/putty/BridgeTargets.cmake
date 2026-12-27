# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later
# Invoked inside the isolated upstream project, after its targets exist.
if(SALLY_RETAIN_DEBUG_SYMBOLS)
    if(MSVC)
        add_compile_options("$<$<CONFIG:Release>:/Z7>")
        add_link_options("$<$<CONFIG:Release>:/DEBUG>")
    else()
        add_compile_options("$<$<CONFIG:Release>:-g>" "$<$<CONFIG:Release>:-fno-omit-frame-pointer>")
    endif()
endif()
if(WINSCP_ENGINE_DRIVER_SOURCE)
    enable_language(CXX)
endif()
function(winscp_bridge_targets)
    set(_core "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../core/portable")
    get_target_property(_settings_sources settings SOURCES)
    list(FILTER _settings_sources EXCLUDE REGEX "[/\\]storage\\.c$")
    set_property(TARGET settings PROPERTY SOURCES "${_settings_sources}")
    target_sources(settings PRIVATE "${_core}/PuttyStorage.c")
    get_target_property(_event_sources eventloop SOURCES)
    list(FILTER _event_sources EXCLUDE REGEX "[/\\]cliloop\\.c$")
    list(FILTER _event_sources EXCLUDE REGEX "(^|[/\\])(callback|timing|uxsel|handle-wait)\\.c$")
    set_property(TARGET eventloop PROPERTY SOURCES "${_event_sources}")
    target_sources(eventloop PRIVATE "${_core}/PuttyEventLifetime.c")
    get_target_property(_network_sources network SOURCES)
    list(FILTER _network_sources EXCLUDE REGEX "[/\\]network\\.c$")
    # HTTP's empty header terminator completes without a following body byte.
    # Keep the release pristine; fail closed if this pinned adaptation drifts.
    file(READ "${CMAKE_SOURCE_DIR}/proxy/http.c" _http_original)
    set(_http_marker "            bufchain_consume(input, 1);\n")
    set(_http_replacement "${_http_marker}\n            if (is_header && ((output->len == 1 && output->s[0] == '\\n') ||\n                              (output->len == 2 && output->s[0] == '\\r' && output->s[1] == '\\n')))\n                goto done;\n")
    string(REPLACE "${_http_marker}" "${_http_replacement}" _http_fixed "${_http_original}")
    if(_http_fixed STREQUAL _http_original)
        message(FATAL_ERROR "PuTTY HTTP empty-header adaptation no longer matches the pinned source")
    endif()
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/winscp-adaptations")
    file(WRITE "${CMAKE_BINARY_DIR}/winscp-adaptations/http.c" "${_http_fixed}")
    list(FILTER _network_sources EXCLUDE REGEX "(^|[/\\])proxy[/\\]http\\.c$")
    set_property(TARGET network PROPERTY SOURCES "${_network_sources}")
    target_sources(network PRIVATE "${CMAKE_BINARY_DIR}/winscp-adaptations/http.c")
    target_include_directories(network PRIVATE "${CMAKE_SOURCE_DIR}/proxy")
    if(WIN32)
        set_property(TARGET handle-io PROPERTY SOURCES "${_core}/PuttyHandleLifetimeWindows.c")
        # Closing the pinned handle socket retires stdin/stdout but omits the
        # optional stderr reader, whose callback otherwise retains freed state.
        # Adapt only the generated copy and keep the release hashes unchanged.
        file(READ "${CMAKE_SOURCE_DIR}/windows/handle-socket.c" _handle_original)
        set(_handle_marker "    handle_free(hs->recv_h);\n")
        set(_handle_replacement "${_handle_marker}    if (hs->stderr_H) {\n        handle_free(hs->stderr_h);\n        if (hs->stderr_H != hs->send_H && hs->stderr_H != hs->recv_H)\n            CloseHandle(hs->stderr_H);\n    }\n")
        string(REPLACE "${_handle_marker}" "${_handle_replacement}" _handle_fixed "${_handle_original}")
        if(_handle_fixed STREQUAL _handle_original)
            message(FATAL_ERROR "PuTTY handle-socket stderr retirement no longer matches the pinned source")
        endif()
        file(WRITE "${CMAKE_BINARY_DIR}/winscp-adaptations/handle-socket.c" "${_handle_fixed}")
        get_target_property(_handle_network_sources network SOURCES)
        list(FILTER _handle_network_sources EXCLUDE REGEX "[/\\]windows[/\\]handle-socket\\.c$")
        set_property(TARGET network PROPERTY SOURCES "${_handle_network_sources}")
        target_sources(network PRIVATE "${CMAKE_BINARY_DIR}/winscp-adaptations/handle-socket.c")
        file(READ "${CMAKE_SOURCE_DIR}/windows/local-proxy.c" _local_original)
        set(_local_marker [=[    char *cmd_mutable = dupstr(cmd); /* CreateProcess needs non-const char * */
    CreateProcess(NULL, cmd_mutable, NULL, NULL, true,
                  CREATE_NO_WINDOW | NORMAL_PRIORITY_CLASS,
                  NULL, NULL, &si, &pi);
    sfree(cmd_mutable);
    CloseHandle(pi.hThread);
]=])
        set(_local_replacement [=[    wchar_t *cmd_mutable = decode_utf8_to_wide_string(cmd);
    BOOL started = CreateProcessW(NULL, cmd_mutable, NULL, NULL, true,
                  CREATE_NO_WINDOW | NORMAL_PRIORITY_CLASS,
                  NULL, NULL, &si, &pi);
    DWORD start_error = GetLastError();
    sfree(cmd_mutable);
    if (!started) {
        CloseHandle(us_from_cmd); CloseHandle(cmd_to_us);
        CloseHandle(us_to_cmd); CloseHandle(cmd_from_us);
        CloseHandle(us_from_cmd_err); CloseHandle(cmd_err_to_us);
        return dupprintf("Unable to start proxy command: %s", win_strerror(start_error));
    }
    CloseHandle(pi.hThread);
]=])
        string(REPLACE "${_local_marker}" "${_local_replacement}" _local_fixed "${_local_original}")
        if(_local_fixed STREQUAL _local_original)
            message(FATAL_ERROR "PuTTY Unicode local-command process adaptation no longer matches the pinned source")
        endif()
        string(REPLACE "STARTUPINFO si;" "STARTUPINFOW si;" _local_fixed "${_local_fixed}")
        string(REPLACE "PROCESS_INFORMATION pi;" "PROCESS_INFORMATION pi = {0};" _local_fixed "${_local_fixed}")
        string(REPLACE "    si.cb = sizeof(si);" "    memset(&si, 0, sizeof(si));\n    si.cb = sizeof(si);" _local_fixed "${_local_fixed}")
        file(WRITE "${CMAKE_BINARY_DIR}/winscp-adaptations/local-proxy.c" "${_local_fixed}")
        get_target_property(_local_network_sources network SOURCES)
        list(FILTER _local_network_sources EXCLUDE REGEX "[/\\]windows[/\\]local-proxy\\.c$")
        set_property(TARGET network PROPERTY SOURCES "${_local_network_sources}")
        target_sources(network PRIVATE "${CMAKE_BINARY_DIR}/winscp-adaptations/local-proxy.c")
        target_sources(eventloop PRIVATE "${_core}/putty_loop_windows.c")
        target_sources(network PRIVATE "${_core}/PuttyPlatformWindows.c")
        # Preserve the release byte-for-byte. The compiler repair is made
        # in the generated build copy and recorded in integration.md.
        file(READ "${CMAKE_SOURCE_DIR}/windows/gss.c" _gss_original)
        string(REPLACE "return find234(libraries_to_never_unload, module, NULL);"
            "return find234(libraries_to_never_unload, module, NULL) != NULL;"
            _gss_fixed "${_gss_original}")
        if(_gss_fixed STREQUAL _gss_original)
            message(FATAL_ERROR "PuTTY GSS boolean repair no longer matches the pinned source")
        endif()
        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/winscp-adaptations")
        file(WRITE "${CMAKE_BINARY_DIR}/winscp-adaptations/gss.c" "${_gss_fixed}")
        get_target_property(_ssh_sources sshclient SOURCES)
        list(FILTER _ssh_sources EXCLUDE REGEX "[/\\]windows[/\\]gss\\.c$")
        set_property(TARGET sshclient PROPERTY SOURCES "${_ssh_sources}")
        target_sources(sshclient PRIVATE "${CMAKE_BINARY_DIR}/winscp-adaptations/gss.c")
    else()
        target_sources(eventloop PRIVATE "${_core}/putty_loop_unix.c")
        target_sources(network PRIVATE "${_core}/PuttyPlatformUnix.c")
    endif()
    add_library(sally_winscp_putty_bridge SHARED "${_core}/PuttyBridge.c")
    target_compile_definitions(sally_winscp_putty_bridge PRIVATE WINSCP_SSH_EXPORTS)
    if(MSVC)
        target_compile_options(sally_winscp_putty_bridge PRIVATE /we4013)
    endif()
    set_target_properties(sally_winscp_putty_bridge PROPERTIES
        OUTPUT_NAME sally-winscp-ssh C_VISIBILITY_PRESET hidden)
    if(APPLE)
        set_target_properties(sally_winscp_putty_bridge PROPERTIES
            INSTALL_NAME_DIR "@rpath" BUILD_WITH_INSTALL_NAME_DIR TRUE)
    endif()
    target_sources(sshclient PRIVATE "${CMAKE_SOURCE_DIR}/stubs/no-ldisc.c")
    if(WIN32)
        target_sources(sally_winscp_putty_bridge PRIVATE
            "${CMAKE_SOURCE_DIR}/windows/no-jump-list.c")
    endif()
    if(UNIX)
        target_sources(utils PRIVATE "${CMAKE_SOURCE_DIR}/unix/unicode.c")
        target_link_libraries(sally_winscp_putty_bridge PRIVATE charset)
    endif()
    target_include_directories(sally_winscp_putty_bridge PUBLIC "${_core}")
    target_link_libraries(sally_winscp_putty_bridge PRIVATE
        sshclient eventloop settings agent network crypto utils ${platform_libraries})
    if(WINSCP_ENGINE_DRIVER_SOURCE)
        add_executable(winscp_engine_driver "${WINSCP_ENGINE_DRIVER_SOURCE}")
        target_include_directories(winscp_engine_driver BEFORE PRIVATE "${_core}")
        target_compile_features(winscp_engine_driver PRIVATE cxx_std_17)
        target_link_libraries(winscp_engine_driver PRIVATE sally_winscp_putty_bridge)
        if(WINSCP_ENGINE_DRIVER_SOURCE MATCHES "\\.cpp$")
            include("${_core}/EngineTargets.cmake")
            winscp_add_engine()
            winscp_add_local_files()
            add_library(sally_winscp_transport STATIC "${_core}/SecureShell.cpp")
            target_link_libraries(sally_winscp_transport PUBLIC sally_winscp_engine sally_winscp_putty_bridge)
            target_link_libraries(winscp_engine_driver PRIVATE sally_winscp_transport sally_winscp_local_files)
        endif()
        if(MSVC)
            target_compile_options(winscp_engine_driver PRIVATE /utf-8)
            # Upstream intentionally supplies no application manifest.
            set_property(TARGET winscp_engine_driver PROPERTY LINK_FLAGS "/MANIFEST:NO /MANIFESTUAC:NO")
        endif()
    endif()
endfunction()
cmake_language(DEFER CALL winscp_bridge_targets)
