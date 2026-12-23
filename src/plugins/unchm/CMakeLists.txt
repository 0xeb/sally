# Plugin build definition for Sally
# Plugin: unchm

sal_add_plugin(NAME unchm
  SOURCES
    "${SAL_SHARED}/actions/ActionConnection.cpp"
    "${SAL_SHARED}/actions/ActionEndpoint.cpp"
    "${SAL_PLUGINS}/unchm/chmfile.cpp"
    "${SAL_PLUGINS}/unchm/precomp.cpp"
    "${SAL_PLUGINS}/unchm/unchm.cpp"
    "${SAL_PLUGINS}/unchm/unchm_text.cpp"
  RC "${SAL_PLUGINS}/unchm/unchm.rc"
  DEF "${SAL_PLUGINS}/unchm/unchm.def"
)

if(NOT WIN32)
  # POSIX: CHMLIB's own POSIX build (its open/pread I/O) as plugins/unchm/chmlib.so beside the plugin, which loads it
  # as its Windows build loads chmlib.dll; chm_open_w (the entry the plugin asks for) given a wide name made UTF-8
  add_library(unchm_chmlib MODULE
    "${SAL_PLUGINS}/unchm/chmlib/chm_lib.c"
    "${SAL_PLUGINS}/unchm/chmlib/lzx.c"
    "${SAL_PLUGINS}/unchm/posix/chm_open_w_posix.c"
  )
  set_target_properties(unchm_chmlib PROPERTIES
    OUTPUT_NAME "chmlib"
    PREFIX ""
    SUFFIX ".so"
    LIBRARY_OUTPUT_DIRECTORY "${SAL_POSIX_PLUGIN_DIR}/unchm"
  )
  target_include_directories(unchm_chmlib PRIVATE "${SAL_PLUGINS}/unchm/chmlib")
  target_compile_definitions(unchm_chmlib PRIVATE _FILE_OFFSET_BITS=64 CHM_USE_PREAD CHM_USE_IO64)
  install(TARGETS unchm_chmlib LIBRARY DESTINATION "bin/plugins/unchm")
  add_dependencies(plugin_unchm unchm_chmlib)
  return()
endif()

add_library(unchm_chmlib SHARED
  "${SAL_PLUGINS}/unchm/chmlib/chm_lib.c"
  "${SAL_PLUGINS}/unchm/chmlib/lzx.c"
  "${SAL_PLUGINS}/unchm/chmlib/main.c"
  "${SAL_PLUGINS}/unchm/chmlib/chmlib.def"
)
set_target_properties(unchm_chmlib PROPERTIES
  OUTPUT_NAME "chmlib"
  PREFIX ""
  RUNTIME_OUTPUT_DIRECTORY "${SAL_OUTPUT_BASE}/$<CONFIG>_${SAL_PLATFORM}/plugins/unchm"
  LIBRARY_OUTPUT_DIRECTORY "${SAL_OUTPUT_BASE}/$<CONFIG>_${SAL_PLATFORM}/plugins/unchm"
)
target_compile_definitions(unchm_chmlib PRIVATE _CRT_SECURE_NO_WARNINGS)
add_dependencies(plugin_unchm unchm_chmlib)

