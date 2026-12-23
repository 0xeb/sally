// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Which viewer F3 and Alt+F3 open (ViewFileInt's search of the viewer associations), toolkit-neutral: the
// associations in order, the first whose masks match the file's name winning, a plugin's viewer that cannot
// view the file passed over; native's default lists (CMainWindow's constructor).

#include "text/MaskGroup.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::viewer
{
constexpr int ViewerExternal = 0; // VIEWER_EXTERNAL (cfgdlg.h)
constexpr int ViewerInternal = 1; // VIEWER_INTERNAL
// a plugin's viewer: -(its index in the plugin list + 1), as native's ViewerType

struct ViewerAssociation
{
    std::wstring masks;
    int type = ViewerInternal;
};

// The defaults: F3's list - the IE viewer (the 4th plugin) for web pages, TAR (the 2nd) for *.rpm, the internal
// viewer for the rest; Alt+F3's list - the internal viewer for everything
inline std::vector<ViewerAssociation> DefaultViewerAssociations(bool alternate)
{
    if (alternate)
        return {{L"*.*", ViewerInternal}};
    return {{L"*.htm;*.html;*.xml;*.mht", -4}, {L"*.rpm", -2}, {L"*.*", ViewerInternal}};
}

// The association that views 'name' (a bare file name), or nullptr when none matches. 'pluginViews' answers
// whether a plugin's viewer takes the file (its CanViewFile; a plugin that is not loaded takes nothing).
inline const ViewerAssociation* ChooseViewer(const std::vector<ViewerAssociation>& associations, const std::wstring& name,
                                             const MaskFolds& folds,
                                             const std::function<bool(int type, const std::wstring& name)>& pluginViews)
{
    for (const ViewerAssociation& a : associations)
    {
        MaskGroup masks;
        int error = 0;
        if (!masks.Prepare(a.masks, false, error) || !masks.Agree(name.c_str(), nullptr, folds))
            continue;
        if (a.type != ViewerInternal && a.type != ViewerExternal && !(pluginViews && pluginViews(a.type, name)))
            continue; // this plugin will not view it: the next association
        return &a;
    }
    return nullptr;
}
} // namespace sally::viewer
