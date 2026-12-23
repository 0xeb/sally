// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifdef SALLY_WORKER_CORE_STANDALONE
#include "common/WorkerCoreStandalone.h"
#else
#include "precomp.h"
#endif

#include "IFileSystem.h"
#include "IPathService.h"
#include "fsutil.h"
#include <aclapi.h>
#include <ntsecapi.h>
#include <limits>
#include <new>
#include <ntddscsi.h>
#include <stdexcept>
#include <string>
#include <utility>

class LongPath
{
public:
    explicit LongPath(const wchar_t* path) : m_valid(false)
    {
        if (gPathService == nullptr)
            gPathService = GetWin32PathService();
        if (gPathService == nullptr)
        {
            SetLastError(ERROR_INVALID_FUNCTION);
            return;
        }

        PathResult res = gPathService->PrepareForIo(path, m_path);
        if (!res.success)
        {
            SetLastError(res.errorCode);
            return;
        }
        m_valid = true;
    }

    const wchar_t* Get() const { return m_path.c_str(); }
    bool IsValid() const { return m_valid; }

private:
    std::wstring m_path;
    bool m_valid;
    LongPath(const LongPath&);
    LongPath& operator=(const LongPath&);
};

class Win32FileSystem : public IFileSystem
{
public:
    static DWORD LastErrorOr(DWORD fallback)
    {
        DWORD err = GetLastError();
        return err != ERROR_SUCCESS ? err : fallback;
    }

    FileResult ResolvePathForComparison(const wchar_t* path, std::wstring& key) override
    {
        key.clear();
        try
        {
            LongPath prepared(path);
            if (!prepared.IsValid())
                return FileResult::Error(LastErrorOr(ERROR_INVALID_PARAMETER));
            std::wstring ancestor(prepared.Get()), suffix;
            size_t rootLength = 0;
            if (ancestor.size() >= 8 && _wcsnicmp(ancestor.c_str(), L"\\\\?\\UNC\\", 8) == 0)
            {
                const size_t server = ancestor.find(L'\\', 8);
                const size_t share = server == std::wstring::npos ? server : ancestor.find(L'\\', server + 1);
                rootLength = share == std::wstring::npos ? ancestor.size() : share + 1;
            }
            else if (ancestor.size() >= 7 && ancestor[5] == L':' && ancestor[6] == L'\\')
                rootLength = 7;
            else
            {
                const size_t root = ancestor.find(L'\\', ancestor.compare(0, 4, L"\\\\?\\") == 0 ? 4 : 0);
                rootLength = root == std::wstring::npos ? ancestor.size() : root + 1;
            }
            while (ancestor.size() > rootLength && ancestor.back() == L'\\')
                ancestor.pop_back();
            for (;;)
            {
                HANDLE handle = ::CreateFileW(ancestor.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                              NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
                if (handle != INVALID_HANDLE_VALUE)
                {
                    struct CloseComparisonHandle
                    {
                        HANDLE Handle;
                        ~CloseComparisonHandle() { ::CloseHandle(Handle); }
                    } closer{handle};
                    DWORD capacity = ::GetFinalPathNameByHandleW(handle, NULL, 0, FILE_NAME_NORMALIZED | VOLUME_NAME_NT);
                    if (capacity == 0)
                        return FileResult::Error(::GetLastError());
                    for (;;)
                    {
                        std::wstring result(capacity, L'\0');
                        const DWORD written = ::GetFinalPathNameByHandleW(handle, result.data(), capacity, FILE_NAME_NORMALIZED | VOLUME_NAME_NT);
                        if (written == 0)
                            return FileResult::Error(::GetLastError());
                        if (written < capacity)
                        {
                            result.resize(written);
                            if (!suffix.empty())
                            {
                                if (!result.empty() && result.back() != L'\\')
                                    result.push_back(L'\\');
                                result.append(suffix);
                            }
                            key.swap(result);
                            return FileResult::Ok();
                        }
                        if (written == (std::numeric_limits<DWORD>::max)())
                            return FileResult::Error(ERROR_NOT_ENOUGH_MEMORY);
                        capacity = written + 1;
                    }
                }
                const DWORD error = ::GetLastError();
                if ((error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) || ancestor.size() <= rootLength)
                    return FileResult::Error(error);
                const size_t slash = ancestor.find_last_of(L'\\');
                if (slash == std::wstring::npos || slash + 1 < rootLength)
                    return FileResult::Error(error);
                const std::wstring leaf = ancestor.substr(slash + 1);
                suffix = suffix.empty() ? leaf : leaf + L"\\" + suffix;
                ancestor.resize(slash + 1 == rootLength ? rootLength : slash);
            }
        }
        catch (const std::bad_alloc&)
        {
            return FileResult::Error(ERROR_NOT_ENOUGH_MEMORY);
        }
        catch (const std::length_error&)
        {
            return FileResult::Error(ERROR_NOT_ENOUGH_MEMORY);
        }
    }

    bool FileExists(const wchar_t* path) override
    {
        LongPath lp(path);
        if (!lp.IsValid())
            return false;
        DWORD attrs = GetFileAttributesW(lp.Get());
        return (attrs != INVALID_FILE_ATTRIBUTES) && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
    }

    bool DirectoryExists(const wchar_t* path) override
    {
        LongPath lp(path);
        if (!lp.IsValid())
            return false;
        DWORD attrs = GetFileAttributesW(lp.Get());
        return (attrs != INVALID_FILE_ATTRIBUTES) && (attrs & FILE_ATTRIBUTE_DIRECTORY);
    }

    FileResult GetFileInfo(const wchar_t* path, FileInfo& info) override
    {
        LongPath lp(path);
        if (!lp.IsValid())
            return FileResult::Error(LastErrorOr(ERROR_INVALID_PARAMETER));

        WIN32_FILE_ATTRIBUTE_DATA data;
        if (!GetFileAttributesExW(lp.Get(), GetFileExInfoStandard, &data))
            return FileResult::Error(GetLastError());

        info.name = path;
        info.size = ((uint64_t)data.nFileSizeHigh << 32) | data.nFileSizeLow;
        info.creationTime = SalFileTimeValue(data.ftCreationTime);
        info.lastWriteTime = SalFileTimeValue(data.ftLastWriteTime);
        info.attributes = data.dwFileAttributes;
        info.isDirectory = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        return FileResult::Ok();
    }

    DWORD GetFileAttributes(const wchar_t* path) override
    {
        LongPath lp(path);
        if (!lp.IsValid())
        {
            SetLastError(LastErrorOr(ERROR_INVALID_PARAMETER));
            return INVALID_FILE_ATTRIBUTES;
        }
        return ::GetFileAttributesW(lp.Get());
    }

    FileResult SetFileAttributes(const wchar_t* path, DWORD attributes) override
    {
        LongPath lp(path);
        if (!lp.IsValid())
            return FileResult::Error(LastErrorOr(ERROR_INVALID_PARAMETER));
        if (::SetFileAttributesW(lp.Get(), attributes))
            return FileResult::Ok();
        return FileResult::Error(GetLastError());
    }

    FileResult DeleteFile(const wchar_t* path) override
    {
        LongPath lp(path);
        if (!lp.IsValid())
            return FileResult::Error(LastErrorOr(ERROR_INVALID_PARAMETER));
        if (::DeleteFileW(lp.Get()))
            return FileResult::Ok();
        return FileResult::Error(GetLastError());
    }

    FileResult MoveFile(const wchar_t* source, const wchar_t* target) override
    {
        LongPath lpSrc(source);
        LongPath lpDst(target);
        if (!lpSrc.IsValid() || !lpDst.IsValid())
            return FileResult::Error(LastErrorOr(ERROR_INVALID_PARAMETER));
        if (::MoveFileW(lpSrc.Get(), lpDst.Get()))
            return FileResult::Ok();
        return FileResult::Error(GetLastError());
    }

    FileResult CopyFile(const wchar_t* source, const wchar_t* target, bool failIfExists) override
    {
        LongPath lpSrc(source);
        LongPath lpDst(target);
        if (!lpSrc.IsValid() || !lpDst.IsValid())
            return FileResult::Error(LastErrorOr(ERROR_INVALID_PARAMETER));
        if (::CopyFileW(lpSrc.Get(), lpDst.Get(), failIfExists ? TRUE : FALSE))
            return FileResult::Ok();
        return FileResult::Error(GetLastError());
    }

    FileResult CopyFileWithProgress(const wchar_t* source,
                                    const wchar_t* target,
                                    bool failIfExists,
                                    IFileCopyProgress* progress) override
    {
        if (progress != nullptr && progress->IsCancellationRequested())
            return FileResult::Error(ERROR_CANCELLED);

        LongPath lpSrc(source);
        LongPath lpDst(target);
        if (!lpSrc.IsValid() || !lpDst.IsValid())
            return FileResult::Error(LastErrorOr(ERROR_INVALID_PARAMETER));

        BOOL cancel = FALSE;
        struct CopyContext
        {
            IFileCopyProgress* Progress;
            BOOL* Cancel;
        } context{progress, &cancel};
        const auto callback = [](LARGE_INTEGER totalFileSize,
                                 LARGE_INTEGER totalBytesTransferred,
                                 LARGE_INTEGER,
                                 LARGE_INTEGER,
                                 DWORD,
                                 DWORD,
                                 HANDLE,
                                 HANDLE,
                                 LPVOID data) -> DWORD
        {
            CopyContext* context = static_cast<CopyContext*>(data);
            if (context->Progress == nullptr)
                return PROGRESS_CONTINUE;
            context->Progress->OnProgress(
                static_cast<uint64_t>(totalBytesTransferred.QuadPart),
                static_cast<uint64_t>(totalFileSize.QuadPart));
            if (context->Progress->IsCancellationRequested())
            {
                *context->Cancel = TRUE;
                return PROGRESS_CANCEL;
            }
            return PROGRESS_CONTINUE;
        };

        DWORD flags = failIfExists ? COPY_FILE_FAIL_IF_EXISTS : 0;
        if (::CopyFileExW(lpSrc.Get(), lpDst.Get(), callback, &context, &cancel, flags))
            return FileResult::Ok();
        return FileResult::Error(GetLastError());
    }

    FileResult CreateDirectory(const wchar_t* path) override
    {
        return CreateDirectoryWithSecurity(path, NULL);
    }

    FileResult CreateDirectoryWithSecurity(const wchar_t* path,
                                           LPSECURITY_ATTRIBUTES securityAttributes) override
    {
        LongPath lp(path);
        if (!lp.IsValid())
            return FileResult::Error(LastErrorOr(ERROR_INVALID_PARAMETER));
        if (::CreateDirectoryW(lp.Get(), securityAttributes))
            return FileResult::Ok();
        return FileResult::Error(GetLastError());
    }

    FileResult RemoveDirectory(const wchar_t* path) override
    {
        LongPath lp(path);
        if (!lp.IsValid())
            return FileResult::Error(LastErrorOr(ERROR_INVALID_PARAMETER));
        if (::RemoveDirectoryW(lp.Get()))
            return FileResult::Ok();
        return FileResult::Error(GetLastError());
    }

    HANDLE CreateFile(const wchar_t* path,
                      DWORD desiredAccess,
                      DWORD shareMode,
                      LPSECURITY_ATTRIBUTES securityAttributes,
                      DWORD creationDisposition,
                      DWORD flagsAndAttributes,
                      HANDLE templateFile) override
    {
        LongPath lp(path);
        if (!lp.IsValid())
        {
            SetLastError(LastErrorOr(ERROR_INVALID_PARAMETER));
            return INVALID_HANDLE_VALUE;
        }
        return ::CreateFileW(lp.Get(), desiredAccess, shareMode, securityAttributes,
                             creationDisposition, flagsAndAttributes, templateFile);
    }

    HANDLE FindFirstFile(const wchar_t* path, WIN32_FIND_DATAW* findData) override
    {
        LongPath lp(path);
        if (!lp.IsValid())
        {
            SetLastError(LastErrorOr(ERROR_INVALID_PARAMETER));
            return INVALID_HANDLE_VALUE;
        }
        return HANDLES_Q(FindFirstFileW(lp.Get(), findData));
    }

    BOOL FindNextFile(HANDLE findHandle, WIN32_FIND_DATAW* findData) override
    {
        return ::FindNextFileW(findHandle, findData);
    }

    FileResult CloseFind(HANDLE findHandle) override
    {
        if (findHandle == INVALID_HANDLE_VALUE || findHandle == NULL)
            return FileResult::Error(ERROR_INVALID_HANDLE);
        if (!HANDLES(FindClose(findHandle)))
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    HANDLE OpenFileForRead(const wchar_t* path, DWORD shareMode) override
    {
        LongPath lp(path);
        if (!lp.IsValid())
        {
            SetLastError(LastErrorOr(ERROR_INVALID_PARAMETER));
            return INVALID_HANDLE_VALUE;
        }
        return ::CreateFileW(lp.Get(), GENERIC_READ, shareMode, NULL,
                             OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    }

    HANDLE CreateFileForWrite(const wchar_t* path, bool failIfExists) override
    {
        LongPath lp(path);
        if (!lp.IsValid())
        {
            SetLastError(LastErrorOr(ERROR_INVALID_PARAMETER));
            return INVALID_HANDLE_VALUE;
        }
        DWORD disposition = failIfExists ? CREATE_NEW : CREATE_ALWAYS;
        return ::CreateFileW(lp.Get(), GENERIC_WRITE, 0, NULL,
                             disposition, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    }

    FileResult CloseFileHandle(HANDLE h) override
    {
        if (h == INVALID_HANDLE_VALUE || h == NULL)
            return FileResult::Error(ERROR_INVALID_HANDLE);
        if (!::CloseHandle(h))
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    FileResult ReadFromHandle(HANDLE h, void* buffer, DWORD toRead, DWORD* read) override
    {
        DWORD got = 0;
        if (!::ReadFile(h, buffer, toRead, &got, NULL))
            return FileResult::Error(::GetLastError());
        if (read)
            *read = got;
        return FileResult::Ok();
    }

    FileResult WriteToHandle(HANDLE h, const void* buffer, DWORD toWrite, DWORD* written) override
    {
        DWORD put = 0;
        if (!::WriteFile(h, buffer, toWrite, &put, NULL))
            return FileResult::Error(::GetLastError());
        if (written)
            *written = put;
        return FileResult::Ok();
    }

    FileResult ReadFromHandleOverlapped(HANDLE h, void* buffer, DWORD toRead,
                                         OVERLAPPED* overlapped) override
    {
        if (!::ReadFile(h, buffer, toRead, NULL, overlapped))
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    FileResult WriteToHandleOverlapped(HANDLE h, const void* buffer, DWORD toWrite,
                                        OVERLAPPED* overlapped) override
    {
        if (!::WriteFile(h, buffer, toWrite, NULL, overlapped))
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    FileResult CompleteHandleIo(HANDLE h, OVERLAPPED* overlapped,
                                 DWORD* transferred, bool wait) override
    {
        DWORD bytes = 0;
        if (!::GetOverlappedResult(h, overlapped, &bytes, wait ? TRUE : FALSE))
            return FileResult::Error(::GetLastError());
        if (transferred)
            *transferred = bytes;
        return FileResult::Ok();
    }

    FileResult CancelHandleIo(HANDLE h) override
    {
        if (!::CancelIo(h))
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    FileResult SeekHandle(HANDLE h, int64_t distance, DWORD moveMethod, uint64_t* newPos) override
    {
        LARGE_INTEGER li;
        li.QuadPart = distance;
        LARGE_INTEGER out;
        if (!::SetFilePointerEx(h, li, &out, moveMethod))
            return FileResult::Error(::GetLastError());
        if (newPos)
            *newPos = (uint64_t)out.QuadPart;
        return FileResult::Ok();
    }

    FileResult SetHandleFileTime(HANDLE h, const FILETIME* creation,
                                 const FILETIME* lastAccess, const FILETIME* lastWrite) override
    {
        if (!::SetFileTime(h, creation, lastAccess, lastWrite))
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    FileResult GetHandleFileTime(HANDLE h, FILETIME* creation,
                                 FILETIME* lastAccess, FILETIME* lastWrite) override
    {
        if (!::GetFileTime(h, creation, lastAccess, lastWrite))
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    FileResult GetHandleFileSize(HANDLE h, uint64_t* size) override
    {
        LARGE_INTEGER li;
        if (!::GetFileSizeEx(h, &li))
            return FileResult::Error(::GetLastError());
        if (size)
            *size = (uint64_t)li.QuadPart;
        return FileResult::Ok();
    }

    FileResult QueryHandleInformation(HANDLE h, HandleInformation& info) override
    {
        BY_HANDLE_FILE_INFORMATION fi;
        if (!::GetFileInformationByHandle(h, &fi))
            return FileResult::Error(::GetLastError());
        info.attributes = fi.dwFileAttributes;
        info.creationTime = SalFileTimeValue(fi.ftCreationTime);
        info.lastAccessTime = SalFileTimeValue(fi.ftLastAccessTime);
        info.lastWriteTime = SalFileTimeValue(fi.ftLastWriteTime);
        info.size = ((uint64_t)fi.nFileSizeHigh << 32) | fi.nFileSizeLow;
        info.volumeSerialNumber = fi.dwVolumeSerialNumber;
        info.linkCount = fi.nNumberOfLinks;
        info.fileIndex = ((uint64_t)fi.nFileIndexHigh << 32) | fi.nFileIndexLow;
        return FileResult::Ok();
    }

    FileResult CreateFileMapObject(HANDLE file, FileMapAccess access, HANDLE& mapping) override
    {
        const DWORD protection = access == FileMapAccess::ReadWrite     ? PAGE_READWRITE
                                 : access == FileMapAccess::CopyOnWrite ? PAGE_WRITECOPY
                                                                        : PAGE_READONLY;
        mapping = ::CreateFileMappingW(file, NULL, protection, 0, 0, NULL);
        if (mapping == NULL)
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    FileResult MapFileView(HANDLE mapping, FileMapAccess access, uint64_t offset, size_t length, void*& view) override
    {
        const DWORD viewAccess = access == FileMapAccess::ReadWrite     ? FILE_MAP_WRITE
                                 : access == FileMapAccess::CopyOnWrite ? FILE_MAP_COPY
                                                                        : FILE_MAP_READ;
        view = ::MapViewOfFile(mapping, viewAccess, (DWORD)(offset >> 32), (DWORD)offset, length);
        if (view == NULL)
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    FileResult UnmapFileView(const void* view) override
    {
        if (!::UnmapViewOfFile(view))
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    FileResult CloseFileMapObject(HANDLE mapping) override
    {
        if (!::CloseHandle(mapping))
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    DWORD QueryMappingGranularity() override
    {
        SYSTEM_INFO info;
        ::GetSystemInfo(&info);
        return info.dwAllocationGranularity;
    }

    FileResult GetHandleStreams(
        HANDLE h, std::vector<FileStreamEntry>& streams) override
    {
        streams.clear();
        size_t capacity = sizeof(FILE_STREAM_INFO) + 256 * sizeof(wchar_t);
        std::vector<BYTE> storage;
        for (;;)
        {
            if (capacity > MAXDWORD)
                return FileResult::Error(ERROR_NOT_ENOUGH_MEMORY);
            storage.assign(capacity, 0);
            if (::GetFileInformationByHandleEx(
                    h, FileStreamInfo, storage.data(), (DWORD)storage.size()))
                break;

            const DWORD error = ::GetLastError();
            if (error == ERROR_HANDLE_EOF)
                return FileResult::Ok();
            if (error != ERROR_MORE_DATA && error != ERROR_INSUFFICIENT_BUFFER)
                return FileResult::Error(error);
            if (capacity > MAXDWORD / 2)
                return FileResult::Error(ERROR_NOT_ENOUGH_MEMORY);
            capacity *= 2;
        }

        const BYTE* current = storage.data();
        const BYTE* const end = storage.data() + storage.size();
        for (;;)
        {
            if ((size_t)(end - current) < offsetof(FILE_STREAM_INFO, StreamName))
            {
                streams.clear();
                return FileResult::Error(ERROR_INVALID_DATA);
            }
            const FILE_STREAM_INFO* info = (const FILE_STREAM_INFO*)current;
            const size_t nameBytes = info->StreamNameLength;
            if (nameBytes == 0)
                return FileResult::Ok();
            if (nameBytes % sizeof(wchar_t) != 0 ||
                nameBytes > (size_t)(end - current) -
                                offsetof(FILE_STREAM_INFO, StreamName))
            {
                streams.clear();
                return FileResult::Error(ERROR_INVALID_DATA);
            }

            FileStreamEntry entry;
            entry.name.assign(info->StreamName,
                              nameBytes / sizeof(wchar_t));
            entry.size = info->StreamSize.QuadPart < 0
                             ? 0
                             : (uint64_t)info->StreamSize.QuadPart;
            entry.allocationSize = info->StreamAllocationSize.QuadPart < 0
                                       ? 0
                                       : (uint64_t)info->StreamAllocationSize.QuadPart;
            streams.push_back(std::move(entry));

            if (info->NextEntryOffset == 0)
                return FileResult::Ok();
            if (info->NextEntryOffset < offsetof(FILE_STREAM_INFO, StreamName) ||
                info->NextEntryOffset > (size_t)(end - current))
            {
                streams.clear();
                return FileResult::Error(ERROR_INVALID_DATA);
            }
            current += info->NextEntryOffset;
        }
    }

    FileResult FlushHandle(HANDLE h) override
    {
        if (!::FlushFileBuffers(h))
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    FileResult DisableNetworkLocalBuffering(HANDLE h) override
    {
        struct NtIoStatus
        {
            union
            {
                LONG Status;
                PVOID Pointer;
            };
            ULONG_PTR Information;
        };
        typedef LONG(__stdcall * NtFsControlFileFn)(HANDLE, HANDLE, PVOID, PVOID, NtIoStatus*, ULONG, PVOID, ULONG,
                                                     PVOID, ULONG);
        static const NtFsControlFileFn ntFsControlFile = reinterpret_cast<NtFsControlFileFn>(
            ::GetProcAddress(::GetModuleHandleW(L"ntdll.dll"), "NtFsControlFile"));
        if (ntFsControlFile == nullptr)
            return FileResult::Error(ERROR_INVALID_FUNCTION);
        HANDLE done = ::CreateEventW(NULL, TRUE, FALSE, NULL);
        if (done == NULL)
            return FileResult::Error(::GetLastError());
        NtIoStatus io = {};
        LONG status = ntFsControlFile(h, done, NULL, NULL, &io, 0x00140390  ,
                                      NULL, 0, NULL, 0);
        if (status == 0x00000103L  )
        {
            ::WaitForSingleObject(done, INFINITE);
            status = io.Status;
        }
        ::CloseHandle(done);
        if (status == 0  )
            return FileResult::Ok();
        return FileResult::Error(::LsaNtStatusToWinError(status));
    }

    FileResult SetHandleEnd(HANDLE h) override
    {
        if (!::SetEndOfFile(h))
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    FileResult SetHandleCompression(HANDLE h, bool compress) override
    {
        USHORT state = compress ? COMPRESSION_FORMAT_DEFAULT : COMPRESSION_FORMAT_NONE;
        DWORD bytes = 0;
        if (!::DeviceIoControl(h, FSCTL_SET_COMPRESSION, &state, sizeof(state),
                               NULL, 0, &bytes, NULL))
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    FileResult SetHandleCompressionOverlapped(HANDLE h, bool compress,
                                               OVERLAPPED* overlapped) override
    {
        USHORT state = compress ? COMPRESSION_FORMAT_DEFAULT : COMPRESSION_FORMAT_NONE;
        if (!::DeviceIoControl(h, FSCTL_SET_COMPRESSION, &state, sizeof(state),
                               NULL, 0, NULL, overlapped))
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    FileResult SetHandleSparse(HANDLE h, bool sparse) override
    {
        FILE_SET_SPARSE_BUFFER buf;
        buf.SetSparse = sparse ? TRUE : FALSE;
        DWORD bytes = 0;
        if (!::DeviceIoControl(h, FSCTL_SET_SPARSE, &buf, sizeof(buf),
                               NULL, 0, &bytes, NULL))
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    FileResult EncryptPath(const wchar_t* path) override
    {
        LongPath lp(path);
        if (!::EncryptFileW(path))
            return FileResult::Error(::GetLastError());
        (void)lp;
        return FileResult::Ok();
    }

    FileResult DecryptPath(const wchar_t* path) override
    {
        if (!::DecryptFileW(path, 0))
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    FileResult GetPathSecurity(const wchar_t* path, std::vector<BYTE>& sd) override
    {
        sd.clear();
        LongPath lp(path);
        if (!lp.IsValid())
            return FileResult::Error(LastErrorOr(ERROR_INVALID_PARAMETER));
        const SECURITY_INFORMATION si = OWNER_SECURITY_INFORMATION |
                                        GROUP_SECURITY_INFORMATION |
                                        DACL_SECURITY_INFORMATION;
        DWORD needed = 0;
        for (;;)
        {
            const DWORD capacity = (DWORD)sd.size();
            if (::GetFileSecurityW(
                    lp.Get(), si,
                    sd.empty() ? NULL : (PSECURITY_DESCRIPTOR)sd.data(),
                    capacity, &needed))
            {
                if (needed != 0 && needed < sd.size())
                    sd.resize(needed);
                return FileResult::Ok();
            }

            const DWORD error = ::GetLastError();
            if (error != ERROR_INSUFFICIENT_BUFFER || needed == 0 ||
                needed <= capacity)
            {
                sd.clear();
                return FileResult::Error(
                    error != ERROR_SUCCESS ? error : ERROR_ACCESS_DENIED);
            }
            sd.assign(needed, 0);
        }
    }

    FileResult SetPathSecurity(const wchar_t* path, const BYTE* sd, size_t len) override
    {
        if (sd == NULL || len < SECURITY_DESCRIPTOR_MIN_LENGTH)
            return FileResult::Error(ERROR_INVALID_PARAMETER);
        PSECURITY_DESCRIPTOR descriptor =
            (PSECURITY_DESCRIPTOR)const_cast<BYTE*>(sd);
        if (!::IsValidSecurityDescriptor(descriptor) ||
            ::GetSecurityDescriptorLength(descriptor) > len)
            return FileResult::Error(ERROR_INVALID_SECURITY_DESCR);

        PSID owner = NULL;
        PSID group = NULL;
        PACL dacl = NULL;
        BOOL ownerDefaulted = FALSE;
        BOOL groupDefaulted = FALSE;
        BOOL daclPresent = FALSE;
        BOOL daclDefaulted = FALSE;
        SECURITY_DESCRIPTOR_CONTROL control = 0;
        DWORD revision = 0;
        if (!::GetSecurityDescriptorOwner(descriptor, &owner, &ownerDefaulted) ||
            !::GetSecurityDescriptorGroup(descriptor, &group, &groupDefaulted) ||
            !::GetSecurityDescriptorDacl(descriptor, &daclPresent, &dacl, &daclDefaulted) ||
            !::GetSecurityDescriptorControl(descriptor, &control, &revision))
        {
            return FileResult::Error(::GetLastError());
        }

        LongPath lp(path);
        if (!lp.IsValid())
            return FileResult::Error(LastErrorOr(ERROR_INVALID_PARAMETER));
        const bool inheritedDacl = (control & SE_DACL_PROTECTED) == 0;
        const SECURITY_INFORMATION securityInfo =
            OWNER_SECURITY_INFORMATION | GROUP_SECURITY_INFORMATION |
            DACL_SECURITY_INFORMATION |
            (inheritedDacl ? UNPROTECTED_DACL_SECURITY_INFORMATION
                           : PROTECTED_DACL_SECURITY_INFORMATION);
        auto setParts = [&](SECURITY_INFORMATION info, PSID partOwner,
                            PSID partGroup, PACL partDacl) -> DWORD {
            return ::SetNamedSecurityInfoW(const_cast<LPWSTR>(lp.Get()),
                                           SE_FILE_OBJECT, info, partOwner,
                                           partGroup, partDacl, NULL);
        };

        const DWORD initialError = setParts(
            securityInfo, owner, group, daclPresent ? dacl : NULL);
        if (initialError == ERROR_SUCCESS)
            return FileResult::Ok();

        std::vector<BYTE> targetDescriptor;
        PSID targetOwner = NULL;
        PSID targetGroup = NULL;
        PACL targetDacl = NULL;
        auto readTarget = [&]() -> bool {
            if (!GetPathSecurity(path, targetDescriptor).success)
                return false;
            BOOL targetOwnerDefaulted = FALSE;
            BOOL targetGroupDefaulted = FALSE;
            BOOL targetDaclPresent = FALSE;
            BOOL targetDaclDefaulted = FALSE;
            return ::GetSecurityDescriptorOwner(targetDescriptor.data(), &targetOwner,
                                                &targetOwnerDefaulted) &&
                   ::GetSecurityDescriptorGroup(targetDescriptor.data(), &targetGroup,
                                                &targetGroupDefaulted) &&
                   ::GetSecurityDescriptorDacl(targetDescriptor.data(), &targetDaclPresent,
                                               &targetDacl, &targetDaclDefaulted);
        };
        bool targetRead = readTarget();

        std::vector<BYTE> tokenUserStorage;
        PSID currentUser = NULL;
        HANDLE token = NULL;
        if (::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY, &token))
        {
            DWORD needed = 0;
            ::GetTokenInformation(token, TokenUser, NULL, 0, &needed);
            if (needed != 0)
            {
                tokenUserStorage.assign(needed, 0);
                if (::GetTokenInformation(token, TokenUser,
                                          tokenUserStorage.data(), needed, &needed))
                {
                    currentUser =
                        ((TOKEN_USER*)tokenUserStorage.data())->User.Sid;
                }
            }
            ::CloseHandle(token);
        }

        bool ownerOfFile = targetRead && targetOwner != NULL &&
                           currentUser != NULL &&
                           ::EqualSid(targetOwner, currentUser);
        if (!ownerOfFile && currentUser != NULL &&
            setParts(OWNER_SECURITY_INFORMATION, currentUser, NULL, NULL) ==
                ERROR_SUCCESS)
        {
            ownerOfFile = true;
            targetRead = readTarget();
        }

        const SECURITY_INFORMATION daclInfo =
            DACL_SECURITY_INFORMATION |
            (inheritedDacl ? UNPROTECTED_DACL_SECURITY_INFORMATION
                           : PROTECTED_DACL_SECURITY_INFORMATION);
        bool ownerOk = false;
        bool groupOk = false;
        bool daclOk = false;

        if (ownerOfFile && currentUser != NULL)
        {
            const DWORD aclSize = sizeof(ACL) + sizeof(ACCESS_ALLOWED_ACE) -
                                  sizeof(DWORD) + ::GetLengthSid(currentUser);
            std::vector<BYTE> aclStorage(aclSize, 0);
            PACL temporaryDacl = (PACL)aclStorage.data();
            if (::InitializeAcl(temporaryDacl, aclSize, ACL_REVISION) &&
                ::AddAccessAllowedAce(temporaryDacl, ACL_REVISION,
                                      READ_CONTROL | WRITE_DAC | WRITE_OWNER,
                                      currentUser) &&
                setParts(DACL_SECURITY_INFORMATION |
                             PROTECTED_DACL_SECURITY_INFORMATION,
                         NULL, NULL, temporaryDacl) == ERROR_SUCCESS)
            {
                ownerOk = setParts(OWNER_SECURITY_INFORMATION, owner, NULL,
                                   NULL) == ERROR_SUCCESS;
                groupOk = setParts(GROUP_SECURITY_INFORMATION, NULL, group,
                                   NULL) == ERROR_SUCCESS;
                daclOk = setParts(daclInfo, NULL, NULL,
                                  daclPresent ? dacl : NULL) == ERROR_SUCCESS;
            }
        }

        if (!ownerOk)
        {
            ownerOk = setParts(OWNER_SECURITY_INFORMATION, owner, NULL, NULL) ==
                          ERROR_SUCCESS ||
                      targetRead &&
                          ((owner == NULL && targetOwner == NULL) ||
                           (owner != NULL && targetOwner != NULL &&
                            ::EqualSid(owner, targetOwner)));
        }
        if (!groupOk)
        {
            groupOk = setParts(GROUP_SECURITY_INFORMATION, NULL, group, NULL) ==
                          ERROR_SUCCESS ||
                      targetRead &&
                          ((group == NULL && targetGroup == NULL) ||
                           (group != NULL && targetGroup != NULL &&
                            ::EqualSid(group, targetGroup)));
        }
        if (!daclOk)
        {
            daclOk = setParts(daclInfo, NULL, NULL,
                              daclPresent ? dacl : NULL) == ERROR_SUCCESS;
        }

        return ownerOk && groupOk && daclOk
                   ? FileResult::Ok()
                   : FileResult::Error(initialError);
    }

    FileResult SetPathFileTime(const wchar_t* path, const FILETIME* creation,
                               const FILETIME* access, const FILETIME* write) override
    {
        LongPath prepared(path);
        if (!prepared.IsValid())
            return FileResult::Error(LastErrorOr(ERROR_INVALID_PARAMETER));
        HANDLE file = ::CreateFileW(prepared.Get(), FILE_WRITE_ATTRIBUTES,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
        if (file == INVALID_HANDLE_VALUE)
            return FileResult::Error(::GetLastError());
        DWORD error = ::SetFileTime(file, creation, access, write) ? ERROR_SUCCESS : ::GetLastError();
        if (!::CloseHandle(file) && error == ERROR_SUCCESS)
            error = ::GetLastError();
        return error == ERROR_SUCCESS ? FileResult::Ok() : FileResult::Error(error);
    }

    FileResult ReplaceFileWithBackup(const wchar_t* original, const wchar_t* replacement, const wchar_t* backup) override
    {
        if (backup == NULL || *backup == L'\0')
            return FileResult::Error(ERROR_INVALID_PARAMETER);
        LongPath source(original), converted(replacement), recovery(backup);
        if (!source.IsValid() || !converted.IsValid() || !recovery.IsValid())
            return FileResult::Error(LastErrorOr(ERROR_INVALID_PARAMETER));
        if (!::ReplaceFileW(source.Get(), converted.Get(), recovery.Get(), 0, NULL, NULL))
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    FileResult MoveFileWithFlags(const wchar_t* source, const wchar_t* target, MoveFlags flags) override
    {
        LongPath s(source);
        LongPath t(target);
        if (!::MoveFileExW(s.Get(), t.Get(), MoveFlagsToWin32(flags)))
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    FileResult GetDiskFree(const wchar_t* path, uint64_t* freeForCaller, uint64_t* totalBytes) override
    {
        LongPath lp(path);
        ULARGE_INTEGER freeAvail = {}, total = {}, freeTotal = {};
        if (!::GetDiskFreeSpaceExW(lp.Get(), &freeAvail, &total, &freeTotal))
            return FileResult::Error(::GetLastError());
        if (freeForCaller) *freeForCaller = freeAvail.QuadPart;
        if (totalBytes)    *totalBytes = total.QuadPart;
        return FileResult::Ok();
    }

    FileResult QueryVolumeCapabilities(const wchar_t* path, VolumeCapabilities& caps) override
    {
        LongPath lp(path);
        if (!lp.IsValid())
            return FileResult::Error(LastErrorOr(ERROR_INVALID_PARAMETER));

        try
        {
            std::wstring root;
            DWORD rootCapacity = 256;
            for (;;)
            {
                root.assign(rootCapacity, L'\0');
                if (::GetVolumePathNameW(lp.Get(), root.data(), rootCapacity))
                {
                    root.resize(wcslen(root.c_str()));
                    break;
                }
                const DWORD error = ::GetLastError();
                if (error != ERROR_FILENAME_EXCED_RANGE && error != ERROR_INSUFFICIENT_BUFFER &&
                    error != ERROR_MORE_DATA)
                    return FileResult::Error(error);
                if (rootCapacity > (std::numeric_limits<DWORD>::max)() / 2)
                    return FileResult::Error(ERROR_NOT_ENOUGH_MEMORY);
                rootCapacity *= 2;
            }

            std::wstring fsName;
            DWORD fsCapacity = 64;
            DWORD flags = 0, maxComp = 0, serial = 0;
            for (;;)
            {
                fsName.assign(fsCapacity, L'\0');
                if (::GetVolumeInformationW(root.c_str(), NULL, 0, &serial, &maxComp, &flags,
                                            fsName.data(), fsCapacity))
                {
                    fsName.resize(wcslen(fsName.c_str()));
                    break;
                }
                const DWORD error = ::GetLastError();
                if (error != ERROR_FILENAME_EXCED_RANGE && error != ERROR_INSUFFICIENT_BUFFER &&
                    error != ERROR_MORE_DATA)
                    return FileResult::Error(error);
                if (fsCapacity > (std::numeric_limits<DWORD>::max)() / 2)
                    return FileResult::Error(ERROR_NOT_ENOUGH_MEMORY);
                fsCapacity *= 2;
            }
            caps.fileSystemName.swap(fsName);
            static_assert(VolumeFlag::PersistentAcls == FILE_PERSISTENT_ACLS && VolumeFlag::FileCompression == FILE_FILE_COMPRESSION &&
                              VolumeFlag::SupportsEncryption == FILE_SUPPORTS_ENCRYPTION && VolumeFlag::NamedStreams == FILE_NAMED_STREAMS,
                          "VolumeFlag names GetVolumeInformation's own values");
            caps.flags = static_cast<std::uint32_t>(flags);

            DWORD sectorsPerCluster = 0, bytesPerSector = 0, freeClusters = 0, totalClusters = 0;
            caps.bytesPerCluster = 0;
            if (::GetDiskFreeSpaceW(root.c_str(), &sectorsPerCluster, &bytesPerSector,
                                    &freeClusters, &totalClusters))
                caps.bytesPerCluster = sectorsPerCluster * bytesPerSector;
            return FileResult::Ok();
        }
        catch (const std::bad_alloc&)
        {
            return FileResult::Error(ERROR_NOT_ENOUGH_MEMORY);
        }
        catch (const std::length_error&)
        {
            return FileResult::Error(ERROR_NOT_ENOUGH_MEMORY);
        }
    }

    FileResult SetVolumeLabel(const wchar_t* rootPath, const wchar_t* label) override
    {
        LongPath root(rootPath);
        if (!root.IsValid())
            return FileResult::Error(LastErrorOr(ERROR_INVALID_PARAMETER));
        if (!::SetVolumeLabelW(root.Get(), label))
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    FileResult QueryVolumeTrim(const wchar_t* volume, bool* enabled) override
    {
        if (enabled == NULL)
            return FileResult::Error(ERROR_INVALID_PARAMETER);
        LongPath path(volume);
        if (!path.IsValid())
            return FileResult::Error(LastErrorOr(ERROR_INVALID_PARAMETER));
        HANDLE handle = ::CreateFileW(path.Get(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ, NULL,
                                      OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (handle == INVALID_HANDLE_VALUE)
            return FileResult::Error(::GetLastError());

        STORAGE_PROPERTY_QUERY query = {};
        query.PropertyId = (STORAGE_PROPERTY_ID)StorageDeviceTrimProperty;
        query.QueryType = PropertyStandardQuery;
        DEVICE_TRIM_DESCRIPTOR descriptor = {};
        DWORD returned = 0;
        const BOOL ok = ::DeviceIoControl(handle, IOCTL_STORAGE_QUERY_PROPERTY,
                                          &query, sizeof(query), &descriptor, sizeof(descriptor),
                                          &returned, NULL);
        const DWORD error = ok && returned == sizeof(descriptor) ? ERROR_SUCCESS :
                            ok ? ERROR_INVALID_DATA : ::GetLastError();
        ::CloseHandle(handle);
        if (error != ERROR_SUCCESS)
            return FileResult::Error(error);
        *enabled = descriptor.TrimEnabled != 0;
        return FileResult::Ok();
    }

    FileResult QueryVolumeSeekPenalty(const wchar_t* volume, bool* incursPenalty) override
    {
        if (incursPenalty == NULL)
            return FileResult::Error(ERROR_INVALID_PARAMETER);
        LongPath path(volume);
        if (!path.IsValid())
            return FileResult::Error(LastErrorOr(ERROR_INVALID_PARAMETER));
        HANDLE handle = ::CreateFileW(path.Get(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ, NULL,
                                      OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (handle == INVALID_HANDLE_VALUE)
            return FileResult::Error(::GetLastError());

        STORAGE_PROPERTY_QUERY query = {};
        query.PropertyId = (STORAGE_PROPERTY_ID)StorageDeviceSeekPenaltyProperty;
        query.QueryType = PropertyStandardQuery;
        DEVICE_SEEK_PENALTY_DESCRIPTOR descriptor = {};
        DWORD returned = 0;
        const BOOL ok = ::DeviceIoControl(handle, IOCTL_STORAGE_QUERY_PROPERTY,
                                          &query, sizeof(query), &descriptor, sizeof(descriptor),
                                          &returned, NULL);
        const DWORD error = ok && returned == sizeof(descriptor) ? ERROR_SUCCESS :
                            ok ? ERROR_INVALID_DATA : ::GetLastError();
        ::CloseHandle(handle);
        if (error != ERROR_SUCCESS)
            return FileResult::Error(error);
        *incursPenalty = descriptor.IncursSeekPenalty != 0;
        return FileResult::Ok();
    }

    FileResult QueryVolumeRotationRate(const wchar_t* volume, WORD* rpm) override
    {
        if (rpm == NULL)
            return FileResult::Error(ERROR_INVALID_PARAMETER);
        LongPath path(volume);
        if (!path.IsValid())
            return FileResult::Error(LastErrorOr(ERROR_INVALID_PARAMETER));
        HANDLE handle = ::CreateFileW(path.Get(), GENERIC_READ | GENERIC_WRITE,
                                      FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                                      OPEN_EXISTING, 0, NULL);
        if (handle == INVALID_HANDLE_VALUE)
            return FileResult::Error(::GetLastError());

        struct ATAIdentifyDeviceQuery
        {
            ATA_PASS_THROUGH_EX header;
            WORD data[256];
        } query = {};
        query.header.Length = sizeof(query.header);
        query.header.AtaFlags = ATA_FLAGS_DATA_IN;
        query.header.DataTransferLength = sizeof(query.data);
        query.header.TimeOutValue = 3;
        query.header.DataBufferOffset = (DWORD)((BYTE*)&query.data - (BYTE*)&query);
        query.header.CurrentTaskFile[6] = 0xec;
        DWORD returned = 0;
        const BOOL ok = ::DeviceIoControl(handle, IOCTL_ATA_PASS_THROUGH,
                                          &query, sizeof(query), &query, sizeof(query),
                                          &returned, NULL);
        const DWORD error = ok && returned == sizeof(query) ? ERROR_SUCCESS :
                            ok ? ERROR_INVALID_DATA : ::GetLastError();
        ::CloseHandle(handle);
        if (error != ERROR_SUCCESS)
            return FileResult::Error(error);
        *rpm = query.data[217];
        return FileResult::Ok();
    }

    FileResult QueryDriveMediaType(wchar_t driveLetter, DWORD* mediaType) override
    {
        if (mediaType == NULL || !((driveLetter >= L'A' && driveLetter <= L'Z') ||
                                   (driveLetter >= L'a' && driveLetter <= L'z')))
            return FileResult::Error(ERROR_INVALID_PARAMETER);
        wchar_t volume[] = L"\\\\.\\A:";
        volume[4] = driveLetter;
        HANDLE handle = ::CreateFileW(volume, 0, FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (handle == INVALID_HANDLE_VALUE)
            return FileResult::Error(::GetLastError());
        DISK_GEOMETRY geometry[20] = {};
        DWORD returned = 0;
        const BOOL ok = ::DeviceIoControl(handle, IOCTL_STORAGE_GET_MEDIA_TYPES, NULL, 0,
                                          geometry, sizeof(geometry), &returned, NULL);
        const DWORD error = ok && returned >= sizeof(DISK_GEOMETRY) ? ERROR_SUCCESS :
                            ok ? ERROR_INVALID_DATA : ::GetLastError();
        ::CloseHandle(handle);
        if (error != ERROR_SUCCESS)
            return FileResult::Error(error);
        *mediaType = (DWORD)geometry[0].MediaType;
        return FileResult::Ok();
    }

    FileResult QueryVolumeInformation(const wchar_t* rootPath, unsigned fields, VolumeInformation& info) override
    {
        const bool wantLabel = (fields & VolumeInfoLabel) != 0;
        const bool wantFs = (fields & VolumeInfoFileSystem) != 0;
        DWORD capacity = 64;
        for (;;)
        {
            try
            {
                std::vector<wchar_t> label(wantLabel ? capacity : 0, L'\0');
                std::vector<wchar_t> fsName(wantFs ? capacity : 0, L'\0');
                DWORD serial = 0, maxComponent = 0, flags = 0;
                if (::GetVolumeInformationW(rootPath,
                                            wantLabel ? label.data() : NULL, wantLabel ? capacity : 0,
                                            (fields & VolumeInfoSerial) ? &serial : NULL,
                                            (fields & VolumeInfoMaxComponent) ? &maxComponent : NULL,
                                            (fields & VolumeInfoFlags) ? &flags : NULL,
                                            wantFs ? fsName.data() : NULL, wantFs ? capacity : 0))
                {
                    VolumeInformation staged;
                    if (wantLabel)
                    {
                        const size_t length = wcsnlen_s(label.data(), capacity);
                        if (length == capacity)
                            return FileResult::Error(ERROR_INVALID_DATA);
                        staged.label.assign(label.data(), length);
                    }
                    if (wantFs)
                    {
                        const size_t length = wcsnlen_s(fsName.data(), capacity);
                        if (length == capacity)
                            return FileResult::Error(ERROR_INVALID_DATA);
                        staged.fileSystemName.assign(fsName.data(), length);
                    }
                    staged.serialNumber = serial;
                    staged.maxComponentLength = maxComponent;
                    staged.flags = flags;
                    info = std::move(staged);
                    return FileResult::Ok();
                }
            }
            catch (const std::bad_alloc&)
            {
                return FileResult::Error(ERROR_NOT_ENOUGH_MEMORY);
            }
            catch (const std::length_error&)
            {
                return FileResult::Error(ERROR_NOT_ENOUGH_MEMORY);
            }
            const DWORD error = ::GetLastError();
            if ((error != ERROR_MORE_DATA && error != ERROR_INSUFFICIENT_BUFFER &&
                 error != ERROR_FILENAME_EXCED_RANGE) ||
                (!wantLabel && !wantFs) || capacity > (std::numeric_limits<DWORD>::max)() / 2)
                return FileResult::Error(error);
            capacity *= 2;
        }
    }

    FileResult QueryDiskGeometry(const wchar_t* rootPath, DiskGeometry& geometry) override
    {
        DWORD sectors = 0, bytes = 0, freeClusters = 0, totalClusters = 0;
        if (!::GetDiskFreeSpaceW(rootPath, &sectors, &bytes, &freeClusters, &totalClusters))
            return FileResult::Error(::GetLastError());
        geometry.sectorsPerCluster = sectors;
        geometry.bytesPerSector = bytes;
        geometry.freeClusters = freeClusters;
        geometry.totalClusters = totalClusters;
        return FileResult::Ok();
    }

    FileResult QueryVolumePathName(const wchar_t* path, std::wstring& volumeRoot) override
    {
        size_t capacity = wcslen(path) + 2;
        for (;;)
        {
            std::vector<wchar_t> buffer(capacity, L'\0');
            if (::GetVolumePathNameW(path, buffer.data(), (DWORD)buffer.size()))
            {
                volumeRoot.assign(buffer.data());
                return FileResult::Ok();
            }
            const DWORD error = ::GetLastError();
            if ((error != ERROR_FILENAME_EXCED_RANGE && error != ERROR_INSUFFICIENT_BUFFER) ||
                capacity > (std::numeric_limits<DWORD>::max)() / 2)
                return FileResult::Error(error);
            capacity *= 2;
        }
    }

    FileResult BeginDirectoryWatch(const wchar_t* path, bool subtree, DWORD filter, HANDLE& watch) override
    {
        watch = ::FindFirstChangeNotificationW(path, subtree ? TRUE : FALSE, filter);
        if (watch == INVALID_HANDLE_VALUE)
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    FileResult ContinueDirectoryWatch(HANDLE watch) override
    {
        if (!::FindNextChangeNotification(watch))
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    FileResult EndDirectoryWatch(HANDLE watch) override
    {
        if (!::FindCloseChangeNotification(watch))
            return FileResult::Error(::GetLastError());
        return FileResult::Ok();
    }

    UINT QueryDriveType(const wchar_t* rootPath) override
    {
        return ::GetDriveTypeW(rootPath);
    }

    DWORD QueryLogicalDrives() override
    {
        return ::GetLogicalDrives();
    }

    FileResult QueryLogicalDriveStrings(std::vector<std::wstring>& roots) override
    {
        roots.clear();
        std::vector<wchar_t> buffer(64);
        for (;;)
        {
            const DWORD len = ::GetLogicalDriveStringsW(static_cast<DWORD>(buffer.size()), buffer.data());
            if (len == 0)
                return FileResult::Error(::GetLastError());
            if (len < buffer.size())
                break;
            buffer.assign(static_cast<size_t>(len) + 1, L'\0');
        }
        for (const wchar_t* p = buffer.data(); *p != L'\0'; p += wcslen(p) + 1)
            roots.emplace_back(p);
        return FileResult::Ok();
    }

    FileResult QueryDosDeviceTargets(const wchar_t* deviceName, std::vector<std::wstring>& targets) override
    {
        targets.clear();
        DWORD capacity = 256;
        for (;;)
        {
            std::vector<wchar_t> buffer(capacity, L'\0');
            const DWORD length = ::QueryDosDeviceW(deviceName, buffer.data(), capacity);
            if (length != 0)
            {
                for (const wchar_t* p = buffer.data(); p < buffer.data() + length && *p != L'\0'; p += wcslen(p) + 1)
                    targets.emplace_back(p);
                return FileResult::Ok();
            }
            const DWORD error = ::GetLastError();
            if (error != ERROR_INSUFFICIENT_BUFFER || capacity > (std::numeric_limits<DWORD>::max)() / 4)
                return FileResult::Error(error);
            capacity *= 2;
        }
    }

    FileResult QueryVolumeGuidPath(const wchar_t* mountPoint, std::wstring& volumeGuidPath) override
    {
        DWORD capacity = 64;
        for (;;)
        {
            std::vector<wchar_t> buffer(capacity, L'\0');
            if (::GetVolumeNameForVolumeMountPointW(mountPoint, buffer.data(), capacity))
            {
                volumeGuidPath.assign(buffer.data());
                return FileResult::Ok();
            }
            const DWORD error = ::GetLastError();
            if ((error != ERROR_FILENAME_EXCED_RANGE && error != ERROR_MORE_DATA) ||
                capacity > (std::numeric_limits<DWORD>::max)() / 2)
                return FileResult::Error(error);
            capacity *= 2;
        }
    }

    FileResult GetCompressedSize(const wchar_t* path, uint64_t* size) override
    {
        if (size == NULL)
            return FileResult::Error(ERROR_INVALID_PARAMETER);
        LongPath decorated(path);
        if (!decorated.IsValid())
            return FileResult::Error(::GetLastError());
        ULARGE_INTEGER s;
        s.LowPart = ::GetCompressedFileSizeW(decorated.Get(), &s.HighPart);
        if (s.LowPart == INVALID_FILE_SIZE)
        {
            DWORD err = ::GetLastError();
            if (err != NO_ERROR)
                return FileResult::Error(err);
        }
        *size = s.QuadPart;
        return FileResult::Ok();
    }

    FileResult GetReparseData(const wchar_t* path, std::vector<BYTE>& data) override
    {
        data.clear();
        LongPath decorated(path);
        if (!decorated.IsValid())
            return FileResult::Error(::GetLastError());
        HANDLE h = ::CreateFileW(decorated.Get(), FILE_READ_ATTRIBUTES,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                 NULL, OPEN_EXISTING,
                                 FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS,
                                 NULL);
        if (h == INVALID_HANDLE_VALUE)
            return FileResult::Error(::GetLastError());
        data.resize(MAXIMUM_REPARSE_DATA_BUFFER_SIZE);
        DWORD bytes = 0;
        BOOL ok = ::DeviceIoControl(h, FSCTL_GET_REPARSE_POINT, NULL, 0,
                                    data.data(), (DWORD)data.size(), &bytes, NULL);
        DWORD err = ok ? NO_ERROR : ::GetLastError();
        ::CloseHandle(h);
        if (!ok)
        {
            data.clear();
            return FileResult::Error(err);
        }
        data.resize(bytes);
        return FileResult::Ok();
    }

    FileResult SetReparseData(const wchar_t* path, const BYTE* data, size_t len) override
    {
        if (data == NULL || len == 0 ||
            len > MAXIMUM_REPARSE_DATA_BUFFER_SIZE)
            return FileResult::Error(ERROR_INVALID_PARAMETER);
        LongPath decorated(path);
        if (!decorated.IsValid())
            return FileResult::Error(::GetLastError());
        HANDLE h = ::CreateFileW(decorated.Get(), GENERIC_WRITE,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                                 FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS,
                                 NULL);
        if (h == INVALID_HANDLE_VALUE)
            return FileResult::Error(::GetLastError());
        DWORD bytes = 0;
        BOOL ok = ::DeviceIoControl(h, FSCTL_SET_REPARSE_POINT,
                                    const_cast<BYTE*>(data), (DWORD)len,
                                    NULL, 0, &bytes, NULL);
        DWORD err = ok ? NO_ERROR : ::GetLastError();
        ::CloseHandle(h);
        return ok ? FileResult::Ok() : FileResult::Error(err);
    }

    FileResult DeleteDirectoryReparseData(const wchar_t* path) override
    {
        std::vector<BYTE> data;
        const FileResult readResult = GetReparseData(path, data);
        if (!readResult.success)
            return readResult;
        if (data.size() < sizeof(DWORD))
            return FileResult::Error(ERROR_INVALID_REPARSE_DATA);

        const DWORD tag = *(const DWORD*)data.data();
        if (tag != IO_REPARSE_TAG_MOUNT_POINT && tag != IO_REPARSE_TAG_SYMLINK)
            return FileResult::Error(ERROR_REPARSE_TAG_MISMATCH);

        LongPath decorated(path);
        if (!decorated.IsValid())
            return FileResult::Error(LastErrorOr(ERROR_INVALID_PARAMETER));
        HANDLE h = ::CreateFileW(decorated.Get(), GENERIC_WRITE,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE |
                                     FILE_SHARE_DELETE,
                                 NULL, OPEN_EXISTING,
                                 FILE_FLAG_OPEN_REPARSE_POINT |
                                     FILE_FLAG_BACKUP_SEMANTICS,
                                 NULL);
        if (h == INVALID_HANDLE_VALUE)
            return FileResult::Error(::GetLastError());

        REPARSE_GUID_DATA_BUFFER header = {};
        header.ReparseTag = tag;
        DWORD bytes = 0;
        const BOOL ok = ::DeviceIoControl(
            h, FSCTL_DELETE_REPARSE_POINT, &header,
            REPARSE_GUID_DATA_BUFFER_HEADER_SIZE, NULL, 0, &bytes, NULL);
        const DWORD error = ok ? ERROR_SUCCESS : ::GetLastError();
        ::CloseHandle(h);
        return ok ? FileResult::Ok() : FileResult::Error(error);
    }
};

static Win32FileSystem g_win32FileSystem;
IFileSystem* gFileSystem = &g_win32FileSystem;

IFileSystem* GetWin32FileSystem()
{
    return &g_win32FileSystem;
}

DWORD MoveFlagsToWin32(MoveFlags flags)
{
    DWORD win = 0;
    if (HasFlag(flags, MoveFlags::ReplaceExisting)) win |= MOVEFILE_REPLACE_EXISTING;
    if (HasFlag(flags, MoveFlags::CopyAllowed)) win |= MOVEFILE_COPY_ALLOWED;
    if (HasFlag(flags, MoveFlags::WriteThrough)) win |= MOVEFILE_WRITE_THROUGH;
    if (HasFlag(flags, MoveFlags::DelayUntilReboot)) win |= MOVEFILE_DELAY_UNTIL_REBOOT;
    return win;
}
