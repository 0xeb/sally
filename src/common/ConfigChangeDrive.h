// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The Change Drive Menu and Drive Bar page of the configuration (CCfgPageChangeDrive, IDD_CFGPAGE_CHANGEDRIVE),
// toolkit-neutral: its settings with native's defaults and the profile's names, and what CDrivesList::BuildData
// makes of the two letter sets.

#include <cstdint>
#include <vector>

constexpr int ConfigDrivesCount = 'z' - 'a' + 1;  // DRIVES_COUNT
constexpr std::uint32_t ConfigDrivesMask = 0x03FFFFFF; // DRIVES_MASK

struct ConfigChangeDriveValues
{
    std::uint32_t visibleDrives = ConfigDrivesMask; // VisibleDrives, "Visible Drives": every drive shown
    std::uint32_t separatedDrives = 0;              // SeparatedDrives, "Separated Drives": none
    bool showMyDoc = true;    // ChangeDriveShowMyDoc, "Change Drive Show My Documents"
    bool cloudStorage = true; // ChangeDriveCloudStorage, "Change Drive Show Cloud Storages"
    bool showNet = true;      // ChangeDriveShowNet, "Change Drive Network"
    bool showAnother = true;  // ChangeDriveShowAnother, "Change Drive Show Another"

    bool operator==(const ConfigChangeDriveValues& o) const
    {
        return visibleDrives == o.visibleDrives && separatedDrives == o.separatedDrives && showMyDoc == o.showMyDoc &&
               cloudStorage == o.cloudStorage && showNet == o.showNet && showAnother == o.showAnother;
    }
    bool operator!=(const ConfigChangeDriveValues& o) const { return !(*this == o); }
};

// CDrivesList::BuildData's drives (drivelst.cpp:1657-1853): 'letters' are the volumes in order, each its drive
// letter's index (0 for A) or -1 for a volume without a letter (kept as it is). A letter cleared in 'visible' is
// left out; a separator goes before the next listed drive after a letter set in 'separated' - whether or not that
// letter is there or listed - never first and never two in a row. The result: the indices of 'letters' kept, -1
// for a separator.
inline std::vector<int> ConfigChangeDriveLayout(const std::vector<int>& letters, std::uint32_t visible,
                                                std::uint32_t separated)
{
    std::vector<int> out;
    bool separateNext = false;
    int next = 0; // the next letter BuildData's loop reaches
    for (size_t i = 0; i < letters.size(); i++)
    {
        const int letter = letters[i];
        if (letter < 0 || letter >= ConfigDrivesCount)
        {
            out.push_back(static_cast<int>(i));
            continue;
        }
        for (; next < letter; next++) // the letters not there: their separators carried on
            separateNext |= (separated & (1u << next)) != 0;
        if ((visible & (1u << letter)) != 0)
        {
            if (separateNext && !out.empty() && out.back() != -1)
                out.push_back(-1);
            separateNext = false;
            out.push_back(static_cast<int>(i));
        }
        separateNext |= (separated & (1u << letter)) != 0;
        next = letter + 1;
    }
    return out;
}
