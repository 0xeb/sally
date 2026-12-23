// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include <functional>

using namespace std;

#undef min
#undef max

CCompareOptions DefaultCompareOptions =
    {
        0, // int ForceText;
        0, // int ForceBinary;
        0, // int IgnoreSpaceChange;
        0, // int IgnoreAllSpace;
        0, // int IgnoreLineBreakChanges;
        0, // int IgnoreSomeSpace;
        0, // int IgnoreCaseFlag;
        {  // int EolConversion[2];
         CTextFileReader::eolCR | CTextFileReader::eolCRLF | CTextFileReader::eolNULL,
         CTextFileReader::eolCR | CTextFileReader::eolCRLF | CTextFileReader::eolNULL},
        0, // int DetailedDifferences;
        {  // int Encoding[2];
         CTextFileReader::encUnknown,
         CTextFileReader::encUnknown},
        {// int Endians[2];
         CTextFileReader::endianLittle,
         CTextFileReader::endianLittle},
        {// int PerformASCII8InputEnc[2];
         0,
         0},
        {// std::wstring ASCII8InputEncTableName[2];
         L"",
         L""},
        TRUE //  BOOL           NormalizationForm;
};

// ****************************************************************************
//
// CLineScript
//

CLineSpec::CLineSpec(int lineClass, int line, const vector<int>& changes) : Line(line << LineShift | lineClass & ClassMask)
{
    if (changes.size())
    {
        Changes = new int[changes.size() + 1];
        Changes[0] = int(changes.size());
        copy(changes.begin(), changes.end(), Changes + 1);
    }
    else
    {
        Changes = NULL;
    }
}

CLineSpec::CLineSpec(int lineClass, int line, int begin, int end)
    : Line(line << LineShift | lineClass & ClassMask)
{
    Changes = new int[3];
    Changes[0] = 2;
    Changes[1] = begin;
    Changes[2] = end;
}

void CLineScript::swap(CLineScript& v)
{
    std::swap(v.Owner, Owner);
    super::swap(v);
}

void CLineScript::clear()
{
    if (Owner)
        for_each(begin(), end(), std::mem_fn(&CLineSpec::DeleteData));
    super::clear();
}

// ****************************************************************************
//
// CEditScriptBuilder -- builds an edit script
//

void CEditScriptBuilder::operator()(char op, size_t off, size_t len)
{
    //CCounterDriver esb(EditScriptBuilder);

    if (len == 0)
        return;

    switch (op)
    {
    case diff_base::ed_match:
        DeletePos += len;
        InsertPos += len;
        break;

    case diff_base::ed_delete:
        if (EditScript.empty() || EditScript.back().DeletePos + EditScript.back().Deleted != DeletePos)
            EditScript.push_back(CChange(len, 0, DeletePos, InsertPos));
        else
            EditScript.back().Deleted += len;
        DeletePos += len;
        break;

    case diff_base::ed_insert:
        if (EditScript.empty() || EditScript.back().InsertPos + EditScript.back().Inserted != InsertPos)
            EditScript.push_back(CChange(0, len, DeletePos, InsertPos));
        else
            EditScript.back().Inserted += len;
        InsertPos += len;
        break;
    }
}

// ****************************************************************************
//
// CWorkerFileData
//

CWorkerFileData::CWorkerFileData()
{
    File = INVALID_HANDLE_VALUE;
}

CWorkerFileData::~CWorkerFileData()
{
    if (File != INVALID_HANDLE_VALUE)
        gFileSystem->CloseFileHandle(File);
}

HANDLE
CWorkerFileData::DetachHFile()
{
    HANDLE ret = File;
    File = INVALID_HANDLE_VALUE;
    return ret;
}

// ****************************************************************************
//
// CFilecompWorker
//

CFilecompWorker::CFilecompWorker(HWND parent, HWND mainWindow,
                                 const wchar_t* name0, const wchar_t* name1,
                                 const CCompareOptions& options,
                                 const int& cancelFlag, HANDLE event)
    : CancelFlag(cancelFlag)
{
    Parent = parent;
    MainWindow = mainWindow;
    Files[0].Name = name0 ? name0 : L"";
    Files[1].Name = name1 ? name1 : L"";
    Options = options;
    Event = event;
}

void CFilecompWorker::CException::Raise(int error, int lastError, ...)
{
    CALL_STACK_MESSAGE3("CFilecompWorker::CWorkerException::Raise(%d, %d, )", error, lastError);
    va_list arglist;
    va_start(arglist, lastError);
    std::wstring message;
    try
    {
        message = SPLFormatStringOwnedV(LangStr(error).c_str(), arglist);
    }
    catch (...)
    {
        va_end(arglist);
        throw;
    }
    va_end(arglist);
    if (lastError != ERROR_SUCCESS)
    {
        std::wstring systemError;
        if (SPLGetErrorTextOwned(SG, lastError, systemError))
            message += systemError;
    }
    throw CException(message.c_str());
}

unsigned
CFilecompWorker::Body()
{
    CALL_STACK_MESSAGE1("CFilecompWorker::CThreadBody()");
    try
    {
        GuardedBody();
    }
    catch (const CException& e)
    {
        TRACE_IW(L"Error in worker. " << e.WhatW());
        SendMessage(MainWindow, WM_USER_WORKERNOTIFIES, WN_ERROR, (LPARAM)e.WhatW());
    }
    catch (const diff_exception&)
    {
        TRACE_I("Operation canceled. CancelFlag = " << CancelFlag);
        PostMessage(MainWindow, WM_USER_WORKERNOTIFIES, WN_WORKER_CANCELED, 0);
    }
    catch (const CAbortByUserException&)
    {
        TRACE_I("Operation canceled. CancelFlag = " << CancelFlag);
        PostMessage(MainWindow, WM_USER_WORKERNOTIFIES, WN_WORKER_CANCELED, 0);
    }
    catch ([[maybe_unused]] const CFilesDontDifferException& e)
    {
        TRACE_I("Files don't differ. " << e.what());
        PostMessage(MainWindow, WM_USER_WORKERNOTIFIES, WN_NO_DIFFERENCE, 0);
    }
    catch ([[maybe_unused]] const CAllDiffsIgnoredException& e)
    {
        TRACE_I("All differences were ignored. " << e.what());
        PostMessage(MainWindow, WM_USER_WORKERNOTIFIES, WN_NO_ALL_DIFFS_IGNORED, 0);
    }
    catch (const std::bad_alloc&)
    {
        static const wchar_t OutOfMemory[] = L"Out of memory.";
        SendMessage(MainWindow, WM_USER_WORKERNOTIFIES, WN_ERROR,
                    reinterpret_cast<LPARAM>(OutOfMemory));
    }
    SalSetEvent(Event);
    _CrtCheckMemory();
    return 0;
}

void CFilecompWorker::GuardedBody()
{
    // open the files
    int i;
    for (i = 0; i <= 1; i++)
    {
        // Patera 2008.12.28: FILE_SHARE_WRITE added to support files locked by others
        // NOTE: IntViewer can open such files, users wants FC to support them as well
        // See also CHexFileViewWindow::SetData()
        // Use CreateFileW with wide path to support Unicode/long path filenames
        std::wstring ioName;
        const PathResult prepared = gPathService->PrepareForIo(Files[i].Name.c_str(), ioName);
        if (!prepared.success)
            CException::Raise(IDS_OPEN, prepared.errorCode, Files[i].Name.c_str());
        Files[i].File = gFileSystem->CreateFile(ioName.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                    NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
        if (Files[i].File == INVALID_HANDLE_VALUE)
            CException::Raise(IDS_OPEN, GetLastError(), Files[i].Name.c_str());

        CQuadWord size;
        DWORD err;
        if (!SG->SalGetFileSize(Files[i].File, size, err))
            CException::Raise(IDS_ACCESFILE, err, Files[i].Name.c_str());
        Files[i].Size = size.Value;

        if (Files[i].Size > QWORD(numeric_limits<int>::max() - 1))
        {
            if (Options.ForceText)
                CException::Raise(IDS_LARGEFILE, 0, Files[i].Name.c_str());
            Options.ForceBinary = TRUE;
        }
    }

    if (Options.ForceBinary)
    {
        // compare them as binary files
        CompareBinaryFiles();
    }
    else
    {
        CTextFileReader files[2];

        int j;
        for (j = 0; j <= 1; j++)
        {
            files[j].Set(Files[j].Name.c_str(), Files[j].File, size_t(Files[j].Size),
                         Options.EolConversion[j], (CTextFileReader::eEncoding)Options.Encoding[j],
                         (CTextFileReader::eEndian)Options.Endians[j], Options.PerformASCII8InputEnc[j],
                         Options.ASCII8InputEncTableName[j], Options.NormalizationForm,
                         Files[0].Size == Files[1].Size);
            if (Options.ForceText)
                files[j].ForceType(CTextFileReader::ftText);
        }

        if (files[0].GetType() == CTextFileReader::ftText &&
            files[1].GetType() == CTextFileReader::ftText)
        {
            // compare as text

            if (Options.IgnoreLineBreakChanges)
            {
                Options.IgnoreSpaceChange = 1; // safety measure
                Options.DetailedDifferences = 1;
            }
            Options.IgnoreSomeSpace = Options.IgnoreSpaceChange || Options.IgnoreAllSpace;

            if (files[0].GetEncoding() == CTextFileReader::encASCII8 &&
                files[1].GetEncoding() == CTextFileReader::encASCII8)
            {
                // compare as ASCII8 text
                CompareTextFiles<char>(files);
                //TRACE_I("Total time spent by comparing files " << TotalRuntime.Read());
                //TRACE_I("Total time spent by shifting boundaries " << ShiftBoundaries.Read());
                //TRACE_I("Total time spent by diff algorithm " << Diff.Read());
                //TRACE_I("Total time spent by edit script builder " << EditScriptBuilder.Read());
                //TotalRuntime.Reset();
                //ShiftBoundaries.Reset();
                //Diff.Reset();
            }
            else
            {
                // compare as Unicode text
                if (files[0].HasSurrogates() || files[1].HasSurrogates())
                {
                    // compare as UCS-4/UTF-32 text
                    // TODO maybe support this in the future; currently we handle only BMP
                    // this code path never runs, HasSurrogates always returns false
                    throw CFilecompWorker::CException(L"Only BMP character set is supported.");
                    //CompareTextFiles<DWORD>(files);
                }
                else
                {
                    // compare as UCS-2 text (UTF-16 without surrogates)
                    // TODO present surrogates are ignored and the user receives a warning
                    CompareTextFiles<wchar_t>(files);
                }
            }
        }
        else
        {
            // release allocated memory
            files[0].Reset();
            files[1].Reset();
            // compare them as binary files
            CompareBinaryFiles();
        }
    }
}
