# Plugin build definition for Sally
# Plugin: filecomp

sal_add_plugin(NAME filecomp
  SOURCES
    "${SAL_SRC}/common/PanelTextPainter.cpp"
    "${SAL_SRC}/common/Win32PathService.cpp"
    "${SAL_PLUGINS}/filecomp/filecomp_input_paths.cpp"
    # Shared sources (filecomp doesn't use mhandles.cpp)
    "${SAL_SHARED}/auxtools.cpp"
    "${SAL_SHARED}/actions/ThreadLifetime.cpp"
    "${SAL_SHARED}/actions/ActionConnection.cpp"
    "${SAL_SHARED}/actions/ActionEndpoint.cpp"
    "${SAL_SHARED}/actions/DialogActionWindow.cpp"
    "${SAL_PLUGINS}/filecomp/command_actions.cpp"
    "${SAL_PLUGINS}/filecomp/viewer_actions.cpp"
    "${SAL_PLUGINS}/filecomp/dialog_actions.cpp"
    "${SAL_PLUGINS}/filecomp/encoding_actions.cpp"
    "${SAL_SHARED}/actions/StableActionId.cpp"
    "${SAL_SHARED}/actions/DynamicActionPublisher.cpp"
    "${SAL_SHARED}/dbg.cpp"
    "${SAL_SHARED}/plugindarkmode.cpp"
    "${SAL_SRC}/combo_dark_paint.cpp"
    "${SAL_SRC}/button_dark_paint.cpp"
    "${SAL_SHARED}/winliblt.cpp"
    "${SAL_SHARED}/plugcore/messages.cpp"
    "${SAL_SHARED}/plugcore/str.cpp"
    "${SAL_SHARED}/plugcore/utilaux.cpp"
    "${SAL_SHARED}/plugcore/utilbase.cpp"
    # Plugin sources
    "${SAL_PLUGINS}/filecomp/controls.cpp"
    "${SAL_PLUGINS}/filecomp/cwbase.cpp"
    "${SAL_PLUGINS}/filecomp/cwoptim.cpp"
    "${SAL_PLUGINS}/filecomp/cwstrict.cpp"
    "${SAL_PLUGINS}/filecomp/dialogs.cpp"
    "${SAL_PLUGINS}/filecomp/dialogs_colors_page.cpp"
    "${SAL_PLUGINS}/filecomp/dialogs_advanced_options.cpp"
    "${SAL_PLUGINS}/filecomp/dialogs_general_page.cpp"
    "${SAL_PLUGINS}/filecomp/dlg_com.cpp"
    "${SAL_PLUGINS}/filecomp/filecache.cpp"
    "${SAL_PLUGINS}/filecomp/filecomp.cpp"
    "${SAL_PLUGINS}/filecomp/filemap.cpp"
    "${SAL_PLUGINS}/filecomp/mainwnd.cpp"
    "${SAL_PLUGINS}/filecomp/mtxtout.cpp"
    "${SAL_PLUGINS}/filecomp/precomp.cpp"
    "${SAL_PLUGINS}/filecomp/remote.cpp"
    "${SAL_PLUGINS}/filecomp/textio.cpp"
    "${SAL_PLUGINS}/filecomp/viewtext.cpp"
    "${SAL_PLUGINS}/filecomp/viewwnd.cpp"
    "${SAL_PLUGINS}/filecomp/view_wrap.cpp"
    "${SAL_PLUGINS}/filecomp/view_window_text.cpp"
    "${SAL_PLUGINS}/filecomp/view_window_hex.cpp"
    "${SAL_PLUGINS}/filecomp/worker.cpp"
    "${SAL_PLUGINS}/filecomp/worker_binary_compare.cpp"
    "${SAL_PLUGINS}/filecomp/xunicode.cpp"
  RC "${SAL_PLUGINS}/filecomp/filecomp.rc"
  DEF "${SAL_PLUGINS}/filecomp/filecomp.def"
  INCLUDES "${SAL_SHARED}/plugcore"
  DEFINES ENABLE_PROPERTYDIALOG
  LIBS shlwapi bcrypt
  NO_SHARED
)

# Remote file comparison helper executable
add_subdirectory(fcremote)
