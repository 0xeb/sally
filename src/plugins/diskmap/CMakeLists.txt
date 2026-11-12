# Plugin build definition for Sally
# Plugin: diskmap

sal_add_plugin(NAME diskmap
  SOURCES
    "${SAL_PLUGINS}/diskmap/command_actions.cpp"
    "${SAL_PLUGINS}/diskmap/DiskMap/GUI.MainWindow.actions.cpp"
    "${SAL_SHARED}/actions/ActionConnection.cpp"
    "${SAL_SHARED}/actions/ActionEndpoint.cpp"
    "${SAL_SHARED}/actions/DialogActionWindow.cpp"
    "${SAL_SHARED}/actions/ThreadLifetime.cpp"
    "${SAL_SRC}/common/PanelTextPainter.cpp"
    # DiskMap core
    "${SAL_PLUGINS}/diskmap/DiskMap/GUI.CWindow.cpp"
    "${SAL_PLUGINS}/diskmap/DiskMap/GUI.MainWindow.cpp"
    "${SAL_PLUGINS}/diskmap/DiskMap/TreeMap.FileData.CZDirectory.cpp"
    "${SAL_PLUGINS}/diskmap/DiskMap/TreeMap.FileData.CZFile.cpp"
    "${SAL_PLUGINS}/diskmap/DiskMap/TreeMap.Graphics.CCushionGraphics.cpp"
    "${SAL_PLUGINS}/diskmap/DiskMap/Utils.CZLocalizer.cpp"
    # DiskMapPlugin wrapper
    "${SAL_PLUGINS}/diskmap/DiskMapPlugin/DiskMapPlugin.cpp"
    "${SAL_PLUGINS}/diskmap/DiskMapPlugin/precomp.cpp"
  RC "${SAL_PLUGINS}/diskmap/DiskMapPlugin/DiskMapPlugin.rc"
  DEF "${SAL_PLUGINS}/diskmap/DiskMapPlugin/DiskMapPlugin.def"
  INCLUDES
    "${SAL_PLUGINS}/diskmap/DiskMap"
    "${SAL_PLUGINS}/diskmap/DiskMapPlugin"
  PCH "DiskMapPlugin/precomp.h"
)

