// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "CreateDirectoryFlow.h"
#include "SalGetFullName.h"

#include "../consts.h"
#include "IFileSystem.h"
#include "fsutil.h"
#include "unicode/helpers.h"

namespace
{
IFileSystem* GetActiveFileSystem()
{
    return gFileSystem != NULL ? gFileSystem : GetWin32FileSystem();
}
}

namespace sally::filesystem
{
void NormalizeManualCreateInputW(std::wstring& inputPath)
{
    NewDirectoryNormalize(PathFlavor::Windows, inputPath);
}

bool PrepareCreateDirectoryTargetW(const std::wstring& inputPath,
                                   const wchar_t* currentDir,
                                   CreateDirectoryPlan& plan,
                                   CreateDirectoryFailure* failure)
{
    return NewDirectoryPrepare(PathFlavor::Windows, inputPath, currentDir, plan, failure,
                               [](wchar_t drive) { return std::wstring(SalGetDefaultDirForDrive(drive)); });
}

bool DirectoryExistsW(const std::wstring& path)
{
    if (path.empty())
        return false;

    DWORD attrs = GetActiveFileSystem()->GetFileAttributes(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool IsManualCreateLeafInvalidW(const std::wstring& path)
{
    return NewDirectoryLeafInvalid(PathFlavor::Windows, path);
}

bool EnsureDirectoryTreeExistsW(const std::wstring& dirPath,
                                bool manualCreate,
                                std::wstring* firstCreatedDir,
                                CreateDirectoryFailure* failure)
{
    return NewDirectoryEnsureTree(PathFlavor::Windows, *GetActiveFileSystem(), dirPath, manualCreate, firstCreatedDir,
                                  failure);
}
}

BOOL SalCreateDirectoryExW(const wchar_t* name, DWORD* err)
{
    if (err != NULL)
        *err = 0;
    if (name == NULL || *name == 0)
    {
        if (err != NULL)
            *err = ERROR_INVALID_NAME;
        SetLastError(ERROR_INVALID_NAME);
        return FALSE;
    }

    IFileSystem* fileSystem = GetActiveFileSystem();
    std::wstring nameW(name);
    std::wstring createNameW = MakeCopyWithBackslashIfNeededW(name);
    bool nameUnmodified = (createNameW == nameW);

    FileResult initialCreate = fileSystem->CreateDirectory(createNameW.c_str());
    if (initialCreate.success)
        return TRUE;

    DWORD errLoc = initialCreate.errorCode;
    if (nameUnmodified &&
        (errLoc == ERROR_FILE_EXISTS || errLoc == ERROR_ALREADY_EXISTS))
    {
        WIN32_FIND_DATAW data;
        HANDLE find = fileSystem != NULL ? fileSystem->FindFirstFile(nameW.c_str(), &data)
                                         : INVALID_HANDLE_VALUE;
        if (find != INVALID_HANDLE_VALUE)
        {
            fileSystem->CloseFind(find);

            const wchar_t* targetNameW = SalPathFindFileNameW(name);

            if (StrICmpW(targetNameW, data.cAlternateFileName) == 0 &&
                StrICmpW(targetNameW, data.cFileName) != 0)
            {
                std::wstring tmpNameW = nameW;
                CutDirectoryW(tmpNameW);
                SalPathAddBackslashW(tmpNameW);
                size_t tmpNamePartPos = tmpNameW.size();
                std::wstring origFullNameW = tmpNameW;
                SalPathAppendW(origFullNameW, data.cFileName);
                tmpNameW = origFullNameW;

                DWORD num = (SalGetTickCount() / 10) % 0xFFF;
                DWORD origFullNameAttr = fileSystem->GetFileAttributes(origFullNameW.c_str());
                while (1)
                {
                    wchar_t tmpSuffix[8];
                    swprintf(tmpSuffix, _countof(tmpSuffix), L"sal%03X", num++);
                    tmpNameW.resize(tmpNamePartPos);
                    tmpNameW += tmpSuffix;
                    FileResult tempMove = fileSystem->MoveFile(origFullNameW.c_str(), tmpNameW.c_str());
                    if (tempMove.success)
                        break;

                    DWORD moveErr = tempMove.errorCode;
                    if (moveErr != ERROR_FILE_EXISTS && moveErr != ERROR_ALREADY_EXISTS)
                    {
                        tmpNameW.clear();
                        break;
                    }
                }

                if (!tmpNameW.empty())
                {
                    BOOL createDirDone = fileSystem->CreateDirectory(nameW.c_str()).success;
                    if (!fileSystem->MoveFile(tmpNameW.c_str(), origFullNameW.c_str()).success)
                    {
                        TRACE_I("Unexpected situation: unable to rename file from tmp-name to original long file name!");
                        if (createDirDone)
                        {
                            if (fileSystem->RemoveDirectory(nameW.c_str()).success)
                                createDirDone = FALSE;
                            if (!fileSystem->MoveFile(tmpNameW.c_str(), origFullNameW.c_str()).success)
                                TRACE_E("Fatal unexpected situation: unable to rename file from tmp-name to original long file name!");
                        }
                    }
                    else if ((origFullNameAttr & FILE_ATTRIBUTE_ARCHIVE) == 0)
                    {
                        fileSystem->SetFileAttributes(origFullNameW.c_str(), origFullNameAttr);
                    }

                    if (createDirDone)
                        return TRUE;
                }
            }
        }
    }

    if (err != NULL)
        *err = errLoc;
    return FALSE;
}
