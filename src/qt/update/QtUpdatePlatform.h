// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/update/HttpsClient.h"

#include <atomic>
#include <string>

namespace sally::qt
{
std::wstring QtInstallRoot();

std::wstring QtUpdateWorkFolder();

bool QtCanWriteFolder(const std::wstring& folder);

class QtCurlHttpsClient final : public Sally::Update::IHttpsClient
{
public:
    explicit QtCurlHttpsClient(const std::atomic<bool>* cancel = nullptr) : cancel_(cancel) {}
    bool Get(const std::wstring& url, const wchar_t* headers, unsigned long long maxBytes,
             const Sally::Update::HttpsSink& sink, Sally::Update::HttpsFailure& failure) override;

private:
    const std::atomic<bool>* cancel_;
};
}
