// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

struct ConfigDrivesValues
{
    bool floppyMon = true;
    bool floppySimple = true;
    bool removableMon = true;
    bool removableSimple = false;
    bool fixedMon = true;
    bool fixedSimple = false;
    bool remoteMon = true;
    bool remoteSimple = false;
    bool remoteDoNotRefreshOnAct = false;
    bool cdromMon = true;
    bool cdromSimple = false;
    bool rescueIsMyDocs = true;
    std::wstring rescue;
};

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

inline std::wstring ConfigDrivesRescuePath(const ConfigDrivesValues& values, const std::wstring& documents)
{
    return values.rescueIsMyDocs ? documents : values.rescue;
}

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
