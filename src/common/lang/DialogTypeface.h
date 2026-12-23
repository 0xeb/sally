// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

namespace Sally::Appearance
{
    struct DialogTypeface
    {
        const wchar_t* face;
        unsigned char charset;
    };

    inline constexpr DialogTypeface LanguageDialogTypeface(unsigned language)
    {
        switch (language)
        {
        case 0x0804:
            return {L"Microsoft YaHei UI", 134};
        case 0x0412:
            return {L"Malgun Gothic", 129};
        default:
            return {nullptr, 0};
        }
    }
}
