# Plugin build definition for Sally
# Plugin: splitcbn

sal_add_plugin(NAME splitcbn
  SOURCES
    "${SAL_PLUGINS}/splitcbn/command_actions.cpp"
    "${SAL_SHARED}/actions/ActionConnection.cpp"
    "${SAL_SHARED}/actions/ActionEndpoint.cpp"
    "${SAL_SHARED}/actions/DialogActionWindow.cpp"
    "${SAL_SHARED}/actions/ThreadLifetime.cpp"
    "${SAL_PLUGINS}/splitcbn/combine.cpp"
    "${SAL_PLUGINS}/splitcbn/dialogs.cpp"
    "${SAL_PLUGINS}/splitcbn/precomp.cpp"
    "${SAL_PLUGINS}/splitcbn/split.cpp"
    "${SAL_PLUGINS}/splitcbn/split_plan.cpp"
    "${SAL_PLUGINS}/splitcbn/split_part_controller.cpp"
    "${SAL_PLUGINS}/splitcbn/split_target_path.cpp"
    "${SAL_PLUGINS}/splitcbn/splitcbn.cpp"
    "${SAL_PLUGINS}/splitcbn/splitcbn_text.cpp"
  RC "${SAL_PLUGINS}/splitcbn/splitcbn.rc"
  DEF "${SAL_PLUGINS}/splitcbn/splitcbn.def"
)

