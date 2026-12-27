// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtMainClient.h"
#include "QtPanelTabStrip.h"
#include "QtFolderTreePane.h"
#include "common/PathDisplayUtils.h"
#include "common/clipboard/ClipboardPasteService.h"
#include "common/ui/MenuItemColumns.h"
#include "QtMainClientInternal.h"
#include "find/QtFindWindow.h"
#include "../platform/QtPlatformServices.h"
#include "../platform/QtPluginHost.h"
#include "QtPanelIcons.h"
#include "../dialogs/QtMessageBox.h"
#include "../controls/QtFileDialogColumns.h"
#include <QDateTime>
#include <QFileInfo>
#include <QTimer>
#include <QEventLoop>
#include "common/text/WindowsAnsiCodePages.h"
#ifdef _WIN32
#include "common/SalCodePage.h"
#endif
#include "common/lang/LanguageCatalog.h"
#include "common/ui/WaitWindowLayout.h"
#include "common/ui/NameDisplayText.h"
#include "common/ui/DialogPalette.h"
#include "../dialogs/QtWaitWindow.h"
#include "../dialogs/QtSelectMaskDialog.h"
#include "../dialogs/QtFilterDialog.h"
#include "../dialogs/QtChangeDirDialog.h"
#include "../dialogs/QtCompareArgsDialog.h"
#include "../platform/QtShellIcons.h"
#include "common/IEnvironment.h"
#include "common/PaneFilterSetting.h"
#include "../dialogs/QtSelectionDialogs.h"
#include "../dialogs/QtQuickRenameDialog.h"
#include "../dialogs/QtCreateDirectoryDialog.h"
#include "../dialogs/QtEditNewFileDialog.h"
#include "common/EditNewFileName.h"
#include "common/ShellUndoPolicy.h"
#include "common/ui/SizeResultsText.h"
#include "../dialogs/QtChangeCaseDialog.h"
#include "../dialogs/QtConvertDialog.h"
#include "../dialogs/QtPackDialogs.h"
#include "common/PackNames.h"
#include "../dialogs/QtDriveInfoDialog.h"
#include "../dialogs/QtCompareDirsDialog.h"
#include "common/ArchiveEditStamps.h"
#include "../dialogs/QtArchiveUpdateDialog.h"
#include "../dialogs/QtFileListDialog.h"
#include "common/FileListTextEncoding.h"
#include "common/PathFullName.h"
#include "common/PaneCompareDirs.h"
#include "../dialogs/QtChangeAttrDialog.h"
#include "common/PaneChangeAttrs.h"
#include "common/ChangeAttrsMapping.h"
#include "common/PaneChangeCase.h"
#include "common/PaneConvert.h"
#include "common/PaneEmailFiles.h"
#include "../dialogs/QtSallyMessageBox.h"
#include "../dialogs/QtPrompt.h"
#include "../dialogs/QtCopyMoveDialog.h"
#include "common/NewDirectory.h"
#include "common/PaneDelete.h"
#include "common/PaneCopy.h"
#include "common/PaneCopyChecks.h"
#include "common/PaneFileCopy.h"
#include "common/OperationExecution.h"
#include "common/ui/CommandRecord.h"
#include "common/PaneCountSize.h"
#include "lang/lang.rh"
#include "common/text/PluralExpander.h"
#include "../dialogs/QtOverwriteDialog.h"
#include "../dialogs/QtFileErrorDialog.h"
#include "../dialogs/QtSizeResultsDialog.h"
#include "../dialogs/QtSpeedLimitDialog.h"
#include "../dialogs/QtExitingDialog.h"
#include "../dialogs/QtProgressDialog.h"
#include "common/SpeedMeter.h"
#include "common/SpeedLimit.h"
#include "common/ui/ProgressDialogText.h"
#include "../platform/QtCommandShells.h"
#include "common/WindowsTerminalCatalog.h"
#include "resource.rh2"
#include "common/QuickRenameFlow.h"
#include <QEventLoop>
#include <QDrag>
#include <QFile>
#include <QDropEvent>
#include <QFileInfo>
#include <QCursor>
#include <QContextMenuEvent>
#include "common/PaneDragDrop.h"
#include "common/text/MaskGroup.h"
#include "common/ViewerAssociations.h"
#include "../viewer/QtViewerWindow.h"
#include "../app/QtMainMenuPopups.h"
#include "common/ConfigViewer.h"
#include "common/PaneFocus.h"
#include "common/CommandLineEdit.h"
#include "texts.rh2"
#include "QtMenuPopup.h"
#include "QtRightClick.h"
#include "common/ui/MainToolBarButtons.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <set>
#include <thread>
#include <QPointer>
#include <QColor>
#include <QEvent>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMouseEvent>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QPainter>
#include <QProcess>
#include <QShortcut>
#include <QTemporaryFile>
#include <QTimer>
#include <QWindow>
#include <QClipboard>
#include <QMimeData>
#include <QGuiApplication>
#include <QStyleHints>
#include <QElapsedTimer>
#include <QUrl>

#include "common/PackerConfig.h"
#include "common/ui/DriveBarSpec.h"

#include <algorithm>
#include <cwctype>

namespace sally::qt
{
namespace
{
std::wstring FormatPathError(const std::wstring& format, const std::wstring& path, const std::wstring& error)
{
    std::wstring out;
    int arg = 0;
    for (size_t i = 0; i < format.size(); i++)
    {
        if (format[i] == L'%' && i + 1 < format.size() && format[i + 1] == L's' && arg < 2)
        {
            out += arg++ == 0 ? path : error;
            i++;
        }
        else
            out += format[i];
    }
    return out;
}
}

void QtMainClient::UncToClipboard(const std::wstring& full, QWidget* owner)
{
    if (NativePathFlavor() == PathFlavor::Windows && full.size() >= 2 && full[0] == L'\\' && full[1] == L'\\')
    {
        QGuiApplication::clipboard()->setText(QString::fromStdWString(full));
        return;
    }
    QtMessageBox::Start(Text(IDS_INFOTITLE), PaneFormatOne(Text(IDS_CANNOT_CREATE_UNC_NAME), full), QtSystemIcon::Asterisk,
                        QtControls(), owner);
}

void QtMainClient::CopyNameToClipboard(int panel, NameToClipboard mode)
{
    if (listers_[panel] == nullptr || livePaths_[panel].empty() || LinkedListingUnavailable(panel))
        return;
    constexpr PathFlavor flavor = NativePathFlavor();
    auto* owner = panel ? right_ : left_;
    std::wstring name, full;
    if (owner->TabStrip()->tabs.ActiveTab().Role == tabs::TabRole::Tree)
    {
        const auto item = TreeActionSubject(panel, CM_CLIPCOPYNAME);
        if (!item)
            return;
        name = item->root ? item->path : ShownName(item->name, true);
        full = mode == NameToClipboard::Path || item->root ? item->path : PathJoin(flavor, item->parent, name);
    }
    else if (mode == NameToClipboard::Path)
        full = livePaths_[panel];
    else
    {
        const auto* box = owner->ItemsBox();
        const int caret = box->Caret();
        if (caret < 0 || caret >= box->Model().RowCount() || box->Model().Row(caret).kind == PaneRowKind::UpDir)
            return;
        name = ShownName(box->Model().Row(caret).name, box->Model().Row(caret).kind != PaneRowKind::File);
        full = PathJoin(flavor, livePaths_[panel], name);
    }
    if (mode == NameToClipboard::Unc)
    {
        UncToClipboard(full, window());
        return;
    }
    QGuiApplication::clipboard()->setText(QString::fromStdWString(NameEscapedBytesReplaced(mode == NameToClipboard::Name ? name : full)));
}

namespace
{
constexpr const char* SallyFilesFormat = "application/x-sally-files";
constexpr const char* GnomeFilesFormat = "x-special/gnome-copied-files";
constexpr const char* KdeCutFormat = "application/x-kde-cutselection";
#if defined(_WIN32)
constexpr const char* DropEffectFormat = "application/x-qt-windows-mime;value=\"Preferred DropEffect\"";
#endif
}

std::vector<std::wstring> ClipboardFiles(const QMimeData* data, bool* cut)
{
    std::vector<std::wstring> paths;
    if (cut != nullptr)
        *cut = false;
    if (data == nullptr || !data->hasUrls())
        return paths;
    for (const QUrl& url : data->urls())
        if (auto path = QtLocalPathFromUrl(url); !path.empty())
            paths.push_back(std::move(path));
    if (cut != nullptr)
    {
        const QByteArray gnome = data->data(GnomeFilesFormat);
        *cut = gnome.startsWith("cut") || data->data(KdeCutFormat) == "1";
#if defined(_WIN32)
        const QByteArray effect = data->data(DropEffectFormat);
        if (effect.size() >= 4)
            *cut = (static_cast<unsigned char>(effect[0]) & 2) != 0 && (static_cast<unsigned char>(effect[0]) & 1) == 0;
#endif
    }
    return paths;
}

std::optional<QtMainClient::PasteSelection> QtMainClient::ClipboardSelection(int panel) const
{
    const QMimeData* data = QGuiApplication::clipboard()->mimeData();
    PasteSelection selection;
    selection.paths = ClipboardFiles(data, &selection.move);
    if (selection.paths.empty())
        return std::nullopt;
    if (!archive_[panel] && !pluginFs_[panel])
        return selection;

    if (selection.paths.size() != static_cast<size_t>(data->urls().size()))
        return std::nullopt;
    bool copy = !selection.move, move = selection.move;
#if defined(_WIN32)
    const QByteArray preferred = data->data(DropEffectFormat);
    copy = preferred.size() < 4 || (preferred[0] & 1) != 0;
    move = preferred.size() < 4 || (preferred[0] & 2) != 0;
#endif
    size_t plugin = 0;
    auto* host = PluginHost();
    const bool edit = archive_[panel] && host && FindArchiver(archive_[panel]->file, plugin) &&
                      host->ArchiverEdits(plugin, archive_[panel]->file);
    const auto services = pluginFs_[panel] ? pluginFs_[panel]->services : 0;
    const auto effect = sally::clipboard::ProviderPasteEffect(copy, move, edit || (services & PaneFsCopyTo), edit || (services & PaneFsMoveTo));
    if (!effect)
        return std::nullopt;
    selection.move = *effect == sally::clipboard::ClipboardFileEffect::Move;
    if (!SplitSources(selection))
        return std::nullopt;
    return selection;
}

bool QtMainClient::SplitSources(PasteSelection& selection)
{
    constexpr PathFlavor flavor = NativePathFlavor();
    for (auto& path : selection.paths)
    {
        const auto parent = PathParent(flavor, path);
        if (!parent || parent->empty() || (!selection.source.empty() && !QtPlatformPathsEqual(selection.source, *parent)))
            return false;
        selection.source = *parent;
        path = PathLeaf(flavor, path);
        if (path.empty() || path == L"." || path == L"..")
            return false;
    }
    return !selection.paths.empty();
}

std::wstring QtMainClient::PasteMenuLabel(const std::wstring& label) const
{
    if (ClipboardSelection(ActivePanel()) || QGuiApplication::clipboard()->text().isEmpty())
        return label;
    return DecorateMenuAction(label, Text(IDS_PASTE_CHANGE_DIRECTORY));
}

void QtMainClient::ClipboardCopy(int panel, bool cut)
{
    if (listers_[panel] == nullptr || livePaths_[panel].empty() || LinkedListingUnavailable(panel))
        return;
    auto* owner = panel ? right_ : left_;
    auto parent = livePaths_[panel];
    std::vector<std::wstring> names;
    if (owner->TabStrip()->tabs.ActiveTab().Role == tabs::TabRole::Tree)
    {
        const auto item = TreeActionSubject(panel, cut ? CM_CLIPCUT : CM_CLIPCOPY);
        if (!item)
            return;
        parent = item->parent;
        names.push_back(item->name);
    }
    else
    {
        const auto* box = owner->ItemsBox();
        const auto& model = box->Model();
        for (int i = 0; i < model.RowCount(); i++)
            if (box->Selected(i) && model.Row(i).kind != PaneRowKind::UpDir)
                names.push_back(model.Row(i).name);
        if (names.empty())
        {
            const int caret = box->Caret();
            if (caret < 0 || caret >= model.RowCount() || model.Row(caret).kind == PaneRowKind::UpDir)
                return;
            names.push_back(model.Row(caret).name);
        }
        StoreOldSelection(panel);
    }
    workDirectories_.Worked(panel);
    std::vector<std::wstring> paths;
    for (const std::wstring& name : names)
        paths.push_back(name.empty() ? parent : PathJoin(NativePathFlavor(), parent, name));
    cutFolder_ = cut ? parent : std::wstring();
    cutNames_ = cut ? names : std::vector<std::wstring>();
    FilesToClipboard(paths, cut);
}

void QtMainClient::FilesToClipboard(const std::vector<std::wstring>& paths, bool cut)
{
    QByteArray uriList;
    QByteArray gnome(cut ? "cut" : "copy");
    QString text;
    for (const std::wstring& path : paths)
    {
        const auto uri = QtLocalFileUri(path);
        uriList += uri + "\r\n";
        gnome += "\n" + uri;
        text += QString::fromStdWString(NameEscapedBytesReplaced(path)) + "\n";
    }
    auto* data = new QMimeData;
    data->setData("text/uri-list", uriList);
    static unsigned serial = 0;
    clipboardToken_ = std::to_string(QCoreApplication::applicationPid()) + ":" + std::to_string(++serial);
    data->setData(SallyFilesFormat, QByteArray::fromStdString(clipboardToken_));
#if defined(_WIN32)
    const char effect[4] = {static_cast<char>(cut ? 2 : 1), 0, 0, 0};
    data->setData(DropEffectFormat, QByteArray(effect, 4));
#else
    data->setData(GnomeFilesFormat, gnome);
    if (cut)
        data->setData(KdeCutFormat, "1");
    data->setText(text);
#endif
    QGuiApplication::clipboard()->setMimeData(data);
    ApplyCutMarks();
}

void QtMainClient::ApplyCutMarks()
{
    for (int side = 0; side < 2; side++)
    {
        const bool there = !cutFolder_.empty() && listers_[side] != nullptr && QtPlatformPathsEqual(livePaths_[side], cutFolder_);
        (side == 0 ? left_ : right_)->ItemsBox()->SetCutNames(there ? cutNames_ : std::vector<std::wstring>());
    }
}

void QtMainClient::ClipboardChanged()
{
    if (cutFolder_.empty())
        return;
    const QMimeData* data = QGuiApplication::clipboard()->mimeData();
    if (data != nullptr && data->data(SallyFilesFormat).toStdString() == clipboardToken_)
        return;
    cutFolder_.clear();
    cutNames_.clear();
    ApplyCutMarks();
}

void QtMainClient::ClipboardPaste(int panel, const std::wstring& folder)
{
    if (listers_[panel] == nullptr || livePaths_[panel].empty())
        return;
    workDirectories_.Worked(panel);
    QClipboard* clipboard = QGuiApplication::clipboard();
    if (auto selection = ClipboardSelection(panel))
    {
        if (archive_[panel] || pluginFs_[panel])
            PasteToProvider(panel, std::move(*selection), true);
        else
            PasteFiles(panel, folder.empty() ? livePaths_[panel] : folder, selection->paths, selection->move);
        return;
    }
    std::wstring path = clipboard->text().toStdWString();
    if (path.empty())
        return;
#if defined(_WIN32)
    const ChangeDirPrepared prepared = ChangeDirPrepareText(path, PathTextServices());
#else
    SmbLocation share;
    const ChangeDirPrepared prepared = ChangeDirPrepareText(path, PathTextServices(), &share);
    if (prepared == ChangeDirPrepared::Share)
    {
        OpenNetworkShare(panel, share, path, false);
        return;
    }
#endif
    if (prepared == ChangeDirPrepared::InvalidUrl)
    {
        ShowError(IDS_ERRORCHANGINGDIR, Text(IDS_THEPATHISINVALID), {});
        return;
    }
    if (prepared == ChangeDirPrepared::Failed || path.empty())
        return;
    ChangeDirTo(panel, path, false);
}

void QtMainClient::PasteToProvider(int panel, PasteSelection selection, bool fromClipboard)
{
    if (archive_[panel])
    {
        const auto& target = *archive_[panel];
        const auto archiveKey = QtFileObjectKey(target.file);
        for (const auto& name : selection.paths)
        {
            const auto source = PathJoin(NativePathFlavor(), selection.source, name);
            if (QtPlatformPathsEqual(source, target.file) || (archiveKey && QtFileObjectKey(source) == archiveKey) ||
                QtDirectoryTargetInsideSource(source, target.file))
            {
                ShowError(IDS_PACKTITLE, Text(IDS_ERRORBUILDINGSCRIPT));
                return;
            }
        }
        CopyIntoArchive(panel, selection.paths, target.file, target.inner, selection.move, false, selection.source, PackSource::Clipboard, {});
        if (selection.move && fromClipboard)
            ClearCutClipboard();
    }
    else if (pluginFs_[panel])
    {
        Hold(panel, true);
        const auto fs = *pluginFs_[panel];
        if (selection.move && fromClipboard)
            ClearCutClipboard();
        QTimer::singleShot(0, this, [this, panel, owner = fs.owner, handle = fs.fs, path = fs.userPart, transfer = std::move(selection)]
                           {
            const auto& active = pluginFs_[panel];
            if (active && active->owner == owner && active->fs == handle && active->userPart == path)
                PasteToPluginFs(panel, transfer);
            if (!pending_[panel].active)
                Hold(panel, false); });
    }
}

void QtMainClient::PasteToPluginFs(int panel, const PasteSelection& selection)
{
    const auto fs = *pluginFs_[panel];
    auto* host = PluginHost();
    std::wstring current;
    if (!host || !host->FsCurrentPath(fs.fs, current))
    {
        ShowError(selection.move ? IDS_ERRORMOVE : IDS_ERRORCOPY, Text(IDS_ACTION_UNAVAILABLE));
        return;
    }
    int dirs = 0;
    for (const auto& name : selection.paths)
        if (QtPlatformFileSystem().DirectoryExists(PathJoin(NativePathFlavor(), selection.source, name).c_str()))
            ++dirs;
    bool cancelled = false;
    auto paste = [&](QtPluginHost::FsHandle handle)
    {
        std::wstring target = fs.fsName + L":" + current;
        return host->FsCopyOrMoveFromDiskToFs(handle, !selection.move, 3, fs.fsName, selection.source, selection.paths,
                                              static_cast<int>(selection.paths.size()) - dirs, dirs, target, cancelled);
    };
    bool handled = paste(fs.fs);
    if (!handled && !cancelled)
    {
        size_t plugin = 0;
        int index = 0;
        if (host->FindFsName(fs.fsName, plugin, index) && host->Plugins()[plugin].instance == fs.owner)
            if (auto fresh = host->OpenFs(plugin, fs.fsName, index))
            {
                handled = paste(fresh);
                host->FsClose(fresh);
            }
    }
    if (!handled && !cancelled)
        ShowError(selection.move ? IDS_ERRORMOVE : IDS_ERRORCOPY, Text(IDS_ACTION_UNAVAILABLE));
    if (pluginFs_[panel] && pluginFs_[panel]->owner == fs.owner && pluginFs_[panel]->fs == fs.fs &&
        pluginFs_[panel]->userPart == fs.userPart)
    {
        PathChange refresh;
        refresh.isRefresh = true;
        refresh.focusFirstNew = handled && !cancelled;
        ChangePluginTabPath(panel, fs.fsName, current, pluginfs::ChangePathRefresh, std::move(refresh));
    }
    RefreshPanel(1 - panel);
}

void QtMainClient::ClearCutClipboard()
{
    QGuiApplication::clipboard()->clear();
    cutFolder_.clear();
    cutNames_.clear();
    ApplyCutMarks();
}

void QtMainClient::PasteFiles(int panel, const std::wstring& folder, const std::vector<std::wstring>& paths, bool move,
                              bool fromClipboard)
{
    if (modalRename_ || build_)
        return;
    constexpr PathFlavor flavor = NativePathFlavor();
    struct Item
    {
        std::wstring source, name, target;
    };
    std::vector<Item> items;
    std::vector<std::wstring> reserved;
    IFileSystem& fs = QtPlatformFileSystem();
    const std::wstring withSlash = PathTrimTrailingSeparators(flavor, folder) + PathSeparator(flavor);
    for (const std::wstring& path : paths)
    {
        const std::wstring source = PathParent(flavor, path).value_or(std::wstring());
        const std::wstring name = PathLeaf(flavor, path);
        if (source.empty() || name.empty())
            continue;
        std::wstring target = name;
        if (QtPlatformPathsEqual(PathTrimTrailingSeparators(flavor, source), PathTrimTrailingSeparators(flavor, folder)))
        {
            if (move)
                continue;
            const std::wstring token = Text(IDS_NEWNAME_COPY);
            const DWORD attributes = fs.GetFileAttributes(path.c_str());
            const bool file = attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
            const size_t dot = file ? name.find_last_of(L'.') : std::wstring::npos;
            const std::wstring stem = dot == std::wstring::npos || dot == 0 ? name : name.substr(0, dot);
            const std::wstring extension = dot == std::wstring::npos || dot == 0 ? std::wstring() : name.substr(dot);
            bool made = false;
            for (int index = 1; index < 10000 && !made; index++)
            {
                std::wstring candidate = stem + L" - " + token;
                if (index > 1)
                    candidate += L" (" + std::to_wstring(index) + L")";
                candidate += extension;
                if (std::find(reserved.begin(), reserved.end(), candidate) == reserved.end() &&
                    fs.GetFileAttributes((withSlash + candidate).c_str()) == INVALID_FILE_ATTRIBUTES)
                {
                    target = candidate;
                    made = true;
                }
            }
            if (!made)
            {
                QtMessageBox::Start(Text(IDS_ERRORTITLE), Text(IDS_ERRORBUILDINGSCRIPT), QtSystemIcon::Hand, QtControls(), window());
                return;
            }
            reserved.push_back(target);
        }
        if (QtDirectoryTargetInsideSource(path, PathJoin(flavor, folder, target)))
        {
            QtMessageBox::Start(Text(IDS_ERRORTITLE), Text(IDS_ERRORBUILDINGSCRIPT), QtSystemIcon::Hand, QtControls(), window());
            return;
        }
        items.push_back({source, name, target});
    }
    if (move && fromClipboard)
        ClearCutClipboard();
    if (items.empty())
        return;
    auto run = std::make_shared<CopyRun>();
    run->panel = panel;
    run->move = move;
    run->targetFolder = folder;
    run->sourceFolder = items.front().source;
    if (items.size() == 1 && QtPlatformPathsEqual(livePaths_[panel], folder))
        run->nextFocus = items.front().target;
    run->typedTarget = folder;
    {
        int files = 0, dirs = 0;
        for (const Item& item : items)
        {
            const DWORD a = fs.GetFileAttributes(PathJoin(flavor, item.source, item.name).c_str());
            (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0 ? dirs : files)++;
        }
        const std::wstring what =
            items.size() == 1 ? Text(dirs == 1 ? IDS_QUESTION_DIRECTORY : IDS_QUESTION_FILE)
                              : ExpandPluralCountsW(files, dirs, Text(IDS_PLURAL_X_FILES).c_str(), Text(IDS_PLURAL_X_DIRS).c_str(),
                                                    Text(IDS_PLURAL_X_FILES_Y_DIRS).c_str());
        run->queueSubject = PaneFormatOne(Text(move ? IDS_MOVEDLGTITLE : IDS_COPYDLGTITLE), what);
        if (items.size() == 1)
            run->queueSubject = PaneFormatOne(run->queueSubject, items.front().name);
    }
    auto failure = std::make_shared<std::pair<std::wstring, DWORD>>();
    BuildPlan(
        [this, run, items, folder, failure](const PaneCopyPlanHooks& hooks) {
            for (const Item& item : items)
            {
                const bool ok =
                    run->move ? PaneMoveTreePlan(NativePathFlavor(), QtPlatformFileSystem(), item.source, {item.name}, folder, item.target,
                                                 SameVolume(item.source, folder), run->plan, failure->first, failure->second, run->options,
                                                 run->filter, hooks)
                              : PaneCopyPlan(NativePathFlavor(), QtPlatformFileSystem(), item.source, {item.name}, folder, item.target,
                                             run->plan, failure->first, failure->second, run->options, run->filter, hooks);
                if (!ok)
                    return false;
            }
            return true;
        },
        [this, run, failure](bool done, bool cancelled) {
            if (cancelled || (!done && failure->first.empty()))
                return;
            if (!done)
            {
                QtMessageBox::Start(Text(run->move ? IDS_ERRORMOVE : IDS_ERRORCOPY),
                                    PaneFormatOne(PaneFormatOne(Text(IDS_PATHERRORFORMAT), failure->first), QtPlatformErrorText(failure->second)),
                                    QtSystemIcon::Exclamation, QtControls(), window());
                return;
            }
            const PaneSelfOperation self = PaneFindSelfOperation(
                run->plan, [](const std::wstring& a, const std::wstring& b) { return QtPlatformPathsEqual(a, b); }, run->move);
            if (self != PaneSelfOperation::None)
            {
                QtMessageBox::Start(Text(IDS_ERRORTITLE), Text(IDS_ERRORBUILDINGSCRIPT), QtSystemIcon::Hand, QtControls(), window());
                return;
            }
            AskBeforeRun(run, 0);
        });
}

namespace
{
unsigned DropEffects(Qt::DropActions actions)
{
    return ((actions & Qt::CopyAction) ? PaneDropCopy : 0u) | ((actions & Qt::MoveAction) ? PaneDropMove : 0u) |
           ((actions & Qt::LinkAction) ? PaneDropLink : 0u);
}

Qt::DropAction DropAction(unsigned effect)
{
    return effect == PaneDropMove ? Qt::MoveAction : effect == PaneDropLink ? Qt::LinkAction : effect == PaneDropCopy ? Qt::CopyAction
                                                                                                                       : Qt::IgnoreAction;
}

QString DropName(unsigned effect)
{
    return effect == PaneDropMove ? QStringLiteral("move") : effect == PaneDropLink ? QStringLiteral("link")
                                   : effect == PaneDropCopy ? QStringLiteral("copy") : QStringLiteral("none");
}
}

void QtMainClient::StartDrag(int panel, Qt::MouseButton button, const std::wstring& treeFolder)
{
    if (listers_[panel] == nullptr || livePaths_[panel].empty() || dragSource_ >= 0 || modalRename_ || LinkedListingUnavailable(panel))
        return;
    if (archive_[panel] || pluginFs_[panel])
        return;
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const QtPaneModel& model = box->Model();
    std::vector<std::wstring> names;
    auto* owner = panel ? right_ : left_;
    const bool treeSource = owner->TabStrip()->tabs.ActiveTab().Role == tabs::TabRole::Tree;
    auto folder = livePaths_[panel];
    if (treeSource)
    {
        const auto subject = tree::DescribeFolderSubject(treeFolder);
        if (treeFolder.empty() || subject.root || !owner->TreePane() || !owner->TreePane()->Shows(owner->TabStrip()->tabs.ActiveTab()))
            return;
        folder = subject.parent;
        names.push_back(subject.name);
    }
    else
    {
        if (!treeFolder.empty())
            return;
        for (int i = 0; i < model.RowCount(); i++)
            if (box->Selected(i) && model.Row(i).kind != PaneRowKind::UpDir)
                names.push_back(model.Row(i).name);
        if (names.empty())
        {
            const int caret = box->Caret();
            if (caret < 0 || caret >= model.RowCount() || model.Row(caret).kind == PaneRowKind::UpDir)
                return;
            names.push_back(model.Row(caret).name);
        }
    }
    workDirectories_.Worked(panel);
    CancelPanelsUI();
    constexpr PathFlavor flavor = NativePathFlavor();
    QByteArray uriList;
    QStringList shown;
    for (const std::wstring& name : names)
    {
        const auto uri = QtLocalFileUri(PathJoin(flavor, folder, name));
        uriList += uri + "\r\n";
        shown.push_back(QString::fromLatin1(uri));
    }
    auto* data = new QMimeData;
    data->setData("text/uri-list", uriList);
    auto* drag = new QDrag(treeSource ? static_cast<QWidget*>(owner->TreePane()) : static_cast<QWidget*>(box));
    drag->setMimeData(data);
    dragSource_ = panel;
    dragButton_ = button;
    setProperty("dragUrls", shown.join(QLatin1Char('\n')));
    setProperty("dragActions", treeSource ? QStringLiteral("copy,move") : QStringLiteral("copy,move,link"));
    setProperty("dragFormats", data->formats().join(QLatin1Char('\n')));
    setProperty("dragResult", QString());
    setProperty("fileDragging", true);
    QPointer<QtMainClient> self(this);
    const Qt::DropAction done = drag->exec(Qt::CopyAction | Qt::MoveAction | (treeSource ? Qt::IgnoreAction : Qt::LinkAction), Qt::CopyAction);
    if (self == nullptr)
        return;
    dragSource_ = -1;
    dragButton_ = Qt::NoButton;
    if (!treeSource)
        box->EndDrag();
    else if (done == Qt::MoveAction && owner->TreePane())
        owner->TreePane()->FolderChanged(folder);
    QTimer::singleShot(0, this, [this]
                       { ResumeTreeFollows(); });
    if (property("dragResult").toString().isEmpty())
        setProperty("dragResult", DropName(DropEffects(done)));
    setProperty("fileDragging", false);
}

void QtMainClient::PanelDragOver(int panel, QDropEvent* event, int row, bool drop, const std::wstring* treeFolder)
{
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    auto refuse = [&] {
        box->SetDropTarget(-1);
        event->setDropAction(Qt::IgnoreAction);
        event->ignore();
        if (drop)
            setProperty("dragResult", QStringLiteral("none"));
    };
    const std::vector<std::wstring> paths = ClipboardFiles(event->mimeData(), nullptr);
    if (listers_[panel] == nullptr || livePaths_[panel].empty() || modalRename_ || build_ || paths.empty() ||
        LinkedListingUnavailable(panel) || (!treeFolder && (pending_[panel].active || !QtPlatformPathsEqual(box->Model().Generation().path, livePaths_[panel]))) ||
        (treeFolder && (treeFolder->empty() ||
                        (dragSource_ >= 0 && (archive_[dragSource_] || pluginFs_[dragSource_])))))
    {
        refuse();
        return;
    }
    if (!treeFolder && (archive_[panel] || pluginFs_[panel]))
    {
        ProviderDragOver(panel, event, paths, drop);
        return;
    }
    const bool own = event->source() != nullptr && dragSource_ >= 0;
    const bool rightButton = own && dragButton_ == Qt::RightButton;
    const Qt::KeyboardModifiers keys = event->modifiers();
    const bool ctrl = (keys & Qt::ControlModifier) != 0, shift = (keys & Qt::ShiftModifier) != 0, alt = (keys & Qt::AltModifier) != 0;
    const QtPaneModel& model = box->Model();
    PaneDropRow facts;
    if (row >= 0 && row < model.RowCount())
    {
        facts.index = row;
        facts.upDir = model.Row(row).kind == PaneRowKind::UpDir;
        facts.directory = model.Row(row).kind != PaneRowKind::File;
        facts.selected = box->Selected(row);
    }
    const auto allowed = DropEffects(event->possibleActions());
    const PaneDropPlace place = treeFolder ? PaneDropPlace{PaneDropFolder::Current, -1, allowed & (PaneDropCopy | PaneDropMove)} : PaneDropPlaceAt(facts, own && dragSource_ == panel, box->SelectedCount(), box->Caret(), rightButton, ctrl || shift || alt, allowed);
    constexpr PathFlavor flavor = NativePathFlavor();
    std::wstring folder = treeFolder ? *treeFolder : livePaths_[panel];
    if (place.folder == PaneDropFolder::Child)
        folder = PathJoin(flavor, livePaths_[panel], model.Row(row).name);
    else if (place.folder == PaneDropFolder::Parent)
        folder = PathParent(flavor, livePaths_[panel]).value_or(std::wstring());
    const bool treeDrag = treeFolder || (own && (dragSource_ ? right_ : left_)->TabStrip()->tabs.ActiveTab().Role == tabs::TabRole::Tree);
    const auto descendant = [&](const std::wstring& path)
    {
        for (auto here = folder; !here.empty(); here = PathParent(flavor, here).value_or(std::wstring()))
            if (QtPlatformPathsEqual(here, path))
                return true;
        return drop && QtDirectoryTargetInsideSource(path, folder);
    };
    if (place.folder == PaneDropFolder::Refused || folder.empty() || (treeDrag && std::any_of(paths.begin(), paths.end(), descendant)))
    {
        refuse();
        return;
    }
    const bool same = SameVolume(PathParent(flavor, paths.front()).value_or(paths.front()), folder);
    const unsigned effect = PaneDropEffect(place.allowed, ctrl, shift, alt, same);
    if (effect == PaneDropNone)
    {
        refuse();
        return;
    }
    box->SetDropTarget(place.marker);
    event->setDropAction(DropAction(effect));
    event->accept();
    if (!drop)
        return;
    QPointer<QtMainClient> self(this);
    if (rightButton || configConfirmations_.dragDrop)
    {
        setProperty("dragResult", QStringLiteral("ask"));
        const unsigned allowed = place.allowed;
        const QPoint at = QCursor::pos();
        std::vector<QtMenuPopupRow> rows;
        for (const PaneDropMenuRow& r : PaneDropMenuRows(allowed, effect))
        {
            QtMenuPopupRow row;
            row.separator = r.choice == PaneDropChoice::Separator;
            const std::uint32_t text = r.choice == PaneDropChoice::Move     ? IDS_DROPMOVE
                                       : r.choice == PaneDropChoice::Copy   ? IDS_DROPCOPY
                                       : r.choice == PaneDropChoice::Link   ? IDS_DROPLINK
                                       : r.choice == PaneDropChoice::Finish ? IDS_DROPUNKNOWN
                                                                            : IDS_DROPCANCEL;
            if (!row.separator)
                row.text = self->Text(text);
            row.id = r.choice == PaneDropChoice::Move ? 1 : r.choice == PaneDropChoice::Copy ? 2
                                                        : r.choice == PaneDropChoice::Link   ? 3
                                                        : r.choice == PaneDropChoice::Finish ? 4
                                                        : r.choice == PaneDropChoice::Cancel ? 5
                                                                                             : 0;
            row.isDefault = r.isDefault;
            rows.push_back(row);
        }
        if (!own)
        {
            if (!openDropMenu_)
                return refuse();
            QEventLoop loop;
            unsigned choice = 0;
            bool resolved = false;
            connect(this, &QObject::destroyed, &loop, &QEventLoop::quit);
            openDropMenu_(rows, QRect(at, QSize(0, 0)), false, [guard = QPointer<QEventLoop>(&loop), &choice, &resolved](unsigned id)
                          {
                if (guard) { choice = id; resolved = true; guard->quit(); } });
            if (!resolved && self)
                loop.exec(QEventLoop::DialogExec);
            if (!self || choice < 1 || choice > 3)
            {
                event->setDropAction(Qt::IgnoreAction);
                event->ignore();
                if (self)
                    setProperty("dragResult", QStringLiteral("none"));
                return;
            }
            const auto chosen = choice == 1 ? PaneDropMove : choice == 2 ? PaneDropCopy
                                                                         : PaneDropLink;
            event->setDropAction(DropAction(chosen));
            setProperty("dragResult", DropName(chosen));
            QTimer::singleShot(0, this, [this, panel, folder, paths, chosen]
                               { PanelDrop(panel, folder, paths, chosen); });
            return;
        }
        QTimer::singleShot(0, this, [self, panel, folder, paths, at, rows = std::move(rows)]
                           {
            if (self == nullptr || !self->openMenu_)
                return;
            self->openMenu_(rows, at, [self, panel, folder, paths](unsigned id) {
                if (self == nullptr || id < 1 || id > 3)
                    return;
                self->PanelDrop(panel, folder, paths, id == 1 ? PaneDropMove : id == 2 ? PaneDropCopy : PaneDropLink);
            }); });
        return;
    }
    setProperty("dragResult", DropName(effect));
    QTimer::singleShot(0, this, [self, panel, folder, paths, effect] {
        if (self != nullptr)
            self->PanelDrop(panel, folder, paths, effect);
    });
}

void QtMainClient::ProviderDragOver(int panel, QDropEvent* event, const std::vector<std::wstring>& paths, bool drop)
{
    (panel == 0 ? left_ : right_)->ItemsBox()->SetDropTarget(-1);
    PasteSelection selection;
    selection.paths = paths;
    unsigned offered = 0;
    if (archive_[panel])
    {
        size_t plugin = 0;
        QtPluginHost* host = PluginHost();
        if (host != nullptr && FindArchiver(archive_[panel]->file, plugin) && host->ArchiverEdits(plugin, archive_[panel]->file))
            offered = PaneDropCopy | PaneDropMove;
    }
    else
        offered = ((pluginFs_[panel]->services & PaneFsCopyTo) != 0 ? PaneDropCopy : 0u) |
                  ((pluginFs_[panel]->services & PaneFsMoveTo) != 0 ? PaneDropMove : 0u);
    offered &= DropEffects(event->possibleActions());
    if (offered == 0 || !SplitSources(selection))
    {
        event->setDropAction(Qt::IgnoreAction);
        event->ignore();
        if (drop)
            setProperty("dragResult", QStringLiteral("none"));
        return;
    }
    const bool shift = (event->modifiers() & Qt::ShiftModifier) != 0;
    const unsigned effect = (offered & PaneDropMove) != 0 && (shift || (offered & PaneDropCopy) == 0) ? PaneDropMove : PaneDropCopy;
    selection.move = effect == PaneDropMove;
    event->setDropAction(DropAction(effect));
    event->accept();
    if (!drop)
        return;
    setProperty("dragResult", DropName(effect));
    QTimer::singleShot(0, this, [this, panel, path = livePaths_[panel], selection = std::move(selection)] {
        if (livePaths_[panel] != path || (!archive_[panel] && !pluginFs_[panel]))
            return;
        window()->activateWindow();
        if ((panel == 0) != LeftActive())
            FocusPanel(panel == 0);
        PasteToProvider(panel, selection, false);
    });
}

void QtMainClient::PanelDrop(int panel, std::wstring folder, std::vector<std::wstring> paths, unsigned effect)
{
    if (listers_[panel] == nullptr)
        return;
    window()->activateWindow();
    if ((panel == 0) != LeftActive())
        FocusPanel(panel == 0);
    if (effect == PaneDropLink)
        MakeLinks(panel, folder, paths);
    else
        PasteFiles(panel, folder, paths, effect == PaneDropMove, false);
}

void QtMainClient::MakeLinks(int panel, const std::wstring& folder, const std::vector<std::wstring>& paths)
{
    constexpr PathFlavor flavor = NativePathFlavor();
    IFileSystem& fs = QtPlatformFileSystem();
    std::wstring last;
    for (const std::wstring& path : paths)
    {
        const std::wstring name = PathLeaf(flavor, path);
        if (name.empty())
            continue;
#if defined(_WIN32)
        const std::wstring stem = name, extension = L".lnk";
#else
        const size_t dot = name.find_last_of(L'.');
        const DWORD attributes = fs.GetFileAttributes(path.c_str());
        const bool file = attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
        const bool split = file && dot != std::wstring::npos && dot != 0;
        const std::wstring stem = split ? name.substr(0, dot) : name, extension = split ? name.substr(dot) : std::wstring();
#endif
        std::wstring target;
        for (int n = 1; n < 10000 && target.empty(); n++)
        {
            const std::wstring candidate = stem + (n > 1 ? L" (" + std::to_wstring(n) + L")" : std::wstring()) + extension;
            const std::wstring full = PathJoin(flavor, folder, candidate);
            if (fs.GetFileAttributes(full.c_str()) == INVALID_FILE_ATTRIBUTES && !QFileInfo(QString::fromStdWString(full)).isSymLink())
                target = full;
        }
        QFile source(QString::fromStdWString(path));
        if (target.empty() || !source.link(QString::fromStdWString(target)))
        {
            QtMessageBox::Start(Text(IDS_ERRORTITLE), PaneFormatOne(Text(IDS_PATHERRORFORMAT), path) + L"\n" + source.errorString().toStdWString(),
                                QtSystemIcon::Exclamation, QtControls(), window());
            break;
        }
        last = PathLeaf(flavor, target);
    }
    if (!last.empty() && paths.size() == 1 && QtPlatformPathsEqual(livePaths_[panel], folder))
        (panel == 0 ? left_ : right_)->ItemsBox()->SetNextFocusName(last);
    for (int side = 0; side < 2; side++)
        if (listers_[side] != nullptr && QtPlatformPathsEqual(livePaths_[side], folder))
            RefreshPanel(side);
}

bool QtMainClient::DirectoryLineDrop(int panel, const QMimeData* data, bool drop)
{
    if (data == nullptr || listers_[panel] == nullptr || modalRename_)
        return false;
    const std::vector<std::wstring> paths = ClipboardFiles(data, nullptr);
    std::wstring path;
    bool typed = false;
    if (data->hasText() && !data->hasUrls())
    {
        path = data->text().toStdWString();
        typed = true;
    }
    else if (paths.size() == 1)
    {
        const DWORD attributes = QtPlatformFileSystem().GetFileAttributes(paths.front().c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
            return false;
        path = paths.front();
    }
    if (path.empty())
        return false;
    if (!drop)
        return true;
    workDirectories_.Worked(panel);
    if (typed)
    {
#if defined(_WIN32)
        const ChangeDirPrepared prepared = ChangeDirPrepareText(path, PathTextServices());
#else
        SmbLocation share;
        const ChangeDirPrepared prepared = ChangeDirPrepareText(path, PathTextServices(), &share);
        if (prepared == ChangeDirPrepared::Share)
        {
            QTimer::singleShot(0, this, [this, panel, share, path] { OpenNetworkShare(panel, share, path, false); });
            return true;
        }
#endif
        if (prepared == ChangeDirPrepared::InvalidUrl)
        {
            ShowError(IDS_ERRORCHANGINGDIR, Text(IDS_THEPATHISINVALID), {});
            return true;
        }
        if (prepared == ChangeDirPrepared::Failed || path.empty())
            return true;
    }
    QPointer<QtMainClient> self(this);
    QTimer::singleShot(0, this, [self, panel, path, typed] {
        if (self != nullptr)
            self->ChangeDirTo(panel, path, typed);
    });
    return true;
}

bool QtMainClient::CommandLineDrop(const QMimeData* data, bool alt, std::wstring& text)
{
    if (data == nullptr)
        return false;
    const std::vector<std::wstring> paths = ClipboardFiles(data, nullptr);
    if (data->hasText() && !data->hasUrls())
        text = data->text().toStdWString();
    else if (paths.size() == 1)
        text = paths.front();
    else
        return false;
    constexpr PathFlavor flavor = NativePathFlavor();
    if (!data->hasText() || data->hasUrls())
    {
        const std::wstring trimmed = PathTrimTrailingSeparators(flavor, text);
        if (!trimmed.empty())
            text = trimmed;
    }
    if (alt && text.size() > 2)
    {
        std::wstring buff = text;
        if (buff.back() == PathSeparator(flavor))
            buff.pop_back();
        const size_t slash = buff.find_last_of(PathSeparator(flavor));
        if (slash != std::wstring::npos)
            text = buff.substr(slash + 1);
    }
    if (!data->hasText() || data->hasUrls())
        text = CommandLineFileArgument(flavor, text);
    return !text.empty();
}

void QtMainClient::TreeContextMenu(int panel, const QPoint& global)
{
    if (!openMenu_ || modalRename_)
        return;
    CancelPanelsUI();
    if (panel != ActivePanel())
        return;
    const auto subject = TreeActionSubject(panel, CM_CONTEXTMENU);
    if (!subject)
        return;
#ifdef _WIN32
    TreeShellMenu(panel, *subject, global);
#else
    const bool pasteable = ClipboardSelection(panel).has_value();
    std::vector<QtMenuPopupRow> rows;
    auto add = [&](std::uint32_t textId, unsigned id, int image, bool on) {
        QtMenuPopupRow row;
        row.text = Text(textId);
        row.id = id;
        row.imageIndex = image;
        row.unavailable = !on;
        rows.push_back(row);
    };
    auto command = [&](std::uint32_t textId, unsigned id, int image) { add(textId, id, image, NavigationCommandEnabled(id, true)); };
    auto separator = [&rows] {
        QtMenuPopupRow row;
        row.separator = true;
        rows.push_back(row);
    };
    command(IDS_ARCHIVEMENU_COPY, CM_COPYFILES, IDX_TB_COPY);
    command(IDS_ARCHIVEMENU_DELETE, CM_DELETEFILES, IDX_TB_DELETE);
    separator();
    command(IDS_MENU_EDIT_CUT, CM_CLIPCUT, IDX_TB_CLIPBOARDCUT);
    command(IDS_ARCHIVEMENU_CLIPCOPY, CM_CLIPCOPY, IDX_TB_CLIPBOARDCOPY);
    separator();
    command(IDS_MENU_FILES_RENAME, CM_RENAMEFILE, IDX_TB_QUICKRENAME);
    separator();
    command(IDS_MENU_FILES_PROPERTIES, CM_PROPERTIES, IDX_TB_PROPERTIES);
    separator();
    add(IDS_TREE_ACTION_EXPAND, CM_PANEL_TREE_EXPAND, -1, true);
    add(IDS_TREE_ACTION_COLLAPSE, CM_PANEL_TREE_COLLAPSE, -1, true);
    add(IDS_TBTT_SORTBYNAME, CM_ACTIVENAME, -1, true);
    add(IDS_TBTT_SORTBYDATE, CM_ACTIVETIME, -1, true);
    add(IDS_MENU_EDIT_PASTE, CM_CLIPPASTE, -1, pasteable);
    command(IDS_MENU_FILES_CHANGEATTR, CM_CHANGEATTR, -1);
    command(IDS_MENU_FILES_PACK, CM_PACK, -1);
    QPointer<QtMainClient> self(this);
    openMenu_(rows, global, [self, panel, subject](unsigned id) {
        if (self == nullptr || id == 0 || self->ActivePanel() != panel || !self->TreeSubjectCurrent(panel, *subject))
            return;
        if (id == CM_CLIPPASTE)
            self->ClipboardPaste(panel, subject->path);
        else
            self->NavigationCommand(id);
    });
#endif
}

void QtMainClient::ContextMenu(int panel, bool items, const QPoint& global, bool folderMenu)
{
    if (listers_[panel] == nullptr || livePaths_[panel].empty() || !openMenu_ || modalRename_)
        return;
    CancelPanelsUI();
    if (panel != ActivePanel())
        return;
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const QtPaneModel& model = box->Model();
    std::vector<int> subject;
    for (int i = 0; i < model.RowCount(); i++)
        if (box->Selected(i) && model.Row(i).kind != PaneRowKind::UpDir)
            subject.push_back(i);
    const int caret = box->Caret();
    if (items && subject.empty())
    {
        if (caret < 0 || caret >= model.RowCount() || model.Row(caret).kind == PaneRowKind::UpDir)
            return;
        subject.push_back(caret);
    }
    if (items)
        StoreOldSelection(panel);
    if (pluginFs_[panel])
    {
        const PluginFsPanel fs = *pluginFs_[panel];
        if ((fs.services & PaneFsContextMenu) == 0)
            return;
        int files = 0, dirs = 0;
        for (int i = 0; items && i < model.RowCount(); i++)
            if (box->Selected(i) && model.Row(i).kind != PaneRowKind::UpDir)
                (model.Row(i).kind == PaneRowKind::Dir ? dirs : files)++;
        const int type = items ? 0 : folderMenu ? 1 : 2;
        QTimer::singleShot(0, this, [this, panel, fs, global, type, files, dirs] {
            QtPluginHost* host = PluginHost();
            if (host != nullptr && pluginFs_[panel] && pluginFs_[panel]->fs == fs.fs)
                host->FsContextMenu(fs.fs, fs.fsName, global.x(), global.y(), type,
                                    static_cast<int>(panel == 0 ? pluginfs::PanelLeft : pluginfs::PanelRight), files, dirs);
        });
        return;
    }
#ifdef _WIN32
    if (ShellContextMenu(panel, items, folderMenu, subject, global))
        return;
#else
    (void)folderMenu;
#endif
    const PaneEnablerFacts facts = EnablerFacts();
    auto enabled = [&facts](MainMenuEnabler e) { return PaneEnablerState(e, facts).value_or(true); };
    const bool pasteable = ClipboardSelection(panel).has_value();
    const bool text = !pasteable && !QGuiApplication::clipboard()->text().isEmpty();
    std::vector<QtMenuPopupRow> rows;
    auto add = [&](std::uint32_t textId, unsigned id, int image, bool on) {
        QtMenuPopupRow row;
        row.text = Text(textId);
        row.id = id;
        row.imageIndex = image;
        row.unavailable = !on;
        rows.push_back(row);
    };
    auto separator = [&rows] {
        QtMenuPopupRow row;
        row.separator = true;
        rows.push_back(row);
    };
    std::wstring folder;
    std::wstring openWith;
    constexpr unsigned OpenWithId = 0xFFF0;
    if (items)
    {
        if (facts.onDisk && subject.size() == 1 && model.Row(subject.front()).kind == PaneRowKind::Dir)
            folder = PathJoin(NativePathFlavor(), livePaths_[panel], model.Row(subject.front()).name);
        add(IDS_ARCHIVEMENU_OPEN, CM_OPEN, -1, true);
        if (subject.size() == 1 && model.Row(subject.front()).kind == PaneRowKind::File)
        {
            openWith = model.Row(subject.front()).name;
            add(IDS_ITEMSMENU_OPENWITH, OpenWithId, -1, true);
        }
        separator();
        add(IDS_ARCHIVEMENU_VIEW, CM_VIEW, IDX_TB_VIEW, enabled(MainMenuEnabler::ViewFile));
        add(IDS_ARCHIVEMENU_VIEWWITH, CM_VIEW_WITH, -1, enabled(MainMenuEnabler::ViewFile));
        add(IDS_ARCHIVEMENU_ALT_VIEW, CM_ALTVIEW, -1, enabled(MainMenuEnabler::ViewFile));
        add(IDS_ARCHIVEMENU_EDIT, CM_EDIT, IDX_TB_EDIT, enabled(MainMenuEnabler::FileOnDiskOrArchive));
        add(IDS_ARCHIVEMENU_EDITWITH, CM_EDIT_WITH, -1, enabled(MainMenuEnabler::FileOnDiskOrArchive));
        add(IDS_ARCHIVEMENU_COPY, CM_COPYFILES, IDX_TB_COPY, enabled(MainMenuEnabler::FilesCopy));
        add(IDS_ARCHIVEMENU_DELETE, CM_DELETEFILES, IDX_TB_DELETE, enabled(MainMenuEnabler::FilesDelete));
        separator();
        add(IDS_MENU_EDIT_CUT, CM_CLIPCUT, IDX_TB_CLIPBOARDCUT, enabled(MainMenuEnabler::FilesOnDisk));
        add(IDS_ARCHIVEMENU_CLIPCOPY, CM_CLIPCOPY, IDX_TB_CLIPBOARDCOPY, enabled(MainMenuEnabler::FilesOnDiskOrArchive));
        if (!folder.empty())
            add(IDS_ARCHIVEMENU_CLIPPASTE, CM_CLIPPASTE, IDX_TB_CLIPBOARDPASTE, pasteable);
        separator();
        add(IDS_MENU_FILES_RENAME, CM_RENAMEFILE, IDX_TB_QUICKRENAME, enabled(MainMenuEnabler::QuickRename));
        separator();
        add(IDS_MENU_FILES_PROPERTIES, CM_PROPERTIES, IDX_TB_PROPERTIES, enabled(MainMenuEnabler::ShowProperties));
    }
    else
    {
        add(IDS_ARCHIVEMENU_CLIPPASTE, CM_CLIPPASTE, IDX_TB_CLIPBOARDPASTE, pasteable || text);
        if (text)
            rows.back().text = DecorateMenuAction(rows.back().text, Text(IDS_PASTE_CHANGE_DIRECTORY));
        add(IDS_MENU_EDIT_PASTELINKS, CM_CLIPPASTELINKS, -1, facts.onDisk && pasteable);
        separator();
        add(IDS_MENU_CMD_CREATEDIR, CM_CREATEDIR, IDX_TB_CREATEDIR, true);
    }
    QPointer<QtMainClient> self(this);
    openMenu_(rows, global, [self, panel, folder, openWith](unsigned id) {
        if (self == nullptr || id == 0 || self->ActivePanel() != panel)
            return;
        if (id == OpenWithId)
            self->OpenWith(panel, openWith);
        else if (id == CM_OPEN)
        {
            QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            self->NavigationKey(panel, &enter);
        }
        else if (id == CM_RENAMEFILE)
            self->QuickRename();
        else if (id == CM_CLIPPASTE && !folder.empty())
            self->ClipboardPaste(panel, folder);
        else if (id == CM_CREATEDIR)
            self->CreateDir(panel);
        else
            self->NavigationCommand(id);
    });
}

}
