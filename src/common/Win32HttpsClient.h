// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "update/HttpsClient.h"

#include <atomic>

namespace Sally::Update
{

class Win32HttpsClient final : public IHttpsClient
{
public:
    explicit Win32HttpsClient(const std::atomic<bool>* cancel = nullptr) : Cancel(cancel) {}

    bool Get(const std::wstring& url, const wchar_t* headers, unsigned long long maxBytes, const HttpsSink& sink,
             HttpsFailure& failure) override;

private:
    const std::atomic<bool>* Cancel;
};

std::wstring Win32NetworkErrorText(DWORD error, LANGID language);

}
