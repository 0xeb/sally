// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "update/QtPackage.h"
#include "update/DisplayContent.h"

#include "yyjson/yyjson.h"

#include <memory>
#include <set>
#include <tuple>

namespace Sally::Update
{
namespace
{
std::string PlainVersion(const std::string& tag)
{
    std::string version = NormalizeVersionTag(tag);
    if (!version.empty() && (version.front() == 'v' || version.front() == 'V'))
        version.erase(0, 1);
    return version;
}

bool SameText(const std::string& a, const std::string& b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); i++)
    {
        const char x = a[i] >= 'A' && a[i] <= 'Z' ? static_cast<char>(a[i] - 'A' + 'a') : a[i];
        const char y = b[i] >= 'A' && b[i] <= 'Z' ? static_cast<char>(b[i] - 'A' + 'a') : b[i];
        if (x != y)
            return false;
    }
    return true;
}
}

QtPackageIdentity BuildQtPackageIdentity(const char* channel)
{
    QtPackageIdentity identity;
#if defined(_WIN32)
    identity.Os = "win";
#elif defined(__APPLE__)
    identity.Os = "macos";
#elif defined(__linux__)
    identity.Os = "linux";
#endif
#if defined(_M_ARM64) || defined(__aarch64__) || defined(__arm64__)
    identity.Arch = "arm64";
#elif defined(_M_X64) || defined(__x86_64__)
    identity.Arch = "x64";
#endif
    identity.Channel = channel != nullptr ? channel : "";
    return identity;
}

std::string QtPackageName(const QtPackageIdentity& identity, const std::string& version)
{
    std::string name = "sally-qt-" + identity.Os + "-" + identity.Arch + "-v" + PlainVersion(version);
    if (!identity.Channel.empty())
        name += "-" + identity.Channel;
    return name + ".zip";
}

const GitHubReleaseAsset* FindQtPackageAsset(const GitHubReleaseInfo& release, const QtPackageIdentity& identity)
{
    if (identity.Os.empty() || identity.Arch.empty() || PlainVersion(release.TagName).empty())
        return nullptr;
    const std::string name = QtPackageName(identity, release.TagName);
    for (const GitHubReleaseAsset& asset : release.Assets)
        if (SameText(asset.Name, name))
            return &asset;
    return nullptr;
}

bool BuildQtReleaseCheckResult(const char* payload, size_t payloadSize, const std::string& installedVersionText,
                               const QtPackageIdentity& identity, QtReleaseCheck& result, std::string& error)
{
    result = QtReleaseCheck();
    if (!BuildReleaseCheckResult(payload, payloadSize, installedVersionText, GitHubAssetPlatform::Unknown, result, error))
        return false;
    GitHubReleaseInfo release;
    if (!ParseGitHubLatestReleaseJson(payload, payloadSize, release, error))
        return false;
    result.ChecksumsUrl.clear();
    result.PrimaryAssetName.clear();
    result.PrimaryAssetSize = 0;
    result.PrimaryAssetDigest.clear();
    result.CanInstall = false;
    const GitHubReleaseAsset* package = FindQtPackageAsset(release, identity);
    result.UsedDirectAssetLink = package != nullptr;
    if (package != nullptr)
    {
        result.PrimaryUrl = package->DownloadUrl;
        result.PrimaryAssetName = package->Name;
        result.PrimaryAssetSize = package->Size;
        result.PrimaryAssetDigest = package->Digest;
    }
    else
        result.PrimaryUrl = result.ReleasePageUrl;
    const std::string manifestName = "Sally-v" + PlainVersion(release.TagName) + "-packages.json";
    unsigned manifests = 0, signatures = 0;
    for (const GitHubReleaseAsset& asset : release.Assets)
    {
        const bool https = asset.DownloadUrl.compare(0, 8, "https://") == 0;
        if (asset.Name == manifestName && https)
            manifests++, result.ManifestUrl = asset.DownloadUrl;
        else if (asset.Name == manifestName + ".sig" && https)
            signatures++, result.ManifestSignatureUrl = asset.DownloadUrl;
    }
    if (manifests != 1 || signatures != 1)
        result.ManifestUrl.clear(), result.ManifestSignatureUrl.clear();
    return true;
}

namespace
{
struct Json
{
    yyjson_doc* Doc = nullptr;
    ~Json() { yyjson_doc_free(Doc); }
};

bool Field(yyjson_val* object, const char* key, std::string& out, size_t limit)
{
    yyjson_val* value = yyjson_obj_get(object, key);
    if (!yyjson_is_str(value) || yyjson_get_len(value) > limit)
        return false;
    out.assign(yyjson_get_str(value), yyjson_get_len(value));
    return true;
}

bool Lower(const std::string& text, const char* allowed, size_t low, size_t high)
{
    if (text.size() < low || text.size() > high)
        return false;
    for (char c : text)
        if (std::string_view(allowed).find(c) == std::string_view::npos)
            return false;
    return true;
}

bool RelativePath(const std::string& path)
{
    if (path == ".")
        return true;
    if (path.empty() || path.size() > 260 || path.front() == '/' || path.back() == '/')
        return false;
    size_t start = 0;
    while (start <= path.size())
    {
        const size_t end = path.find('/', start);
        const std::string part = path.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (part.empty() || part == "." || part == ".." ||
            !Lower(part, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._ -", 1, 255))
            return false;
        if (end == std::string::npos)
            break;
        start = end + 1;
    }
    return true;
}
}

bool ParsePackageManifest(std::string_view bytes, PackageManifest& manifest, std::string& error)
{
    manifest = PackageManifest();
    auto fail = [&](const char* why) { error = why; manifest = PackageManifest(); return false; };
    if (bytes.empty() || bytes.size() > 512 * 1024)
        return fail("the package manifest is empty or too large");
    Json json;
    json.Doc = yyjson_read(bytes.data(), bytes.size(), 0);
    yyjson_val* root = json.Doc ? yyjson_doc_get_root(json.Doc) : nullptr;
    if (!yyjson_is_obj(root) || yyjson_obj_size(root) != 4)
        return fail("the package manifest is not a manifest");
    yyjson_val* schema = yyjson_obj_get(root, "schema_version");
    std::string kind;
    if (!yyjson_is_uint(schema) || yyjson_get_uint(schema) != 1 || !Field(root, "kind", kind, 32) || kind != "sally-packages" ||
        !Field(root, "release_version", manifest.ReleaseVersion, 32) || !Lower(manifest.ReleaseVersion, "0123456789.", 5, 32))
        return fail("the package manifest has an unknown schema, kind or version");
    yyjson_val* packages = yyjson_obj_get(root, "packages");
    if (!yyjson_is_arr(packages) || yyjson_arr_size(packages) < 1 || yyjson_arr_size(packages) > 64)
        return fail("the package manifest lists no packages");
    std::set<std::tuple<std::string, std::string, std::string, std::string>> identities;
    std::set<std::string> names;
    size_t index, count;
    yyjson_val* item;
    yyjson_arr_foreach(packages, index, count, item)
    {
        PackageManifestEntry entry;
        yyjson_val* size = yyjson_obj_get(item, "size");
        if (!yyjson_is_obj(item) || yyjson_obj_size(item) != 9 || !Field(item, "line", entry.Line, 16) ||
            !Field(item, "os", entry.Os, 16) || !Field(item, "arch", entry.Arch, 16) || !Field(item, "channel", entry.Channel, 16) ||
            !Field(item, "name", entry.Name, 128) || !Field(item, "sha256", entry.Sha256, 64) || !Field(item, "root", entry.Root, 260) ||
            !Field(item, "entry", entry.Entry, 260) || !yyjson_is_uint(size))
            return fail("a package entry has missing or invalid fields");
        entry.Size = yyjson_get_uint(size);
        const bool native = entry.Line == "native", qt = entry.Line == "qt";
        if (!(native && entry.Os == "windows") && !(qt && (entry.Os == "windows" || entry.Os == "linux" || entry.Os == "macos")))
            return fail("a package entry has an unknown line or system");
        if (entry.Arch != "x64" && entry.Arch != "x86" && entry.Arch != "arm64")
            return fail("a package entry has an unknown architecture");
        if (!Lower(entry.Channel, "abcdefghijklmnopqrstuvwxyz", 0, 16) || !Lower(entry.Sha256, "0123456789abcdef", 64, 64))
            return fail("a package entry has an invalid channel or SHA-256");
        if (entry.Size == 0 || entry.Size > (uint64_t(1) << 31) || entry.Name.size() < 5 ||
            entry.Name.compare(entry.Name.size() - 4, 4, ".zip") != 0 || entry.Name.find_first_of("/\\") != std::string::npos)
            return fail("a package entry has an invalid name or size");
        if (!RelativePath(entry.Root) || !RelativePath(entry.Entry) || entry.Entry == ".")
            return fail("a package entry has an invalid folder or program");
        if (!identities.insert({entry.Line, entry.Os, entry.Arch, entry.Channel}).second || !names.insert(entry.Name).second)
            return fail("the package manifest lists a package twice");
        manifest.Packages.push_back(std::move(entry));
    }
    return true;
}

bool VerifyPackageManifest(std::string_view bytes, std::string_view signature, const std::vector<Supporter::PublicKey>& keys,
                           const std::string& expectedVersion, PackageManifest& manifest, std::string& error)
{
    manifest = PackageManifest();
    if (!VerifyContent(bytes, signature, keys))
    {
        error = "the package manifest's signature does not verify";
        return false;
    }
    if (!ParsePackageManifest(bytes, manifest, error))
        return false;
    if (manifest.ReleaseVersion != PlainVersion(expectedVersion))
    {
        error = "the package manifest is for another release";
        manifest = PackageManifest();
        return false;
    }
    return true;
}

const PackageManifestEntry* FindManifestPackage(const PackageManifest& manifest, const QtPackageIdentity& identity)
{
    const std::string os = identity.Os == "win" ? "windows" : identity.Os;
    for (const PackageManifestEntry& entry : manifest.Packages)
        if (entry.Line == "qt" && entry.Os == os && entry.Arch == identity.Arch && entry.Channel == identity.Channel)
            return &entry;
    return nullptr;
}
}
