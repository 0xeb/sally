# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Sally's bundled plugins as native shared libraries on POSIX hosts (Linux, macOS), built with the
# Qt frontend that hosts them: each plugin's own CMakeLists.txt (its sal_add_plugin call) builds
# plugins/<name>/<name>.so beside sally-qt, against the plugin SDK's POSIX vocabulary
# (src/plugins/shared/posix: <windows.h> and the calls it serves) and the POSIX platform layer
# (src/linux: gFileSystem and the others), with its language catalogs and a plugins.ver.
# Only the plugins listed in SAL_POSIX_PLUGINS are built: the ones whose code is portable.

set(SAL_PLUGINS "${SAL_SRC}/plugins")
# the resource-table generator's interpreter (find_program, not find_package(Python3): see sal_qt_frontend_posix.cmake)
find_program(SAL_PLUGIN_BLOB_PYTHON NAMES python3 python REQUIRED)
get_filename_component(SAL_PLUGIN_BLOB_TOOL "${SAL_SRC}/../cmake/scripts/gen_resource_blobs.py" ABSOLUTE)
set(SAL_SHARED "${SAL_PLUGINS}/shared")
set(SAL_IS_RELEASE "$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>")
set(SAL_POSIX_PLUGIN_DIR "${CMAKE_BINARY_DIR}/out/sally/qt/$<CONFIG>/plugins")

# the bundled plugins built for POSIX so far: the archivers (their own dialogs on the host's dialog host)
set(SAL_POSIX_PLUGINS tar pak unfat unlha uniso zip 7zip unrar unchm unmime unole unarj filecomp diskmap pictview winscp)
set(SALLY_IMAGE_CODECS_DIR "$ENV{SALLY_IMAGE_CODECS_DIR}" CACHE PATH
    "Pinned PictView image libraries (include/ and lib/); see cmake/dependencies/image-codecs")

# The platform layer each plugin links its own copy of (hidden: a plugin never shares the host's
# globals): the POSIX file system and the others, the Win32 calls the SDK names. Its paths take '\'
# as a separator, as the SDK joins names with it, and its handles and last error are the program's
# (SAL_POSIX_PLUGIN: as a Windows DLL's are the process's).
add_library(sal_plugin_platform_posix STATIC
  "${SAL_SRC}/linux/PosixFileSystem.cpp"
  "${SAL_SRC}/linux/PosixFileEnumerator.cpp"
  "${SAL_SRC}/linux/PosixPathService.cpp"
  "${SAL_SRC}/linux/PosixEnvironment.cpp"
  "${SAL_SRC}/linux/PosixHandle.cpp"
  "${SAL_SRC}/linux/PosixProcess.cpp"
  "${SAL_SRC}/linux/PosixPath.cpp"
  "${SAL_SRC}/linux/PosixVolumes.cpp"
  "${SAL_SHARED}/posix/SalPluginLoaderPosix.cpp"
  "${SAL_SRC}/common/LegacyFileApi.cpp"
  "${SAL_SHARED}/posix/SalWin32Posix.cpp"
  "${SAL_SHARED}/posix/SalWin32PosixFiles.cpp"
  "${SAL_SHARED}/posix/SalWin32PosixWindows.cpp"
  "${SAL_SHARED}/posix/SalWin32PosixGdi.cpp"
  "${SAL_SHARED}/posix/SalWin32PosixDesktop.cpp"
  "${SAL_SHARED}/posix/SalWinLibPosix.cpp"
  "${SAL_SHARED}/posix/SalOleStoragePosix.cpp"
)
set_target_properties(sal_plugin_platform_posix PROPERTIES
  POSITION_INDEPENDENT_CODE ON
  CXX_VISIBILITY_PRESET hidden
  C_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN ON)
target_include_directories(sal_plugin_platform_posix PRIVATE "${SAL_SHARED}/posix" "${SAL_SRC}" "${SAL_SRC}/common" "${SAL_SHARED}")
target_compile_definitions(sal_plugin_platform_posix PRIVATE UNICODE _UNICODE SAL_POSIX_PLUGIN)
target_link_libraries(sal_plugin_platform_posix PUBLIC ${CMAKE_DL_LIBS} Iconv::Iconv)

# Sources a plugin's Windows build lists that the POSIX build replaces: the plugins' dark-mode painter (the
# host draws a portable plugin's dialogs in the program's palette) and the PE resource editor
# (ZIP's self-extractor, a Windows executable, is not made on POSIX: its package is absent, as native
# without one)
# (each entry: the Windows source, then its POSIX replacement or nothing)
set(SAL_POSIX_PLUGIN_EXCLUDED
  "${SAL_SHARED}/plugindarkmode.cpp|${SAL_SHARED}/posix/SalPluginDarkModePosix.cpp"
  "${SAL_SRC}/combo_dark_paint.cpp|"
  "${SAL_SRC}/button_dark_paint.cpp|"
  "${SAL_SRC}/common/Win32PathService.cpp|"
  "${SAL_SHARED}/actions/StableActionId.cpp|${SAL_SHARED}/posix/StableActionIdPosix.cpp"
  "${SAL_SHARED}/actions/ThreadLifetime.cpp|${SAL_SHARED}/posix/ThreadLifetimePosix.cpp"
  "${SAL_SHARED}/actions/DialogActionWindow.cpp|${SAL_SHARED}/posix/DialogActionWindowPosix.cpp"
  "${SAL_SHARED}/plugcore/resedit.cpp|"
  "${SAL_PLUGINS}/zip/chicon.cpp|${SAL_PLUGINS}/zip/posix/chicon_posix.cpp"
  "${SAL_PLUGINS}/zip/prevsfx.cpp|${SAL_PLUGINS}/zip/posix/prevsfx_posix.cpp"
  "${SAL_SHARED}/plugcore/messages.cpp|${SAL_SHARED}/plugcore/posix/messages_posix.cpp")

add_custom_target(sally_qt_plugins)

# sal_add_plugin(NAME <name> SOURCES ... [INCLUDES ...] [DEFINES ...] [LIBS ...] [RC ...] [DEF ...] [PCH ...]
#                [NO_SHARED] [NO_PCH] [NO_LANG] [SOURCE_DIR ...]): the Windows build's call, built here as
# plugins/<name>/<name>.so (the resource and module-definition files are Windows'; the catalogs are the
# plugin's texts, and SalPluginModulePosix.cpp exports the entry points the .def names)
# a resource script's key as a Windows virtual key: "A" its character code, VK_* by name
function(sal_posix_virtual_key key out)
  set(_vk "")
  if(key MATCHES "^\"(.)\"$")
    string(TOUPPER "${CMAKE_MATCH_1}" _c)
    string(HEX "${_c}" _hex)
    math(EXPR _vk "0x${_hex}")
  else()
    set(_names VK_BACK 8 VK_TAB 9 VK_RETURN 13 VK_ESCAPE 27 VK_SPACE 32 VK_PRIOR 33 VK_NEXT 34 VK_END 35 VK_HOME 36
               VK_LEFT 37 VK_UP 38 VK_RIGHT 39 VK_DOWN 40 VK_INSERT 45 VK_DELETE 46 VK_ADD 107 VK_SUBTRACT 109
               VK_F1 112 VK_F2 113 VK_F3 114 VK_F4 115 VK_F5 116 VK_F6 117 VK_F7 118 VK_F8 119 VK_F9 120 VK_F10 121
               VK_F11 122 VK_F12 123 VK_OEM_COMMA 188 VK_OEM_PERIOD 190 VK_OEM_PLUS 187 VK_OEM_MINUS 189)
    list(FIND _names "${key}" _i)
    if(_i GREATER -1)
      math(EXPR _i "${_i} + 1")
      list(GET _names ${_i} _vk)
    endif()
  endif()
  set(${out} "${_vk}" PARENT_SCOPE)
endfunction()

function(sal_add_plugin)
  cmake_parse_arguments(PARSE_ARGV 0 PLUGIN "NO_SHARED;NO_PCH;NO_LANG" "NAME;SOURCE_DIR;RC;DEF;PCH" "SOURCES;INCLUDES;DEFINES;LIBS")
  set(target "plugin_${PLUGIN_NAME}")
  if(PLUGIN_SOURCE_DIR)
    get_filename_component(dir "${PLUGIN_SOURCE_DIR}" ABSOLUTE)
  else()
    set(dir "${SAL_PLUGINS}/${PLUGIN_NAME}")
  endif()
  set(sources ${PLUGIN_SOURCES})
  foreach(_entry IN LISTS SAL_POSIX_PLUGIN_EXCLUDED)
    string(REPLACE "|" ";" _pair "${_entry}")
    list(GET _pair 0 _excluded)
    list(LENGTH _pair _parts)
    if(_excluded IN_LIST sources)
      list(REMOVE_ITEM sources "${_excluded}")
      if(_parts GREATER 1)
        list(GET _pair 1 _replacement)
        if(_replacement)
          list(APPEND sources "${_replacement}")
        endif()
      endif()
    endif()
  endforeach()
  list(APPEND sources "${SAL_SHARED}/posix/SalPluginModulePosix.cpp")
  if(NOT PLUGIN_NO_SHARED)
    # the SDK's shared sources, as the Windows build adds them (the dark painter replaced: the host paints)
    list(APPEND sources "${SAL_SHARED}/auxtools.cpp" "${SAL_SHARED}/dbg.cpp" "${SAL_SHARED}/winliblt.cpp"
         "${SAL_SHARED}/posix/SalPluginDarkModePosix.cpp")
  endif()
  list(REMOVE_DUPLICATES sources)
  # the plugin's data resources (RCDATA and its own types, as DiskMap's CUSHIONDATA images): a table compiled into it
  # (common/SalModuleResources.h) that the module loader's GetResourceData reads, from its resource script and the
  # .rc2/.rh2 scripts it includes
  if(PLUGIN_RC)
    get_filename_component(_blob_base "${PLUGIN_RC}" DIRECTORY)
    set(_blob_rc "${PLUGIN_RC}")
    set(_blob_rh)
    file(STRINGS "${PLUGIN_RC}" _blob_includes REGEX "^[ \t]*#include[ \t]+\"[^\"]+\\.(rc2|rh2|rh)\"")
    foreach(_line IN LISTS _blob_includes)
      string(REGEX MATCH "\"([^\"]+)\"" _m "${_line}")
      string(REPLACE "\\" "/" _inc "${CMAKE_MATCH_1}")
      if(EXISTS "${_blob_base}/${_inc}")
        if(_inc MATCHES "\\.rc2$")
          list(APPEND _blob_rc "${_blob_base}/${_inc}")
        else()
          list(APPEND _blob_rh "${_blob_base}/${_inc}")
        endif()
      endif()
    endforeach()
    file(GLOB _blob_local_rh "${_blob_base}/*.rh" "${_blob_base}/*.rh2")
    list(APPEND _blob_rh ${_blob_local_rh})
    list(REMOVE_DUPLICATES _blob_rh)
    set(_blob_rh_args)
    foreach(_rh IN LISTS _blob_rh)
      list(APPEND _blob_rh_args --rh "${_rh}")
    endforeach()
    set(_blobs "${CMAKE_CURRENT_BINARY_DIR}/${target}_blobs.cpp")
    add_custom_command(OUTPUT "${_blobs}"
      COMMAND "${SAL_PLUGIN_BLOB_PYTHON}" "${SAL_PLUGIN_BLOB_TOOL}" --out "${_blobs}" --base "${_blob_base}"
              ${_blob_rh_args} ${_blob_rc}
      DEPENDS "${SAL_PLUGIN_BLOB_TOOL}" ${_blob_rc} ${_blob_rh}
      COMMENT "Resource blobs ${PLUGIN_NAME}" VERBATIM)
    list(APPEND sources "${_blobs}")
  endif()
  add_library(${target} MODULE ${sources})
  set_target_properties(${target} PROPERTIES
    OUTPUT_NAME "${PLUGIN_NAME}"
    PREFIX ""
    SUFFIX ".so"
    LIBRARY_OUTPUT_DIRECTORY "${SAL_POSIX_PLUGIN_DIR}/${PLUGIN_NAME}"
    CXX_VISIBILITY_PRESET hidden
    C_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    SAL_PLUGIN_NAME "${PLUGIN_NAME}")
  # the plugin's folder first (its precomp.h), then the SDK's POSIX vocabulary (<windows.h>)
  target_include_directories(${target} PRIVATE "${dir}" ${PLUGIN_INCLUDES} "${SAL_SHARED}/posix"
    "${SAL_SRC}" "${SAL_SRC}/common" "${SAL_SRC}/common/dep" "${SAL_SHARED}")
  target_compile_definitions(${target} PRIVATE UNICODE _UNICODE _USRDLL SAL_POSIX_PLUGIN ${PLUGIN_DEFINES}
    $<$<CONFIG:Debug>:_DEBUG> $<${SAL_IS_RELEASE}:NDEBUG>)
  # MSVC's /J (the plugins index tables by a text's bytes) and its tolerance of the inherited sources' C++
  target_compile_options(${target} PRIVATE -funsigned-char $<$<COMPILE_LANGUAGE:CXX>:-fpermissive>
    -Wno-write-strings -Wno-narrowing -Wno-multichar)
  # its own symbols bound inside it (never the host's same-named ones), nothing left undefined
  if(NOT APPLE)
    target_link_options(${target} PRIVATE "LINKER:-Bsymbolic" "LINKER:--no-undefined")
  endif()
  # the Windows system libraries a plugin names (shlwapi, comctl32, ...) are the SDK's POSIX vocabulary here
  set(_libs ${PLUGIN_LIBS})
  list(REMOVE_ITEM _libs shlwapi comctl32 comdlg32 gdi32 user32 shell32 ole32 oleaut32 uxtheme version advapi32 msimg32 uuid bcrypt)
  target_link_libraries(${target} PRIVATE sal_plugin_platform_posix ${_libs})
  if(NOT PLUGIN_NO_LANG)
    sal_install_language_catalog(TARGET ${target} MODULE ${PLUGIN_NAME}
                                 OUTPUT_DIR "${SAL_POSIX_PLUGIN_DIR}/${PLUGIN_NAME}/lang"
                                 INSTALL_DIR "bin/plugins/${PLUGIN_NAME}/lang")
  endif()
  install(TARGETS ${target} LIBRARY DESTINATION "bin/plugins/${PLUGIN_NAME}")
  # its BITMAP, ICON and CURSOR resources beside it as res/<type>-<id>.<ext> (LoadImage reads them there): the
  # resource scripts' "NAME TYPE file" lines, NAME's number from the resource headers' #defines
  if(PLUGIN_RC)
    get_filename_component(_rc_dir "${PLUGIN_RC}" DIRECTORY)
    file(GLOB _scripts "${_rc_dir}/*.rc" "${_rc_dir}/*.rc2")
    file(GLOB _headers "${_rc_dir}/*.rh" "${_rc_dir}/*.rh2" "${_rc_dir}/resource.h")
    set(_defines "")
    foreach(_h IN LISTS _headers)
      file(STRINGS "${_h}" _lines REGEX "^[ \t]*#define[ \t]+[A-Za-z_0-9]+[ \t]+[0-9]+")
      list(APPEND _defines ${_lines})
    endforeach()
    foreach(_script IN LISTS _scripts)
      file(STRINGS "${_script}" _resources REGEX "^[ \t]*[A-Za-z_0-9]+[ \t]+(BITMAP|ICON|CURSOR)[ \t]+\"[^\"]+\"")
      foreach(_line IN LISTS _resources)
        string(REGEX MATCH "^[ \t]*([A-Za-z_0-9]+)[ \t]+(BITMAP|ICON|CURSOR)[ \t]+\"([^\"]+)\"" _m "${_line}")
        set(_symbol "${CMAKE_MATCH_1}")
        string(TOLOWER "${CMAKE_MATCH_2}" _type)
        string(REGEX REPLACE "\\\\+" "/" _file "${CMAKE_MATCH_3}") # "res\\\\tb16.bmp"
        set(_number "")
        if(_symbol MATCHES "^[0-9]+$")
          set(_number "${_symbol}")
        else()
          foreach(_d IN LISTS _defines)
            if(_d MATCHES "#define[ \t]+${_symbol}[ \t]+([0-9]+)")
              set(_number "${CMAKE_MATCH_1}")
            endif()
          endforeach()
        endif()
        if(_number STREQUAL "" OR NOT EXISTS "${_rc_dir}/${_file}")
          message(WARNING "${_script}: ${_symbol} is not deployed (its number: '${_number}', its file: '${_file}')")
          continue()
        endif()
        get_filename_component(_ext "${_file}" EXT)
        set(_out "${SAL_POSIX_PLUGIN_DIR}/${PLUGIN_NAME}/res/${_type}-${_number}${_ext}")
        add_custom_command(TARGET ${target} POST_BUILD
          COMMAND "${CMAKE_COMMAND}" -E make_directory "${SAL_POSIX_PLUGIN_DIR}/${PLUGIN_NAME}/res"
          COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${_rc_dir}/${_file}" "${_out}" VERBATIM)
        install(FILES "${_rc_dir}/${_file}" DESTINATION "bin/plugins/${PLUGIN_NAME}/res" RENAME "${_type}-${_number}${_ext}")
      endforeach()
    endforeach()
    # its ACCELERATORS tables (a module's keys, not a language's): res/accelerators-<id>.txt, a line a key:
    # "<virtual key> <modifiers: SHIFT 4, CONTROL 8, ALT 16> <command>" (SalLoadAccelerators reads them there)
    foreach(_script IN LISTS _scripts)
      file(READ "${_script}" _text)
      string(REGEX MATCHALL "[A-Za-z_0-9]+[ \t]+ACCELERATORS[^\n]*\n[ \t]*BEGIN[^}]*END" _blocks "${_text}")
      foreach(_block IN LISTS _blocks)
        string(REGEX MATCH "^([A-Za-z_0-9]+)" _m "${_block}")
        set(_table_number "")
        foreach(_d IN LISTS _defines)
          if(_d MATCHES "#define[ \t]+${CMAKE_MATCH_1}[ \t]+([0-9]+)")
            set(_table_number "${CMAKE_MATCH_1}")
          endif()
        endforeach()
        if(_table_number STREQUAL "")
          continue()
        endif()
        string(REPLACE "\n" ";" _lines "${_block}")
        set(_keys "")
        foreach(_line IN LISTS _lines)
          if(NOT _line MATCHES "^[ \t]*(\"[^\"]\"|VK_[A-Z0-9_]+)[ \t]*,[ \t]*([A-Za-z_0-9]+)[ \t]*,(.*)$")
            continue()
          endif()
          set(_key "${CMAKE_MATCH_1}")
          set(_command "${CMAKE_MATCH_2}")
          set(_flags "${CMAKE_MATCH_3}")
          sal_posix_virtual_key("${_key}" _vk)
          set(_command_number "")
          foreach(_d IN LISTS _defines)
            if(_d MATCHES "#define[ \t]+${_command}[ \t]+([0-9]+)")
              set(_command_number "${CMAKE_MATCH_1}")
            endif()
          endforeach()
          if(_vk STREQUAL "" OR _command_number STREQUAL "")
            continue()
          endif()
          set(_mods 0)
          if(_flags MATCHES "SHIFT")
            math(EXPR _mods "${_mods} + 4")
          endif()
          if(_flags MATCHES "CONTROL")
            math(EXPR _mods "${_mods} + 8")
          endif()
          if(_flags MATCHES "ALT")
            math(EXPR _mods "${_mods} + 16")
          endif()
          string(APPEND _keys "${_vk} ${_mods} ${_command_number}\n")
        endforeach()
        set(_generated "${CMAKE_CURRENT_BINARY_DIR}/accelerators-${_table_number}.txt")
        file(WRITE "${_generated}" "${_keys}")
        add_custom_command(TARGET ${target} POST_BUILD
          COMMAND "${CMAKE_COMMAND}" -E make_directory "${SAL_POSIX_PLUGIN_DIR}/${PLUGIN_NAME}/res"
          COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${_generated}" "${SAL_POSIX_PLUGIN_DIR}/${PLUGIN_NAME}/res/accelerators-${_table_number}.txt" VERBATIM)
        install(FILES "${_generated}" DESTINATION "bin/plugins/${PLUGIN_NAME}/res")
      endforeach()
    endforeach()
  endif()
  add_dependencies(sally_qt_plugins ${target})
  # the row names the file the target makes (a plugin may rename its output, as 7-Zip's sal7zip)
  set_property(GLOBAL APPEND PROPERTY SAL_POSIX_PLUGIN_ROWS "${PLUGIN_NAME}/$<TARGET_FILE_NAME:${target}>")
endfunction()

# 7-Zip's engine (plugins/7zip/7za.so), built with upstream's POSIX support for the 7-Zip plugin, which loads it
# as its Windows build loads 7za.dll (defined before the plugins: the 7-Zip plugin depends on it)
set(SEVENZIP_7ZA "${SAL_PLUGINS}/7zip/7za")
include("${CMAKE_CURRENT_LIST_DIR}/targets/7za_posix.cmake")
sal_add_sevenzip_codec_posix(sal_7za_posix "${SAL_POSIX_PLUGIN_DIR}/7zip")
add_dependencies(sally_qt_plugins sal_7za_posix)
install(TARGETS sal_7za_posix LIBRARY DESTINATION "bin/plugins/7zip")

# the Windows build's helpers a plugin's CMakeLists calls for its Windows-only parts (resource scripts)
if(NOT COMMAND sal_set_rc_platform_defines)
  function(sal_set_rc_platform_defines)
  endfunction()
endif()

foreach(_sal_plugin IN LISTS SAL_POSIX_PLUGINS)
  add_subdirectory("${SAL_PLUGINS}/${_sal_plugin}" "${CMAKE_BINARY_DIR}/plugins/${_sal_plugin}")
endforeach()
# File Comparator's fcremote: the Windows program is not built here; its POSIX counterpart (fcremote_posix.cpp, the
# message center's socket) is, beside the plugin (plugins/filecomp/fcremote)
if(TARGET fcremote)
  set_target_properties(fcremote PROPERTIES EXCLUDE_FROM_ALL ON)
endif()
if("filecomp" IN_LIST SAL_POSIX_PLUGINS)
  add_executable(sal_fcremote_posix "${SAL_PLUGINS}/filecomp/fcremote/posix/fcremote_posix.cpp")
  target_include_directories(sal_fcremote_posix PRIVATE "${SAL_SRC}" "${SAL_SHARED}/posix" "${SAL_SHARED}" "${SAL_SHARED}/plugcore"
                             "${SAL_PLUGINS}/filecomp")
  target_compile_definitions(sal_fcremote_posix PRIVATE UNICODE _UNICODE)
  set_target_properties(sal_fcremote_posix PROPERTIES OUTPUT_NAME fcremote
                        RUNTIME_OUTPUT_DIRECTORY "${SAL_POSIX_PLUGIN_DIR}/filecomp")
  add_dependencies(sally_qt_plugins sal_fcremote_posix)
  install(TARGETS sal_fcremote_posix RUNTIME DESTINATION "bin/plugins/filecomp")
endif()

# plugins.ver (rule/plugin-host/discovery): the number, then each bundled plugin as <number>:<path>. A profile
# processes only lines newer than the number it last saw: a plugin added later takes the next number, so a Sally that
# ran with the earlier ones installs it (DiskMap: 2, Picture Viewer: 3)
set(_sal_plugin_since_diskmap 2)
set(_sal_plugin_since_pictview 3)
set(_sal_plugin_since_winscp 4)
get_property(_sal_plugin_rows GLOBAL PROPERTY SAL_POSIX_PLUGIN_ROWS)
set(_sal_plugins_ver_top 1)
set(_sal_plugins_ver_rows "")
foreach(_row IN LISTS _sal_plugin_rows)
  string(REGEX REPLACE "/.*" "" _sal_plugin_folder "${_row}")
  set(_sal_number 1)
  if(DEFINED _sal_plugin_since_${_sal_plugin_folder})
    set(_sal_number ${_sal_plugin_since_${_sal_plugin_folder}})
  endif()
  if(_sal_number GREATER _sal_plugins_ver_top)
    set(_sal_plugins_ver_top ${_sal_number})
  endif()
  string(APPEND _sal_plugins_ver_rows "${_sal_number}:${_row}\n")
endforeach()
set(_sal_plugins_ver "${_sal_plugins_ver_top}\n${_sal_plugins_ver_rows}")
file(GENERATE OUTPUT "${SAL_POSIX_PLUGIN_DIR}/plugins.ver" CONTENT "${_sal_plugins_ver}")
install(FILES "${CMAKE_BINARY_DIR}/out/sally/qt/$<CONFIG>/plugins/plugins.ver" DESTINATION bin/plugins)
if(APPLE)
  set(_plugin_platform macos)
else()
  set(_plugin_platform linux)
endif()
sal_check_bundled_plugins(sally_qt_plugins "${SAL_POSIX_PLUGIN_DIR}" ${_plugin_platform})
