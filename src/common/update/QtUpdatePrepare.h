// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "supporter/Supporter.h"
#include "update/HttpsClient.h"
#include "update/QtPackage.h"
#include "update/UpdateFiles.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace Sally::Update
{

struct QtPreparation
{
    std::string Version;
    std::string PackageUrl;
    std::string PackageName;
    std::string ManifestUrl;
    std::string SignatureUrl;
    QtPackageIdentity Identity;
    std::string SupporterToken;
    std::wstring WorkFolder;
};

struct QtPrepared
{
    std::wstring Staging;
    std::wstring Root;
    std::wstring Entry;
    std::wstring Error;
};

enum class QtPrepareStage
{
    Checking,
    Downloading,
    Unpacking,
};

using QtPrepareProgress = std::function<void(QtPrepareStage stage, unsigned long long done, unsigned long long total)>;

bool PrepareQtUpdate(IHttpsClient& client, const QtPreparation& request, const std::vector<Supporter::PublicKey>& keys,
                     uint64_t now, IUpdateFileOps& ops, const QtPrepareProgress& progress, QtPrepared& prepared);

}
