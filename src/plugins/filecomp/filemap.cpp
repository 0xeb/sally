// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

static FileMapAccess ToFileMapAccess(CAccessType access)
{
    return access == atReadWrite ? FileMapAccess::ReadWrite
           : access == atWriteCopy ? FileMapAccess::CopyOnWrite
                                   : FileMapAccess::Read;
}

CFileMapping::CFileMapping(DWORD minViewSize)
{
    CALL_STACK_MESSAGE2("CFileMapping::CFileMapping(0x%X)", minViewSize);
    File = INVALID_HANDLE_VALUE;
    FileSize = 0;
    MapObject = NULL;
    View = NULL;
    MinViewSize = minViewSize;
    AllocationGranularity = gFileSystem->QueryMappingGranularity();
}

void CFileMapping::Destroy()
{
    CALL_STACK_MESSAGE1("CFileMapping::Destroy()");
    if (View)
    {
        gFileSystem->UnmapFileView(View);
        View = NULL;
    }
    if (MapObject)
    {
        gFileSystem->CloseFileMapObject(MapObject);
        MapObject = NULL;
    }
    if (File != INVALID_HANDLE_VALUE)
    {
        gFileSystem->CloseFileHandle(File);
        File = INVALID_HANDLE_VALUE;
    }
}

void CFileMapping::Release()
{
    CALL_STACK_MESSAGE1("CFileMapping::Release()");
    File = INVALID_HANDLE_VALUE;
    MapObject = NULL;
    View = NULL;
}

BOOL CFileMapping::SetFile(HANDLE file, CAccessType access)
{
    CALL_STACK_MESSAGE1("CFileMapping::SetFile(, )");
    Destroy();
    Access = access;
    File = file;
    HandleInformation fi;
    if (!gFileSystem->QueryHandleInformation(file, fi).success)
        return FALSE;
    FileSize = fi.size;
    if (FileSize)
    {
        HANDLE mapping = NULL;
        if (!gFileSystem->CreateFileMapObject(File, ToFileMapAccess(Access), mapping).success)
            return FALSE;
        MapObject = mapping;
    }
    return TRUE;
}

void* CFileMapping::MapViewOfFile(QWORD offset, DWORD size)
{
    CALL_STACK_MESSAGE_NONE
    // CALL_STACK_MESSAGE2("CFileMapping::MapViewOfFile(, 0x%X)", size);
    if (FileSize == 0)
        return NULL;
    if (!View || offset < ViewOffset ||
        offset + size > ViewOffset + ViewSize)
    {
        if (View)
        {
            gFileSystem->UnmapFileView(View);
            View = NULL;
        }
        QWORD offsetAligned = offset / AllocationGranularity * AllocationGranularity;
        DWORD s = std::max(
            size + DWORD(offset - offsetAligned),
            DWORD(std::min(
                QWORD(MinViewSize), FileSize - offsetAligned)));
        void* ret = NULL;
        if (!gFileSystem->MapFileView(MapObject, ToFileMapAccess(Access), offsetAligned, s, ret).success)
            return NULL;
        View = ret;
        ViewOffset = offsetAligned;
        ViewSize = s;
    }
    return (char*)View + (offset - ViewOffset);
}

#if (FILE_ATTRIBUTE_ENCRYPTED != 0x00004000) && !defined(ALG_SID_AES_256)
#define ULONG_PTR UINT_PTR // Old SDK compatibility
#endif

BOOL CFileMapping::IsFileIOException(EXCEPTION_POINTERS* e)
{
    CALL_STACK_MESSAGE1("CFileMapping::IsFileIOException()");
    if ((e->ExceptionRecord->ExceptionCode == EXCEPTION_IN_PAGE_ERROR ||
         e->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) &&
        e->ExceptionRecord->NumberParameters >= 2 &&
        View != 0 &&
        e->ExceptionRecord->ExceptionInformation[1] >= (ULONG_PTR)View &&
        e->ExceptionRecord->ExceptionInformation[1] < (ULONG_PTR)View + ViewSize)
    {
        return TRUE;
    }
    return FALSE;
}