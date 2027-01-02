// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SftpFileSystem.h"
#include <limits>
#include <algorithm>

namespace winscp {
namespace {
constexpr std::uint8_t Init=1, Version=2, Open=3, Close=4, Read=5, Write=6,
    Lstat=7, Setstat=9, Opendir=11, Readdir=12, Remove=13, Mkdir=14, Rmdir=15,
    Realpath=16, Stat=17, Rename=18, Readlink=19, Symlink=20,
    Status=101, Handle=102, Data=103, Name=104, Attrs=105, Extended=200;
class HandleGuard
{
public:
    HandleGuard(SftpFileSystem& fs, std::string handle) : fs_(fs), handle_(std::move(handle)) {}
    ~HandleGuard() { if (live_ && fs_.Connected()) { try { fs_.CloseHandle(handle_); } catch (...) { fs_.Disconnect(); } } }
    const std::string& Get() const { return handle_; }
    void Close(const OperationContext& context) { fs_.CloseHandle(handle_, context); live_ = false; }
private:
    SftpFileSystem& fs_;
    std::string handle_;
    bool live_ = true;
};
}
void SftpFileSystem::End(const SftpPacket& packet)
{ if (packet.Remaining()) throw PacketError("SFTP response contains unexpected trailing fields"); }
std::string StrictUtf8Path(std::string_view value)
{
    for (std::size_t i = 0; i < value.size();) {
        const auto first = static_cast<unsigned char>(value[i++]);
        if (first > 0 && first < 128) continue;
        unsigned count, scalar, minimum;
        if (first >= 0xc2 && first <= 0xdf) { count = 1; scalar = first & 31; minimum = 128; }
        else if (first >= 0xe0 && first <= 0xef) { count = 2; scalar = first & 15; minimum = 2048; }
        else if (first >= 0xf0 && first <= 0xf4) { count = 3; scalar = first & 7; minimum = 65536; }
        else throw std::invalid_argument("Filename is not valid UTF-8");
        if (count > value.size() - i) throw std::invalid_argument("Filename contains truncated UTF-8");
        for (unsigned n = 0; n < count; ++n) {
            const auto next = static_cast<unsigned char>(value[i++]);
            if ((next & 0xc0) != 0x80) throw std::invalid_argument("Filename contains invalid UTF-8 continuation bytes");
            scalar = (scalar << 6) | (next & 63);
        }
        if (scalar < minimum || scalar > 0x10ffff || (scalar >= 0xd800 && scalar <= 0xdfff))
            throw std::invalid_argument("Filename contains an invalid Unicode scalar");
    }
    return std::string(value);
}
void SftpFileSystem::Path(SftpPacket& packet, const std::string& path) const
{
    if (path.empty() || path.find('\0') != std::string::npos) throw std::invalid_argument("Remote path is invalid");
    packet.AddString(codec_.encode(path));
}
void SftpFileSystem::Reset()
{
    if (channel_.Connected()) throw std::logic_error("A live SFTP channel cannot be reset");
    if (generation_ == UINT64_MAX) throw std::overflow_error("SFTP generation space exhausted");
    ++generation_;
    requests_.Reset(); version_ = 0; initialized_ = false; home_.clear(); extensions_.clear();
}
SftpCapabilities SftpFileSystem::Capabilities() const noexcept
{
    if (!initialized_) return {};
    return {version_ >= 2, version_ >= 3, version_ >= 5 || extensions_.count("posix-rename@openssh.com") != 0, version_ >= 4, version_ >= 4};
}
void SftpFileSystem::Startup(const OperationContext& context, const SftpOptions& options, SftpPathCodec codec)
{
    if (initialized_) throw std::logic_error("SFTP session already initialized");
    if (options.maximumVersion > 5 || static_cast<unsigned>(options.symlinkOrder) > 2)
        throw std::invalid_argument("Invalid SFTP protocol settings");
    if (!codec.encode || !codec.decode) throw std::invalid_argument("Filename converter is unavailable");
    if (generation_ == UINT64_MAX) throw std::overflow_error("SFTP generation space exhausted");
    ++generation_;
    options_ = options; codec_ = std::move(codec);
    try {
        SftpPacket packet; packet.AddByte(Init); packet.AddCardinal(options.maximumVersion);
        channel_.Send(packet, context); packet = channel_.Receive(context);
        if (packet.GetByte() != ::winscp::Version) throw PacketError("SFTP server did not send its version");
        const auto version = packet.GetCardinal();
        if (version > options.maximumVersion) throw PacketError("SFTP server selected an unsupported protocol version");
        while (packet.Remaining()) {
            auto name = packet.GetString(); auto value = packet.GetString();
            if (extensions_.size() >= 4096 || !extensions_.emplace(std::move(name), std::move(value)).second)
                throw PacketError("SFTP server sent invalid extension declarations");
        }
        version_ = version; initialized_ = true;
        home_ = RealPath(".", context);
    } catch (...) { initialized_ = false; channel_.Close(); throw; }
}
SftpFileSystem::Reply SftpFileSystem::Request(std::uint8_t type,
    const std::function<void(SftpPacket&)>& fields, std::uint8_t expected,
    const OperationContext& context, bool allowEof)
{
    if (!initialized_) throw std::logic_error("SFTP session is not initialized");
    const auto id = requests_.Reserve();
    bool sent = false;
    try {
        SftpPacket packet; packet.AddByte(type); packet.AddCardinal(id); fields(packet);
        sent = true;
        channel_.Send(packet, context); packet = channel_.Receive(context);
        const auto responseType = packet.GetByte();
        if (packet.GetCardinal() != id) throw PacketError("SFTP response belongs to a different request");
        if (responseType == Status) {
            const auto code = packet.GetCardinal(); std::string message;
            if (version_ >= 3 || packet.Remaining()) { message = packet.GetString(); packet.GetString(); }
            End(packet);
            requests_.Complete(id);
            if (code == 0 && expected == Status) return {responseType, std::move(packet)};
            if (code == 1 && allowEof) return {responseType, std::move(packet)};
            if (code == 0) throw PacketError("SFTP success status replaced required response data");
            throw SftpStatusError(code, "SFTP status " + std::to_string(code) + ": " + message);
        }
        if (responseType != expected) throw PacketError("SFTP response type does not match its request");
        requests_.Complete(id);
        return {responseType, std::move(packet)};
    } catch (const PacketError&) { requests_.Complete(id); channel_.Close(); throw; }
    catch (const SftpStatusError&) { requests_.Complete(id); throw; }
    catch (...) { requests_.Complete(id); if (sent) channel_.Close(); throw; }
}
std::vector<RemoteFile> SftpFileSystem::Names(SftpPacket& packet)
{
    try {
        const auto count = packet.GetCardinal();
        if (count > packet.Remaining() / (version_ < 4 ? 12 : 9)) throw PacketError("SFTP directory count exceeds response bounds");
        std::vector<RemoteFile> files;
        for (std::uint32_t i = 0; i < count; ++i) {
            RemoteFile file;
            try {
                file.name = codec_.decode(packet.GetString());
                if (version_ < 4) file.longName = codec_.decode(packet.GetString());
            } catch (const std::invalid_argument& failure) { throw PacketError(failure.what()); }
            file.attributes = ReadSftpAttributes(packet, version_, options_.signedLegacyTimes);
            if (file.name.empty() || file.name.find('\0') != std::string::npos)
                throw PacketError("SFTP returned an invalid name");
            files.push_back(std::move(file));
        }
        End(packet); return files;
    } catch (const PacketError&) { channel_.Close(); throw; }
}
std::string SftpFileSystem::RealPath(const std::string& path, const OperationContext& context)
{
    auto reply = Request(Realpath, [&](SftpPacket& p) { Path(p, path); }, Name, context);
    auto names = Names(reply.packet);
    if (names.size() != 1) { channel_.Close(); throw PacketError("SFTP real path is not a single name"); }
    return names.front().name;
}
std::unique_ptr<SftpFileSystem::DirectoryReader> SftpFileSystem::OpenDirectory(const std::string& path, const OperationContext& context)
{
    auto opened = Request(Opendir, [&](SftpPacket& p) { Path(p, path); }, Handle, context);
    try {
        auto handle = opened.packet.GetString(); End(opened.packet);
        return std::unique_ptr<DirectoryReader>(new DirectoryReader(*this, std::move(handle)));
    } catch (...) { channel_.Close(); throw; }
}
SftpFileSystem::DirectoryReader::~DirectoryReader()
{
    if (!handle_.empty() && fs_.Connected() && generation_ == fs_.Generation()) {
        try { fs_.CloseHandle(handle_); } catch (...) { fs_.Disconnect(); }
    }
}
std::vector<RemoteFile> SftpFileSystem::DirectoryReader::Next(const OperationContext& context)
{
    if (done_) return {};
    if (generation_ != fs_.Generation()) throw ConnectionError("Directory cursor belongs to a previous SFTP connection");
    auto reply = fs_.Request(Readdir, [&](SftpPacket& p) { p.AddString(handle_); }, Name, context, true);
    auto names = reply.type == Status ? std::vector<RemoteFile>{} : fs_.Names(reply.packet);
    if (reply.type == Status || names.empty()) {
        fs_.CloseHandle(handle_, context); handle_.clear(); done_ = true; return {};
    }
    for (const auto& file : names) if (file.name.find('/') != std::string::npos) {
        fs_.Disconnect(); throw PacketError("Directory entry contains a path");
    }
    names.erase(std::remove_if(names.begin(), names.end(), [](const RemoteFile& file) { return file.name == "." || file.name == ".."; }), names.end());
    return names;
}
std::vector<RemoteFile> SftpFileSystem::ReadDirectory(const std::string& path, const OperationContext& context)
{
    auto directory = OpenDirectory(path, context); std::vector<RemoteFile> files;
    while (!directory->Done()) {
        auto entries = directory->Next(context);
        if (entries.size() > 1000000 - files.size()) throw PacketError("Directory listing exceeds its bound");
        for (auto& entry : entries) files.push_back(std::move(entry));
    }
    return files;
}
RemoteAttributes SftpFileSystem::ReadFile(const std::string& path, bool followLink, const OperationContext& context)
{
    auto reply = Request(followLink ? Stat : Lstat, [&](SftpPacket& p) { Path(p, path); if (version_ >= 4) p.AddCardinal(0xbdu); }, Attrs, context);
    try { auto attributes = ReadSftpAttributes(reply.packet, version_, options_.signedLegacyTimes); End(reply.packet); return attributes; }
    catch (const PacketError&) { channel_.Close(); throw; }
}
void SftpFileSystem::SetAttributes(const std::string& path, const RemoteAttributes& attributes, const OperationContext& context)
{
    Request(Setstat, [&](SftpPacket& p) {
        Path(p, path);
        WriteSftpAttributes(p, attributes, version_, options_.signedLegacyTimes);
    }, Status, context);
}
void SftpFileSystem::CreateDirectory(const std::string& path, const OperationContext& context)
{ Request(Mkdir, [&](SftpPacket& p) { Path(p, path); RemoteAttributes a; a.type = RemoteFileType::Directory; WriteSftpAttributes(p, a, version_); }, Status, context); }
void SftpFileSystem::RemoveDirectory(const std::string& path, const OperationContext& context)
{ Request(Rmdir, [&](SftpPacket& p) { Path(p, path); }, Status, context); }
void SftpFileSystem::DeleteFile(const std::string& path, const OperationContext& context)
{ Request(Remove, [&](SftpPacket& p) { Path(p, path); }, Status, context); }
void SftpFileSystem::Rename(const std::string& from, const std::string& to, bool replace, const OperationContext& context)
{
    if (!Capabilities().rename) throw SftpStatusError(8, "Rename requires SFTP version 2 or later");
    if (replace && !Capabilities().atomicReplace)
        throw SftpStatusError(8, "Atomic replacement is not supported by this server");
    const bool extended = replace && extensions_.count("posix-rename@openssh.com");
    Request(extended ? Extended : ::winscp::Rename, [&](SftpPacket& p) {
        if (extended) p.AddString("posix-rename@openssh.com");
        Path(p, from); Path(p, to);
        if (!extended && version_ >= 5) p.AddCardinal(replace ? 3u : 0u);
    }, Status, context);
}
std::string SftpFileSystem::ReadLink(const std::string& path, const OperationContext& context)
{
    if (!Capabilities().symbolicLinks) throw SftpStatusError(8, "Symbolic links require SFTP version 3 or later");
    auto reply = Request(Readlink, [&](SftpPacket& p) { Path(p, path); }, Name, context);
    auto names = Names(reply.packet);
    if (names.size() != 1) { channel_.Close(); throw PacketError("SFTP readlink is not a single name"); }
    return names.front().name;
}
void SftpFileSystem::CreateSymlink(const std::string& target, const std::string& link, const OperationContext& context)
{
    if (!Capabilities().symbolicLinks) throw SftpStatusError(8, "Symbolic links require SFTP version 3 or later");
    const bool openssh = options_.symlinkOrder == SymlinkOrder::OpenSsh ||
        (options_.symlinkOrder == SymlinkOrder::Automatic && extensions_.count("posix-rename@openssh.com"));
    Request(Symlink, [&](SftpPacket& p) { Path(p, openssh ? target : link); Path(p, openssh ? link : target); }, Status, context);
}
std::string SftpFileSystem::OpenFile(const std::string& path, std::uint32_t flags, const OperationContext& context)
{
    if (flags & ~0x7fu) throw std::invalid_argument("Unknown SFTP open flags");
    auto reply = Request(Open, [&](SftpPacket& p) {
        Path(p, path);
        if (version_ < 5) p.AddCardinal(flags);
        else {
            p.AddCardinal(((flags & 1u) ? 1u : 0u) | ((flags & 2u) ? 6u : 0u));
            const auto disposition = (flags & 8u) ? (flags & 32u) ? 0u : (flags & 16u) ? 1u : 3u : (flags & 16u) ? 4u : 2u;
            p.AddCardinal(disposition | ((flags & 4u) ? 8u : 0u) | ((flags & 64u) ? 32u : 0u));
        }
        RemoteAttributes a; a.type = RemoteFileType::Regular; WriteSftpAttributes(p, a, version_);
    }, Handle, context);
    try { auto handle = reply.packet.GetString(); End(reply.packet); return handle; }
    catch (const PacketError&) { channel_.Close(); throw; }
}
void SftpFileSystem::CloseHandle(const std::string& handle, const OperationContext& context)
{ Request(Close, [&](SftpPacket& p) { p.AddString(handle); }, Status, context); }
std::optional<std::string> SftpFileSystem::Read(const std::string& handle, std::uint64_t offset,
    std::uint32_t count, const OperationContext& context)
{
    if (count == 0 || count > 32768) throw std::invalid_argument("Invalid SFTP read block size");
    auto reply = Request(::winscp::Read, [&](SftpPacket& p) { p.AddString(handle); p.AddInt64(offset); p.AddCardinal(count); }, Data, context, true);
    if (reply.type == Status) return std::nullopt;
    try {
        auto data = reply.packet.GetString(); End(reply.packet);
        if (data.empty() || data.size() > count) throw PacketError("SFTP read returned an invalid block size");
        return data;
    } catch (const PacketError&) { channel_.Close(); throw; }
}
void SftpFileSystem::Write(const std::string& handle, std::uint64_t offset, std::string_view data, const OperationContext& context)
{
    if (data.size() > 32768) throw std::invalid_argument("Invalid SFTP write block size");
    Request(::winscp::Write, [&](SftpPacket& p) { p.AddString(handle); p.AddInt64(offset); p.AddString(data); }, Status, context);
}
}
