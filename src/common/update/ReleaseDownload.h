// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"

#include <functional>
#include <string>

#include "update/GitHubRelease.h"
#include "update/HttpsClient.h"

namespace Sally::Update
{

extern const wchar_t* const kDefaultReleaseFeedUrl;
extern const unsigned long long kMaxReleaseFeedBytes;
extern const unsigned long long kMaxChecksumsBytes;
extern const unsigned long long kMaxPackageBytes;

struct ReleaseFailure
{
    enum class Kind
    {
        None,
        Network,
        BadFeed,
        NoChecksum,
        ChecksumMismatch,
        Incomplete,
        WriteFailed,
        Cancelled,
    };
    Kind What = Kind::None;
    HttpsFailure Network;
    DWORD Code = 0;
    std::string Detail;
};

bool FetchLatestRelease(IHttpsClient& client, const std::wstring& feedUrl, const std::string& installedVersion,
                        GitHubAssetPlatform platform, ReleaseCheckResult& release, ReleaseFailure& failure);

class IPackageSink
{
public:
    virtual ~IPackageSink() = default;
    virtual bool Write(const BYTE* data, DWORD size, DWORD& error) = 0;
    virtual bool Finish(std::string& sha256, DWORD& error) = 0;
    virtual void Discard() = 0;
};

using DownloadProgress = std::function<void(unsigned long long received, unsigned long long total)>;

bool DownloadReleasePackage(IHttpsClient& client, const ReleaseCheckResult& release, IPackageSink& sink,
                            const DownloadProgress& progress, std::string& sha256, ReleaseFailure& failure);

bool DownloadVerifiedPackage(IHttpsClient& client, const std::string& url, unsigned long long expected,
                             const std::string& expectedSha256, IPackageSink& sink, const DownloadProgress& progress,
                             std::string& sha256, ReleaseFailure& failure);

}
