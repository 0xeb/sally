// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

BOOL CRenamerDialog::MoveFile(const wchar_t* sourceName, const wchar_t* targetName, const wchar_t* newPart,
                              BOOL overwrite, BOOL isDir, BOOL& skip)
{
    CALL_STACK_MESSAGE4("CRenamerDialog::MoveFile(, , , %d, %d, %d)", overwrite,
                        isDir, skip);
    // create the path
    std::wstring dir = targetName;
    CutRenamerPath(dir);
    const size_t newPartOffset = (std::min)(static_cast<size_t>(newPart - targetName), dir.size());
    if (!CheckAndCreateDirectory(std::move(dir), newPartOffset, skip))
        return FALSE;

    // perform the move
    if (SG->HasTheSameRootPath(sourceName, targetName))
    {
        while (1)
        {
            DWORD err = 0;
            if (SG->StrICmp(sourceName, targetName) == 0 &&
                    wcscmp(SG->SalPathFindFileName(sourceName),
                           SG->SalPathFindFileName(targetName)) == 0 ||
                SG->SalMoveFile(sourceName, targetName, &err))
                return TRUE; // success

            if ((err == ERROR_ALREADY_EXISTS || err == ERROR_FILE_EXISTS) &&
                SG->StrICmp(sourceName, targetName) != 0)
            {
                DWORD attr = SG->SalGetFileAttributes(targetName);
                if (attr != 0xFFFFFFFF && attr & FILE_ATTRIBUTE_DIRECTORY) // cannot overwrite a directory
                {
                    return FileError(HWindow, targetName,
                                     isDir ? IDS_DIRDIR : IDS_FILEDIR,
                                     FALSE, &skip, &SkipAllFileDir, IDS_ERROR);
                }

                if (!overwrite &&
                    !FileOverwrite(HWindow, targetName, NULL, sourceName, NULL, -1,
                                   IDS_CNFRM_SHOVERWRITE, IDS_OVEWWRITETITLE, &skip, &Silent))
                    return FALSE;

                SG->ClearReadOnlyAttr(targetName); // so it can be deleted ...
                while (1)
                {
                    if (gFileSystem->DeleteFile(targetName).success)
                        break;

                    if (!FileError(HWindow, targetName, IDS_OVERWRITEERROR,
                                   TRUE, &skip, &SkipAllOverwrite, IDS_ERROR))
                        return FALSE;
                }
            }
            else
            {
                if (!FileError(HWindow, sourceName, IDS_MOVEERROR,
                               TRUE, &skip, &SkipAllMove, IDS_ERROR))
                    return FALSE;
            }
        }
    }
    else
    {
        if (isDir)
        {
            TRACE_E("Error in the script.");
            return skip = FALSE;
        }
        if (!CopyFile(sourceName, targetName, overwrite, skip))
            return FALSE;
        // we still need to clean up the file from the sources
        SG->ClearReadOnlyAttr(sourceName); // so it can be deleted ...
        while (1)
        {
            if (gFileSystem->DeleteFile(sourceName).success)
                break;

            if (!FileError(HWindow, sourceName, IDS_DELETEERROR,
                           TRUE, &skip, &SkipAllDeleteErr, IDS_ERROR))
                return skip;
        }
        return TRUE;
    }
}

BOOL CRenamerDialog::CheckAndCreateDirectory(std::wstring directory, size_t newPartOffset, BOOL& skip)
{
    CALL_STACK_MESSAGE2("CRenamerDialog::CheckAndCreateDirectory(, , %d)", skip);
    WIN32_FIND_DATAW fd;
    HANDLE f;
    wchar_t* const directoryBegin = directory.data();
    wchar_t* directoryEnd = directoryBegin + directory.size();

    // Skip the immutable drive/UNC root without ever indexing or forming a pointer past a
    // short, empty, or relative path.
    const size_t startOffset = (std::max)(RenamerPathRootLength(directory),
                                          (std::min)(newPartOffset, directory.size()));
    wchar_t *start = directoryBegin + startOffset, *end;

    // existing part
    while (start < directoryEnd)
    {
        end = const_cast<wchar_t*>(GetNextPathComponent(start));
        *end = 0;
        f = gFileSystem->FindFirstFile(directoryBegin, &fd);
        if (f == INVALID_HANDLE_VALUE)
            goto CREATE_PATH;
        else
        {
            gFileSystem->CloseFind(f);
            // adjust the case of the name
            if (wcscmp(start, fd.cFileName))
            {
                std::wstring old(directoryBegin, start);
                old.append(fd.cFileName);
                while (1)
                {
                    if (SG->SalMoveFile(old.c_str(), directoryBegin, NULL))
                    {
                        if (!Undoing)
                            UndoStack.Add(new CUndoStackEntry(directoryBegin, old.data(), NULL, FALSE, FALSE));
                        break;
                    }

                    if (!FileError(HWindow, old.c_str(), IDS_DIRCASEERROR,
                                   TRUE, &skip, &SkipAllDirChangeCase, IDS_ERROR))
                    {
                        if (!skip)
                            return FALSE;
                        break;
                    }
                }
            }
        }
        *end = L'\\';
        start = end + 1;
    }
    // non-existing part
    while (start < directoryEnd)
    {
        end = const_cast<wchar_t*>(GetNextPathComponent(start));
        *end = 0;
    CREATE_PATH:

        while (1)
        {
            if (gFileSystem->CreateDirectory(directoryBegin).success)
            {
                if (!Undoing)
                    UndoStack.Add(new CUndoStackEntry(directoryBegin, NULL, NULL, FALSE, FALSE));
                break;
            }

            if (!FileError(HWindow, directoryBegin, IDS_CREATEDIR,
                           TRUE, &skip, &SkipAllCreateDir, IDS_ERROR))
                return FALSE;
        }
        *end = L'\\';
        start = end + 1;
    }
    return TRUE;
}

BOOL CRenamerDialog::CopyFile(const wchar_t* sourceName, const wchar_t* targetName, BOOL overwrite,
                              BOOL& skip)
{
    CALL_STACK_MESSAGE3("CRenamerDialog::CopyFile(, , %d, %d)", overwrite, skip);
    char buffer[OPERATION_BUFFER];

    CQuadWord operationDone;

COPY_AGAIN:

    operationDone.Set(0, 0);
    HANDLE in;

    while (1)
    {
        in = gFileSystem->CreateFile(sourceName, GENERIC_READ,
                        FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                        OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
        if (in != INVALID_HANDLE_VALUE)
        {
            HANDLE out;
            while (1)
            {
                out = gFileSystem->CreateFile(targetName, GENERIC_WRITE, 0, NULL,
                                 CREATE_NEW, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
                if (out != INVALID_HANDLE_VALUE)
                {
                COPY:

                    DWORD readed;
                    while (1)
                    {
                        if (gFileSystem->ReadFromHandle(in, buffer, OPERATION_BUFFER, &readed).success)
                        {
                            DWORD writen;
                            if (readed == 0)
                                break; // EOF

                            while (1)
                            {
                                if (gFileSystem->WriteToHandle(out, buffer, readed, &writen).success &&
                                    readed == writen)
                                    break;

                                while (1)
                                {
                                    if (!FileError(HWindow, targetName, IDS_WRITEERROR,
                                                   TRUE, &skip, &SkipAllBadWrite, IDS_ERROR))
                                    {
                                        if (in != NULL)
                                            gFileSystem->CloseFileHandle(in);
                                        if (out != NULL)
                                            gFileSystem->CloseFileHandle(out);
                                        gFileSystem->DeleteFile(targetName);
                                        return FALSE;
                                    }

                                    // retry
                                    if (out != NULL)
                                        gFileSystem->CloseFileHandle(out); // close the invalid handle
                                    out = gFileSystem->CreateFile(targetName, GENERIC_WRITE, 0, NULL,
                                                     OPEN_ALWAYS, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
                                    if (out != INVALID_HANDLE_VALUE) // opened, now set the offset
                                    {
                                        CQuadWord size;
                                        DWORD err;
                                        if (!SG->SalGetFileSize(out, size, err) ||
                                            size < operationDone)
                                        { // cannot get the size or the file is too small, start over
                                            gFileSystem->CloseFileHandle(in);
                                            gFileSystem->CloseFileHandle(out);
                                            gFileSystem->DeleteFile(targetName);
                                            goto COPY_AGAIN;
                                        }
                                        else // success (the file is large enough), set the offset
                                        {
                                            uint64_t pos = 0;
                                            if (!gFileSystem->SeekHandle(out, (int64_t)operationDone.Value, FILE_BEGIN, &pos).success ||
                                                pos != operationDone.Value)
                                            { // cannot set the offset, start over
                                                gFileSystem->CloseFileHandle(in);
                                                gFileSystem->CloseFileHandle(out);
                                                gFileSystem->DeleteFile(targetName);
                                                goto COPY_AGAIN;
                                            }
                                            break;
                                        }
                                    }
                                    else // cannot open it, the problem persists ...
                                    {
                                        out = NULL;
                                    }
                                }
                            }

                            operationDone.Value += readed;
                        }
                        else
                        {
                            while (1)
                            {
                                if (!FileError(HWindow, targetName, IDS_READERROR,
                                               TRUE, &skip, &SkipAllBadRead, IDS_ERROR))
                                {
                                    if (in != NULL)
                                        gFileSystem->CloseFileHandle(in);
                                    if (out != NULL)
                                        gFileSystem->CloseFileHandle(out);
                                    gFileSystem->DeleteFile(targetName);
                                    return FALSE;
                                }

                                if (in != NULL)
                                    gFileSystem->CloseFileHandle(in); // close the invalid handle
                                in = gFileSystem->CreateFile(sourceName, GENERIC_READ,
                                                FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                                                OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
                                if (in != INVALID_HANDLE_VALUE) // opened, now set the offset
                                {
                                    CQuadWord size;
                                    DWORD err;
                                    if (!SG->SalGetFileSize(out, size, err) ||
                                        size < operationDone)
                                    { // cannot get the size or the file is too small, start over
                                        gFileSystem->CloseFileHandle(in);
                                        gFileSystem->CloseFileHandle(out);
                                        gFileSystem->DeleteFile(targetName);
                                        goto COPY_AGAIN;
                                    }
                                    else // success (the file is large enough), set the offset
                                    {
                                        uint64_t pos = 0;
                                        if (!gFileSystem->SeekHandle(in, (int64_t)operationDone.Value, FILE_BEGIN, &pos).success ||
                                            pos != operationDone.Value)
                                        { // cannot set the offset, start over
                                            gFileSystem->CloseFileHandle(in);
                                            gFileSystem->CloseFileHandle(out);
                                        gFileSystem->DeleteFile(targetName);
                                            goto COPY_AGAIN;
                                        }
                                        break;
                                    }
                                }
                                else // cannot open it, the problem persists ...
                                {
                                    in = NULL;
                                }
                            }
                        }
                    }

                    FILETIME creation, lastAccess, lastWrite;
                    gFileSystem->GetHandleFileTime(in, &creation, &lastAccess, &lastWrite);
                    gFileSystem->SetHandleFileTime(out, &creation, &lastAccess, &lastWrite);

                    gFileSystem->CloseFileHandle(in);
                    gFileSystem->CloseFileHandle(out);

                    DWORD attr;
                    attr = SG->SalGetFileAttributes(sourceName);
                    if (attr != -1)
                        gFileSystem->SetFileAttributes(targetName, attr | FILE_ATTRIBUTE_ARCHIVE);
                    return TRUE;
                }
                else
                {
                    DWORD err = GetLastError();
                    DWORD attr = SG->SalGetFileAttributes(targetName);
                    if (err == ERROR_FILE_EXISTS || err == ERROR_ALREADY_EXISTS)
                    {
                        // overwrite the file?
                        if (!overwrite &&
                            !FileOverwrite(HWindow, targetName, NULL, sourceName, NULL, attr,
                                           IDS_CNFRM_SHOVERWRITE, IDS_OVEWWRITETITLE, &skip, &Silent))
                        {
                            gFileSystem->CloseFileHandle(in);
                            return FALSE;
                        }

                        // so it can be overwritten
                        BOOL readonly = FALSE;
                        if (attr != 0xFFFFFFFF && (attr & FILE_ATTRIBUTE_READONLY))
                        {
                            readonly = TRUE;
                            gFileSystem->SetFileAttributes(targetName, attr & (~FILE_ATTRIBUTE_READONLY));
                        }

                        out = gFileSystem->CreateFile(targetName, GENERIC_WRITE, 0, NULL,
                                         OPEN_ALWAYS, FILE_FLAG_SEQUENTIAL_SCAN, NULL);

                        if (out != INVALID_HANDLE_VALUE)
                        {
                            // write from the start of the file (this seek was forced by Windows XP)
                            gFileSystem->SeekHandle(out, 0, FILE_BEGIN, NULL);

                            gFileSystem->SetHandleEnd(out); // reset the file length to zero
                            goto COPY;
                        }
                        else
                        {
                            err = GetLastError();
                            if (readonly)
                                gFileSystem->SetFileAttributes(targetName, attr);
                            goto NORMAL_ERROR;
                        }
                    }
                    else // plain error
                    {
                    NORMAL_ERROR:

                        if (!FileError(HWindow, targetName, IDS_OPENFILEERROR,
                                       TRUE, &skip, &SkipAllOpenOut, IDS_ERROR))
                        {
                            gFileSystem->CloseFileHandle(in);
                            return FALSE;
                        }
                    }
                }
            }
        }
        else
        {
            if (!FileError(HWindow, sourceName, IDS_OPENFILEERROR,
                           TRUE, &skip, &SkipAllOpenIn, IDS_ERROR))
                return FALSE;
        }
    }
}
