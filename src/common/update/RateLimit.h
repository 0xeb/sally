// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

namespace Sally::Update
{

struct RateLimitAnswer
{
    bool Limited = false;
    unsigned long long RetryAfterSeconds = 0;
};

namespace detail
{
inline bool ParseSeconds(const std::wstring& text, unsigned long long& value)
{
    size_t begin = text.find_first_not_of(L" \t");
    size_t end = text.find_last_not_of(L" \t");
    if (begin == std::wstring::npos)
        return false;
    value = 0;
    for (size_t i = begin; i <= end; ++i)
    {
        const wchar_t ch = text[i];
        if (ch < L'0' || ch > L'9' || value > (~0ULL - 9) / 10)
            return false;
        value = value * 10 + static_cast<unsigned long long>(ch - L'0');
    }
    return true;
}
}

inline RateLimitAnswer ReadRateLimit(unsigned status, const std::wstring& remaining, const std::wstring& reset,
                                     const std::wstring& retryAfter, unsigned long long now)
{
    RateLimitAnswer answer;
    unsigned long long left = 1;
    const bool exhausted = detail::ParseSeconds(remaining, left) && left == 0;
    unsigned long long wait = 0;
    const bool told = detail::ParseSeconds(retryAfter, wait);
    answer.Limited = status == 429 || (status == 403 && (exhausted || told));
    if (!answer.Limited)
        return answer;
    unsigned long long at = 0;
    if (told)
        answer.RetryAfterSeconds = wait;
    else if (detail::ParseSeconds(reset, at) && at > now)
        answer.RetryAfterSeconds = at - now;
    return answer;
}

inline unsigned long long RetryShownAt(unsigned long long nowTicks, unsigned long long retryAfterSeconds)
{
    constexpr unsigned long long kSecond = 10000000ULL;
    constexpr unsigned long long kMinute = 60 * kSecond;
    if (retryAfterSeconds == 0 || retryAfterSeconds > 24ULL * 60 * 60)
        return 0;
    const unsigned long long at = nowTicks + retryAfterSeconds * kSecond;
    return (at + kMinute - 1) / kMinute * kMinute;
}

}
