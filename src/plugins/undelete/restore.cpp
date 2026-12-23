// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "undelete.rh"
#include "undelete.rh2"
#include "lang\lang.rh"

#include "miscstr.h"
#include "os.h"

#include "miscstr.h"
#include "volume.h"
#include "snapshot.h"
#include "dialogs.h"
#include "undelete.h"
#include "restore.h"

#define COPY_BUFFER_SIZE (256 * 1024)

// ****************************************************************************
//
// RestoreEncryptedFiles
//

std::wstring GetSCFData(FILETIME* lastWrite, const CQuadWord& size);

static CRestoreProgressDlg* Progress;
static HWND hProgressWnd;
static QWORD FileProgress, FileTotal;
static QWORD TotalProgress, GrandTotal;
static DWORD SrcSilentMask, DstSilentMask, DirSilentMask;

static void UpdateRestoreProgress()
{
    CALL_STACK_MESSAGE1("UpdateRestoreProgress()");
    if (FileTotal)
        Progress->SetFileProgress((DWORD)(FileProgress * 1000 / FileTotal));
    if (GrandTotal)
        Progress->SetTotalProgress((DWORD)(TotalProgress * 1000 / GrandTotal));
}

struct IMPORT_CONTEXT
{
    SAFE_FILE* file;
    HWND parent;
};

static DWORD WINAPI RestoreCallback(PBYTE data, PVOID _ctx, PULONG plen)
{
    CALL_STACK_MESSAGE1("RestoreCallback()");
    IMPORT_CONTEXT* ctx = (IMPORT_CONTEXT*)_ctx;
    DWORD numread;
    if (!SalamanderSafeFile->SafeFileRead(ctx->file, data, *plen, &numread, ctx->parent, BUTTONS_RETRYCANCEL, NULL, NULL) ||
        Progress->GetWantCancel())
    {
        return ERROR_CANCELLED;
    }
    FileProgress += numread;
    TotalProgress += numread;
    UpdateRestoreProgress();
    *plen = numread;
    return ERROR_SUCCESS;
}

static BOOL RestoreFile(const wchar_t* fileName, const wchar_t* sourcePath, const wchar_t* targetPath, bool& complete)
{
    CALL_STACK_MESSAGE4("RestoreFile(%ls, %ls, %ls)", fileName, sourcePath, targetPath);

    BOOL ret = TRUE;
    std::wstring srcpath(sourcePath);
    std::wstring dstpath(targetPath);

    // prepare source and target paths
    SPLSalPathAppendOwned(srcpath, fileName);
    SPLSalPathAppendOwned(dstpath, fileName);

    // open source file
    SAFE_FILE srcfile;
    DWORD button;
    if (!SalamanderSafeFile->SafeFileOpen(&srcfile, srcpath.c_str(), GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING,
                                          FILE_FLAG_SEQUENTIAL_SCAN, hProgressWnd, BUTTONS_RETRYSKIPCANCEL, &button, &SrcSilentMask))
    {
        complete = false;
        return button != DIALOG_CANCEL;
    }

    // get information from source file
    DWORD attr = FILE_ATTRIBUTE_NORMAL;
    CQuadWord size(0, 0);
    WIN32_FIND_DATAW w32fd;
    HANDLE hfind = gFileSystem->FindFirstFile(srcpath.c_str(), &w32fd);
    if (hfind != INVALID_HANDLE_VALUE)
    {
        attr = w32fd.dwFileAttributes;
        size = CQuadWord(w32fd.nFileSizeLow, w32fd.nFileSizeHigh);
        gFileSystem->CloseFind(hfind);
    }
    FILETIME times[3];
    gFileSystem->GetHandleFileTime(srcfile.HFile, times, times + 1, times + 2);

    // ensure it really is backup of encrypted file:
    // - extension must be .bak
    BOOL real = FALSE;
    if (srcpath.size() > 3)
        real = !_wcsicmp(srcpath.c_str() + srcpath.size() - 4, L".bak");
    // - it must contain 'ROBS' signature
    DWORD sig[3], numread;
    if (real && gFileSystem->ReadFromHandle(srcfile.HFile, sig, sizeof(sig), &numread).success &&
        numread == sizeof(sig) && (sig[1] != 0x004f0052 || sig[2] != 0x00530042))
        real = FALSE;
    SalSetFilePointerCompat(srcfile.HFile, 0, NULL, FILE_BEGIN);

    // remove .bak extension for target file, if it is real backup
    if (real)
        dstpath.resize(dstpath.size() - 4);

    // init progress
    FileProgress = 1;
    FileTotal = size.Value + 1;
    TotalProgress++;
    UpdateRestoreProgress();
    Progress->SetSourceFileName(srcpath.c_str());
    Progress->SetDestFileName(dstpath.c_str());

    // create target file
    SAFE_FILE dstfile;
    BOOL skipped;
    const std::wstring sourceInfo = GetSCFData(times, size);
    HANDLE hdst = SalamanderSafeFile->SafeFileCreate(dstpath.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                                     FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, FALSE, hProgressWnd, srcpath.c_str(),
                                                     sourceInfo.c_str(), &DstSilentMask, TRUE, &skipped, NULL, 0, NULL, &dstfile);
    if (skipped)
    {
        complete = false;
        SalamanderSafeFile->SafeFileClose(&srcfile);
        // skip file in progress
        FileProgress = 0;
        TotalProgress += size.Value;
        UpdateRestoreProgress();
        return TRUE;
    }
    if (hdst == INVALID_HANDLE_VALUE)
        return FALSE;

    // recover encrypted files from backup
    if (real)
    {
        // OpenEncryptedFileRaw (and others) unfortunately has own write to output file, we will open file
        // with SafeFileCreate anyway for error handling, but we need to close it
        SalamanderSafeFile->SafeFileClose(&dstfile);

        // restore
        IMPORT_CONTEXT ctx = {&srcfile, hProgressWnd};
        PVOID context;
        DWORD result;
        if ((result = OpenEncryptedFileRawW(dstpath.c_str(), CREATE_FOR_IMPORT, &context)) != ERROR_SUCCESS ||
            (result = WriteEncryptedFileRaw(RestoreCallback, (PVOID)&ctx, context)) != ERROR_SUCCESS)
        {
            if (result != ERROR_CANCELLED) // return on cancel from user
            {
                SetLastError(result);
                String<wchar_t>::SysError(IDS_UNDELETE, IDS_ERRORENCRYPTED);
            }
            ret = FALSE;
        }
        CloseEncryptedFileRaw(context);
    }
    else // otherwise only copy
    {
        BYTE* buffer = new BYTE[COPY_BUFFER_SIZE];

        do
        {
            DWORD numwritten;
            if (!SalamanderSafeFile->SafeFileRead(&srcfile, buffer, COPY_BUFFER_SIZE, &numread, hProgressWnd, BUTTONS_RETRYCANCEL, NULL, NULL) ||
                !SalamanderSafeFile->SafeFileWrite(&dstfile, buffer, numread, &numwritten, hProgressWnd, BUTTONS_RETRYCANCEL, NULL, NULL) ||
                Progress->GetWantCancel())
            {
                ret = FALSE;
                break;
            }
            FileProgress += numread;
            TotalProgress += numread;
            UpdateRestoreProgress();
        } while (numread == COPY_BUFFER_SIZE);

        delete[] buffer;
        SalamanderSafeFile->SafeFileClose(&dstfile);
    }
    SalamanderSafeFile->SafeFileClose(&srcfile);

    // set time and attributes
    if (ret)
    {
        HANDLE hf = gFileSystem->CreateFile(dstpath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (hf != INVALID_HANDLE_VALUE)
        {
            gFileSystem->SetHandleFileTime(hf, times, times + 1, times + 2);
            gFileSystem->CloseFileHandle(hf);
        }
        gFileSystem->SetFileAttributes(dstpath.c_str(), attr | FILE_ATTRIBUTE_ENCRYPTED);
    }
    // on cancel remove incomplete file
    else if (Progress->GetWantCancel())
    {
        gFileSystem->DeleteFile(dstpath.c_str());
    }

    return ret;
}

static BOOL RestoreDir(const wchar_t* fileName, const wchar_t* sourcePath, const wchar_t* targetPath, bool& complete)
{
    CALL_STACK_MESSAGE4("RestoreDir(%ls, %ls, %ls)", fileName, sourcePath, targetPath);

    // prepare source and target paths
    std::wstring srcpath(sourcePath);
    std::wstring dstpath(targetPath);
    SPLSalPathAppendOwned(srcpath, fileName);
    SPLSalPathAppendOwned(dstpath, fileName);

    // update progress
    FileProgress = 0;
    FileTotal = 1;
    TotalProgress++;
    UpdateRestoreProgress();
    Progress->SetSourceFileName(srcpath.c_str());
    Progress->SetDestFileName(dstpath.c_str());

    // create directory
    BOOL skipped;
    if (SalamanderSafeFile->SafeFileCreate(dstpath.c_str(), 0, 0, 0, TRUE, hProgressWnd, NULL, NULL,
                                           &DirSilentMask, TRUE, &skipped, NULL, 0, NULL, NULL) == INVALID_HANDLE_VALUE)
    {
        complete = false;
        return skipped;
    }

    // list and restore all files in directory
    BOOL ret = TRUE;
    HANDLE hFind;
    WIN32_FIND_DATAW fd;
    std::wstring searchPath = srcpath;
    SPLSalPathAppendOwned(searchPath, L"*");

    if ((hFind = HANDLES_Q(gFileSystem->FindFirstFile(searchPath.c_str(), &fd))) != INVALID_HANDLE_VALUE)
    {
        do
        {
            if (fd.cFileName[0] != 0 && wcscmp(fd.cFileName, L".") && wcscmp(fd.cFileName, L".."))
            {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                    ret = RestoreDir(fd.cFileName, srcpath.c_str(), dstpath.c_str(), complete);
                else
                    ret = RestoreFile(fd.cFileName, srcpath.c_str(), dstpath.c_str(), complete);
            }
        } while (ret && gFileSystem->FindNextFile(hFind, &fd));
        if (ret && GetLastError() != ERROR_NO_MORE_FILES) complete = false;
        HANDLES(gFileSystem->CloseFind(hFind).success);
    }
    else if (GetLastError() != ERROR_FILE_NOT_FOUND) complete = false;
    // set attribute
    DWORD attr = SalamanderGeneral->SalGetFileAttributes(srcpath.c_str());
    if (attr != INVALID_FILE_ATTRIBUTES)
        gFileSystem->SetFileAttributes(dstpath.c_str(), attr);

    return ret;
}

static QWORD GetDirSize(const std::wstring& parentPath, const wchar_t* dirname,
                        BOOL* cancel, bool& complete)
{
    SLOW_CALL_STACK_MESSAGE3("GetDirSize(%ls, %ls)", parentPath.c_str(), dirname);

    HANDLE hFind;
    WIN32_FIND_DATAW fd;
    std::wstring path = parentPath;
    SPLSalPathAppendOwned(path, dirname);
    std::wstring searchPath = path;
    SPLSalPathAppendOwned(searchPath, L"*");
    QWORD total = 0;

    if ((hFind = HANDLES_Q(gFileSystem->FindFirstFile(searchPath.c_str(), &fd))) != INVALID_HANDLE_VALUE)
    {
        do
        {
            if (fd.cFileName[0] != 0 && wcscmp(fd.cFileName, L".") && wcscmp(fd.cFileName, L".."))
            {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                    total += GetDirSize(path, fd.cFileName, cancel, complete) + 1;
                else
                    total += MAKEQWORD(fd.nFileSizeLow, fd.nFileSizeHigh) + 1;
            }

            if (*cancel || (GetAsyncKeyState(VK_ESCAPE) & 0x8001) ||
                SalamanderGeneral->GetSafeWaitWindowClosePressed())
            {
                HANDLES(gFileSystem->CloseFind(hFind).success);
                *cancel = TRUE;
                return 0;
            }
        } while (gFileSystem->FindNextFile(hFind, &fd));
        if (GetLastError() != ERROR_NO_MORE_FILES) complete = false;
        HANDLES(gFileSystem->CloseFind(hFind).success);
    }
    else if (GetLastError() != ERROR_FILE_NOT_FOUND) complete = false;
    return total;
}

BOOL PrepareRestoreDirectory(const wchar_t* targetPath, HWND parent)
{
    if (targetPath == NULL || targetPath[0] == L'\0' ||
        wcsspn(targetPath, L" \t\r\n") == wcslen(targetPath))
    {
        SalamanderGeneral->SalMessageBox(parent, String<wchar_t>::LangStr(IDS_PATHNOTFOUND).c_str(),
                                         String<wchar_t>::LangStr(IDS_RESTORE).c_str(), MB_OK | MB_ICONEXCLAMATION);
        return FALSE;
    }
    return SalamanderGeneral->CheckAndCreateDirectory(targetPath, parent, FALSE);
}

BOOL RestoreEncryptedFiles(const wchar_t* targetPath, HWND parent, bool* fullSuccess)
{
    CALL_STACK_MESSAGE2("RestoreEncryptedFiles(%ls, )", targetPath);
    if (fullSuccess) *fullSuccess = false;
    bool complete = true;

    if (!PrepareRestoreDirectory(targetPath, parent))
        return FALSE;

    // check EFS support on target path
    std::wstring resolvedPath;
    UndeleteGetResolvedRootPath(targetPath, resolvedPath);

    VolumeInformation volume;
    if (!gFileSystem->QueryVolumeInformation(resolvedPath.c_str(), VolumeInfoFlags, volume).success)
        return String<wchar_t>::SysError(IDS_RESTORE, IDS_ERROROPENINGVOLUME);
    if (!(volume.flags & FILE_SUPPORTS_ENCRYPTION))
    {
        return String<wchar_t>::Error(IDS_RESTORE, IDS_NOEFS);
    }

    // init
    std::wstring sourcePath;
    if (!SPLGetPanelPathOwned(SalamanderGeneral, PANEL_SOURCE, sourcePath))
        return FALSE;
    int selfiles, seldirs;
    SalamanderGeneral->GetPanelSelection(PANEL_SOURCE, &selfiles, &seldirs);
    BOOL focused = (selfiles == 0 && seldirs == 0);

    // get total size of selected files and directories
    SalamanderGeneral->CreateSafeWaitWindow(String<wchar_t>::LangStr(IDS_READINGTREE).c_str(), NULL, 1500, TRUE, parent);
    const CFileData* fd;
    FileProgress = FileTotal = 0;
    TotalProgress = GrandTotal = 0;
    BOOL isdir, cancel = FALSE;
    int index = 0;
    while (!cancel)
    {
        if (focused)
            fd = SalamanderGeneral->GetPanelFocusedItem(PANEL_SOURCE, &isdir);
        else
            fd = SalamanderGeneral->GetPanelSelectedItem(PANEL_SOURCE, &index, &isdir);
        if (fd == NULL)
            break;

        if (isdir)
            GrandTotal += GetDirSize(sourcePath, fd->Name, &cancel, complete);
        else
            GrandTotal += fd->Size.Value;

        if (focused)
            break;
    }
    SalamanderGeneral->DestroySafeWaitWindow();
    if (cancel)
        return FALSE;

    // test free space
    if (!SalamanderGeneral->TestFreeSpace(parent, targetPath, CQuadWord().SetUI64(GrandTotal), String<wchar_t>::LangStr(IDS_RESTORE).c_str()))
        return FALSE;

    // todo: test if sourcePath == targetPath - it is error

    // open progress
    CRestoreProgressDlg dlg(parent, ooStatic);
    if (dlg.Create() == NULL)
        return String<wchar_t>::SysError(IDS_UNDELETE, IDS_ERROROPENINGPROGRESS);
    EnableWindow(parent, FALSE);
    Progress = &dlg;
    hProgressWnd = dlg.HWindow;
    SetForegroundWindow(hProgressWnd);

    // restore
    BOOL ret = TRUE;
    index = 0;
    SrcSilentMask = DstSilentMask = DirSilentMask = 0;
    while (ret)
    {
        if (focused)
            fd = SalamanderGeneral->GetPanelFocusedItem(PANEL_SOURCE, &isdir);
        else
            fd = SalamanderGeneral->GetPanelSelectedItem(PANEL_SOURCE, &index, &isdir);
        if (fd == NULL)
            break;

        if (isdir)
            ret = RestoreDir(fd->Name, sourcePath.c_str(), targetPath, complete);
        else
            ret = RestoreFile(fd->Name, sourcePath.c_str(), targetPath, complete);

        if (focused)
            break;
    }

    // close progress
    EnableWindow(parent, TRUE);
    DestroyWindow(hProgressWnd);
    if (fullSuccess) *fullSuccess = ret && complete;
    return ret;
}
