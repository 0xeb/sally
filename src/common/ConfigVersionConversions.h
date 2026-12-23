// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A configuration written by an older version, converted as it loads: native's LoadConfig version branches
// (main_window_config_persistence.cpp) as value rules of the stored version (Version\Configuration), shared by native
// and the Qt builds. 'version' is the stored configuration version; each rule leaves a newer one's value alone.

#pragma once

#include <string>

namespace sally::config::versions
{

// below 28 the colour scheme 3 is 4: DOS Navigator was inserted at 3
int ColorScheme(unsigned version, int scheme);
// at 6 or below Find's "Show Grep errors" is off
bool ShowGrepErrors(unsigned version, bool stored);
// below 31 removable drives' simple icons are off (icons read, as floppies became their own kind)
bool DrvSpecRemovableSimple(unsigned version, bool stored);
// from 8 on the top toolbar is read; older ones keep the default (the new toolbar)
bool ReadsTopToolBar(unsigned version);
// below 17 the viewer's text-mode masks "*.txt;*.602" gain *.xml
std::wstring TextModeMasks(unsigned version, const std::wstring& stored);
// at 3 or below the user menu bar shows when the user menu has items
bool UserMenuToolBarVisible(unsigned version, bool stored, int userMenuItems);
// below 14 an enabled inverse filter becomes a '|' before the filter's text (the inverse check box was removed)
std::wstring PanelFilter(unsigned version, bool filterEnabled, bool inverse, const std::wstring& text);
// below 16 the highlighting for encrypted files and directories is added
bool AddsEncryptedHighlighting(unsigned version);

} // namespace sally::config::versions
