// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The Drives page of the configuration (CCfgPageDrives, IDD_CFGPAGE_DRIVES), toolkit-neutral: its settings
// with native's defaults (CConfiguration::CConfiguration) and the profile's names ("Drive Special Settings",
// the rescue path's two values in "Configuration"), and the rescue field's rule (CCfgPageDrives::Transfer).

#include <string>

struct ConfigDrivesValues
{
    bool floppyMon = true;          // DrvSpecFloppyMon, "Floppy Automatic Refresh"
    bool floppySimple = true;       // DrvSpecFloppySimple, "Floppy Simple Icons"
    bool removableMon = true;       // DrvSpecRemovableMon
    bool removableSimple = false;   // DrvSpecRemovableSimple
    bool fixedMon = true;           // DrvSpecFixedMon
    bool fixedSimple = false;       // DrvSpecFixedSimple
    bool remoteMon = true;          // DrvSpecRemoteMon
    bool remoteSimple = false;      // DrvSpecRemoteSimple
    bool remoteDoNotRefreshOnAct = false; // DrvSpecRemoteDoNotRefreshOnAct
    bool cdromMon = true;           // DrvSpecCDROMMon
    bool cdromSimple = false;       // DrvSpecCDROMSimple
    // IfPathIsInaccessibleGoToIsMyDocs ("If Path Is Inaccessible Go To My Docs"), IfPathIsInaccessibleGoTo ("If
    // Path Is Inaccessible Go To"): the rescue path, Documents while the first is set
    bool rescueIsMyDocs = true;
    std::wstring rescue;
};

// The key "Drive Special Settings" and its values, in SaveConfig's order
inline constexpr const wchar_t* ConfigDrivesKey = L"Drive Special Settings";
struct ConfigDrivesFlag
{
    const wchar_t* name;
    bool ConfigDrivesValues::*value;
};
inline constexpr ConfigDrivesFlag ConfigDrivesFlags[] = {
    {L"Floppy Automatic Refresh", &ConfigDrivesValues::floppyMon},
    {L"Floppy Simple Icons", &ConfigDrivesValues::floppySimple},
    {L"Removable Automatic Refresh", &ConfigDrivesValues::removableMon},
    {L"Removable Simple Icons", &ConfigDrivesValues::removableSimple},
    {L"Fixed Automatic Refresh", &ConfigDrivesValues::fixedMon},
    {L"Fixed Simple Icons", &ConfigDrivesValues::fixedSimple},
    {L"Remote Automatic Refresh", &ConfigDrivesValues::remoteMon},
    {L"Remote Simple Icons", &ConfigDrivesValues::remoteSimple},
    {L"Remote Do Not Refresh on Activation", &ConfigDrivesValues::remoteDoNotRefreshOnAct},
    {L"CDROM Automatic Refresh", &ConfigDrivesValues::cdromMon},
    {L"CDROM Simple Icons", &ConfigDrivesValues::cdromSimple},
};
inline constexpr const wchar_t* ConfigRescueIsMyDocsName = L"If Path Is Inaccessible Go To My Docs";
inline constexpr const wchar_t* ConfigRescueName = L"If Path Is Inaccessible Go To";

// IsTheSamePath's comparison for 'caseless' file systems (native's), else exact: the separators at the ends do
// not count
inline bool ConfigDrivesSamePath(std::wstring a, std::wstring b, bool caseless)
{
    auto trim = [](std::wstring& s) {
        while (s.size() > 1 && (s.back() == L'\\' || s.back() == L'/'))
            s.pop_back();
    };
    trim(a);
    trim(b);
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); i++)
    {
        wchar_t x = a[i], y = b[i];
        if (caseless)
        {
            if (x >= L'A' && x <= L'Z')
                x = static_cast<wchar_t>(x - L'A' + L'a');
            if (y >= L'A' && y <= L'Z')
                y = static_cast<wchar_t>(y - L'A' + L'a');
        }
        if (x != y)
            return false;
    }
    return true;
}

// GetIfPathIsInaccessibleGoToW: the folder a lost panel goes to ('documents': the Documents folder)
inline std::wstring ConfigDrivesRescuePath(const ConfigDrivesValues& values, const std::wstring& documents)
{
    return values.rescueIsMyDocs ? documents : values.rescue;
}

// CCfgPageDrives::Transfer (ttDataFromWindow), only when the field was edited: Documents' path returns to the
// default (then it follows Documents), any other text is kept as typed
inline void ConfigDrivesSetRescue(ConfigDrivesValues& values, const std::wstring& typed, const std::wstring& documents,
                                  bool caseless)
{
    if (ConfigDrivesSamePath(documents, typed, caseless))
    {
        values.rescueIsMyDocs = true;
        values.rescue.clear();
    }
    else
    {
        values.rescue = typed;
        values.rescueIsMyDocs = false;
    }
}
