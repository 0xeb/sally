// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

namespace sally::text
{

enum class FoldMode
{
    Invariant,
    UserLocale,
};

std::wstring Fold(const std::wstring& text, FoldMode mode = FoldMode::Invariant);

int CompareFolded(const std::wstring& a, const std::wstring& b,
                  FoldMode mode = FoldMode::Invariant);

bool ContainsFolded(const std::wstring& haystack, const std::wstring& needle,
                    FoldMode mode = FoldMode::Invariant,
                    std::size_t* matchOffset = nullptr);

}
