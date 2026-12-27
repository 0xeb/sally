// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "update/QtUpdatePrepare.h"

#include "Win32TextCodec.h"
#include "update/ReleaseChecksums.h"
#include "update/ReleaseDownload.h"
#include "update/UpdateAccess.h"
#include "update/UpdateInstall.h"
#include "update/UpdatePackage.h"
#include "update/UpdatePlatform.h"

namespace Sally::Update
{

namespace
{

std::wstring Wide(const std::string& utf8)
{
    std::wstring wide;
    Win32DecodeText(CP_UTF8, utf8, wide);
    return wide;
}

class FileSink : public IPackageSink
{
public:
    explicit FileSink(const std::wstring& path) : m_path(path) {}
    bool Open(DWORD& error) { return m_file.Open(m_path, UpdateFile::Mode::Replace, error); }
    bool Write(const BYTE* data, DWORD size, DWORD& error) override { return m_file.Write(data, size, error); }
    bool Finish(std::string& sha256, DWORD& error) override
    {
        const bool flushed = m_file.Flush(error);
        m_file.Close();
        return flushed && ComputeFileSha256(m_path, sha256, error);
    }
    void Discard() override
    {
        m_file.Close();
        DWORD ignored = 0;
        DeleteUpdateFile(m_path, ignored);
    }

private:
    std::wstring m_path;
    UpdateFile m_file;
};

std::wstring DownloadFailureText(const ReleaseFailure& failure)
{
    switch (failure.What)
    {
    case ReleaseFailure::Kind::ChecksumMismatch:
        return L"The download does not match the SHA-256 checksum the signed package list gives.";
    case ReleaseFailure::Kind::Incomplete:
        return L"The download is incomplete.";
    case ReleaseFailure::Kind::WriteFailed:
        return L"The download could not be saved (error " + std::to_wstring(failure.Code) + L").";
    case ReleaseFailure::Kind::Cancelled:
        return L"Cancelled.";
    default:
        return failure.Network.Text.empty() ? std::wstring(L"The download failed.") : failure.Network.Text;
    }
}

HttpsSink Collect(std::string& text)
{
    return [&text](const BYTE* data, DWORD size, DWORD&) {
        text.append(reinterpret_cast<const char*>(data), size);
        return true;
    };
}

bool CheckQtRelease(const std::wstring& files, const PackageManifestEntry& entry, const QtPackageIdentity& identity,
                    std::wstring& problem)
{
    const std::wstring root = entry.Root == "." ? files : JoinPath(files, Wide(entry.Root));
    const std::wstring program = JoinPath(root, Wide(entry.Entry));
    const DWORD attributes = UpdatePathAttributes(program);
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
    {
        problem = L"The package has no " + Wide(entry.Entry) + L".";
        return false;
    }
#ifdef _WIN32
    const bool windowsProgram = entry.Entry.size() > 4 && entry.Entry.compare(entry.Entry.size() - 4, 4, ".exe") == 0;
    WORD machine = 0;
    if (windowsProgram && (!ReadPeMachine(program, machine) || machine != MachineForArch(Wide(identity.Arch))))
    {
        problem = L"The package is for another processor architecture than " + Wide(identity.Arch) + L".";
        return false;
    }
#else
    (void)identity;
#endif
    return true;
}

}

bool PrepareQtUpdate(IHttpsClient& client, const QtPreparation& request, const std::vector<Supporter::PublicKey>& keys,
                     uint64_t now, IUpdateFileOps& ops, const QtPrepareProgress& progress, QtPrepared& prepared)
{
    prepared = QtPrepared();
    auto fail = [&](const std::wstring& why) {
        prepared.Error = why;
        return false;
    };
    auto report = [&](QtPrepareStage stage, unsigned long long done, unsigned long long total) {
        if (progress)
            progress(stage, done, total);
    };
    report(QtPrepareStage::Checking, 0, 0);

    const Supporter::Certificate certificate = Supporter::VerifyCertificate(request.SupporterToken, now, keys);
    if (!EvaluateUpdateAccess(certificate, now, true, true).Allowed())
        return fail(L"Installing updates from here needs an active supporter key.");

    if (request.ManifestUrl.empty() || request.SignatureUrl.empty())
        return fail(L"The release has no signed package list.");
    std::string manifestBytes;
    std::string signature;
    HttpsFailure network;
    if (!client.Get(Wide(request.ManifestUrl), NULL, 512 * 1024, Collect(manifestBytes), network) ||
        !client.Get(Wide(request.SignatureUrl), NULL, 4096, Collect(signature), network))
        return fail(network.Text.empty() ? std::wstring(L"The package list could not be read.") : network.Text);
    PackageManifest manifest;
    std::string error;
    if (!VerifyPackageManifest(manifestBytes, signature, keys, request.Version, manifest, error))
        return fail(Wide(error));
    const PackageManifestEntry* entry = FindManifestPackage(manifest, request.Identity);
    if (entry == nullptr || entry->Name != request.PackageName)
        return fail(L"The signed package list has no " + Wide(request.PackageName) + L".");

    if (request.WorkFolder.empty())
        return fail(L"There is no folder to download the update to.");
    const std::wstring staging = StagingFolderFor(request.WorkFolder, Wide(request.Version),
                                                  Wide(request.Identity.Os + "-" + request.Identity.Arch));
    DWORD code = 0;
    if (!RemoveUpdateTree(staging, ops, code) || !ops.CreateFolder(staging, code))
        return fail(L"Cannot create the folder " + staging + L" (error " + std::to_wstring(code) + L").");
    const std::wstring package = JoinPath(staging, Wide(entry->Name));
    FileSink sink(package);
    if (!sink.Open(code))
        return fail(L"Cannot write " + package + L" (error " + std::to_wstring(code) + L").");
    std::string sha256;
    ReleaseFailure failure;
    const bool downloaded = DownloadVerifiedPackage(
        client, request.PackageUrl, entry->Size, entry->Sha256, sink,
        [&](unsigned long long received, unsigned long long total) { report(QtPrepareStage::Downloading, received, total); },
        sha256, failure);
    if (!downloaded)
        return fail(DownloadFailureText(failure));

    struct Host : IUpdateHost
    {
        std::function<void(size_t, size_t)> Unpacked;
        void Log(const std::wstring&) override {}
        void Progress(InstallStage stage, size_t done, size_t total) override
        {
            if (stage == InstallStage::Unpacking && Unpacked)
                Unpacked(done, total);
        }
    } host;
    host.Unpacked = [&](size_t done, size_t total) { report(QtPrepareStage::Unpacking, done, total); };
    UpdateResult result;
    const auto check = [&](const std::wstring& files, std::wstring& problem) {
        return CheckQtRelease(files, *entry, request.Identity, problem);
    };
    const bool staged = PrepareStagedRelease(package, Wide(entry->Sha256), staging, check, ops, host, result);
    ops.RemoveFile(package, code);
    if (!staged)
        return fail(result.Message + (result.FailedPath.empty() ? std::wstring() : L"\n" + result.FailedPath));
    prepared.Staging = staging;
    prepared.Root = Wide(entry->Root);
    prepared.Entry = Wide(entry->Entry);
    return true;
}

}
