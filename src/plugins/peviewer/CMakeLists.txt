# Plugin build definition for Sally
# Plugin: peviewer

sal_add_plugin(NAME peviewer
  SOURCES
    "${SAL_PLUGINS}/peviewer/command_actions.cpp"
    "${SAL_SHARED}/actions/ActionConnection.cpp"
    "${SAL_SHARED}/actions/ActionEndpoint.cpp"
    "${SAL_SHARED}/actions/DialogActionWindow.cpp"
    "${SAL_PLUGINS}/peviewer/cfg.cpp"
    "${SAL_PLUGINS}/peviewer/cfgdlg.cpp"
    "${SAL_PLUGINS}/peviewer/dump_res.cpp"
    "${SAL_PLUGINS}/peviewer/pefile.cpp"
    "${SAL_PLUGINS}/peviewer/peviewer.cpp"
    "${SAL_PLUGINS}/peviewer/peviewer_text.cpp"
    "${SAL_PLUGINS}/peviewer/precomp.cpp"
  RC "${SAL_PLUGINS}/peviewer/peviewer.rc"
  DEF "${SAL_PLUGINS}/peviewer/peviewer.def"
  LIBS version
)

# The .NET metadata dumper needs <cor.h> (.NET Framework SDK). Without it the
# plugin still builds, minus that one dumper.
include(CheckIncludeFileCXX)
check_include_file_cxx(cor.h SAL_PEVIEWER_HAVE_COR_H)
if(NOT SAL_PEVIEWER_HAVE_COR_H)
  target_compile_definitions(plugin_peviewer PRIVATE WITH_COR_METADATA_DUMPER=0)
endif()
