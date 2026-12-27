# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The Qt frontend on non-Windows hosts, with the Linux platform bootstrap in place of
# the Windows one. Native Sally targets, plugins
# and tools are Windows-only and are not configured here. Qt comes from the
# pinned vcpkg manifest through
# the toolchain the caller passes; nothing is restored inside the source tree.

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(SALLY_RETAIN_DEBUG_SYMBOLS "Keep matching crash-debug symbols in Release builds" ON)
if(SALLY_RETAIN_DEBUG_SYMBOLS)
  add_compile_options("$<$<CONFIG:Release>:-g>" "$<$<CONFIG:Release>:-fno-omit-frame-pointer>")
endif()
set(SAL_SRC "${CMAKE_CURRENT_SOURCE_DIR}/src")

find_package(Qt6 6.9.1 EXACT CONFIG REQUIRED COMPONENTS Core Gui Widgets Svg PrintSupport)
if(APPLE)
  enable_language(OBJCXX) # the desktop a plugin's windows ask (qt/platform/plugins/QtPluginDesktopMac.mm)
  set(CMAKE_OBJCXX_STANDARD 17)
  set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
else()
  find_package(Qt6 6.9.1 EXACT CONFIG REQUIRED COMPONENTS DBus) # the desktop portals
endif()
# QtGdiText's Linux port of the oracle's GDI text: fontconfig resolves the face, FreeType
# draws it, HarfBuzz (Qt's own shaper) shapes a linked font's run.
# Find harfbuzz before FindFreetype: harfbuzz's CMake config imports freetype's CONFIG target
# set, which fails if module-mode FindFreetype already defined Freetype::Freetype alone.
find_package(harfbuzz CONFIG QUIET)
if(NOT TARGET harfbuzz::harfbuzz)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(HARFBUZZ REQUIRED IMPORTED_TARGET harfbuzz)
  add_library(harfbuzz::harfbuzz ALIAS PkgConfig::HARFBUZZ)
endif()
if(NOT TARGET Freetype::Freetype)
  find_package(Freetype REQUIRED)
endif()
find_package(Fontconfig REQUIRED)
# pnglite's inflate (the toolbar strip): the zlib Qt's dependencies already bring
find_package(ZLIB REQUIRED)
# the code pages past UTF-8 (common/SalCodePage.h, Find's content search): glibc's own, libiconv on macOS
find_package(Iconv REQUIRED)
# pnglite is private to this executable. Its png_free_data has a different ABI from
# libpng's; exporting it interposes libpng's cleanup when FreeType loads colour glyphs.
set_source_files_properties("${SAL_SRC}/common/dep/pnglite/pnglite.c"
  PROPERTIES COMPILE_OPTIONS "-fvisibility=hidden")
include("${CMAKE_CURRENT_LIST_DIR}/sal_language_catalog.cmake")

# the supporter certificate's verification (common/supporter/Supporter.cpp over the vendored libsodium, its
# reference code: no intrinsics are configured) and the built-in public keys: the About box, the supporter key
# an interpreter of its own: find_package(Python3) here would replace the Python the automation variant finds with its
# headers (the embedded-Python variant)
find_program(SAL_PUBLIC_KEYS_PYTHON NAMES python3 python REQUIRED)
set(_sal_sodium "${SAL_SRC}/common/dep/libsodium")
set(_sodium "${_sal_sodium}") # sal_sodium_sources.cmake's root
include("${CMAKE_CURRENT_LIST_DIR}/sal_sodium_sources.cmake")
set(VERSION "1.0.22")
set(SODIUM_LIBRARY_VERSION_MAJOR 26)
set(SODIUM_LIBRARY_VERSION_MINOR 4)
set(SODIUM_LIBRARY_MINIMAL_DEF "")
configure_file("${_sal_sodium}/src/libsodium/include/sodium/version.h.in"
               "${CMAKE_CURRENT_BINARY_DIR}/sodium-include/sodium/version.h" @ONLY)
add_library(sally_sodium_posix STATIC ${SALLY_SODIUM_FILES})
target_include_directories(sally_sodium_posix PUBLIC
  "${CMAKE_CURRENT_BINARY_DIR}/sodium-include" "${CMAKE_CURRENT_BINARY_DIR}/sodium-include/sodium"
  "${_sal_sodium}/src/libsodium/include" "${_sal_sodium}/src/libsodium/include/sodium")
target_compile_definitions(sally_sodium_posix PUBLIC SODIUM_STATIC)
target_compile_definitions(sally_sodium_posix PRIVATE NATIVE_LITTLE_ENDIAN HAVE_SYS_RANDOM_H HAVE_GETRANDOM)
set_target_properties(sally_sodium_posix PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
target_compile_options(sally_sodium_posix PRIVATE -w)
set(SALLY_PUBLIC_KEY_MANIFEST "${SAL_SRC}/common/supporter/public-keys.json" CACHE FILEPATH "Public verification key manifest")
set(_sal_public_keys "${CMAKE_CURRENT_BINARY_DIR}/supporter-generated/PublicKeys.cpp")
add_custom_command(OUTPUT "${_sal_public_keys}"
  COMMAND "${SAL_PUBLIC_KEYS_PYTHON}" -B "${SAL_SRC}/../cmake/scripts/generate-public-keys.py"
    --manifest "${SALLY_PUBLIC_KEY_MANIFEST}" --output "${_sal_public_keys}"
  DEPENDS "${SALLY_PUBLIC_KEY_MANIFEST}" "${SAL_SRC}/../cmake/scripts/generate-public-keys.py"
  VERBATIM)
# the release notes' Markdown (the vendored cmark-gfm, its generated headers in build/src): the update window
set(_sal_cmark "${SAL_SRC}/plugins/webviewer/cmark-gfm")
file(GLOB _sal_cmark_sources CONFIGURE_DEPENDS "${_sal_cmark}/src/*.c")
list(FILTER _sal_cmark_sources EXCLUDE REGEX "/main\\.c$")
add_library(sally_cmark_posix STATIC ${_sal_cmark_sources})
target_include_directories(sally_cmark_posix PUBLIC "${_sal_cmark}/src" "${_sal_cmark}/build/src")
target_compile_definitions(sally_cmark_posix PUBLIC CMARK_GFM_STATIC_DEFINE)
set_target_properties(sally_cmark_posix PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
target_compile_options(sally_cmark_posix PRIVATE -w)
add_library(sally_supporter_posix STATIC "${SAL_SRC}/common/supporter/Supporter.cpp"
  "${SAL_SRC}/common/Win32SupporterState.cpp" "${SAL_SRC}/common/update/DisplayContent.cpp" "${_sal_public_keys}")
target_include_directories(sally_supporter_posix PUBLIC "${SAL_SRC}/common" PRIVATE "${SAL_SRC}")
target_include_directories(sally_supporter_posix PRIVATE "${SAL_SRC}/common/dep")
target_link_libraries(sally_supporter_posix PUBLIC sally_sodium_posix sally_cmark_posix)

# the language catalogs are read with the vendored yyjson
add_library(yyjson STATIC "${SAL_SRC}/common/dep/yyjson/yyjson.c")
target_include_directories(yyjson PUBLIC "${SAL_SRC}/common/dep")

# Standalone portable shared core (also linked by native sally.exe and Windows sally-qt.exe)
include("${CMAKE_CURRENT_LIST_DIR}/targets/sally_core_sources.cmake")

add_executable(sally_qt
  "${SAL_SRC}/qt/app/main.cpp"
  "${SAL_SRC}/qt/app/QtStartupContext.h"
  "${SAL_SRC}/qt/app/QtLifecycleTrace.cpp"
  "${SAL_SRC}/qt/app/QtLifecycleTrace.h"
  "${SAL_SRC}/qt/app/QtApplicationLifecycle.cpp"
  "${SAL_SRC}/qt/app/QtInstanceHandoverPosix.cpp" # one instance: a Unix-domain socket, the shared activation encoding
  "${SAL_SRC}/qt/platform/QtSystemCaretPosix.cpp" # no system caret: the accessible text caret instead
  "${SAL_SRC}/common/ActivationIpcProtocol.cpp" # its standalone form (no precomp.h): SALLY_ACTIVATION_IPC_STANDALONE below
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
  "${SAL_SRC}/qt/dialogs/QtTaskListDialog.cpp"
  "${SAL_SRC}/qt/mainwindow/QtMainFrameTasks.cpp"
  "${SAL_SRC}/keyboard.cpp"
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
  "${SAL_SRC}/common/zip/ZipReader.cpp"
  "${SAL_SRC}/linux/PosixUpdateFileOps.cpp"
  "${SAL_SRC}/linux/PosixUpdatePlatform.cpp"
  "${SAL_SRC}/qt/find/QtFindIgnoreDialog.h"
  "${SAL_SRC}/qt/find/QtFindLogDialog.h"
  "${SAL_SRC}/qt/find/QtFindSearch.cpp"
  "${SAL_SRC}/qt/find/QtFindSearch.h"
  "${SAL_SRC}/qt/find/QtFindWindow.h"
  "${SAL_SRC}/qt/viewer/QtViewerWindow.cpp"
  "${SAL_SRC}/qt/viewer/QtViewerWindow.h"
  "${SAL_SRC}/common/ViewerFileBuffer.h"
  "${SAL_SRC}/qt/viewer/QtViewerDialogs.cpp"
  "${SAL_SRC}/qt/viewer/QtViewerDialogs.h"
  "${SAL_SRC}/common/ViewerSelection.h"
  "${SAL_SRC}/common/ui/FindLayout.h"
  "${SAL_SRC}/common/find/FindWalk.h"
  "${SAL_SRC}/common/find/FindContent.h"
  "${SAL_SRC}/common/CommandLineParser.cpp" # Sally's own switches (-profile, -t)
  "${SAL_SRC}/common/regexp.cpp"
  "${SAL_SRC}/common/moore.cpp"
  "${SAL_SRC}/common/text/ContentSearcher.cpp"
  "${SAL_SRC}/common/text/EncodingDetector.cpp"
  "${SAL_SRC}/qt/app/QtSettings.h"
  "${SAL_SRC}/common/MainConfigValues.h"
  "${SAL_SRC}/common/CopyMoveOptionsValues.h"
  "${SAL_SRC}/qt/app/QtMainMenuPopups.cpp"
  "${SAL_SRC}/common/text/WideCollation.cpp" # the sort's name comparison (common/PaneSort.h)
  "${SAL_SRC}/common/text/PluralExpander.cpp" # the selection summary's plural texts
  "${SAL_SRC}/common/text/CaseFolding.cpp" # Find's ignore list (common/find/FindIgnore.h), as native's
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
  # the plugin host: the bundled plugins built as shared libraries (cmake/sal_plugin_posix.cmake), the SDK's
  # services served over the plugin SDK's POSIX vocabulary (src/plugins/shared/posix)
  "${SAL_SRC}/qt/platform/plugins/QtPluginHostSdk.cpp"
  "${SAL_SRC}/qt/platform/plugins/QtPluginBars.cpp"
  "${SAL_SRC}/qt/platform/plugins/QtPluginBars.h"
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
  "${SAL_SRC}/plugins/shared/posix/SalWin32Posix.cpp"
  "${SAL_SRC}/plugins/shared/posix/SalWin32PosixFiles.cpp"
  "${SAL_SRC}/plugins/shared/posix/SalWin32PosixWindows.cpp"
  "${SAL_SRC}/plugins/shared/posix/SalWin32PosixGdi.cpp"
  "${SAL_SRC}/plugins/shared/posix/SalWin32PosixDesktop.cpp"
  # a portable plugin's own dialogs on the dialog host (its window services, SalWindowServices.h)
  "${SAL_SRC}/qt/platform/plugins/QtPluginDialogsPosix.cpp"
  "${SAL_SRC}/qt/platform/plugins/QtPluginWindowsPosix.cpp"
  "${SAL_SRC}/qt/platform/plugins/QtFileDialogParts.cpp"
  "${SAL_SRC}/qt/platform/plugins/QtPluginDesktop.h"
  "${SAL_SRC}/qt/platform/plugins/QtPluginDesktopPosix.cpp"
  "${SAL_SRC}/qt/platform/plugins/QtPluginPrintPosix.cpp"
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
  "${SAL_SRC}/linux/PosixFolderTreeReader.cpp"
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
  "${SAL_SRC}/qt/platform/QtPlatformBootstrap.h"
  "${SAL_SRC}/qt/platform/linux/QtLinuxBootstrap.cpp"
  "${SAL_SRC}/qt/platform/linux/QtLinuxBootstrap.h"
  "${SAL_SRC}/qt/platform/QtGdiText.h"
  "${SAL_SRC}/qt/platform/linux/QtGdiTextLinux.cpp"
  "${SAL_SRC}/qt/platform/QtShellIcons.h"
  "${SAL_SRC}/qt/mainwindow/QtPanelIcons.cpp"
  "${SAL_SRC}/qt/mainwindow/QtPanelIconReader.cpp"
  "${SAL_SRC}/qt/mainwindow/QtBottomToolBar.cpp"
  "${SAL_SRC}/qt/mainwindow/QtCommandLine.cpp"
  "${SAL_SRC}/qt/mainwindow/QtMenuPopup.cpp"
  "${SAL_SRC}/qt/mainwindow/QtToolTip.cpp"
  "${SAL_SRC}/qt/mainwindow/QtMainToolBar.cpp"
  "${SAL_SRC}/qt/mainwindow/QtPluginToolBar.cpp"
  "${SAL_SRC}/qt/mainwindow/QtDriveBar.cpp"
  "${SAL_SRC}/qt/mainwindow/QtPluginsBar.cpp"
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
  "${SAL_SRC}/qt/mainwindow/QtBottomToolBar.h"
  "${SAL_SRC}/common/ui/BottomBarSpec.h"
  "${SAL_SRC}/common/ui/ToolBarLayout.h"
  "${SAL_SRC}/qt/mainwindow/QtPanelIcons.h"
  "${SAL_SRC}/qt/mainwindow/QtPanelIconReader.h"
  "${SAL_SRC}/qt/platform/linux/QtShellIconsLinux.cpp"
  "${SAL_SRC}/qt/platform/linux/QtNetworkLinux.cpp"
  # a share typed into Change Directory (each file builds on its own system)
  "${SAL_SRC}/qt/platform/linux/QtShareConnectionMac.cpp"
  "${SAL_SRC}/qt/platform/linux/QtShareConnectionLinux.cpp"
  "${SAL_SRC}/qt/dialogs/QtNetworkShareDialogs.h"
  "${SAL_SRC}/qt/dialogs/QtNetworkShareDialogs.cpp"
  "${SAL_SRC}/qt/platform/linux/QtNtfsServicesLinux.cpp"
  "${SAL_SRC}/qt/platform/linux/QtFileTypeNamesLinux.cpp"
  # the controls Sally does not draw itself: one painter (native's look), Wine's light style
  "${SAL_SRC}/qt/controls/QtControlPainter.cpp"
  "${SAL_SRC}/qt/controls/QtEditLine.cpp"
  "${SAL_SRC}/qt/controls/QtListPopup.cpp"
  "${SAL_SRC}/qt/controls/QtListPopup.h"
  "${SAL_SRC}/qt/controls/QtControlPainter.h"
  "${SAL_SRC}/qt/controls/QtScrollBar.cpp"
  "${SAL_SRC}/qt/controls/QtScrollBar.h"
  "${SAL_SRC}/common/ui/ScrollBarLayout.h"
  "${SAL_SRC}/qt/platform/QtThemeParts.h"
  "${SAL_SRC}/qt/platform/linux/QtThemePartsLinux.cpp"
  "${SAL_SRC}/common/ui/ThemeImage.cpp"
  "${SAL_SRC}/common/ui/ThemeImage.h"
  "${SAL_SRC}/qt/theme/light/light-theme.qrc"
  # the dialogs: the host (templates from the catalogs), their controls, the message box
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
  "${SAL_SRC}/common/ui/DialogLayout.h"
  "${SAL_SRC}/common/ui/DialogKeys.h"
  "${SAL_SRC}/common/ui/MessageBoxLayout.h"
  "${SAL_SRC}/common/ui/SelectMaskDialog.h"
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
  "${SAL_SRC}/linux/PosixVolumes.cpp"
  # the panes' rows: the model, the background reads, the shared listing and
  # description, and the POSIX file system they read through
  "${SAL_SRC}/qt/pane/QtPaneModel.cpp"
  "${SAL_SRC}/qt/pane/QtPaneModel.h"
  "${SAL_SRC}/qt/pane/QtPaneLister.cpp"
  "${SAL_SRC}/qt/pane/QtPaneLister.h"
  "${SAL_SRC}/common/DiskListing.h"
  "${SAL_SRC}/common/PaneListing.h"
  "${SAL_SRC}/common/PaneRow.h"
  "${SAL_SRC}/linux/PosixFileEnumerator.cpp" # the path suggestions' listing (QtPathSuggestions.cpp)
  "${SAL_SRC}/linux/PosixPathService.cpp"   # which it takes its roots from
  "${SAL_SRC}/linux/PosixModuleLoader.cpp"  # and the path service names modules through it
  "${SAL_SRC}/linux/PosixFileSystem.cpp"
  "${SAL_SRC}/linux/PosixShell.cpp"
  "${SAL_SRC}/linux/PosixHandle.cpp"
  "${SAL_SRC}/linux/PosixPath.cpp"
  # the folders' changes (the snooper): inotify; FSEvents on macOS (each file builds on its own system)
  "${SAL_SRC}/linux/PosixChangeNotifier.cpp"
  "${SAL_SRC}/linux/PosixChangeNotifierFSEvents.cpp"
  # Commands > Command Shell: the desktop's terminals, found and opened through the POSIX services
  "${SAL_SRC}/qt/platform/QtCommandShells.h"
  "${SAL_SRC}/qt/platform/linux/QtCommandShellsPosix.cpp"
  "${SAL_SRC}/qt/platform/linux/QtPosixSeams.cpp"
  "${SAL_SRC}/common/PaneInfoLine.h"
  "${SAL_SRC}/common/CommandShellFlow.h"
  "${SAL_SRC}/common/ShellTarget.h"
  "${SAL_SRC}/common/UserMenuConditions.cpp"
  "${SAL_SRC}/common/CommandShellSettings.h"
  "${SAL_SRC}/common/CommandShellSettings.cpp"
  "${SAL_SRC}/common/TerminalCatalog.h"
  "${SAL_SRC}/common/ui/ComboListItem.h"
  "${SAL_SRC}/linux/PosixEnvironment.cpp"
  "${SAL_SRC}/linux/PosixExecutableLocator.cpp"
  "${SAL_SRC}/linux/PosixProcess.cpp"
  "${SAL_SRC}/linux/PosixRegistry.cpp"
  "${SAL_SRC}/common/PaneRefresh.h"
)
target_include_directories(sally_qt PRIVATE
  "${SALLY_GENERATED_INCLUDE_DIR}"
  "${SAL_SRC}"
  "${SAL_SRC}/plugins/shared"
  "${SAL_SRC}/qt"
)
include("${CMAKE_CURRENT_LIST_DIR}/sal_qt_commands.cmake")
target_compile_definitions(sally_qt PRIVATE UNICODE _UNICODE SALLY_PATH_DISPLAY_STANDALONE)
if(NOT SALLY_QT_CHANNEL STREQUAL "")
  target_compile_definitions(sally_qt PRIVATE "SALLY_QT_CHANNEL=\"${SALLY_QT_CHANNEL}\"")
endif()
target_link_libraries(sally_qt PRIVATE sally_core_portable Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Svg Freetype::Freetype Fontconfig::Fontconfig harfbuzz::harfbuzz ZLIB::ZLIB Iconv::Iconv yyjson)
target_link_libraries(sally_qt PRIVATE sally_supporter_posix Qt6::PrintSupport)
if(APPLE)
  target_sources(sally_qt PRIVATE "${SAL_SRC}/qt/platform/plugins/QtPluginDesktopMac.mm")
  set_source_files_properties("${SAL_SRC}/qt/platform/plugins/QtPluginDesktopMac.mm" PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
  target_link_libraries(sally_qt PRIVATE "-framework AppKit" "-framework Carbon" "-framework ScreenCaptureKit")
else()
  qt6_wrap_cpp(_sal_portal_moc "${SAL_SRC}/qt/platform/plugins/QtDesktopPortal.h")
  set_source_files_properties(${_sal_portal_moc} PROPERTIES HEADER_FILE_ONLY ON) # QtDesktopPortal.cpp includes it
  target_sources(sally_qt PRIVATE ${_sal_portal_moc} "${SAL_SRC}/qt/platform/plugins/QtDesktopPortal.cpp"
                 "${SAL_SRC}/qt/platform/plugins/QtPluginDesktopLinux.cpp")
  get_filename_component(_sal_portal_moc_dir "${_sal_portal_moc}" DIRECTORY)
  set_property(SOURCE "${SAL_SRC}/qt/platform/plugins/QtDesktopPortal.cpp" APPEND PROPERTY INCLUDE_DIRECTORIES "${_sal_portal_moc_dir}")
  set_property(SOURCE "${SAL_SRC}/qt/platform/plugins/QtDesktopPortal.cpp" APPEND PROPERTY OBJECT_DEPENDS "${_sal_portal_moc}")
  target_link_libraries(sally_qt PRIVATE Qt6::DBus)
endif()
file(STRINGS "${SAL_SRC}/plugins/shared/spl_vers.h" _sal_version_lines
     REGEX "^#define VERSINFO_SALAMANDER_(MAJOR|MINORA|MINORB) [0-9]+")
set(_sal_version "")
foreach(part MAJOR MINORA MINORB)
  string(REGEX MATCH "VERSINFO_SALAMANDER_${part} ([0-9]+)" _ "${_sal_version_lines}")
  string(APPEND _sal_version "${CMAKE_MATCH_1}.")
endforeach()
string(REGEX REPLACE "\\.$" "" _sal_version "${_sal_version}")
if(APPLE)
  target_link_libraries(sally_qt PRIVATE "-framework CoreServices" "-framework NetFS") # FSEvents; shares
  # macOS has no /etc/fonts: fontconfig's configuration (vcpkg or Homebrew) goes beside the
  # program as fonts/, the GDI text's system configuration there (qt/platform/linux/QtGdiTextLinux.cpp)
  get_filename_component(_sal_fontconfig_prefix "${Fontconfig_INCLUDE_DIR}" DIRECTORY)
  set(_sal_fonts_dir "")
  foreach(_candidate "${_sal_fontconfig_prefix}/etc/fonts" "/opt/homebrew/etc/fonts" "/usr/local/etc/fonts")
    if(EXISTS "${_candidate}/fonts.conf")
      set(_sal_fonts_dir "${_candidate}")
      break()
    endif()
  endforeach()
  if(_sal_fonts_dir)
    add_custom_command(TARGET sally_qt POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E copy_directory "${_sal_fonts_dir}" "$<TARGET_FILE_DIR:sally_qt>/fonts")
    install(DIRECTORY "${_sal_fonts_dir}/" DESTINATION bin/fonts)
  else()
    message(WARNING "no fontconfig configuration found: the GDI text finds no fonts")
  endif()
  # Collect non-system library directories (e.g. Homebrew) so macdeployqt bundles them into Sally.app
  set(_sal_extra_lib_dirs "")
  foreach(_lib IN LISTS FREETYPE_LIBRARIES Fontconfig_LIBRARIES)
    if(EXISTS "${_lib}")
      get_filename_component(_dir "${_lib}" DIRECTORY)
      if(NOT _dir MATCHES "^/(usr|System)/")
        list(APPEND _sal_extra_lib_dirs "${_dir}")
      endif()
    endif()
  endforeach()
  if(TARGET harfbuzz::harfbuzz)
    get_target_property(_hb_loc harfbuzz::harfbuzz IMPORTED_LOCATION)
    if(NOT _hb_loc)
      get_target_property(_hb_loc harfbuzz::harfbuzz IMPORTED_LOCATION_RELEASE)
    endif()
    if(_hb_loc AND EXISTS "${_hb_loc}")
      get_filename_component(_dir "${_hb_loc}" DIRECTORY)
      if(NOT _dir MATCHES "^/(usr|System)/")
        list(APPEND _sal_extra_lib_dirs "${_dir}")
      endif()
    endif()
  endif()
  foreach(_brew_lib "/opt/homebrew/lib" "/usr/local/lib")
    if(IS_DIRECTORY "${_brew_lib}")
      list(APPEND _sal_extra_lib_dirs "${_brew_lib}")
    endif()
  endforeach()
  list(REMOVE_DUPLICATES _sal_extra_lib_dirs)
  # Sally.app: the build made a self-contained, signed application bundle (cmake/sal_macos_app.cmake),
  # beside the program as out/sally/qt/<Config>/Sally.app: cmake --build <tree> --target sally_qt_app
  find_program(SAL_MACDEPLOYQT NAMES macdeployqt macdeployqt6
               HINTS "${VCPKG_INSTALLED_DIR}/${VCPKG_HOST_TRIPLET}/tools/Qt6/bin" "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_BINS}")
  if(SAL_MACDEPLOYQT)
    add_custom_target(sally_qt_app
      COMMAND "${CMAKE_COMMAND}" "-DSAL_PROGRAM_DIR=$<TARGET_FILE_DIR:sally_qt>"
              "-DSAL_APP=$<TARGET_FILE_DIR:sally_qt>/Sally.app"
              "-DSAL_QT_PLUGINS=${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}"
              "-DSAL_QT_LIBS=${QT6_INSTALL_PREFIX}/${QT6_INSTALL_LIBS}"
              "-DSAL_EXTRA_LIB_DIRS=${_sal_extra_lib_dirs}"
              "-DSAL_MACDEPLOYQT=${SAL_MACDEPLOYQT}" "-DSAL_ICON=${SAL_SRC}/res/icons/application/gecko_01.ico"
              "-DSAL_VERSION=${_sal_version}" "-DSAL_CHANNEL=${SALLY_QT_CHANNEL}"
              -P "${CMAKE_CURRENT_LIST_DIR}/sal_macos_app.cmake"
      DEPENDS sally_qt
      COMMENT "Sally.app"
      VERBATIM)
  else()
    message(STATUS "no macdeployqt: no Sally.app target")
  endif()
else()
  # Self-contained relocatable Linux bundle beside sally-qt: cmake --build <tree> --target sally_qt_bundle
  add_custom_target(sally_qt_bundle
    COMMAND "${CMAKE_COMMAND}" "-DSAL_PROGRAM_DIR=$<TARGET_FILE_DIR:sally_qt>"
            "-DSAL_BUNDLE=$<TARGET_FILE_DIR:sally_qt>/sally-qt-bundle"
            "-DSAL_QT_PLUGINS=${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}"
            "-DSAL_QT_LIBS=${QT6_INSTALL_PREFIX}/${QT6_INSTALL_LIBS}"
            "-DSAL_VERSION=${_sal_version}" "-DSAL_CHANNEL=${SALLY_QT_CHANNEL}"
            -P "${CMAKE_CURRENT_LIST_DIR}/sal_linux_bundle.cmake"
    DEPENDS sally_qt
    COMMENT "sally-qt-bundle"
    VERBATIM)
endif()
set_source_files_properties("${SAL_SRC}/keyboard.cpp" PROPERTIES COMPILE_DEFINITIONS SALLY_KEYBOARD_STANDALONE)
set_source_files_properties("${SAL_SRC}/common/text/WideCollation.cpp" PROPERTIES COMPILE_DEFINITIONS SALLY_WIDE_COLLATION_STANDALONE)
set_source_files_properties("${SAL_SRC}/common/text/PluralExpander.cpp" PROPERTIES COMPILE_DEFINITIONS SALLY_PLURAL_EXPANDER_STANDALONE)
set_source_files_properties("${SAL_SRC}/common/ActivationIpcProtocol.cpp" PROPERTIES COMPILE_DEFINITIONS SALLY_ACTIVATION_IPC_STANDALONE)
set_source_files_properties("${SAL_SRC}/common/CommandLineParser.cpp" PROPERTIES COMPILE_DEFINITIONS SALLY_COMMAND_LINE_PARSER_STANDALONE)
set_source_files_properties("${SAL_SRC}/common/text/CaseFolding.cpp" PROPERTIES COMPILE_DEFINITIONS SALLY_CASE_FOLDING_STANDALONE)
set_source_files_properties("${SAL_SRC}/common/regexp.cpp" "${SAL_SRC}/common/moore.cpp" PROPERTIES COMPILE_DEFINITIONS SALLY_SEARCH_ENGINES_STANDALONE)
set_source_files_properties("${SAL_SRC}/common/text/ContentSearcher.cpp" PROPERTIES COMPILE_DEFINITIONS SALLY_CONTENT_SEARCHER_STANDALONE)
set_source_files_properties("${SAL_SRC}/common/text/EncodingDetector.cpp" PROPERTIES COMPILE_DEFINITIONS SALLY_ENCODING_DETECTOR_STANDALONE)
# the byte engines index their tables by a text's bytes: unsigned, as native's /J
set_source_files_properties("${SAL_SRC}/common/regexp.cpp" "${SAL_SRC}/common/moore.cpp" "${SAL_SRC}/common/find/FindContent.cpp"
                            PROPERTIES COMPILE_OPTIONS -funsigned-char)
set_target_properties(sally_qt PROPERTIES
  OUTPUT_NAME "sally-qt"
  AUTOMOC OFF
  AUTOUIC OFF
  AUTORCC ON
  # zlib, not zstd: the pinned Qt runtime has no zstd (the resources grew past rcc's zstd threshold)
  AUTORCC_OPTIONS "--compress-algo;zlib"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out/sally/qt/$<CONFIG>"
  BUILD_RPATH "$<TARGET_FILE_DIR:Qt6::Core>"
)
install(TARGETS sally_qt RUNTIME DESTINATION bin)
# the core catalogs beside the program, as lang/<language>.json (src/qt/app/QtLanguage.h)
sal_install_language_catalog(TARGET sally_qt MODULE sally
                             OUTPUT_DIR "${CMAKE_BINARY_DIR}/out/sally/qt/$<CONFIG>/lang" INSTALL_DIR bin/lang)
# the updater's texts (English, as native ships them) where native keeps the updater: utils/lang/english.json
add_custom_command(TARGET sally_qt POST_BUILD
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/out/sally/qt/$<CONFIG>/utils/lang"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/src/lang/salupdate/english.json"
          "${CMAKE_BINARY_DIR}/out/sally/qt/$<CONFIG>/utils/lang/english.json"
  VERBATIM)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/src/lang/salupdate/english.json" DESTINATION bin/utils/lang)
# the release notes What's New shows offline, as native's doc/release-metadata.json (generated from doc/releases;
# the native build runs the strict publication check)
file(GLOB_RECURSE _sal_release_inputs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/doc/releases/*")
set(_sal_release_metadata "${CMAKE_BINARY_DIR}/release-metadata.json")
add_custom_command(OUTPUT "${_sal_release_metadata}"
  COMMAND "${SAL_PUBLIC_KEYS_PYTHON}" -B "${CMAKE_CURRENT_SOURCE_DIR}/cmake/scripts/generate-release-metadata.py"
          --sally-root "${CMAKE_CURRENT_SOURCE_DIR}" --output "${_sal_release_metadata}"
  DEPENDS ${_sal_release_inputs} "${CMAKE_CURRENT_SOURCE_DIR}/src/plugins/shared/spl_vers.h"
          "${CMAKE_CURRENT_SOURCE_DIR}/src/common/BuiltinLanguages.h"
          "${CMAKE_CURRENT_SOURCE_DIR}/cmake/scripts/generate-release-metadata.py"
  VERBATIM)
add_custom_target(sally_qt_release_metadata DEPENDS "${_sal_release_metadata}")
add_dependencies(sally_qt sally_qt_release_metadata)
add_custom_command(TARGET sally_qt POST_BUILD
  COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:sally_qt>/doc"
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${_sal_release_metadata}" "$<TARGET_FILE_DIR:sally_qt>/doc/release-metadata.json"
  VERBATIM)
install(FILES "${_sal_release_metadata}" DESTINATION bin/doc)
# the third-party notices and the licences, as native's doc/ (the libraries linked into the program and its plugins ask for
# them beside the binaries)
add_custom_command(TARGET sally_qt POST_BUILD
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/doc/third_party.txt"
          "$<TARGET_FILE_DIR:sally_qt>/doc"
  COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/doc/license" "$<TARGET_FILE_DIR:sally_qt>/doc/license"
  VERBATIM)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/doc/third_party.txt" DESTINATION bin/doc)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/doc/license/" DESTINATION bin/doc/license)
# the viewer's conversion tables beside the program, as native's convert/<directory>/ (common/ViewerCodeTables.h)
foreach(_sal_conv_dir centeuro cyrillic westeuro)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/convert/${_sal_conv_dir}")
    add_custom_command(TARGET sally_qt POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/src/convert/${_sal_conv_dir}"
              "$<TARGET_FILE_DIR:sally_qt>/convert/${_sal_conv_dir}")
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/src/convert/${_sal_conv_dir}/" DESTINATION "bin/convert/${_sal_conv_dir}")
  endif()
endforeach()

# the plugin SDK's POSIX vocabulary (<windows.h>) for the host's SDK sources only
set_source_files_properties("${SAL_SRC}/qt/platform/plugins/QtPluginHostSdk.cpp"
                            "${SAL_SRC}/qt/platform/plugins/QtPluginCrypt.cpp"
                            "${SAL_SRC}/plugins/shared/posix/SalWin32Posix.cpp"
                            "${SAL_SRC}/plugins/shared/posix/SalWin32PosixFiles.cpp"
                            "${SAL_SRC}/plugins/shared/posix/SalWin32PosixWindows.cpp"
                            "${SAL_SRC}/qt/platform/plugins/QtPluginDialogsPosix.cpp"
                            "${SAL_SRC}/qt/platform/plugins/QtPluginWindowsPosix.cpp"
                            "${SAL_SRC}/plugins/shared/posix/SalWin32PosixGdi.cpp"
                            "${SAL_SRC}/plugins/shared/posix/SalWin32PosixDesktop.cpp"
                            "${SAL_SRC}/qt/platform/plugins/QtPluginDesktopPosix.cpp"
                            "${SAL_SRC}/qt/platform/plugins/QtPluginPrintPosix.cpp"
                            PROPERTIES INCLUDE_DIRECTORIES "${SAL_SRC}/plugins/shared/posix")
target_link_libraries(sally_qt PRIVATE ${CMAKE_DL_LIBS})
# the process's file handles and last error, which the plugins share (src/linux/PosixHandle.cpp, SalWin32Posix.cpp)
if(NOT APPLE)
  target_link_options(sally_qt PRIVATE "LINKER:--export-dynamic-symbol=SalPosixProcessHandleTable"
                      "LINKER:--export-dynamic-symbol=SalPosixLastErrorSlot"
                      "LINKER:--export-dynamic-symbol=SalPosixDialogErrorSlot"
                      "LINKER:--export-dynamic-symbol=SalGetWindowServices"
                      "LINKER:--export-dynamic-symbol=SalGetLanguageServices")
else()
  target_link_options(sally_qt PRIVATE "LINKER:-exported_symbol,_SalPosixProcessHandleTable" "LINKER:-exported_symbol,_SalPosixLastErrorSlot"
                      "LINKER:-exported_symbol,_SalPosixDialogErrorSlot"
                      "LINKER:-exported_symbol,_SalGetWindowServices" "LINKER:-exported_symbol,_SalGetLanguageServices")
endif()
# the bundled plugins, built with the program
include("${CMAKE_CURRENT_LIST_DIR}/sal_plugin_posix.cmake")
add_dependencies(sally_qt sally_qt_plugins)

message(STATUS "")
message(STATUS "=== Sally Qt frontend (${CMAKE_SYSTEM_NAME}) ===")
message(STATUS "Output: ${CMAKE_BINARY_DIR}/out/sally/qt/<Config>")
message(STATUS "")
