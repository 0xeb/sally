// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/SalLock.h"

#include <map>

#include "7za/CPP/Common/MyCom.h"
#include "7za/CPP/Common/MyString.h"

#include "7za/CPP/7zip/IPassword.h"

//#include "7za/Common/String.h"
//#include "7za/Common/StdOutStream.h"

#include "7za/CPP/7zip/Common/FileStreams.h"

//#include "7za/7zip/IPassword.h"

#include "7za/CPP/7zip/Archive/IArchive.h"
//#include "../Common/ZipRegistry.h"
//#include "include/7zip/Archive/IFolder.h"

#include "structs.h"
#include "FStreams.h"

struct CArchiveItemInfo;

typedef std::map<UINT32, CArchiveItemInfo*> ItemsToExtractMap;

class CExtractCallbackImp : public IArchiveExtractCallback,
                            //  public IFolderArchiveExtractCallback,
                            public ICryptoGetTextPassword,
                            public CMyUnknownImp
{
public:
    Z7_COM_UNKNOWN_IMP_1(ICryptoGetTextPassword)
public:

    // IProgress
    STDMETHOD(SetTotal)
    (UINT64 size) Z7_COM7F_E;
    STDMETHOD(SetCompleted)
    (const UINT64* completeValue) Z7_COM7F_E;

    // IExtractCallback200
    STDMETHOD(GetStream)
    (UINT32 index, ISequentialOutStream** outStream, INT32 askExtractMode) Z7_COM7F_E;
    STDMETHOD(PrepareOperation)
    (INT32 askExtractMode) Z7_COM7F_E;
    STDMETHOD(SetOperationResult)
    (INT32 resultEOperationResult) Z7_COM7F_E;

    // ICryptoGetTextPassword
    STDMETHOD(CryptoGetTextPassword)
    (BSTR* password) Z7_COM7F_E;

private:
    CQuadWord Total;
    CQuadWord Completed;

    CMyComPtr<IInArchive> ArchiveHandler;
    ItemsToExtractMap& ItemsToExtract;

    const wchar_t* TargetDir;
    std::wstring TargetFileName;

    bool ExtractMode;
    struct CProcessedFileInfo
    {
        FILETIME LastWrite;
        bool IsDirectory;
        bool AttributesAreDefined;
        UINT32 Attributes;
        UINT64 Size;
        UString FileName;
        UString Name;
    } ProcessedFileInfo;

    CRetryableOutFileStream* OutFileStreamSpec;
    CMyComPtr<ISequentialOutStream> OutFileStream;

    FILETIME UTCLastWriteTimeDefault;
    DWORD AttributesDefault;

    bool PasswordIsDefined;
    UString& Password;
    //  bool Silent;  // Silent is for skip, which is not implemented in 7za.dll

    // synchronization for calls
    CSalLock CSExtract;

    enum EOperationMode
    {
        Ask,
        Keep,
        Delete,
        Overwrite,
        Skip,
        Cancel
    };
    // behavior of the callback when a data error occurs
    BOOL DataErrorSilent; // whether to ask about Keep or Delete
    EOperationMode DataErrorMode;
    BOOL DataErrorDeleteSilent; // report an error when deleting
    BOOL SilentDelete;

    //  EOperationMode OverwriteMode;
    //  BOOL OverwriteSilent;   // whether to ask about Overwrite or Skip
    DWORD OverwriteSilent;
    BOOL OverwriteSkip;
    BOOL OverwriteCancel;

    BOOL WholeFile;
    BOOL TestOperation;       // InitTest: Test Archive, not an extraction
    bool DamagedBeforeOutput; // the engine asked for the file to be verified without writing: its data is damaged

    HWND hProgWnd;

public:
    CExtractCallbackImp(HWND _hProgWnd, UString& password, ItemsToExtractMap& itemsToExtract);
    ~CExtractCallbackImp();

    BOOL Init(IInArchive* archive, const wchar_t* outDir,
              const FILETIME& utcLastWriteTimeDefault, DWORD attributesDefault,
              BOOL silentDelete = FALSE);
    BOOL InitTest();

    int NumErrors;

    const wchar_t* GetFileName() { return TargetFileName.c_str(); }
    FILETIME GetLastWrite() { return ProcessedFileInfo.LastWrite; }
    DWORD GetAttr() { return ProcessedFileInfo.Attributes; }
    UINT64 GetSize() { return ProcessedFileInfo.Size; }
    const wchar_t* GetName() { return ProcessedFileInfo.Name; }

    BOOL* GetOverwriteSkip() { return &OverwriteSkip; }
    DWORD* GetOverwriteSilent() { return &OverwriteSilent; }

    void SetOverwriteCancel(BOOL state = TRUE) { OverwriteCancel = state; }

    void Cleanup();

    CQuadWord& GetTotalSize() { return Total; }
    CQuadWord& GetCompletedSize() { return Completed; }

private:
    BOOL OnDataError();
    LRESULT Error(int resID, ...);
};
