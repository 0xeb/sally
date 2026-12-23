// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ConfigurationSearchIndex.h"
#include "../ui/ColorsPageModel.h"

namespace sally::configuration
{
    template <typename Translate>
    void IndexColorChoices(SearchIndex& index, int page, unsigned schemeControl, unsigned itemControl, Translate text)
    {
        for (int label : colors::SchemeLabels)
            index.AddOptionValue(page, schemeControl, text(label));
        for (const auto& group : colors::ColorGroups)
        {
            index.AddOptionValue(page, itemControl, text(group.label));
            for (const auto& button : group.buttons)
                if (button.label)
                    index.AddKeywords(page, itemControl, text(button.label));
        }
    }
}
