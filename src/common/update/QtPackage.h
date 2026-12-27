// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "update/GitHubRelease.h"
#include "supporter/Supporter.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Sally::Update
{
struct QtPackageIdentity
{
    std::string Os;
    std::string Arch;
    std::string Channel;
};

QtPackageIdentity BuildQtPackageIdentity(const char* channel);

std::string QtPackageName(const QtPackageIdentity& identity, const std::string& version);

const GitHubReleaseAsset* FindQtPackageAsset(const GitHubReleaseInfo& release, const QtPackageIdentity& identity);

struct QtReleaseCheck : ReleaseCheckResult
{
    std::string ManifestUrl;
    std::string ManifestSignatureUrl;
};

bool BuildQtReleaseCheckResult(const char* payload, size_t payloadSize, const std::string& installedVersionText,
                               const QtPackageIdentity& identity, QtReleaseCheck& result, std::string& error);

struct PackageManifestEntry
{
    std::string Line;
    std::string Os;
    std::string Arch;
    std::string Channel;
    std::string Name;
    uint64_t Size = 0;
    std::string Sha256;
    std::string Root;
    std::string Entry;
};

struct PackageManifest
{
    std::string ReleaseVersion;
    std::vector<PackageManifestEntry> Packages;
};

bool ParsePackageManifest(std::string_view bytes, PackageManifest& manifest, std::string& error);
bool VerifyPackageManifest(std::string_view bytes, std::string_view signature, const std::vector<Supporter::PublicKey>& keys,
                           const std::string& expectedVersion, PackageManifest& manifest, std::string& error);
const PackageManifestEntry* FindManifestPackage(const PackageManifest& manifest, const QtPackageIdentity& identity);
}
