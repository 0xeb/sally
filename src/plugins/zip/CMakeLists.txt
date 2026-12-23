# Plugin build definition for Sally
# Plugin: zip

sal_add_plugin(NAME zip
  SOURCES
    "${SAL_PLUGINS}/zip/command_actions.cpp"
    "${SAL_PLUGINS}/zip/dialog_actions.cpp"
    "${SAL_SHARED}/actions/ActionConnection.cpp"
    "${SAL_SHARED}/actions/ActionEndpoint.cpp"
    "${SAL_SHARED}/actions/DialogActionWindow.cpp"
    "${SAL_SHARED}/actions/ThreadLifetime.cpp"
    "${SAL_SHARED}/actions/DynamicActionPublisher.cpp"

    "${SAL_PLUGINS}/zip/favorite_settings.cpp"
    "${SAL_SHARED}/actions/StableActionId.cpp"
    # Shared sources (zip only uses dbg.cpp + plugcore/resedit.cpp)
    "${SAL_SHARED}/dbg.cpp"
    "${SAL_SHARED}/plugindarkmode.cpp"
    "${SAL_SRC}/combo_dark_paint.cpp"
    "${SAL_SRC}/button_dark_paint.cpp"
    "${SAL_SHARED}/plugcore/resedit.cpp"
    # Plugin sources
    "${SAL_PLUGINS}/zip/add.cpp"
    "${SAL_PLUGINS}/zip/zip_comment.cpp"
    "${SAL_PLUGINS}/zip/zip_archiver_operations.cpp"
    "${SAL_PLUGINS}/zip/add_del.cpp"
    "${SAL_PLUGINS}/zip/bits.cpp"
    "${SAL_PLUGINS}/zip/chicon.cpp"
    "${SAL_PLUGINS}/zip/common.cpp"
    "${SAL_PLUGINS}/zip/common2.cpp"
    "${SAL_PLUGINS}/zip/const.cpp"
    "${SAL_PLUGINS}/zip/crypt.cpp"
    "${SAL_PLUGINS}/zip/deflate.cpp"
    "${SAL_PLUGINS}/zip/del.cpp"
    "${SAL_PLUGINS}/zip/dialogs.cpp"
    "${SAL_PLUGINS}/zip/dialogs_sfx_advanced.cpp"
    "${SAL_PLUGINS}/zip/dialogs_comment_wait.cpp"
    "${SAL_PLUGINS}/zip/explode.cpp"
    "${SAL_PLUGINS}/zip/extract.cpp"
    "${SAL_PLUGINS}/zip/inflate.cpp"
    "${SAL_PLUGINS}/zip/iosfxset.cpp"
    "${SAL_PLUGINS}/zip/list.cpp"
    "${SAL_PLUGINS}/zip/main.cpp"
    "${SAL_PLUGINS}/zip/memapi.cpp"
    "${SAL_PLUGINS}/zip/precomp.cpp"
    "${SAL_PLUGINS}/zip/prevsfx.cpp"
    "${SAL_PLUGINS}/zip/repair.cpp"
    "${SAL_PLUGINS}/zip/trees.cpp"
    "${SAL_PLUGINS}/zip/unbzip2.cpp"
    "${SAL_PLUGINS}/zip/unreduce.cpp"
    "${SAL_PLUGINS}/zip/unshrink.cpp"
  RC "${SAL_PLUGINS}/zip/zip.rc"
  DEF "${SAL_PLUGINS}/zip/zip.def"
  INCLUDES "${SAL_SHARED}/plugcore"
  DEFINES ZIP_DLL
  LIBS bcrypt ole32
  NO_SHARED
)

if(WIN32 AND CMAKE_HOST_WIN32)
  include("${CMAKE_CURRENT_SOURCE_DIR}/sfx_packages.cmake")
elseif(WIN32)
  # the self-extractor stubs are built with the installed x86 MSVC tools (vswhere), which only a Windows host has: a
  # cross-build (clang-cl on Linux) makes the plugin without them
  message(STATUS "zip: SFX packages need a Windows host's x86 MSVC tools; not built in this cross-build")
endif()

