// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "zip/ZipWriter.h"
#include "common/IThreadStartup.h"
#include "common/diagnostics/DiagnosticReport.h"
#include <filesystem>
#include <algorithm>

//------------------------------------------------------------------------------------------------
//
// CompresBugReports()
//
// Packs each report's files (<Name>.TXT, .DMP, .INF) into <Name>.zip, a format a GitHub
// issue accepts as an attachment.

namespace
{

std::wstring JoinPath(const std::wstring& directory, const std::wstring& name)
{
    std::wstring path = directory;
    if (!path.empty() && path.back() != L'\\')
        path += L'\\';
    path += name;
    return path;
}

bool IsReportArchive(const wchar_t* fileName)
{
    const wchar_t* ext = wcsrchr(fileName, L'.');
    return ext != NULL && (_wcsicmp(ext, L".zip") == 0 || _wcsicmp(ext, L".7z") == 0);
}

BOOL PackReport(const CBugReport& report, std::wstring& errorMessage)
{
    std::vector<std::wstring> files;
    WIN32_FIND_DATAW find;
    HANDLE hFind = FindFirstFileW(JoinPath(BugReportPath, report.Name + L".*").c_str(), &find);
    if (hFind != INVALID_HANDLE_VALUE)
    {
        do
        {
            const auto name = std::wstring(find.cFileName);
            const auto suffix = name.substr(report.Name.size());
            if ((find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 &&
                (_wcsicmp(suffix.c_str(), L".TXT") == 0 || _wcsicmp(suffix.c_str(), L".DMP") == 0 ||
                 _wcsicmp(suffix.c_str(), L".INF") == 0 || _wcsicmp(suffix.c_str(), L".PRIVATE.txt") == 0 ||
                 _wcsicmp(suffix.c_str(), L".zip") == 0))
                files.push_back(find.cFileName);
        } while (FindNextFileW(hFind, &find));
        FindClose(hFind);
    }

    const auto destination = JoinPath(BugReportPath, report.Name + L".PRIVATE.zip");
    const bool primaryRaw=std::any_of(files.begin(),files.end(),[](const std::wstring& name) {
        const auto extension=std::filesystem::path(name).extension().wstring();
        return _wcsicmp(extension.c_str(),L".TXT")==0 || _wcsicmp(extension.c_str(),L".DMP")==0;
    });
    const bool legacyArchive=std::any_of(files.begin(),files.end(),[](const std::wstring& name) {
        return _wcsicmp(std::filesystem::path(name).extension().c_str(),L".zip")==0;
    });
    const auto existingArchive=GetFileAttributesW(destination.c_str());
    if (existingArchive!=INVALID_FILE_ATTRIBUTES && !(existingArchive&FILE_ATTRIBUTE_DIRECTORY)) return TRUE;
    if (!primaryRaw && !legacyArchive) { errorMessage=L"Private raw diagnostics are unavailable; public evidence was retained."; return FALSE; }
    if (files.empty())
    {
        if (GetFileAttributesW(destination.c_str()) != INVALID_FILE_ATTRIBUTES ||
            GetFileAttributesW(JoinPath(BugReportPath, report.Name + L".zip").c_str()) != INVALID_FILE_ATTRIBUTES)
            return TRUE;
        errorMessage = L"No private diagnostic files are available; existing evidence was preserved.";
        return FALSE;
    }
    const auto unique = sally::diagnostics::NewReportId();
    const auto temporary = destination + L".tmp-" + std::wstring(unique.begin(), unique.end());
    Sally::Zip::ZipWriter writer;
    BOOL ok = writer.Create(temporary);
    for (const std::wstring& file : files)
    {
        if (!ok)
            break;
        ok = writer.AddFile(JoinPath(BugReportPath, file), file);
    }
    if (ok)
        ok = writer.Finish();
    if (ok)
        ok = MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!ok)
    {
        errorMessage = writer.ErrorText();
        if (errorMessage.empty()) errorMessage = L"The private archive could not be saved; original files were retained.";
        DeleteFileW(temporary.c_str());
    }
    return ok;
}

} // namespace

BOOL CompresBugReports(CCompressParams* compressParams)
{
    BOOL ret = TRUE;
    compressParams->ErrorMessage.clear();
    for (const CBugReport& report : BugReports)
    {
        if (!compressParams->ReportName.empty() && report.Name != compressParams->ReportName)
            continue;
        std::wstring error;
        if (!PackReport(report, error))
        {
            if (compressParams->ErrorMessage.empty())
                compressParams->ErrorMessage = error;
            ret = FALSE;
        }
    }
    return ret;
}

DWORD WINAPI CompressThreadF(void* param)
{
    CCompressParams* compressParams = (CCompressParams*)param;
    try
    {
        compressParams->Result = CompresBugReports(compressParams);
    }
    catch (const std::bad_alloc&)
    {
        compressParams->Result = FALSE;
        try { compressParams->ErrorMessage = L"Not enough memory to prepare the bug report archive."; }
        catch (...) {}
    }
    catch (...)
    {
        compressParams->Result = FALSE;
        try { compressParams->ErrorMessage = L"Unexpected failure while preparing the bug report archive."; }
        catch (...) {}
    }
    return EXIT_SUCCESS;
}

HANDLE HCompressThread = NULL;

BOOL StartCompressThread(CCompressParams* params)
{
    params->Result = FALSE;
    params->ErrorMessage.clear();
    if (HCompressThread != NULL)
    {
        params->ErrorMessage = FormatThreadStartupErrorW(ERROR_BUSY);
        return FALSE;
    }
    DWORD id;
    const StartupHandleResult started = gThreadStartup->StartThread(CompressThreadF, params, &id);
    HCompressThread = started.Handle;
    if (!HCompressThread)
        params->ErrorMessage = FormatThreadStartupErrorW(started.Error);
    return HCompressThread != NULL;
}

BOOL IsCompressThreadRunning()
{
    if (HCompressThread == NULL)
        return FALSE;
    DWORD res = WaitForSingleObject(HCompressThread, 0);
    if (res != WAIT_TIMEOUT)
    {
        CloseHandle(HCompressThread);
        HCompressThread = NULL;
        return FALSE;
    }
    return TRUE;
}
