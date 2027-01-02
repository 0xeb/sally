// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <vector>

constexpr int ConfigDrivesCount = 'z' - 'a' + 1;
constexpr std::uint32_t ConfigDrivesMask = 0x03FFFFFF;

struct ConfigChangeDriveValues
{
    std::uint32_t visibleDrives = ConfigDrivesMask;
    std::uint32_t separatedDrives = 0;
    bool showMyDoc = true;
    bool cloudStorage = true;
    bool showNet = true;
    bool showAnother = true;

    bool operator==(const ConfigChangeDriveValues& o) const
    {
        return visibleDrives == o.visibleDrives && separatedDrives == o.separatedDrives && showMyDoc == o.showMyDoc &&
               cloudStorage == o.cloudStorage && showNet == o.showNet && showAnother == o.showAnother;
    }
    bool operator!=(const ConfigChangeDriveValues& o) const { return !(*this == o); }
};

inline std::vector<int> ConfigChangeDriveLayout(const std::vector<int>& letters, std::uint32_t visible,
                                                std::uint32_t separated)
{
    std::vector<int> out;
    bool separateNext = false;
    int next = 0;
    for (size_t i = 0; i < letters.size(); i++)
    {
        const int letter = letters[i];
        if (letter < 0 || letter >= ConfigDrivesCount)
        {
            out.push_back(static_cast<int>(i));
            continue;
        }
        for (; next < letter; next++)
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
