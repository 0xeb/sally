// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "LocalFiles.h"
#include <cstdio>
#include <cerrno>
#include <system_error>
#include <random>
#include <sstream>
#include <algorithm>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#undef CreateDirectory
#include <io.h>
#include <fcntl.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace winscp {
namespace fs = std::filesystem;
namespace {
[[noreturn]] void IoError(const char* message)
{
#ifdef _WIN32
    throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), message);
#else
    throw std::system_error(errno, std::generic_category(), message);
#endif
}
FILE* OpenNative(const fs::path& path, bool output, bool resume = false)
{
#ifdef _WIN32
    HANDLE handle = CreateFileW(path.c_str(), output ? GENERIC_WRITE : GENERIC_READ,
        output ? 0 : FILE_SHARE_READ, nullptr, output && !resume ? CREATE_NEW : OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (handle == INVALID_HANDLE_VALUE) IoError("Opening local transfer file failed");
    BY_HANDLE_FILE_INFORMATION information;
    if (!GetFileInformationByHandle(handle, &information) ||
        (information.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY))) {
        CloseHandle(handle); throw std::runtime_error("Local transfer source is not a regular file");
    }
    const int fd = _open_osfhandle(reinterpret_cast<intptr_t>(handle), _O_BINARY | (output ? _O_WRONLY | (resume ? _O_APPEND : 0) : _O_RDONLY));
    if (fd < 0) { CloseHandle(handle); throw std::runtime_error("Opening local transfer stream failed"); }
    FILE* file = _fdopen(fd, output ? (resume ? "ab" : "wb") : "rb");
    if (!file) { _close(fd); throw std::runtime_error("Opening local transfer stream failed"); }
#else
    const int fd = open(path.c_str(), O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK |
        (output ? (resume ? O_WRONLY | O_APPEND : O_WRONLY | O_CREAT | O_EXCL) : O_RDONLY), 0600);
    if (fd < 0) IoError("Opening local transfer file failed");
    struct stat information;
    if (fstat(fd, &information) != 0 || !S_ISREG(information.st_mode)) {
        close(fd); throw std::runtime_error("Local transfer source is not a regular file");
    }
    FILE* file = fdopen(fd, output ? (resume ? "ab" : "wb") : "rb");
    if (!file) { close(fd); throw std::runtime_error("Opening local transfer stream failed"); }
#endif
    return file;
}
class FileBuffer final : public std::streambuf
{
public:
    explicit FileBuffer(FILE* file) : file_(file) {}
    ~FileBuffer() override { if (file_) fclose(file_); }
    void DurableFlush()
    {
        if (fflush(file_) != 0) throw std::runtime_error("Flushing local transfer file failed");
#ifdef _WIN32
        if (_commit(_fileno(file_)) != 0) throw std::runtime_error("Committing local transfer file failed");
#else
        if (fsync(fileno(file_)) != 0) throw std::runtime_error("Committing local transfer file failed");
#endif
    }
protected:
    std::streamsize xsgetn(char* bytes, std::streamsize count) override
    {
        const auto read = fread(bytes, 1, static_cast<std::size_t>(count), file_);
        if (ferror(file_)) throw std::runtime_error("Reading local file failed");
        return static_cast<std::streamsize>(read);
    }
    int_type underflow() override
    {
        const auto byte = fgetc(file_);
        if (byte == EOF) { if (ferror(file_)) throw std::runtime_error("Reading local file failed"); return traits_type::eof(); }
        if (ungetc(byte, file_) == EOF) throw std::runtime_error("Buffering local file failed");
        return traits_type::to_int_type(static_cast<char>(byte));
    }
    int_type uflow() override
    {
        const auto byte = fgetc(file_);
        if (byte == EOF) { if (ferror(file_)) throw std::runtime_error("Reading local file failed"); return traits_type::eof(); }
        return traits_type::to_int_type(static_cast<char>(byte));
    }
    std::streamsize xsputn(const char* bytes, std::streamsize count) override
    { return static_cast<std::streamsize>(fwrite(bytes, 1, static_cast<std::size_t>(count), file_)); }
    int_type overflow(int_type byte) override
    { return traits_type::eq_int_type(byte, traits_type::eof()) ? traits_type::not_eof(byte) : (fputc(traits_type::to_char_type(byte), file_) == EOF ? traits_type::eof() : byte); }
    int sync() override { return fflush(file_); }
    pos_type seekoff(off_type offset, std::ios_base::seekdir direction, std::ios_base::openmode) override
    {
        const auto origin = direction == std::ios::beg ? SEEK_SET : direction == std::ios::cur ? SEEK_CUR : SEEK_END;
#ifdef _WIN32
        if (_fseeki64(file_, offset, origin) != 0) return pos_type(off_type(-1));
        return pos_type(_ftelli64(file_));
#else
        if (fseeko(file_, offset, origin) != 0) return pos_type(off_type(-1));
        return pos_type(ftello(file_));
#endif
    }
    pos_type seekpos(pos_type position, std::ios_base::openmode mode) override
    { return seekoff(off_type(position), std::ios::beg, mode); }
private: FILE* file_;
};
class Input final : public std::istream
{
public: explicit Input(FILE* file) : std::istream(nullptr), buffer_(file) { rdbuf(&buffer_); }
private: FileBuffer buffer_;
};
class OutputStream final : public std::ostream
{
public:
    explicit OutputStream(FILE* file) : std::ostream(nullptr), buffer_(file) { rdbuf(&buffer_); }
    void DurableFlush() { flush(); if (!*this) throw std::runtime_error("Writing local file failed"); buffer_.DurableFlush(); }
private: FileBuffer buffer_;
};
void SetTime(const fs::path& path, RemoteTime time)
{
    if (time.nanoseconds >= 1000000000) throw std::invalid_argument("Invalid local timestamp");
#ifdef _WIN32
    if (time.seconds < -11644473600LL || time.seconds > 1833029933770LL)
        throw std::invalid_argument("Local timestamp is out of range");
    const auto seconds = static_cast<std::uint64_t>(time.seconds + 11644473600LL);
    if (seconds > ((std::numeric_limits<std::uint64_t>::max)() - time.nanoseconds / 100) / 10000000)
        throw std::invalid_argument("Local timestamp is out of range");
    const auto ticks = seconds * 10000000 + time.nanoseconds / 100;
    FILETIME modified = {static_cast<DWORD>(ticks), static_cast<DWORD>(ticks >> 32)};
    HANDLE file = CreateFileW(path.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (file == INVALID_HANDLE_VALUE) IoError("Opening local file for timestamp update failed");
    const bool result = SetFileTime(file, nullptr, nullptr, &modified) != 0;
    const auto error = GetLastError(); CloseHandle(file); SetLastError(error);
    if (!result) IoError("Updating local timestamp failed");
#else
    timespec times[2] = {{0, UTIME_OMIT}, {static_cast<time_t>(time.seconds), static_cast<long>(time.nanoseconds)}};
    if (utimensat(AT_FDCWD, path.c_str(), times, AT_SYMLINK_NOFOLLOW) != 0) IoError("Updating local timestamp failed");
#endif
}
void ChangeAttributes(const fs::path& path, std::optional<bool> readOnly, bool clearArchive)
{
#ifdef _WIN32
    HANDLE handle = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (handle == INVALID_HANDLE_VALUE) IoError("Opening local attributes failed");
    FILE_BASIC_INFO info{};
    bool success = GetFileInformationByHandleEx(handle, FileBasicInfo, &info, sizeof(info)) != FALSE;
    if (success && (info.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) { CloseHandle(handle); throw std::runtime_error("Local attribute target is a link"); }
    if (success) {
        if (readOnly) { if (*readOnly) info.FileAttributes |= FILE_ATTRIBUTE_READONLY; else info.FileAttributes &= ~FILE_ATTRIBUTE_READONLY; }
        if (clearArchive) info.FileAttributes &= ~FILE_ATTRIBUTE_ARCHIVE;
        if (!info.FileAttributes) info.FileAttributes = FILE_ATTRIBUTE_NORMAL;
        info.CreationTime = {}; info.LastAccessTime = {}; info.LastWriteTime = {}; info.ChangeTime = {};
        success = SetFileInformationByHandle(handle, FileBasicInfo, &info, sizeof(info)) != FALSE;
    }
    const auto error = GetLastError(); CloseHandle(handle); SetLastError(error);
    if (!success) IoError("Updating local attributes failed");
#else
    if (clearArchive) throw std::invalid_argument("Archive-bit clearing is available only on Windows");
    const auto descriptor = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC);
    if (descriptor < 0) IoError("Opening local attributes failed");
    struct stat info;
    bool success = fstat(descriptor, &info) == 0;
    if (success && !S_ISREG(info.st_mode) && !S_ISDIR(info.st_mode)) { close(descriptor); throw std::runtime_error("Local attribute target is not an ordinary file or directory"); }
    if (success && readOnly) success = fchmod(descriptor, *readOnly ? info.st_mode & ~0222 : info.st_mode | 0200) == 0;
    const auto error = errno; close(descriptor); errno = error;
    if (!success) IoError("Updating local attributes failed");
#endif
}
template<class Function> void Metadata(Function function, bool ignorePermissionErrors)
{
    try { function(); }
    catch (const std::system_error& error) {
        if (!ignorePermissionErrors || (error.code() != std::errc::permission_denied && error.code() != std::errc::operation_not_permitted)) throw;
    }
}
#ifdef _WIN32
struct ReadOnlyDestination {
    HANDLE handle = INVALID_HANDLE_VALUE;
    fs::path path, backup;
    bool backupCreated = false;
    BY_HANDLE_FILE_INFORMATION identity{};
    DWORD original = 0;
    bool changed = false;
    bool Restore() noexcept {
        if (!changed) return true;
        HANDLE target = handle;
        const bool reopened = target == INVALID_HANDLE_VALUE;
        if (reopened) target = CreateFileW((backupCreated ? backup : path).c_str(), FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (target == INVALID_HANDLE_VALUE) return false;
        BY_HANDLE_FILE_INFORMATION current{};
        const bool same = GetFileInformationByHandle(target, &current) && !(current.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
            current.dwVolumeSerialNumber == identity.dwVolumeSerialNumber && current.nFileIndexHigh == identity.nFileIndexHigh && current.nFileIndexLow == identity.nFileIndexLow;
        FILE_BASIC_INFO info{}; info.FileAttributes = original;
        bool removed = true;
        if (same && backupCreated) { removed = DeleteFileW(backup.c_str()) != FALSE; if (removed) backupCreated = false; }
        const bool restored = same && SetFileInformationByHandle(target, FileBasicInfo, &info, sizeof(info));
        if (reopened) CloseHandle(target);
        if (restored) changed = false;
        return restored && removed;
    }
    ~ReadOnlyDestination() { Restore(); if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
    void Prepare(const fs::path& targetPath, bool replace, const fs::path& staging) {
        if (!replace) return;
        path = targetPath;
        const auto attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES) {
            if (GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND) return;
            IoError("Reading overwrite attributes failed");
        }
        if (!(attributes & FILE_ATTRIBUTE_READONLY)) return;
        handle = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (handle == INVALID_HANDLE_VALUE) IoError("Opening read-only overwrite target failed");
        FILE_BASIC_INFO info{};
        if (!GetFileInformationByHandle(handle, &identity)) IoError("Reading overwrite file identity failed");
        if (!GetFileInformationByHandleEx(handle, FileBasicInfo, &info, sizeof(info))) IoError("Reading overwrite attributes failed");
        if (info.FileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) throw std::runtime_error("Read-only overwrite target is not an ordinary file");
        original = info.FileAttributes;
        if (!(original & FILE_ATTRIBUTE_READONLY)) return;
        if (identity.nNumberOfLinks > 1) { backup = staging; backup += ".readonly-backup.filepart"; }
        info = {}; info.FileAttributes = original & ~FILE_ATTRIBUTE_READONLY;
        if (!info.FileAttributes) info.FileAttributes = FILE_ATTRIBUTE_NORMAL;
        if (!SetFileInformationByHandle(handle, FileBasicInfo, &info, sizeof(info))) IoError("Making overwrite target writable failed");
        changed = true;
        CloseHandle(handle); handle = INVALID_HANDLE_VALUE;
        if (!backup.empty()) {
            if (!CreateHardLinkW(backup.c_str(), path.c_str(), nullptr)) IoError("Retaining linked overwrite identity failed");
            backupCreated = true;
            HANDLE check = CreateFileW(backup.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
            BY_HANDLE_FILE_INFORMATION current{};
            const bool same = check != INVALID_HANDLE_VALUE && GetFileInformationByHandle(check, &current) &&
                current.dwVolumeSerialNumber == identity.dwVolumeSerialNumber && current.nFileIndexHigh == identity.nFileIndexHigh && current.nFileIndexLow == identity.nFileIndexLow;
            if (check != INVALID_HANDLE_VALUE) CloseHandle(check);
            if (!same) throw std::runtime_error("Read-only overwrite target changed before publication");
        }
    }
};
#endif
class Output final : public LocalOutput
{
public:
    Output(fs::path destination, fs::path temporary, FILE* file)
        : destination_(std::move(destination)), temporary_(std::move(temporary)), stream_(std::make_unique<OutputStream>(file)) {}
    ~Output() override {
        stream_.reset();
        if (!temporary_.empty()) {
#ifdef _WIN32
            try { if (readOnly_ && *readOnly_) ChangeAttributes(temporary_, false, false); } catch (...) {}
#endif
            std::error_code error; fs::remove(temporary_, error);
        }
    }
    std::ostream& Stream() override { if (!stream_) throw std::logic_error("Local output is already closed"); return *stream_; }
    void SetModified(RemoteTime time) override { modified_ = time; }
    void SetReadOnly(bool value) override { readOnly_ = value; }
    void KeepPartial() override
    {
        if (temporary_.empty()) throw std::logic_error("Local output has already been published or retained");
        const auto partial = temporary_; temporary_.clear();
        if (stream_) { stream_->DurableFlush(); stream_.reset(); }
        if (readOnly_ && *readOnly_) ChangeAttributes(partial, false, false);
    }
    void Commit(bool replace, bool ignorePermissionErrors) override
    {
        if (!stream_) throw std::logic_error("Local output is already closed");
        stream_->DurableFlush(); stream_.reset();
        if (modified_) Metadata([&] { SetTime(temporary_, *modified_); }, ignorePermissionErrors);
        if (readOnly_) Metadata([&] { ChangeAttributes(temporary_, readOnly_, false); }, ignorePermissionErrors);
#ifdef _WIN32
        ReadOnlyDestination writable; writable.Prepare(destination_, replace, temporary_);
        if (!MoveFileExW(temporary_.c_str(), destination_.c_str(), MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0))) {
            const auto error = GetLastError();
            if (!writable.Restore()) throw std::runtime_error("Publication failed and read-only rollback could not complete");
            SetLastError(error);
            IoError("Publishing completed download failed");
        }
        if (writable.backupCreated) {
            if (!writable.Restore()) { temporary_.clear(); throw std::runtime_error("Download was published but original linked-file cleanup could not complete"); }
        } else writable.changed = false;
#else
        if (replace) fs::rename(temporary_, destination_);
        else { fs::create_hard_link(temporary_, destination_); std::error_code error; fs::remove(temporary_, error); }
#endif
        temporary_.clear();
    }
private:
    fs::path destination_, temporary_;
    std::unique_ptr<OutputStream> stream_;
    std::optional<RemoteTime> modified_;
    std::optional<bool> readOnly_;
};
std::string Nonce()
{
    std::random_device random; std::ostringstream name; name << std::hex << random() << random(); return name.str();
}
}
bool TemporaryTransferFile(const std::string& path)
{
    for (const auto* suffix : {".filepart", ".filepart.sally-resume"}) {
        const std::string_view value(suffix);
        if (path.size() >= value.size() && path.compare(path.size() - value.size(), value.size(), value) == 0) return true;
    }
    return false;
}
LocalFiles::LocalFiles(fs::path root) : root_(fs::canonical(root))
{ if (!fs::is_directory(root_)) throw std::invalid_argument("Local root is not a directory"); }
fs::path LocalFiles::Resolve(const std::string& name) const
{
#ifdef _WIN32
    if (name.find('\\') != std::string::npos) throw std::invalid_argument("Remote file name contains a Windows separator");
#endif
    const auto relative = fs::u8path(name);
    if (name.empty() || relative.is_absolute() || relative.has_root_name() || relative.has_root_directory() || name.find('\0') != std::string::npos)
        throw std::invalid_argument("Local transfer name is not relative");
    auto path = root_;
    for (auto part = relative.begin(); part != relative.end(); ++part) {
        if (*part == "." || *part == ".." || part->empty()) throw std::invalid_argument("Local transfer name has invalid components");
#ifdef _WIN32
        const auto text = part->native();
        if (text.find_first_of(L"<>:\"|?*") != std::wstring::npos || text.back() == L'.' || text.back() == L' ')
            throw std::invalid_argument("Remote name is not representable on Windows");
        if (std::any_of(text.begin(), text.end(), [](wchar_t ch) { return ch < 32; }))
            throw std::invalid_argument("Remote name contains a Windows control character");
        auto stem = text.substr(0, text.find(L'.'));
        while (!stem.empty() && stem.back() == L' ') stem.pop_back();
        for (auto& ch : stem) if (ch >= L'a' && ch <= L'z') ch -= 32;
        if (stem == L"CON" || stem == L"PRN" || stem == L"AUX" || stem == L"NUL" ||
            (stem.size() == 4 && (stem.compare(0, 3, L"COM") == 0 || stem.compare(0, 3, L"LPT") == 0) && stem[3] >= L'1' && stem[3] <= L'9'))
            throw std::invalid_argument("Remote name is a reserved Windows device");
#endif
        path /= *part;
        if (std::next(part) != relative.end()) {
            std::error_code error; const auto status = fs::symlink_status(path, error);
            if (error && error != std::errc::no_such_file_or_directory) throw fs::filesystem_error("Checking local parent failed", path, error);
            if (!error && status.type() != fs::file_type::not_found && status.type() != fs::file_type::directory)
                throw std::runtime_error("Local transfer parent is not an ordinary directory");
        }
    }
    return path;
}
std::optional<TreeEntry> LocalFiles::ReadFile(const std::string& name, bool followFileLink) const
{
    const auto path = followFileLink ? fs::canonical(Resolve(name)) : Resolve(name);
    TreeEntry entry; entry.path = name;
#ifdef _WIN32
    HANDLE file = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        if (GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND) return std::nullopt;
        IoError("Reading local metadata failed");
    }
    BY_HANDLE_FILE_INFORMATION info;
    const auto success = GetFileInformationByHandle(file, &info); const auto error = GetLastError();
    CloseHandle(file); SetLastError(error); if (!success) IoError("Reading local metadata failed");
    entry.type = (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ? RemoteFileType::Symlink :
        (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? RemoteFileType::Directory : RemoteFileType::Regular;
    entry.size = (std::uint64_t(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
    const auto ticks = (std::uint64_t(info.ftLastWriteTime.dwHighDateTime) << 32) | info.ftLastWriteTime.dwLowDateTime;
    entry.modified = RemoteTime{static_cast<std::int64_t>(ticks / 10000000) - 11644473600LL, static_cast<std::uint32_t>(ticks % 10000000) * 100};
    entry.precisionNanoseconds = 100;
    entry.readOnly = (info.dwFileAttributes & FILE_ATTRIBUTE_READONLY) != 0;
    entry.archive = (info.dwFileAttributes & FILE_ATTRIBUTE_ARCHIVE) != 0;
#else
    struct stat info;
    if (lstat(path.c_str(), &info) != 0) { if (errno == ENOENT || errno == ENOTDIR) return std::nullopt; IoError("Reading local metadata failed"); }
    entry.type = S_ISLNK(info.st_mode) ? RemoteFileType::Symlink : S_ISDIR(info.st_mode) ? RemoteFileType::Directory :
        S_ISREG(info.st_mode) ? RemoteFileType::Regular : RemoteFileType::Special;
    entry.size = static_cast<std::uint64_t>(info.st_size);
    entry.permissions = static_cast<std::uint32_t>(info.st_mode & 07777);
    entry.readOnly = (info.st_mode & 0200) == 0;
#ifdef __APPLE__
    entry.modified = RemoteTime{info.st_mtimespec.tv_sec, static_cast<std::uint32_t>(info.st_mtimespec.tv_nsec)};
#else
    entry.modified = RemoteTime{info.st_mtim.tv_sec, static_cast<std::uint32_t>(info.st_mtim.tv_nsec)};
#endif
    entry.precisionNanoseconds = 1;
#endif
    return entry;
}
std::unique_ptr<LocalFiles::DirectoryReader> LocalFiles::OpenDirectory(const std::string& directory, const OperationContext& context) const
{
    if (context.cancelled && context.cancelled()) throw OperationCancelled();
    const auto path = directory.empty() ? root_ : Resolve(directory);
    if (!directory.empty()) {
        const auto info = ReadFile(directory);
        if (!info || info->type != RemoteFileType::Directory) throw std::runtime_error("Local directory changed during scan");
    }
    return std::unique_ptr<DirectoryReader>(new DirectoryReader(*this, directory, path));
}
std::optional<TreeEntry> LocalFiles::DirectoryReader::Next(const OperationContext& context)
{
    if (context.cancelled && context.cancelled()) throw OperationCancelled();
    if (Done()) return {};
    const auto leaf = iterator_->path().filename().u8string(); ++iterator_;
    if (TemporaryTransferFile(leaf)) return {};
    const auto name = directory_.empty() ? leaf : directory_ + '/' + leaf;
    auto entry = files_.ReadFile(name);
    if (!entry) throw std::runtime_error("Local file disappeared during scan");
    if (std::count(name.begin(), name.end(), '/') > 256) throw std::runtime_error("Local scan exceeded its bound");
    return entry;
}
std::vector<TreeEntry> LocalFiles::ReadDirectory(const std::string& directory, const OperationContext& context) const
{
    auto cursor = OpenDirectory(directory, context); std::vector<TreeEntry> result;
    while (!cursor->Done()) {
        auto entry = cursor->Next(context);
        if (result.size() >= 1000000) throw std::runtime_error("Local scan exceeded its bound");
        if (entry) result.push_back(std::move(*entry));
    }
    return result;
}
std::vector<TreeEntry> LocalFiles::ReadTree(const OperationContext& context) const
{
    std::vector<TreeEntry> result;
    std::vector<std::string> directories{std::string()};
    while (!directories.empty()) {
        auto directory = std::move(directories.back()); directories.pop_back();
        for (auto& entry : ReadDirectory(directory, context)) {
            if (result.size() >= 1000000) throw std::runtime_error("Local scan exceeded its bound");
            if (entry.type == RemoteFileType::Directory) directories.push_back(entry.path);
            result.push_back(std::move(entry));
        }
    }
    return result;
}
std::unique_ptr<std::istream> LocalFiles::OpenRead(const std::string& name, bool followFileLink) const
{ return std::make_unique<Input>(OpenNative(followFileLink ? fs::canonical(Resolve(name)) : Resolve(name), false)); }
std::string LocalFiles::FileLinkTarget(const std::string& name) const { return fs::canonical(Resolve(name)).u8string(); }
std::unique_ptr<LocalOutput> LocalFiles::BeginWrite(const std::string& name) const
{
    const auto destination = Resolve(name);
    for (int attempt = 0; attempt < 16; ++attempt) {
        const auto temporary = destination.parent_path() / fs::u8path(".winscp-" + Nonce() + ".filepart");
        try { return std::make_unique<Output>(destination, temporary, OpenNative(temporary, true)); }
        catch (const std::system_error& error) {
            if (error.code() != std::errc::file_exists
#ifdef _WIN32
                && error.code().value() != ERROR_FILE_EXISTS && error.code().value() != ERROR_ALREADY_EXISTS
#endif
                ) throw;
        }
    }
    throw std::runtime_error("Cannot allocate a unique download temporary file");
}
std::unique_ptr<LocalOutput> LocalFiles::BeginDurableWrite(const std::string& destination, const std::string& partial, bool resume) const
{
    const auto target = Resolve(destination), temporary = Resolve(partial);
    if (target == temporary || target.parent_path() != temporary.parent_path()) throw std::invalid_argument("Durable output requires a separate partial beside its destination");
    return std::make_unique<Output>(target, temporary, OpenNative(temporary, true, resume));
}
void LocalFiles::CreateDirectory(const std::string& name) const
{ if (!fs::create_directory(Resolve(name))) throw std::runtime_error("Local directory already exists"); }
void LocalFiles::Remove(const std::string& name) const
{ if (!fs::remove(Resolve(name))) throw std::runtime_error("Local item disappeared before delete"); }
void LocalFiles::SetModified(const std::string& name, RemoteTime time) const { SetTime(Resolve(name), time); }
void LocalFiles::SetReadOnly(const std::string& name, bool value) const { ChangeAttributes(Resolve(name), value, false); }
void LocalFiles::ClearArchive(const std::string& name, bool followFileLink) const { ChangeAttributes(followFileLink ? fs::canonical(Resolve(name)) : Resolve(name), {}, true); }
}
