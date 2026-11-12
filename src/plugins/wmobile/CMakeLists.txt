# Plugin build definition for Sally
# Plugin: wmobile

sal_add_plugin(NAME wmobile
  SOURCES
    "${SAL_PLUGINS}/wmobile/command_actions.cpp"
    "${SAL_SHARED}/actions/ActionConnection.cpp"
    "${SAL_SHARED}/actions/ActionEndpoint.cpp"
    "${SAL_SHARED}/actions/DialogActionWindow.cpp"
    "${SAL_SHARED}/actions/ThreadLifetime.cpp"
    "${SAL_PLUGINS}/wmobile/dialogs.cpp"
    "${SAL_PLUGINS}/wmobile/fs_init.cpp"
    "${SAL_PLUGINS}/wmobile/fs_operations.cpp"
    "${SAL_PLUGINS}/wmobile/precomp.cpp"
    "${SAL_PLUGINS}/wmobile/rapi.cpp"
    "${SAL_PLUGINS}/wmobile/wmobile_path_core.cpp"
    "${SAL_PLUGINS}/wmobile/wmobile_topindex_core.cpp"
    "${SAL_PLUGINS}/wmobile/wmobile_treewalk_core.cpp"
    "${SAL_PLUGINS}/wmobile/wmobile_delete_plan_core.cpp"
    "${SAL_PLUGINS}/wmobile/wmobile_fileops_core.cpp"
    "${SAL_PLUGINS}/wmobile/wmobile.cpp"
  RC "${SAL_PLUGINS}/wmobile/wmobile.rc"
  DEF "${SAL_PLUGINS}/wmobile/wmobile.def"
  INCLUDES "${SAL_PLUGINS}/wmobile/rapi"
)

