# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later

# The bundled 7-Zip engine (7za) as a POSIX shared library: the Windows build's source list
# (7za_sources.cmake) compiled with upstream's own POSIX support (CPP/Common/MyWindows.cpp in place of
# the Windows API; makefile.gcc's Format7zF flags), exporting what Archive2.def exports. The Sally
# plugin loads it as the Windows plugin loads 7za.dll (the SDK's loader: LoadLibrary, GetProcAddress).
function(sal_add_sevenzip_codec_posix target output_dir)
  include("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/7za_sources.cmake")
  add_library(${target} MODULE ${7ZA_SOURCES} "${SEVENZIP_7ZA}/CPP/Common/MyWindows.cpp")
  target_include_directories(${target} PRIVATE "${SEVENZIP_7ZA}/CPP" "${SEVENZIP_7ZA}/C")
  target_compile_definitions(${target} PRIVATE Z7_EXTERNAL_CODECS BZIP2_EXTRACT_ONLY
    _REENTRANT _FILE_OFFSET_BITS=64 _LARGEFILE_SOURCE $<$<NOT:$<CONFIG:Debug>>:NDEBUG>)
  # the module-definition file's names, the only symbols left visible
  file(STRINGS "${SEVENZIP_7ZA}/CPP/7zip/Archive/Archive2.def" _lines REGEX "^[ \t]+[A-Za-z0-9_]+")
  set_target_properties(${target} PROPERTIES
    OUTPUT_NAME "7za" PREFIX "" SUFFIX ".so"
    LIBRARY_OUTPUT_DIRECTORY "${output_dir}"
    POSITION_INDEPENDENT_CODE ON)
  if(APPLE)
    set(_exports "")
    foreach(_line IN LISTS _lines)
      string(REGEX MATCH "[A-Za-z0-9_]+" _name "${_line}")
      string(APPEND _exports "_${_name}\n")
    endforeach()
    set(_exports_file "${CMAKE_CURRENT_BINARY_DIR}/${target}.exports")
    file(WRITE "${_exports_file}" "${_exports}")
    target_link_options(${target} PRIVATE "LINKER:-exported_symbols_list,${_exports_file}")
  else()
    set(_script "{\n  global:\n")
    foreach(_line IN LISTS _lines)
      string(REGEX MATCH "[A-Za-z0-9_]+" _name "${_line}")
      string(APPEND _script "    ${_name};\n")
    endforeach()
    string(APPEND _script "  local: *;\n};\n")
    set(_map "${CMAKE_CURRENT_BINARY_DIR}/${target}.map")
    file(WRITE "${_map}" "${_script}")
    target_link_options(${target} PRIVATE "LINKER:--version-script=${_map}" "LINKER:-Bsymbolic" "LINKER:--no-undefined")
  endif()
  find_package(Threads REQUIRED)
  target_link_libraries(${target} PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
endfunction()
