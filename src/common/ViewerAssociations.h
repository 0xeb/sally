// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "text/MaskGroup.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::viewer
{
constexpr int ViewerExternal = 0;
constexpr int ViewerInternal = 1;

struct ViewerAssociation
{
    std::wstring masks;
    int type = ViewerInternal;
};

inline std::vector<ViewerAssociation> DefaultViewerAssociations(bool alternate)
{
    if (alternate)
        return {{L"*.*", ViewerInternal}};
    return {{L"*.htm;*.html;*.xml;*.mht", -4}, {L"*.rpm", -2}, {L"*.*", ViewerInternal}};
}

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
            continue;
        return &a;
    }
    return nullptr;
}
}
