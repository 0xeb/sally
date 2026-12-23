// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifdef SALLY_CASE_FOLDING_STANDALONE
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../SalWinTypes.h"
#else
#include "precomp.h"
#endif

#include "common/text/CaseFolding.h"
#include "common/SalText.h"

#include <vector>

namespace sally::text
{
namespace
{
LCID LocaleFor(FoldMode mode)
{
    return mode == FoldMode::Invariant ? LOCALE_INVARIANT : LOCALE_USER_DEFAULT;
}
}

std::wstring Fold(const std::wstring& text, FoldMode mode)
{
    if (text.empty())
        return std::wstring();

    const LCID locale = LocaleFor(mode);
    const int needed = SalLCMapString(locale, LCMAP_UPPERCASE,
                                    text.c_str(), (int)text.size(), nullptr, 0);
    if (needed <= 0)
        return text;

    std::wstring folded((std::size_t)needed, L'\0');
    const int written = SalLCMapString(locale, LCMAP_UPPERCASE,
                                     text.c_str(), (int)text.size(),
                                     &folded[0], needed);
    if (written <= 0)
        return text;
    folded.resize((std::size_t)written);
    return folded;
}

int CompareFolded(const std::wstring& a, const std::wstring& b, FoldMode mode)
{
    const std::wstring fa = Fold(a, mode);
    const std::wstring fb = Fold(b, mode);
    if (fa == fb)
        return 0;
    return fa < fb ? -1 : 1;
}

bool ContainsFolded(const std::wstring& haystack, const std::wstring& needle,
                    FoldMode mode, std::size_t* matchOffset)
{
    if (needle.empty())
    {
        if (matchOffset != nullptr)
            *matchOffset = 0;
        return true;
    }
    const std::wstring h = Fold(haystack, mode);
    const std::wstring n = Fold(needle, mode);
    const std::size_t pos = h.find(n);
    if (pos == std::wstring::npos)
        return false;
    if (matchOffset != nullptr)
        *matchOffset = pos;
    return true;
}

}
