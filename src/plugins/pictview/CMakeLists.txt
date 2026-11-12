# Plugin build definition for Sally
# Plugin: pictview

sal_add_plugin(NAME pictview
  SOURCES
    "${SAL_PLUGINS}/pictview/adapter_actions.cpp"
    "${SAL_PLUGINS}/pictview/command_actions.cpp"
    "${SAL_PLUGINS}/pictview/codec_masks.cpp"
    "${SAL_PLUGINS}/pictview/configuration.cpp"
    "${SAL_PLUGINS}/pictview/configuration_dialog.cpp"
    "${SAL_PLUGINS}/pictview/copy_to_path_resolver.cpp"
    "${SAL_PLUGINS}/pictview/dialogs.cpp"
    "${SAL_SHARED}/actions/ActionEndpoint.cpp"
    "${SAL_SHARED}/actions/ActionConnection.cpp"
    "${SAL_SHARED}/actions/StableActionId.cpp"
    "${SAL_SHARED}/actions/DynamicActionPublisher.cpp"
    "${SAL_PLUGINS}/pictview/dialog_action_window.cpp"
    "${SAL_SHARED}/actions/DialogActionWindow.cpp"
    "${SAL_PLUGINS}/pictview/engine/wic_engine.cpp"
    "${SAL_PLUGINS}/pictview/exif_text.cpp"
    "${SAL_PLUGINS}/pictview/jpeg_thumbnail.cpp"
    "${SAL_PLUGINS}/pictview/thumbnail_update.cpp"
    "${SAL_PLUGINS}/pictview/pictview.cpp"
    "${SAL_PLUGINS}/pictview/print_layout.cpp"
    "${SAL_PLUGINS}/pictview/rename_utils.cpp"
    "${SAL_PLUGINS}/pictview/runtime.cpp"
    "${SAL_PLUGINS}/pictview/recent_actions.cpp"
    "${SAL_PLUGINS}/pictview/selection_outline.cpp"
    "${SAL_PLUGINS}/pictview/source_selection.cpp"
    "${SAL_PLUGINS}/pictview/thumbnail.cpp"
    "${SAL_PLUGINS}/pictview/thread_lifetime.cpp"
    "${SAL_SHARED}/actions/ThreadLifetime.cpp"
    "${SAL_PLUGINS}/pictview/ui_assets.cpp"
    "${SAL_PLUGINS}/pictview/viewer.cpp"
  RC "${SAL_PLUGINS}/pictview/pictview.rc"
  DEF "${SAL_PLUGINS}/pictview/pictview.def"
  LIBS windowscodecs ole32 uuid comctl32 d3d11 dxgi bcrypt
  DEFINES ENABLE_PROPERTYDIALOG
  NO_PCH
)
