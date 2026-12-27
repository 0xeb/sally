// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "update/UpdatePlatform.h"

#include "ExtendedLengthPath.h"
#include "update/ReleaseChecksums.h"
#include "update/UpdatePackage.h"
#include "update/UpdateProcesses.h"

#include "Win32TextCodec.h"

#include <bcrypt.h>
#include <shlobj.h>
#include <tlhelp32.h>

#include <vector>

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "version.lib")

namespace Sally::Update
{

namespace
{

template <typename Fill> bool QueryGrowing(std::wstring& text, Fill fill)
{
    DWORD capacity = 256;
    for (int attempt = 0; attempt < 12; ++attempt)
    {
        std::wstring buffer(capacity, L'\0');
        SetLastError(ERROR_SUCCESS);
        const DWORD length = fill(&buffer[0], capacity);
        if (length == 0 && GetLastError() != ERROR_INSUFFICIENT_BUFFER)
            return false;
        if (length != 0 && length < capacity - 1)
        {
            buffer.resize(length);
            text.swap(buffer);
            return true;
        }
        capacity *= 2;
    }
    return false;
}

}

bool UpdateFile::Open(const std::wstring& path, Mode mode, DWORD& error)
{
    Close();
    const std::wstring extended = ToExtendedLengthPath(path);
    switch (mode)
    {
    case Mode::Read:
        m_handle = CreateFileW(extended.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, NULL);
        break;
    case Mode::CreateNew:
        m_handle = CreateFileW(extended.c_str(), GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        break;
    case Mode::Replace:
        m_handle = CreateFileW(extended.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        break;
    }
    if (m_handle != INVALID_HANDLE_VALUE)
        return true;
    error = GetLastError();
    return false;
}

bool UpdateFile::IsOpen() const
{
    return m_handle != INVALID_HANDLE_VALUE;
}

bool UpdateFile::Size(uint64_t& size, DWORD& error)
{
    LARGE_INTEGER value;
    if (!GetFileSizeEx(m_handle, &value))
    {
        error = GetLastError();
        return false;
    }
    size = static_cast<uint64_t>(value.QuadPart);
    return true;
}

bool UpdateFile::ReadAt(uint64_t offset, void* buffer, size_t size, DWORD& error)
{
    OVERLAPPED overlapped = {};
    overlapped.Offset = static_cast<DWORD>(offset & 0xFFFFFFFF);
    overlapped.OffsetHigh = static_cast<DWORD>(offset >> 32);
    DWORD read = 0;
    if (!ReadFile(m_handle, buffer, static_cast<DWORD>(size), &read, &overlapped))
    {
        error = GetLastError();
        return false;
    }
    if (read != size)
    {
        error = ERROR_HANDLE_EOF;
        return false;
    }
    return true;
}

bool UpdateFile::Read(void* buffer, size_t size, size_t& read, DWORD& error)
{
    DWORD got = 0;
    if (!ReadFile(m_handle, buffer, static_cast<DWORD>(size), &got, NULL))
    {
        error = GetLastError();
        read = 0;
        return false;
    }
    read = got;
    return true;
}

bool UpdateFile::Write(const void* data, size_t size, DWORD& error)
{
    DWORD written = 0;
    if (!WriteFile(m_handle, data, static_cast<DWORD>(size), &written, NULL))
    {
        error = GetLastError();
        return false;
    }
    if (written != size)
    {
        error = ERROR_WRITE_FAULT;
        return false;
    }
    return true;
}

bool UpdateFile::Flush(DWORD& error)
{
    if (FlushFileBuffers(m_handle))
        return true;
    error = GetLastError();
    return false;
}

void UpdateFile::Close()
{
    if (m_handle != INVALID_HANDLE_VALUE)
        CloseHandle(m_handle);
    m_handle = INVALID_HANDLE_VALUE;
}

bool DeleteUpdateFile(const std::wstring& path, DWORD& error)
{
    if (DeleteFileW(ToExtendedLengthPath(path).c_str()))
        return true;
    error = GetLastError();
    return false;
}

bool CreateUpdateFolder(const std::wstring& path, DWORD& error)
{
    if (CreateDirectoryW(ToExtendedLengthPath(path).c_str(), NULL))
        return true;
    error = GetLastError();
    return false;
}

DWORD UpdatePathAttributes(const std::wstring& path)
{
    return GetFileAttributesW(ToExtendedLengthPath(path).c_str());
}

bool ReplaceUpdateFile(const std::wstring& from, const std::wstring& to, DWORD& error)
{
    if (MoveFileExW(ToExtendedLengthPath(from).c_str(), ToExtendedLengthPath(to).c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    error = GetLastError();
    return false;
}

bool SetUpdateFileMode(const std::wstring&, uint32_t, DWORD&)
{
    return true;
}

std::wstring UpdateWorkFolder()
{
    PWSTR localAppData = NULL;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, NULL, &localAppData)))
        return std::wstring();
    std::wstring folder = localAppData;
    CoTaskMemFree(localAppData);
    folder += L"\\Sally";
    CreateDirectoryW(ToExtendedLengthPath(folder).c_str(), NULL);
    folder += L"\\Update";
    CreateDirectoryW(ToExtendedLengthPath(folder).c_str(), NULL);
    const DWORD attributes = GetFileAttributesW(ToExtendedLengthPath(folder).c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
        return std::wstring();
    return folder;
}

bool ComputeFileSha256(const std::wstring& path, std::string& sha256, DWORD& error)
{
    sha256.clear();
    error = 0;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                              FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (file == INVALID_HANDLE_VALUE)
    {
        error = GetLastError();
        return false;
    }
    BCRYPT_ALG_HANDLE algorithm = NULL;
    BCRYPT_HASH_HANDLE hash = NULL;
    bool ok = BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, NULL, 0)) &&
              BCRYPT_SUCCESS(BCryptCreateHash(algorithm, &hash, NULL, 0, NULL, 0, 0));
    std::vector<unsigned char> buffer(256 * 1024);
    while (ok)
    {
        DWORD read = 0;
        if (!ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()), &read, NULL))
        {
            error = GetLastError();
            ok = false;
            break;
        }
        if (read == 0)
            break;
        ok = BCRYPT_SUCCESS(BCryptHashData(hash, buffer.data(), read, 0));
    }
    unsigned char digest[32];
    if (ok)
        ok = BCRYPT_SUCCESS(BCryptFinishHash(hash, digest, sizeof(digest), 0));
    if (hash != NULL)
        BCryptDestroyHash(hash);
    if (algorithm != NULL)
        BCryptCloseAlgorithmProvider(algorithm, 0);
    CloseHandle(file);
    if (!ok)
    {
        if (error == 0)
            error = ERROR_INVALID_FUNCTION;
        return false;
    }
    static const char kHex[] = "0123456789abcdef";
    for (unsigned char byte : digest)
    {
        sha256.push_back(kHex[byte >> 4]);
        sha256.push_back(kHex[byte & 0x0F]);
    }
    return true;
}

bool ReadFileVersionText(const std::wstring& path, std::wstring& version)
{
    version.clear();
    DWORD ignored = 0;
    const DWORD size = GetFileVersionInfoSizeW(path.c_str(), &ignored);
    if (size == 0)
        return false;
    std::vector<unsigned char> data(size);
    if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data()))
        return false;
    VS_FIXEDFILEINFO* info = NULL;
    UINT infoSize = 0;
    if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &infoSize) || info == NULL ||
        infoSize < sizeof(VS_FIXEDFILEINFO) || info->dwSignature != VS_FFI_SIGNATURE)
        return false;
    version = std::to_wstring(HIWORD(info->dwFileVersionMS)) + L"." + std::to_wstring(LOWORD(info->dwFileVersionMS)) +
              L"." + std::to_wstring(HIWORD(info->dwFileVersionLS)) + L"." +
              std::to_wstring(LOWORD(info->dwFileVersionLS));
    return true;
}

bool FindChecksumNextTo(const std::wstring& packagePath, std::string& sha256, std::wstring& sumsPath)
{
    sha256.clear();
    sumsPath.clear();
    const size_t slash = packagePath.find_last_of(L"\\/");
    const std::wstring folder = slash == std::wstring::npos ? std::wstring(L".") : packagePath.substr(0, slash);
    const std::wstring packageName = slash == std::wstring::npos ? packagePath : packagePath.substr(slash + 1);
    std::string packageUtf8;
    if (!Win32EncodeText(CP_UTF8, packageName, packageUtf8))
        return false;

    WIN32_FIND_DATAW find;
    HANDLE handle = FindFirstFileW(ToExtendedLengthPath(folder + L"\\*SHA256SUMS*.txt").c_str(), &find);
    if (handle == INVALID_HANDLE_VALUE)
        return false;
    bool found = false;
    do
    {
        if ((find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 || find.nFileSizeHigh != 0 ||
            find.nFileSizeLow > 64 * 1024)
            continue;
        const std::wstring candidate = folder + L"\\" + find.cFileName;
        HANDLE file = CreateFileW(ToExtendedLengthPath(candidate).c_str(), GENERIC_READ, FILE_SHARE_READ, NULL,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file == INVALID_HANDLE_VALUE)
            continue;
        std::string text(find.nFileSizeLow, '\0');
        DWORD read = 0;
        const bool ok = text.empty() || (ReadFile(file, &text[0], static_cast<DWORD>(text.size()), &read, NULL) &&
                                         read == text.size());
        CloseHandle(file);
        std::vector<ChecksumEntry> entries;
        std::string error;
        const ChecksumEntry* entry = NULL;
        if (ok && ParseSha256Sums(text, entries, error))
            entry = FindChecksum(entries, packageUtf8);
        if (entry != NULL)
        {
            sha256 = entry->Sha256;
            sumsPath = candidate;
            found = true;
        }
    } while (!found && FindNextFileW(handle, &find));
    FindClose(handle);
    return found;
}

bool CheckStagedRelease(const std::wstring& filesFolder, const std::wstring& version, const std::wstring& arch,
                        std::wstring& error)
{
    const std::wstring exe = filesFolder + L"\\sally.exe";
    WORD machine = 0;
    if (!ReadPeMachine(exe, machine))
    {
        error = L"The package has no valid sally.exe.";
        return false;
    }
    const WORD wanted = MachineForArch(arch);
    if (wanted == 0 || machine != wanted)
    {
        error = L"The package is for another processor architecture than " + arch + L".";
        return false;
    }
    std::wstring fileVersion;
    if (!ReadFileVersionText(exe, fileVersion) || !VersionMatches(fileVersion, version))
    {
        error = L"The package holds Sally " + (fileVersion.empty() ? std::wstring(L"?") : fileVersion) +
                L", not " + version + L".";
        return false;
    }
    return true;
}

std::vector<RunningProcess> FindProcessesInFolder(const std::wstring& folder, DWORD excludePid)
{
    std::vector<RunningProcess> found;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return found;
    PROCESSENTRY32W entry;
    entry.dwSize = sizeof(entry);
    if (Process32FirstW(snapshot, &entry))
    {
        do
        {
            if (entry.th32ProcessID == 0 || entry.th32ProcessID == excludePid)
                continue;
            HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
            if (process == NULL)
                continue;
            std::wstring image;
            const bool named = QueryGrowing(image, [process](wchar_t* buffer, DWORD capacity) -> DWORD {
                DWORD size = capacity;
                return QueryFullProcessImageNameW(process, 0, buffer, &size) ? size : 0;
            });
            if (named && IsPathInsideFolder(image, folder))
                found.push_back({entry.th32ProcessID, image});
            CloseHandle(process);
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return found;
}

std::wstring ModuleFilePath(HMODULE module)
{
    std::wstring path;
    QueryGrowing(path, [module](wchar_t* buffer, DWORD capacity) { return GetModuleFileNameW(module, buffer, capacity); });
    return path;
}

bool WaitForProcessesToExit(const std::vector<DWORD>& pids, DWORD timeoutMs)
{
    const ULONGLONG deadline = GetTickCount64() + timeoutMs;
    for (DWORD pid : pids)
    {
        HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid);
        if (process == NULL)
            continue;
        const ULONGLONG now = GetTickCount64();
        const DWORD remaining = now >= deadline ? 0 : static_cast<DWORD>(deadline - now);
        const DWORD wait = WaitForSingleObject(process, remaining);
        CloseHandle(process);
        if (wait != WAIT_OBJECT_0)
            return false;
    }
    return true;
}

}
