// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SessionLog.h"
#include <cstdio>
#include <system_error>
#include <vector>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <aclapi.h>
#include <io.h>
#include <fcntl.h>
#else
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#endif
namespace winscp {
namespace {
class DiagnosticFile final : public LogOutput {
public:
    explicit DiagnosticFile(FILE* file) : file_(file) {}
    ~DiagnosticFile() override { if (file_) fclose(file_); }
    std::uint64_t Size() const override {
#ifdef _WIN32
        const auto at = _ftelli64(file_);
#else
        const auto at = ftello(file_);
#endif
        if (at < 0) throw std::runtime_error("Reading diagnostic log position failed");
        return static_cast<std::uint64_t>(at);
    }
    void Write(std::string_view text) override {
        if (fwrite(text.data(), 1, text.size(), file_) != text.size() || fflush(file_)) throw std::runtime_error("Writing diagnostic log failed");
    }
    FILE* file_;
};
#ifdef _WIN32
struct PrivateAcl {
    PACL acl = nullptr; SECURITY_DESCRIPTOR descriptor{}; SECURITY_ATTRIBUTES attributes{};
    PrivateAcl() {
        HANDLE token = nullptr; if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) throw std::runtime_error("Reading log owner failed");
        DWORD count = 0; GetTokenInformation(token, TokenUser, nullptr, 0, &count); std::vector<BYTE> user(count);
        const bool read = count && GetTokenInformation(token, TokenUser, user.data(), count, &count); CloseHandle(token);
        if (!read) throw std::runtime_error("Reading log owner failed");
        alignas(DWORD) BYTE system[SECURITY_MAX_SID_SIZE]; DWORD systemSize = sizeof(system);
        if (!CreateWellKnownSid(WinLocalSystemSid, nullptr, system, &systemSize)) throw std::runtime_error("Creating private log ACL failed");
        EXPLICIT_ACCESSW access[2]{};
        for (auto& entry : access) { entry.grfAccessPermissions = FILE_ALL_ACCESS; entry.grfAccessMode = SET_ACCESS; entry.grfInheritance = NO_INHERITANCE; entry.Trustee.TrusteeForm = TRUSTEE_IS_SID; entry.Trustee.TrusteeType = TRUSTEE_IS_USER; }
        access[0].Trustee.ptstrName = reinterpret_cast<LPWSTR>(reinterpret_cast<TOKEN_USER*>(user.data())->User.Sid);
        access[1].Trustee.ptstrName = reinterpret_cast<LPWSTR>(system);
        if (SetEntriesInAclW(2, access, nullptr, &acl) != ERROR_SUCCESS) throw std::runtime_error("Creating private log ACL failed");
        if (!InitializeSecurityDescriptor(&descriptor, SECURITY_DESCRIPTOR_REVISION) || !SetSecurityDescriptorDacl(&descriptor, TRUE, acl, FALSE)) { LocalFree(acl); acl = nullptr; throw std::runtime_error("Creating private log descriptor failed"); }
        if (!SetSecurityDescriptorControl(&descriptor, SE_DACL_PROTECTED, SE_DACL_PROTECTED)) { LocalFree(acl); acl = nullptr; throw std::runtime_error("Protecting private log access failed"); }
        attributes = {sizeof(attributes), &descriptor, FALSE};
    }
    ~PrivateAcl() { if (acl) LocalFree(acl); }
};
#endif
}
std::unique_ptr<LogOutput> BeginDiagnosticFile(const std::filesystem::path& path, std::string_view header, bool truncate)
{
    bool created = true; int descriptor = -1;
    std::filesystem::create_directories(path.parent_path());
#ifdef _WIN32
    PrivateAcl security;
    const auto flags = FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN;
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE | WRITE_DAC, FILE_SHARE_READ, &security.attributes, CREATE_NEW, flags, nullptr);
    if (handle == INVALID_HANDLE_VALUE && (GetLastError() == ERROR_FILE_EXISTS || GetLastError() == ERROR_ALREADY_EXISTS)) {
        created = false; handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE | WRITE_DAC, FILE_SHARE_READ, nullptr, OPEN_EXISTING, flags, nullptr);
    }
    if (handle == INVALID_HANDLE_VALUE) throw std::runtime_error("Opening private diagnostic log failed");
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(handle, &info) || (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) || info.nNumberOfLinks != 1) {
        CloseHandle(handle); throw std::runtime_error("Diagnostic log is not an ordinary singly linked file");
    }
    descriptor = _open_osfhandle(reinterpret_cast<intptr_t>(handle), _O_RDWR | _O_BINARY);
    if (descriptor < 0) { CloseHandle(handle); throw std::runtime_error("Opening diagnostic stream failed"); }
    FILE* file = _fdopen(descriptor, "r+b");
#else
    descriptor = open(path.c_str(), O_RDWR | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (descriptor < 0 && errno == EEXIST) { created = false; descriptor = open(path.c_str(), O_RDWR | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC); }
    if (descriptor < 0) throw std::runtime_error("Opening private diagnostic log failed");
    struct stat info;
    if (fstat(descriptor, &info) || !S_ISREG(info.st_mode) || info.st_nlink != 1 || info.st_uid != geteuid()) {
        close(descriptor); throw std::runtime_error("Diagnostic log is not an owned ordinary singly linked file");
    }
    FILE* file = fdopen(descriptor, "r+b");
#endif
    if (!file) {
#ifdef _WIN32
        _close(descriptor);
#else
        close(descriptor);
#endif
        throw std::runtime_error("Opening diagnostic stream failed");
    }
    auto output = std::make_unique<DiagnosticFile>(file);
    if (!created) {
        std::string existing(header.size(), '\0');
        if (fread(existing.data(), 1, existing.size(), file) != existing.size() || existing != header) throw std::runtime_error("An unrelated diagnostic slot was retained");
    }
#ifdef _WIN32
    if (SetSecurityInfo(reinterpret_cast<HANDLE>(_get_osfhandle(descriptor)), SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, nullptr, nullptr, security.acl, nullptr) != ERROR_SUCCESS)
        throw std::runtime_error("Setting private diagnostic log access failed");
    if (truncate && _chsize_s(descriptor, 0)) throw std::runtime_error("Rotating diagnostic log failed");
    if (_fseeki64(file, 0, truncate || created ? SEEK_SET : SEEK_END)) throw std::runtime_error("Seeking diagnostic log failed");
#else
    if (fchmod(descriptor, 0600)) throw std::runtime_error("Setting private diagnostic log access failed");
    if (truncate && ftruncate(descriptor, 0)) throw std::runtime_error("Rotating diagnostic log failed");
    if (fseeko(file, 0, truncate || created ? SEEK_SET : SEEK_END)) throw std::runtime_error("Seeking diagnostic log failed");
#endif
    if (created || truncate) output->Write(header);
    return output;
}
}
