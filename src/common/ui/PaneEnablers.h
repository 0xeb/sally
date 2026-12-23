// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "MainMenuTemplate.h"

#include <cstdint>
#include <optional>

struct PaneEnablerFacts
{
    int dirs = 0;
    int files = 0;
    bool upDir = false;
    bool parentWithoutRow = false;
    int caret = -1;
    int selected = 0;
    bool firstSelected = false;
    bool onDisk = true;
    bool archive = false;
    bool archiveEdit = false;
    bool archiveHasSizes = false;
    bool pluginFs = false;
    std::uint32_t fsServices = 0;
    bool existPrevSel = false, existNextSel = false;
    bool oldSelection = false;
    bool hiddenNames = false;
    bool globalSelection = false;
    bool caretLink = false;
    bool fileHistory = false;
    bool backward = false, forward = false;
    bool fileBasedCompression = false, fileBasedEncryption = false;
};

enum PaneFsService : std::uint32_t
{
    PaneFsCopyFrom = 0x00000001,
    PaneFsMoveFrom = 0x00000002,
    PaneFsCopyTo = 0x00000004,
    PaneFsMoveTo = 0x00000008,
    PaneFsDelete = 0x00000010,
    PaneFsQuickRename = 0x00000020,
    PaneFsViewFile = 0x00000040,
    PaneFsChangeAttrs = 0x00000200,
    PaneFsCreateDir = 0x00000400,
    PaneFsShowInfo = 0x00000800,
    PaneFsShowProperties = 0x00001000,
    PaneFsCommandLine = 0x00008000,
    PaneFsPathParts = 0x00040000,
    PaneFsContextMenu = 0x00080000,
    PaneFsTitlePath = 0x00400000,
    PaneFsOpenFind = 0x00800000,
    PaneFsOpenActiveFolder = 0x01000000,
};

inline bool PaneNtfsCommandAvailable(bool files, bool onDisk, bool volumeCapability)
{
    return files && onDisk && volumeCapability;
}

inline bool PanePermissionsCommandAvailable(bool onDisk, bool files, bool supportAcls,
                                            bool containsFile, bool containsDir)
{
    return onDisk && files && supportAcls &&
           ((containsFile && !containsDir) || (!containsFile && containsDir));
}

inline bool PaneFsOffers(const PaneEnablerFacts& f, std::uint32_t service)
{
    return f.pluginFs && (f.fsServices & service) != 0;
}

struct PaneEnablerBasics
{
    bool files = false;
    bool file = false;
    bool subDir = false;
};

inline PaneEnablerBasics PaneEnablerBasicsOf(const PaneEnablerFacts& f)
{
    PaneEnablerBasics b;
    if (f.caret < 0)
        return b;
    if (f.caret == 0)
    {
        if (!f.upDir)
            b.files = f.dirs + f.files > 0;
        else if (f.selected == 1)
            b.files = !f.firstSelected;
        else
            b.files = f.selected > 0;
    }
    else
        b.files = true;
    b.file = b.files && f.caret >= f.dirs;
    b.subDir = b.files && f.caret < f.dirs && (f.caret != 0 || !f.upDir);
    return b;
}

inline std::optional<bool> PaneEnablerState(MainMenuEnabler e, const PaneEnablerFacts& f)
{
    const PaneEnablerBasics b = PaneEnablerBasicsOf(f);
    const int unselected = f.dirs + f.files - f.selected - (f.upDir ? 1 : 0);
    switch (e)
    {
    case MainMenuEnabler::Files: return b.files;
    case MainMenuEnabler::FileOnDisk: return b.file && f.onDisk;
    case MainMenuEnabler::FileOnDiskOrArchive: return b.file && (f.onDisk || f.archive);
    case MainMenuEnabler::FilesOnDisk: return f.onDisk && b.files;
    case MainMenuEnabler::FilesOnDiskOrArchive: return (f.onDisk || f.archive) && b.files;
    case MainMenuEnabler::OccupiedSpace: return (f.onDisk || (f.archive && f.archiveHasSizes)) && b.files;
    case MainMenuEnabler::FileDir: return b.file || b.subDir;
    case MainMenuEnabler::FileDirANDSelected: return (b.file || b.subDir) && f.selected > 0;
    case MainMenuEnabler::OnDisk: return f.onDisk;
    case MainMenuEnabler::CalcDirSizes: return f.onDisk || (f.archive && f.archiveHasSizes);
    case MainMenuEnabler::DriveInfo: return f.onDisk || f.archive || PaneFsOffers(f, PaneFsShowInfo);
    case MainMenuEnabler::Selected: return f.selected > 0;
    case MainMenuEnabler::Unselected: return unselected > 0;
    case MainMenuEnabler::HiddenNames: return f.hiddenNames;
    case MainMenuEnabler::SelectionStored: return f.oldSelection;
    case MainMenuEnabler::GlobalSelStored: return f.globalSelection;
    case MainMenuEnabler::SelGotoPrev: return f.existPrevSel;
    case MainMenuEnabler::SelGotoNext: return f.existNextSel;
    case MainMenuEnabler::QuickRename: return (b.file || b.subDir) && (f.onDisk || PaneFsOffers(f, PaneFsQuickRename));
    case MainMenuEnabler::CreateDir: return f.onDisk || PaneFsOffers(f, PaneFsCreateDir);
    case MainMenuEnabler::ViewFile: return b.file && (f.onDisk || f.archive || PaneFsOffers(f, PaneFsViewFile));
    case MainMenuEnabler::FilesDelete: return b.files && (f.onDisk || f.archiveEdit || PaneFsOffers(f, PaneFsDelete));
    case MainMenuEnabler::FilesCopy: return b.files && (f.onDisk || f.archive || PaneFsOffers(f, PaneFsCopyFrom));
    case MainMenuEnabler::FilesMove: return b.files && (f.onDisk || PaneFsOffers(f, PaneFsMoveFrom));
    case MainMenuEnabler::ChangeAttrs: return b.files && (f.onDisk || PaneFsOffers(f, PaneFsChangeAttrs));
    case MainMenuEnabler::ShowProperties: return b.files && (f.onDisk || PaneFsOffers(f, PaneFsShowProperties));
    case MainMenuEnabler::OpenActiveFolder: return f.onDisk || PaneFsOffers(f, PaneFsOpenActiveFolder);
    case MainMenuEnabler::FileOrDirLinkOnDisk: return (b.file || ((b.file || b.subDir) && f.caretLink)) && f.onDisk;
    case MainMenuEnabler::FileHistory: return f.fileHistory;
    case MainMenuEnabler::UpDir:
    case MainMenuEnabler::RootDir: return f.upDir || f.parentWithoutRow;
    case MainMenuEnabler::Backward: return f.backward;
    case MainMenuEnabler::Forward: return f.forward;
    case MainMenuEnabler::ItemsContextMenu: return b.files && (f.onDisk || PaneFsOffers(f, PaneFsContextMenu));
    case MainMenuEnabler::FilesOnDiskCompress: return PaneNtfsCommandAvailable(b.files, f.onDisk, f.fileBasedCompression);
    case MainMenuEnabler::FilesOnDiskEncrypt: return PaneNtfsCommandAvailable(b.files, f.onDisk, f.fileBasedEncryption);
    default: return std::nullopt;
    }
}
