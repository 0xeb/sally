// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace Sally::Update
{

enum class GitHubAssetPlatform
{
    Unknown,
    X86,
    X64,
    ARM64,
};

struct GitHubReleaseAsset
{
    std::string Name;
    std::string DownloadUrl;
    unsigned long long Size = 0;
    std::string Digest;
};

struct GitHubReleaseInfo
{
    std::string TagName;
    std::string HtmlUrl;
    std::string Name;
    std::string Body;
    bool Prerelease = false;
    std::vector<GitHubReleaseAsset> Assets;
};

bool ParseGitHubLatestReleaseJson(const char* json, size_t size, GitHubReleaseInfo& release,
                                  std::string& error);

std::string NormalizeVersionTag(const std::string& rawVersionText);

int CompareVersionTags(const std::string& lhs, const std::string& rhs);

std::string SelectReleaseAssetUrl(const GitHubReleaseInfo& release, GitHubAssetPlatform platform,
                                  std::string* assetName = nullptr);

const GitHubReleaseAsset* FindPlatformAsset(const GitHubReleaseInfo& release, GitHubAssetPlatform platform);
const GitHubReleaseAsset* FindChecksumsAsset(const GitHubReleaseInfo& release,
                                             const GitHubReleaseAsset* package = nullptr);

const char* GetPlatformLabel(GitHubAssetPlatform platform);

constexpr GitHubAssetPlatform BuildPlatform()
{
#if defined(_M_ARM64)
    return GitHubAssetPlatform::ARM64;
#elif defined(_WIN64)
    return GitHubAssetPlatform::X64;
#else
    return GitHubAssetPlatform::X86;
#endif
}

struct ReleaseCheckResult
{
    bool HasCorrectData = false;
    bool UpdateAvailable = false;
    bool UsedDirectAssetLink = false;
    std::string InstalledVersion;
    std::string LatestVersion;
    std::string ReleasePageUrl;
    std::string ReleaseName;
    std::string ReleaseNotes;
    std::string PrimaryUrl;
    std::string PrimaryAssetName;
    unsigned long long PrimaryAssetSize = 0;
    std::string PrimaryAssetDigest;
    std::string ChecksumsUrl;
    std::string MetadataUrl;
    std::string MetadataSignatureUrl;
    bool CanInstall = false;
};

bool BuildReleaseCheckResult(const char* payload, size_t payloadSize, const std::string& installedVersionText,
                             GitHubAssetPlatform platform, ReleaseCheckResult& result, std::string& error);

}
