// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "SessionChannel.h"
#include "RemoteFiles.h"
#include <map>
#include <memory>

namespace winscp {
class SftpStatusError : public std::runtime_error
{
public:
    SftpStatusError(std::uint32_t code, const std::string& message) : std::runtime_error(message), code_(code) {}
    std::uint32_t Code() const noexcept { return code_; }
private: std::uint32_t code_;
};
struct RemoteFile { std::string name, longName; RemoteAttributes attributes; };
enum class SymlinkOrder { Automatic, Standard, OpenSsh };
struct SftpOptions {
    unsigned maximumVersion = 5;
    bool signedLegacyTimes = false;
    SymlinkOrder symlinkOrder = SymlinkOrder::Automatic;
    std::string filenameEncoding = "UTF-8";
};
std::string StrictUtf8Path(std::string_view);
struct SftpPathCodec {
    std::function<std::string(std::string_view)> encode = StrictUtf8Path;
    std::function<std::string(std::string_view)> decode = StrictUtf8Path;
};
struct SftpCapabilities {
    bool rename = false, symbolicLinks = false, atomicReplace = false, ownerNames = false, subsecondTimes = false;
};
// Portable TSFTPFileSystem request/handle flow. The initial protocol surface is
// Inherited SFTP versions 0 through 5, including advertised OpenSSH extensions.
class SftpFileSystem
{
public:
    class DirectoryReader {
    public:
        ~DirectoryReader();
        bool Done() const noexcept { return done_; }
        std::vector<RemoteFile> Next(const OperationContext& = {});
    private:
        friend class SftpFileSystem;
        DirectoryReader(SftpFileSystem& fs, std::string handle) : fs_(fs), handle_(std::move(handle)), generation_(fs.Generation()) {}
        SftpFileSystem& fs_;
        std::string handle_;
        bool done_ = false;
        std::uint64_t generation_;
    };
    explicit SftpFileSystem(SessionChannel& channel) : channel_(channel) {}
    void Startup(const OperationContext& = {}, const SftpOptions& = {}, SftpPathCodec = {});
    void Reset(); // only after the previous channel closed, before reconnecting
    unsigned Version() const noexcept { return version_; }
    bool Initialized() const noexcept { return initialized_; }
    std::uint64_t Generation() const noexcept { return generation_; }
    std::string Identity() const { return channel_.Identity(); }
    std::string Digest(std::string_view bytes) const { return channel_.Digest(bytes); }
    SftpCapabilities Capabilities() const noexcept;
    const std::string& HomeDirectory() const noexcept { return home_; }
    const std::map<std::string, std::string>& Extensions() const noexcept { return extensions_; }
    bool Connected() const noexcept { return channel_.Connected(); }
    void Disconnect() noexcept { channel_.Close(); }
    std::string RealPath(const std::string&, const OperationContext& = {});
    std::vector<RemoteFile> ReadDirectory(const std::string&, const OperationContext& = {});
    std::unique_ptr<DirectoryReader> OpenDirectory(const std::string&, const OperationContext& = {});
    RemoteAttributes ReadFile(const std::string&, bool followLink = true, const OperationContext& = {});
    void SetAttributes(const std::string&, const RemoteAttributes&, const OperationContext& = {});
    void CreateDirectory(const std::string&, const OperationContext& = {});
    void RemoveDirectory(const std::string&, const OperationContext& = {});
    void DeleteFile(const std::string&, const OperationContext& = {});
    void Rename(const std::string&, const std::string&, bool replace = false, const OperationContext& = {});
    std::string ReadLink(const std::string&, const OperationContext& = {});
    void CreateSymlink(const std::string& target, const std::string& link, const OperationContext& = {});
    std::string OpenFile(const std::string&, std::uint32_t flags, const OperationContext& = {});
    void CloseHandle(const std::string&, const OperationContext& = {});
    std::optional<std::string> Read(const std::string& handle, std::uint64_t offset, std::uint32_t count, const OperationContext& = {});
    void Write(const std::string& handle, std::uint64_t offset, std::string_view data, const OperationContext& = {});
private:
    struct Reply { std::uint8_t type; SftpPacket packet; };
    Reply Request(std::uint8_t type, const std::function<void(SftpPacket&)>& fields,
                  std::uint8_t expected, const OperationContext&, bool allowEof = false);
    std::vector<RemoteFile> Names(SftpPacket&);
    static void End(const SftpPacket&);
    void Path(SftpPacket&, const std::string&) const;
    SessionChannel& channel_;
    SftpRequests requests_;
    unsigned version_ = 0;
    bool initialized_ = false;
    std::uint64_t generation_ = 0;
    SftpOptions options_;
    SftpPathCodec codec_;
    std::string home_;
    std::map<std::string, std::string> extensions_;
};
}
