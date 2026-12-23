# 7-Zip plugin and dependencies for Sally
# Builds: 7za.dll (library), 7zwrapper.dll (wrapper), sal7zip.dll (plugin)

include_guard(GLOBAL)

set(SEVENZIP_DIR "${SAL_PLUGINS}/7zip")
set(SEVENZIP_7ZA "${SEVENZIP_DIR}/7za")

if(WIN32)
# =============================================================================
# 7za.dll - 7-Zip compression library
# =============================================================================

include("${CMAKE_CURRENT_LIST_DIR}/7za_library.cmake")
sal_add_sevenzip_codec(7za)

set_target_properties(7za PROPERTIES
  OUTPUT_NAME "7za"
  PREFIX ""
  RUNTIME_OUTPUT_DIRECTORY "${SAL_OUTPUT_BASE}/$<CONFIG>_${SAL_PLATFORM}/plugins/7zip"
  LIBRARY_OUTPUT_DIRECTORY "${SAL_OUTPUT_BASE}/$<CONFIG>_${SAL_PLATFORM}/plugins/7zip"
)

# =============================================================================
# 7zwrapper.dll - Wrapper for simplified 7za.dll access
# =============================================================================

add_library(7zwrapper SHARED
  "${SEVENZIP_7ZA}/CPP/7zip/Common/FileStreams.cpp"
  "${SEVENZIP_7ZA}/CPP/7zip/UI/7zwrapper/7zwrapper.cpp"
  "${SEVENZIP_7ZA}/CPP/7zip/UI/7zwrapper/StdAfx.cpp"
  "${SEVENZIP_7ZA}/CPP/Common/IntToString.cpp"
  "${SEVENZIP_7ZA}/CPP/Common/MyString.cpp"
  "${SEVENZIP_7ZA}/CPP/Common/MyVector.cpp"
  "${SEVENZIP_7ZA}/CPP/Common/NewHandler.cpp"
  "${SEVENZIP_7ZA}/CPP/Common/StringConvert.cpp"
  "${SEVENZIP_7ZA}/CPP/Common/Wildcard.cpp"
  "${SEVENZIP_7ZA}/CPP/Windows/DLL.cpp"
  "${SEVENZIP_7ZA}/CPP/Windows/FileDir.cpp"
  "${SEVENZIP_7ZA}/CPP/Windows/FileFind.cpp"
  "${SEVENZIP_7ZA}/CPP/Windows/FileIO.cpp"
  "${SEVENZIP_7ZA}/CPP/Windows/FileName.cpp"
  "${SEVENZIP_7ZA}/CPP/Windows/PropVariant.cpp"
  "${SEVENZIP_7ZA}/CPP/Windows/PropVariantConv.cpp"
  "${SEVENZIP_7ZA}/CPP/Windows/TimeUtils.cpp"
)

target_include_directories(7zwrapper PRIVATE
  "${SEVENZIP_7ZA}/CPP"
)

target_compile_definitions(7zwrapper PRIVATE
  WIN32
  _WINDOWS
  _USRDLL
  ${SAL_COMMON_DEFINES}
)

target_link_libraries(7zwrapper PRIVATE
  oleaut32
  ole32
  user32
)

if(MSVC)
  target_compile_options(7zwrapper PRIVATE /MP /wd4267)
  target_link_options(7zwrapper PRIVATE /MANIFEST:NO)
endif()

set_target_properties(7zwrapper PROPERTIES
  OUTPUT_NAME "7zwrapper"
  PREFIX ""
  RUNTIME_OUTPUT_DIRECTORY "${SAL_OUTPUT_BASE}/$<CONFIG>_${SAL_PLATFORM}/plugins/7zip"
  LIBRARY_OUTPUT_DIRECTORY "${SAL_OUTPUT_BASE}/$<CONFIG>_${SAL_PLATFORM}/plugins/7zip"
)

endif()

# =============================================================================
# sal7zip.dll - Salamander plugin
# =============================================================================

sal_add_plugin(NAME 7zip
  SOURCES
    "${SEVENZIP_DIR}/command_actions.cpp"
    "${SAL_SHARED}/actions/ActionConnection.cpp"
    "${SAL_SHARED}/actions/ActionEndpoint.cpp"
    "${SAL_SHARED}/actions/DialogActionWindow.cpp"
    "${SAL_SHARED}/actions/ThreadLifetime.cpp"
    # 7za helper sources
    "${SEVENZIP_7ZA}/CPP/7zip/Common/FileStreams.cpp"
    "${SEVENZIP_7ZA}/CPP/Common/IntToString.cpp"
    "${SEVENZIP_7ZA}/CPP/Common/MyString.cpp"
    "${SEVENZIP_7ZA}/CPP/Common/MyVector.cpp"
    "${SEVENZIP_7ZA}/CPP/Common/StringConvert.cpp"
    "${SEVENZIP_7ZA}/CPP/Windows/DLL.cpp"
    "${SEVENZIP_7ZA}/CPP/Windows/FileIO.cpp"
    "${SEVENZIP_7ZA}/CPP/Windows/FileDir.cpp"
    "${SEVENZIP_7ZA}/CPP/Windows/FileFind.cpp"
    "${SEVENZIP_7ZA}/CPP/Windows/FileName.cpp"
    "${SEVENZIP_7ZA}/CPP/Windows/PropVariant.cpp"
    "${SEVENZIP_7ZA}/CPP/Windows/PropVariantConv.cpp"
    "${SEVENZIP_7ZA}/CPP/Windows/TimeUtils.cpp"
    # the BSTR and PROPVARIANT helpers 7-Zip's POSIX build serves itself (OLE's on Windows), its UTF-8 file names
    # and aligned buffers (FileDir's POSIX copy)
    $<$<NOT:$<PLATFORM_ID:Windows>>:${SEVENZIP_7ZA}/CPP/Common/MyWindows.cpp>
    $<$<NOT:$<PLATFORM_ID:Windows>>:${SEVENZIP_7ZA}/CPP/Common/UTFConvert.cpp>
    $<$<NOT:$<PLATFORM_ID:Windows>>:${SEVENZIP_7ZA}/C/Alloc.c>
    # Plugin sources
    "${SEVENZIP_DIR}/7zclient.cpp"
    "${SEVENZIP_DIR}/7z_update_list.cpp"
    "${SEVENZIP_DIR}/7zip.cpp"
    "${SEVENZIP_DIR}/7zthreads.cpp"
    "${SEVENZIP_DIR}/dialogs.cpp"
    "${SEVENZIP_DIR}/extract.cpp"
    "${SEVENZIP_DIR}/FStreams.cpp"
    "${SEVENZIP_DIR}/open.cpp"
    "${SEVENZIP_DIR}/precomp.cpp"
    "${SEVENZIP_DIR}/update.cpp"
  RC "${SEVENZIP_DIR}/7zip.rc"
  DEF "${SEVENZIP_DIR}/7zip.def"
  INCLUDES
    "${SEVENZIP_7ZA}/CPP"
)

# Rename to sal7zip.dll to avoid clash with 7-Zip library DLLs
set_target_properties(plugin_7zip PROPERTIES OUTPUT_NAME "sal7zip")

if(NOT WIN32)
  # POSIX: the engine is 7za.so (cmake/targets/7za_posix.cmake), beside the plugin
  add_dependencies(plugin_7zip sal_7za_posix)
  message(STATUS "Configured 7-Zip plugin (POSIX)")
  return()
endif()

# Plugin depends on wrapper and library being built
add_dependencies(plugin_7zip 7za 7zwrapper)

# Install 7za.dll and 7zwrapper.dll with plugin
install(TARGETS 7za 7zwrapper
  RUNTIME DESTINATION "plugins/7zip"
  LIBRARY DESTINATION "plugins/7zip"
)

message(STATUS "Configured 7-Zip plugin with dependencies")
