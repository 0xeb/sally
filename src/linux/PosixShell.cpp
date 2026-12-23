// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef _WIN32

#include "PosixSystemServices.h"
#include "PosixPath.h"
#include "PosixSettingsServices.h"

#include "../common/SalCommandLine.h"

#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

extern char** environ;

namespace fs = std::filesystem;

namespace
{
const UINT SalShgfiUseFileAttributes = 0x000000010;
const UINT SalShgfiDisplayName = 0x000000200;
const UINT SalShgfiTypeName = 0x000000400;

bool SameGuid(const GUID& a, const GUID& b) { return std::memcmp(&a, &b, sizeof(GUID)) == 0; }

const GUID FolderDesktop = {0xB4BFCC3A, 0xDB2C, 0x424C, {0xB0, 0x29, 0x7F, 0xE9, 0x9A, 0x87, 0xC6, 0x41}};
const GUID FolderDocuments = {0xFDD39AD0, 0x238F, 0x46AF, {0xAD, 0xB4, 0x6C, 0x85, 0x48, 0x03, 0x69, 0xC7}};
const GUID FolderTemplates = {0xA63293E8, 0x664E, 0x48DB, {0xA0, 0x79, 0xDF, 0x75, 0x9E, 0x05, 0x09, 0xF7}};
const GUID FolderFonts = {0xFD228CB7, 0xAE11, 0x4AE3, {0x86, 0x4C, 0x16, 0xF3, 0x91, 0x0A, 0xB8, 0xFE}};
const GUID FolderDownloads = {0x374DE290, 0x123F, 0x4565, {0x91, 0x64, 0x39, 0xC4, 0x92, 0x5E, 0x46, 0x7B}};
const GUID FolderMusic = {0x4BD8D571, 0x6D19, 0x48D3, {0xBE, 0x97, 0x42, 0x22, 0x20, 0x08, 0x0E, 0x43}};
const GUID FolderPictures = {0x33E28130, 0x4E1E, 0x4676, {0x83, 0x5A, 0x98, 0x39, 0x5C, 0x3B, 0xC3, 0xBB}};
const GUID FolderVideos = {0x18989B1D, 0x99B5, 0x455B, {0x84, 0x1C, 0xAB, 0x7C, 0x74, 0xE4, 0xDD, 0xFC}};
const GUID FolderProfile = {0x5E6C858F, 0x0E22, 0x4760, {0x9A, 0xFE, 0xEA, 0x33, 0x17, 0xB6, 0x71, 0x73}};
const GUID FolderRoamingAppData = {0x3EB685DB, 0x65F9, 0x4CF6, {0xA0, 0x3A, 0xE3, 0xEF, 0x65, 0x72, 0x9F, 0x3D}};
const GUID FolderLocalAppData = {0xF1B32785, 0x6FBA, 0x4FCF, {0x9D, 0x55, 0x7B, 0x8E, 0x7F, 0x15, 0x70, 0x91}};

std::string Home()
{
    const char* home = std::getenv("HOME");
    return home != nullptr ? home : "/";
}

std::string XdgBase(const char* name, const char* fallback)
{
    const char* value = std::getenv(name);
    if (value != nullptr && value[0] == '/')
        return value;
    return Home() + "/" + fallback;
}

std::string XdgUserDir(const char* key, const char* fallback)
{
    std::ifstream file(XdgBase("XDG_CONFIG_HOME", ".config") + "/user-dirs.dirs");
    const std::string prefix = std::string("XDG_") + key + "_DIR=\"";
    std::string line;
    while (std::getline(file, line))
    {
        if (line.compare(0, prefix.size(), prefix) != 0)
            continue;
        std::string value = line.substr(prefix.size());
        const size_t quote = value.find('"');
        if (quote != std::string::npos)
            value.erase(quote);
        if (value.compare(0, 5, "$HOME") == 0)
            value = Home() + value.substr(5);
        if (!value.empty() && value[0] == '/')
            return value;
    }
    return Home() + "/" + fallback;
}

bool ToNative(const wchar_t* path, std::string& native)
{
    return path != nullptr && path[0] != 0 && SalPosixPathFromWide(path, native);
}

DWORD SpawnDetached(const std::vector<std::string>& arguments, const std::string& directory)
{
    std::vector<char*> argv;
    for (const std::string& a : arguments)
        argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    if (!directory.empty())
        posix_spawn_file_actions_addchdir_np(&actions, directory.c_str());
    pid_t pid = 0;
    const int error = posix_spawnp(&pid, argv[0], &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    if (error != 0)
        return SalWin32ErrorFromErrno(error);
    std::thread([pid] {
        int status;
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
        {
        }
    }).detach();
    return ERROR_SUCCESS;
}

std::string EscapePath(const std::string& path)
{
    static const char hex[] = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : path)
    {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            std::strchr("/-_.~!*'()", c) != nullptr)
            out += char(c);
        else
        {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}

bool AbsoluteParentResolved(const std::string& path, std::string& absolute)
{
    const fs::path p(path);
    std::error_code ec;
    const fs::path parent = fs::canonical(p.has_parent_path() ? p.parent_path() : fs::current_path(), ec);
    if (ec)
        return false;
    absolute = (parent / p.filename()).string();
    return true;
}

DWORD TrashOne(const std::string& path)
{
    struct stat info;
    if (lstat(path.c_str(), &info) != 0)
        return SalWin32ErrorFromErrno(errno);
    std::string absolute;
    if (!AbsoluteParentResolved(path, absolute))
        return ERROR_PATH_NOT_FOUND;
    const std::string trash = XdgBase("XDG_DATA_HOME", ".local/share") + "/Trash";
    std::error_code ec;
    fs::create_directories(trash + "/files", ec);
    fs::create_directories(trash + "/info", ec);
    if (ec)
        return SalWin32ErrorFromErrno(ec.value());
    chmod(trash.c_str(), 0700);

    const std::string base = fs::path(absolute).filename().string();
    std::string name, infoPath;
    int fd = -1;
    for (int n = 1; fd < 0 && n < 10000; n++)
    {
        name = n == 1 ? base : base + "." + std::to_string(n);
        infoPath = trash + "/info/" + name + ".trashinfo";
        fd = open(infoPath.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
        if (fd < 0 && errno != EEXIST)
            return SalWin32ErrorFromErrno(errno);
    }
    if (fd < 0)
        return ERROR_ALREADY_EXISTS;
    char date[32];
    const time_t now = time(nullptr);
    tm local;
    localtime_r(&now, &local);
    strftime(date, sizeof(date), "%Y-%m-%dT%H:%M:%S", &local);
    const std::string text = "[Trash Info]\nPath=" + EscapePath(absolute) + "\nDeletionDate=" + date + "\n";
    const bool written = write(fd, text.data(), text.size()) == ssize_t(text.size());
    close(fd);
    if (!written || rename(absolute.c_str(), (trash + "/files/" + name).c_str()) != 0)
    {
        const int error = written ? errno : EIO;
        unlink(infoPath.c_str());
        return SalWin32ErrorFromErrno(error);
    }
    return ERROR_SUCCESS;
}

class PosixShell : public IShell
{
public:
    explicit PosixShell(const wchar_t* opener)
    {
        if (opener == nullptr || opener[0] == 0)
#ifdef __APPLE__
            opener = L"/usr/bin/open";
#else
            opener = L"xdg-open";
#endif
        if (!SalPosixPathFromWide(opener, Opener))
            Opener = SalUtf8FromWide(opener);
    }

    ShellExecResult Execute(const ShellExecInfo& info) override
    {
        if (info.file == nullptr || info.file[0] == 0)
            return ShellExecResult::Error(ERROR_FILE_NOT_FOUND);
        const std::wstring verb = info.verb != nullptr ? info.verb : L"";
        if (!verb.empty() && verb != L"open" && verb != L"explore" && verb != L"runas")
            return ShellExecResult::Error(ERROR_NO_ASSOCIATION);
        std::string directory;
        if (info.directory != nullptr && info.directory[0] != 0 && !SalPosixPathFromWide(info.directory, directory))
            return ShellExecResult::Error(ERROR_PATH_NOT_FOUND);

        const std::wstring file(info.file);
        std::vector<std::string> arguments;
        std::string target;
        const bool url = file.find(L"://") != std::wstring::npos || file.compare(0, 7, L"mailto:") == 0;
        if (url)
            target = SalUtf8FromWide(file);
        else
        {
            if (!SalPosixPathFromWide(info.file, target))
                return ShellExecResult::Error(ERROR_PATH_NOT_FOUND);
            const bool bareName = target.find('/') == std::string::npos;
            if (target[0] != '/' && !directory.empty())
                target = directory + "/" + target;
            struct stat st;
            if (stat(target.c_str(), &st) != 0)
            {
                ExecutableLocation location;
                const int found = errno;
                if (!bareName || !GetPosixExecutableLocator()->FindOnPath(info.file, location).success ||
                    !SalPosixPathFromWide(location.executablePath.c_str(), target) || stat(target.c_str(), &st) != 0)
                    return ShellExecResult::Error(SalWin32ErrorFromErrno(found));
            }
            if (S_ISREG(st.st_mode) && access(target.c_str(), X_OK) == 0)
            {
                arguments.push_back(target);
                if (info.parameters != nullptr && info.parameters[0] != 0)
                {
                    std::vector<std::wstring> parts;
                    SalSplitCommandLine((std::wstring(L"x ") + info.parameters).c_str(), parts);
                    for (size_t i = 1; i < parts.size(); i++)
                        arguments.push_back(SalUtf8FromWide(parts[i]));
                }
            }
        }
        if (arguments.empty())
            arguments = {Opener, target};
        const DWORD error = SpawnDetached(arguments, directory);
        if (error != ERROR_SUCCESS)
            return ShellExecResult::Error(error);
        return ShellExecResult::Ok(reinterpret_cast<HINSTANCE>(intptr_t(42)));
    }

    ShellResult FileOperation(ShellFileOp operation, const std::vector<std::wstring>& sourcePaths,
                              const std::wstring& destPath, DWORD flags, HWND hwnd) override
    {
        (void)hwnd;
        if (sourcePaths.empty())
            return ShellResult::Error(ERROR_INVALID_PARAMETER);
        std::vector<std::string> sources;
        for (const std::wstring& s : sourcePaths)
        {
            std::string native;
            if (!ToNative(s.c_str(), native))
                return ShellResult::Error(ERROR_PATH_NOT_FOUND);
            sources.push_back(native);
        }
        if (operation == ShellFileOp::Delete)
        {
            if ((flags & OpAllowUndo) != 0)
                return MoveToRecycleBin(sourcePaths, nullptr);
            for (const std::string& s : sources)
            {
                std::error_code ec;
                if (!fs::exists(fs::symlink_status(s, ec)))
                    return ShellResult::Error(ERROR_FILE_NOT_FOUND);
                fs::remove_all(s, ec);
                if (ec)
                    return ShellResult::Error(SalWin32ErrorFromErrno(ec.value()));
            }
            return ShellResult::Ok();
        }

        std::string dest;
        if (!ToNative(destPath.c_str(), dest))
            return ShellResult::Error(ERROR_PATH_NOT_FOUND);
        const bool overwrite = (flags & OpNoConfirmation) != 0;
        if (operation == ShellFileOp::Rename)
        {
            if (sources.size() != 1)
                return ShellResult::Error(ERROR_INVALID_PARAMETER);
            if (dest.find('/') == std::string::npos)
                dest = (fs::path(sources[0]).parent_path() / dest).string();
            return Transfer(sources[0], dest, false, overwrite);
        }
        std::error_code ec;
        const bool intoDirectory = fs::is_directory(dest, ec);
        if (!intoDirectory && sources.size() != 1)
            return ShellResult::Error(ERROR_PATH_NOT_FOUND);
        for (const std::string& s : sources)
        {
            const std::string target = intoDirectory ? (fs::path(dest) / fs::path(s).filename()).string() : dest;
            const ShellResult r = Transfer(s, target, operation == ShellFileOp::Copy, overwrite);
            if (!r.success)
                return r;
        }
        return ShellResult::Ok();
    }

    ShellResult GetFileInfo(const wchar_t* path, DWORD attributes, SHFILEINFOW& info, UINT flags) override
    {
        std::memset(&info, 0, sizeof(info));
        std::string native;
        if (!ToNative(path, native))
            return ShellResult::Error(ERROR_PATH_NOT_FOUND);
        bool directory = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if ((flags & SalShgfiUseFileAttributes) == 0)
        {
            struct stat st;
            if (stat(native.c_str(), &st) != 0)
                return ShellResult::Error(SalWin32ErrorFromErrno(errno));
            directory = S_ISDIR(st.st_mode);
            info.dwAttributes = SalAttributesFromStat(st, native.c_str());
        }
        const fs::path p(native);
        if ((flags & SalShgfiDisplayName) != 0)
            Copy(info.szDisplayName, MAX_PATH, SalWideFromUtf8(p.filename().string()));
        if ((flags & SalShgfiTypeName) != 0)
        {
            std::wstring type = L"File";
            if (directory)
                type = L"File folder";
            else if (p.has_extension() && p.extension().string().size() > 1)
            {
                std::wstring ext = SalWideFromUtf8(p.extension().string().substr(1));
                for (wchar_t& c : ext)
                    c = (c >= L'a' && c <= L'z') ? wchar_t(c - 32) : c;
                type = ext + L" File";
            }
            Copy(info.szTypeName, 80, type);
        }
        return ShellResult::Ok();
    }

    ShellResult PickFolder(const FolderPickerOptions& options, std::wstring& selectedPath) override
    {
        (void)options;
        selectedPath.clear();
        return ShellResult::Error(ERROR_NOT_SUPPORTED);
    }

    ShellResult GetKnownFolderPath(const GUID& folderId, std::wstring& path) override
    {
        path.clear();
        std::string native;
        if (SameGuid(folderId, FolderRoamingAppData))
            native = XdgBase("XDG_CONFIG_HOME", ".config");
        else if (SameGuid(folderId, FolderLocalAppData))
            native = XdgBase("XDG_DATA_HOME", ".local/share");
        else if (SameGuid(folderId, FolderProfile))
            native = Home();
        else if (SameGuid(folderId, FolderDesktop))
            native = XdgUserDir("DESKTOP", "Desktop");
        else if (SameGuid(folderId, FolderDocuments))
            native = XdgUserDir("DOCUMENTS", "Documents");
        else if (SameGuid(folderId, FolderTemplates))
            native = XdgUserDir("TEMPLATES", "Templates");
        else if (SameGuid(folderId, FolderFonts))
            native = XdgBase("XDG_DATA_HOME", ".local/share") + "/fonts";
        else if (SameGuid(folderId, FolderDownloads))
            native = XdgUserDir("DOWNLOAD", "Downloads");
        else if (SameGuid(folderId, FolderMusic))
            native = XdgUserDir("MUSIC", "Music");
        else if (SameGuid(folderId, FolderPictures))
            native = XdgUserDir("PICTURES", "Pictures");
        else if (SameGuid(folderId, FolderVideos))
            native = XdgUserDir("VIDEOS", "Videos");
        else
            return ShellResult::Error(ERROR_NOT_FOUND);
        path = SalWidePathFromPosix(native);
        return ShellResult::Ok();
    }

    ShellResult MoveToRecycleBin(const std::vector<std::wstring>& paths, HWND parentWnd) override
    {
        (void)parentWnd;
        for (const std::wstring& p : paths)
        {
            std::string native;
            if (!ToNative(p.c_str(), native))
                return ShellResult::Error(ERROR_PATH_NOT_FOUND);
            const DWORD error = TrashOne(native);
            if (error != ERROR_SUCCESS)
                return ShellResult::Error(error);
        }
        return ShellResult::Ok();
    }

    ShellResult ReadShortcut(const wchar_t* shortcutPath, ShortcutInfo& info) override
    {
        info = ShortcutInfo();
        std::string native;
        if (!ToNative(shortcutPath, native))
            return ShellResult::Error(ERROR_PATH_NOT_FOUND);
        char buffer[PATH_MAX];
        const ssize_t n = readlink(native.c_str(), buffer, sizeof(buffer) - 1);
        if (n < 0)
            return ShellResult::Error(errno == EINVAL ? ERROR_NOT_SUPPORTED : SalWin32ErrorFromErrno(errno));
        buffer[n] = 0;
        info.rawTarget = SalWidePathFromPosix(buffer);
        fs::path target(buffer);
        if (target.is_relative())
            target = fs::path(native).parent_path() / target;
        info.target = SalWidePathFromPosix(target.lexically_normal().string());
        return ShellResult::Ok();
    }

    ShellResult ResolveShortcut(const wchar_t* shortcutPath, HWND owner, ShortcutInfo& info) override
    {
        (void)owner;
        return ReadShortcut(shortcutPath, info);
    }

private:
    static void Copy(wchar_t* out, size_t capacity, const std::wstring& text)
    {
        const size_t n = text.size() < capacity - 1 ? text.size() : capacity - 1;
        text.copy(out, n);
        out[n] = 0;
    }

    static ShellResult Transfer(const std::string& source, const std::string& target, bool copy, bool overwrite)
    {
        std::error_code ec;
        if (!fs::exists(fs::symlink_status(source, ec)))
            return ShellResult::Error(ERROR_FILE_NOT_FOUND);
        if (fs::exists(fs::symlink_status(target, ec)))
        {
            if (!overwrite)
                return ShellResult::Error(ERROR_ALREADY_EXISTS);
            fs::remove_all(target, ec);
            if (ec)
                return ShellResult::Error(SalWin32ErrorFromErrno(ec.value()));
        }
        if (!copy)
        {
            if (rename(source.c_str(), target.c_str()) == 0)
                return ShellResult::Ok();
            if (errno != EXDEV)
                return ShellResult::Error(SalWin32ErrorFromErrno(errno));
        }
        fs::copy(source, target, fs::copy_options::recursive | fs::copy_options::copy_symlinks, ec);
        if (ec)
            return ShellResult::Error(SalWin32ErrorFromErrno(ec.value()));
        if (!copy)
        {
            fs::remove_all(source, ec);
            if (ec)
                return ShellResult::Error(SalWin32ErrorFromErrno(ec.value()));
        }
        return ShellResult::Ok();
    }

    std::string Opener;
};

#ifdef __APPLE__
PosixShell g_posixShell(L"/usr/bin/open");
#else
PosixShell g_posixShell(L"xdg-open");
#endif
}

std::unique_ptr<IShell> CreatePosixShell(const wchar_t* opener) { return std::unique_ptr<IShell>(new PosixShell(opener)); }

IShell* GetPosixShell() { return &g_posixShell; }

#endif
