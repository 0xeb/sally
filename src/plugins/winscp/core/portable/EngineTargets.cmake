# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later
function(winscp_compile_options target)
    if(MSVC)
        # Sally's directory default conflicts with /W4 on the Ninja command line.
        get_property(options TARGET ${target} PROPERTY COMPILE_OPTIONS)
        list(REMOVE_ITEM options /W3)
        set_property(TARGET ${target} PROPERTY COMPILE_OPTIONS "${options}")
        target_compile_options(${target} PRIVATE /utf-8 /W4)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

function(winscp_add_engine)
    set(_core "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    add_library(sally_winscp_engine STATIC
        "${_core}/FileBuffer.cpp" "${_core}/RemoteFiles.cpp"
        "${_core}/SftpFramer.cpp" "${_core}/SftpPacket.cpp"
        "${_core}/SftpFileSystem.cpp" "${_core}/Terminal.cpp" "${_core}/Synchronize.cpp"
        "${_core}/SiteManagement.cpp" "${_core}/RegistryImport.cpp" "${_core}/RemoteTransfer.cpp" "${_core}/RemoteMutation.cpp" "${_core}/CopyNames.cpp" "${_core}/SessionLog.cpp"
        "${_core}/Synchronizer.cpp" "${_core}/TextConverter.cpp" "${_core}/Queue.cpp" "${_core}/SessionData.cpp" "${_core}/FileOperations.cpp" "${_core}/Transfers.cpp" "${_core}/SiteStore.cpp" "${_core}/HostKeys.cpp" "${_core}/FileMasks.cpp")
    find_package(Threads REQUIRED)
    target_link_libraries(sally_winscp_engine PUBLIC Threads::Threads)
    target_include_directories(sally_winscp_engine PUBLIC "${_core}")
    target_compile_features(sally_winscp_engine PUBLIC cxx_std_17)
    set_target_properties(sally_winscp_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)
    winscp_compile_options(sally_winscp_engine)
endfunction()

function(winscp_add_local_files)
    add_library(sally_winscp_local_files STATIC
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../platform/LegacyRegistry.cpp"
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../platform/DiagnosticFile.cpp"
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../platform/LocalFiles.cpp"
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../platform/FilenameCodec.cpp"
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../platform/DirectoryWatcher.cpp")
    target_link_libraries(sally_winscp_local_files PUBLIC sally_winscp_engine)
    if(WIN32)
        target_link_libraries(sally_winscp_local_files PRIVATE advapi32)
    else()
        find_package(Iconv REQUIRED)
        target_link_libraries(sally_winscp_local_files PRIVATE Iconv::Iconv)
    endif()
    set_target_properties(sally_winscp_local_files PROPERTIES POSITION_INDEPENDENT_CODE ON)
    winscp_compile_options(sally_winscp_local_files)
endfunction()
