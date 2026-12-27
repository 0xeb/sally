cmake_minimum_required(VERSION 3.21)

project(Sally LANGUAGES C CXX)
if(WIN32)
  enable_language(RC)
endif()


# [endgame:P4.2] THE FLIP. Sally is a Unicode application: UNICODE/_UNICODE are
# defined unconditionally, so the TCHAR-generic Win32 macros resolve to their W forms.
#
# This was `SALLY_UNICODE_CANARY`, default OFF, and its entire job was to fail
# informatively - turning "what breaks if we define UNICODE?" into a categorisable
# error list instead of an estimate. That job is finished: the whole solution
# (sally.exe, 31 plugins, tools, salext) builds at 0 errors with the define, in
# both Debug and Release, and the private gate is 188/188.
#
# Unconditional, and there is no switch to turn it off. The narrow configuration
# is not a supported build of Sally any more, so offering an option to produce one
# would only create a way to ship or test something that is not the product.
#
# STILL TRUE, and the reason a green build was never the whole bar: a class/flag
# mismatch is a runtime TRACE_C that no compiler detects (see the CFilesBox
# UnicodeWnd bug, sally@ac00cbe9 - registered wide, flagged narrow, compiled
# perfectly, died on the first message). P4.3's GUI smoke is what covers that.
#
# tests/CMakeLists.txt sets the same two definitions and must stay in lockstep:
# that tree compiles these same production sources without including this file.
add_compile_definitions(UNICODE _UNICODE)

# Generate git version header
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/git_version.cmake)

# Detect CI by environment (can be overridden explicitly via -DSAL_UNDER_CI=...).
set(_SAL_UNDER_CI_DEFAULT OFF)
if(DEFINED ENV{CI} AND NOT "$ENV{CI}" STREQUAL "")
  set(_SAL_UNDER_CI_DEFAULT ON)
endif()
option(SAL_UNDER_CI "Enable CI-friendly defaults for reproducible automation builds" ${_SAL_UNDER_CI_DEFAULT})

# Demo/sample plugin toggle.
# Default is ON locally, OFF under CI unless explicitly overridden.
set(_SAL_BUILD_DEMOPLUG_DEFAULT ON)
if(SAL_UNDER_CI)
  set(_SAL_BUILD_DEMOPLUG_DEFAULT OFF)
endif()
option(SAL_BUILD_DEMOPLUG "Build DemoPlug sample plugin (includes DemoPlug FS)" ${_SAL_BUILD_DEMOPLUG_DEFAULT})
option(SALLY_BUILD_QT_FRONTEND "Build the optional Qt 6 Widgets frontend" OFF)
# Off only for builds of the Windows frontend against a Qt without the Buildyard vcpkg
# deployment (Qt's official binaries, cross-built and run under Wine)
option(SALLY_QT_DEPLOY "Deploy the Qt frontend (windeployqt, vcpkg runtime closure, stage)" ON)
set(SALLY_QT_CHANNEL "" CACHE STRING "Optional Qt frontend channel label (e.g. alpha, beta); stamps -qt-<channel> on Qt title/About")
set(SALLY_PREVIEW_REGISTRY_VERSION "" CACHE STRING "Optional preview/beta registry version suffix, e.g. 1.0.21")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/sal_bundled_plugins.cmake")

if(NOT WIN32)
  # Native Sally is Windows-only. Other hosts build only the optional Qt frontend.
  if(NOT SALLY_BUILD_QT_FRONTEND)
    message(FATAL_ERROR "Native Sally builds on Windows only; on this host configure the Qt frontend (-DSALLY_BUILD_QT_FRONTEND=ON).")
  endif()
  include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/sal_qt_frontend_posix.cmake)
  return()
endif()

# ==============================================================================
# Global Settings
# ==============================================================================

if(MSVC)
  cmake_policy(SET CMP0091 NEW)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
  add_compile_options(/MP /W3 /J)
  # Generate PDB files for Release builds too (for debugging crash dumps).
  # Under Ninja or a compiler cache (sccache), /Z7 avoids shared vc*.pdb lock contention
  # and enables object caching while /DEBUG still emits the full final PDB.
  if(CMAKE_GENERATOR MATCHES "Ninja" OR CMAKE_CXX_COMPILER_LAUNCHER)
    add_compile_options("$<$<CONFIG:Release>:/Z7>")
  else()
    add_compile_options("$<$<CONFIG:Release>:/Zi>")
  endif()
  add_link_options("$<$<CONFIG:Release>:/DEBUG>")
elseif(MINGW)
  # MinGW / MinGW-w64 (GCC or Clang, native or cross-compilation)
  add_compile_options(
    -Wall
    -funsigned-char
    -fno-strict-aliasing
    "$<$<CONFIG:Debug>:-g;-O0>"
    "$<$<CONFIG:Release>:-O2>"
  )

  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    # GCC-specific: Allow MSVC-style template code (dependent name lookup)
    add_compile_options(-fpermissive)
    add_link_options(-static-libgcc -static-libstdc++)
  elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    # Clang/LLVM-specific options
    add_compile_options(
      -Wno-microsoft-template  # Allow MSVC template quirks
      -Wno-ignored-pragma-intrinsic
    )
    # Static link C++ runtime for standalone executables
    add_link_options(-static)
  endif()

  add_link_options(-Wl,--no-insert-timestamp)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

# Load common settings
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/sal_common.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/sal_supporter.cmake)

# yyjson 0.12.0 is shared by the core settings reader and the updater (salupdate.exe).
add_library(yyjson STATIC "${SAL_SRC}/common/dep/yyjson/yyjson.c")
target_include_directories(yyjson PUBLIC "${SAL_SRC}/common/dep")

if(NOT SALLY_PREVIEW_REGISTRY_VERSION STREQUAL "")
  list(APPEND SAL_COMMON_DEFINES "SALLY_PREVIEW_REGISTRY_VERSION=\"${SALLY_PREVIEW_REGISTRY_VERSION}\"")
endif()

# Restore NuGet packages (WebView2 SDK, etc.)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/sal_nuget.cmake)

# ==============================================================================
# Main Executable: sally
# ==============================================================================

# Source list (extracted from vcxproj)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/targets/sally_sources.cmake)

add_executable(sally WIN32)
target_sources(sally PRIVATE "${SALLY_PUBLIC_RESOURCE}")

target_include_directories(sally PRIVATE
  "${SALLY_GENERATED_INCLUDE_DIR}"
  ${SAL_COMMON_INCLUDES}
)

target_compile_definitions(sally PRIVATE
  SAFE_ALLOC
  INSIDE_SALAMANDER
  ${SAL_COMMON_DEFINES}
  $<$<CONFIG:Debug>:${SAL_DEBUG_DEFINES}>
  $<${SAL_IS_RELEASE}:${SAL_RELEASE_DEFINES}>
)

target_link_libraries(sally PRIVATE
  sally_supporter_md
  comctl32 mpr ws2_32 netapi32 msimg32 shlwapi oleacc bcrypt # oleacc: accessibility
  yyjson
  ${SAL_COMMON_LIBS}
)

target_link_directories(sally PRIVATE
  "${SAL_SHARED}/libs/${SAL_PLATFORM}"
)

if(MSVC)
  target_link_options(sally PRIVATE
    /SUBSYSTEM:WINDOWS
    /STACK:3145728
    /MANIFEST:NO
  )
elseif(MINGW)
  target_link_options(sally PRIVATE
    -Wl,--subsystem,windows
    -Wl,--stack,3145728
  )
endif()

# Resource file settings
sal_set_rc_platform_defines(${sally_RC})

# bzip2 C sources need BZ_NO_STDIO
file(GLOB BZIP2_C_SOURCES "${SAL_SRC}/common/dep/bzip2/*.c")
set_source_files_properties(${BZIP2_C_SOURCES} PROPERTIES
  COMPILE_DEFINITIONS "BZ_NO_STDIO"
)

# Build reglib as a separate static library
add_library(reglib STATIC
  "${SAL_SRC}/reglib/src/regcopy.cpp"
  "${SAL_SRC}/reglib/src/reginmem.cpp"
  "${SAL_SRC}/reglib/src/registry.cpp"
  "${SAL_SRC}/reglib/src/regparse.cpp"
)
target_include_directories(reglib PRIVATE "${SAL_SRC}/reglib/src" "${SAL_SRC}")
target_compile_definitions(reglib PRIVATE ${SAL_COMMON_DEFINES})

# Platform wrappers for plugins: the I* interfaces' Win32 implementations
# (IFileSystem, IFileEnumerator, IPathService, IEnvironment, IProcess,
# IRegistry) built once in the "worker core standalone" configuration
# (the worker core without the rest of the program), so a plugin DLL can route its OS calls
# through the same wrappers as sally.exe. Each module gets its own globals
# (gFileSystem, ...). sally.exe keeps compiling these sources itself with its
# full Debug diagnostics; a plugin links only the objects it references.
add_library(sal_platform STATIC
  "${SAL_SRC}/common/widepath.cpp"
  "${SAL_SRC}/common/fsutil.cpp"
  "${SAL_SRC}/common/Win32FileSystem.cpp"
  "${SAL_SRC}/common/Win32FileEnumerator.cpp"
  "${SAL_SRC}/common/Win32PathService.cpp"
  "${SAL_SRC}/common/Win32Environment.cpp"
  "${SAL_SRC}/common/Win32Process.cpp"
  "${SAL_SRC}/common/Win32Registry.cpp"
  "${SAL_SRC}/common/LegacyFileApi.cpp"
  "${SAL_SRC}/common/LegacyRegistryApi.cpp"
  "${SAL_SRC}/common/Win32ModuleLoader.cpp"
  "${SAL_SRC}/common/Win32LanguageUi.cpp"
  "${SAL_SRC}/common/Win32Shell.cpp"
  "${SAL_SRC}/common/Win32Clipboard.cpp"
)
target_include_directories(sal_platform PRIVATE "${SAL_SRC}" "${SAL_SRC}/common")
target_compile_definitions(sal_platform PRIVATE
  WIN32 _WINDOWS _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE SALLY_WORKER_CORE_STANDALONE SALLY_CLIPBOARD_STANDALONE
)
if(MSVC)
  target_compile_options(sal_platform PRIVATE /J)
endif()
target_link_libraries(sal_platform PUBLIC advapi32 shlwapi shell32 ole32 user32)

# Add sources excluding reglib (it's linked separately)
set(SAL_SOURCES_NO_REGLIB)
foreach(src IN LISTS SALLY_SOURCES)
  if(NOT src MATCHES "/reglib/src/")
    list(APPEND SAL_SOURCES_NO_REGLIB ${src})
  endif()
endforeach()

# Standalone shared core linked by both native sally.exe and Windows sally-qt.exe
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/targets/sally_core_sources.cmake")

target_sources(sally PRIVATE ${SAL_SOURCES_NO_REGLIB} ${sally_RC})
target_link_libraries(sally PRIVATE reglib sally_core_portable sally_core_win32)

# Shell extension registration (C file with extern "C" linkage)
target_sources(sally PRIVATE "${SAL_SRC}/shexreg.c")

# Output directories
set_target_properties(sally PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${SAL_OUTPUT_BASE}/$<CONFIG>_${SAL_PLATFORM}"
  ARCHIVE_OUTPUT_DIRECTORY "${SAL_OUTPUT_BASE}/$<CONFIG>_${SAL_PLATFORM}/lib"
  LIBRARY_OUTPUT_DIRECTORY "${SAL_OUTPUT_BASE}/$<CONFIG>_${SAL_PLATFORM}/bin"
)

if(SALLY_BUILD_QT_FRONTEND)
  find_package(Qt6 6.9.1 EXACT CONFIG REQUIRED COMPONENTS Core Gui Widgets)
  set(SALLY_QT_DEBUG_RUNTIME_LIBS)
  set(SALLY_QT_RELEASE_RUNTIME_LIBS)
  if(SALLY_QT_DEPLOY) # the MSVC runtime closure deployed next to sally-qt.exe
  set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
  set(CMAKE_INSTALL_DEBUG_LIBRARIES TRUE)
  set(CMAKE_INSTALL_UCRT_LIBRARIES TRUE)
  include(InstallRequiredSystemLibraries)
  foreach(runtime_lib IN LISTS CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS)
    file(TO_CMAKE_PATH "${runtime_lib}" runtime_lib_normalized)
    get_filename_component(runtime_name "${runtime_lib}" NAME)
    if(runtime_name MATCHES "d\\.dll$" OR
       runtime_name MATCHES "(msvcp|vcruntime|concrt).*d_" OR
       runtime_lib_normalized MATCHES "/bin/.*/ucrt/")
      list(APPEND SALLY_QT_DEBUG_RUNTIME_LIBS "${runtime_lib}")
    else()
      list(APPEND SALLY_QT_RELEASE_RUNTIME_LIBS "${runtime_lib}")
    endif()
  endforeach()
  endif()

  set(SALLY_QT_DEPLOY_DIR "${CMAKE_BINARY_DIR}/deploy/sally_qt" CACHE PATH
    "External directory populated by the sally_qt_deploy target")
  set(SALLY_QT_STAGE_DIR "${CMAKE_BINARY_DIR}/stage/sally_qt" CACHE PATH
    "External directory populated by the sally_qt_stage target")
  set(SALLY_QT_HOST_TOOLS_DIR "" CACHE PATH
    "Qt host-tools directory containing windeployqt.exe")
  set(SALLY_QT_VCPKG_INSTALLED_DIR "" CACHE PATH
    "Buildyard-owned vcpkg installed root for Qt runtime closure")
  set(SALLY_QT_VCPKG_TARGET_TRIPLET "x64-windows" CACHE STRING
    "vcpkg target triplet used by the Qt frontend")

  add_executable(sally_qt WIN32
    "${SAL_SRC}/qt/app/main.cpp"
    "${SAL_SRC}/qt/app/QtStartupContext.h"
    "${SAL_SRC}/qt/app/QtLifecycleTrace.cpp"
    "${SAL_SRC}/qt/app/QtLifecycleTrace.h"
    "${SAL_SRC}/qt/app/QtApplicationLifecycle.cpp"
    "${SAL_SRC}/qt/app/QtImportFile.cpp"
    "${SAL_SRC}/qt/app/QtImportFile.h"
    "${SAL_SRC}/qt/app/QtSettings.cpp"
    "${SAL_SRC}/qt/app/QtProfileCatalog.cpp"
    "${SAL_SRC}/qt/dialogs/QtProfileManager.cpp"
    "${SAL_SRC}/common/ConfigProfileStore.cpp"
    "${SAL_SRC}/qt/find/QtFindWindow.cpp"
    "${SAL_SRC}/qt/find/QtFindLogDialog.cpp"
    "${SAL_SRC}/qt/find/QtFindIgnoreDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtMasterPasswordDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtAboutDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtUpdateWindow.cpp"
    "${SAL_SRC}/qt/dialogs/QtSupporterWindow.cpp"
    "${SAL_SRC}/common/update/GitHubRelease.cpp"
    "${SAL_SRC}/common/update/QtPackage.cpp"
    "${SAL_SRC}/common/update/QtUpdatePrepare.cpp"
    "${SAL_SRC}/common/update/UpdateAccess.cpp"
    "${SAL_SRC}/qt/update/QtUpdateApply.cpp"
    "${SAL_SRC}/qt/update/QtUpdatePlatform.cpp"
    # the updater native Sally and Sally Qt share (kb/update/qt-updates.md)
    "${SAL_SRC}/common/update/ReleaseChecksums.cpp"
    "${SAL_SRC}/common/update/ReleaseDownload.cpp"
    "${SAL_SRC}/common/update/UpdateFiles.cpp"
    "${SAL_SRC}/common/update/UpdateInstall.cpp"
    "${SAL_SRC}/common/update/UpdatePackage.cpp"
    "${SAL_SRC}/common/update/UpdateProcesses.cpp"
    "${SAL_SRC}/common/update/UpdaterCommand.cpp"
    "${SAL_SRC}/common/Win32UpdateFileOps.cpp"
    "${SAL_SRC}/common/Win32UpdatePlatform.cpp"
    "${SAL_SRC}/common/zip/ZipReader.cpp"
    "${SAL_SRC}/qt/find/QtFindIgnoreDialog.h"
    "${SAL_SRC}/qt/find/QtFindLogDialog.h"
    "${SAL_SRC}/qt/find/QtFindSearch.cpp"
    "${SAL_SRC}/qt/find/QtFindSearch.h"
    "${SAL_SRC}/qt/find/QtFindWindow.h"
    "${SAL_SRC}/qt/viewer/QtViewerWindow.cpp"
    "${SAL_SRC}/qt/viewer/QtViewerWindow.h"
    "${SAL_SRC}/qt/viewer/QtViewerDialogs.cpp"
    "${SAL_SRC}/qt/viewer/QtViewerDialogs.h"
    "${SAL_SRC}/common/ViewerSelection.h"
    "${SAL_SRC}/common/ui/FindLayout.h"
    "${SAL_SRC}/common/find/FindWalk.h"
    "${SAL_SRC}/common/find/FindContent.h"
    "${SAL_SRC}/common/CommandLineParser.cpp" # Sally's own switches (-profile, -t)
    "${SAL_SRC}/qt/app/QtSettings.h"
    "${SAL_SRC}/common/MainConfigValues.h"
    "${SAL_SRC}/common/CopyMoveOptionsValues.h"
    "${SAL_SRC}/qt/app/QtMainMenuPopups.cpp"
    "${SAL_SRC}/common/text/WideCollation.cpp" # the sort's name comparison (common/PaneSort.h)
    "${SAL_SRC}/common/text/PluralExpander.cpp" # the selection summary's plural texts
    "${SAL_SRC}/common/text/CaseFolding.cpp" # the masks' "*.ext" comparison, as native's
    "${SAL_SRC}/common/PathDisplayUtils.cpp" # Change Case's names (AlterFileNameW, common/PaneChangeCase.h)
    "${SAL_SRC}/qt/app/QtMainMenuPopups.h"
    "${SAL_SRC}/qt/app/QtStartupExtension.cpp"
    "${SAL_SRC}/qt/app/QtStartupExtension.h"
    "${SAL_SRC}/qt/app/QtApplicationLifecycle.h"
    "${SAL_SRC}/qt/app/QtLanguage.cpp"
    "${SAL_SRC}/qt/app/QtLanguage.h"
    "${SAL_SRC}/common/lang/LanguageCatalog.h"
    "${SAL_SRC}/qt/mainwindow/QtMainFrame.cpp"
    "${SAL_SRC}/qt/mainwindow/QtMainFrameConfigCommands.cpp"
    "${SAL_SRC}/qt/mainwindow/QtMainFrameHelp.cpp"
    "${SAL_SRC}/qt/mainwindow/QtMainFramePlugins.cpp"
    "${SAL_SRC}/qt/platform/QtPluginHost.h"
    "${SAL_SRC}/common/PluginMenuModel.h"
    "${SAL_SRC}/qt/platform/plugins/QtPluginHostSdk.cpp"
    "${SAL_SRC}/qt/platform/plugins/QtPluginBars.cpp"
    "${SAL_SRC}/qt/platform/plugins/QtPluginBars.h"
    "${SAL_SRC}/qt/platform/plugins/QtExternalArchivers.cpp" # RAR, ARJ, ACE ... run as programs
    "${SAL_SRC}/qt/platform/plugins/QtExternalArchivers.h"
    "${SAL_SRC}/qt/platform/plugins/QtPluginSdk.h"
    "${SAL_SRC}/qt/platform/plugins/QtPluginSdkDefaults.h"
    # native's AES and SHA-1 for the plugins (GetSalamanderCrypt)
    "${SAL_SRC}/qt/platform/plugins/QtPluginCrypt.cpp"
    "${SAL_SRC}/qt/platform/plugins/QtPluginCrypt.h"
    "${SAL_SRC}/common/security/CredentialRewriteJournal.cpp"
    "${SAL_SRC}/qt/app/CredentialSession.cpp"
    "${SAL_SRC}/common/dep/crypt/aescrypt.c"
    "${SAL_SRC}/common/dep/crypt/aeskey.c"
    "${SAL_SRC}/common/dep/crypt/aestab.c"
    "${SAL_SRC}/common/dep/crypt/fileenc.c"
    "${SAL_SRC}/common/dep/crypt/hmac.c"
    "${SAL_SRC}/common/dep/crypt/pwd2key.c"
    "${SAL_SRC}/common/dep/crypt/sha1.c"
    "${SAL_SRC}/qt/mainwindow/QtMainFrame.h"
    "${SAL_SRC}/qt/mainwindow/QtMainFrameSpec.h"
    "${SAL_SRC}/qt/mainwindow/QtTopRebar.cpp"
    "${SAL_SRC}/qt/mainwindow/QtTopRebar.h"
    "${SAL_SRC}/qt/mainwindow/QtMainClient.cpp"
    "${SAL_SRC}/qt/mainwindow/QtMainClientArchives.cpp"
    "${SAL_SRC}/qt/mainwindow/QtMainClientClipboard.cpp"
    "${SAL_SRC}/qt/mainwindow/QtPanel.cpp"
    "${SAL_SRC}/qt/mainwindow/QtPanelTabStrip.cpp"
    "${SAL_SRC}/qt/mainwindow/QtFolderTreePane.cpp"
    "${SAL_SRC}/qt/mainwindow/QtSyncErrorPane.cpp"
    "${SAL_SRC}/common/PanelTabPairs.cpp"
    "${SAL_SRC}/common/PanelSynchronization.cpp"
    "${SAL_SRC}/common/FolderTree.cpp"
    "${SAL_SRC}/common/FolderTreeService.cpp"
    "${SAL_SRC}/common/Win32FolderTreeReader.cpp"
    "${SAL_SRC}/qt/mainwindow/QtMainClientTabs.cpp"
    "${SAL_SRC}/common/PanelTabs.cpp"
    "${SAL_SRC}/qt/mainwindow/QtMainClient.h"
    "${SAL_SRC}/qt/mainwindow/QtPanel.h"
    "${SAL_SRC}/qt/mainwindow/QtPanelText.h"
    "${SAL_SRC}/common/ui/NameDisplayText.h"
    "${SAL_SRC}/qt/mainwindow/QtDirectoryLine.cpp"
    "${SAL_SRC}/qt/mainwindow/QtDirectoryLine.h"
    "${SAL_SRC}/qt/mainwindow/QtPathText.cpp"
    "${SAL_SRC}/qt/mainwindow/QtPathText.h"
    "${SAL_SRC}/common/ui/PathTextRuns.h"
    "${SAL_SRC}/qt/mainwindow/QtHeaderLine.cpp"
    "${SAL_SRC}/qt/mainwindow/QtHeaderLine.h"
    "${SAL_SRC}/common/ui/HeaderLineLayout.h"
    "${SAL_SRC}/qt/mainwindow/QtSalSvg.cpp"
    "${SAL_SRC}/qt/mainwindow/QtSalSvg.h"
    "${SAL_SRC}/common/ui/StatusLineLayout.h"
    "${SAL_SRC}/common/ui/StatusLinePalette.h"
    "${SAL_SRC}/qt/mainwindow/QtMainClientSpec.h"
    "${SAL_SRC}/common/ui/SplitLayout.h"
    "${SAL_SRC}/qt/mainwindow/QtMenuBar.cpp"
    "${SAL_SRC}/qt/mainwindow/QtMenuBar.h"
    "${SAL_SRC}/common/ui/MenuBarSpec.h"
    "${SAL_SRC}/qt/accessibility/QtAccessible.cpp"
    "${SAL_SRC}/qt/accessibility/QtAccessible.h"
    "${SAL_SRC}/common/ui/AccessibleSpec.h"
    "${SAL_SRC}/common/ui/MainFramePalette.h"
    "${SAL_SRC}/qt/mainwindow/QtMainFrameResources.qrc"
    "${SAL_SRC}/qt/mainwindow/QtStockIcons.qrc" # generated from the stock icon lists
    "${SAL_SRC}/qt/mainwindow/sally_qt.rc"
    "${SAL_SRC}/qt/platform/windows/QtWindowsBootstrap.cpp"
    "${SAL_SRC}/qt/platform/windows/QtWindowsBootstrap.h"
    "${SAL_SRC}/qt/platform/QtGdiText.h"
    "${SAL_SRC}/qt/platform/windows/QtGdiTextWindows.cpp"
    "${SAL_SRC}/qt/platform/QtShellIcons.h"
    "${SAL_SRC}/qt/mainwindow/QtPanelIcons.cpp"
    "${SAL_SRC}/qt/mainwindow/QtPanelIconReader.cpp"
    "${SAL_SRC}/qt/mainwindow/QtBottomToolBar.cpp"
    "${SAL_SRC}/qt/mainwindow/QtCommandLine.cpp"
    "${SAL_SRC}/qt/mainwindow/QtMenuPopup.cpp"
    "${SAL_SRC}/qt/mainwindow/QtToolTip.cpp"
    "${SAL_SRC}/qt/mainwindow/QtMainToolBar.cpp"
    "${SAL_SRC}/qt/mainwindow/QtDriveBar.cpp"
    "${SAL_SRC}/qt/mainwindow/QtPluginsBar.cpp"
    "${SAL_SRC}/qt/mainwindow/QtPluginToolBar.cpp"
    "${SAL_SRC}/qt/mainwindow/QtPluginToolBar.h"
    "${SAL_SRC}/qt/mainwindow/QtIconTextBar.cpp"
    "${SAL_SRC}/qt/mainwindow/QtDriveBar.h"
    "${SAL_SRC}/common/ui/DriveBarSpec.h"
    "${SAL_SRC}/qt/mainwindow/QtMainToolBar.h"
    "${SAL_SRC}/qt/mainwindow/QtMainToolBarSpec.h"
    "${SAL_SRC}/qt/mainwindow/QtToolBarImages.cpp"
    "${SAL_SRC}/qt/mainwindow/QtToolBarImages.h"
    "${SAL_SRC}/common/ui/MainToolBarButtons.h"
    "${SAL_SRC}/common/ui/PngPixels.h"
    "${SAL_SRC}/common/dep/pnglite/pnglite.c"
    # pnglite's inflate: the zlib native Sally compiles (Qt's official Windows build keeps its own private)
    "${SAL_SRC}/common/dep/zlib/adler32.c"
    "${SAL_SRC}/common/dep/zlib/compress.c"
    "${SAL_SRC}/common/dep/zlib/crc32.c"
    "${SAL_SRC}/common/dep/zlib/deflate.c"
    "${SAL_SRC}/common/dep/zlib/inffast.c"
    "${SAL_SRC}/common/dep/zlib/inflate.c"
    "${SAL_SRC}/common/dep/zlib/inftrees.c"
    "${SAL_SRC}/common/dep/zlib/trees.c"
    "${SAL_SRC}/common/dep/zlib/zutil.c"
    "${SAL_SRC}/qt/mainwindow/QtBottomToolBar.h"
    "${SAL_SRC}/common/ui/BottomBarSpec.h"
    "${SAL_SRC}/common/ui/ToolBarLayout.h"
    "${SAL_SRC}/qt/mainwindow/QtPanelIcons.h"
    "${SAL_SRC}/qt/mainwindow/QtPanelIconReader.h"
    "${SAL_SRC}/qt/platform/windows/QtShellIconsWindows.cpp"
    "${SAL_SRC}/qt/platform/plugins/QtPluginActions.cpp" # the palette and shortcuts in plugin windows, over native's service
    "${SAL_SRC}/qt/platform/plugins/QtPluginControlsWin.h" # the palette and shortcuts in plugin windows, over native's service
    "${SAL_SRC}/command_actions_plugins.cpp"
    "${SAL_SRC}/command_actions_resources.cpp"
    "${SAL_SRC}/command_actions_resource_cache.cpp" # plugin action declarations kept between starts
    "${SAL_SRC}/common/commands/PluginActionBridgeMetadata.cpp"
    "${SAL_SRC}/common/commands/PluginActionLifetime.cpp"
    "${SAL_SRC}/common/commands/PluginActionMetadata.cpp"
    "${SAL_SRC}/qt/platform/windows/QtIconOverlaysWindows.cpp" # TortoiseGit's, OneDrive's ... marks
    "${SAL_SRC}/common/Win32LongPathSetting.cpp"
    "${SAL_SRC}/qt/platform/windows/QtNetworkWindows.cpp"
    "${SAL_SRC}/qt/platform/windows/QtNtfsServicesWindows.cpp"
    "${SAL_SRC}/qt/platform/windows/QtChangeNotifierWindows.cpp"
    "${SAL_SRC}/qt/platform/windows/QtSystemCaretWindows.cpp"
    "${SAL_SRC}/qt/controls/QtControlPainter.cpp"
    "${SAL_SRC}/qt/controls/QtEditLine.cpp"
    "${SAL_SRC}/qt/controls/QtListPopup.cpp"
    "${SAL_SRC}/qt/controls/QtListPopup.h"
    "${SAL_SRC}/qt/controls/QtControlPainter.h"
    "${SAL_SRC}/qt/controls/QtScrollBar.cpp"
    "${SAL_SRC}/qt/controls/QtScrollBar.h"
    "${SAL_SRC}/qt/platform/QtThemeParts.h"
    "${SAL_SRC}/qt/platform/windows/QtThemePartsWindows.cpp"
    "${SAL_SRC}/qt/dialogs/QtDialogHost.cpp"
    "${SAL_SRC}/qt/dialogs/QtDialogHost.h"
    "${SAL_SRC}/qt/dialogs/QtDialogControls.cpp"
    "${SAL_SRC}/qt/dialogs/QtOverwriteDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtFileErrorDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtSizeResultsDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtSpeedLimitDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtSkillLevelDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtImportConfigDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtLanguageSelectorDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtChangeCaseDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtCompareDirsDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtArchiveUpdateDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtArchiveUpdateDialog.h"
    "${SAL_SRC}/qt/dialogs/QtFileListDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtConvertDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtPackDialogs.cpp"
    "${SAL_SRC}/qt/dialogs/QtPluginsManagerDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtDriveInfoDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtDisconnectDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtSharesDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtMonthCalendarPopup.cpp"
    "${SAL_SRC}/qt/dialogs/QtChangeAttrDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtAdvancedOptionsDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtExitingDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtProgressDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtPluginProgressDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtDialogControls.h"
    "${SAL_SRC}/qt/dialogs/QtMessageBox.cpp"
    "${SAL_SRC}/qt/dialogs/QtDiagnosticReportDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtWaitWindow.cpp"
    "${SAL_SRC}/qt/dialogs/QtWaitWindow.h"
    "${SAL_SRC}/qt/dialogs/QtMessageBox.h"
    "${SAL_SRC}/qt/dialogs/QtSelectMaskDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtFilterDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtConfigurationDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtDialogTree.cpp"
    "${SAL_SRC}/qt/dialogs/QtChangeDirDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtPathSuggestions.cpp"
    "${SAL_SRC}/qt/dialogs/QtCompareArgsDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtChangeDirDialog.h"
    "${SAL_SRC}/qt/dialogs/QtDialogListBox.cpp"
    "${SAL_SRC}/qt/dialogs/QtDialogListBox.h"
    "${SAL_SRC}/qt/dialogs/QtCustomizeToolbarDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtCustomizeToolbarDialog.h"
    "${SAL_SRC}/common/ui/ToolBarCustomize.h"
    "${SAL_SRC}/common/ToolBarConfigValues.h"
    "${SAL_SRC}/qt/dialogs/QtSelectionDialogs.cpp"
    "${SAL_SRC}/qt/dialogs/QtQuickRenameDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtQuickRenameDialog.h"
    "${SAL_SRC}/qt/dialogs/QtCreateDirectoryDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtCreateDirectoryDialog.h"
    "${SAL_SRC}/qt/dialogs/QtEditNewFileDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtEditNewFileDialog.h"
    "${SAL_SRC}/qt/dialogs/QtChangeIconDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtChangeIconDialog.h"
    "${SAL_SRC}/common/EditNewFileName.h"
    "${SAL_SRC}/qt/dialogs/QtSallyMessageBox.cpp"
    "${SAL_SRC}/qt/dialogs/QtPrompt.cpp"
    "${SAL_SRC}/qt/dialogs/QtPrompt.h"
    "${SAL_SRC}/qt/dialogs/QtSallyMessageBox.h"
    "${SAL_SRC}/qt/dialogs/QtCopyMoveDialog.cpp"
    "${SAL_SRC}/qt/dialogs/QtCopyMoveDialog.h"
    "${SAL_SRC}/qt/dialogs/QtSelectMaskDialog.h"
    "${SAL_SRC}/common/ui/IconBlend.h"
    "${SAL_SRC}/common/ui/IconPixels.h"
    # the system's colour dialog (ChooseColor's place)
    "${SAL_SRC}/qt/platform/QtChooseColor.cpp"
    "${SAL_SRC}/qt/platform/QtChooseColor.h"
    # the platform's places and volumes
    "${SAL_SRC}/qt/platform/QtPlatformServices.cpp"
    "${SAL_SRC}/qt/platform/QtPlatformServices.h"
    "${SAL_SRC}/qt/mainwindow/QtDriveBarVolumes.cpp"
    "${SAL_SRC}/qt/mainwindow/QtDriveBarVolumes.h"
    "${SAL_SRC}/common/IVolumes.h"
    "${SAL_SRC}/common/PathModel.h"
    "${SAL_SRC}/common/Win32Volumes.cpp"
    # the panes' rows: the model, the background reads, the shared listing and
    # description, and the Win32 file system with native's long-path preparation
    "${SAL_SRC}/qt/pane/QtPaneModel.cpp"
    "${SAL_SRC}/qt/pane/QtPaneModel.h"
    "${SAL_SRC}/qt/pane/QtPaneLister.cpp"
    "${SAL_SRC}/qt/pane/QtPaneLister.h"
    "${SAL_SRC}/common/DiskListing.h"
    "${SAL_SRC}/common/PaneListing.h"
    "${SAL_SRC}/common/PaneRow.h"
    "${SAL_SRC}/common/widepath.cpp"
    "${SAL_SRC}/common/fsutil.cpp"
    "${SAL_SRC}/common/Win32FileSystem.cpp"
    "${SAL_SRC}/common/Win32PathService.cpp"
    "${SAL_SRC}/common/Win32Environment.cpp"
    # plugins' path functions
    "${SAL_SRC}/common/SalPathWide.cpp"
    "${SAL_SRC}/common/SubstResolution.cpp"
    # Commands > Command Shell: native's system command shell and Windows Terminal services
    "${SAL_SRC}/qt/platform/QtCommandShells.h"
    "${SAL_SRC}/qt/platform/windows/QtCommandShellsWindows.cpp"
    "${SAL_SRC}/common/CommandShellFlow.h"
    "${SAL_SRC}/common/ShellTarget.h"
    "${SAL_SRC}/common/UserMenuConditions.cpp"
    "${SAL_SRC}/common/CommandShellSettings.h"
    "${SAL_SRC}/common/CommandShellSettings.cpp"
    "${SAL_SRC}/common/WindowsTerminalCatalog.h"
    "${SAL_SRC}/common/ui/ComboListItem.h"
    "${SAL_SRC}/common/WindowsTerminalService.cpp"
    "${SAL_SRC}/common/Win32ExecutableLocator.cpp"
    "${SAL_SRC}/common/Win32Process.cpp"
    "${SAL_SRC}/common/Win32Utf8.cpp"
  )
  set_source_files_properties(
    "${SAL_SRC}/common/WindowsTerminalService.cpp" "${SAL_SRC}/common/Win32ExecutableLocator.cpp"
    "${SAL_SRC}/common/Win32Utf8.cpp"
    PROPERTIES COMPILE_DEFINITIONS "SALLY_WINDOWS_TERMINAL_STANDALONE;SALLY_EXECUTABLE_LOCATOR_STANDALONE")
  # the Win32 seams without the native core
  set_source_files_properties(
    "${SAL_SRC}/common/widepath.cpp" "${SAL_SRC}/common/fsutil.cpp"
    "${SAL_SRC}/common/Win32FileSystem.cpp" "${SAL_SRC}/common/Win32PathService.cpp"
    "${SAL_SRC}/common/Win32Environment.cpp"
    "${SAL_SRC}/common/SalPathWide.cpp" "${SAL_SRC}/common/SubstResolution.cpp"
    PROPERTIES COMPILE_DEFINITIONS "SALLY_WORKER_CORE_STANDALONE;_CRT_SECURE_NO_WARNINGS")
  target_include_directories(sally_qt PRIVATE
    "${SALLY_GENERATED_INCLUDE_DIR}"
    "${SAL_SRC}"
    "${SAL_SRC}/qt"
    "${SAL_SRC}/common/dep"
  )
  # Find's content search without the native core: the expression and byte engines and the
  # encoding-aware text search in a library of their own (sally.exe compiles the same sources with its
  # core, so their standalone switches must not reach it)
  add_library(sal_qt_find_content STATIC
    "${SAL_SRC}/common/regexp.cpp"
    "${SAL_SRC}/common/moore.cpp"
    "${SAL_SRC}/common/text/ContentSearcher.cpp"
    "${SAL_SRC}/common/text/EncodingDetector.cpp"
  )
  target_include_directories(sal_qt_find_content PRIVATE "${SAL_SRC}" "${SAL_SRC}/common")
  target_compile_definitions(sal_qt_find_content PRIVATE UNICODE _UNICODE NOMINMAX _CRT_SECURE_NO_WARNINGS
    SALLY_SEARCH_ENGINES_STANDALONE SALLY_CONTENT_SEARCHER_STANDALONE SALLY_ENCODING_DETECTOR_STANDALONE)
  include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/sal_qt_commands.cmake")
  target_link_libraries(sally_qt PRIVATE sal_qt_find_content)
  if(WIN32)
    target_link_libraries(sally_qt PRIVATE reglib) # -C's import: native's .reg parse (QtSettings.cpp)
  endif()
  # the supporter certificate (the About box): native's supporter core, its include folder (common/)
  target_link_libraries(sally_qt PRIVATE sally_supporter_md)
  # one instance and Task List over native's shared process list (common/Win32TaskListCore)
  target_sources(sally_qt PRIVATE
    "${SAL_SRC}/keyboard.cpp"
    "${SAL_SRC}/md5.cpp"
    "${SAL_SRC}/common/ActivationIpcProtocol.cpp"
    "${SAL_SRC}/qt/app/QtInstanceHandoverWin.cpp"
    "${SAL_SRC}/qt/dialogs/QtTaskListDialog.cpp"
    "${SAL_SRC}/qt/mainwindow/QtMainFrameTasksWin.cpp"
    "${SAL_SRC}/qt/mainwindow/QtMainClientShellMenuWin.cpp"
    "${SAL_SRC}/qt/platform/QtShellMenuWin.cpp"
  )
  set_source_files_properties("${SAL_SRC}/keyboard.cpp" PROPERTIES COMPILE_DEFINITIONS SALLY_KEYBOARD_STANDALONE)
  set_source_files_properties("${SAL_SRC}/command_actions_plugins.cpp" PROPERTIES COMPILE_DEFINITIONS SALLY_PLUGIN_ACTIONS_STANDALONE)
  # ZLIB and BZIP2 as Sally gives them to its plugins
  target_sources(sally_qt PRIVATE "${SAL_SRC}/salzlib.cpp" "${SAL_SRC}/salbzip2.cpp" ${BZIP2_C_SOURCES})
  set_source_files_properties("${SAL_SRC}/salzlib.cpp" "${SAL_SRC}/salbzip2.cpp" PROPERTIES
    COMPILE_DEFINITIONS SALLY_PLUGIN_COMPRESSION_STANDALONE)
  set_source_files_properties("${SAL_SRC}/md5.cpp" PROPERTIES COMPILE_DEFINITIONS SALLY_MD5_STANDALONE)
  set_source_files_properties("${SAL_SRC}/common/ActivationIpcProtocol.cpp" PROPERTIES COMPILE_DEFINITIONS SALLY_ACTIVATION_IPC_STANDALONE)
  # <windows.h> reaches the Qt sources through the file-system seam: no min/max macros
  target_compile_definitions(sally_qt PRIVATE NOMINMAX SALLY_PATH_DISPLAY_STANDALONE) # common/PathDisplayUtils.cpp without the precompiled header
  target_link_libraries(sally_qt PRIVATE
    sally_core_portable
    sally_core_win32
    sal_platform # the existing standalone Win32 shell service
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    yyjson
    gdi32
    dwmapi
    ole32
    shell32 # CommandLineToArgvW; SHGetFileInfo, the folder icon
    comctl32 # the toolbar icons' image list
    comdlg32 # plugins' Open and Save dialogs
    uxtheme # the command line's themed drop-down button
    usp10 # an edit's text: ScriptStringOut, as the edit control draws it
    shlwapi # the Win32 seams
    mpr     # WNetConnectionDialog / WNetDisconnectDialog
    netapi32 # NetShareEnum / NetShareDel
    advapi32
    user32
  )
  # sally_qt.rc embeds the manifest (sally_qt.manifest: the Common-Controls v6 dependency hosted plugins need), so the
  # linker writes none of its own
  target_link_options(sally_qt PRIVATE /MANIFEST:NO)
  sal_set_rc_platform_defines("${SAL_SRC}/qt/mainwindow/sally_qt.rc")
  set_source_files_properties("${SAL_SRC}/common/text/WideCollation.cpp" PROPERTIES COMPILE_DEFINITIONS SALLY_WIDE_COLLATION_STANDALONE)
  set_source_files_properties("${SAL_SRC}/common/text/CaseFolding.cpp" PROPERTIES COMPILE_DEFINITIONS SALLY_CASE_FOLDING_STANDALONE)
  set_source_files_properties("${SAL_SRC}/common/text/PluralExpander.cpp" PROPERTIES COMPILE_DEFINITIONS SALLY_PLURAL_EXPANDER_STANDALONE)
  set_source_files_properties("${SAL_SRC}/common/CommandLineParser.cpp" PROPERTIES COMPILE_DEFINITIONS SALLY_COMMAND_LINE_PARSER_STANDALONE)
  set_target_properties(sally_qt PROPERTIES
    OUTPUT_NAME "sally-qt"
    AUTOMOC OFF
    AUTOUIC OFF
    AUTORCC ON
    # zlib, not zstd: the pinned Qt runtime has no zstd (the resources grew past rcc's zstd threshold)
    AUTORCC_OPTIONS "--compress-algo;zlib"
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    RUNTIME_OUTPUT_DIRECTORY "${SAL_OUTPUT_BASE}/qt/$<CONFIG>_${SAL_PLATFORM}"
  )
  set(_SALLY_QT_VS_RUNTIME_BIN
    "${SALLY_QT_VCPKG_INSTALLED_DIR}/${SALLY_QT_VCPKG_TARGET_TRIPLET}/$<IF:$<CONFIG:Debug>,debug/bin,bin>")
  set(_SALLY_QT_VS_PLUGIN_DIR
    "${SALLY_QT_VCPKG_INSTALLED_DIR}/${SALLY_QT_VCPKG_TARGET_TRIPLET}/$<IF:$<CONFIG:Debug>,debug/Qt6/plugins,Qt6/plugins>")
  set_target_properties(sally_qt PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:sally_qt>"
    VS_DEBUGGER_ENVIRONMENT
      "PATH=${_SALLY_QT_VS_RUNTIME_BIN};%PATH%\nQT_PLUGIN_PATH=${_SALLY_QT_VS_PLUGIN_DIR}"
  )

  if(SALLY_QT_DEPLOY)
  if(NOT EXISTS "${SALLY_QT_HOST_TOOLS_DIR}/bin/windeployqt.exe")
    message(FATAL_ERROR
      "SALLY_QT_HOST_TOOLS_DIR must name the Buildyard-owned Qt host-tools directory.")
  endif()
  if(NOT EXISTS "${SALLY_QT_HOST_TOOLS_DIR}/bin/windeployqt.debug.bat")
    message(FATAL_ERROR
      "The Buildyard-owned Qt debug deployment launcher is unavailable.")
  endif()
  if(NOT IS_DIRECTORY "${SALLY_QT_VCPKG_INSTALLED_DIR}/${SALLY_QT_VCPKG_TARGET_TRIPLET}")
    message(FATAL_ERROR
      "SALLY_QT_VCPKG_INSTALLED_DIR must name the Buildyard-owned manifest install root.")
  endif()
  if(NOT TARGET Qt6::QWindowsIntegrationPlugin)
    message(FATAL_ERROR "The Qt Windows platform plugin target is unavailable.")
  endif()

  add_custom_target(sally_qt_deploy
    COMMAND ${CMAKE_COMMAND} -E rm -rf "${SALLY_QT_DEPLOY_DIR}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${SALLY_QT_DEPLOY_DIR}"
    COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:sally_qt>" "${SALLY_QT_DEPLOY_DIR}/"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "$<TARGET_FILE_DIR:sally_qt>/lang" "${SALLY_QT_DEPLOY_DIR}/lang"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "$<TARGET_FILE_DIR:sally_qt>/utils" "${SALLY_QT_DEPLOY_DIR}/utils"
    COMMAND
      "$<$<CONFIG:Debug>:${SALLY_QT_HOST_TOOLS_DIR}/bin/windeployqt.debug.bat>$<$<NOT:$<CONFIG:Debug>>:${SALLY_QT_HOST_TOOLS_DIR}/bin/windeployqt.exe>"
      --dir "${SALLY_QT_DEPLOY_DIR}"
      --no-translations
      --compiler-runtime
      "$<$<CONFIG:Debug>:--debug>"
      "$<$<NOT:$<CONFIG:Debug>>:--release>"
      "${SALLY_QT_DEPLOY_DIR}/sally-qt.exe"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "$<$<CONFIG:Debug>:${SALLY_QT_DEBUG_RUNTIME_LIBS}>"
      "$<$<NOT:$<CONFIG:Debug>>:${SALLY_QT_RELEASE_RUNTIME_LIBS}>"
      "${SALLY_QT_DEPLOY_DIR}/"
    COMMAND ${CMAKE_COMMAND}
      "-DVCPKG_INSTALLED_ROOT=${SALLY_QT_VCPKG_INSTALLED_DIR}"
      "-DTARGET_TRIPLET=${SALLY_QT_VCPKG_TARGET_TRIPLET}"
      "-DCONFIGURATION=$<CONFIG>"
      "-DDESTINATION=${SALLY_QT_DEPLOY_DIR}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/deploy_qt_vcpkg_runtime.cmake"
    DEPENDS sally_qt
    COMMAND_EXPAND_LISTS
    VERBATIM
  )

  install(TARGETS sally_qt RUNTIME DESTINATION . COMPONENT sally_qt)
  endif() # SALLY_QT_DEPLOY
endif()
if(SALLY_BUILD_QT_FRONTEND)
  if(NOT SALLY_QT_CHANNEL STREQUAL "")
    target_compile_definitions(sally_qt PRIVATE "SALLY_QT_CHANNEL=\"${SALLY_QT_CHANNEL}\"")
    if(SALLY_PREVIEW_REGISTRY_VERSION STREQUAL "")
      # Isolate prerelease Qt builds from native Sally's Windows registry root (HKCU\Software\Sally\1.0)
      target_compile_definitions(sally_qt PRIVATE "SALLY_PREVIEW_REGISTRY_VERSION=\"1.0-qt-${SALLY_QT_CHANNEL}\"")
    endif()
  endif()
  # the core catalogs beside sally-qt.exe, as lang/<language>.json (src/qt/app/QtLanguage.h)
  include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/sal_language_catalog.cmake)
  sal_install_language_catalog(TARGET sally_qt MODULE sally
                               OUTPUT_DIR "$<TARGET_FILE_DIR:sally_qt>/lang" INSTALL_DIR lang)
  # the update window's texts (the updater's, English as native ships them) in utils/lang, as on POSIX
  add_custom_command(TARGET sally_qt POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:sally_qt>/utils/lang"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/src/lang/salupdate/english.json"
            "$<TARGET_FILE_DIR:sally_qt>/utils/lang/english.json"
    VERBATIM)
  # the viewer's conversion tables beside the program, as native's convert/<directory>/
  foreach(_sal_conv_dir centeuro cyrillic westeuro)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/convert/${_sal_conv_dir}")
      add_custom_command(TARGET sally_qt POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/src/convert/${_sal_conv_dir}"
                "$<TARGET_FILE_DIR:sally_qt>/convert/${_sal_conv_dir}")
      install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/src/convert/${_sal_conv_dir}/" DESTINATION "convert/${_sal_conv_dir}")
    endif()
  endforeach()
endif()

# ==============================================================================
# Language catalogs
# ==============================================================================

# Sally's language catalogs (sally/lang/sally/*.json: strings, dialogs, menus)
# beside the program as lang/<language>.json
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/sal_language_catalog.cmake)
sal_install_language_catalog(TARGET sally MODULE sally
                             OUTPUT_DIR "${SAL_OUTPUT_BASE}/$<CONFIG>_${SAL_PLATFORM}/lang" INSTALL_DIR lang)

# ==============================================================================
# Bug Reporter: salmon.exe
# ==============================================================================

add_executable(salmon WIN32
  "${SAL_SRC}/common/diagnostics/DiagnosticReport.cpp"
  "${SAL_SRC}/common/Win32DiagnosticCapture.cpp"
  "${SAL_SRC}/salmon/compress.cpp"
  "${SAL_SRC}/salmon/config.cpp"
  "${SAL_SRC}/salmon/crash_issue.cpp"
  "${SAL_SRC}/salmon/dialogs.cpp"
  "${SAL_SRC}/salmon/minidump.cpp"
  "${SAL_SRC}/common/Win32ThreadStartup.cpp"
  "${SAL_SRC}/salmon/precomp.cpp"
  "${SAL_SRC}/salmon/salmon.cpp"
  "${SAL_SRC}/salmon/salmon_unicode.cpp"
  "${SAL_SRC}/salmon/salmon.rc"
  # Common library sources
  "${SAL_SRC}/common/winlib.cpp"
  "${SAL_SRC}/common/lstrfix.cpp"
  "${SAL_SRC}/common/trace.cpp"
  "${SAL_SRC}/common/messages.cpp"
  "${SAL_SRC}/common/Win32Environment.cpp" # messages.cpp reads SALLY_NONINTERACTIVE through gEnvironment
  "${SAL_SRC}/common/Win32ModuleLoader.cpp" # messages.cpp loads strings through gModuleLoader
  "${SAL_SRC}/common/Win32LanguageUi.cpp" # winlib.cpp creates dialogs through it
  # its own language catalogs: the Bug Reporter runs when Sally cannot
  "${SAL_SRC}/common/lang/LanguageCatalog.cpp"
  "${SAL_SRC}/common/lang/LanguageResources.cpp"
  "${SAL_SRC}/common/lang/LanguageServices.cpp"
  "${SAL_SRC}/common/handles.cpp"
  "${SAL_SRC}/common/array.cpp"
  "${SAL_SRC}/common/zip/ZipWriter.cpp"
  ${SAL_ZLIB_SOURCES}
)
sal_set_rc_platform_defines("${SAL_SRC}/salmon/salmon.rc")

target_include_directories(salmon PRIVATE
  "${SAL_SRC}/salmon"
  ${SAL_COMMON_INCLUDES}
)

# Salmon debug defines (matches salmon_debug.props - no __DEBUG_WINLIB, adds TRACE_IGNORE_AUTOCLEAR)
set(SALMON_DEBUG_DEFINES
  _DEBUG
  TRACE_ENABLE
  TRACE_IGNORE_AUTOCLEAR
  HANDLES_ENABLE
  MESSAGES_DEBUG
  MULTITHREADED_TRACE_ENABLE
  MULTITHREADED_MESSAGES_ENABLE
  MULTITHREADED_HANDLES_ENABLE
  _CRTDBG_MAP_ALLOC
  _ALLOW_RTCc_IN_STL
)

target_compile_definitions(salmon PRIVATE
  ${SAL_COMMON_DEFINES}
  $<$<CONFIG:Debug>:${SALMON_DEBUG_DEFINES}>
  $<${SAL_IS_RELEASE}:${SAL_RELEASE_DEFINES}>
)

target_link_libraries(salmon PRIVATE
  comctl32 shlwapi version
  yyjson # the language catalogs
)

if(MSVC)
  target_link_options(salmon PRIVATE /SUBSYSTEM:WINDOWS /MANIFEST:NO)
elseif(MINGW)
  target_link_options(salmon PRIVATE -Wl,--subsystem,windows)
endif()

set_target_properties(salmon PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${SAL_OUTPUT_BASE}/$<CONFIG>_${SAL_PLATFORM}/utils"
)

if(TARGET sally_qt)
  # Refresh even if only Salmon changed and the Qt host did not need relinking.
  add_custom_target(sally_qt_reporter
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:sally_qt>/utils"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:salmon>" "$<TARGET_FILE_DIR:sally_qt>/utils"
    DEPENDS salmon VERBATIM)
  if(MSVC)
    add_custom_command(TARGET sally_qt_reporter POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_PDB_FILE:salmon>" "$<TARGET_FILE_DIR:sally_qt>/utils"
      VERBATIM)
  endif()
  add_dependencies(sally_qt sally_qt_reporter)
endif()

# ==============================================================================
# Helper Utilities: salspawn.exe (minimal, no CRT)
# ==============================================================================

# salspawn - Process spawning helper (console)
add_executable(salspawn
  "${SAL_SRC}/common/lstrfix.cpp"
  "${SAL_SRC}/common/rtc_stubs.cpp"
  "${SAL_SRC}/salspawn/salspawn.cpp"
  "${SAL_SRC}/salspawn/salspawn.rc"
)
sal_set_rc_platform_defines("${SAL_SRC}/salspawn/salspawn.rc")

target_include_directories(salspawn PRIVATE
  "${SAL_SRC}/salspawn"
  "${SAL_SRC}/common"
)

target_compile_definitions(salspawn PRIVATE
  WIN32 _CONSOLE
  WINVER=0x0601 _WIN32_WINNT=0x0601 _WIN32_IE=0x0800
  LSTRFIX_WITHOUT_RTL NDEBUG
)

if(MSVC)
  # Disable /GL (whole program optimization) - conflicts with no CRT
  set_property(TARGET salspawn PROPERTY SAL_NO_LTCG TRUE)
  set_property(TARGET salspawn PROPERTY MSVC_RUNTIME_LIBRARY MultiThreaded)
  target_compile_options(salspawn PRIVATE /MP /W3 /GS-)
  target_link_options(salspawn PRIVATE
    /SUBSYSTEM:CONSOLE
    /MANIFEST:NO
    /NODEFAULTLIB
    /ENTRY:mainCRTStartup
  )
  target_link_libraries(salspawn PRIVATE kernel32 user32 shell32)
endif()

set_target_properties(salspawn PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${SAL_OUTPUT_BASE}/$<CONFIG>_${SAL_PLATFORM}/utils"
)

# ==============================================================================
# Updater: salupdate.exe (finds, downloads and installs releases; Sally's only program that
# goes online for updates)
# ==============================================================================

add_executable(salupdate WIN32
  "${SALLY_PUBLIC_RESOURCE}"
  "${SAL_SRC}/salupdate/salupdate.cpp"
  "${SAL_SRC}/salupdate/install.cpp"
  "${SAL_SRC}/salupdate/progress_window.cpp"
  "${SAL_SRC}/salupdate/update_window.cpp"
  "${SAL_SRC}/salupdate/salupdate.rc"
  "${SAL_SRC}/common/Win32HttpsClient.cpp"
  "${SAL_SRC}/common/Win32OptionalHttpsClient.cpp"
  "${SAL_SRC}/common/Win32DisplayContent.cpp"
  "${SAL_SRC}/common/Win32Environment.cpp"
  "${SAL_SRC}/common/Win32ModuleLoader.cpp"
  "${SAL_SRC}/common/Win32Registry.cpp"
  "${SAL_SRC}/common/update/GitHubRelease.cpp"
  "${SAL_SRC}/common/update/ReleaseDownload.cpp"
  "${SAL_SRC}/common/update/ReleaseChecksums.cpp"
  "${SAL_SRC}/common/update/UpdateFiles.cpp"
  "${SAL_SRC}/common/update/UpdateInstall.cpp"
  "${SAL_SRC}/common/update/UpdatePackage.cpp"
  "${SAL_SRC}/common/update/UpdateProcesses.cpp"
  "${SAL_SRC}/common/update/UpdaterCommand.cpp"
  "${SAL_SRC}/common/Win32UpdateFileOps.cpp"
  "${SAL_SRC}/common/Win32UpdatePlatform.cpp"
  "${SAL_SRC}/common/zip/ZipReader.cpp"
  # Compiled in rather than linked from the yyjson library: the updater links the C runtime
  # statically (below).
  "${SAL_SRC}/common/dep/yyjson/yyjson.c"
  ${SAL_ZLIB_SOURCES}
)
sal_set_rc_platform_defines("${SAL_SRC}/salupdate/salupdate.rc")

target_include_directories(salupdate PRIVATE
  "${SAL_SRC}/salupdate"
  "${SAL_SRC}/common/dep"
  ${SAL_COMMON_INCLUDES}
)

target_compile_definitions(salupdate PRIVATE
  WIN32 _WINDOWS UNICODE _UNICODE NOMINMAX
  $<$<CONFIG:Debug>:_DEBUG>
  $<${SAL_IS_RELEASE}:NDEBUG>
)

target_link_libraries(salupdate PRIVATE
  comctl32
  sally_supporter_mt
  shell32 ole32 oleacc bcrypt version wininet winhttp shlwapi
)

if(MSVC)
  target_link_options(salupdate PRIVATE /SUBSYSTEM:WINDOWS /MANIFEST:NO)
  target_compile_options(salupdate PRIVATE /utf-8)
elseif(MINGW)
  target_link_options(salupdate PRIVATE -Wl,--subsystem,windows -municode)
endif()

# The C runtime is linked in: the updater runs from outside the Sally folder and replaces
# the runtime DLLs there.
set_target_properties(salupdate PROPERTIES
  MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
  RUNTIME_OUTPUT_DIRECTORY "${SAL_OUTPUT_BASE}/$<CONFIG>_${SAL_PLATFORM}/utils"
)

# salopen.exe was retired. It opened an association from a separate short-lived process,
# reached only through Configuration.UseSalOpen ("Open files through salopen.exe"), which
# defaulted to off. The Unicode work deleted SalOpenExecute() and every reader of that
# setting, leaving the executable shipped with no caller. The protection it was there for -
# never handing a shell extension a window Sally cares about - now lives in
# ExecuteAssociationW(), which invokes the default verb with a throwaway CShellExecuteWnd.

# ==============================================================================
# Trace Server: tserver.exe
# ==============================================================================

add_executable(tserver WIN32
  # tserver sources
  "${SAL_SRC}/tserver/config.cpp"
  "${SAL_SRC}/tserver/dialogs.cpp"
  "${SAL_SRC}/tserver/ms_init.cpp"
  "${SAL_SRC}/tserver/openedit.cpp"
  "${SAL_SRC}/tserver/precomp.cpp"
  "${SAL_SRC}/tserver/registry.cpp"
  "${SAL_SRC}/tserver/tablist.cpp"
  "${SAL_SRC}/tserver/trace_export.cpp"
  "${SAL_SRC}/tserver/tserver.cpp"
  "${SAL_SRC}/tserver/window.cpp"
  "${SAL_SRC}/tserver/tserver.rc"
  # Common library sources
  "${SAL_SRC}/common/allochan.cpp"
  "${SAL_SRC}/common/array.cpp"
  "${SAL_SRC}/common/dib.cpp"
  "${SAL_SRC}/common/handles.cpp"
  "${SAL_SRC}/common/heap.cpp"
  "${SAL_SRC}/common/lstrfix.cpp"
  "${SAL_SRC}/common/messages.cpp"
  "${SAL_SRC}/common/Win32Environment.cpp" # messages.cpp reads SALLY_NONINTERACTIVE through gEnvironment
  "${SAL_SRC}/common/Win32Process.cpp" # allochan.cpp / multimon.cpp use gProcess
  "${SAL_SRC}/common/Win32ModuleLoader.cpp" # heap.cpp uses gModuleLoader
  "${SAL_SRC}/common/Win32LanguageUi.cpp" # winlib.cpp creates dialogs through it
  "${SAL_SRC}/common/multimon.cpp"
  "${SAL_SRC}/common/sheets.cpp"
  "${SAL_SRC}/common/strutils.cpp"
  "${SAL_SRC}/common/trace.cpp"
  "${SAL_SRC}/common/winlib.cpp"
)

target_include_directories(tserver PRIVATE
  "${SAL_SRC}/tserver"
  "${SAL_SRC}/common"
  "${SAL_SRC}/common/dep"
  "${SAL_SRC}"
)

# tserver debug defines (matches tserver.vcxproj - includes TRACE_TO_FILE, no __DEBUG_WINLIB)
set(TSERVER_DEBUG_DEFINES
  _DEBUG
  SAFE_ALLOC
  __TRACESERVER
  TRACE_ENABLE
  TRACE_TO_FILE
  HANDLES_ENABLE
  MULTITHREADED_TRACE_ENABLE
  MULTITHREADED_MESSAGES_ENABLE
  MULTITHREADED_HANDLES_ENABLE
  MULTITHREADED_HEAP_ENABLE
  MESSAGES_DEBUG
  _CRTDBG_MAP_ALLOC
  _ALLOW_RTCc_IN_STL
)

target_compile_definitions(tserver PRIVATE
  UNICODE _UNICODE
  WIN32 _WINDOWS
  WINVER=0x0601 _WIN32_WINNT=0x0601 _WIN32_IE=0x0800
  __TRACESERVER  # Always needed (C__MessageType, IsErrorMsg, etc.)
  $<$<CONFIG:Debug>:${TSERVER_DEBUG_DEFINES}>
  $<${SAL_IS_RELEASE}:NDEBUG;SAFE_ALLOC;ARRAY_NODEBUG;MULTITHREADED_HEAP_ENABLE>
)

target_link_libraries(tserver PRIVATE comctl32)

if(MSVC)
  target_precompile_headers(tserver PRIVATE "${SAL_SRC}/tserver/precomp.h")
  target_link_options(tserver PRIVATE /SUBSYSTEM:WINDOWS /MANIFEST:NO)
  # openedit.cpp uses #import which is incompatible with /MP (multi-process compilation)
  set_source_files_properties("${SAL_SRC}/tserver/openedit.cpp" PROPERTIES
    SKIP_PRECOMPILE_HEADERS ON
    COMPILE_FLAGS "/MP1"
  )
elseif(MINGW)
  target_link_options(tserver PRIVATE -Wl,--subsystem,windows)
endif()

sal_set_rc_platform_defines("${SAL_SRC}/tserver/tserver.rc")

set_target_properties(tserver PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${SAL_OUTPUT_BASE}/$<CONFIG>_${SAL_PLATFORM}/utils"
)

# ==============================================================================
# Shell Extension: salext.dll (COM shell extension for Explorer integration)
# ==============================================================================
# Builds for the current platform (x64 or x86). For full Explorer integration,
# both architectures are needed — build x86 variant via a separate CMake preset.

add_library(salext MODULE
  "${SAL_SRC}/common/lstrfix.c"
  "${SAL_SRC}/common/rtc_stubs.cpp"
  "${SAL_SRC}/shellext/copyhook.c"
  "${SAL_SRC}/shellext/ctxmenu.c"
  "${SAL_SRC}/shellext/shellext.c"
  "${SAL_SRC}/shellext/shexinit.c"
  "${SAL_SRC}/shexreg.c"
  "${SAL_SRC}/shexreg_ipc_names.c"
  "${SAL_SRC}/shexreg_ipc_protocol.c"
  "${SAL_SRC}/shellext/shellext.rc"
)

target_include_directories(salext PRIVATE
  "${SAL_SRC}/shellext"
  "${SAL_SRC}/common"
  "${SAL_SRC}"
)

target_compile_definitions(salext PRIVATE
  WIN32 _WINDOWS _USRDLL INC_OLE2
  WINVER=0x0601 _WIN32_WINNT=0x0601 _WIN32_IE=0x0800
  LSTRFIX_WITHOUT_RTL
  $<$<CONFIG:Debug>:_DEBUG>
  $<${SAL_IS_RELEASE}:NDEBUG>
)

sal_set_rc_platform_defines("${SAL_SRC}/shellext/shellext.rc")

if(MSVC)
  # No CRT — standalone COM DLL (like salspawn)
  set_property(TARGET salext PROPERTY SAL_NO_LTCG TRUE)
  target_compile_options(salext PRIVATE /GS- /GR-)
  set_target_properties(salext PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
  )
  target_link_options(salext PRIVATE
    /SUBSYSTEM:WINDOWS
    /MANIFEST:NO
    /NODEFAULTLIB
    /NOIMPLIB
    "/DEF:${SAL_SRC}/shellext/shellext.def"
    $<${SAL_IS_RELEASE}:/LTCG:OFF>
  )
  # x86 uses StdCall calling convention
  if(SAL_PLATFORM STREQUAL "x86")
    target_compile_options(salext PRIVATE /Gz)
  endif()
  target_link_libraries(salext PRIVATE kernel32 user32 advapi32 ole32 shell32 uuid)
endif()

# Output name matches VS convention: salextx64.dll or salextx86.dll
set_target_properties(salext PROPERTIES
  OUTPUT_NAME "salext${SAL_PLATFORM}"
  SUFFIX ".dll"
  RUNTIME_OUTPUT_DIRECTORY "${SAL_OUTPUT_BASE}/$<CONFIG>_${SAL_PLATFORM}/utils"
  LIBRARY_OUTPUT_DIRECTORY "${SAL_OUTPUT_BASE}/$<CONFIG>_${SAL_PLATFORM}/utils"
  ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib/$<CONFIG>"
)

# ==============================================================================
# Plugins
# ==============================================================================

add_subdirectory(src/plugins)

# ==============================================================================
# Optional Developer Tools
# ==============================================================================

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/sal_dev_tools.cmake)

# ==============================================================================
# Installation Rules
# ==============================================================================

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/sal_install.cmake)
include(GNUInstallDirs)

# Main executable
sal_install_main(sally)

# Utils go in utils/
install(TARGETS salmon salspawn tserver salupdate RUNTIME DESTINATION utils)
install(CODE [[
  file(REMOVE
    "${CMAKE_INSTALL_PREFIX}/utils/translator.exe"
    "${CMAKE_INSTALL_PREFIX}/utils/translator.pdb"
    "${CMAKE_INSTALL_PREFIX}/utils/translator.ilk"
  )
]])

# Shell extension goes in utils/ (Salamander looks for utils\salextx64.dll)
install(TARGETS salext
  LIBRARY DESTINATION utils
  RUNTIME DESTINATION utils
)

# MSVC runtime
sal_install_runtime()

# Plugins
sal_install_plugins()

# Resource files
sal_install_resources()

# Plugin version file for incremental plugin updates
sal_generate_plugins_ver()

# The normal Windows Qt target carries the same bundled plugins as native Sally.
if(SALLY_BUILD_QT_FRONTEND)
  sal_get_all_plugins(_qt_plugins)
  get_property(_qt_plugin_helpers GLOBAL PROPERTY SAL_EXTRA_POPULATE_DEPS)
  add_custom_target(sally_qt_plugins
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      "${SAL_OUTPUT_BASE}/$<CONFIG>_${SAL_PLATFORM}/plugins"
      "$<TARGET_FILE_DIR:sally_qt>/plugins"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${CMAKE_BINARY_DIR}/plugins.ver" "$<TARGET_FILE_DIR:sally_qt>/plugins/plugins.ver"
    DEPENDS ${_qt_plugins} ${_qt_plugin_helpers}
    VERBATIM)
  sal_check_bundled_plugins(sally_qt_plugins "$<TARGET_FILE_DIR:sally_qt>/plugins" windows --arch ${SAL_PLATFORM})
  add_dependencies(sally_qt sally_qt_plugins)
endif()

# The files earlier releases installed and this one retired
sal_install_obsolete_manifest()

# ==============================================================================
# Populate Target (install to build output)
# ==============================================================================

sal_create_populate_target()

# Ensure populate depends on main targets
add_dependencies(populate sally salmon salspawn tserver salupdate salext)

if(SALLY_BUILD_QT_FRONTEND AND SALLY_QT_DEPLOY)
  add_dependencies(populate sally_qt)

  add_custom_target(sally_qt_stage
    COMMAND ${CMAKE_COMMAND} -E rm -rf "${SALLY_QT_STAGE_DIR}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${SALLY_QT_STAGE_DIR}"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      "${SAL_OUTPUT_BASE}/$<CONFIG>_${SAL_PLATFORM}" "${SALLY_QT_STAGE_DIR}"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
      "${SALLY_QT_DEPLOY_DIR}" "${SALLY_QT_STAGE_DIR}"
    DEPENDS populate sally_qt_deploy
    VERBATIM
  )
endif()

message(STATUS "")
message(STATUS "=== Sally CMake Build ===")
message(STATUS "Output: ${SAL_OUTPUT_BASE}/<Config>_${SAL_PLATFORM}")
message(STATUS "SAL_UNDER_CI: ${SAL_UNDER_CI}")
message(STATUS "SAL_BUILD_DEMOPLUG: ${SAL_BUILD_DEMOPLUG}")
message(STATUS "")

# Deterministic source-authored release content, identical for every platform.
file(GLOB_RECURSE _release_inputs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/doc/releases/*")
set(_release_metadata "${CMAKE_CURRENT_BINARY_DIR}/release-metadata.json")
set(_metadata_strict)
if(SAL_UNDER_CI)
  set(_metadata_strict --publication-check)
endif()
add_custom_target(sally_release_metadata ALL
  COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/cmake/scripts/generate-release-metadata.py"
    --sally-root "${CMAKE_CURRENT_SOURCE_DIR}" --output "${_release_metadata}" ${_metadata_strict}
  BYPRODUCTS "${_release_metadata}"
  DEPENDS ${_release_inputs} "${CMAKE_CURRENT_SOURCE_DIR}/src/plugins/shared/spl_vers.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/common/BuiltinLanguages.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/scripts/generate-release-metadata.py" VERBATIM)
add_dependencies(populate sally_release_metadata)
install(FILES "${_release_metadata}" DESTINATION doc)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/doc/third_party.txt" DESTINATION doc)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/doc/license/" DESTINATION doc/license)
