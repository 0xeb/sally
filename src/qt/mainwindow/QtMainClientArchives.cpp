// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtMainClient.h"
#include "QtPanelTabStrip.h"
#include "common/OperationOutcome.h"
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
#include "common/UserMenuExpansion.h"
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

#include "common/ArchiveOperationController.h"

namespace sally::qt
{
namespace
{
    std::wstring ResolveArchiver(const packers::ArchiverExecutables& programs, const std::wstring& variable)
    {
        const auto path = packers::ArchiverExecutable(programs, variable);
        if (path.find(L'$') == std::wstring::npos)
            return path;
        std::wstring expanded;
        unicode::WideVarError error;
        if (!usermenu::ExpandCommandText(QtPlatformUserMenuEnvironment(), path, expanded, false, {}, error))
        {
            qWarning("Cannot expand external archiver location");
            return {};
        }
        return expanded;
    }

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

std::wstring QtMainClient::ArchiverProgram(const std::wstring& variable) const
{
    return ResolveArchiver(archivers_.executables, variable);
}

std::optional<sally::archives::ArchivePathSplit> QtMainClient::SplitArchive(const std::wstring& path) const
{
    if (!archiverHost_)
        return std::nullopt;
    constexpr PathFlavor flavor = NativePathFlavor();
    IFileSystem& fs = QtPlatformFileSystem();
    return sally::archives::SplitArchivePath(
        path, PathRootLength(flavor, path),
        [&fs](const std::wstring& prefix) {
            FileInfo info;
            const FileResult r = fs.GetFileInfo(prefix.c_str(), info);
            return r.success && (info.attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
        },
        [this](const std::wstring& prefix) { return IsArchiveName(prefix); }, flavor == PathFlavor::Windows);
}

std::wstring QtMainClient::DiskFolder(int panel) const
{
    if (archive_[panel])
    {
        const std::optional<std::wstring> folder = PathParent(NativePathFlavor(), archive_[panel]->file);
        return folder ? *folder : archive_[panel]->file;
    }
    return livePaths_[panel];
}

bool QtMainClient::FindArchiver(const std::wstring& name, size_t& plugin) const
{
    QtPluginHost* host = archiverHost_ ? archiverHost_() : nullptr;
    return host != nullptr && host->FindArchiver(name, plugin);
}

void QtMainClient::PackerError(std::uint32_t textId)
{
    QtMessageBox::Start(Text(IDS_PACKERR_TITLE), Text(textId), QtSystemIcon::Exclamation, QtControls(), window());
}

void QtMainClient::CopyOutOfArchive(int panel, const std::vector<std::wstring>& names, const std::wstring& typed)
{
    if (!archive_[panel])
        return;
    constexpr PathFlavor flavor = NativePathFlavor();
    auto again = [this, panel, typed] { CopyFiles(panel, typed, false, nullptr); };
    auto error = [this, again](std::uint32_t textId) {
        QtMessageBox::Start(Text(IDS_ERRORCOPY), Text(textId), QtSystemIcon::Exclamation, QtControls(), window(),
                            [again](int) { again(); });
    };
    const std::wstring path = ArchiveTypedPath(typed, DiskFolder(panel));
    const bool backslashAtEnd = !path.empty() && IsPathSeparator(flavor, path.back());
    const bool mustBePath = flavor == PathFlavor::Windows && path.size() == 2 && path[1] == L':';
    const std::wstring folder = PathTrimTrailingSeparators(flavor, path);
    if (folder.empty() || SplitArchive(folder))
    {
        error(IDS_UNPACK_ONLYDISK);
        return;
    }
    const DWORD attributes = QtPlatformFileSystem().GetFileAttributes(folder.c_str());
    const bool exists = attributes != INVALID_FILE_ATTRIBUTES;
    if ((exists && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0) || (!exists && !backslashAtEnd && !mustBePath))
    {
        error(IDS_UNPACK_OPMASKSNOTSUP);
        return;
    }
    const PanelArchive shown = *archive_[panel];
    auto unpack = [this, panel, names, folder, shown](const std::wstring& firstCreated) {
        QTimer::singleShot(0, this, [this, panel, names, folder, shown, firstCreated] {
            size_t plugin = 0;
            QtPluginHost* host = archiverHost_ ? archiverHost_() : nullptr;
            const bool ok = host != nullptr && FindArchiver(shown.file, plugin) &&
                            host->UnpackArchive(plugin, shown.file, *shown.tree, shown.inner, names, folder);
            if (ok)
            {
                QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
                box->ApplySelection([](bool, const std::wstring&, bool) { return false; });
            }
            else if (!firstCreated.empty())
            {
                std::wstring at = folder;
                while (at.size() >= firstCreated.size() && QtPlatformFileSystem().RemoveDirectory(at.c_str()).success)
                {
                    const std::optional<std::wstring> parent = PathParent(NativePathFlavor(), at);
                    if (!parent || at.size() == firstCreated.size())
                        break;
                    at = *parent;
                }
            }
            for (int side = 0; side < 2; side++)
                if (listers_[side] != nullptr && !archive_[side] && QtPlatformPathsEqual(livePaths_[side], folder))
                    RefreshPanel(side);
        });
    };
    if (exists)
    {
        unpack(std::wstring());
        return;
    }
    auto make = [this, folder, unpack, again] {
        NewDirectoryFailure failure;
        std::wstring firstCreated;
        if (!NewDirectoryEnsureTree(NativePathFlavor(), QtPlatformFileSystem(), folder, false, &firstCreated, &failure))
        {
            QtMessageBox::Start(Text(IDS_ERRORCOPY), PaneFormatOne(Text(IDS_CREATEDIRFAILED), failure.path), QtSystemIcon::Exclamation,
                                QtControls(), window(), [again](int) { again(); });
            return;
        }
        unpack(firstCreated);
    };
    if (!confirmCreatePath_)
    {
        make();
        return;
    }
    QtSallyMessageBoxSpec spec;
    spec.title = Text(IDS_UNPACKCOPY);
    spec.text = PaneFormatOne(Text(IDS_MOVECOPY_CREATEPATH), path);
    spec.type = SallyBoxYesNo;
    spec.escapeEnabled = true;
    spec.icon = QtSystemIcon::Question;
    spec.checkText = Text(IDS_MOVECOPY_CREATEPATH_CNFRM);
    spec.hint = true;
    const std::wstring retyped = backslashAtEnd || !mustBePath ? path : path + L"\\";
    QtSallyMessageBox::Start(*spec_.catalog, spec, QtControls(), window(),
                             [this, make, panel, retyped](int answer, bool checked) {
                                 confirmCreatePath_ = !checked;
                                 if (answer == SallyBoxIdYes)
                                     make();
                                 else
                                     CopyFiles(panel, retyped, false, nullptr);
                             },
                             [this](const QPoint& at, const std::wstring& text) {
                                 if (showHint_)
                                     showHint_(this, at, text);
                             });
}

void QtMainClient::DeleteFromArchive(int panel, const std::vector<std::wstring>& names, bool temporary)
{
    if (!archive_[panel])
        return;
    const PanelArchive shown = *archive_[panel];
    const sally::archives::ArchiveNode* folder = shown.tree->Find(shown.inner);
    if (folder == nullptr)
        return;
    auto unselect = [this, panel, names, temporary] {
        if (!temporary)
            return;
        QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
        for (int i = 0; i < box->Model().RowCount(); i++)
            if (box->Model().Row(i).name == names.front())
                box->SetRowSelected(i, false);
    };
    std::vector<std::wstring> full;
    int files = 0, dirs = 0;
    for (const auto& item : sally::archives::ArchiveSelectionWalk(*folder, names, 0, shown.tree->CaseSensitive()))
    {
        (item.directory ? dirs : files)++;
        if (item.directory && (!item.node->dirs.empty() || !item.node->files.empty()))
            full.push_back(item.name);
    }
    auto remove = [this, panel, shown, unselect](std::vector<std::wstring> kept) {
        QTimer::singleShot(0, this, [this, panel, shown, unselect, kept] {
            size_t plugin = 0;
            QtPluginHost* host = archiverHost_ ? archiverHost_() : nullptr;
            if (host == nullptr || !FindArchiver(shown.file, plugin))
                return;
            if (!host->ArchiverEdits(plugin, shown.file))
            {
                unselect();
                PackerError(IDS_PACKERR_PACKER_UNSUP);
                return;
            }
            if (kept.empty())
            {
                unselect();
                return;
            }
            if (host->DeleteFromArchive(plugin, shown.file, *shown.tree, shown.inner, kept))
            {
                QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
                box->ApplySelection([](bool, const std::wstring&, bool) { return false; });
            }
            else
                unselect();
            for (int side = 0; side < 2; side++)
                if (archive_[side] && QtPlatformPathsEqual(archive_[side]->file, shown.file))
                    RefreshPanel(side);
        });
    };
    auto ask = std::make_shared<std::function<void(size_t, std::vector<std::wstring>)>>();
    std::weak_ptr<std::function<void(size_t, std::vector<std::wstring>)>> weak = ask;
    *ask = [this, full, names, shown, remove, unselect, weak](size_t at, std::vector<std::wstring> kept) {
        if (at >= full.size() || !configConfirmations_.neDirDel)
        {
            remove(kept);
            return;
        }
        const std::wstring path = PathJoin(NativePathFlavor(), PathJoin(NativePathFlavor(), shown.file, shown.inner), full[at]);
        const auto next = weak.lock();
        QtMessageBox::Start(Text(IDS_QUESTION), PaneFormatOne(Text(IDS_NONEMPTYDIRDELCONFIRM), path), QtSystemIcon::Question,
                            QtControls(), window(),
                            [next, at, kept, name = full[at], unselect](int answer) mutable {
                                if (answer == 7)
                                    kept.erase(std::remove(kept.begin(), kept.end(), name), kept.end());
                                else if (answer != 6)
                                {
                                    unselect();
                                    return;
                                }
                                if (next != nullptr && *next)
                                    (*next)(at + 1, kept);
                            },
                            QtMessageBoxButtons::YesNoCancel);
    };
    if (!confirmFileDirDel_)
    {
        (*ask)(0, names);
        return;
    }
    const std::wstring what =
        names.size() == 1 ? Text(dirs == 1 ? IDS_QUESTION_DIRECTORY : IDS_QUESTION_FILE)
                          : ExpandPluralCountsW(files, dirs, Text(IDS_PLURAL_X_FILES).c_str(), Text(IDS_PLURAL_X_DIRS).c_str(),
                                                Text(IDS_PLURAL_X_FILES_Y_DIRS).c_str());
    std::wstring question = PaneFormatOne(Text(IDS_CONFIRM_DELETEFROMARCHIVE), what);
    if (names.size() == 1)
        question = PaneFormatOne(question, ShownName(names.front(), dirs == 1));
    QtMessageBox::Start(Text(IDS_QUESTION), question, QtSystemIcon::Question, QtControls(), window(),
                        [ask, names, unselect](int answer) {
                            if (answer == 6)
                                (*ask)(0, names);
                            else
                                unselect();
                        },
                        QtMessageBoxButtons::YesNo);
}

void QtMainClient::CopyIntoArchive(int panel, const std::vector<std::wstring>& names, const std::wstring& archiveFile,
                                   const std::wstring& inner, bool move, bool optionsGiven, const std::wstring& source, PackSource origin,
                                   tabs::PanelTabSet::DestinationIdentity destinationOwner)
{
    if (optionsGiven && configConfirmations_.copyMoveOptionsNS && spec_.catalog != nullptr)
    {
        QtSallyMessageBoxSpec box;
        box.title = Text(IDS_INFOTITLE);
        box.text = Text(IDS_MOVECOPY_OPTIONS_NOTSUPPORTED);
        box.icon = QtSystemIcon::Asterisk;
        box.checkText = Text(IDS_MOVECOPY_OPTIONS_NOTSUPPORTED_AGAIN);
        box.checked = false;
        QtSallyMessageBox::Start(*spec_.catalog, box, QtControls(), window(),
                                 [this, panel, names, archiveFile, inner, move, source, origin, destinationOwner](int, bool checked)
                                 {
                                     configConfirmations_.copyMoveOptionsNS = !checked;
                                     CopyIntoArchive(panel, names, archiveFile, inner, move, false, source, origin, destinationOwner);
                                 });
        return;
    }
    QTimer::singleShot(0, this, [this, panel, names, archiveFile, inner, move, source, origin, destinationOwner]
                       {
        size_t plugin = 0;
        QtPluginHost* host = archiverHost_ ? archiverHost_() : nullptr;
        if (host == nullptr || !FindArchiver(archiveFile, plugin))
        {
            PackerError(IDS_PACKERR_ARCNAME_UNSUP);
            return;
        }
        if (!host->ArchiverEdits(plugin, archiveFile))
        {
            PackerError(IDS_PACKERR_PACKER_UNSUP);
            return;
        }
        IFileSystem& fs = QtPlatformFileSystem();
        FileInfo info;
        const bool nullFile = fs.GetFileInfo(archiveFile.c_str(), info).success && info.size == 0;
        if (nullFile)
            fs.DeleteFile(archiveFile.c_str());
        sally::operations::OutcomeScope outcome;
        const bool ok = host->PackToArchive(plugin, archiveFile, inner, move, source, names);
        if (outcome.FullSuccess(ok))
            RecordCopyDestination(destinationOwner, {tabs::LocationKind::Archive, archiveFile, inner});
        if (!ok && nullFile)
        {
            HANDLE h = fs.CreateFileForWrite(archiveFile.c_str(), false);
            if (h != INVALID_HANDLE_VALUE)
                fs.CloseFileHandle(h);
        }
        if (ok && origin == PackSource::Panel)
        {
            QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
            box->ApplySelection([](bool, const std::wstring&, bool) { return false; });
        }
        const std::optional<std::wstring> archiveFolder = PathParent(NativePathFlavor(), archiveFile);
        for (int side = 0; side < 2; side++)
            if (ok && origin == PackSource::Clipboard && side == panel && archive_[side] &&
                QtPlatformPathsEqual(archive_[side]->file, archiveFile) && archive_[side]->inner == inner)
            {
                PathChange refresh;
                refresh.isRefresh = true;
                refresh.focusFirstNew = true;
                ChangePathToArchive(side, archiveFile, inner, refresh, false);
            }
            else if ((archive_[side] && QtPlatformPathsEqual(archive_[side]->file, archiveFile)) ||
                (!archive_[side] && listers_[side] != nullptr &&
                 ((archiveFolder && QtPlatformPathsEqual(livePaths_[side], *archiveFolder)) ||
                  (move && QtPlatformPathsEqual(livePaths_[side], source)))))
                RefreshPanel(side); });
}

namespace
{
std::wstring PackFirstDirLink(const std::wstring& folder, const std::vector<std::wstring>& names)
{
    constexpr PathFlavor flavor = NativePathFlavor();
    IFileSystem& fs = QtPlatformFileSystem();
    std::vector<std::wstring> pending;
    for (const std::wstring& name : names)
        pending.push_back(PathJoin(flavor, folder, name));
    while (!pending.empty())
    {
        const std::wstring path = pending.back();
        pending.pop_back();
        const DWORD attributes = fs.GetFileAttributes(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
            continue;
        if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
            return path;
        WIN32_FIND_DATAW data;
        const std::wstring pattern = PathJoin(flavor, path, L"*");
        HANDLE find = fs.FindFirstFile(pattern.c_str(), &data);
        if (find == INVALID_HANDLE_VALUE)
            continue;
        do
        {
            const std::wstring leaf = data.cFileName;
            if (leaf != L"." && leaf != L".." && (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
                pending.push_back(PathJoin(flavor, path, leaf));
        } while (fs.FindNextFile(find, &data));
        fs.CloseFind(find);
    }
    return std::wstring();
}
}

void QtMainClient::Pack(int panel)
{
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const QtPaneModel& model = box->Model();
    if (modalRename_ || build_ || archive_[panel] || listers_[panel] == nullptr || livePaths_[panel].empty() ||
        spec_.catalog == nullptr || QtPackDialog::Template(*spec_.catalog) == nullptr)
        return;
    constexpr PathFlavor flavor = NativePathFlavor();
    bool inTree = false;
    const auto tree = TreeItem(panel, CM_PACK, inTree);
    if (inTree && !tree)
        return;
    std::vector<int> rows;
    for (int i = 0; !inTree && i < model.RowCount(); i++)
        if (box->Selected(i) && model.Row(i).kind != PaneRowKind::UpDir)
            rows.push_back(i);
    const bool byItem = rows.empty();
    std::wstring temporary;
    if (byItem && !inTree)
    {
        const int caret = box->Caret();
        if (caret < 0 || caret >= model.RowCount() || model.Row(caret).kind == PaneRowKind::UpDir)
            return;
        rows.push_back(caret);
    }
    CancelPanelsUI();
    workDirectories_.Worked(panel);
    std::vector<std::wstring> names;
    int files = 0, dirs = 0;
    for (int row : rows)
    {
        names.push_back(model.Row(row).name);
        (model.Row(row).kind == PaneRowKind::File ? files : dirs)++;
    }
    if (tree)
    {
        names = tree->names;
        dirs = 1;
    }
    std::wstring subject, inserted;
    if (rows.size() > 1)
        subject = PaneFormatOne(Text(IDS_PACKTOARCHIVE), ExpandPluralCountsW(files, dirs, Text(IDS_PLURAL_X_FILES).c_str(),
                                                                             Text(IDS_PLURAL_X_DIRS).c_str(),
                                                                             Text(IDS_PLURAL_X_FILES_Y_DIRS).c_str()));
    else
    {
        subject = PaneFormatOne(Text(IDS_PACKTOARCHIVE), Text(dirs == 1 ? IDS_QUESTION_DIRECTORY : IDS_QUESTION_FILE));
        inserted = ShownName(names.front(), dirs == 1);
    }
    QtPluginHost* host = archiverHost_ ? archiverHost_() : nullptr;
    const std::vector<QtPluginHost::Packer> pluginPackers = host != nullptr ? host->Packers() : std::vector<QtPluginHost::Packer>();
    struct PackChoice
    {
        bool isPlugin = true;
        size_t plugin = 0;
        int customIndex = -1;
        sally::packers::PackerEntry external;
    };
    std::vector<PackChoice> choices;
    std::vector<QtPackEntry> entries;
    int configuredPreferred = -1;
    auto resolvePluginIndices = [host](int& zipIdx, int& tarIdx, int& pakIdx) {
        zipIdx = tarIdx = pakIdx = -1;
        if (host == nullptr)
            return;
        const std::vector<QtPluginRecord>& records = host->Plugins();
        for (size_t i = 0; i < records.size(); i++)
        {
            const std::wstring& dll = records[i].dll;
            const size_t slash = dll.find_last_of(L"\\/");
            std::wstring stem = slash == std::wstring::npos ? dll : dll.substr(slash + 1);
            const size_t dot = stem.rfind(L'.');
            if (dot != std::wstring::npos)
                stem.resize(dot);
            for (wchar_t& ch : stem)
                if (ch >= L'A' && ch <= L'Z')
                    ch = static_cast<wchar_t>(ch - L'A' + L'a');
            if (stem == L"zip")
                zipIdx = static_cast<int>(i);
            else if (stem == L"tar")
                tarIdx = static_cast<int>(i);
            else if (stem == L"pak")
                pakIdx = static_cast<int>(i);
        }
    };
    if (QtCustomPackers() && !QtCustomPackers()->items.empty())
    {
        int zipIdx = -1, tarIdx = -1, pakIdx = -1;
        resolvePluginIndices(zipIdx, tarIdx, pakIdx);
        sally::packers::ConvertOldEntryTypes(*QtCustomPackers(), true, zipIdx, tarIdx, pakIdx, true);
        std::vector<bool> usedPlugin(pluginPackers.size(), false);
        for (int i = 0; i < QtCustomPackers()->Count(); i++)
        {
            const sally::packers::PackerEntry& e = QtCustomPackers()->items[static_cast<size_t>(i)];
            if (e.IsExternal())
            {
                if (QtCustomPackers()->preferred == i)
                    configuredPreferred = static_cast<int>(choices.size());
                choices.push_back({false, 0, i, e});
                entries.push_back({e.title, e.ext, e.supportMove});
            }
            else if (e.type < 0)
            {
                const size_t pidx = static_cast<size_t>(-e.type - 1);
                for (size_t j = 0; j < pluginPackers.size(); j++)
                    if (pluginPackers[j].plugin == pidx)
                    {
                        if (QtCustomPackers()->preferred == i)
                            configuredPreferred = static_cast<int>(choices.size());
                        usedPlugin[j] = true;
                        choices.push_back({true, pidx, i, {}});
                        entries.push_back({e.title, e.ext, true});
                        break;
                    }
            }
        }
        for (size_t j = 0; j < pluginPackers.size(); j++)
            if (!usedPlugin[j])
            {
                choices.push_back({true, pluginPackers[j].plugin, -1, {}});
                entries.push_back({pluginPackers[j].title, pluginPackers[j].ext, true});
            }
    }
    else
    {
        for (const auto& packer : pluginPackers)
        {
            choices.push_back({true, packer.plugin, -1, {}});
            entries.push_back({packer.title, packer.ext, true});
        }
    }
    if (preferredPacker_ < 0 && configuredPreferred >= 0)
        preferredPacker_ = configuredPreferred;
    if (preferredPacker_ >= static_cast<int>(entries.size()))
        preferredPacker_ = -1;
    if (preferredPacker_ == -1 && !entries.empty())
        preferredPacker_ = 0;
    const std::wstring folder = tree ? tree->parent : livePaths_[panel];
    std::wstring name = archives::PackProposedStem(flavor, byItem, dirs == 1, names.front(), folder, Text(IDS_NEW_ARCHIVE));
    if (preferredPacker_ != -1)
        name += entries[preferredPacker_].ext;
    std::wstring path = name, pathAlt = name;
    const int other = 1 - panel;
    if (!archive_[other] && listers_[other] != nullptr && !livePaths_[other].empty())
    {
        if (archivers_.anotherPanelForPack)
            workDirectories_.Worked(other);
        (archivers_.anotherPanelForPack ? path : pathAlt) = archives::PackInFolder(flavor, livePaths_[other], name);
    }
    if (byItem && !inTree)
    {
        temporary = names.front();
        box->SetRowSelected(rows.front(), true);
    }
    auto finish = [this, panel, temporary] {
        if (temporary.empty())
            return;
        QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
        for (int i = 0; i < box->Model().RowCount(); i++)
            if (box->Model().Row(i).name == temporary)
            {
                box->SetRowSelected(i, false);
                break;
            }
    };
    auto open = std::make_shared<std::function<void(std::wstring, bool, bool)>>();
    std::weak_ptr<std::function<void(std::wstring, bool, bool)>> weak = open;
    *open = [this, panel, box, inTree, subject, inserted, pathAlt, entries, choices, names, files, dirs, folder, finish,
             weak](std::wstring path, bool first, bool move) {
        auto* dialog = new QtPackDialog(*spec_.catalog, subject, inserted, path, pathAlt, entries, preferredPacker_, move,
                                        QtControls(), inTree ? window() : static_cast<QWidget*>(box));
        dialog->setObjectName("packDialog");
        SuggestPaths(*dialog, panel, false, true, false);
        dialog->Open([this, dialog, panel, entries, choices, names, files, dirs, folder, finish, again = weak.lock()](int answer) {
            const std::wstring typed = dialog->Path();
            const int packer = dialog->Packer();
            bool move = dialog->Move();
            dialog->deleteLater();
            if (answer != 1 || again == nullptr)
            {
                finish();
                return;
            }
            preferredPacker_ = packer;
            if (QtCustomPackers() && packer >= 0 && packer < static_cast<int>(choices.size()) && choices[packer].customIndex >= 0)
                QtCustomPackers()->preferred = choices[packer].customIndex;
            std::wstring full = typed;
            if (const int e = PathFullName(NativePathFlavor(), full, folder.c_str(), nullptr, nullptr, false, {}); e != 0)
            {
                QtMessageBox::Start(Text(IDS_PACKTITLE), Text(static_cast<std::uint32_t>(e)), QtSystemIcon::Exclamation, QtControls(),
                                    window(), [again, full = typed, move](int) { (*again)(full, false, move); });
                return;
            }
            if (move)
            {
                const std::wstring link = PackFirstDirLink(folder, names);
                if (!link.empty())
                {
                    QtMessageBox::Start(Text(IDS_PACKTITLE), PaneFormatOne(Text(IDS_DELFILESAFTERPACKINGNOLINKS), link),
                                        QtSystemIcon::Exclamation, QtControls(), window(),
                                        [again, typed](int) { (*again)(typed, false, false); });
                    return;
                }
            }
            auto pack = [this, panel, choices, packer, names, folder, finish, full, move] {
                QTimer::singleShot(0, this, [this, panel, choices, packer, names, folder, finish, full, move] {
                    bool ok = false;
                    if (packer >= 0 && packer < static_cast<int>(choices.size()))
                    {
                        const PackChoice& picked = choices[static_cast<size_t>(packer)];
                        if (picked.isPlugin)
                        {
                            QtPluginHost* host = archiverHost_ ? archiverHost_() : nullptr;
                            ok = host != nullptr &&
                                 host->PackToArchive(picked.plugin, full, std::wstring(), move, folder, names);
                        }
                        else
                        {
#ifdef _WIN32
                            QtPluginHost* host = archiverHost_ ? archiverHost_() : nullptr;
                            ok = host != nullptr &&
                                 host->PackWithProgram(move ? picked.external.cmdExecMove : picked.external.cmdExecCopy,
                                                       move ? picked.external.cmdArgsMove : picked.external.cmdArgsCopy,
                                                       picked.external.needANSIListFile, full, folder, names);
#else
                            QTemporaryFile listFile(QDir::tempPath() + QStringLiteral("/SALXXXXXX.tmp"));
                            if (listFile.open())
                            {
                                const QString listPath = QDir::toNativeSeparators(listFile.fileName());
                                for (const std::wstring& n : names)
                                {
                                    const QString line = QString::fromStdWString(n) + QLatin1Char('\n');
                                    listFile.write(picked.external.needANSIListFile ? line.toLocal8Bit() : line.toUtf8());
                                }
                                listFile.close();
                                const auto resolveExe = [this](const std::wstring& var) -> std::wstring
                                {
                                    return ResolveArchiver(archivers_.executables, var);
                                };
                                const std::wstring archiveFile = PathLeaf(NativePathFlavor(), full);
                                const std::wstring archivePath = PathParent(NativePathFlavor(), full).value_or(folder);
                                const std::wstring& cmdExec = move ? picked.external.cmdExecMove : picked.external.cmdExecCopy;
                                const std::wstring& cmdArgs = move ? picked.external.cmdArgsMove : picked.external.cmdArgsCopy;
                                const std::wstring exe = sally::packers::ExpandPackerCommand(
                                    cmdExec, full, archiveFile, archivePath, listPath.toStdWString(), resolveExe);
                                const std::wstring expandedArgs = sally::packers::ExpandPackerCommand(
                                    cmdArgs, full, archiveFile, archivePath, listPath.toStdWString(), resolveExe);
                                QProcess proc;
                                proc.setWorkingDirectory(QString::fromStdWString(folder));
                                proc.setStandardInputFile(QProcess::nullDevice());
                                proc.start(QString::fromStdWString(sally::packers::PackerProgram(exe)),
                                           QProcess::splitCommand(QString::fromStdWString(expandedArgs)));
                                ok = proc.waitForStarted(-1) && proc.waitForFinished(-1) && proc.exitStatus() == QProcess::NormalExit &&
                                     proc.exitCode() == 0;
                            }
#endif
                        }
                    }
                    const std::optional<std::wstring> archiveFolder = PathParent(NativePathFlavor(), full);
                    if (ok)
                    {
                        QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
                        box->ApplySelection([](bool, const std::wstring&, bool) { return false; });
                        for (int side = 0; side < 2; side++)
                            if (!archive_[side] && archiveFolder && QtPlatformPathsEqual(livePaths_[side], *archiveFolder))
                                (side == 0 ? left_ : right_)->ItemsBox()->SetNextFocusName(PathLeaf(NativePathFlavor(), full));
                    }
                    else
                        finish();
                    for (int side = 0; side < 2; side++)
                        if (!archive_[side] && listers_[side] != nullptr &&
                            ((archiveFolder && QtPlatformPathsEqual(livePaths_[side], *archiveFolder)) ||
                             (move && QtPlatformPathsEqual(livePaths_[side], folder))))
                            RefreshPanel(side);
                });
            };
            IFileSystem& fs = QtPlatformFileSystem();
            const DWORD attributes = fs.GetFileAttributes(full.c_str());
            if (!configConfirmations_.addToArchive || attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
            {
                pack();
                return;
            }
            const std::wstring what = ExpandPluralCountsW(files, dirs, Text(IDS_PLURAL_X_FILES).c_str(), Text(IDS_PLURAL_X_DIRS).c_str(),
                                                          Text(IDS_PLURAL_X_FILES_Y_DIRS).c_str());
            std::wstring question = Text(IDS_CONFIRM_ADDTOARCHIVE);
            const size_t first = question.find(L"%s");
            const size_t second = first == std::wstring::npos ? std::wstring::npos : question.find(L"%s", first + 2);
            if (second != std::wstring::npos)
                question.replace(second, 2, what);
            question = PaneFormatOne(question, PathLeaf(NativePathFlavor(), full));
            QtSallyMessageBoxSpec spec;
            spec.title = Text(IDS_QUESTION);
            spec.text = question;
            spec.type = SallyBoxYesNoCancel;
            spec.escapeEnabled = true;
            spec.icon = QtSystemIcon::Question;
            spec.checkText = Text(IDS_CONFIRM_ADDTOARCHIVE_NOASK);
            spec.hint = true;
            spec.aliases = std::to_wstring(SallyBoxIdYes) + L"\t" + Text(IDS_CONFIRM_ADDTOARCHIVE_ADD) + L"\t" +
                           std::to_wstring(SallyBoxIdNo) + L"\t" + Text(IDS_CONFIRM_ADDTOARCHIVE_OVER);
            QtSallyMessageBox::Start(*spec_.catalog, spec, QtControls(), window(),
                                     [this, again, typed, full, move, pack](int result, bool checked) {
                                         configConfirmations_.addToArchive = !checked;
                                         if (result == SallyBoxIdYes)
                                         {
                                             pack();
                                             return;
                                         }
                                         if (result == SallyBoxIdNo)
                                         {
                                             IFileSystem& fs = QtPlatformFileSystem();
                                             const DWORD a = fs.GetFileAttributes(full.c_str());
                                             if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY) != 0)
                                                 fs.SetFileAttributes(full.c_str(), a & ~static_cast<DWORD>(FILE_ATTRIBUTE_READONLY));
                                             if (fs.DeleteFile(full.c_str()).success)
                                             {
                                                 pack();
                                                 return;
                                             }
                                             const std::uint32_t error = SalGetLastError();
                                             QtMessageBox::Start(Text(IDS_ERROROVERWRITINGFILE), QtPlatformErrorText(error),
                                                                 QtSystemIcon::Exclamation, QtControls(), window(),
                                                                 [again, typed, move](int) { (*again)(typed, false, move); });
                                             return;
                                         }
                                         (*again)(typed, false, move);
                                     },
                                     [this](const QPoint& at, const std::wstring& text) {
                                         if (showHint_)
                                             showHint_(this, at, text);
                                     });
        });
        dialog->SelectPath(first && !configGeneral_.quickRenameSelectAll ? PaneRenameSelectionEnd(path, false) : -1);
    };
    (*open)(path, true, false);
}

void QtMainClient::Unpack(int panel)
{
    QtPanelItemsBox* box = (panel == 0 ? left_ : right_)->ItemsBox();
    const QtPaneModel& model = box->Model();
    if (modalRename_ || build_ || archive_[panel] || listers_[panel] == nullptr || livePaths_[panel].empty() ||
        spec_.catalog == nullptr || QtUnpackDialog::Template(*spec_.catalog) == nullptr)
        return;
    const int caret = box->Caret();
    if (caret < 0 || caret >= model.RowCount() || model.Row(caret).kind != PaneRowKind::File)
        return;
    constexpr PathFlavor flavor = NativePathFlavor();
    CancelPanelsUI();
    const std::wstring folder = livePaths_[panel];
    const std::wstring archiveName = model.Row(caret).name;
    const std::wstring archive = PathJoin(flavor, folder, archiveName);
    std::wstring path, pathAlt;
    const int other = 1 - panel;
    if (!archive_[other] && listers_[other] != nullptr && !livePaths_[other].empty())
    {
        if (archivers_.anotherPanelForUnpack)
        {
            workDirectories_.Worked(other);
            path = livePaths_[other];
        }
        else
            pathAlt = livePaths_[other];
    }
    const archives::UnpackDestination seed{path, pathAlt, folder, archives::ArchiveStem(ShownName(archiveName, false)), archivers_.subdirByArchive,
                                           PathSeparator(flavor)};
    QtPluginHost* host = archiverHost_ ? archiverHost_() : nullptr;
    const std::vector<QtPluginHost::Packer> pluginUnpackers = host != nullptr ? host->Unpackers() : std::vector<QtPluginHost::Packer>();
    struct UnpackChoice
    {
        bool isPlugin = true;
        size_t plugin = 0;
        int customIndex = -1;
        sally::packers::UnpackerEntry external;
    };
    std::vector<UnpackChoice> choices;
    std::vector<QtPackEntry> entries;
    std::vector<std::wstring> masks;
    if (QtCustomUnpackers() && !QtCustomUnpackers()->items.empty())
    {
        int zipIdx = -1, tarIdx = -1, pakIdx = -1;
        if (host != nullptr)
        {
            const std::vector<QtPluginRecord>& records = host->Plugins();
            for (size_t i = 0; i < records.size(); i++)
            {
                const std::wstring& dll = records[i].dll;
                const size_t slash = dll.find_last_of(L"\\/");
                std::wstring stem = slash == std::wstring::npos ? dll : dll.substr(slash + 1);
                const size_t dot = stem.rfind(L'.');
                if (dot != std::wstring::npos)
                    stem.resize(dot);
                for (wchar_t& ch : stem)
                    if (ch >= L'A' && ch <= L'Z')
                        ch = static_cast<wchar_t>(ch - L'A' + L'a');
                if (stem == L"zip")
                    zipIdx = static_cast<int>(i);
                else if (stem == L"tar")
                    tarIdx = static_cast<int>(i);
                else if (stem == L"pak")
                    pakIdx = static_cast<int>(i);
            }
        }
        sally::packers::ConvertOldEntryTypes(*QtCustomUnpackers(), true, zipIdx, tarIdx, pakIdx, true);
        std::vector<bool> usedPlugin(pluginUnpackers.size(), false);
        for (int i = 0; i < QtCustomUnpackers()->Count(); i++)
        {
            const sally::packers::UnpackerEntry& e = QtCustomUnpackers()->items[static_cast<size_t>(i)];
            if (e.IsExternal())
            {
                choices.push_back({false, 0, i, e});
                entries.push_back({e.title, e.ext, false});
                masks.push_back(e.ext);
            }
            else if (e.type < 0)
            {
                const size_t pidx = static_cast<size_t>(-e.type - 1);
                for (size_t j = 0; j < pluginUnpackers.size(); j++)
                    if (pluginUnpackers[j].plugin == pidx)
                    {
                        usedPlugin[j] = true;
                        choices.push_back({true, pidx, i, {}});
                        entries.push_back({e.title, e.ext, true});
                        masks.push_back(e.ext);
                        break;
                    }
            }
        }
        for (size_t j = 0; j < pluginUnpackers.size(); j++)
            if (!usedPlugin[j])
            {
                choices.push_back({true, pluginUnpackers[j].plugin, -1, {}});
                entries.push_back({pluginUnpackers[j].title, pluginUnpackers[j].ext, true});
                masks.push_back(pluginUnpackers[j].ext);
            }
    }
    else
    {
        for (const auto& unpacker : pluginUnpackers)
        {
            choices.push_back({true, unpacker.plugin, -1, {}});
            entries.push_back({unpacker.title, unpacker.ext, true});
            masks.push_back(unpacker.ext);
        }
    }
    const auto folds = QtPlatformMaskFolds();
    preferredUnpacker_ = archives::UnpackPreselect(preferredUnpacker_, masks, [&archiveName, &folds](const std::wstring& m) {
        MaskGroup group;
        int errorPos = 0;
        group.Prepare(m, true, errorPos);
        return group.Agree(archiveName.c_str(), nullptr, folds);
    });
    const std::wstring subject = Text(IDS_UNPACKARCHIVE);
    auto open = std::make_shared<std::function<void(archives::UnpackDestination, std::wstring, bool)>>();
    std::weak_ptr<std::function<void(archives::UnpackDestination, std::wstring, bool)>> weak = open;
    *open = [this, panel, box, subject, archiveName, archive, entries, choices, folder,
             weak](archives::UnpackDestination destination, std::wstring mask, bool deleteArchive) {
        auto* dialog = new QtUnpackDialog(*spec_.catalog, subject, archiveName, destination, mask, entries, preferredUnpacker_, deleteArchive,
                                          [this](const QPoint& at, const std::wstring& text) {
                                              if (showHint_)
                                                  showHint_(this, at, text);
                                          },
                                          QtControls(), box);
        dialog->setObjectName("unpackDialog");
        SuggestPaths(*dialog, panel, false, true, false);
        dialog->Open([this, dialog, panel, archive, choices, folder, again = weak.lock()](int answer) {
            const archives::UnpackDestination typed = dialog->Destination();
            const std::wstring mask = dialog->Mask();
            const int unpacker = dialog->Unpacker();
            const bool deleteArchive = dialog->DeleteArchive();
            dialog->deleteLater();
            if (answer != 1 || again == nullptr)
                return;
            preferredUnpacker_ = unpacker;
            if (QtCustomUnpackers() && unpacker >= 0 && unpacker < static_cast<int>(choices.size()) && choices[unpacker].customIndex >= 0)
                QtCustomUnpackers()->preferred = choices[unpacker].customIndex;
            std::wstring target = typed.Target(), nextFocus;
            if (const int e = PathFullName(NativePathFlavor(), target, folder.c_str(), &nextFocus, nullptr, false, {}); e != 0)
            {
                if (e != IDS_EMPTYNAMENOTALLOWED)
                {
                    QtMessageBox::Start(Text(IDS_ERRORUNPACK), Text(static_cast<std::uint32_t>(e)), QtSystemIcon::Exclamation,
                                        QtControls(), window(), [again, typed, mask, deleteArchive](int) { (*again)(typed, mask, deleteArchive); });
                    return;
                }
                target = folder;
            }
            NewDirectoryFailure failure;
            std::wstring firstCreated;
            if (!NewDirectoryEnsureTree(NativePathFlavor(), QtPlatformFileSystem(), target, false, &firstCreated, &failure))
            {
                QtMessageBox::Start(Text(IDS_ERRORUNPACK), PaneFormatOne(Text(IDS_CREATEDIRFAILED), failure.path), QtSystemIcon::Exclamation,
                                    QtControls(), window(), [again, typed, mask, deleteArchive](int) { (*again)(typed, mask, deleteArchive); });
                return;
            }
            QTimer::singleShot(0, this, [this, panel, archive, choices, unpacker, target, mask, deleteArchive, firstCreated, nextFocus] {
                std::vector<std::wstring> volumes;
                bool ok = false;
                if (unpacker >= 0 && unpacker < static_cast<int>(choices.size()))
                {
                    const UnpackChoice& picked = choices[static_cast<size_t>(unpacker)];
                    if (picked.isPlugin)
                    {
                        QtPluginHost* host = archiverHost_ ? archiverHost_() : nullptr;
                        ok = host != nullptr &&
                             host->UnpackWholeArchive(picked.plugin, archive, mask, target, deleteArchive, volumes);
                    }
                    else if (mask.find(L'|') != std::wstring::npos)
                    {
                        ShowError(IDS_ERRORTITLE, Text(IDS_PACKERR_EXCLUSIONMASK));
                    }
                    else
                    {
#ifdef _WIN32
                        QtPluginHost* host = archiverHost_ ? archiverHost_() : nullptr;
                        ok = host != nullptr &&
                             host->UnpackWithProgram(picked.external.cmdExecExtract, picked.external.cmdArgsExtract,
                                                     picked.external.needANSIListFile, archive, mask.empty() ? L"*.*" : mask, target);
#else
                        QTemporaryFile listFile(QDir::tempPath() + QStringLiteral("/SALXXXXXX.tmp"));
                        if (listFile.open())
                        {
                            const QString listPath = QDir::toNativeSeparators(listFile.fileName());
                            const QString line = QString::fromStdWString(mask.empty() ? L"*.*" : mask) + QLatin1Char('\n');
                            listFile.write(picked.external.needANSIListFile ? line.toLocal8Bit() : line.toUtf8());
                            listFile.close();
                            const auto resolveExe = [this](const std::wstring& var) -> std::wstring
                            {
                                return ResolveArchiver(archivers_.executables, var);
                            };
                            const std::wstring archiveFile = PathLeaf(NativePathFlavor(), archive);
                            const std::wstring archivePath = PathParent(NativePathFlavor(), archive).value_or(target);
                            const std::wstring exe = sally::packers::ExpandPackerCommand(
                                picked.external.cmdExecExtract, archive, archiveFile, archivePath,
                                listPath.toStdWString(), resolveExe);
                            const std::wstring expandedArgs = sally::packers::ExpandPackerCommand(
                                picked.external.cmdArgsExtract, archive, archiveFile, archivePath,
                                listPath.toStdWString(), resolveExe);
                            QProcess proc;
                            proc.setWorkingDirectory(QString::fromStdWString(target));
                            proc.setStandardInputFile(QProcess::nullDevice());
                            proc.start(QString::fromStdWString(sally::packers::PackerProgram(exe)),
                                       QProcess::splitCommand(QString::fromStdWString(expandedArgs)));
                            ok = proc.waitForStarted(-1) && proc.waitForFinished(-1) && proc.exitStatus() == QProcess::NormalExit &&
                                 proc.exitCode() == 0;
                        }
#endif
                    }
                }
                auto refresh = [this, archive, target, firstCreated] {
                    const std::optional<std::wstring> archiveFolder = PathParent(NativePathFlavor(), archive);
                    std::wstring changed = target;
                    if (!firstCreated.empty())
                        if (const std::optional<std::wstring> parent = PathParent(NativePathFlavor(), firstCreated))
                            changed = *parent;
                    for (int side = 0; side < 2; side++)
                        if (!archive_[side] && listers_[side] != nullptr &&
                            ((archiveFolder && QtPlatformPathsEqual(livePaths_[side], *archiveFolder)) ||
                             QtPlatformPathsEqual(livePaths_[side], changed) || QtPlatformPathsEqual(livePaths_[side], target)))
                            RefreshPanel(side);
                };
                if (!ok)
                {
                    if (!firstCreated.empty())
                    {
                        std::wstring at = target;
                        while (at.size() >= firstCreated.size() && QtPlatformFileSystem().RemoveDirectory(at.c_str()).success)
                        {
                            const std::optional<std::wstring> parent = PathParent(NativePathFlavor(), at);
                            if (!parent || at.size() == firstCreated.size())
                                break;
                            at = *parent;
                        }
                    }
                    refresh();
                    return;
                }
                auto state = std::make_shared<std::pair<size_t, bool>>(0, false);
                auto step = std::make_shared<std::function<void()>>();
                std::weak_ptr<std::function<void()>> weakStep = step;
                *step = [this, panel, volumes, state, weakStep, nextFocus, refresh]() mutable {
                    IFileSystem& fs = QtPlatformFileSystem();
                    while (state->first < volumes.size())
                    {
                        const std::wstring& name = volumes[state->first];
                        const DWORD a = fs.GetFileAttributes(name.c_str());
                        if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY) != 0)
                            fs.SetFileAttributes(name.c_str(), a & ~static_cast<DWORD>(FILE_ATTRIBUTE_READONLY));
                        if (fs.DeleteFile(name.c_str()).success || state->second || a == INVALID_FILE_ATTRIBUTES)
                        {
                            state->first++;
                            continue;
                        }
                        const std::uint32_t error = SalGetLastError();
                        auto* dialog = new QtFileErrorDialog(*spec_.catalog, Text(IDS_ERRORDELETINGFILE), name, QtPlatformErrorText(error),
                                                             PathSeparator(NativePathFlavor()), QtControls(), window());
                        dialog->setObjectName("fileErrorDialog");
                        const auto next = weakStep.lock();
                        dialog->Open([dialog, state, next, refresh](int answer) {
                            dialog->deleteLater();
                            if (answer == IDB_SKIPALL)
                                state->second = true;
                            if (answer == IDB_SKIP || answer == IDB_SKIPALL)
                                state->first++;
                            else if (answer != 4)
                            {
                                refresh();
                                return;
                            }
                            if (next != nullptr && *next)
                                (*next)();
                        });
                        return;
                    }
                    if (!nextFocus.empty())
                        (panel == 0 ? left_ : right_)->ItemsBox()->SetNextFocusName(nextFocus);
                    refresh();
                };
                (*step)();
            });
        });
    };
    (*open)(seed, L"*.*", false);
}

void QtMainClient::OpenFromArchive(int panel, const std::wstring& name)
{
    if (!archive_[panel])
        return;
    const PanelArchive shown = *archive_[panel];
    QTimer::singleShot(0, this, [this, shown, name] {
        size_t plugin = 0;
        QtPluginHost* host = archiverHost_ ? archiverHost_() : nullptr;
        const std::wstring cache = ArchiveCacheFolder();
        if (host == nullptr || cache.empty() || !FindArchiver(shown.file, plugin) ||
            !host->UnpackOneFile(plugin, shown.file, *shown.tree, PathJoin(NativePathFlavor(), shown.inner, name), cache))
            return;
        WatchArchiveCopy(shown, cache, name);
        OpenWithAssociation(cache, name);
    });
}

void QtMainClient::WatchArchiveCopy(const PanelArchive& shown, const std::wstring& cache, const std::wstring& name)
{
    FileInfo info;
    if (!QtPlatformFileSystem().GetFileInfo(PathJoin(NativePathFlavor(), cache, name).c_str(), info).success)
        return;
    sally::archives::EditStamp stamp;
    stamp.archive = shown.file;
    stamp.zipRoot = shown.inner;
    stamp.sourcePath = cache;
    stamp.fileName = name;
    stamp.size = info.size;
    stamp.lastWrite = info.lastWriteTime;
    editStamps_.Add(stamp);
}

bool QtMainClient::OfferArchiveClose(int panel, const std::wstring& asked, std::function<void()> then)
{
    if (!archive_[panel] || !editStamps_.Any(archive_[panel]->file))
        return false;
    const std::wstring file = archive_[panel]->file;
    if (const std::optional<sally::archives::ArchivePathSplit> split = SplitArchive(asked);
        split && QtPlatformPathsEqual(split->archive, file))
        return false;
    auto offer = [this, panel, file, then] {
        std::vector<sally::archives::EditStamp> changed = editStamps_.TakeChanged(
            file,
            [](const std::wstring& path) -> std::optional<sally::archives::EditFileState> {
                FileInfo info;
                if (!QtPlatformFileSystem().GetFileInfo(path.c_str(), info).success)
                    return std::nullopt;
                return sally::archives::EditFileState{info.size, info.lastWriteTime};
            },
            [](const std::wstring& folder, const std::wstring& name) { return PathJoin(NativePathFlavor(), folder, name); });
        OfferArchiveUpdate(panel, file, std::move(changed), then);
    };
    if (!configConfirmations_.closeArchive || spec_.catalog == nullptr)
    {
        offer();
        return true;
    }
    QtSallyMessageBoxSpec box;
    box.title = Text(IDS_INFOTITLE);
    box.text = PaneFormatOne(Text(IDS_ARCHIVECLOSEEDIT), file);
    box.icon = QtSystemIcon::Asterisk;
    box.checkText = Text(IDS_DONTSHOWAGAIN);
    box.checked = false;
    QtSallyMessageBox::Start(*spec_.catalog, box, QtControls(), window(), [this, offer](int, bool checked) {
        configConfirmations_.closeArchive = !checked;
        offer();
    });
    return true;
}

void QtMainClient::OfferArchiveUpdate(int panel, const std::wstring& file, std::vector<sally::archives::EditStamp> changed,
                                      std::function<void()> then)
{
    if (changed.empty() || spec_.catalog == nullptr || QtArchiveUpdateDialog::Template(*spec_.catalog) == nullptr)
    {
        if (then)
            then();
        return;
    }
    QtArchiveUpdateContext context;
    context.archive = file;
    context.separator = PathSeparator(NativePathFlavor());
    context.pickFolder = [this](const std::wstring& start, std::function<void(const std::wstring&)> chosen) {
        PickFolder(window(), start, std::move(chosen), IDS_BROWSEARCUPDATE, IDS_BROWSEARCUPDATETEXT);
    };
    context.copyTo = [](const std::vector<sally::archives::EditStamp>& files, const std::wstring& folder) {
        for (const sally::archives::EditStamp& f : files)
        {
            const QString target = QString::fromStdWString(PathJoin(NativePathFlavor(), PathJoin(NativePathFlavor(), folder, f.zipRoot), f.fileName));
            QDir().mkpath(QFileInfo(target).absolutePath());
            QFile::remove(target);
            QFile::copy(QString::fromStdWString(PathJoin(NativePathFlavor(), f.sourcePath, f.fileName)), target);
        }
    };
    auto* dialog = new QtArchiveUpdateDialog(*spec_.catalog, std::move(context), std::move(changed), QtControls(), window());
    dialog->Open([this, dialog, panel, file, then](int answer) {
        std::vector<sally::archives::EditStamp> files = dialog->Files();
        dialog->deleteLater();
        if (answer != 1 || files.empty())
        {
            if (then)
                then();
            return;
        }
        auto groups = std::make_shared<std::vector<std::vector<sally::archives::EditStamp>>>(sally::archives::EditStampGroups(
            std::move(files), [](const std::wstring& a, const std::wstring& b) { return QtPlatformPathsEqual(a, b); }));
        QTimer::singleShot(0, this, [this, panel, file, groups, then] { PackArchiveUpdates(panel, file, groups, 0, then); });
    });
}

void QtMainClient::PackArchiveUpdates(int panel, const std::wstring& file,
                                      std::shared_ptr<std::vector<std::vector<sally::archives::EditStamp>>> groups, size_t next,
                                      std::function<void()> then)
{
    for (; next < groups->size(); next++)
    {
        const std::vector<sally::archives::EditStamp>& group = (*groups)[next];
        std::vector<std::wstring> names;
        for (const sally::archives::EditStamp& f : group)
            names.push_back(f.fileName);
        size_t plugin = 0;
        QtPluginHost* host = archiverHost_ ? archiverHost_() : nullptr;
        const bool ok = host != nullptr && FindArchiver(file, plugin) &&
                        host->PackToArchive(plugin, file, group.front().zipRoot, false, group.front().sourcePath, names);
        if (ok)
            continue;
        QtMessageBox::Start(Text(IDS_QUESTION), Text(IDS_UPDATEFAILED), QtSystemIcon::Question, QtControls(), window(),
                            [this, panel, file, groups, next, then](int result) {
                                if (result == 6)
                                {
                                    PackArchiveUpdates(panel, file, groups, next, then);
                                    return;
                                }
                                std::vector<sally::archives::EditStamp> rest;
                                for (size_t g = next; g < groups->size(); g++)
                                    rest.insert(rest.end(), (*groups)[g].begin(), (*groups)[g].end());
                                OfferArchiveUpdate(panel, file, std::move(rest), then);
                            },
                            QtMessageBoxButtons::YesNo);
        return;
    }
    for (int side = 0; side < 2; side++)
        if (archive_[side] && QtPlatformPathsEqual(archive_[side]->file, file))
            RefreshPanel(side);
    if (then)
        then();
}

std::wstring QtMainClient::ArchiveCacheFolder()
{
    const QString base = QDir::tempPath() + QStringLiteral("/SAL%1").arg(QCoreApplication::applicationPid());
    for (int i = 0; i < 100000; i++)
    {
        const QString folder = base + QStringLiteral("/%1").arg(++archiveCacheSerial_);
        if (QDir().mkpath(folder))
            return QDir::toNativeSeparators(folder).toStdWString();
    }
    return std::wstring();
}

void QtMainClient::OpenArchiveLater(int panel, const std::wstring& file, const std::wstring& inner, const PathChange& change,
                                    bool sayMissing)
{
    Hold(panel, true);
    launchingTab_[panel] = change.tabDestination.has_value();
    QTimer::singleShot(0, this, [this, panel, file, inner, change, sayMissing] {
        const bool ok = (!change.linkRequest || CurrentLinkRequest(panel, *change.linkRequest)) && (!change.stillValid || change.stillValid()) &&
                        ChangePathToArchive(panel, file, inner, change, sayMissing);
        launchingTab_[panel] = false;
        if (!ok)
        {
            if (change.linkRequest && tabLinks_.Current(*change.linkRequest))
            {
                tabLinks_.Fail(*change.linkRequest, tabs::SynchronizationFailure::Unavailable);
                RefreshLinkedAvailability(panel);
            }
            if (change.finishTab)
            {
                heldKeys_[panel].clear();
                heldCommands_[panel].clear();
            }
            if (!pending_[panel].active)
                Hold(panel, false);
        }
    });
}

bool QtMainClient::ChangePathToArchive(int panel, const std::wstring& file, const std::wstring& innerAsked,
                                       const PathChange& change, bool sayMissing)
{
    constexpr PathFlavor flavor = NativePathFlavor();
    if (inactiveRefresh_[panel].CancelTimer())
        ++inactiveTimer_[panel];
    if (!change.isRefresh)
        CancelPanelsUI();
    IFileSystem& fs = QtPlatformFileSystem();
    FileInfo info;
    const FileResult r = fs.GetFileInfo(file.c_str(), info);
    const bool sameArchive = archive_[panel] && QtPlatformPathsEqual(archive_[panel]->file, file);
    auto leaveUnreadableArchive = [&] {
        if (!sameArchive || change.linkRequest || change.pairingDestination)
            return;
        const auto folder = DiskFolder(panel);
        PathChange quiet;
        quiet.isRefresh = true;
        quiet.silentCut = true;
        quiet.internalMove = true;
        if (change.tabDestination)
            quiet.tabDestination = folder;
        ChangePath(panel, folder, quiet);
    };
    if (!MayLeavePluginFs(panel))
        return false;
    if (!r.success || (info.attributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
    {
        if (!change.isRefresh)
            ShowError(IDS_ERROROPENINGFILE, file);
        leaveUnreadableArchive();
        return false;
    }
    const std::uint64_t lastWrite = info.lastWriteTime;
    std::shared_ptr<const sally::archives::ArchiveTree> tree;
    if (sameArchive && !change.focusFirstNew && archive_[panel]->size == info.size && archive_[panel]->lastWrite == lastWrite)
        tree = archive_[panel]->tree;
    else
    {
        auto listed = std::make_shared<sally::archives::ArchiveTree>();
        {
            QGuiApplication::setOverrideCursor(Qt::WaitCursor);
            size_t plugin = 0;
            QtPluginHost* host = archiverHost_ ? archiverHost_() : nullptr;
            const bool ok = host != nullptr && FindArchiver(file, plugin) && host->ListArchive(plugin, file, *listed);
            QGuiApplication::restoreOverrideCursor();
            if (!ok)
            {
                leaveUnreadableArchive();
                return false;
            }
        }
        tree = std::move(listed);
    }
    bool cut = false;
    const std::wstring inner = tree->Existing(innerAsked, cut);
    if ((change.linkRequest && !CurrentLinkRequest(panel, *change.linkRequest)) || (change.stillValid && !change.stillValid()))
        return false;
    if (cut && (change.linkRequest || change.pairingDestination || (!change.isRefresh && !change.tabDestination &&
            (panel ? right_ : left_)->TabStrip()->tabs.ActiveTab().PairKey)))
    {
        if (!change.linkRequest)
            ShowError(IDS_ERRORCHANGINGDIR, PaneFormatOne(Text(IDS_PATHINARCHIVENOTFOUND), innerAsked));
        return false;
    }
    PathChange how = change;
    if (cut)
    {
        how.focusName.clear();
        how.focusIndex = -1;
        how.top = -1;
    }
    RememberWhereLeft(panel);
    QtPanel* owner = panel == 0 ? left_ : right_;
    QtPanelItemsBox* box = owner->ItemsBox();
    const std::wstring path = tabs::ArchiveLocationPath(file, inner, PathSeparator(flavor));
    PendingRead& p = pending_[panel];
    p.active = true;
    p.asked = tabs::ArchiveLocationPath(file, innerAsked, PathSeparator(flavor));
    p.path = path;
    p.previous = livePaths_[panel];
    if (!QtPlatformPathsEqual(p.path, p.previous) && !how.swapped)
    {
        oldSelection_[panel].Clear();
        if (hiddenNames_[panel] != nullptr)
        {
            hiddenNames_[panel].reset();
            ApplyHiddenNames(panel);
        }
    }
    p.previousTop = box->TopIndex();
    p.previousCaret = box->Caret();
    p.cutError = 0;
    p.change = how;
    if (how.prepareTab)
        how.prepareTab();
    PanelArchive shown;
    shown.file = file;
    shown.tree = tree;
    shown.size = info.size;
    shown.lastWrite = lastWrite;
    shown.inner = inner;
    DropPluginFs(panel);
    archive_[panel] = std::move(shown);
    livePaths_[panel] = path;
    if (!cutFolder_.empty())
        ApplyCutMarks();
    if (!how.isRefresh)
        listingSource_[panel]++;
    ShowLinePath(panel);
    if (commandLine_ != nullptr && (panel == 0) == LeftActive())
        SyncCommandLine();
    if (!how.isRefresh || how.tabDestination || path != p.previous)
        box->ExpectFolder(path, how.focusName, how.focusIndex, how.top);
    Hold(panel, true);
    HideFreeSpace(panel);
    DiskListingEntry up;
    up.name = L"..";
    up.lastWriteTime = lastWrite;
    const sally::archives::ArchiveNode* folder = tree->Find(inner);
    listers_[panel]->RequestListed(QtPaneLister::Provider::Archive, path, sally::archives::ArchiveTree::List(folder != nullptr ? *folder : tree->Root()), up, true,
                                   ArchivePanelView(panel));
    Watch(panel, false);
    if (cut && sayMissing)
        ShowError(IDS_ERRORCHANGINGDIR, PaneFormatOne(Text(IDS_PATHINARCHIVENOTFOUND), innerAsked));
    if (panelsChanged_)
        panelsChanged_();
    return true;
}

}
