// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

namespace sally::config::versions
{

int ColorScheme(unsigned version, int scheme);
bool ShowGrepErrors(unsigned version, bool stored);
bool DrvSpecRemovableSimple(unsigned version, bool stored);
bool ReadsTopToolBar(unsigned version);
std::wstring TextModeMasks(unsigned version, const std::wstring& stored);
bool UserMenuToolBarVisible(unsigned version, bool stored, int userMenuItems);
std::wstring PanelFilter(unsigned version, bool filterEnabled, bool inverse, const std::wstring& text);
bool AddsEncryptedHighlighting(unsigned version);

}
