# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Standalone shared-core OBJECT libraries compiled once and linked by both native Sally
# (sally.exe) and the multiplatform Qt frontend (sally-qt). Every source listed here must
# compile without precomp.h, INSIDE_SALAMANDER, Qt headers, or HWND UI dependencies.

if(NOT TARGET sally_core_portable)
  add_library(sally_core_portable OBJECT
    "${SAL_SRC}/common/diagnostics/DiagnosticReport.cpp"
    "${SAL_SRC}/common/lang/LanguageCatalog.cpp"
    "${SAL_SRC}/common/lang/LanguageResources.cpp"
    "${SAL_SRC}/common/lang/LanguageServices.cpp" # exports SalGetLanguageServices() to every module loader
    "${SAL_SRC}/common/find/FindContent.cpp"
    "${SAL_SRC}/common/find/FindResultPersistence.cpp"
    "${SAL_SRC}/common/WorkdirsHistorySerializer.cpp"
    "${SAL_SRC}/common/CommandLinePath.cpp"
    "${SAL_SRC}/common/ConfigurationStartup.cpp"
    "${SAL_SRC}/common/ConfigVersionConversions.cpp"
    "${SAL_SRC}/common/InstanceNamespace.cpp"
    "${SAL_SRC}/common/PathCompletion.cpp"
    "${SAL_SRC}/common/SettingsDocument.cpp"
    "${SAL_SRC}/common/text/Utf16RegexBridge.cpp"
    "${SAL_SRC}/common/text/MaskGroup.cpp"
    "${SAL_SRC}/common/unicode/HexPattern.cpp"
    "${SAL_SRC}/common/unicode/ViewerBomText.cpp"
    "${SAL_SRC}/viewer_text_core.cpp"
    "${SAL_SRC}/viewer_text_seek.cpp"
  )
  target_include_directories(sally_core_portable PRIVATE
    "${SAL_SRC}"
    "${SAL_SRC}/common"
    "${SAL_SRC}/common/dep"
  )
  set(_diagnostic_build "${GIT_VERSION}")
  if(GIT_FOUND)
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}" rev-parse HEAD
      OUTPUT_VARIABLE _diagnostic_commit OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}" diff-index --quiet HEAD --
      RESULT_VARIABLE _diagnostic_dirty ERROR_QUIET)
    if(_diagnostic_commit)
      string(APPEND _diagnostic_build " source ${_diagnostic_commit}")
      if(_diagnostic_dirty)
        string(APPEND _diagnostic_build " dirty")
      endif()
    endif()
  endif()
  target_compile_definitions(sally_core_portable PRIVATE SALLY_DIAGNOSTIC_BUILD="${_diagnostic_build}")
  if(TARGET yyjson)
    target_link_libraries(sally_core_portable PUBLIC yyjson)
  endif()
  if(WIN32)
    target_compile_definitions(sally_core_portable PRIVATE
      WIN32 _WINDOWS _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE NOMINMAX
    )
    if(MSVC)
      target_compile_options(sally_core_portable PRIVATE /utf-8)
    endif()
  else()
    target_sources(sally_core_portable PRIVATE "${SAL_SRC}/common/diagnostics/PosixDiagnosticCapture.cpp")
    set_target_properties(sally_core_portable PROPERTIES POSITION_INDEPENDENT_CODE ON)
  endif()
endif()

if(WIN32 AND NOT TARGET sally_core_win32)
  add_library(sally_core_win32 OBJECT
    "${SAL_SRC}/common/Win32TaskListCore.cpp"
    "${SAL_SRC}/common/Win32CompatibilityMode.cpp"
    "${SAL_SRC}/common/Win32SalmonClient.cpp"
    "${SAL_SRC}/common/Win32DiagnosticCapture.cpp"
    "${SAL_SRC}/common/CommandShellService.cpp"
    "${SAL_SRC}/common/Win32ShellBackgroundMenu.cpp" # the shell's context menus (native ShellAction, the Qt build's)
    "${SAL_SRC}/common/Win32ShellContextMenu.cpp"
  )
  target_include_directories(sally_core_win32 PRIVATE
    "${SAL_SRC}"
    "${SAL_SRC}/common"
  )
  target_compile_definitions(sally_core_win32 PRIVATE
    WIN32 _WINDOWS _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE NOMINMAX
  )
  if(MSVC)
    target_compile_options(sally_core_win32 PRIVATE /utf-8)
  endif()
  target_link_libraries(sally_core_win32 PUBLIC advapi32 ole32 shell32 shlwapi user32 version)
endif()
