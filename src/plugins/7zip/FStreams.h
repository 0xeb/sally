// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "7za/CPP/7zip/Common/FileStreams.h"

// 7-Zip's file streams take its own path type: Windows' wide path as it is; on POSIX the system's name
// (UTF-8, '/') of the plugin's path, and its file times as timespec
#ifdef _WIN32
inline FString SevenZipFilePath(const wchar_t* name) { return FString(name); }
inline bool SevenZipFileTime(const FILETIME* time, CFiTime& out) { out = *time; return true; }
#else
inline FString SevenZipFilePath(const wchar_t* name)
{
    std::string path;
    return SalPosixSystemPath(name, path) ? FString(path.c_str()) : FString();
}
inline bool SevenZipFileTime(const FILETIME* time, CFiTime& out) { return ::FILETIME_To_timespec(*time, out); }
#endif

class CRetryableOutFileStream : public IOutStream, public CMyUnknownImp
{
    Z7_COM_UNKNOWN_IMP_2(IOutStream, ISequentialOutStream)
public:
    CRetryableOutFileStream(HWND hParentWnd);

    virtual ~CRetryableOutFileStream() {}

    STDMETHOD(Write)
    (const void* data, UInt32 size, UInt32* processedSize) Z7_COM7F_E;

    STDMETHOD(Seek)(Int64 offset, UInt32 origin, UInt64* position) Z7_COM7F_E { return Stream->Seek(offset, origin, position); }
    STDMETHOD(SetSize)(UInt64 size) Z7_COM7F_E { return Stream->SetSize(size); }
    bool Open(const wchar_t* name, DWORD disposition)
    {
        const FString path = SevenZipFilePath(name);
        return disposition == OPEN_EXISTING ? FileStream->Open_EXISTING(path) :
               FileStream->Create_ALWAYS_or_Open_ALWAYS(path, disposition == CREATE_ALWAYS);
    }
    bool Create(const wchar_t* name, bool overwrite) { return overwrite ? FileStream->Create_ALWAYS(SevenZipFilePath(name)) : FileStream->Create_NEW(SevenZipFilePath(name)); }
    HRESULT Close() { return FileStream->Close(); }
    bool SetMTime(const FILETIME* time)
    {
        CFiTime t;
        return SevenZipFileTime(time, t) && FileStream->SetMTime(&t);
    }

private:
    COutFileStream* FileStream;
    CMyComPtr<IOutStream> Stream;
    HWND hParentWnd;
};

class CRetryableInFileStream : public IInStream, public IStreamGetSize, public CMyUnknownImp
{
    Z7_COM_UNKNOWN_IMP_3(IInStream, ISequentialInStream, IStreamGetSize)
public:
    CRetryableInFileStream(HWND hParentWnd);

    virtual ~CRetryableInFileStream() {}

    STDMETHOD(Read)
    (void* data, UInt32 size, UInt32* processedSize) Z7_COM7F_E;

    STDMETHOD(Seek)(Int64 offset, UInt32 origin, UInt64* position) Z7_COM7F_E { return Stream->Seek(offset, origin, position); }
    STDMETHOD(GetSize)(UInt64* size) Z7_COM7F_E { return FileStream->GetSize(size); }
    bool Open(const wchar_t* name) { return FileStream->Open(SevenZipFilePath(name)); }

private:
    CInFileStream* FileStream;
    CMyComPtr<IInStream> Stream;
    HWND hParentWnd;
};
