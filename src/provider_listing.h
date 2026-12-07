// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Private presentation candidate. The backend directory/data interface remain
// owned by the caller until it installs them; these arrays are shallow projections.
class CPreparedProviderListing
{
public:
    CPanelType Kind;
    CSalamanderDirectory* Directory;
    CPluginDataInterfaceEncapsulation PluginData;
    std::wstring Inner;
    FILETIME ArchiveDate;
    int IconsType;
    bool PreserveHidden = true;
    CPanelViewDraft View;
    std::unique_ptr<CFilesArray> FileRows, DirRows;
    std::unique_ptr<CIconCache> Icons;
    CIconList* SimplePluginIcons = nullptr;
    BOOL UseSystemIcons = FALSE, IconCacheValid = FALSE, WakeIcons = FALSE;
    int HiddenFilesCount = 0, HiddenDirsCount = 0;
    DWORD HiddenDirsFilesReason = 0;
    std::wstring StatusText;
    std::vector<sally::unicode::WideTextRange> StatusRanges;

    CPreparedProviderListing(CFilesWindow& panel, CPanelType kind, CSalamanderDirectory* directory,
        const CPluginDataInterfaceEncapsulation& data, const std::wstring& inner, FILETIME date, int icons, DWORD valid);
    ~CPreparedProviderListing();
    BOOL Read(CFilesWindow& panel, BOOL filesOnly);
    BOOL Is(CPanelType kind) const { return Kind == kind; }
    const wchar_t* GetZIPPath() const { return Inner.c_str(); }
    FILETIME GetZIPArchiveDate() const { return ArchiveDate; }
    CSalamanderDirectory* GetArchiveDir() const { return Directory; }
    CFilesArray* GetArchiveDirFiles() const;
    CFilesArray* GetArchiveDirDirs() const;
    CFilesArray* GetFSFiles() const;
    CFilesArray* GetFSDirs() const;
    int GetPluginIconsType() const { return IconsType; }
    void SetPluginIconsType(int icons) { IconsType = icons; }
    CIconSizeEnum GetIconSizeForCurrentViewMode() const;
};
