// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

namespace sally::input
{

enum class FeedResult
{
    Character,
    Pending,
    Rejected,
};

class SurrogateAssembler
{
public:
    FeedResult Feed(wchar_t unit);

    const std::wstring& TakeCharacter() const { return character_; }

    bool pending() const { return pendingHigh_ != 0; }

    void Reset();

    static bool IsUsableInput(wchar_t unit);

private:
    wchar_t pendingHigh_ = 0;
    std::wstring character_;
};

}
