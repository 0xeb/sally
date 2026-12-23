// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "dialogs.h"
#include "cfgdlg.h"
#include "mainwnd.h"
#include "plugins.h"
#include "fileswnd.h"
#include "zip.h"
#include "pack.h"
#include "common/ExternalToolRunner.h"
#include "common/Win32SpawnResultChannel.h"
#include "common/IFileSystem.h"
#include "common/PackerCommandLinePolicy.h"
#include "common/PackerListingParser.h"
#include "common/Win32PackerListing.h"
#include <memory>
#include "common/widepath.h"
#include "common/unicode/helpers.h"
#include "common/Win32TextCodec.h"
#include "common/fsutil.h"

//
// ****************************************************************************
// Constants and global variables
// ****************************************************************************
//

// Pointer to the error handling function
BOOL (*PackErrorHandlerPtr)(HWND parent, const WORD errNum, ...) = EmptyErrorHandler;

const wchar_t* SPAWN_EXE_NAME = L"salspawn.exe";
const wchar_t* SPAWN_EXE_PARAMS = L"-c10000";

// Path to the salspawn program
std::wstring SpawnExe;
BOOL SpawnExeInitialised = FALSE;

// so that the date error is reported only once
BOOL FirstError;

// PackErrorHandler's varargs transport is byte-based. UTF-8 is the explicit internal
// encoding so Unicode paths and localized diagnostics survive the trip to the UI sink.
static std::string PackErrorPresentation(const wchar_t* text)
{
    const wchar_t* value = text != NULL ? text : L"";
    std::string utf8;
    if (!Win32EncodeText(CP_UTF8, value, wcslen(value), utf8))
        return "Unable to encode packer diagnostic.";
    return utf8;
}

static std::string PackApiErrorPresentation(const char* api, DWORD error)
{
    const std::wstring errorText = GetErrorTextOwned(error);
    return std::string(api != NULL ? api : "") + PackErrorPresentation(errorText.c_str());
}

static std::string FormatPackNumericError(int resourceId, DWORD value)
{
    const std::wstring formatted = FormatStrW(LoadStrOwned(resourceId).c_str(), value);
    return PackErrorPresentation(formatted.c_str());
}


//
// ****************************************************************************
// Functions
// ****************************************************************************
//

//
// ****************************************************************************
// Functions for listing archives
//

//
// ****************************************************************************
// BOOL PackScanLine(char *buffer, CSalamanderDirectory &dir, const int index)
//
//   Analyzes one item from the file list output of the archiver program.
//   Usually, it is a single line but it can span multiple connected lines -
//   it must contain all information about a single file stored
//   in the archive. Called from the PackList() function.
//
//   RET: returns TRUE on success, FALSE on error
//        on error the callback function *PackErrorHandlerPtr is called
//   IN:  buffer is the line of text to be analyzed - it is modified during analysis !
//        index is the index in PackTable table corresponding to the given line
//   OUT: CSalamanderDirectory is created and filled with archive data

static BOOL PackAddListedItem(const sally::pack::ListedItem& item, CSalamanderDirectory& dir);

BOOL PackScanLine(char* buffer, CSalamanderDirectory& dir, const int index,
                  const SPackBrowseTable* configTable, BOOL ARJHack)
{
    CALL_STACK_MESSAGE3("PackScanLine(%s, , %d,)", buffer, index);
    // The redirected listing is an OEM byte protocol: its fields are found in bytes, and the finished
    // path and name are decoded exactly once (common/PackerListingParser.h, shared with the Qt frontend).
    sally::pack::ListedItem item;
    if (sally::pack::ParseListingItem(buffer, *configTable, ARJHack != FALSE, sally::pack::DecodeOemListingText, item) !=
        sally::pack::ListingResult::Done)
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_ARCCFG);
    return PackAddListedItem(item, dir);
}

// The parsed item into the panel's directory: FALSE once an error was reported
static BOOL PackAddListedItem(const sally::pack::ListedItem& item, CSalamanderDirectory& dir)
{
    // the file or directory being added
    CFileData newfile;
    const std::wstring& name = item.name;
    const wchar_t* parentPath = item.path.empty() ? NULL : item.path.c_str();

    // CFileData owns this allocation after AddFile/AddDir succeeds.
    newfile.NameLen = static_cast<unsigned>(name.length());
    newfile.Name = (wchar_t*)malloc((newfile.NameLen + 1) * sizeof(wchar_t));
    if (!newfile.Name)
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_NOMEM);
    wmemcpy(newfile.Name, name.c_str(), newfile.NameLen + 1);

    // set the extension
    newfile.Ext = wcsrchr(newfile.Name, L'.');
    if (newfile.Ext != NULL)
        //  if (newfile.Ext != newfile.Name)  // ".cvspass" is an extension in Windows...
        newfile.Ext++;
    else
        newfile.Ext = newfile.Name + newfile.NameLen;

    // now load the date and time
    SYSTEMTIME t = {};
    t.wYear = item.date.Year;
    t.wMonth = item.date.Month;
    t.wDay = item.date.Day;
    t.wHour = item.hour;
    t.wMinute = item.minute;
    t.wSecond = item.second;

    // and store it in the structure
    FILETIME lt;
    if (!SalSystemTimeToFileTime(&t, &lt))
    {
        DWORD ret = GetLastError();
        if (ret != ERROR_INVALID_PARAMETER && ret != ERROR_SUCCESS)
        {
            const std::string message = PackApiErrorPresentation("SystemTimeToFileTime: ", ret);
            free(newfile.Name);
            return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_GENERAL, message.c_str());
        }
        if (FirstError)
        {
            FirstError = FALSE;
            (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_DATETIME);
        }
        t.wYear = 1980;
        t.wMonth = 1;
        t.wDay = 1;
        t.wHour = 0;
        t.wMinute = 0;
        t.wSecond = 0;
        t.wMilliseconds = 0;
        if (!SalSystemTimeToFileTime(&t, &lt))
        {
            free(newfile.Name);
            return FALSE;
        }
    }
    if (!SalLocalFileTimeToFileTime(&lt, &newfile.LastWrite))
    {
        const std::string message = PackApiErrorPresentation("LocalFileTimeToFileTime: ", GetLastError());
        free(newfile.Name);
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_GENERAL, message.c_str());
    }

    newfile.Size.Set((DWORD)(item.size & 0xFFFFFFFF), (DWORD)(item.size >> 32));
    newfile.Attr = (item.readOnly ? FILE_ATTRIBUTE_READONLY : 0) | (item.archive ? FILE_ATTRIBUTE_ARCHIVE : 0) |
                   (item.system ? FILE_ATTRIBUTE_SYSTEM : 0) | (item.hidden ? FILE_ATTRIBUTE_HIDDEN : 0);
    newfile.Hidden = item.hidden ? 1 : 0;
    newfile.IsOffline = 0;

    // set the remaining structure items (those not zeroed in AddFile/Dir)
    newfile.DosName = NULL;
    newfile.PluginData = -1; // -1 just for now, ignored

    // and add either a new file or a directory
    if (!item.directory)
    {
        newfile.IsLink = IsFileLink(newfile.Ext);

        // it is a file, add a file
        if (!dir.AddFile(parentPath, newfile, NULL))
        {
            free(newfile.Name);
            return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_FDATA);
        }
    }
    else
    {
        // it is a directory, add a directory
        newfile.Attr |= FILE_ATTRIBUTE_DIRECTORY;
        newfile.IsLink = 0;
        if (!Configuration.SortDirsByExt)
            newfile.Ext = newfile.Name + newfile.NameLen; // directories have no extension
        if (!dir.AddDir(parentPath, newfile, NULL))
        {
            free(newfile.Name);
            return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_FDATA);
        }
    }
    return TRUE;
}

//
// ****************************************************************************
// BOOL PackList(CFilesWindow *panel, const wchar_t *archiveFileName, CSalamanderDirectory &dir,
//               CPluginDataInterfaceAbstract *&pluginData, CPluginData *&plugin)
//
//   Function to obtain the contents of an archive.
//
//   RET: returns TRUE on success, FALSE on failure
//        on failure the callback function *PackErrorHandlerPtr is called
//   IN:  panel is Salamander's file panel
//        archiveFileName is the name of the archive file to be listed
//   OUT: dir is filled with archive data
//        pluginData is the interface to column data defined by the archiver plug-in
//        plugin is the plug-in record that performed ListArchive

BOOL PackList(CFilesWindow* panel, const wchar_t* archiveFileName, CSalamanderDirectory& dir,
              CPluginDataInterfaceAbstract*& pluginData, CPluginData*& plugin)
{
    CALL_STACK_MESSAGE2("PackList(, %ls, , ,)", archiveFileName);
    // clean up just in case
    dir.Clear(NULL);
    pluginData = NULL;
    plugin = NULL;

    FirstError = TRUE;

    // find the correct one according to the table
    int format = PackerFormatConfig.PackIsArchive(archiveFileName);
    // Supported archive not found - error
    if (format == 0)
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_ARCNAME_UNSUP);

    format--;
    int index = PackerFormatConfig.GetUnpackerIndex(format);

    // Is this not internal processing (DLL)?
    if (index < 0)
    {
        plugin = Plugins.Get(-index - 1);
        if (plugin == NULL || !plugin->SupportPanelView)
        {
            return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_ARCNAME_UNSUP);
        }
        return plugin->ListArchive(panel, archiveFileName, dir, pluginData);
    }

    // if we have not determined the spawn path yet, do it now
    if (!InitSpawnName(NULL))
        return FALSE;

    //
    // We will run an external program with redirected output
    //
    const SPackBrowseTable* browseTable = ArchiverConfig.GetUnpackerConfigTable(index);

    // build the current directory
    std::wstring currentDir;
    if (!PackExpandInitDir(archiveFileName, NULL, NULL, browseTable->ListInitDir,
                           currentDir))
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_IDIRERR);

    // Build the external archiver command, then wrap it for salspawn without leaving UTF-16.
    std::wstring packerCommand;
    if (!PackExpandCmdLine(archiveFileName, NULL, NULL, NULL, browseTable->ListCommand,
                           packerCommand, NULL))
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_CMDLNERR);

    const wchar_t* commandBegin = packerCommand.c_str();
    while (*commandBegin == L' ' || *commandBegin == L'\t')
        commandBegin++;
    const wchar_t* commandEnd = commandBegin;
    if (*commandBegin == L'"')
    {
        commandBegin++;
        commandEnd = commandBegin;
        while (*commandEnd != L'\0' && *commandEnd != L'"')
            commandEnd++;
    }
    else
    {
        while (*commandEnd != L'\0' && *commandEnd != L' ' && *commandEnd != L'\t' && *commandEnd != L'"')
            commandEnd++;
    }
    const std::wstring cmdForErrors(commandBegin, commandEnd);

    Win32SpawnResultChannel spawnResult;
    if (!spawnResult.Create())
    {
        const std::string message = PackApiErrorPresentation("CreateFileMapping: ", GetLastError());
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_GENERAL, message.c_str());
    }
    std::wstring cmdLine = L"\"";
    cmdLine += SpawnExe;
    cmdLine += L"\" ";
    cmdLine += SPAWN_EXE_PARAMS;
    cmdLine += L" ";
    const auto resultArgument = spawnResult.Argument();
    cmdLine += resultArgument;
    cmdLine += L" ";
    cmdLine += packerCommand;

    // check whether the command line is too long
    if (sally::pack::ShouldRejectLegacyCommandLine(browseTable->SupportLongNames, cmdLine.length() - resultArgument.length() - 1, false))
    {
        const std::string commandPresentation = PackErrorPresentation(cmdLine.c_str());
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_CMDLNLEN, commandPresentation.c_str());
    }

    // we must inherit handles
    // create an inheritable pipe for communication with the process
    HANDLE StdOutRd, StdOutWr, StdErrWr;
    const ProcessResult piped = gProcess->CreatePipe(StdOutRd, StdOutWr, true);
    if (!piped.success)
    {
        const std::string message = PackApiErrorPresentation("CreatePipe: ", piped.errorCode);
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_GENERAL, message.c_str());
    }
    HANDLES_ADD(__htReadPipe, __hoCreatePipe, StdOutRd); // closed below through HANDLES()
    HANDLES_ADD(__htWritePipe, __hoCreatePipe, StdOutWr);
    // so that we can use it as stderr as well
    const ProcessResult duplicated = gProcess->DuplicateHandle(StdOutWr, StdErrWr, true);
    if (duplicated.success)
        HANDLES_ADD(__htWritePipe, __hoDuplicateHandle, StdErrWr);
    else
    {
        const std::string message = PackApiErrorPresentation("DuplicateHandle: ", duplicated.errorCode);
        gFileSystem->CloseFileHandle(StdOutRd);
        gFileSystem->CloseFileHandle(StdOutWr);
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_GENERAL, message.c_str());
    }

    // create structures for the new process
    ExternalToolRequest request;
    request.commandLine = cmdLine;
    request.workingDirectory = currentDir;
    request.inheritHandles = true;
    request.createNewConsole = true;
    request.hideWindow = true;
    request.creationFlags = CREATE_DEFAULT_ERROR_MODE | NORMAL_PRIORITY_CLASS;
    request.hStdInput = NULL;
    request.hStdOutput = StdOutWr;
    request.hStdError = StdErrWr;
    // and start it ...
    ExternalToolResult launchResult = gExternalToolRunner != NULL
                                          ? gExternalToolRunner->Launch(request)
                                          : ExternalToolResult::Error(ERROR_INVALID_PARAMETER);
    spawnResult.FinishLaunch();
    if (!launchResult.success)
    {
        // if this failed, we have a bad path to salspawn
        DWORD err = launchResult.errorCode;
        gFileSystem->CloseFileHandle(StdOutRd);
        gFileSystem->CloseFileHandle(StdOutWr);
        gFileSystem->CloseFileHandle(StdErrWr);
        const std::string errorText = PackApiErrorPresentation("", err);
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_PROCESS,
                                      PackErrorPresentation(SpawnExe.c_str()).c_str(), errorText.c_str());
    }
    HANDLE processHandle = launchResult.DetachNativeProcessHandle();
    if (processHandle == NULL)
    {
        DWORD err = GetLastError();
        launchResult.CloseProcess();
        gFileSystem->CloseFileHandle(StdOutRd);
        gFileSystem->CloseFileHandle(StdOutWr);
        gFileSystem->CloseFileHandle(StdErrWr);
        const std::string errorText = PackApiErrorPresentation("", err);
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_PROCESS,
                                      PackErrorPresentation(SpawnExe.c_str()).c_str(), errorText.c_str());
    }
    HANDLES_ADD(__htProcess, __hoCreateProcess, processHandle);

    // We no longer need these handles; the child will close the duplicates, we keep only StdOutRd
    gFileSystem->CloseFileHandle(StdOutWr);
    gFileSystem->CloseFileHandle(StdErrWr);

    // The native adapter frames encoded byte lines; the legacy parser array
    // retains ownership of its null-terminated line allocations.
    CPackLineArray lineArray(1000, 500);
    const DWORD listingError = Win32ReadPackerListingLines(StdOutRd, [&](std::string_view line)
                                                           {
        auto owned = std::make_unique<char[]>(line.size() + 1);
        memcpy(owned.get(), line.data(), line.size());
        owned[line.size()] = '\0';
        lineArray.Add(owned.get());
        if (!lineArray.IsGood())
        {
            lineArray.ResetState();
            return false;
        }
        owned.release();
        return true; });
    gFileSystem->CloseFileHandle(StdOutRd);
    if (listingError != ERROR_SUCCESS)
    {
        SalCloseWaitable(processHandle);
        if (listingError == ERROR_NOT_ENOUGH_MEMORY)
            return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_NOMEM);
        if (listingError == ERROR_INVALID_DATA)
            return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_PARSE);
        const std::string message = PackApiErrorPresentation("ReadFile: ", listingError);
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_GENERAL, message.c_str());
    }

    // Wait for the external program to finish (it should be done already but better be sure)
    if (SalWaitForSingleObject(processHandle, INFINITE) == WAIT_FAILED)
    {
        const std::string message = PackApiErrorPresentation("WaitForSingleObject: ", GetLastError());
        SalCloseWaitable(processHandle);
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_GENERAL, message.c_str());
    }

    // Restore focus back to us
    SetForegroundWindow(MainWindow->HWindow);

    // find out how it ended - hopefully all return 0 as success
    DWORD exitCode;
    if (!gProcess->GetHandleExitCode(processHandle, exitCode).success)
    {
        const std::string message = PackApiErrorPresentation("GetExitCodeProcess: ", GetLastError());
        SalCloseWaitable(processHandle);
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_GENERAL, message.c_str());
    }

    // release the process handles
    SalCloseWaitable(processHandle);

    SpawnResultRecord record{};
    if (!spawnResult.Read(record) || record.Outcome == SpawnOutcome::InvalidArguments)
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_RETURN,
                                      PackErrorPresentation(SPAWN_EXE_NAME).c_str(), PackErrorPresentation(LoadStrOwned(IDS_PACKRET_SPAWN).c_str()).c_str());
    if (record.Outcome != SpawnOutcome::ChildExited)
    {
        const std::string error = PackApiErrorPresentation("", record.Error);
        if (record.Outcome == SpawnOutcome::CreateFailed)
            return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_PROCESS, PackErrorPresentation(cmdForErrors.c_str()).c_str(), error.c_str());
        const std::string message = std::string(record.Outcome == SpawnOutcome::WaitFailed ? "WaitForSingleObject: " : "GetExitCodeProcess: ") + error;
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_GENERAL, message.c_str());
    }
    exitCode = record.ChildExit;
    if (exitCode != 0)
    {
        //
        // now handle errors of the external program
        //
        // if errorTable == NULL, do not translate (no table exists)
        if (!browseTable->ErrorTable)
        {
            const std::string errorText = FormatPackNumericError(IDS_PACKRET_GENERAL, exitCode);
            return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_RETURN,
                                          PackErrorPresentation(cmdForErrors.c_str()).c_str(), errorText.c_str());
        }
        // find the appropriate text in the table
        int i;
        for (i = 0; browseTable->ErrorTable[i].Code != -1 &&
                    browseTable->ErrorTable[i].Code != (int)exitCode;
             i++)
            ;
        // did we find it?
        if (browseTable->ErrorTable[i].Code == -1)
            return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_RETURN,
                                          PackErrorPresentation(cmdForErrors.c_str()).c_str(), PackErrorPresentation(LoadStrOwned(IDS_PACKRET_UNKNOWN).c_str()).c_str());
        else
            return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_RETURN,
                                          PackErrorPresentation(cmdForErrors.c_str()).c_str(),
                                          PackErrorPresentation(LoadStrOwned(browseTable->ErrorTable[i].Text).c_str()).c_str());
    }

    //
    // now the main part - parsing the packer`s output into our structures
    //
    if (lineArray.Count == 0)
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_NOOUTPUT);

    // if we must use a special parsing function, do it right now
    if (browseTable->Uc2Listing)
        return PackUC2List(archiveFileName, lineArray, dir);

    // the universal parser (common/PackerListingParser.h): header, items, footer by the archiver's table
    switch (sally::pack::ParseListing(
        lineArray.Count, [&lineArray](int i) -> const char* { return lineArray[i]; }, *browseTable,
        sally::pack::DecodeOemListingText, [&dir](const sally::pack::ListedItem& item) { return PackAddListedItem(item, dir) != FALSE; }))
    {
    case sally::pack::ListingResult::Configuration:
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_ARCCFG);
    case sally::pack::ListingResult::Incomplete:
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_PARSE);
    case sally::pack::ListingResult::Stopped:
        return FALSE; // PackAddListedItem has reported it
    case sally::pack::ListingResult::Done:
        break;
    }

    return TRUE;
}

//
// ****************************************************************************
// BOOL PackUC2List(const wchar_t *archiveFileName, CPackLineArray &lineArray,
//                  CSalamanderDirectory &dir)
//
//   Function for retrieving archive contents for the UC2 format (parser only)
//
//   RET: returns TRUE on success, FALSE on error
//        on error the callback function *PackErrorHandlerPtr is called
//   IN:  archiveFileName is the archive name we work with
//        lineArray is the array of lines from the archiver output
//   OUT: dir is created and filled with archive data

BOOL PackUC2List(const wchar_t* archiveFileName, CPackLineArray& lineArray,
                 CSalamanderDirectory& dir)
{
    CALL_STACK_MESSAGE2("PackUC2List(%ls, ,)", archiveFileName);
    // First delete the helper file that UC2 creates when using the ~D flag
    std::wstring resultFile = archiveFileName != NULL ? archiveFileName : L"";
    const std::size_t arcName = resultFile.find_last_of(L"\\/");
    if (arcName == std::wstring::npos)
        resultFile.clear();
    else
        resultFile.erase(arcName + 1);
    resultFile += L"U$~RESLT.OK";
    gFileSystem->DeleteFile(resultFile.c_str());

    char* txtPtr;            // pointer to the current position in the read line
    std::wstring currentDir; // decoded directory we are exploring
    int line = 0;            // index into the line array
    // a bit redundant check but better be safe
    if (lineArray.Count < 1)
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_PARSE);

    // main parsing loop
    while (1)
    {
        // added file or directory
        CFileData newfile = {};

        // skip leading spaces
        for (txtPtr = lineArray[line]; *txtPtr == ' '; txtPtr++)
            ;

        // if the item is END, we are done
        if (!strncmp(txtPtr, "END", 3))
            break;

        // if the item is LIST, we determine which directory we are in
        if (!strncmp(txtPtr, "LIST", 4))
        {
            // run to the start of the name
            while (*txtPtr != '\0' && *txtPtr != '[')
                txtPtr++;
            // error check - should not happen
            if (*txtPtr == '\0')
                return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_PARSE);
            // and to the first letter of the name
            txtPtr++;
            // skip leading backslashes
            while (*txtPtr == '\\')
                txtPtr++;
            // Decode only the directory span; the surrounding UC2 grammar stays bytes.
            const char* directoryBegin = txtPtr;
            while (*txtPtr != '\0' && *txtPtr != ']')
                txtPtr++;
            if (!sally::pack::DecodeOemListingText(directoryBegin,
                                                   static_cast<std::size_t>(txtPtr - directoryBegin),
                                                   currentDir))
            {
                return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_PARSE);
            }
            // one more check
            if (*txtPtr == '\0')
                return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_PARSE);
            // prepare the next line
            if (++line > lineArray.Count - 1)
                return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_PARSE);
            // and go for another round
            continue;
        }

        // if the item is FILE/DIR, we create a file/directory
        if (!strncmp(txtPtr, "DIR", 3) || !strncmp(txtPtr, "FILE", 4))
        {
            // what is it, a file or a directory?
            BOOL isDir = TRUE;
            if (!strncmp(txtPtr, "FILE", 4))
                isDir = FALSE;

            // prepare some default values
            SYSTEMTIME t;
            t.wYear = 1980;
            t.wMonth = 1;
            t.wDay = 1;
            t.wDayOfWeek = 0; // ignored
            t.wHour = 0;
            t.wMinute = 0;
            t.wSecond = 0;
            t.wMilliseconds = 0;

            newfile.Size = CQuadWord(0, 0);
            newfile.DosName = NULL;
            newfile.PluginData = -1; // just -1, ignored

            // main parsing loop of a file/directory
            // ends once we hit an unknown keyword
            while (1)
            {
                // prepare the next line
                if (++line > lineArray.Count - 1)
                    return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_PARSE);

                // skip leading spaces
                for (txtPtr = lineArray[line]; *txtPtr == ' '; txtPtr++)
                    ;

                // is it a name?
                if (!strncmp(txtPtr, "NAME=", 5))
                {
                    // move to the start of the name
                    while (*txtPtr != '\0' && *txtPtr != '[')
                        txtPtr++;
                    if (*txtPtr == '\0')
                        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_PARSE);
                    txtPtr++;
                    const char* nameBegin = txtPtr;
                    while (*txtPtr != '\0' && *txtPtr != ']')
                        txtPtr++;
                    if (*txtPtr == '\0')
                        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_PARSE);

                    std::wstring name;
                    if (!sally::pack::DecodeOemListingText(nameBegin,
                                                           static_cast<std::size_t>(txtPtr - nameBegin),
                                                           name) ||
                        name.empty() || name.length() > 511)
                    {
                        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_PARSE);
                    }

                    // Store the decoded UTF-16 name in CFileData's single name owner.
                    newfile.NameLen = static_cast<unsigned>(name.length());
                    newfile.Name = (wchar_t*)malloc((newfile.NameLen + 1) * sizeof(wchar_t));
                    if (!newfile.Name)
                        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_PARSE);
                    wmemcpy(newfile.Name, name.c_str(), newfile.NameLen + 1);
                    newfile.Ext = wcsrchr(newfile.Name, L'.');
                    if (newfile.Ext != NULL) // ".cvspass" is an extension in Windows ...
                                             //          if (newfile.Ext != NULL && newfile.Name != newfile.Ext)
                        newfile.Ext++;
                    else
                        newfile.Ext = newfile.Name + newfile.NameLen;
                    // and go another round
                    continue;
                }
                // or is it a date?
                if (!strncmp(txtPtr, "DATE(MDY)=", 10))
                {
                    // reset it
                    t.wYear = 0;
                    t.wMonth = 0;
                    t.wDay = 0;
                    // go to the start of the data
                    while (*txtPtr != '\0' && *txtPtr != '=')
                        txtPtr++;
                    if (*txtPtr == '\0')
                        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_PARSE);
                    txtPtr++;
                    // read the month
                    while (*txtPtr >= '0' && *txtPtr <= '9')
                        t.wMonth = t.wMonth * 10 + *txtPtr++ - '0';
                    while (*txtPtr == ' ')
                        txtPtr++;
                    // read the day
                    while (*txtPtr >= '0' && *txtPtr <= '9')
                        t.wDay = t.wDay * 10 + *txtPtr++ - '0';
                    while (*txtPtr == ' ')
                        txtPtr++;
                    // read the year
                    while (*txtPtr >= '0' && *txtPtr <= '9')
                        t.wYear = t.wYear * 10 + *txtPtr++ - '0';

                    // conversion just in case (should not be needed)
                    if (t.wYear < 100)
                    {
                        if (t.wYear >= 80)
                            t.wYear += 1900;
                        else
                            t.wYear += 2000;
                    }
                    if (t.wMonth == 0)
                        t.wMonth = 1;
                    if (t.wDay == 0)
                        t.wDay = 1;

                    // and again ...
                    continue;
                }
                // it could also be the last modification time
                if (!strncmp(txtPtr, "TIME(HMS)=", 10))
                {
                    // reset again
                    t.wHour = 0;
                    t.wMinute = 0;
                    t.wSecond = 0;
                    // start of the data
                    while (*txtPtr != '\0' && *txtPtr != '=')
                        txtPtr++;
                    if (*txtPtr == '\0')
                        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_PARSE);
                    txtPtr++;
                    // read the hour
                    while (*txtPtr >= '0' && *txtPtr <= '9')
                        t.wHour = t.wHour * 10 + *txtPtr++ - '0';
                    while (*txtPtr == ' ')
                        txtPtr++;
                    // read the minute
                    while (*txtPtr >= '0' && *txtPtr <= '9')
                        t.wMinute = t.wMinute * 10 + *txtPtr++ - '0';
                    while (*txtPtr == ' ')
                        txtPtr++;
                    // read the second
                    while (*txtPtr >= '0' && *txtPtr <= '9')
                        t.wSecond = t.wSecond * 10 + *txtPtr++ - '0';

                    // and again ...
                    continue;
                }
                // attributes remain...
                if (!strncmp(txtPtr, "ATTRIB=", 7))
                {
                    // start of the data
                    while (*txtPtr != '\0' && *txtPtr != '=')
                        txtPtr++;
                    if (*txtPtr == '\0')
                        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_PARSE);
                    txtPtr++;
                    // clear first
                    newfile.Attr = 0;
                    newfile.Hidden = 0;
                    // and set what is needed
                    while (*txtPtr != '\0')
                    {
                        switch (*txtPtr++)
                        {
                        // readonly attribute
                        case 'R':
                            newfile.Attr |= FILE_ATTRIBUTE_READONLY;
                            break;
                        // archive attribute
                        case 'A':
                            newfile.Attr |= FILE_ATTRIBUTE_ARCHIVE;
                            break;
                        // system attribute
                        case 'S':
                            newfile.Attr |= FILE_ATTRIBUTE_SYSTEM;
                            break;
                        // hidden attribute
                        case 'H':
                            newfile.Attr |= FILE_ATTRIBUTE_HIDDEN;
                            newfile.Hidden = 1;
                        }
                    }
                    // and again at it ...
                    continue;
                }
                // and finally the size
                if (!strncmp(txtPtr, "SIZE=", 5))
                {
                    // again skip the unimportant stuff
                    while (*txtPtr != '\0' && *txtPtr != '=')
                        txtPtr++;
                    if (*txtPtr == '\0')
                        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_PARSE);
                    txtPtr++;
                    // we need a helper variable
                    unsigned __int64 tmpvalue = 0;
                    while (*txtPtr >= '0' && *txtPtr <= '9')
                        tmpvalue = tmpvalue * 10 + *txtPtr++ - '0';
                    // and store it in the structure
                    newfile.Size.Set((DWORD)(tmpvalue & 0xFFFFFFFF), (DWORD)(tmpvalue >> 32));
                    // and off to the next line
                    continue;
                }
                // dummy values - we must know them but can ignore them
                if (!strncmp(txtPtr, "VERSION=", 8))
                    continue;
                if (!strncmp(txtPtr, "CHECK=", 6))
                    continue;

                // unknown item - end of the section
                break;
            }
            //
            // we have everything, create the object
            //

            // store in the structure what is not there yet
            if (newfile.Name == NULL)
                return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_PARSE);

            FILETIME lt;
            if (!SalSystemTimeToFileTime(&t, &lt))
            {
                const std::string message = PackApiErrorPresentation("SystemTimeToFileTime: ", GetLastError());
                free(newfile.Name);
                return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_GENERAL, message.c_str());
            }
            if (!SalLocalFileTimeToFileTime(&lt, &newfile.LastWrite))
            {
                const std::string message = PackApiErrorPresentation("LocalFileTimeToFileTime: ", GetLastError());
                free(newfile.Name);
                return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_GENERAL, message.c_str());
            }
            // and finally just create a new object
            newfile.IsOffline = 0;
            if (isDir)
            {
                // if it is a directory, handle it here
                newfile.Attr |= FILE_ATTRIBUTE_DIRECTORY;
                if (!Configuration.SortDirsByExt)
                    newfile.Ext = newfile.Name + newfile.NameLen; // directories have no extensions
                newfile.IsLink = 0;
                if (!dir.AddDir(currentDir.empty() ? NULL : currentDir.c_str(), newfile, NULL))
                {
                    free(newfile.Name);
                    return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_FDATA);
                }
            }
            else
            {
                newfile.IsLink = IsFileLink(newfile.Ext);

                // if it is a file, go this way
                if (!dir.AddFile(currentDir.empty() ? NULL : currentDir.c_str(), newfile, NULL))
                {
                    free(newfile.Name);
                    return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_FDATA);
                }
            }
            // and off to the next round
            continue;
        }
    }
    return TRUE;
}

//
// ****************************************************************************
// Decompression functions
//

//
// ****************************************************************************
// BOOL PackUncompress(HWND parent, CFilesWindow *panel, const wchar_t *archiveFileName,
//                     CPluginDataInterfaceAbstract *pluginData,
//                     const wchar_t *targetDir, const wchar_t *archiveRoot,
//                     SalEnumSelection nextName, void *param)
//
//   Function for extracting requested files from an archive.
//
//   RET: returns TRUE on success, FALSE on error
//        on error the callback function *PackErrorHandlerPtr is called
//   IN:  parent is the parent window for message boxes
//        panel is a pointer to the Salamander file panel
//        archiveFileName is name of the archive we extract from
//        targetDir is the path where files are extracted
//        archiveRoot is the directory in the archive we extract from
//        nextName is the callback function for enumerating names to extract
//        param are the parameters for the enumeration function
//        pluginData is the interface for working with file/directory data specific to the plugin
//   OUT:

BOOL PackUncompress(HWND parent, CFilesWindow* panel, const wchar_t* archiveFileName,
                    CPluginDataInterfaceAbstract* pluginData,
                    const wchar_t* targetDir, const wchar_t* archiveRoot,
                    SalEnumSelection nextName, void* param)
{
    CALL_STACK_MESSAGE4("PackUncompress(, , %ls, , %ls, %ls, ,)", archiveFileName, targetDir, archiveRoot);
    // find the correct one according to the table
    int format = PackerFormatConfig.PackIsArchive(archiveFileName);
    // Supported archive not found - error
    if (format == 0)
        return (*PackErrorHandlerPtr)(parent, IDS_PACKERR_ARCNAME_UNSUP);

    format--;
    int index = PackerFormatConfig.GetUnpackerIndex(format);

    // Is this not internal processing (DLL)?
    if (index < 0)
    {
        CPluginData* plugin = Plugins.Get(-index - 1);
        if (plugin == NULL || !plugin->SupportPanelView)
        {
            return (*PackErrorHandlerPtr)(parent, IDS_PACKERR_ARCNAME_UNSUP);
        }
        return plugin->UnpackArchive(panel, archiveFileName, pluginData, targetDir, archiveRoot, nextName, param);
    }
    const SPackBrowseTable* browseTable = ArchiverConfig.GetUnpackerConfigTable(index);

    return PackUniversalUncompress(parent, browseTable->UncompressCommand,
                                   browseTable->ErrorTable, browseTable->UncompressInitDir, TRUE, panel,
                                   browseTable->SupportLongNames, archiveFileName, targetDir,
                                   archiveRoot, nextName, param, browseTable->NeedANSIListFile);
}

//
// ****************************************************************************
// BOOL PackUniversalUncompress(HWND parent, const wchar_t *command, const TPackReturnCode *errorTable,
//                              const wchar_t *initDir, BOOL expandInitDir, CFilesWindow *panel,
//                              const BOOL supportLongNames, const wchar_t *archiveFileName,
//                              const wchar_t *targetDir, const wchar_t *archiveRoot,
//                              SalEnumSelection nextName, void *param, BOOL needANSIListFile)
//
//   Function for extracting requested files from an archive. Unlike the previous
//   one it is more general, does not use configuration tables and can be called
//   standalone; everything is determined only by parameters
//
//   RET: returns TRUE on success, FALSE on error
//        on error the callback function *PackErrorHandlerPtr is called
//   IN:  parent is the parent for message boxes
//        command is the command line used for extraction
//        errorTable is a pointer to the return codes table or NULL if none exists
//        initDir is the directory in which the archiver should run
//        panel is a pointer to the Salamander file panel
//        supportLongNames indicates whether the archiver supports long names
//        archiveFileName is the name of the archive we unpack
//        targetDir is the path where files are extracted
//        archiveRoot is the path in the archive from which we are extracting, or NULL
//        nextName is the callback function enumerating files to extract
//        param are the parameters passed to the callback function
//        needANSIListFile is TRUE if the file list must be in ANSI (not OEM)
//   OUT:

BOOL PackUniversalUncompress(HWND parent, const wchar_t* command, const TPackReturnCode* errorTable,
                             const wchar_t* initDir, BOOL expandInitDir, CFilesWindow* panel,
                             const BOOL supportLongNames, const wchar_t* archiveFileName,
                             const wchar_t* targetDir, const wchar_t* archiveRoot,
                             SalEnumSelection nextName, void* param, BOOL needANSIListFile)
{
    CALL_STACK_MESSAGE9("PackUniversalUncompress(, %ls, , %ls, %d, , %d, %ls, %ls, %ls, , , %d)",
                        command, initDir, expandInitDir, supportLongNames, archiveFileName,
                        targetDir, archiveRoot, needANSIListFile);

    // Adjust the directory in the archive to the list-file format.
    std::wstring rootPath;
    if (archiveRoot != NULL && *archiveRoot != L'\0')
    {
        if (*archiveRoot == L'\\')
            archiveRoot++;
        if (*archiveRoot != L'\0')
        {
            rootPath = archiveRoot;
            rootPath += L'\\';
        }
    }

    const std::wstring tmpDirName = SalGetTempFileNameW(targetDir, L"PACK", false);
    if (tmpDirName.empty())
    {
        const std::string message = PackApiErrorPresentation("SalGetTempFileName: ", GetLastError());
        return (*PackErrorHandlerPtr)(parent, IDS_PACKERR_GENERAL, message.c_str());
    }

    const std::wstring tmpListName = SalGetTempFileNameW(NULL, L"PACK", true);
    if (tmpListName.empty())
    {
        RemoveTemporaryDirW(tmpDirName.c_str());
        return (*PackErrorHandlerPtr)(parent, IDS_PACKERR_GENERAL, "Unable to create a temporary list file for the packer.");
    }

    // The list file is an external byte protocol. Its encoding follows the packer's
    // own command line, with the historical OEM/ANSI setting as fallback.
    const sally::pack::EListFileEncoding listEncoding =
        sally::pack::ListFileEncodingFromCommandLine(
            command, needANSIListFile ? sally::pack::EListFileEncoding::Ansi
                                      : sally::pack::EListFileEncoding::Oem);
    FILE* listFile = _wfopen(tmpListName.c_str(), L"wb");
    if (listFile == NULL)
    {
        RemoveTemporaryDirW(tmpDirName.c_str());
        gFileSystem->DeleteFile(tmpListName.c_str());
        return (*PackErrorHandlerPtr)(parent, IDS_PACKERR_FILE);
    }

    const std::string listBom = sally::pack::ListFileBom(listEncoding);
    if (!listBom.empty() &&
        fwrite(listBom.data(), 1, listBom.length(), listFile) != listBom.length())
    {
        fclose(listFile);
        gFileSystem->DeleteFile(tmpListName.c_str());
        RemoveTemporaryDirW(tmpDirName.c_str());
        return (*PackErrorHandlerPtr)(parent, IDS_PACKERR_FILE);
    }

    BOOL isDir;
    CQuadWord size;
    const wchar_t* name;
    CQuadWord totalSize(0, 0);
    int errorOccured = SALENUM_SUCCESS;

    while ((name = nextName(parent, 1, &isDir, &size, NULL, param, &errorOccured)) != NULL)
    {
        totalSize += size;
        if (!isDir)
        {
            std::string listEntry;
            if (!sally::pack::TryEncodeListFileEntry(listEncoding, rootPath + name, listEntry))
            {
                fclose(listFile);
                gFileSystem->DeleteFile(tmpListName.c_str());
                RemoveTemporaryDirW(tmpDirName.c_str());
                return (*PackErrorHandlerPtr)(
                    parent, IDS_PACKERR_GENERAL,
                    "A selected archive name cannot be represented exactly in the configured "
                    "list-file encoding. Extraction was stopped to avoid treating a replacement "
                    "character as a wildcard.");
            }
            if (fwrite(listEntry.data(), 1, listEntry.length(), listFile) != listEntry.length())
            {
                fclose(listFile);
                gFileSystem->DeleteFile(tmpListName.c_str());
                RemoveTemporaryDirW(tmpDirName.c_str());
                return (*PackErrorHandlerPtr)(parent, IDS_PACKERR_FILE);
            }
        }
    }
    if (fclose(listFile) != 0)
    {
        gFileSystem->DeleteFile(tmpListName.c_str());
        RemoveTemporaryDirW(tmpDirName.c_str());
        return (*PackErrorHandlerPtr)(parent, IDS_PACKERR_FILE);
    }

    if (errorOccured == SALENUM_CANCEL ||
        !TestFreeSpace(parent, tmpDirName.c_str(), totalSize, LoadStrW(IDS_PACKERR_TITLE)))
    {
        gFileSystem->DeleteFile(tmpListName.c_str());
        RemoveTemporaryDirW(tmpDirName.c_str());
        return FALSE;
    }

    std::wstring cmdLine;
    if (!PackExpandCmdLine(archiveFileName, tmpDirName.c_str(), tmpListName.c_str(), NULL,
                           command, cmdLine, NULL))
    {
        gFileSystem->DeleteFile(tmpListName.c_str());
        RemoveTemporaryDirW(tmpDirName.c_str());
        return (*PackErrorHandlerPtr)(parent, IDS_PACKERR_CMDLNERR);
    }

    if (sally::pack::ShouldRejectLegacyCommandLine(supportLongNames, cmdLine.length(), true))
    {
        gFileSystem->DeleteFile(tmpListName.c_str());
        RemoveTemporaryDirW(tmpDirName.c_str());
        const std::string commandPresentation = PackErrorPresentation(cmdLine.c_str());
        return (*PackErrorHandlerPtr)(parent, IDS_PACKERR_CMDLNLEN, commandPresentation.c_str());
    }

    std::wstring currentDir;
    if (!expandInitDir)
        currentDir = initDir != NULL ? initDir : L"";
    else
    {
        if (!PackExpandInitDir(archiveFileName, NULL, tmpDirName.c_str(), initDir,
                               currentDir))
        {
            gFileSystem->DeleteFile(tmpListName.c_str());
            RemoveTemporaryDirW(tmpDirName.c_str());
            return (*PackErrorHandlerPtr)(parent, IDS_PACKERR_IDIRERR);
        }
    }

    if (!PackExecute(NULL, cmdLine, currentDir, errorTable))
    {
        gFileSystem->DeleteFile(tmpListName.c_str());
        RemoveTemporaryDirW(tmpDirName.c_str());
        return FALSE; // the error message has already been shown
    }
    gFileSystem->DeleteFile(tmpListName.c_str());

    std::wstring srcDir = tmpDirName;
    if (!rootPath.empty())
    {
        // locate the extracted subdirectory path - names of subdirectories may not match
        // because of the Czech characters and long names :-(
        const wchar_t* r = rootPath.c_str();
        WIN32_FIND_DATAW foundFile;
        auto reportFindError = [&](const char* api, DWORD error) -> BOOL
        {
            const std::string message = PackApiErrorPresentation(api, error);
            RemoveTemporaryDirW(tmpDirName.c_str());
            return (*PackErrorHandlerPtr)(parent, IDS_PACKERR_GENERAL, message.c_str());
        };
        while (1)
        {
            if (*r == 0)
                break;
            while (*r != L'\0' && *r != L'\\')
                r++; // skip one level in the original rootPath
            while (*r == L'\\')
                r++; // skip the backslash in the original rootPath

            HANDLE found = SalFindFirstFileHW((srcDir + L"\\*").c_str(), &foundFile);
            if (found == INVALID_HANDLE_VALUE)
                return reportFindError("FindFirstFile: ", GetLastError());
            while (foundFile.cFileName[0] == 0 ||
                   wcscmp(foundFile.cFileName, L".") == 0 || // we ignore "." and ".."
                   wcscmp(foundFile.cFileName, L"..") == 0)
            {
                if (!SalLPFindNextFile(found, &foundFile))
                {
                    const DWORD error = GetLastError();
                    SalLPFindClose(found);
                    return reportFindError("FindNextFile: ", error);
                }
            }
            SalLPFindClose(found);

            if (foundFile.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            {
                srcDir += L"\\";
                srcDir += foundFile.cFileName;
            }
            else
            {
                TRACE_E("Unexpected error in PackUniversalUncompress().");
                RemoveTemporaryDirW(tmpDirName.c_str());
                return FALSE;
            }
        }
    }
    if (!panel->MoveFiles(srcDir.c_str(), targetDir, tmpDirName.c_str(), archiveFileName))
    {
        RemoveTemporaryDirW(tmpDirName.c_str());
        return (*PackErrorHandlerPtr)(parent, IDS_PACKERR_MOVE);
    }

    RemoveTemporaryDirW(tmpDirName.c_str());
    return TRUE;
}

//
// ****************************************************************************
// const wchar_t * WINAPI PackEnumMask(HWND parent, int enumFiles, BOOL *isDir, CQuadWord *size,
//                                     const CFileData **fileData, void *param, int *errorOccured)
//
//   Callback function for enumerating given masks
//
//   RET: Returns the mask currently processed or NULL when it is done
//   IN:  enumFiles is ignored
//        fileData is ignored (only initialized to NULL)
//        param is a pointer to a string of file masks separated by semicolon
//   OUT: isDir is always FALSE
//        size is always 0
//        the string of masks separated by semicolon is modified (";"->"\0" when separating masks, ";;"->";" with the trailing ";" removed)

const wchar_t* WINAPI PackEnumMask(HWND parent, int enumFiles, BOOL* isDir, CQuadWord* size,
                                   const CFileData** fileData, void* param, int* errorOccured)
{
    CALL_STACK_MESSAGE2("PackEnumMask(%d, , ,)", enumFiles);
    if (errorOccured != NULL)
        *errorOccured = SALENUM_SUCCESS;
    // set unused variables
    if (isDir != NULL)
        *isDir = FALSE;
    if (size != NULL)
        *size = CQuadWord(0, 0);
    if (fileData != NULL)
        *fileData = NULL;

    // if there are no more masks return NULL - finished
    if (param == NULL)
        return NULL;
    return sally::pack::NextMaskFromEnd(*static_cast<wchar_t**>(param));
}

//
// ****************************************************************************
// BOOL PackUnpackOneFile(CFilesWindow *panel, const wchar_t *archiveFileName,
//                        CPluginDataInterfaceAbstract *pluginData, const wchar_t *nameInArchive,
//                        CFileData *fileData, const wchar_t *targetDir, const wchar_t *newFileName,
//                        BOOL *renamingNotSupported)
//
//   Function for extracting a single file from an archive (for the viewer).
//
//   RET: returns TRUE on success, FALSE on error
//        on error the callback function *PackErrorHandlerPtr is called
//   IN:  panel is the Salamander file panel
//        archiveFileName is the name of the archive from which we extract
//        nameInArchive is the name of the file we extract
//        fileData is a pointer to the CFileData structure of the extracted file
//        targetDir is the path where the file should be extracted
//        newFileName (if not NULL) is the new name of the extracted file (during extraction, the file
//          must be renamed from its original name to this new one)
//        renamingNotSupported (only if newFileName is not NULL) - set TRUE if the plugin
//          does not support renaming during extraction, Salamander will show an error
//   OUT:

BOOL PackUnpackOneFile(CFilesWindow* panel, const wchar_t* archiveFileName,
                       CPluginDataInterfaceAbstract* pluginData, const wchar_t* nameInArchive,
                       CFileData* fileData, const wchar_t* targetDir, const wchar_t* newFileName,
                       BOOL* renamingNotSupported)
{
    CALL_STACK_MESSAGE5("PackUnpackOneFile(, %ls, , %ls, , %ls, %ls, )",
                        archiveFileName, nameInArchive, targetDir, newFileName);

    // find the correct one according to the table
    int format = PackerFormatConfig.PackIsArchive(archiveFileName);
    // No supported archive found - error
    if (format == 0)
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_ARCNAME_UNSUP);

    format--;
    int index = PackerFormatConfig.GetUnpackerIndex(format);

    // Is this not internal processing (DLL)?
    if (index < 0)
    {
        CPluginData* plugin = Plugins.Get(-index - 1);
        if (plugin == NULL || !plugin->SupportPanelView)
        {
            return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_ARCNAME_UNSUP);
        }
        return plugin->UnpackOneFile(panel, archiveFileName, pluginData, nameInArchive,
                                     fileData, targetDir, newFileName, renamingNotSupported);
    }

    if (newFileName != NULL) // external archivers do not support renaming yet (we did not even check if they can)
    {
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_INVALIDNAME);
    }

    //
    // Create a temporary directory into which we unpack the file
    //

    const std::wstring tmpDirName = SalGetTempFileNameW(targetDir, L"PACK", false);
    if (tmpDirName.empty())
    {
        const std::string message = PackApiErrorPresentation("SalGetTempFileName: ", GetLastError());
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_GENERAL, message.c_str());
    }

    //
    // Now we will run an external program to unpack
    //
    const SPackBrowseTable* browseTable = ArchiverConfig.GetUnpackerConfigTable(index);

    // build the command line
    std::wstring cmdLine;
    if (!PackExpandCmdLine(archiveFileName, tmpDirName.c_str(), NULL, nameInArchive,
                           browseTable->ExtractCommand, cmdLine, NULL))
    {
        RemoveTemporaryDirW(tmpDirName.c_str());
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_CMDLNERR);
    }

    // check whether the command line is too long
    if (sally::pack::ShouldRejectLegacyCommandLine(browseTable->SupportLongNames, cmdLine.length(), false))
    {
        RemoveTemporaryDirW(tmpDirName.c_str());
        const std::string commandPresentation = PackErrorPresentation(cmdLine.c_str());
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_CMDLNLEN, commandPresentation.c_str());
    }

    // build the current directory
    std::wstring currentDir;
    if (!PackExpandInitDir(archiveFileName, NULL, tmpDirName.c_str(), browseTable->ExtractInitDir,
                           currentDir))
    {
        RemoveTemporaryDirW(tmpDirName.c_str());
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_IDIRERR);
    }

    // and run the external program
    if (!PackExecute(NULL, cmdLine, currentDir, browseTable->ErrorTable))
    {
        RemoveTemporaryDirW(tmpDirName.c_str());
        return FALSE; // the error message has already been shown
    }

    // find the extracted file - the name may not match due to the Czech characters and long names :-(
    const std::wstring extractedFile = tmpDirName + L"\\*";
    WIN32_FIND_DATAW foundFile;
    HANDLE found = SalFindFirstFileHW(extractedFile.c_str(), &foundFile);
    if (found == INVALID_HANDLE_VALUE)
    {
        const std::string message = PackApiErrorPresentation("FindFirstFile: ", GetLastError());
        RemoveTemporaryDirW(tmpDirName.c_str());
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_GENERAL, message.c_str());
    }
    while (foundFile.cFileName[0] == 0 ||
           wcscmp(foundFile.cFileName, L".") == 0 || wcscmp(foundFile.cFileName, L"..") == 0)
    {
        if (!SalLPFindNextFile(found, &foundFile))
        {
            const std::string message = PackApiErrorPresentation("FindNextFile: ", GetLastError());
            SalLPFindClose(found);
            RemoveTemporaryDirW(tmpDirName.c_str());
            return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_GENERAL, message.c_str());
        }
    }
    SalLPFindClose(found);

    // and finally move it where it belongs
    const std::wstring srcName = tmpDirName + L"\\" + foundFile.cFileName;
    const wchar_t* onlyName = wcsrchr(nameInArchive, L'\\');
    if (onlyName == NULL)
        onlyName = nameInArchive;
    const std::wstring destName = std::wstring(targetDir) + L"\\" + onlyName;
    if (!SalMoveFile(srcName.c_str(), destName.c_str()))
    {
        const std::string message = PackApiErrorPresentation("MoveFile: ", GetLastError());
        RemoveTemporaryDirW(tmpDirName.c_str());
        return (*PackErrorHandlerPtr)(NULL, IDS_PACKERR_GENERAL, message.c_str());
    }

    // and clean up
    RemoveTemporaryDirW(tmpDirName.c_str());
    return TRUE;
}
