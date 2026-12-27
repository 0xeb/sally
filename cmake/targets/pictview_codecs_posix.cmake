# SPDX-FileCopyrightText: 2026 Elias Bachaalany
# SPDX-License-Identifier: GPL-2.0-or-later
#
# PictView's picture formats where there is no Windows Imaging Component (Linux, macOS): the codecs of
# plugins/pictview/engine/portable over the image libraries, linked into the plugin itself so it needs no library
# beside it. SALLY_IMAGE_CODECS_DIR names the folder holding their include/ and lib/ (static libraries: libjpeg-turbo,
# libpng, giflib, libtiff, libwebp, jxrlib, zlib).

# pictview_add_codecs_posix(<target> <sally src folder>)
function(pictview_add_codecs_posix target src)
  if(NOT SALLY_IMAGE_CODECS_DIR OR NOT EXISTS "${SALLY_IMAGE_CODECS_DIR}/include/jxrlib/JXRGlue.h")
    message(FATAL_ERROR "Picture Viewer is a required bundled plugin. Install cmake/dependencies/image-codecs and set SALLY_IMAGE_CODECS_DIR to its triplet folder (include/ and lib/).")
  endif()
  set(_codecs "${src}/plugins/pictview/engine/portable")
  set(_sources picture_codec.cpp bmp_codec.cpp dds_codec.cpp gif_codec.cpp jpeg_codec.cpp jxr_codec.cpp png_codec.cpp
               tiff_codec.cpp webp_codec.cpp)
  if(APPLE)
    list(APPEND _sources system_codec_macos.cpp)
  endif()
  list(TRANSFORM _sources PREPEND "${_codecs}/")
  add_library(${target} STATIC ${_sources})
  set_target_properties(${target} PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
  target_include_directories(${target} PUBLIC "${_codecs}")
  target_include_directories(${target} SYSTEM PRIVATE "${SALLY_IMAGE_CODECS_DIR}/include" "${SALLY_IMAGE_CODECS_DIR}/include/jxrlib")
  target_compile_definitions(${target} PRIVATE __ANSI__ DISABLE_PERF_MEASUREMENT)
  target_compile_options(${target} PRIVATE -funsigned-char -Wall -Wextra)
  # a library before the ones it uses
  set(_archives "")
  foreach(_library jxrglue jpegxr tiff jpeg png16 gif webpdemux webp sharpyuv z)
    set(_file "${SALLY_IMAGE_CODECS_DIR}/lib/lib${_library}.a")
    if(NOT EXISTS "${_file}")
      message(FATAL_ERROR "Picture Viewer's image library is missing: ${_file}")
    endif()
    target_link_libraries(${target} PRIVATE "${_file}")
    list(APPEND _archives "lib${_library}.a")
  endforeach()
  list(JOIN _archives ":" _archives)
  if(APPLE)
    target_link_libraries(${target} PRIVATE "-framework ImageIO" "-framework CoreGraphics" "-framework CoreFoundation")
  else()
    target_link_libraries(${target} PRIVATE m)
    # Qt loads libpng and others of its own into the same process: the plugin keeps to the ones it carries.
    # Those alone: the plugin's own exports come from a static library too (shared/posix)
    target_link_options(${target} INTERFACE "-Wl,--exclude-libs,${_archives}")
  endif()
endfunction()
