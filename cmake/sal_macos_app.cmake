# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Sally.app (macOS): the sally-qt build made a self-contained application bundle (the target
# sally_qt_app, cmake/sal_qt_frontend_posix.cmake). Run as a script (cmake -P) with
#   SAL_PROGRAM_DIR  the built program's folder (sally-qt, lang/, fonts/)
#   SAL_APP          the bundle to make (replaced whole)
#   SAL_QT_PLUGINS   the Qt build's plugins folder
#   SAL_QT_LIBS      the Qt build's library folder (macdeployqt's -libpath)
#   SAL_MACDEPLOYQT  macdeployqt
#   SAL_ICON         the bundle's Sally icon (.ico): Gecko 01
#   SAL_VERSION      the version shown in Finder
#
# The program alone in Contents/MacOS (code signing allows nothing else there); lang/ and fonts/ in
# Contents/Resources, where QtPlatformDataDirectory finds them; Qt's cocoa platform, its style and
# image formats in Contents/PlugIns; macdeployqt copies every library they and the program load into
# Contents/Frameworks and points them there; the bundle is then signed ad hoc, as Apple silicon runs
# nothing unsigned.

foreach(var SAL_PROGRAM_DIR SAL_APP SAL_QT_PLUGINS SAL_QT_LIBS SAL_MACDEPLOYQT SAL_ICON SAL_VERSION)
  if(NOT DEFINED ${var})
    message(FATAL_ERROR "sal_macos_app.cmake: ${var} is not set")
  endif()
endforeach()

file(REMOVE_RECURSE "${SAL_APP}")
file(MAKE_DIRECTORY "${SAL_APP}/Contents/MacOS" "${SAL_APP}/Contents/Resources")
file(COPY "${SAL_PROGRAM_DIR}/sally-qt" DESTINATION "${SAL_APP}/Contents/MacOS")
file(COPY "${SAL_PROGRAM_DIR}/lang" "${SAL_PROGRAM_DIR}/fonts" DESTINATION "${SAL_APP}/Contents/Resources")
foreach(_extra_dir plugins utils convert doc)
  if(EXISTS "${SAL_PROGRAM_DIR}/${_extra_dir}")
    file(COPY "${SAL_PROGRAM_DIR}/${_extra_dir}" DESTINATION "${SAL_APP}/Contents/Resources")
  endif()
endforeach()

# the plugins a desktop session loads: the static permission plugins (.a) and the minimal platform stay out
set(_plugins "")
foreach(kind platforms styles imageformats iconengines)
  file(GLOB _found "${SAL_QT_PLUGINS}/${kind}/*.dylib")
  list(FILTER _found EXCLUDE REGEX "/libqminimal\\.dylib$")
  if(_found)
    file(COPY ${_found} DESTINATION "${SAL_APP}/Contents/PlugIns/${kind}")
    foreach(plugin IN LISTS _found)
      get_filename_component(name "${plugin}" NAME)
      list(APPEND _plugins "-executable=${SAL_APP}/Contents/PlugIns/${kind}/${name}")
    endforeach()
  endif()
endforeach()

# Sally plugins are Mach-O modules outside Qt's conventional PlugIns directory.
# Include their dependencies in deployment and sign them before the outer bundle.
file(GLOB_RECURSE _sally_plugins "${SAL_APP}/Contents/Resources/plugins/*.so"
                                "${SAL_APP}/Contents/Resources/plugins/*.dylib")
foreach(_plugin IN LISTS _sally_plugins)
  list(APPEND _plugins "-executable=${_plugin}")
endforeach()

# the Dock's and the app switcher's icon (Info.plist's CFBundleIconFile): a bundle without it shows the generic one, so a
# missing or unconvertible icon stops the build
if(NOT EXISTS "${SAL_ICON}")
  message(FATAL_ERROR "Sally.app: the icon ${SAL_ICON} does not exist")
endif()
execute_process(COMMAND sips -s format icns "${SAL_ICON}" --out "${SAL_APP}/Contents/Resources/sally.icns"
                OUTPUT_QUIET ERROR_QUIET RESULT_VARIABLE _icon)
if(NOT _icon EQUAL 0 OR NOT EXISTS "${SAL_APP}/Contents/Resources/sally.icns")
  message(FATAL_ERROR "Sally.app: no icon (sips ${_icon} on ${SAL_ICON})")
endif()

set(_info_version "Sally ${SAL_VERSION}")
if(DEFINED SAL_CHANNEL AND NOT SAL_CHANNEL STREQUAL "")
  if(SAL_CHANNEL STREQUAL "qt")
    set(_info_version "Sally ${SAL_VERSION}-qt")
  else()
    set(_info_version "Sally ${SAL_VERSION}-qt-${SAL_CHANNEL}")
  endif()
endif()

file(WRITE "${SAL_APP}/Contents/Info.plist" "<?xml version=\"1.0\" encoding=\"UTF-8\"?>
<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">
<plist version=\"1.0\">
<dict>
  <key>CFBundleName</key><string>Sally</string>
  <key>CFBundleDisplayName</key><string>Sally</string>
  <key>CFBundleIdentifier</key><string>app.get-sally.sally-qt</string>
  <key>CFBundleExecutable</key><string>sally-qt</string>
  <key>CFBundleIconFile</key><string>sally</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>${SAL_VERSION}</string>
  <key>CFBundleVersion</key><string>${SAL_VERSION}</string>
  <key>CFBundleGetInfoString</key><string>${_info_version}</string>
  <key>LSMinimumSystemVersion</key><string>14.0</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>NSPrincipalClass</key><string>NSApplication</string>
</dict>
</plist>
")

set(_libpaths "-libpath=${SAL_QT_LIBS}")
if(DEFINED SAL_EXTRA_LIB_DIRS AND NOT SAL_EXTRA_LIB_DIRS STREQUAL "")
  foreach(_dir IN LISTS SAL_EXTRA_LIB_DIRS)
    if(IS_DIRECTORY "${_dir}" AND NOT _dir STREQUAL "${SAL_QT_LIBS}")
      list(APPEND _libpaths "-libpath=${_dir}")
    endif()
  endforeach()
endif()

execute_process(COMMAND "${SAL_MACDEPLOYQT}" "${SAL_APP}" ${_libpaths} ${_plugins}
                RESULT_VARIABLE _deployed OUTPUT_VARIABLE _out ERROR_VARIABLE _out)
if(NOT _deployed EQUAL 0)
  message(FATAL_ERROR "Sally.app: macdeployqt failed (${_deployed}):\n${_out}")
endif()

foreach(_plugin IN LISTS _sally_plugins)
  execute_process(COMMAND codesign --force --sign - "${_plugin}" RESULT_VARIABLE _signed ERROR_VARIABLE _out)
  if(NOT _signed EQUAL 0)
    message(FATAL_ERROR "Sally.app: signing ${_plugin} failed: ${_out}")
  endif()
endforeach()
set(SAL_PACKAGE_PLUGINS "${SAL_APP}/Contents/Resources/plugins")
set(SAL_PACKAGE_PLATFORM macos)
include("${CMAKE_CURRENT_LIST_DIR}/scripts/check-package-plugins.cmake")
execute_process(COMMAND codesign --force --deep --sign - "${SAL_APP}" RESULT_VARIABLE _signed ERROR_VARIABLE _out)
if(NOT _signed EQUAL 0)
  message(FATAL_ERROR "Sally.app: codesign failed (${_signed}):\n${_out}")
endif()
execute_process(COMMAND codesign --verify --deep --strict "${SAL_APP}" RESULT_VARIABLE _verified ERROR_VARIABLE _out)
if(NOT _verified EQUAL 0)
  message(FATAL_ERROR "Sally.app: the signature does not verify:\n${_out}")
endif()
message(STATUS "Sally.app: ${SAL_APP}")
