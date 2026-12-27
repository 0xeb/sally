// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalText.h"
#include "SalWinTypes.h"

#include <functional>
#include <string>

namespace Sally::Update
{

struct HttpsFailure
{
    DWORD Code = 0;
    unsigned Status = 0;
    bool TooLarge = false;
    bool Cancelled = false;
    bool RateLimited = false;
    unsigned long long RetryAfterSeconds = 0;
    std::wstring Text;
};

using HttpsSink = std::function<bool(const BYTE* data, DWORD size, DWORD& error)>;

class IHttpsClient
{
public:
    virtual ~IHttpsClient() = default;
    virtual bool Get(const std::wstring& url, const wchar_t* headers, unsigned long long maxBytes,
                     const HttpsSink& sink, HttpsFailure& failure) = 0;
};

inline bool IsHttpsUrl(const std::wstring& url)
{
    return url.size() > 8 && SalCompareStringOrdinal(url.c_str(), 8, L"https://", 8, TRUE) == CSTR_EQUAL;
}

}
