// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <cstdint>
#include <vector>
#include "SalWinTypes.h"
#include "SalFileTime.h"

struct FileInfo
{
    std::wstring name;
    uint64_t size;
    std::uint64_t creationTime;
    std::uint64_t lastWriteTime;
    DWORD attributes;
    bool isDirectory;
};

struct FileStreamEntry
{
    std::wstring name;
    uint64_t size;
    uint64_t allocationSize;
};

enum VolumeInfoField : unsigned
{
    VolumeInfoLabel = 1,
    VolumeInfoSerial = 2,
    VolumeInfoMaxComponent = 4,
    VolumeInfoFlags = 8,
    VolumeInfoFileSystem = 16,
    VolumeInfoAll = 31,
};

struct VolumeInformation
{
    std::wstring label;
    std::uint32_t serialNumber = 0;
    std::uint32_t maxComponentLength = 0;
    std::uint32_t flags = 0;
    std::wstring fileSystemName;
};

enum class FileMapAccess
{
    Read,
    ReadWrite,
    CopyOnWrite,
};

struct HandleInformation
{
    DWORD attributes = 0;
    std::uint64_t creationTime = 0;
    std::uint64_t lastAccessTime = 0;
    std::uint64_t lastWriteTime = 0;
    uint64_t size = 0;
    DWORD volumeSerialNumber = 0;
    DWORD linkCount = 0;
    uint64_t fileIndex = 0;
};

struct DiskGeometry
{
    std::uint32_t sectorsPerCluster = 0;
    std::uint32_t bytesPerSector = 0;
    std::uint32_t freeClusters = 0;
    std::uint32_t totalClusters = 0;
};

namespace VolumeFlag
{
constexpr std::uint32_t PersistentAcls = 0x00000008;
constexpr std::uint32_t FileCompression = 0x00000010;
constexpr std::uint32_t SupportsEncryption = 0x00020000;
constexpr std::uint32_t NamedStreams = 0x00040000;
}

struct VolumeCapabilities
{
    std::wstring fileSystemName;
    std::uint32_t flags = 0;
    std::uint32_t bytesPerCluster = 0;
    bool SupportsADS() const { return (flags & VolumeFlag::NamedStreams) != 0; }
    bool SupportsCompression() const { return (flags & VolumeFlag::FileCompression) != 0; }
    bool SupportsEncryption() const { return (flags & VolumeFlag::SupportsEncryption) != 0; }
    bool SupportsACLs() const { return (flags & VolumeFlag::PersistentAcls) != 0; }
};

enum class MoveFlags : unsigned
{
    None = 0,
    ReplaceExisting = 1,
    CopyAllowed = 2,
    WriteThrough = 4,
    DelayUntilReboot = 8,
};
inline MoveFlags operator|(MoveFlags a, MoveFlags b)
{
    return (MoveFlags)((unsigned)a | (unsigned)b);
}
inline bool HasFlag(MoveFlags v, MoveFlags f)
{
    return ((unsigned)v & (unsigned)f) != 0;
}

struct FileResult
{
    bool success;
    DWORD errorCode;

    static FileResult Ok() { return {true, 0}; }
    static FileResult Error(DWORD err) { return {false, err}; }
};

class IFileCopyProgress
{
public:
    virtual ~IFileCopyProgress() = default;
    virtual bool IsCancellationRequested() const = 0;
    virtual void OnProgress(uint64_t bytesTransferred, uint64_t totalBytes) = 0;
};

class IFileSystem
{
public:
    virtual ~IFileSystem() {}

    virtual bool FileExists(const wchar_t* path) = 0;
    virtual bool DirectoryExists(const wchar_t* path) = 0;
    virtual FileResult GetFileInfo(const wchar_t* path, FileInfo& info) = 0;

    virtual DWORD GetFileAttributes(const wchar_t* path) = 0;
    virtual FileResult SetFileAttributes(const wchar_t* path, DWORD attributes) = 0;

    virtual FileResult DeleteFile(const wchar_t* path) = 0;
    virtual FileResult MoveFile(const wchar_t* source, const wchar_t* target) = 0;
    virtual FileResult CopyFile(const wchar_t* source, const wchar_t* target, bool failIfExists) = 0;
    virtual FileResult CopyFileWithProgress(const wchar_t* source,
                                            const wchar_t* target,
                                            bool failIfExists,
                                            IFileCopyProgress* progress)
    {
        if (progress != nullptr && progress->IsCancellationRequested())
            return FileResult::Error(ERROR_CANCELLED);
        return this->CopyFile(source, target, failIfExists);
    }

    virtual FileResult CreateDirectory(const wchar_t* path) = 0;
    virtual FileResult CreateDirectoryWithSecurity(const wchar_t* path,
                                                   LPSECURITY_ATTRIBUTES securityAttributes)
    {
        if (securityAttributes == NULL)
            return this->CreateDirectory(path);
        (void)path;
        return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED);
    }
    virtual FileResult RemoveDirectory(const wchar_t* path) = 0;

    virtual HANDLE CreateFile(const wchar_t* path,
                              DWORD desiredAccess,
                              DWORD shareMode,
                              LPSECURITY_ATTRIBUTES securityAttributes,
                              DWORD creationDisposition,
                              DWORD flagsAndAttributes,
                              HANDLE templateFile) = 0;

    virtual HANDLE FindFirstFile(const wchar_t* path, WIN32_FIND_DATAW* findData) = 0;
    virtual BOOL FindNextFile(HANDLE findHandle, WIN32_FIND_DATAW* findData) = 0;
    virtual FileResult CloseFind(HANDLE findHandle)
    { (void)findHandle; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual HANDLE OpenFileForRead(const wchar_t* path, DWORD shareMode = FILE_SHARE_READ) = 0;
    virtual HANDLE OpenRegularFileForRead(const wchar_t* path) { return OpenFileForRead(path); }
    virtual HANDLE CreateFileForWrite(const wchar_t* path, bool failIfExists) = 0;
    virtual FileResult CloseFileHandle(HANDLE h) = 0;

    virtual FileResult ReadFromHandle(HANDLE h, void* buffer, DWORD toRead, DWORD* read)
    { (void)h; (void)buffer; (void)toRead; if (read) *read = 0; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult WriteToHandle(HANDLE h, const void* buffer, DWORD toWrite, DWORD* written)
    { (void)h; (void)buffer; (void)toWrite; if (written) *written = 0; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult ReadFromHandleOverlapped(HANDLE h, void* buffer, DWORD toRead,
                                                 OVERLAPPED* overlapped)
    { (void)h; (void)buffer; (void)toRead; (void)overlapped; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual FileResult WriteToHandleOverlapped(HANDLE h, const void* buffer, DWORD toWrite,
                                                OVERLAPPED* overlapped)
    { (void)h; (void)buffer; (void)toWrite; (void)overlapped; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual FileResult CompleteHandleIo(HANDLE h, OVERLAPPED* overlapped,
                                         DWORD* transferred, bool wait)
    { (void)h; (void)overlapped; if (transferred) *transferred = 0; (void)wait; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual FileResult CancelHandleIo(HANDLE h)
    { (void)h; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult SeekHandle(HANDLE h, int64_t distance, DWORD moveMethod, uint64_t* newPos)
    { (void)h; (void)distance; (void)moveMethod; (void)newPos; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult SetHandleFileTime(HANDLE h, const FILETIME* creation,
                                         const FILETIME* lastAccess, const FILETIME* lastWrite)
    { (void)h; (void)creation; (void)lastAccess; (void)lastWrite; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult GetHandleFileTime(HANDLE h, FILETIME* creation,
                                         FILETIME* lastAccess, FILETIME* lastWrite)
    { (void)h; (void)creation; (void)lastAccess; (void)lastWrite; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult CopyHandlePermissions(HANDLE from, HANDLE to)
    { (void)from; (void)to; return FileResult::Ok(); }

    virtual FileResult GetHandleFileSize(HANDLE h, uint64_t* size)
    { (void)h; if (size) *size = 0; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult QueryHandleInformation(HANDLE h, HandleInformation& info)
    { (void)h; (void)info; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult CreateFileMapObject(HANDLE file, FileMapAccess access, HANDLE& mapping)
    { (void)file; (void)access; mapping = NULL; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual FileResult MapFileView(HANDLE mapping, FileMapAccess access, uint64_t offset, size_t length, void*& view)
    { (void)mapping; (void)access; (void)offset; (void)length; view = nullptr; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual FileResult UnmapFileView(const void* view)
    { (void)view; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual FileResult CloseFileMapObject(HANDLE mapping)
    { (void)mapping; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual DWORD QueryMappingGranularity() { return 65536; }

    virtual FileResult GetHandleStreams(HANDLE h,
                                        std::vector<FileStreamEntry>& streams)
    { (void)h; streams.clear(); return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult FlushHandle(HANDLE h)
    { (void)h; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult DisableNetworkLocalBuffering(HANDLE h)
    { (void)h; return FileResult::Error(ERROR_INVALID_FUNCTION); }

    virtual FileResult SetHandleEnd(HANDLE h)
    { (void)h; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult SetHandleCompression(HANDLE h, bool compress)
    { (void)h; (void)compress; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual FileResult SetHandleCompressionOverlapped(HANDLE h, bool compress,
                                                       OVERLAPPED* overlapped)
    { (void)h; (void)compress; (void)overlapped; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult SetHandleSparse(HANDLE h, bool sparse)
    { (void)h; (void)sparse; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult EncryptPath(const wchar_t* path)
    { (void)path; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual FileResult DecryptPath(const wchar_t* path)
    { (void)path; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult GetPathSecurity(const wchar_t* path, std::vector<BYTE>& sd)
    { (void)path; sd.clear(); return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual FileResult SetPathSecurity(const wchar_t* path, const BYTE* sd, size_t len)
    { (void)path; (void)sd; (void)len; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult MoveFileWithFlags(const wchar_t* source, const wchar_t* target, MoveFlags flags)
    { (void)source; (void)target; (void)flags; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult GetDiskFree(const wchar_t* path, uint64_t* freeForCaller, uint64_t* totalBytes)
    { (void)path; (void)freeForCaller; (void)totalBytes; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult QueryVolumeCapabilities(const wchar_t* path, VolumeCapabilities& caps)
    { (void)path; (void)caps; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult QueryVolumeInformation(const wchar_t* rootPath, unsigned fields, VolumeInformation& info)
    { (void)rootPath; (void)fields; (void)info; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual FileResult QueryDiskGeometry(const wchar_t* rootPath, DiskGeometry& geometry)
    { (void)rootPath; (void)geometry; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual FileResult QueryVolumePathName(const wchar_t* path, std::wstring& volumeRoot)
    { (void)path; (void)volumeRoot; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult SetVolumeLabel(const wchar_t* rootPath, const wchar_t* label)
    { (void)rootPath; (void)label; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult QueryVolumeTrim(const wchar_t* volume, bool* enabled)
    { (void)volume; if (enabled) *enabled = false; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual FileResult QueryVolumeSeekPenalty(const wchar_t* volume, bool* incursPenalty)
    { (void)volume; if (incursPenalty) *incursPenalty = true; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual FileResult QueryVolumeRotationRate(const wchar_t* volume, WORD* rpm)
    { (void)volume; if (rpm) *rpm = 0; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual FileResult QueryDriveMediaType(wchar_t driveLetter, DWORD* mediaType)
    { (void)driveLetter; if (mediaType) *mediaType = 0; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult BeginDirectoryWatch(const wchar_t* path, bool subtree, DWORD filter, HANDLE& watch)
    { (void)path; (void)subtree; (void)filter; watch = INVALID_HANDLE_VALUE; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual FileResult ContinueDirectoryWatch(HANDLE watch)
    { (void)watch; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual FileResult EndDirectoryWatch(HANDLE watch)
    { (void)watch; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual UINT QueryDriveType(const wchar_t* rootPath)
    { (void)rootPath; return DRIVE_UNKNOWN; }
    virtual DWORD QueryLogicalDrives()
    { return 0; }
    virtual FileResult QueryLogicalDriveStrings(std::vector<std::wstring>& roots)
    { roots.clear(); return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual FileResult QueryDosDeviceTargets(const wchar_t* deviceName, std::vector<std::wstring>& targets)
    { (void)deviceName; targets.clear(); return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }
    virtual FileResult QueryVolumeGuidPath(const wchar_t* mountPoint, std::wstring& volumeGuidPath)
    { (void)mountPoint; (void)volumeGuidPath; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult GetCompressedSize(const wchar_t* path, uint64_t* size)
    { (void)path; if (size) *size = 0; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult GetReparseData(const wchar_t* path, std::vector<BYTE>& data)
    { (void)path; data.clear(); return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult SetReparseData(const wchar_t* path, const BYTE* data, size_t len)
    { (void)path; (void)data; (void)len; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult DeleteDirectoryReparseData(const wchar_t* path)
    { (void)path; return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual FileResult ReplaceFileWithBackup(const wchar_t* original, const wchar_t* replacement,
                                             const wchar_t* backup)
    {
        (void)original;
        (void)replacement;
        (void)backup;
        return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED);
    }

    virtual FileResult SetPathFileTime(const wchar_t* path, const FILETIME* creation,
                                       const FILETIME* access, const FILETIME* write)
    {
        (void)path;
        (void)creation;
        (void)access;
        (void)write;
        return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED);
    }
    virtual FileResult ResolvePathForComparison(const wchar_t* path, std::wstring& key)
    {
        (void)path;
        key.clear();
        return FileResult::Error(ERROR_CALL_NOT_IMPLEMENTED);
    }
};

extern IFileSystem* gFileSystem;

IFileSystem* GetWin32FileSystem();

DWORD MoveFlagsToWin32(MoveFlags flags);
