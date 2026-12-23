// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ConfigVersionConversions.h"

namespace sally::config::versions
{

int ColorScheme(unsigned version, int scheme)
{
    return version < 28 && scheme == 3 ? 4 : scheme; // DOS Navigator inserted at 3
}

bool ShowGrepErrors(unsigned version, bool stored)
{
    return version <= 6 ? false : stored;
}

bool DrvSpecRemovableSimple(unsigned version, bool stored)
{
    return version < 31 ? false : stored;
}

bool ReadsTopToolBar(unsigned version)
{
    return version >= 8;
}

std::wstring TextModeMasks(unsigned version, const std::wstring& stored)
{
    return version < 17 && stored == L"*.txt;*.602" ? std::wstring(L"*.txt;*.602;*.xml") : stored;
}

bool UserMenuToolBarVisible(unsigned version, bool stored, int userMenuItems)
{
    return version <= 3 && userMenuItems > 0 ? true : stored;
}

std::wstring PanelFilter(unsigned version, bool filterEnabled, bool inverse, const std::wstring& text)
{
    return filterEnabled && version < 14 && inverse ? L"|" + text : text;
}

bool AddsEncryptedHighlighting(unsigned version)
{
    return version < 16;
}

} // namespace sally::config::versions
