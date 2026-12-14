// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "cfgdlg.h"
#include "plugins.h"
#include "fileswnd.h"
#include "mainwnd.h"
#include "foldertree.h"
#include "dialogs.h"
#include "worker.h"
#include "shellib.h"
#include "snooper.h"
#include "pack.h"
#include "common/CSelectionSnapshot.h"
#include "common/IFileSystem.h"
#include "common/IShell.h"
#include "common/fsutil.h"
#include "common/widepath.h"
#include "ui/IPrompter.h"
#include "action_subject_native.h"

sally::commands::PanelActionSubject CFilesWindow::CaptureActionSubject(CActionType type, int countSizeMode,
                                                                       const std::wstring& explicitFolder)
{
    sally::commands::PanelActionSubject subject;
    if (MainWindow && MainWindow->FolderTrees && MainWindow->FolderTrees->HasErrorView(this)) return subject;
    subject.Panel = ActionInstance;
    subject.Tab = Tabs.ActiveTab().Id;
    subject.Lifetime = Tabs.ActiveTab().Lifetime;
    subject.Generation = ActionGeneration;
    subject.Tree = Tabs.ActiveTab().Role == sally::tabs::TabRole::Tree;
    if (subject.Tree && MainWindow->FolderTrees)
    {
        const auto cursor = MainWindow->FolderTrees->ActionCursor(this);
        subject.Node = cursor.first;
        subject.SearchEpoch = cursor.second;
    }
    const auto folder = explicitFolder.empty() && subject.Tree && MainWindow->FolderTrees ? MainWindow->FolderTrees->ActionFolderPath(this) : explicitFolder;
    subject.Location = folder.empty() ? GetPathW() : folder;
    if (!folder.empty())
    {
        subject.AbsoluteFolder = folder;
        const auto parent = sally::tree::Parent(folder);
        subject.Root = parent.empty() || parent == folder;
        subject.Selection = TakeSnapshot(type, 0, nullptr, nullptr);
        subject.Selection.SourcePathW = subject.Root ? folder : parent;
        subject.Selection.CountSourceDirectory = subject.Root && type == atCountSize;
        if (!subject.Root)
        {
            WIN32_FIND_DATAW metadata{};
            const auto find = gFileSystem->FindFirstFile(folder.c_str(), &metadata);
            if (find == INVALID_HANDLE_VALUE)
                return subject;
            gFileSystem->CloseFind(find);
            if (!(metadata.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
                return subject;
            CSnapshotItem item{};
            item.NameW = folder.substr(folder.find_last_of(L'\\') + 1);
            item.IsDir = true;
            item.Attr = metadata.dwFileAttributes;
            item.LastWrite = metadata.ftLastWriteTime;
            item.DosNameW = metadata.cAlternateFileName;
            item.ExtensionOffset = item.NameW.size();
            item.IsLink = (item.Attr & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
            subject.Selection.Items.push_back(std::move(item));
        }
        return subject;
    }
    std::vector<int> selected;
    if (countSizeMode == 2)
    {
        for (int i = 0; i < Dirs->Count; ++i)
            if (wcscmp(Dirs->At(i).Name, L"..") != 0)
                selected.push_back(i);
    }
    else if (!countSizeMode && GetSelCount())
    {
        selected.resize(GetSelCount());
        GetSelItems(static_cast<int>(selected.size()), selected.data());
    }
    else
    {
        const auto focused = GetCaretIndex();
        if (focused >= 0 && focused < Dirs->Count + Files->Count &&
            !(focused < Dirs->Count && wcscmp(Dirs->At(focused).Name, L"..") == 0))
            selected.push_back(focused);
    }
    subject.Selection = TakeSnapshot(type, static_cast<int>(selected.size()), selected.data(), nullptr);
    for (std::size_t i = 0; i < selected.size(); ++i)
        subject.Selection.Items[i].IsDir = selected[i] < Dirs->Count;
    subject.SourceIndexes = std::move(selected);
    return subject;
}

bool CFilesWindow::ActionSubjectCurrent(const sally::commands::PanelActionSubject& subject) const
{
    if (MainWindow && MainWindow->FolderTrees && MainWindow->FolderTrees->HasErrorView(const_cast<CFilesWindow*>(this))) return false;
    if (subject.Panel != ActionInstance || subject.Tab != Tabs.ActiveTab().Id ||
        subject.Lifetime != Tabs.ActiveTab().Lifetime || subject.Generation != ActionGeneration)
        return false;
    if (subject.Tree != (Tabs.ActiveTab().Role == sally::tabs::TabRole::Tree))
        return false;
    if (subject.Tree)
    {
        if (!MainWindow->FolderTrees)
            return false;
        const auto cursor = MainWindow->FolderTrees->ActionCursor(const_cast<CFilesWindow*>(this));
        return cursor.first == subject.Node && cursor.second == subject.SearchEpoch &&
               MainWindow->FolderTrees->ActionFolderPath(const_cast<CFilesWindow*>(this)) == subject.AbsoluteFolder;
    }
    return subject.Location == GetPathW();
}

BOOL CFilesWindow::ParseActionDestination(const sally::commands::PanelActionSubject& subject,
                                          std::wstring& path, int& type, BOOL& isDir, wchar_t*& secondPart,
                                          const wchar_t* errorTitle, std::wstring* nextFocus)
{
    if (!subject.Tree && !Is(ptDisk))
        return ParsePathW(path, type, isDir, secondPart, errorTitle, nextFocus, nullptr);
    return SalParsePathW(HWindow, path, type, isDir, secondPart, errorTitle, nextFocus,
                         TRUE, subject.Selection.SourcePathW.c_str(), nullptr, nullptr);
}

void CFilesWindow::TreeFilesAction(CActionType type, const std::wstring& folder)
{
    const auto subject = CaptureActionSubject(type, 0, folder);
    if (subject.Root)
    {
        gPrompter->ShowInfo(LoadStrW(IDS_INFOTITLE), LoadStrW(IDS_TREE_ROOTOP));
        return;
    }
    FilesAction(type, MainWindow->GetOtherPanel(this), 0, &subject);
}

// Both views hand the worker an immutable source selection. Live row state is only
// changed after revalidating the originating tab, and never for a Tree subject.
void CFilesWindow::RunSubjectScript(const sally::commands::PanelActionSubject& subject, CActionType type,
                                    const wchar_t* title, BOOL recursive, CCriteriaData* filter, CAttrsData* attrs,
                                    CChangeAttrsData* changes, CConvertData* conversion)
{
    if (!ActionSubjectCurrent(subject))
        return;
    auto releaseScript = [](COperations* value)
    {
        if (!value->IsGood())
            value->ResetState();
        FreeScript(value);
    };
    std::unique_ptr<COperations, decltype(releaseScript)> script(
        new COperations(1000, 500, nullptr, nullptr, nullptr), releaseScript);
    CPanelActionAnalysisScope analysis(*MainWindow);
    const HWND focus = GetFocus();
    analysis.Begin(LoadStrW(IDS_ANALYSINGDIRTREEESC));
    script->ClearReadonlyMask = 0xFFFFFFFF;
    const auto current = [&]()
    { return ActionSubjectCurrent(subject); };
    BOOL ready = BuildScriptMain(script.get(), type, nullptr, nullptr,
                                 static_cast<int>(subject.Selection.Items.size()), nullptr, nullptr, attrs, nullptr, FALSE,
                                 filter, nullptr, &subject.Selection, nullptr, current);
    analysis.EndAnalysis();
    analysis.RestoreCursor();
    if (!current())
        return;
    if (IsWindow(focus) && GetForegroundWindow() == MainWindow->HWindow)
        SetFocus(focus);
    script->SetWorkPath1W(subject.Selection.SourcePathW.c_str(), recursive);
    if (!ready || (!script->Count && type != atCountSize))
    {
        if (ready && script->IsGood() && script->Count == 0 && conversion)
            gPrompter->ShowInfo(LoadStrW(IDS_INFOTITLE), LoadStrW(IDS_NOFILE_MATCHEDMASK));
        return;
    }
    if (type == atCountSize)
    {
        CSizeResultsDlg result(MainWindow->HWindow, script->TotalSize, script->CompressedSize,
                               script->OccupiedSpace, script->FilesCount, script->DirsCount, &script->Sizes);
        result.Execute();
        return;
    }
    if (StartProgressDialog(script.get(), title, changes, conversion))
    {
        script.release(); // worker owns the script from here
        if (!subject.Tree && current())
        {
            SetSel(FALSE, -1, TRUE);
            PostMessage(HWindow, WM_USER_SELCHANGED, 0, 0);
        }
    }
}

std::wstring CFilesWindow::CommandLineItemName(bool shortName)
{
    if (Tabs.ActiveTab().Role == sally::tabs::TabRole::Tree)
    {
        const auto subject = CaptureActionSubject(atCopy);
        if (subject.Root || subject.Selection.Items.empty() || !ActionSubjectCurrent(subject)) return {};
        const auto& item = subject.Selection.Items.front();
        return shortName && !item.DosNameW.empty() ? item.DosNameW : item.NameW;
    }
    const auto index = GetCaretIndex();
    if (index < 0 || index >= Dirs->Count + Files->Count) return {};
    const auto& item = index < Dirs->Count ? Dirs->At(index) : Files->At(index - Dirs->Count);
    return shortName && item.DosName ? item.DosName : item.Name;
}
