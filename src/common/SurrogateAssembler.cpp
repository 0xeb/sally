// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "common/SurrogateAssembler.h"

namespace sally::input
{
namespace
{
bool IsHighSurrogate(wchar_t c) { return c >= 0xD800 && c <= 0xDBFF; }
bool IsLowSurrogate(wchar_t c) { return c >= 0xDC00 && c <= 0xDFFF; }
}

bool SurrogateAssembler::IsUsableInput(wchar_t unit)
{
    if (unit < 0x20 || unit == 0x7F)
        return false;
    return true;
}

void SurrogateAssembler::Reset()
{
    pendingHigh_ = 0;
    character_.clear();
}

FeedResult SurrogateAssembler::Feed(wchar_t unit)
{
    character_.clear();

    if (pendingHigh_ != 0)
    {
        const wchar_t high = pendingHigh_;
        pendingHigh_ = 0;

        if (IsLowSurrogate(unit))
        {
            character_.push_back(high);
            character_.push_back(unit);
            return FeedResult::Character;
        }

        if (IsHighSurrogate(unit))
        {
            pendingHigh_ = unit;
            return FeedResult::Pending;
        }
        if (!IsUsableInput(unit))
            return FeedResult::Rejected;
        character_.push_back(unit);
        return FeedResult::Character;
    }

    if (IsHighSurrogate(unit))
    {
        pendingHigh_ = unit;
        return FeedResult::Pending;
    }

    if (IsLowSurrogate(unit))
    {
        return FeedResult::Rejected;
    }

    if (!IsUsableInput(unit))
        return FeedResult::Rejected;

    character_.push_back(unit);
    return FeedResult::Character;
}

}
