// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string>

inline std::wstring MMViewerUpgradeMasks(bool wave, bool wma, bool ogg)
{
    std::wstring masks;
    const auto append = [&](const wchar_t* value)
    {
        if (!masks.empty())
            masks += L';';
        masks += value;
    };
    if (wave)
        append(L"*.wav;*.wave");
    if (wma)
        append(L"*.wma");
    if (ogg)
        append(L"*.ogg");
    return masks;
}

template <class Registration>
inline void ApplyMMViewerUpgrade(Registration& target, int version, bool wave, bool wma, bool ogg)
{
    if (version < 1)
    {
        const auto masks = MMViewerUpgradeMasks(wave, wma, ogg);
        if (!masks.empty())
            target.AddViewer(masks.c_str(), true);
    }
    // Remove only this plugin's historical OGG association, once per upgrade.
    if (version < 2 && !ogg)
        target.ForceRemoveViewer(L"*.ogg");
}
