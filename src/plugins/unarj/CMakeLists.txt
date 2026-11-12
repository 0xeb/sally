# Plugin build definition for Sally
# Plugin: unarj

sal_add_plugin(NAME unarj
  SOURCES
    "${SAL_PLUGINS}/unarj/command_actions.cpp"
    "${SAL_SHARED}/actions/ActionConnection.cpp"
    "${SAL_SHARED}/actions/ActionEndpoint.cpp"
    "${SAL_SHARED}/actions/DialogActionWindow.cpp"
    "${SAL_SHARED}/actions/ThreadLifetime.cpp"
    "${SAL_PLUGINS}/unarj/decode.cpp"
    "${SAL_PLUGINS}/unarj/dialogs.cpp"
    "${SAL_PLUGINS}/unarj/precomp.cpp"
    "${SAL_PLUGINS}/unarj/unarj.cpp"
    "${SAL_PLUGINS}/unarj/unarjspl.cpp"
    "${SAL_PLUGINS}/unarj/unarj_text.cpp"
  RC "${SAL_PLUGINS}/unarj/unarj.rc"
  DEF "${SAL_PLUGINS}/unarj/unarj.def"
  INCLUDES "${SAL_SHARED}/plugcore"
)

