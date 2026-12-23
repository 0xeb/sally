// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "common/configuration/ConfigurationFontSetting.h"
#include "common/lang/LanguageCatalog.h"

namespace sally::qt
{
    SalLangFont QtSystemDialogFont(unsigned language, int dpi);

    inline SalLangFont QtConfigurationFont(const configuration::FontSetting& choice, int dpi, unsigned language)
    {
        if (!choice.custom)
            return QtSystemDialogFont(language, dpi);
        const auto& f = choice.font;
        return {f.face, configuration::FontPoints(f.height, dpi), f.weight, f.italic != 0, f.charSet};
    }
}
