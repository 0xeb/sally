// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include <string>
#include <winioctl.h>

#include "dlldefs.h"
#include "archive_name.h"
#include "fileio.h"
#include "tar.h"
#include "deb/deb.h"

#include "tar.rh"
#include "tar.rh2"
#include "lang/lang.rh"

//
// ****************************************************************************
//
// Helper functions
//
// ****************************************************************************
//

int TxtToShort(const unsigned char* txt, unsigned long& result)
{
    CALL_STACK_MESSAGE2("TxtToShort(%s, )", txt);
    result = 0;
    unsigned long i;
    for (i = 0; i < 4; i++)
    {
        if ((*txt >= '0' && *txt <= '9') || (tolower(*txt) >= 'a' && tolower(*txt) <= 'f'))
        {
            result *= 16;
            if (*txt >= '0' && *txt <= '9')
                result += *txt - '0';
            else
                result += tolower(*txt) - 'a' + 10;
            txt++;
        }
        else
        {
            SalamanderGeneral->ShowMessageBox(LangStr(IDS_CPIOERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
            return TAR_ERROR;
        }
    }
    return TAR_OK;
}

int TxtToLong(const unsigned char* txt, unsigned long& result)
{
    CALL_STACK_MESSAGE2("TxtToLong(%s, )", txt);
    result = 0;
    unsigned long i;
    for (i = 0; i < 8; i++)
    {
        if ((*txt >= '0' && *txt <= '9') || (tolower(*txt) >= 'a' && tolower(*txt) <= 'f'))
        {
            result *= 16;
            if (*txt >= '0' && *txt <= '9')
                result += *txt - '0';
            else
                result += tolower(*txt) - 'a' + 10;
            txt++;
        }
        else
        {
            SalamanderGeneral->ShowMessageBox(LangStr(IDS_CPIOERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
            return TAR_ERROR;
        }
    }
    return TAR_OK;
}

int TxtToQuad(const unsigned char* txt, CQuadWord& result)
{
    CALL_STACK_MESSAGE2("TxtToQuad(%s, )", txt);
    result = CQuadWord(0, 0);
    unsigned long i;
    for (i = 0; i < 8; i++)
    {
        if ((*txt >= '0' && *txt <= '9') || (tolower(*txt) >= 'a' && tolower(*txt) <= 'f'))
        {
            result <<= 4;
            if (*txt >= '0' && *txt <= '9')
                result += CQuadWord(*txt - '0', 0);
            else
                result += CQuadWord(tolower(*txt) - 'a' + 10, 0);
            txt++;
        }
        else
        {
            SalamanderGeneral->ShowMessageBox(LangStr(IDS_CPIOERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
            return TAR_ERROR;
        }
    }
    return TAR_OK;
}

// conversion from the octal numeral system
BOOL FromOctalQ(const unsigned char* ptr, const int length, CQuadWord& result)
{
    CALL_STACK_MESSAGE_NONE
    //  CALL_STACK_MESSAGE2("FromOctalQ(, %d,)", length);
    int i = 0;
    while (i < length && isspace(*ptr))
    {
        i++;
        ptr++;
    }
    result.Set(0, 0);
    while (i < length && *ptr >= '0' && *ptr <= '7')
    {
        result.Value = (result.Value << 3) | (*ptr++ - '0');
        i++;
    }
    if (i < length && *ptr && !isspace(*ptr))
        return FALSE;
    return TRUE;
}

//
// ****************************************************************************
//
// SCommonHeader
//
// ****************************************************************************
//
SCommonHeader::SCommonHeader()
{
    Name = NULL;
    FileInfo.Name = NULL;
    Initialize();
}

SCommonHeader::~SCommonHeader()
{
    Initialize();
}

void SCommonHeader::Initialize()
{
    FullName.clear();
    Path.clear();
    if (Name != NULL)
        free(Name);
    Name = NULL;
    if (FileInfo.Name != NULL)
        SalamanderGeneral->Free(FileInfo.Name);
    memset(&FileInfo, 0, sizeof(FileInfo));
    IsDir = FALSE;
    Finished = FALSE;
    Ignored = FALSE;
    Checksum.Set(0, 0);
    Mode.Set(0, 0);
    MTime.Set(0, 0);
    Format = e_Unknown;
    Sparse.Reset();
}

//
// ****************************************************************************
//
// Public functions
//
// ****************************************************************************
//

CArchive::CArchive(const wchar_t* fileName, CSalamanderForOperationsAbstract* salamander, DWORD offset, CQuadWord inputSize)
{
    CALL_STACK_MESSAGE2("CArchive::CArchive(%ls, )", fileName);

    // initialization
    Offset.Set(0, 0);
    Silent = 0;
    Ok = TRUE;
    Stream = NULL;
    SalamanderIf = salamander;
    if (fileName == NULL || salamander == NULL)
    {
        Ok = FALSE;
        return;
    }
    // open the input file and determine whether it is compressed
    Stream = CDecompressFile::CreateInstance(fileName, offset, inputSize);
    // verify the stream
    if (Stream == NULL || !Stream->IsOk())
    {
        Ok = FALSE;
        return;
    }
}

CArchive::~CArchive()
{
    CALL_STACK_MESSAGE1("CArchive::~CArchive()");
    // we can now close the archive
    if (Stream != NULL)
        delete Stream;
}

BOOL CArchive::ListArchive(const wchar_t* prefix, CSalamanderDirectoryAbstract* dir)
{
    CALL_STACK_MESSAGE1("CArchive::ListArchive( )");

    if (!IsOk())
        return FALSE;

    // first try to detect the archive and read the first header
    Silent = 0;
    Offset.Set(0, 0);
    SCommonHeader header;
    int ret = ReadArchiveHeader(header, TRUE);

    // if this is not a supported format, unpack only the outer compression when present
    if (ret == TAR_NOTAR)
        if (Stream->IsCompressed())
            return ListStream(dir);
        else
        {
            SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_UNKNOWN).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
            return FALSE;
        }

    if (ret != TAR_OK)
        return FALSE;

    if (header.Finished)
    {
        SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_NOTFOUND).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
        return FALSE;
    }

    // we have an archive, so proceed - decode all files from the archive
    for (;;)
    {
        // ignore entries we cannot interpret
        if (!header.Ignored)
        {
            std::wstring path;
            if (prefix != NULL)
            {
                path = prefix;
                path += header.Path;
            }
            // add either a new file or a directory
            const wchar_t* itemPath = prefix != NULL ? path.c_str() :
                                      (header.Path.empty() ? NULL : header.Path.c_str());
            if (!header.IsDir)
            {
                // TODO: also add user data with the file position inside the archive to separate identically named files
                // this is a file, add the file
                if (!dir->AddFile(itemPath, header.FileInfo, NULL))
                {
                    SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_FDATA).c_str(), LangStr(IDS_TARERR_TITLE).c_str(),
                                                      MSGBOX_ERROR);
                    return FALSE;
                }
            }
            else
            {
                // TODO: also add user data with the file position inside the archive to separate identically named files
                // this is a directory, add the directory
                if (!dir->AddDir(itemPath, header.FileInfo, NULL))
                {
                    SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_FDATA).c_str(), LangStr(IDS_TARERR_TITLE).c_str(),
                                                      MSGBOX_ERROR);
                    return FALSE;
                }
            }
            // set to null so we do not accidentally free the passed memory
            header.FileInfo.Name = NULL;
        }

        // read the data so that we advance to the next file
        ret = WriteOutData(header, NULL, NULL, TRUE, FALSE);

        if (ret != TAR_OK)
        {
            // Patera 2004.03.02: Return TRUE if TAR file ended exactly at the end
            // of last stream
            return (ret == TAR_EOF) ? TRUE : FALSE;
        }

        // prepare a new header for the next iteration
        if (ReadArchiveHeader(header, FALSE) != TAR_OK)
            return FALSE;

        // reached the end of the archive; finish appropriately
        if (header.Finished)
            return TRUE;
    }
}

BOOL CArchive::UnpackOneFile(const wchar_t* nameInArchive, const CFileData* fileData,
                             const wchar_t* targetPath, const wchar_t* newFileName)
{
    CALL_STACK_MESSAGE4("CArchive::UnpackOneFile(%ls, , %ls, %ls)", nameInArchive, targetPath, newFileName);

    if (!IsOk())
        return FALSE;

    // first try to detect the archive and read the first header
    Silent = 0;
    Offset.Set(0, 0);
    SCommonHeader header;
    int ret = ReadArchiveHeader(header, TRUE);
    // if this is not a supported format, unpack only the outer compression when present
    if (ret == TAR_NOTAR && Stream->IsCompressed())
        return UnpackStream(targetPath, FALSE, nameInArchive, NULL, newFileName);
    if (ret != TAR_OK)
        return FALSE;
    if (header.Finished)
    {
        SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_NOTFOUND).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
        return FALSE;
    }
    BOOL found = FALSE;
    // we have an archive, so proceed - decode all files from the archive
    for (;;)
    {
        found = header.FullName == nameInArchive;
        // if we cannot interpret what we found, skip it; otherwise extract the file
        // What we don't support (everything except files & dirs) has zero size and Ignored set.
        // This new condition unlike the old one also extracts empty files.
        ret = WriteOutData(header, targetPath, newFileName ? newFileName : header.FileInfo.Name,
                           (header.Ignored || !found), FALSE);
        if (ret != TAR_OK)
        {
            if (ret == TAR_EOF)
            {
                if (found)
                    return TRUE;

                SalamanderGeneral->ShowMessageBox(LoadErr(Stream->GetErrorCode(), Stream->GetLastErr()), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
            }
            return FALSE;
        }
        // if we found it, we can finish
        if (found)
            return TRUE;
        // prepare a new header for the next iteration
        if (ReadArchiveHeader(header, FALSE) != TAR_OK)
            return FALSE;
        // reached the end of the archive; finish appropriately
        if (header.Finished)
            return FALSE;
    }
}

// extraction of selected files
BOOL CArchive::UnpackArchive(const wchar_t* targetPath, const wchar_t* archiveRoot,
                             SalEnumSelection next, void* param)
{
    CALL_STACK_MESSAGE3("CArchive::UnpackArchive(%ls, %ls, , )", targetPath, archiveRoot);

    if (!IsOk())
        return FALSE;

    // Initialize the UTF-16 names selected in the panel.
    const wchar_t* curNameW;
    BOOL isDir;
    CQuadWord size;
    CQuadWord totalSize(0, 0);
    CNames names;
    while ((curNameW = next(NULL, 0, &isDir, &size, NULL, param, NULL)) != NULL)
    {
        std::wstring curName = curNameW;
        if (archiveRoot != NULL && *archiveRoot != L'\0')
        {
            std::wstring tmpName = archiveRoot;
            if (tmpName.back() != L'\\')
                tmpName += L'\\';
            tmpName += curName;
            names.AddName(tmpName.c_str(), isDir, NULL, NULL);
        }
        else
            names.AddName(curName.c_str(), isDir, NULL, NULL);
        totalSize = totalSize + size;
    }
    // check free space; assume TestFreeSpace displays an appropriate message
    if (!SalamanderGeneral->TestFreeSpace(SalamanderGeneral->GetMsgBoxParent(),
                                          targetPath, totalSize, LangStr(IDS_PLUGINNAME).c_str()))
        return FALSE;

    // perform the actual extraction by the collected names
    return DoUnpackArchive(targetPath, archiveRoot, names);
}

BOOL CArchive::UnpackWholeArchive(const wchar_t* mask, const wchar_t* targetPath)
{
    CALL_STACK_MESSAGE3("CArchive::UnpackWholeArchive(%ls, %ls)", mask, targetPath);

    if (!IsOk())
        return FALSE;

    // initialize the list of names to extract according to the provided mask list
    CNames names;
    std::wstring tmp = mask;
    wchar_t* ptr = &tmp[0] + tmp.size() - 1;
    for (;;)
    {
        while (ptr > &tmp[0] && *ptr != L';')
            ptr--;
        if (*ptr == L';')
        {
            if (wcslen(ptr + 1) > 0)
                names.AddName(ptr + 1, FALSE, NULL, NULL);
            *ptr = L'\0';
            ptr--;
        }
        else if (wcslen(ptr) > 0)
            names.AddName(ptr, FALSE, NULL, NULL);
        if (ptr <= &tmp[0])
            break;
    }

    // and now perform the actual extraction
    return DoUnpackArchive(targetPath, NULL, names);
}

//
// ****************************************************************************
//
// Internal functions
//
// ****************************************************************************
//

BOOL CArchive::DoUnpackArchive(const wchar_t* targetPath, const wchar_t* archiveRoot, CNames& names)
{
    CALL_STACK_MESSAGE3("CArchive::DoUnpackArchive(%ls, %ls, )", targetPath, archiveRoot);

    if (!IsOk())
        return FALSE;

    CQuadWord filePos, sizeDelta;
    filePos = Stream->GetStreamPos();
    // first try to detect the archive and read the first header
    Silent = 0;
    Offset.Set(0, 0);
    SCommonHeader header;
    int ret = ReadArchiveHeader(header, TRUE);
    // if this is not a supported format, unpack only the outer compression when present
    if (ret == TAR_NOTAR && Stream->IsCompressed())
        return UnpackStream(targetPath, TRUE, NULL, &names, NULL);
    if (ret != TAR_OK)
        return FALSE;
    if (header.Finished)
    {
        SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_NOTFOUND).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
        return FALSE;
    }
    // open the progress dialog
    SalamanderIf->OpenProgressDialog(LangStr(IDS_UNPACKPROGRESS_TITLE).c_str(), FALSE, NULL, FALSE);
    SalamanderIf->ProgressSetTotalSize(Stream->GetStreamSize(), CQuadWord(-1, -1));
    // update the progress after reading the header
    sizeDelta = filePos;
    filePos = Stream->GetStreamPos();
    sizeDelta = filePos - sizeDelta;
    if (!SalamanderIf->ProgressAddSize((int)sizeDelta.Value, TRUE))
    {
        // handle cancel
        SalamanderIf->CloseProgressDialog();
        return FALSE;
    }
    // we have an archive, so proceed - decode all files from the archive
    for (;;)
    {
        // determine whether this is "our" file
        BOOL found = names.IsNamePresent(header.FullName.c_str());
        // what should be the name of the created file? (relative path)
        const wchar_t* ptr = header.FullName.c_str();
        if (found && !header.Ignored && archiveRoot != NULL)
            ptr += wcslen(archiveRoot);

        // if we cannot interpret what we found, skip it; otherwise extract the file
        // What we don't support (everything except files & dirs) has zero size and Ignored set.
        // This new condition unlike the old one also extracts empty files.
        ret = WriteOutData(header, targetPath, ptr, (header.Ignored || !found), TRUE);
        if (ret != TAR_OK)
        {
            SalamanderIf->CloseProgressDialog();
            return (ret == TAR_EOF) ? TRUE : FALSE;
        }

        // progress was advanced during extraction, just acknowledge it here
        filePos = Stream->GetStreamPos();
        // prepare a new header for the next iteration
        if (ReadArchiveHeader(header, FALSE) != TAR_OK)
        {
            SalamanderIf->CloseProgressDialog();
            return FALSE;
        }
        // advance the progress by the size of the read header
        sizeDelta = filePos;
        filePos = Stream->GetStreamPos();
        sizeDelta = filePos - sizeDelta;
        if (!SalamanderIf->ProgressAddSize((int)sizeDelta.Value, TRUE))
        {
            // handle cancel
            SalamanderIf->CloseProgressDialog();
            return FALSE;
        }
        // reached the end of the archive, stop
        if (header.Finished)
        {
            SalamanderIf->CloseProgressDialog();
            return TRUE;
        }
    }
}

static std::wstring FormatLocalDateOrTime(const SYSTEMTIME& time, bool date)
{
    const int required = date ? SalGetDateFormat(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &time, NULL, NULL, 0)
                              : SalGetTimeFormat(LOCALE_USER_DEFAULT, 0, &time, NULL, NULL, 0);
    if (required > 1)
    {
        std::wstring result(static_cast<size_t>(required), L'\0');
        const int written = date ? SalGetDateFormat(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &time, NULL, result.data(), required)
                                 : SalGetTimeFormat(LOCALE_USER_DEFAULT, 0, &time, NULL, result.data(), required);
        if (written == required)
        {
            result.resize(static_cast<size_t>(written - 1));
            return result;
        }
    }
    if (date)
        return std::to_wstring(time.wDay) + L"." + std::to_wstring(time.wMonth) + L"." + std::to_wstring(time.wYear);
    return std::to_wstring(time.wHour) + L":" + (time.wMinute < 10 ? L"0" : L"") + std::to_wstring(time.wMinute) +
           L":" + (time.wSecond < 10 ? L"0" : L"") + std::to_wstring(time.wSecond);
}

void CArchive::MakeFileInfo(const SCommonHeader& header, std::wstring& arcfiledata, std::wstring& arcfilename)
{
    CALL_STACK_MESSAGE1("CArchive::MakeFileInfo( , , )");

    if (header.IsDir)
    {
        // this does not matter for directories
        arcfiledata.clear();
        arcfilename.clear();
    }
    else
    {
        // filedata
        FILETIME ft;
        SalFileTimeToLocalFileTime(&header.FileInfo.LastWrite, &ft);
        SYSTEMTIME st;
        SalFileTimeToSystemTime(&ft, &st);
        const std::wstring date = FormatLocalDateOrTime(st, true);
        const std::wstring time = FormatLocalDateOrTime(st, false);
        const std::wstring number = SPLNumberToStrOwned(SalamanderGeneral, header.FileInfo.Size);
        arcfiledata = number + L", " + date + L", " + time;
        // filename
        arcfilename = Stream->GetArchiveName();
        SPLSalPathAppendOwned(arcfilename, header.FullName.c_str());
    }
}

int CArchive::WriteOutData(const SCommonHeader& header, const wchar_t* targetPath,
                           const wchar_t* targetName, BOOL simulate, BOOL doProgress)
{
    SLOW_CALL_STACK_MESSAGE5("CArchive::WriteOutData( , %ls, %ls, %d, %d)",
                             targetPath, targetName, simulate, doProgress);

    BOOL toSkip = TRUE;
    std::wstring extractedName;
    HANDLE file;
    if (!simulate || doProgress)
    {
        // construct the name of the extracted item
        extractedName = targetPath;
        if (extractedName.back() != L'\\')
            extractedName += L'\\';
        extractedName += (targetName[0] == L'\\' ? 1 : 0) + targetName;
        // create the new file
        std::wstring arcfiledata;
        std::wstring arcfilename;
        MakeFileInfo(header, arcfiledata, arcfilename);
        if (!simulate)
        {
            file = SalamanderSafeFile->SafeFileCreate(extractedName.c_str(), GENERIC_WRITE, 0, FILE_ATTRIBUTE_NORMAL,
                                                      header.IsDir, SalamanderGeneral->GetMainWindowHWND(),
                                                      arcfilename.c_str(), arcfiledata.c_str(), &Silent, TRUE, &toSkip, NULL, 0, NULL, NULL);
            // abort on any problem
            if (file == INVALID_HANDLE_VALUE)
            {
                if (toSkip)
                    simulate = TRUE;
                else
                {
                    return TAR_ERROR;
                }
            }
        }
        // update the file name in the progress dialog
        if (doProgress)
        {
            std::wstring progresstxt = !toSkip ? LangStr(IDS_UNPACKPROGRESS_TEXT).c_str() : LangStr(IDS_SKIPPROGRESS_TEXT).c_str();
            progresstxt += header.FullName;
            SalamanderIf->ProgressDialogAddText(progresstxt.c_str(), TRUE);
        }
    }
    unsigned long checksum = 0;
    CQuadWord size(0, 0);
    CQuadWord filePos, sizeDelta;
    filePos = Stream->GetStreamPos();
    const CQuadWord storedSize = header.Sparse.Active
                                     ? CQuadWord().SetUI64(header.Sparse.StoredSize)
                                     : header.FileInfo.Size;
    size_t extentIndex = 0;
    std::uint64_t extentRead = 0;
    if (header.Sparse.Active && !simulate)
    {
#ifdef _WIN32
        // Best effort: unsupported filesystems still receive correct zero-filled holes.
        DWORD returned;
        DeviceIoControl(file, FSCTL_SET_SPARSE, NULL, 0, NULL, 0, &returned, NULL);
#endif
    }
    const auto sparseWriteError = [&](DWORD error)
    {
        std::wstring message = LangStr(IDS_TARERR_FWRITE) + SPLGetErrorTextOwned(SalamanderGeneral, error);
        SalamanderGeneral->ShowMessageBox(message.c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
        CloseHandle(file);
        DeleteFileW(extractedName.c_str());
        return TAR_ERROR;
    };
    while (size < storedSize)
    {
        unsigned short toRead = (unsigned short)(storedSize - size > CQuadWord(BUFSIZE, 0) ? BUFSIZE : (storedSize - size).Value);
        if (header.Sparse.Active)
        {
            const auto& extent = header.Sparse.Extents[extentIndex];
            const auto remaining = extent.Length - extentRead;
            if (remaining < toRead)
                toRead = static_cast<unsigned short>(remaining);
        }
        const unsigned char* buffer = Stream->GetBlock(toRead);

        if (buffer == NULL)
        {
            if (!Stream->IsOk())
                SalamanderGeneral->ShowMessageBox(LoadErr(Stream->GetErrorCode(), Stream->GetLastErr()), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
            else
                SalamanderGeneral->ShowMessageBox(LangStr(IDS_ERR_EOF).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
            if (!simulate)
            {
                gFileSystem->CloseFileHandle(file);
                gFileSystem->DeleteFile(extractedName.c_str());
            }
            return TAR_ERROR;
        }
        if (!simulate)
        {
            if (header.Sparse.Active && extentRead == 0)
            {
                const auto seek = gFileSystem->SeekHandle(file, static_cast<int64_t>(header.Sparse.Extents[extentIndex].Offset), FILE_BEGIN, nullptr);
                if (!seek.success)
                    return sparseWriteError(seek.errorCode);
            }
            DWORD written = 0;
            if (!gFileSystem->WriteToHandle(file, buffer, toRead, &written).success || written != toRead)
            {
                std::wstring message = LangStr(IDS_TARERR_FWRITE).c_str();
                if (written != toRead)
                    message += LangStr(IDS_TARERR_WRSIZE).c_str();
                else
                    message += SPLGetErrorTextOwned(SalamanderGeneral, GetLastError());
                SalamanderGeneral->ShowMessageBox(message.c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
                gFileSystem->CloseFileHandle(file);
                gFileSystem->DeleteFile(extractedName.c_str());
                return TAR_ERROR;
            }
        }
        // update the progress if necessary
        if (doProgress)
        {
            sizeDelta = filePos;
            filePos = Stream->GetStreamPos();
            sizeDelta = filePos - sizeDelta;
            // advance the progress and handle cancellation
            if (!SalamanderIf->ProgressAddSize((int)sizeDelta.Value, TRUE))
            {
                // handle cancellation
                if (!simulate)
                {
                    gFileSystem->CloseFileHandle(file);
                    gFileSystem->DeleteFile(extractedName.c_str());
                }
                return TAR_ERROR;
            }
        }
        // compute the checksum when needed
        if (header.Format == e_CRCASCII)
        {
            unsigned long k;
            for (k = 0; k < toRead; k++)
                checksum += buffer[k];
        }
        if (header.Sparse.Active)
        {
            extentRead += toRead;
            if (extentRead == header.Sparse.Extents[extentIndex].Length)
            {
                ++extentIndex;
                extentRead = 0;
            }
        }
        size += CQuadWord(toRead, 0);
        Offset += CQuadWord(toRead, 0);
    }
    // if possible, verify the checksums
    if (header.Format == e_CRCASCII && !header.Ignored &&
        CQuadWord(checksum, 0) != header.Checksum)
    {
        SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_CHECKSUM).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
        if (!simulate)
        {
            gFileSystem->CloseFileHandle(file);
            gFileSystem->DeleteFile(extractedName.c_str());
        }
        return TAR_ERROR;
    }
    if (header.Sparse.Active && !simulate)
    {
        const auto seek = gFileSystem->SeekHandle(file, static_cast<int64_t>(header.Sparse.LogicalSize), FILE_BEGIN, nullptr);
        if (!seek.success)
            return sparseWriteError(seek.errorCode);
        const auto resize = gFileSystem->SetHandleEnd(file);
        if (!resize.success)
            return sparseWriteError(resize.errorCode);
    }
    // set the properties of the created file
    if (!simulate)
    {
        if (!header.IsDir)
        {
            gFileSystem->SetHandleFileTime(file, &header.FileInfo.LastWrite, &header.FileInfo.LastWrite, &header.FileInfo.LastWrite);
            if (!gFileSystem->CloseFileHandle(file).success)
            {
                DWORD err = GetLastError();
                std::wstring buffer = LangStr(IDS_TARERR_FWRITE).c_str();
                buffer += SPLGetErrorTextOwned(SalamanderGeneral, err);
                SalamanderGeneral->ShowMessageBox(buffer.c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
                gFileSystem->DeleteFile(extractedName.c_str());
                return TAR_ERROR;
            }
        }
        gFileSystem->SetFileAttributes(extractedName.c_str(), header.FileInfo.Attr);
    }

    // align the input to whole blocks
    int ret = SkipBlockPadding(header);

    // update the progress if necessary
    if (doProgress)
    {
        sizeDelta = filePos;
        filePos = Stream->GetStreamPos();
        sizeDelta = filePos - sizeDelta;
        // advance the progress and handle cancel
        if (!SalamanderIf->ProgressAddSize((int)sizeDelta.Value, TRUE))
            return TAR_ERROR;
    }

    if (ret != TAR_OK)
    {
        if (ret == TAR_EOF)
        {
            // Patera 2004.03.02:
            // We're at the end of the TAR file just at the end of the last stream.
            // Such files are created by bugreporting system of Kerio Personal Firewall
        }
        else if (ret == TAR_PREMATURE_END)
        {
            // all other errors reported inside SkipBlockPadding()
            SalamanderGeneral->ShowMessageBox(LoadErr(Stream->GetErrorCode(), Stream->GetLastErr()), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
            return TAR_ERROR;
        }
    }
    return ret;
} /* CArchive::WriteOutData */

// skip the unused remainder of the block to reach the next valid one
int CArchive::SkipBlockPadding(const SCommonHeader& header)
{
    CALL_STACK_MESSAGE_NONE
    // CALL_STACK_MESSAGE1("CArchive::SkipBlockPadding( )");
    unsigned short pad;

    if (header.Format == e_CRCASCII || header.Format == e_NewASCII)
        pad = (unsigned short)((4 - (Offset.Value % 4)) % 4);
    else if (header.Format == e_Binary || header.Format == e_SwapBinary)
        pad = (unsigned short)((2 - (Offset.Value % 2)) % 2);
    else if (header.Format == e_TarPosix ||
             header.Format == e_TarOldGnu ||
             header.Format == e_TarV7)
        pad = (unsigned short)((BLOCKSIZE - (Offset.Value % BLOCKSIZE)) % BLOCKSIZE);
    else
        pad = 0;

    if (pad != 0)
    {
        unsigned short read;
        const unsigned char* buffer = Stream->GetBlock(pad, &read);

        if (buffer == NULL)
        {
            // TAR_EOF indicates there is nowhere to seek at all
            // TAR_PREMATURE_END indicates there were some bytes to skip but less than expected
            return read ? TAR_PREMATURE_END : TAR_EOF;
        }
        Offset += CQuadWord(pad, 0);
    }
    return TAR_OK;
} /* CArchive::SkipBlockPadding */

// reads a block header in the archive (with type auto-detection)
int CArchive::ReadArchiveHeader(SCommonHeader& header, BOOL probe)
{
    SLOW_CALL_STACK_MESSAGE2("CArchive::ReadArchiveHeader(, %d)", probe);

    // clear the structure right away
    header.Initialize();
    // try to read the maximum size - the tar header
    unsigned short preRead = BLOCKSIZE;
    const unsigned char* buffer = Stream->GetBlock(preRead);

    if (buffer == NULL)
    {
        // apparently we do not have enough data; settle for the size of the cpio "magic" number
        if (Stream->IsOk())
        {
            unsigned short available = 0;
            preRead = 6;

            buffer = Stream->GetBlock(preRead, &available);
            if (available < 6)
            {
                preRead = available;
                buffer = Stream->GetBlock(available);
                if (buffer)
                {
                    memset((char*)buffer + available, 0, 6 - available);
                }
            }
            if (!available)
            {
                // Patera 2005.04.28: Fix of a bug with phphomework-alpha2.tar.gz
                // Not able to read anything: try some heuristics
                if ((Stream->GetStreamSize() == Stream->GetStreamPos()) && (Stream->GetStreamSize() > CQuadWord(0, 0)))
                {
                    // TAR: parsed everything; looks like the terminating empty block is missing
                    header.Finished = TRUE;
                    return TAR_OK;
                }
                FILETIME lastWrite;
                CQuadWord fileSize;
                DWORD fileAttr;
                Stream->GetFileInfo(lastWrite, fileSize, fileAttr);
                if (fileSize == Offset)
                {
                    // TAR+GZIP: decompressed as much data as stated at the end
                    header.Finished = TRUE;
                    return TAR_OK;
                }
            }
        }
        // if we cannot read even that, it is time to give up
        if (buffer == NULL)
        {
            if (!Stream->IsOk())
                SalamanderGeneral->ShowMessageBox(LoadErr(Stream->GetErrorCode(), Stream->GetLastErr()), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
            else
                SalamanderGeneral->ShowMessageBox(LangStr(IDS_ERR_EOF).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
            return TAR_ERROR;
        }
    }

    // determine the archive type (after this step the header structure contains a valid Format and, for tar, Finished)
    GetArchiveType(buffer, preRead, header);

    // File starting with 512 zeros is automatically recognized by IsTarHeader as finished e_TarPosix.
    // Unless the TAR contains just one empty sector, it is not a TAR file.
    if (probe && (header.Format == e_TarPosix) && header.Finished)
        header.Format = e_Unknown;

    // unknown archive - abort processing
    if (header.Format == e_Unknown)
    {
        // return the data we should not consume
        Stream->Rewind(preRead);
        if (!Stream->IsOk())
        {
            SalamanderGeneral->ShowMessageBox(LoadErr(Stream->GetErrorCode(), Stream->GetLastErr()), LangStr(IDS_GZERR_TITLE).c_str(), MSGBOX_ERROR);
            return TAR_ERROR;
        }
        // and exit
        if (!probe)
            SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_UNKNOWN).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
        return TAR_NOTAR;
    }
    // if the tar archive has ended, stop processing
    if (header.Finished)
        return TAR_OK;
    // for non-tar formats we must return the rest of the header
    if (header.Format != e_TarPosix &&
        header.Format != e_TarOldGnu &&
        header.Format != e_TarV7)
        Stream->Rewind(preRead - 6);

    // and read the header
    int ret;
    switch (header.Format)
    {
    case e_NewASCII:
    case e_CRCASCII:
        ret = ReadNewASCIIHeader(header);
        break;
    case e_OldASCII:
        ret = ReadOldASCIIHeader(header);
        break;
    case e_Binary:
    case e_SwapBinary:
        ret = ReadBinaryHeader(header);
        break;
    case e_TarPosix:
    case e_TarOldGnu:
    case e_TarV7:
        ret = ReadTarHeader(buffer, header);
        break;
    default:
        SalamanderGeneral->ShowMessageBox(LangStr(IDS_CPIOERR_FORMAT).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
        ret = TAR_ERROR;
    }
    // abort when an error occurs
    if (ret != TAR_OK)
        return ret;
    // align the block
    ret = SkipBlockPadding(header);
    if (ret != TAR_OK)
    {
        if ((ret == TAR_PREMATURE_END) || (ret == TAR_EOF))
        {
            SalamanderGeneral->ShowMessageBox(LoadErr(Stream->GetErrorCode(), Stream->GetLastErr()), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
            return TAR_ERROR;
        }
        return ret;
    }

    // tar already handled end-of-archive detection; for cpio wait until the name is known
    if (header.Format != e_TarPosix && header.Format != e_TarOldGnu &&
        header.Format != e_TarV7 && header.Name != NULL &&
        !strcmp((char*)header.Name, "TRAILER!!!"))
    {
        header.Finished = TRUE;
        return TAR_OK;
    }
    // normalize the path: remove "." and ".." and convert everything to backslashes
    std::string tmpNameBuf(strlen(header.Name) + 1, '\0');
    char* tmpName = tmpNameBuf.data();
    const char* src = header.Name;
    char* dst = tmpName;
    while (*src != '\0')
    {
        switch (*src)
        {
        case '\\':
        case '/':
            // when we encounter a slash, copy it if it is not the first path character and we do not have one already
            if (dst > tmpName && *(dst - 1) != '\\')
                *dst++ = '\\';
            src++;
            break;
        case '.':
            if (*(src + 1) == '.' && (*(src + 2) == '\\' || *(src + 2) == '/' || *(src + 2) == '\0'))
            {
                char* dstOld = dst;

                // two dots - drop one directory level when possible
                if (dst > tmpName)
                    dst -= 2;
                while ((dst > tmpName) && (*dst != '\\'))
                    dst--;
                // testAIX.tar from martin.pobitzer@gmx.at created on AIX starts with path "../../empty"
                if (dst < dstOld)
                {
                    dst++;
                }
                src += 2;
                break;
            }
            else if (*(src + 1) == '\\' || *(src + 1) == '/' || *(src + 1) == '\0')
            {
                // a single dot - simply ignore it
                src++;
                break;
            }
            // otherwise it is the start of the name; fall through to copying
        default:
            // copy characters until the next slash
            while (*src != '\0' && *src != '\\' && *src != '/')
                *dst++ = *src++;
            break;
        }
    }
    // terminate the destination string
    *dst = '\0';
    // skip invalid names
    if (tmpName[0] == '\0')
    {
        header.Ignored = TRUE;
        return TAR_OK;
    }
    // skip the trailing slash but remember it was there
    if (dst > tmpName && *(dst - 1) == '\\')
    {
        header.IsDir = TRUE;
        dst--;
        *dst = '\0';
    }

    // store the new name instead of the old one
    free(header.Name);
    header.Name = _strdup(tmpName);
    if (header.Name == NULL)
    {
        SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_MEMORY).c_str(), LangStr(IDS_TARERR_TITLE).c_str(),
                                          MSGBOX_ERROR);
        return TAR_ERROR;
    }
    const bool isTar = header.Format == e_TarPosix || header.Format == e_TarOldGnu ||
                       header.Format == e_TarV7;
    // Lenient, because the alternative here is dropping the member.
    //
    // The strict decoder answers false for a name that is valid in neither UTF-8 nor this
    // machine's ACP - a tarball written on a KOI8-R or ISO-8859-2 system, say - and this arm
    // then marked it Ignored: no panel entry, no message, nothing to select and extract.
    // Pre-unicode did not decode at all and always listed the member. The lenient form keeps
    // the strict identity whenever one exists and falls back to a byte-for-byte ISO-8859-1
    // projection otherwise, so the entry is visible and extractable even when its encoding is
    // unknowable. It only fails for a null pointer, which header.Name cannot be here.
    if (!DecodeArchiveMemberNameLenient(header.Name, isTar, header.FullName))
    {
        header.Ignored = TRUE;
        return TAR_OK;
    }

    // Split the decoded name only after the byte grammar has normalized separators and removed
    // traversal components. The decoded UTF-16 identity is authoritative from this point on.
    const size_t separator = header.FullName.find_last_of(L'\\');
    const wchar_t* leaf = header.FullName.c_str();
    if (separator == std::wstring::npos)
        header.Path.clear();
    else
    {
        header.Path.assign(header.FullName, 0, separator);
        leaf += separator + 1;
    }
    header.FileInfo.Name = SalamanderGeneral->DupStr(leaf);
    if (header.FileInfo.Name == NULL)
    {
        SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_MEMORY).c_str(), LangStr(IDS_TARERR_TITLE).c_str(),
                                          MSGBOX_ERROR);
        return TAR_ERROR;
    }
    header.FileInfo.NameLen = (unsigned)wcslen(header.FileInfo.Name);
    // determine the extension
    int sortByExtDirsAsFiles;
    SalamanderGeneral->GetConfigParameter(SALCFG_SORTBYEXTDIRSASFILES, &sortByExtDirsAsFiles,
                                          sizeof(sortByExtDirsAsFiles), NULL);
    if (sortByExtDirsAsFiles || !header.IsDir)
    {
        wchar_t* s = header.FileInfo.Name + header.FileInfo.NameLen - 1;
        while (s >= header.FileInfo.Name && *s != L'.')
            s--;
        //    if (s > header.FileInfo.Name)   // ".cvspass" in Windows counts as an extension...
        if (s >= header.FileInfo.Name)
            header.FileInfo.Ext = s + 1;
        else
            header.FileInfo.Ext = header.FileInfo.Name + header.FileInfo.NameLen;
    }
    else
        header.FileInfo.Ext = header.FileInfo.Name + header.FileInfo.NameLen; // directories have no extension
    // convert file information from UNIX to Windows format
    // date and time
    header.MTime.Value += 11644473600;      // zero corresponds to 1 Jan 1601
    header.MTime.Value *= 1000 * 1000 * 10; // and convert to 100-nanosecond units
    header.FileInfo.LastWrite.dwLowDateTime = header.MTime.LoDWord;
    header.FileInfo.LastWrite.dwHighDateTime = header.MTime.HiDWord;
    // we already have the type from tar, now handle cpio
    if (header.Format != e_TarPosix && header.Format != e_TarOldGnu &&
        header.Format != e_TarV7)
        if ((header.Mode.LoDWord & CP_IFMT) == CP_IFDIR)
            header.IsDir = TRUE;
        else if ((header.Mode.LoDWord & CP_IFMT) != CP_IFREG)
            header.Ignored = TRUE;
    // attributes
    header.FileInfo.Attr = FILE_ATTRIBUTE_ARCHIVE;
    if ((header.Mode.LoDWord & 0200) == 0)
        header.FileInfo.Attr |= FILE_ATTRIBUTE_READONLY;
    if (header.IsDir)
        header.FileInfo.Attr |= FILE_ATTRIBUTE_DIRECTORY;
    // and the rest
    header.FileInfo.DosName = NULL;
    header.FileInfo.Hidden = header.FileInfo.Attr & FILE_ATTRIBUTE_HIDDEN ? 1 : 0;
    if (header.IsDir)
        header.FileInfo.IsLink = 0;
    else
        header.FileInfo.IsLink = SalamanderGeneral->IsFileLink(header.FileInfo.Ext);
    header.FileInfo.IsOffline = 0;
    // TODO: store an unambiguous file identifier in PluginData, e.g. the offset...
    header.FileInfo.PluginData = -1; // unnecessary, just for formality
    return TAR_OK;
} /* CArchive::ReadArchiveHeader */

// auto-detect the block type in the archive based on the header contents
void CArchive::GetArchiveType(const unsigned char* buffer, const unsigned short preRead, SCommonHeader& header)
{
    CALL_STACK_MESSAGE_NONE
    // CALL_STACK_MESSAGE2("CArchive::GetArchiveType(, %hu, )", preRead);

    header.Finished = FALSE;
    // compare the signature in the buffer with known patterns
    if (!strncmp((const char*)buffer, "070701", 6))
        header.Format = e_NewASCII;
    else if (!strncmp((const char*)buffer, "070702", 6))
        header.Format = e_CRCASCII;
    else if (!strncmp((const char*)buffer, "070707", 6))
        header.Format = e_OldASCII;
    else if ((*(unsigned short*)buffer == 070707) && (preRead >= 26))
        header.Format = e_Binary;
    else if (*(unsigned short*)buffer == 0707070)
        header.Format = e_SwapBinary;
    else if ((preRead >= BLOCKSIZE) &&
             IsTarHeader(buffer, header.Finished, header.Format))
        ;
    else
        header.Format = e_Unknown;
}

// read the file name from the cpio header
int CArchive::ReadCpioName(unsigned long namesize, SCommonHeader& header)
{
    CALL_STACK_MESSAGE_NONE
    // CALL_STACK_MESSAGE2("CArchive::ReadCpioName(%lu, )", namesize);
    // sanity-check the name length
    if (namesize > 10000)
    {
        SalamanderGeneral->ShowMessageBox(LangStr(IDS_CPIOERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
        return TAR_ERROR;
    }
    // allocate space for the name
    header.Name = (char*)malloc(namesize);
    if (header.Name == NULL)
    {
        SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_MEMORY).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
        return TAR_ERROR;
    }
    // read the name
    const unsigned char* buffer = Stream->GetBlock((unsigned short)namesize);
    if (buffer == NULL)
    {
        SalamanderGeneral->ShowMessageBox(LoadErr(Stream->GetErrorCode(), Stream->GetLastErr()), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
        return TAR_ERROR;
    }
    // ensure the length matches
    if (buffer[namesize - 1] != '\0')
    {
        SalamanderGeneral->ShowMessageBox(LangStr(IDS_CPIOERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
        return TAR_ERROR;
    }
    // update the offset for alignment
    Offset += CQuadWord(namesize, 0);
    // copy the name into the structure
    strcpy(header.Name, (const char*)buffer);
    // and finish
    return TAR_OK;
}

int CArchive::ReadNewASCIIHeader(SCommonHeader& header)
{
    CALL_STACK_MESSAGE1("CArchive::ReadNewASCIIHeader( )");

    // read the remainder of the header
    const unsigned char* buffer = Stream->GetBlock(13 * 8);
    if (buffer == NULL)
    {
        SalamanderGeneral->ShowMessageBox(LoadErr(Stream->GetErrorCode(), Stream->GetLastErr()), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
        return TAR_ERROR;
    }

    // update the offset for alignment
    Offset += CQuadWord(6 + 13 * 8, 0);
    // extract the name length
    unsigned long namesize;
    if (TxtToLong(buffer + 11 * 8, namesize) != TAR_OK)
        return TAR_ERROR;
    // and extract the file details we care about
    if (TxtToQuad(buffer + 1 * 8, header.Mode) != TAR_OK)
        return TAR_ERROR;
    if (TxtToQuad(buffer + 5 * 8, header.MTime) != TAR_OK)
        return TAR_ERROR;
    if (TxtToQuad(buffer + 6 * 8, header.FileInfo.Size) != TAR_OK)
        return TAR_ERROR;
    if (TxtToQuad(buffer + 12 * 8, header.Checksum) != TAR_OK)
        return TAR_ERROR;
    // read the name
    return ReadCpioName(namesize, header);
}

int CArchive::ReadOldASCIIHeader(SCommonHeader& header)
{
    CALL_STACK_MESSAGE_NONE
    // CALL_STACK_MESSAGE1("CArchive::ReadOldASCIIHeader( )");
    // read the remainder of the header
    const unsigned char* buffer = Stream->GetBlock(70);
    if (buffer == NULL)
    {
        SalamanderGeneral->ShowMessageBox(LoadErr(Stream->GetErrorCode(), Stream->GetLastErr()), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
        return TAR_ERROR;
    }

    // update the offset for alignment
    Offset += CQuadWord(6 + 70, 0);
    // extract the name length
    CQuadWord qnamesize;
    if (!FromOctalQ(buffer + 6 * 7 + 11, 6, qnamesize))
    {
        SalamanderGeneral->ShowMessageBox(LangStr(IDS_CPIOERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
        return TAR_ERROR;
    }
    unsigned long namesize;
    namesize = qnamesize.LoDWord;
    // and extract the file details we care about
    if (!FromOctalQ(buffer + 6 * 2, 6, header.Mode))
    {
        SalamanderGeneral->ShowMessageBox(LangStr(IDS_CPIOERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
        return TAR_ERROR;
    }
    if (!FromOctalQ(buffer + 6 * 7, 11, header.MTime))
    {
        SalamanderGeneral->ShowMessageBox(LangStr(IDS_CPIOERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
        return TAR_ERROR;
    }
    if (!FromOctalQ(buffer + 6 * 8 + 11, 11, header.FileInfo.Size))
    {
        SalamanderGeneral->ShowMessageBox(LangStr(IDS_CPIOERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
        return TAR_ERROR;
    }
    header.Checksum.Set(0, 0);

    // read the name
    return ReadCpioName(namesize, header);
}

int CArchive::ReadBinaryHeader(SCommonHeader& header)
{
    CALL_STACK_MESSAGE1("CArchive::ReadBinaryHeader( )");
    // read the remainder of the header
    const unsigned char* buffer = Stream->GetBlock(20);
    if (buffer == NULL)
    {
        SalamanderGeneral->ShowMessageBox(LoadErr(Stream->GetErrorCode(), Stream->GetLastErr()), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
        return TAR_ERROR;
    }

    // update the offset for alignment
    Offset += CQuadWord(6 + 20, 0);
    unsigned long namesize;
    if (header.Format == e_Binary)
    {
        // extract the name length
        namesize = *(unsigned short*)(buffer + 2 * 7);
        header.Mode.Set(*(unsigned short*)(buffer + 2 * 0), 0);
        header.MTime.Set((*(unsigned short*)(buffer + 2 * 5) << 16) + *(unsigned short*)(buffer + 2 * 6), 0);
        header.FileInfo.Size.Set((*(unsigned short*)(buffer + 2 * 8) << 16) + *(unsigned short*)(buffer + 2 * 9), 0);
    }
    else
    {
        // extract the name length
        if (!TxtToShort(buffer + 2 * 7, namesize))
        {
            SalamanderGeneral->ShowMessageBox(LangStr(IDS_CPIOERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
            return TAR_ERROR;
        }
        // and extract the file details we care about
        unsigned long mode;
        if (!TxtToShort(buffer + 2 * 0, mode))
        {
            SalamanderGeneral->ShowMessageBox(LangStr(IDS_CPIOERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
            return TAR_ERROR;
        }
        header.Mode.Set(mode, 0);
        if (!TxtToQuad(buffer + 2 * 5, header.MTime))
        {
            SalamanderGeneral->ShowMessageBox(LangStr(IDS_CPIOERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
            return TAR_ERROR;
        }
        if (!TxtToQuad(buffer + 2 * 8, header.FileInfo.Size))
        {
            SalamanderGeneral->ShowMessageBox(LangStr(IDS_CPIOERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
            return TAR_ERROR;
        }
    }
    header.Checksum.Set(0, 0);

    // read the name
    return ReadCpioName(namesize, header);
}

// detect a valid TAR header
BOOL CArchive::IsTarHeader(const unsigned char* buffer, BOOL& finished, EArchiveFormat& format)
{
    SLOW_CALL_STACK_MESSAGE1("CArchive::IsTarHeader(, )");
    const TTarBlock* header = (const TTarBlock*)buffer;
    finished = FALSE;

    // check the checksum (both signed and unsigned; the format is messy)
    long int signed_checksum = 0;
    long int unsigned_checksum = 0;
    int i;
    for (i = 0; i < sizeof(TPosixHeader); i++)
    {
        signed_checksum += (signed char)(header->RawBlock[i]);
        unsigned_checksum += (unsigned char)(header->RawBlock[i]);
    }
    // if the block is filled with zeros it marks the end of the archive
    if (unsigned_checksum == 0)
    {
        // assign at least some format so the output stays valid
        format = e_TarPosix;
        finished = TRUE;
        return TRUE;
    }
    // checksum fields must be treated as spaces
    for (i = 0; i < 8; i++)
    {
        signed_checksum -= (signed char)(header->Header.chksum[i]);
        unsigned_checksum -= (unsigned char)(header->Header.chksum[i]);
    }
    int s = sizeof(header->Header.chksum);
    signed_checksum += ' ' * s;
    unsigned_checksum += ' ' * s;

    // verify that it matches
    CQuadWord recorded_checksum;
    if (!FromOctalQ((const unsigned char*)header->Header.chksum, s, recorded_checksum))
        return FALSE;
    if (CQuadWord(signed_checksum, 0) != recorded_checksum &&
        CQuadWord(unsigned_checksum, 0) != recorded_checksum)
        return FALSE;
    // determine the archive format
    if (!strncmp(header->Header.magic, TMAGIC, TMAGLEN))
        format = e_TarPosix;
    else if (!strncmp(header->Header.magic, OLDGNU_MAGIC, OLDGNU_MAGLEN))
        format = e_TarOldGnu;
    else
        format = e_TarV7;
    return TRUE;
}

int CArchive::ReadTarHeader(const unsigned char* buffer, SCommonHeader& header)
{
    CALL_STACK_MESSAGE1("CArchive::ReadTarHeader(, )");

    // the first header block is already read and validated
    const TTarBlock* tarHeader = (const TTarBlock*)buffer;
    Offset += CQuadWord(BLOCKSIZE, 0);
    std::string paxPath;

    for (;;)
    {
        // extract the data size (TODO: in the original tar only LNKTYPE uses zero while the rest are read; check the others for correctness
        // verify the remaining cases to ensure they are correct)
        if (tarHeader->Header.typeflag == LNKTYPE ||
            tarHeader->Header.typeflag == SYMTYPE ||
            tarHeader->Header.typeflag == DIRTYPE)
            header.FileInfo.Size.Set(0, 0);
        else if (!FromOctalQ((const unsigned char*)tarHeader->Header.size, 1 + 12, header.FileInfo.Size))
        {
            SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(),
                                              MSGBOX_ERROR);
            return TAR_ERROR;
        }

        // POSIX PAX extended headers apply to the next real member. Keep their payload as bytes
        // until the path record is isolated, then let the common strict UTF-8 decoder own it.
        if (tarHeader->Header.typeflag == XHDTYPE)
        {
            if (header.FileInfo.Size > CQuadWord(1024 * 1024, 0))
            {
                SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
                return TAR_ERROR;
            }
            std::string payload(header.FileInfo.Size.LoDWord, '\0');
            DWORD remaining = header.FileInfo.Size.LoDWord;
            DWORD copied = 0;
            while (remaining > 0)
            {
                const unsigned char* block = Stream->GetBlock(BLOCKSIZE);
                if (block == NULL)
                {
                    SalamanderGeneral->ShowMessageBox(LoadErr(Stream->GetErrorCode(), Stream->GetLastErr()), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
                    return TAR_ERROR;
                }
                Offset += CQuadWord(BLOCKSIZE, 0);
                const DWORD part = remaining < BLOCKSIZE ? remaining : BLOCKSIZE;
                memcpy(payload.data() + copied, block, part);
                copied += part;
                remaining -= part;
            }
            if (!ParsePaxPath(payload.data(), payload.size(), paxPath))
            {
                SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
                return TAR_ERROR;
            }
            tarHeader = (const TTarBlock*)Stream->GetBlock(BLOCKSIZE);
            if (tarHeader == NULL || !IsTarHeader(tarHeader->RawBlock, header.Finished, header.Format))
            {
                SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
                return TAR_ERROR;
            }
            Offset += CQuadWord(BLOCKSIZE, 0);
            continue;
        }

        // handle long GNU names
        if (tarHeader->Header.typeflag == GNUTYPE_LONGNAME ||
            tarHeader->Header.typeflag == GNUTYPE_LONGLINK)
        {
            // sanity checking
            if (header.FileInfo.Size > CQuadWord(10000, 0))
            {
                SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
                return TAR_ERROR;
            }
            // ignore link entries and keep only actual file names
            if (tarHeader->Header.typeflag == GNUTYPE_LONGNAME)
            {
                if (header.Name != NULL)
                    free(header.Name);
                header.Name = (char*)malloc(header.FileInfo.Size.LoDWord + 1);
                if (header.Name == NULL)
                {
                    SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_MEMORY).c_str(), LangStr(IDS_TARERR_TITLE).c_str(),
                                                      MSGBOX_ERROR);
                    return TAR_ERROR;
                }
            }
            DWORD toread = header.FileInfo.Size.LoDWord;
            DWORD offs = 0;
            // data referenced by tarHeader is no longer valid once GetBlock is called
            char typeFlag = tarHeader->Header.typeflag;
            while (toread > 0)
            {
                const unsigned char* ptr = Stream->GetBlock(BLOCKSIZE);
                if (ptr == NULL)
                {
                    SalamanderGeneral->ShowMessageBox(LoadErr(Stream->GetErrorCode(), Stream->GetLastErr()), LangStr(IDS_GZERR_TITLE).c_str(), MSGBOX_ERROR);
                    return TAR_ERROR;
                }
                Offset += CQuadWord(BLOCKSIZE, 0);
                DWORD rest = BLOCKSIZE < toread ? BLOCKSIZE : toread;
                // ignore long-name link entries
                if (typeFlag == GNUTYPE_LONGNAME)
                    memcpy(header.Name + offs, ptr, rest);
                offs += rest;
                toread -= rest;
            }
            // terminate with a null character...
            if (typeFlag == GNUTYPE_LONGNAME)
                *(header.Name + offs) = '\0';
            // and read the next block for further processing
            tarHeader = (const TTarBlock*)Stream->GetBlock(BLOCKSIZE);
            if (tarHeader == NULL)
            {
                SalamanderGeneral->ShowMessageBox(LoadErr(Stream->GetErrorCode(), Stream->GetLastErr()), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
                return TAR_ERROR;
            }
            Offset += CQuadWord(BLOCKSIZE, 0);
            if (!IsTarHeader(tarHeader->RawBlock, header.Finished, header.Format))
            {
                SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
                return TAR_ERROR;
            }
            // and loop again
            continue;
        }
        // if no long name was read, use the name from the header
        if (header.Name == NULL)
        {
            // TODO: name matching in the original TAR ignores the prefix. That probably should not hurt us
            // but it should probably be verified :-)
            char tmpName[101], tmpPrefix[156];
            strncpy_s(tmpName, tarHeader->Header.name, _TRUNCATE);
            // the old GNU header used the prefix field differently, so we must not read it
            if (header.Format != e_TarOldGnu)
                strncpy_s(tmpPrefix, tarHeader->Header.prefix, _TRUNCATE);
            else
                tmpPrefix[0] = '\0';
            size_t len = strlen(tmpName);
            if (tmpPrefix[0] != '\0')
                len += 1 + strlen(tmpPrefix);
            header.Name = (char*)malloc(len + 1);
            if (header.Name == NULL)
            {
                SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_MEMORY).c_str(), LangStr(IDS_TARERR_TITLE).c_str(),
                                                  MSGBOX_ERROR);
                return TAR_ERROR;
            }
            if (tmpPrefix[0] != '\0')
            {
                strcpy(header.Name, tmpPrefix);
                strcat(header.Name, "/");
            }
            else
                header.Name[0] = '\0';
            strcat(header.Name, tmpName);
        }
        if (!paxPath.empty())
        {
            free(header.Name);
            header.Name = _strdup(paxPath.c_str());
            if (header.Name == NULL)
            {
                SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_MEMORY).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
                return TAR_ERROR;
            }
        }
        // assume a regular file
        header.IsDir = FALSE;
        // inspect the file type
        switch (tarHeader->Header.typeflag)
        {
        case LNKTYPE:
        case SYMTYPE:
            // TODO: tar for DOS extracts symlinks as hard links and hard links
            //       as copies. Or perhaps we could try shortcuts...
        case CHRTYPE:
        case BLKTYPE:
        case FIFOTYPE:
        case CHRSPEC:
        case XHDTYPE:
        case XGLTYPE:
            // types we cannot handle
            header.Ignored = TRUE;
            break;
        case AREGTYPE:
        case REGTYPE:
        case GNUTYPE_SPARSE:
        case CONTTYPE: // according to the tar sources this counts as a file for some reason...
            // files to extract
            header.IsDir = FALSE;
            header.Ignored = FALSE;
            break;
        case DIRTYPE:
            // directories
            header.IsDir = TRUE;
            header.Ignored = FALSE;
            break;
        case GNUTYPE_VOLHDR:
        case GNUTYPE_MULTIVOL: // TODO: continuation of a file from a previous archive...
        case GNUTYPE_NAMES:    // TODO: the original extracts this through extract_mangle. It is reportedly unused now, but we could review it...
            // information irrelevant for extraction
            header.Ignored = TRUE;
            break;
        case GNUTYPE_DUMPDIR:
            // directory dump in an incremental archive
            //   tar iterates the dump in the archive and removes files that are not present
            //   which probably is not meaningful for us, so we do nothing.
            header.Ignored = TRUE;
            break;
        default:
            // error
            SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_BADSIG).c_str(), LangStr(IDS_TARERR_TITLE).c_str(),
                                              MSGBOX_ERROR);
            header.Ignored = TRUE;
            break;
        }
        // load the file information
        if (!FromOctalQ((const unsigned char*)tarHeader->Header.mtime, sizeof(tarHeader->Header.mtime) + 1, header.MTime))
        {
            SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(),
                                              MSGBOX_ERROR);
            return TAR_ERROR;
        }
        if (!FromOctalQ((const unsigned char*)tarHeader->Header.mode, sizeof(tarHeader->Header.mode), header.Mode))
        {
            SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(),
                                              MSGBOX_ERROR);
            return TAR_ERROR;
        }
        if (tarHeader->Header.typeflag == GNUTYPE_SPARSE)
        {
            // Stream reads may reuse its buffer; own the main sparse header first.
            const TTarBlock mainHeader = *tarHeader;
            auto& sparse = header.Sparse;
            sparse.Active = true;
            sparse.StoredSize = header.FileInfo.Size.Value;
            bool valid = header.Format == e_TarOldGnu &&
                         CTarSparseMap::ReadNumber(mainHeader.OldGnuHeader.realsize, 12, sparse.LogicalSize);
            for (const auto& extent : mainHeader.OldGnuHeader.sp)
                valid = valid && sparse.Append(extent.offset, extent.numbytes);
            bool extended = mainHeader.OldGnuHeader.isextended != 0;
            while (valid && extended)
            {
                // Sparse continuation blocks are raw maps, with no TAR checksum/header.
                const TTarBlock* extension = reinterpret_cast<const TTarBlock*>(Stream->GetBlock(BLOCKSIZE));
                if (extension == NULL)
                {
                    valid = false;
                    break;
                }
                Offset += CQuadWord(BLOCKSIZE, 0);
                for (const auto& extent : extension->SparseHeader.sp)
                    valid = valid && sparse.Append(extent.offset, extent.numbytes);
                extended = extension->SparseHeader.isextended != 0;
            }
            if (!valid || !sparse.Complete())
            {
                SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_HEADER).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
                return TAR_ERROR;
            }
            header.FileInfo.Size.SetUI64(sparse.LogicalSize);
        }
        return TAR_OK;
    }
}

BOOL CArchive::GetStreamHeader(SCommonHeader& header)
{
    CALL_STACK_MESSAGE1("CArchive::GetStreamHeader( )");

    // create a "fake" stream header
    const std::wstring oldNameW = Stream->GetOldNameW();
    header.FullName = oldNameW;
    header.FileInfo.Name = SalamanderGeneral->DupStr(oldNameW.c_str());
    header.Name = (char*)malloc(strlen(Stream->GetOldName()) + 1);
    if (header.FileInfo.Name == NULL || header.Name == NULL)
    {
        SalamanderGeneral->ShowMessageBox(LangStr(IDS_ERR_MEMORY).c_str(), LangStr(IDS_GZERR_TITLE).c_str(), MSGBOX_ERROR);
        return FALSE;
    }
    strcpy(header.Name, Stream->GetOldName());
    header.FileInfo.NameLen = (unsigned)wcslen(header.FileInfo.Name);
    // determine the extension
    wchar_t* s = header.FileInfo.Name + header.FileInfo.NameLen - 1;
    while (s >= header.FileInfo.Name && *s != L'.')
        s--;
    //  if (s > header.FileInfo.Name)   // ".cvspass" is considered an extension in Windows...
    if (s >= header.FileInfo.Name)
        header.FileInfo.Ext = s + 1;
    else
        header.FileInfo.Ext = header.FileInfo.Name + header.FileInfo.NameLen;
    // copy the parameters from the current file
    Stream->GetFileInfo(header.FileInfo.LastWrite, header.FileInfo.Size,
                        header.FileInfo.Attr);
    if (!Stream->IsOk())
    {
        SalamanderGeneral->ShowMessageBox(LoadErr(Stream->GetErrorCode(), Stream->GetLastErr()), LangStr(IDS_GZERR_TITLE).c_str(), MSGBOX_ERROR);
        return FALSE;
    }
    // and the remaining attributes
    header.FileInfo.Hidden = header.FileInfo.Attr & FILE_ATTRIBUTE_HIDDEN ? 1 : 0;
    header.FileInfo.IsLink = SalamanderGeneral->IsFileLink(header.FileInfo.Ext);
    header.FileInfo.IsOffline = 0;
    header.FileInfo.PluginData = -1; // unnecessary, merely for completeness
    return TRUE;
} /* CArchive::GetStreamHeader */

BOOL CArchive::ListStream(CSalamanderDirectoryAbstract* dir)
{
    CALL_STACK_MESSAGE1("CArchive::ListStream( )");

    // prepare a structure with file information
    SCommonHeader header;
    if (!GetStreamHeader(header))
        return FALSE;
    // an unpacked raw stream is always a file, so add it as one
    if (!dir->AddFile(NULL, header.FileInfo, NULL))
    {
        SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_FDATA).c_str(), LangStr(IDS_TARERR_TITLE).c_str(),
                                          MSGBOX_ERROR);
        return FALSE;
    }
    // prevent the destructor from deallocating it
    header.FileInfo.Name = NULL;
    return TRUE;
}

BOOL CArchive::UnpackStream(const wchar_t* targetPath, BOOL doProgress,
                            const wchar_t* nameInArchive, CNames* names, const wchar_t* newName)
{
    CALL_STACK_MESSAGE3("CArchive::UnpackStream(%ls, %d)", targetPath, doProgress);

    CQuadWord filePos, sizeDelta;
    if (doProgress)
    {
        filePos = Stream->GetStreamPos();
        // open the progress dialog
        SalamanderIf->OpenProgressDialog(LangStr(IDS_UNPACKPROGRESS_TITLE).c_str(), FALSE, NULL, FALSE);
        SalamanderIf->ProgressSetTotalSize(Stream->GetStreamSize(), CQuadWord(-1, -1));
    }
    SCommonHeader header;
    if (!GetStreamHeader(header))
    {
        SalamanderIf->CloseProgressDialog();
        return FALSE;
    }
    if (!(nameInArchive != NULL && header.FullName == nameInArchive) &&
        !(names != NULL && names->IsNamePresent(header.FullName.c_str())))
    {
        SalamanderGeneral->ShowMessageBox(LangStr(IDS_TARERR_NOTFOUND).c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
        SalamanderIf->CloseProgressDialog();
        return FALSE;
    }
    BOOL toSkip = TRUE;
    std::wstring extractedName;
    HANDLE file;

    // construct the target name
    std::wstring newNameW = newName ? newName : header.FullName;
    extractedName = targetPath;
    if (extractedName.back() != L'\\')
        extractedName += L'\\';
    extractedName += newNameW.c_str() + (newNameW[0] == L'\\' ? 1 : 0);
    // create the new file
    std::wstring arcfiledata;
    std::wstring arcfilename;
    MakeFileInfo(header, arcfiledata, arcfilename);
    file = SalamanderSafeFile->SafeFileCreate(extractedName.c_str(), GENERIC_WRITE, 0, FILE_ATTRIBUTE_NORMAL,
                                              header.IsDir, SalamanderGeneral->GetMainWindowHWND(),
                                              arcfilename.c_str(), arcfiledata.c_str(), &Silent, TRUE, &toSkip, NULL, 0, NULL, NULL);
    // abort on any problem
    if (file == INVALID_HANDLE_VALUE)
    {
        SalamanderIf->CloseProgressDialog();
        // if the user wishes to skip, our work here is done
        if (toSkip)
            return TRUE;
        return FALSE;
    }
    // update the file name in the progress dialog
    if (doProgress)
    {
        std::wstring progresstxt = LangStr(IDS_UNPACKPROGRESS_TEXT).c_str();
        progresstxt += header.FullName;
        SalamanderIf->ProgressDialogAddText(progresstxt.c_str(), TRUE);
    }
    // the size field in the header may not be reliable; keep unpacking while data remains
    for (;;)
    {
        // read an entire block
        unsigned short read;
        const unsigned char* buffer = Stream->GetBlock(BUFSIZE, &read);
        // if a full block is not available, read whatever remains
        if (buffer == NULL && read > 0)
            buffer = Stream->GetBlock(read);
        if (!Stream->IsOk())
        {
            SalamanderGeneral->ShowMessageBox(LoadErr(Stream->GetErrorCode(), Stream->GetLastErr()), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
            gFileSystem->CloseFileHandle(file);
            gFileSystem->DeleteFile(extractedName.c_str());
            SalamanderIf->CloseProgressDialog();
            return FALSE;
        }
        // if the stream is fine yet returns nothing, we are at the end
        if (buffer == NULL)
            break;
        // and write it out
        DWORD written;
        if (!gFileSystem->WriteToHandle(file, buffer, read, &written).success || written != read)
        {
            DWORD err = GetLastError();
            std::wstring message = LangStr(IDS_TARERR_FWRITE).c_str();
            if (written != read)
                message += LangStr(IDS_TARERR_WRSIZE).c_str();
            else
                message += SPLGetErrorTextOwned(SalamanderGeneral, err);
            SalamanderGeneral->ShowMessageBox(message.c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
            gFileSystem->CloseFileHandle(file);
            gFileSystem->DeleteFile(extractedName.c_str());
            SalamanderIf->CloseProgressDialog();
            return FALSE;
        }
        // update the progress if necessary
        if (doProgress)
        {
            sizeDelta = filePos;
            filePos = Stream->GetStreamPos();
            sizeDelta = filePos - sizeDelta;
            // advance the progress and handle cancellation
            if (!SalamanderIf->ProgressAddSize((int)sizeDelta.Value, TRUE))
            {
                // handle cancellation
                gFileSystem->CloseFileHandle(file);
                gFileSystem->DeleteFile(extractedName.c_str());
                SalamanderIf->CloseProgressDialog();
                return FALSE;
            }
        }
    }
    // set the properties of the created file
    gFileSystem->SetHandleFileTime(file, &header.FileInfo.LastWrite, &header.FileInfo.LastWrite, &header.FileInfo.LastWrite);
    if (!gFileSystem->CloseFileHandle(file).success)
    {
        DWORD err = GetLastError();
        std::wstring buffer = LangStr(IDS_TARERR_FWRITE).c_str();
        buffer += SPLGetErrorTextOwned(SalamanderGeneral, err);
        SalamanderGeneral->ShowMessageBox(buffer.c_str(), LangStr(IDS_TARERR_TITLE).c_str(), MSGBOX_ERROR);
        gFileSystem->DeleteFile(extractedName.c_str());
        SalamanderIf->CloseProgressDialog();
        return FALSE;
    }
    gFileSystem->SetFileAttributes(extractedName.c_str(), header.FileInfo.Attr);
    SalamanderIf->CloseProgressDialog();
    return TRUE;
}

CArchiveAbstract* CreateArchive(const wchar_t* fileName, CSalamanderForOperationsAbstract* salamander)
{
    CArchiveAbstract* archive = new CDEBArchive(fileName, salamander);

    if (archive && archive->IsOk())
        return archive;
    delete archive;

    archive = new CArchive(fileName, salamander, 0, CQuadWord(0, 0));

    if (archive && archive->IsOk())
        return archive;
    delete archive;

    return NULL;
}
