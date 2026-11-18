// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "action_subject_native.h"
#include "worker.h"
#include "pack.h"

// A plugin invocation owns its source identity. The SDK still describes a folder
// as parent + selected directory, irrespective of the native presentation. This
// metadata is never installed in a panel's Files/Dirs arrays.
class CPluginPanelSubjectScope
{
    inline static thread_local CPluginPanelSubjectScope* Top = nullptr;
    CPluginPanelSubjectScope* Previous;
    bool Detached = false;

public:
    CPluginData* Owner;
    CFilesWindow* Source;
    bool ItemContext;
    std::shared_ptr<const sally::commands::PanelActionSubject> Subject;
    CActionSubjectMetadata Metadata;
    CFilesWindow* Target = nullptr;
    std::shared_ptr<const sally::commands::PanelActionSubject> TargetSubject;
    DWORD SourceEvents = 0;
    bool TargetDisk = false;
    DWORD SourceProviderEvents = 0, TargetProviderEvents = 0;

    CPluginPanelSubjectScope(CPluginData* owner, CFilesWindow* source,
                            std::shared_ptr<const sally::commands::PanelActionSubject> subject = {}, bool itemContext = true)
        : Previous(Top), Owner(owner), Source(source), ItemContext(itemContext),
          Subject(subject ? std::move(subject) : std::make_shared<const sally::commands::PanelActionSubject>(
              source ? source->CaptureActionSubject(atCopy) : sally::commands::PanelActionSubject{})),
          Metadata(*Subject)
    {
        if (Source)
        {
            Target = MainWindow->GetOtherPanel(Source);
            if (Target)
            {
                TargetSubject = std::make_shared<const sally::commands::PanelActionSubject>(Target->CaptureActionSubject(atCopy));
                TargetDisk = Target->Is(ptDisk) != FALSE;
            }
            if (Source->Is(ptDisk)) SourceEvents |= MENU_EVENT_DISK;
            if (Subject->Tree)
            {
                if (ItemContext && !Subject->Root && !Subject->Empty()) SourceEvents |= MENU_EVENT_DIR_FOCUSED | MENU_EVENT_DIRS_SELECTED;
                if (Subject->Selection.SourcePathW.size() > 3) SourceEvents |= MENU_EVENT_SUBDIR;
            }
            else
            {
                const auto focused = Source->GetCaretIndex();
                if (focused >= 0 && focused < Source->Dirs->Count + Source->Files->Count)
                {
                    if (focused < Source->Dirs->Count)
                        SourceEvents |= wcscmp(Source->Dirs->At(focused).Name, L"..") == 0 ? MENU_EVENT_UPDIR_FOCUSED : MENU_EVENT_DIR_FOCUSED;
                    else
                    {
                        SourceEvents |= MENU_EVENT_FILE_FOCUSED;
                    }
                }
                if (Source->GetSelCount())
                    for (const auto& item : Subject->Selection.Items)
                        SourceEvents |= item.IsDir ? MENU_EVENT_DIRS_SELECTED : MENU_EVENT_FILES_SELECTED;
                if (Source->Dirs->Count && wcscmp(Source->Dirs->At(0).Name, L"..") == 0) SourceEvents |= MENU_EVENT_SUBDIR;
            }
        }
        const auto ownerIndex = owner ? Plugins.GetIndexJustForConnect(owner) : -1;
        const auto archiveMatches = [&](const wchar_t* path) {
            const auto format = PackerFormatConfig.PackIsArchive(path);
            return ownerIndex >= 0 && format > 0 &&
                (PackerFormatConfig.GetUnpackerIndex(format - 1) == -ownerIndex - 1 ||
                 (PackerFormatConfig.GetUsePacker(format - 1) && PackerFormatConfig.GetPackerIndex(format - 1) == -ownerIndex - 1));
        };
        const auto provider = [&](CFilesWindow* panel, bool target) -> DWORD {
            if (!panel || ownerIndex < 0) return 0;
            if (panel->Is(ptZIPArchive) && archiveMatches(panel->GetZIPArchive()))
                return target ? MENU_EVENT_TARGET_THIS_PLUGIN_ARCH : MENU_EVENT_THIS_PLUGIN_ARCH;
            if (panel->Is(ptPluginFS) && panel->GetPluginFS()->NotEmpty() &&
                Plugins.GetIndex(panel->GetPluginFS()->GetPluginInterface()) == ownerIndex)
                return target ? MENU_EVENT_TARGET_THIS_PLUGIN_FS : MENU_EVENT_THIS_PLUGIN_FS;
            return 0;
        };
        SourceProviderEvents = provider(Source, false);
        TargetProviderEvents = provider(Target, true);
        if (Source && !Subject->Tree)
        {
            const auto index = Source->GetCaretIndex() - Source->Dirs->Count;
            if (index >= 0 && index < Source->Files->Count && Source->Files->At(index).Archive && archiveMatches(Source->Files->At(index).Name))
                SourceProviderEvents |= MENU_EVENT_ARCHIVE_FOCUSED;
        }
        Top = this;
    }
    ~CPluginPanelSubjectScope() { Top = Previous; }
    CPluginPanelSubjectScope(const CPluginPanelSubjectScope&) = delete;
    CPluginPanelSubjectScope& operator=(const CPluginPanelSubjectScope&) = delete;

    static CPluginPanelSubjectScope* Current(CPluginData* owner)
    {
        return owner && Top && Top->Owner == owner && !Top->Detached ? Top : nullptr;
    }
    // An explicit SDK panel switch retains its documented SOURCE/TARGET swap.
    // External focus changes cannot silently retarget the invocation.
    static void DetachOwner(CPluginData* owner)
    {
        for (auto* scope = Top; scope; scope = scope->Previous)
            if (scope->Owner == owner) scope->Detached = true;
    }
    bool Current() const { return !Detached && Source && Source->ActionSubjectCurrent(*Subject); }
    bool Projects(CFilesWindow* panel) const { return panel == Source && Subject->Tree && ItemContext; }
    CFilesWindow* Resolve(int panel) const
    {
        if (!Current()) return nullptr;
        auto* result = panel == PANEL_SOURCE ? Source : panel == PANEL_TARGET ? Target : MainWindow->GetPanel(panel);
        if (result == Target && (!TargetSubject || !Target->ActionSubjectCurrent(*TargetSubject))) return nullptr;
        return result;
    }
    CFileData* Item(int index, BOOL* isDir, bool selectedOnly = false)
    {
        if (isDir) *isDir = FALSE;
        if (!Current() || index < 0 || index >= Metadata.Count()) return nullptr;
        auto& item = Metadata.At(index);
        if (selectedOnly && !item.Selected) return nullptr;
        if (isDir) *isDir = index < Metadata.DirCount();
        return &item;
    }
    bool Owns(const CFileData* item)
    {
        for (int i = 0; i < Metadata.Count(); ++i)
            if (&Metadata.At(i) == item) return true;
        return false;
    }
    static bool NeedsItems(DWORD mask)
    {
        constexpr DWORD rows = MENU_EVENT_FILE_FOCUSED | MENU_EVENT_DIR_FOCUSED | MENU_EVENT_UPDIR_FOCUSED |
            MENU_EVENT_FILES_SELECTED | MENU_EVENT_DIRS_SELECTED;
        return mask == static_cast<DWORD>(-1) || ((LOWORD(mask) | HIWORD(mask)) & rows) != 0;
    }
    DWORD MenuMask(DWORD mask) const
    {
        constexpr DWORD rows = MENU_EVENT_FILE_FOCUSED | MENU_EVENT_DIR_FOCUSED | MENU_EVENT_UPDIR_FOCUSED |
            MENU_EVENT_FILES_SELECTED | MENU_EVENT_DIRS_SELECTED | MENU_EVENT_ARCHIVE_FOCUSED | MENU_EVENT_DISK |
            MENU_EVENT_SUBDIR | MENU_EVENT_TARGET_DISK | MENU_EVENT_THIS_PLUGIN_ARCH | MENU_EVENT_TARGET_THIS_PLUGIN_ARCH |
            MENU_EVENT_THIS_PLUGIN_FS | MENU_EVENT_TARGET_THIS_PLUGIN_FS;
        mask &= ~rows;
        if (Current()) mask |= SourceEvents | SourceProviderEvents;
        if (Subject->Tree)
        {
            mask &= ~(MENU_EVENT_DIR_FOCUSED | MENU_EVENT_DIRS_SELECTED);
            if (ItemContext && Current() && !Subject->Root && !Subject->Empty())
            {
                mask |= MENU_EVENT_DIR_FOCUSED;
                for (int i = 0; i < Metadata.Count(); ++i)
                    if (Metadata.At(i).Selected) mask |= MENU_EVENT_DIRS_SELECTED;
            }
        }
        if (Target && TargetSubject && Target->ActionSubjectCurrent(*TargetSubject))
            mask |= TargetProviderEvents | (TargetDisk ? MENU_EVENT_TARGET_DISK : 0);
        return mask;
    }
};
