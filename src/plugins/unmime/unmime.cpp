// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "common/SalLanguageUi.h"
#include "plugindarkmode.h"
#include "SallyUrls.h"
#include <string>

#include "unmime.rh"
#include "unmime.rh2"
#include "lang/lang.rh"
#include "parser.h"
#include "decoder.h"
#include "unmime.h"
#include "unmime_text.h"

// ****************************************************************************

HINSTANCE DLLInstance = NULL; // handle to the SPL - language-independent resources
HINSTANCE HLanguage = NULL;   // handle to the module with language-dependent resources (this DLL)

// plugin interface object whose methods are called from Salamander
CPluginInterface PluginInterface;
// part of the CPluginInterface for the archiver
CPluginInterfaceForArchiver InterfaceForArchiver;
// general Salamander interface - valid from startup until the plugin is unloaded
CSalamanderGeneralAbstract* SalamanderGeneral = NULL;
// interface for convenient work with files
CSalamanderSafeFileAbstract* SalamanderSafeFile = NULL;
// interface providing modified Windows controls used in Salamander
CSalamanderGUIAbstract* SalamanderGUI = NULL;
// variable definition for "dbg.h"
CSalamanderDebugAbstract* SalamanderDebug = NULL;
// PluginDataInterface
CPluginDataInterface PluginDataInterface;

// configuration
SGlobals G;

// registry key names
const wchar_t* KEY_LISTMAILHEADERS = L"List Mail Headers";
const wchar_t* KEY_LISTMESSAGEBODIES = L"List Message Bodies";
const wchar_t* KEY_APPENDCHARSET = L"Append Charset";
const wchar_t* KEY_LISTATTACHMENTS = L"List Attachments";
const wchar_t* KEY_DONTSHOWANYMORE = L"DontShowAnymore";

// ConfigVersion: 0 - default (before any configuration is loaded),
//                1 - version with configuration in the registry (used before, only without a configuration number)
//                2 - version after introducing the configuration number + yEnc
//                3 - Added support for CNM (Mercury + Pegasus Mail (PMail))

int ConfigVersion = 0;
#define CURRENT_CONFIG_VERSION 3
const wchar_t* CONFIG_VERSION = L"Version";

// ****************************************************************************

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved)
{
    if (fdwReason == DLL_PROCESS_ATTACH)
        DLLInstance = hinstDLL;
    return TRUE; // DLL can be loaded
}

// Wide. SalamanderGeneral->LoadStr has returned WCHAR* since the v108
// ABI break; this went through LoadStrNarrow and was widened again at every call site.
std::wstring LangStr(int resID)
{
    return SPLLoadStrOwned(SalamanderGeneral, HLanguage, resID);
}

//****************************************************************************

int WINAPI SalamanderPluginGetReqVer()
{
    return LAST_VERSION_OF_SALAMANDER;
}

// ****************************************************************************

CPluginInterfaceAbstract* WINAPI SalamanderPluginEntry(CSalamanderPluginEntryAbstract* salamander)
{
    // set SalamanderDebug for "dbg.h"
    SalamanderDebug = salamander->GetSalamanderDebug();

    CALL_STACK_MESSAGE1("SalamanderPluginEntry()");

    // this plugin is built for the current version of Salamander and newer - perform a check
    if (salamander->GetVersion() < LAST_VERSION_OF_SALAMANDER)
    { // reject older versions
        // wide: same call-site-local widen shape used throughout this backlog
        // (205-224).
        MessageBoxW(salamander->GetParentWindow(),
                    _CRT_WIDE(REQUIRE_LAST_VERSION_OF_SALAMANDER),
                    L"UnMIME" /* neprekladat! */, MB_OK | MB_ICONERROR);
        return NULL;
    }

    // the plugin's resources (every language) are in its own DLL
    HLanguage = DLLInstance;

    // obtain the general Salamander interface
    SalamanderGeneral = salamander->GetSalamanderGeneral();
    SalamanderSafeFile = salamander->GetSalamanderSafeFile();
    SalamanderGUI = salamander->GetSalamanderGUI();

    // set the basic information about the plugin
    salamander->SetBasicPluginData(LangStr(IDS_PLUGINNAME).c_str(),
                                   FUNCTION_PANELARCHIVERVIEW | FUNCTION_CUSTOMARCHIVERUNPACK |
                                       FUNCTION_CONFIGURATION | FUNCTION_LOADSAVECONFIGURATION,
                                   _CRT_WIDE(VERSINFO_VERSION_NO_PLATFORM),
                                   _CRT_WIDE(VERSINFO_COPYRIGHT),
                                   LangStr(IDS_PLUGIN_DESCRIPTION).c_str(),
                                   L"UnMIME" /* neprekladat! */, L"eml;b64;uue;xxe;hqx;ntx;cnm");

    salamander->SetPluginHomePageURL(Sally::Urls::Website);

    return &PluginInterface;
}

// ****************************************************************************
//
// CPluginInterface
//

void CPluginInterface::About(HWND parent)
{
    const std::wstring text = SPLFormatStringOwned(
        L"%ls %ls\n\n%ls\n\n%ls", LangStr(IDS_PLUGINNAME).c_str(),
        _CRT_WIDE(VERSINFO_VERSION), _CRT_WIDE(VERSINFO_COPYRIGHT),
        LangStr(IDS_PLUGIN_DESCRIPTION).c_str());
    SalamanderGeneral->SalMessageBox(parent, text.c_str(), LangStr(IDS_ABOUT_TITLE).c_str(), MB_OK | MB_ICONINFORMATION);
}

void CPluginInterface::LoadConfiguration(HWND parent, HKEY regKey, CSalamanderRegistryAbstract* registry)
{
    CALL_STACK_MESSAGE1("CPluginInterface::LoadConfiguration(, ,)");
    G.bListMailHeaders = FALSE; // default
    G.bListMessageBodies = TRUE;
    G.bAppendCharset = TRUE;
    G.bListAttachments = TRUE;
    G.nDontShowAnymore = 0;
    if (regKey != NULL) // load from the registry
    {
        if (!registry->GetValue(regKey, CONFIG_VERSION, REG_DWORD, &ConfigVersion, sizeof(DWORD)))
        {
            ConfigVersion = 1; // version with configuration in the registry (used before, only without a configuration number)
        }
        registry->GetValue(regKey, KEY_LISTMAILHEADERS, REG_DWORD, &G.bListMailHeaders, sizeof(DWORD));
        registry->GetValue(regKey, KEY_LISTMESSAGEBODIES, REG_DWORD, &G.bListMessageBodies, sizeof(DWORD));
        registry->GetValue(regKey, KEY_APPENDCHARSET, REG_DWORD, &G.bAppendCharset, sizeof(DWORD));
        registry->GetValue(regKey, KEY_LISTATTACHMENTS, REG_DWORD, &G.bListAttachments, sizeof(DWORD));
        registry->GetValue(regKey, KEY_DONTSHOWANYMORE, REG_DWORD, &G.nDontShowAnymore, sizeof(DWORD));
    }
}

void CPluginInterface::SaveConfiguration(HWND parent, HKEY regKey, CSalamanderRegistryAbstract* registry)
{
    CALL_STACK_MESSAGE1("CPluginInterface::SaveConfiguration(, ,)");
    DWORD v = CURRENT_CONFIG_VERSION;
    registry->SetValue(regKey, CONFIG_VERSION, REG_DWORD, &v, sizeof(DWORD));
    registry->SetValue(regKey, KEY_LISTMAILHEADERS, REG_DWORD, &G.bListMailHeaders, sizeof(DWORD));
    registry->SetValue(regKey, KEY_LISTMESSAGEBODIES, REG_DWORD, &G.bListMessageBodies, sizeof(DWORD));
    registry->SetValue(regKey, KEY_APPENDCHARSET, REG_DWORD, &G.bAppendCharset, sizeof(DWORD));
    registry->SetValue(regKey, KEY_LISTATTACHMENTS, REG_DWORD, &G.bListAttachments, sizeof(DWORD));
    registry->SetValue(regKey, KEY_DONTSHOWANYMORE, REG_DWORD, &G.nDontShowAnymore, sizeof(DWORD));
}

INT_PTR CALLBACK DlgProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
        SalamanderGUI->ArrangeHorizontalLines(hWnd);
        CheckDlgButton(hWnd, IDC_CHECK_HEADERS, G.bListMailHeaders ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(hWnd, IDC_CHECK_BODIES, G.bListMessageBodies ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(hWnd, IDC_CHECK_APPEND, G.bAppendCharset ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(hWnd, IDC_CHECK_ATTACHMENTS, G.bListAttachments ? BST_CHECKED : BST_UNCHECKED);
        SendMessage(hWnd, WM_COMMAND, IDC_CHECK_BODIES, 0);
        PluginDarkMode_ApplyDialogTheme(hWnd);
        return TRUE;

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDOK:
            G.bListMailHeaders = IsDlgButtonChecked(hWnd, IDC_CHECK_HEADERS) == BST_CHECKED;
            G.bListMessageBodies = IsDlgButtonChecked(hWnd, IDC_CHECK_BODIES) == BST_CHECKED;
            G.bAppendCharset = IsDlgButtonChecked(hWnd, IDC_CHECK_APPEND) == BST_CHECKED;
            G.bListAttachments = IsDlgButtonChecked(hWnd, IDC_CHECK_ATTACHMENTS) == BST_CHECKED;
            // FALL THROUGH
        case IDCANCEL:
            EndDialog(hWnd, 0);
            return TRUE;

        case IDC_CHECK_BODIES:
            EnableWindow(GetDlgItem(hWnd, IDC_CHECK_APPEND), IsDlgButtonChecked(hWnd,
                                                                                IDC_CHECK_BODIES) == BST_CHECKED);
            return TRUE;
        }
        return TRUE;
    }
    return FALSE;
}

void CPluginInterface::Configuration(HWND parent)
{
    SalDialogBoxParam(HLanguage, IDD_CONFIG, parent, DlgProc, 0);
}

void CPluginInterface::Connect(HWND parent, CSalamanderConnectAbstract* salamander)
{
    CALL_STACK_MESSAGE1("CPluginInterface::Connect(,)");

    // base section:
    salamander->AddCustomUnpacker(L"UnMIME (Plugin)", L"*.eml;*.b64;*.uue;*.xxe;*.hqx;*.ntx;*.cnm",
                                  ConfigVersion < 3);
    salamander->AddPanelArchiver(L"eml;b64;uue;xxe;hqx;ntx;cnm", FALSE, FALSE);

    // upgrade section:
    if (ConfigVersion < 2) // version after introducing the configuration number + yEnc
    {
        salamander->AddPanelArchiver(L"ntx", FALSE, TRUE); // add the "ntx" extension
    }
    if (ConfigVersion < 3) // cnm: file format used by Mercury & PMail emailing system
    {
        salamander->AddPanelArchiver(L"cnm", FALSE, TRUE); // add the "cnm" extension
    }
}

CPluginInterfaceForArchiverAbstract*
CPluginInterface::GetInterfaceForArchiver()
{
    return &InterfaceForArchiver;
}

// ****************************************************************************
//
// CPluginInterfaceForArchiver
//

static void ShowBadBlockMessage(CStartMarker* m, BOOL bDontShow[][2])
{
    int e = (m->iEncoding == ENCODING_BINHEX) ? 0 : 1;
    if (!bDontShow[e][m->iBadBlock - 1])
    {
        const std::wstring text = SPLFormatStringOwned(
            LangStr((m->iBadBlock == BADBLOCK_DAMAGED) ? IDS_BADBLOCK_DAMAGED : IDS_BADBLOCK_CRC).c_str(),
            e ? L"yEncode" : L"BinHex");
        SalamanderGeneral->ShowMessageBox(text.c_str(), LangStr(IDS_PLUGINNAME).c_str(), MSGBOX_INFO);
        bDontShow[e][m->iBadBlock - 1] = TRUE;
    }
}

BOOL CPluginInterfaceForArchiver::ListArchive(CSalamanderForOperationsAbstract* salamander, const wchar_t* fileName,
                                              CSalamanderDirectoryAbstract* dir,
                                              CPluginDataInterfaceAbstract*& pluginData)
{
    CALL_STACK_MESSAGE2("CPluginInterfaceForArchiver::ListArchive(, %ls, ,)", fileName);
    pluginData = &PluginDataInterface;

    // allocate ArchiveData - it will hold data about the contents of the "archive"
    CArchiveData* ArchiveData = new CArchiveData;
    ArchiveData->RefCount = 0;

    // get the filetime of the "archive" - files inside will have the same time
    HANDLE hFile = gFileSystem->CreateFile(fileName, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (hFile != INVALID_HANDLE_VALUE)
    {
        gFileSystem->GetHandleFileTime(hFile, NULL, NULL, &ArchiveData->ft);
        gFileSystem->CloseFileHandle(hFile);
    }

    // analyze the file
    if (!ParseMailFile(fileName, &ArchiveData->ParserOutput, G.bAppendCharset))
    {
        delete ArchiveData;
        if (iErrorStr != -1)
            SalamanderGeneral->ShowMessageBox(LangStr(iErrorStr).c_str(), LangStr(IDS_PLUGINNAME).c_str(), MSGBOX_ERROR);
        return FALSE;
    }

    CFileData fd;
    int ret = TRUE;
    BOOL bDontShow[2][2] = {{0, 0}, {0, 0}}, bDontShowAgainUnknown = FALSE;
    // list the files that were found
    int i;
    for (i = 0; i < ArchiveData->ParserOutput.Markers.Count; i++)
    {
        if (ArchiveData->ParserOutput.Markers[i]->iMarkerType == MARKER_START)
        {
            CStartMarker* m = (CStartMarker*)ArchiveData->ParserOutput.Markers[i];
            if (m->bEmpty)
                continue;
            if (m->iBadBlock)
            {
                ShowBadBlockMessage(m, bDontShow);
                continue;
            }
            if (m->iEncoding != ENCODING_UNKNOWN)
            {
                if ((m->iBlockType == BLOCK_MAINHEADER && G.bListMailHeaders) ||
                    (m->iBlockType == BLOCK_BODY && !m->bAttachment && G.bListMessageBodies) ||
                    (m->iBlockType == BLOCK_BODY && m->bAttachment && G.bListAttachments))
                {
                    ZeroMemory(&fd, sizeof(fd));

                    // must allocate using SalamanderGeneral: see CFileData in spl-com.h
                    std::wstring decodedName;
                    if (!DecodeUnmimeNameBytes(m->cFileName, decodedName))
                    {
                        SalamanderGeneral->ShowMessageBox(LangStr(IDS_LIST).c_str(), LangStr(IDS_PLUGINNAME).c_str(), MSGBOX_ERROR);
                        ret = FALSE;
                        break;
                    }
                    fd.Name = SalamanderGeneral->DupStr(decodedName.c_str());
                    if (fd.Name == NULL)
                    {
                        SalamanderGeneral->ShowMessageBox(LangStr(IDS_LOWMEM).c_str(), LangStr(IDS_PLUGINNAME).c_str(), MSGBOX_ERROR);
                        ret = FALSE;
                        break;
                    }
                    fd.NameLen = static_cast<int>(wcslen(fd.Name));
                    fd.Ext = wcsrchr(fd.Name, L'.');
                    if (fd.Ext != NULL)
                        fd.Ext++; // ".cvspass" is an extension in Windows
                    else
                        fd.Ext = fd.Name + fd.NameLen;
                    fd.Size = CQuadWord(m->iSize, 0);
                    fd.Attr = FILE_ATTRIBUTE_NORMAL;
                    fd.Hidden = 0;
                    fd.PluginData = (DWORD_PTR)ArchiveData;
                    fd.LastWrite = ArchiveData->ft;
                    fd.DosName = NULL;
                    fd.IsLink = SalamanderGeneral->IsFileLink(fd.Ext);
                    fd.IsOffline = 0;
                    if (!dir->AddFile(L"", fd, NULL))
                    {
                        SalamanderGeneral->Free(fd.Name);
                        SalamanderGeneral->ShowMessageBox(LangStr(IDS_LIST).c_str(), LangStr(IDS_PLUGINNAME).c_str(), MSGBOX_ERROR);
                        ret = FALSE;
                        break;
                    }
                    ArchiveData->RefCount++;
                }
            }
            else if (!bDontShowAgainUnknown)
            {
                SalamanderGeneral->ShowMessageBox(LangStr(IDS_UNKNOWN).c_str(), LangStr(IDS_PLUGINNAME).c_str(), MSGBOX_INFO);
                bDontShowAgainUnknown = TRUE;
            }
        }
    }

    if (!ArchiveData->RefCount)
        delete ArchiveData;
    return ret;
}

BOOL CPluginInterfaceForArchiver::UnpackOneFile(CSalamanderForOperationsAbstract* salamander,
                                                const wchar_t* fileName, CPluginDataInterfaceAbstract* pluginData,
                                                const wchar_t* nameInArchive, const CFileData* fileData,
                                                const wchar_t* targetDir, const wchar_t* newFileName,
                                                BOOL* renamingNotSupported)
{
    CALL_STACK_MESSAGE4("CPluginInterfaceForArchiver::UnpackOneFile(, %ls, , %ls, , %ls, ,)", fileName,
                        nameInArchive, targetDir);

    if (newFileName != NULL)
    {
        *renamingNotSupported = TRUE;
        return FALSE;
    }

    CArchiveData* pAD = (CArchiveData*)fileData->PluginData;
    pAD->ParserOutput.UnselectAll();
    pAD->ParserOutput.SelectBlock(nameInArchive);
    if (!DecodeSelectedBlocks(fileName, &pAD->ParserOutput, targetDir, &pAD->ft,
                              NULL, CQuadWord(0, 0), NULL, TRUE))
    {
        if (iErrorStr != -1)
            SalamanderGeneral->ShowMessageBox(LangStr(iErrorStr).c_str(), LangStr(IDS_PLUGINNAME).c_str(), MSGBOX_ERROR);
        return FALSE;
    }
    return TRUE;
}

BOOL CPluginInterfaceForArchiver::UnpackArchive(CSalamanderForOperationsAbstract* Salamander, const wchar_t* fileName,
                                                CPluginDataInterfaceAbstract* pluginData, const wchar_t* targetDir,
                                                const wchar_t* archiveRoot, SalEnumSelection next, void* nextParam)
{
    CALL_STACK_MESSAGE4("CPluginInterfaceForArchiver::UnpackArchive(, %ls, , %ls, %ls, ,)", fileName, targetDir, archiveRoot);

    const wchar_t* nextName;
    BOOL isDir;
    CQuadWord size, totalSize(0, 0);
    const CFileData* fileData;
    CArchiveData* pAD = NULL;
    // select the requested files
    while ((nextName = next(NULL, 0, &isDir, &size, &fileData, nextParam, NULL)) != NULL)
    {
        if (pAD == NULL)
        {
            pAD = (CArchiveData*)fileData->PluginData;
            pAD->ParserOutput.UnselectAll();
        }
        pAD->ParserOutput.SelectBlock(nextName);
        totalSize += size;
    }
    // check for free space
    if (!SalamanderGeneral->TestFreeSpace(SalamanderGeneral->GetMsgBoxParent(), targetDir, totalSize, LangStr(IDS_PLUGINNAME).c_str()))
        return FALSE;
    // openprogressdialog
    const std::wstring title = SPLFormatStringOwned(LangStr(IDS_EXTRTITLE).c_str(), SalamanderGeneral->SalPathFindFileName(fileName));
    Salamander->OpenProgressDialog(title.c_str(), TRUE, NULL, FALSE);
    // extraction
    int ret = TRUE;
    BOOL bAborted;
    if (!DecodeSelectedBlocks(fileName, &pAD->ParserOutput, targetDir,
                              &pAD->ft, Salamander, totalSize, &bAborted) &&
        !bAborted)
    {
        if (iErrorStr != -1)
            SalamanderGeneral->ShowMessageBox(LangStr(iErrorStr).c_str(), LangStr(IDS_PLUGINNAME).c_str(), MSGBOX_ERROR);
        ret = FALSE;
    }
    if (bAborted)
        ret = FALSE;

    Salamander->CloseProgressDialog();
    return ret;
}

BOOL CPluginInterfaceForArchiver::UnpackWholeArchive(CSalamanderForOperationsAbstract* Salamander, const wchar_t* fileName,
                                                     const wchar_t* mask, const wchar_t* targetDir, BOOL delArchiveWhenDone,
                                                     CDynamicString* archiveVolumes)
{
    CALL_STACK_MESSAGE5("CPluginInterfaceForArchiver::UnpackWholeArchive(, %ls, %ls, %ls, %d,)",
                        fileName, mask, targetDir, delArchiveWhenDone);
    std::vector<std::wstring> masks;
    for (const std::wstring& item : SplitUnmimeMasks(mask))
    {
        std::wstring prepared;
        if (!SPLPrepareMaskOwned(SalamanderGeneral, item.c_str(), prepared))
            return FALSE;
        masks.push_back(std::move(prepared));
    }
    CArchiveData ArchiveData;
    // get the filetime of the "archive" - files inside will have the same time
    HANDLE hFile = gFileSystem->CreateFile(fileName, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (hFile != INVALID_HANDLE_VALUE)
    {
        gFileSystem->GetHandleFileTime(hFile, NULL, NULL, &ArchiveData.ft);
        gFileSystem->CloseFileHandle(hFile);
    }
    // openprogressdialog
    const std::wstring title = SPLFormatStringOwned(LangStr(IDS_EXTRTITLE).c_str(), SalamanderGeneral->SalPathFindFileName(fileName));
    Salamander->OpenProgressDialog(title.c_str(), TRUE, NULL, FALSE);
    Salamander->ProgressDialogAddText(LangStr(IDS_PARSE).c_str(), FALSE);
    // analyze the file
    if (!ParseMailFile(fileName, &ArchiveData.ParserOutput, G.bAppendCharset))
    {
        if (iErrorStr != -1)
            SalamanderGeneral->ShowMessageBox(LangStr(iErrorStr).c_str(), LangStr(IDS_PLUGINNAME).c_str(), MSGBOX_ERROR);
        Salamander->CloseProgressDialog();
        return FALSE;
    }
    if (delArchiveWhenDone)
        archiveVolumes->Add(fileName, -2);
    // select the files - the same way as when listing
    ArchiveData.ParserOutput.UnselectAll();
    CQuadWord totalSize(0, 0);
    BOOL bDontShow[2][2] = {{0, 0}, {0, 0}};
    int i;
    for (i = 0; i < ArchiveData.ParserOutput.Markers.Count; i++)
    {
        if (ArchiveData.ParserOutput.Markers[i]->iMarkerType == MARKER_START)
        {
            CStartMarker* m = static_cast<CStartMarker*>(ArchiveData.ParserOutput.Markers[i]);
            if (m->bEmpty)
                continue;
            if (m->iBadBlock)
            {
                ShowBadBlockMessage(m, bDontShow);
                continue;
            }
            if (m->iEncoding != ENCODING_UNKNOWN)
            {
                if ((m->iBlockType == BLOCK_MAINHEADER && G.bListMailHeaders) ||
                    (m->iBlockType == BLOCK_BODY && !m->bAttachment && G.bListMessageBodies) ||
                    (m->iBlockType == BLOCK_BODY && m->bAttachment && G.bListAttachments))
                {
                    std::wstring decodedName;
                    if (!DecodeUnmimeNameBytes(m->cFileName, decodedName))
                    {
                        SalamanderGeneral->ShowMessageBox(LangStr(IDS_LOWMEM).c_str(), LangStr(IDS_PLUGINNAME).c_str(), MSGBOX_ERROR);
                        Salamander->CloseProgressDialog();
                        return FALSE;
                    }
                    const BOOL hasExtension = decodedName.find(L'.') != std::wstring::npos;
                    BOOL matches = FALSE;
                    for (const std::wstring& prepared : masks)
                    {
                        if (SalamanderGeneral->AgreeMask(decodedName.c_str(), prepared.c_str(), hasExtension))
                        {
                            matches = TRUE;
                            break;
                        }
                    }
                    if (!matches)
                        continue;
                    m->bSelected = 1;
                    totalSize += CQuadWord(m->iSize, 0);
                }
            }
        }
    }
    // extraction
    int ret = TRUE;
    BOOL bAborted;
    if (!DecodeSelectedBlocks(fileName, &ArchiveData.ParserOutput, targetDir,
                              &ArchiveData.ft, Salamander, totalSize, &bAborted) &&
        !bAborted)
    {
        if (iErrorStr != -1)
            SalamanderGeneral->ShowMessageBox(LangStr(iErrorStr).c_str(), LangStr(IDS_PLUGINNAME).c_str(), MSGBOX_ERROR);
        ret = FALSE;
    }
    if (bAborted)
        ret = FALSE;

    Salamander->CloseProgressDialog();
    return ret;
}

// ****************************************************************************
//
// CPluginDataInterface
//

void CPluginDataInterface::ReleasePluginData(CFileData& file, BOOL isDir)
{
    CALL_STACK_MESSAGE2("CPluginDataInterface::ReleasePluginData(, %d)", isDir);
    CArchiveData* pAD = (CArchiveData*)file.PluginData;
    pAD->RefCount--;
    if (!pAD->RefCount)
        delete pAD;
}

// ****************************************************************************

BOOL Error(int error, ...)
{
    int lastErr = GetLastError();
    CALL_STACK_MESSAGE2("CPluginInterface::Error(%d, )", error);
    va_list arglist;
    va_start(arglist, error);
    std::wstring message = SPLFormatStringOwnedV(LangStr(error).c_str(), arglist);
    va_end(arglist);
    if (lastErr != ERROR_SUCCESS)
    {
        message.push_back(L' ');
        message.append(SPLGetErrorTextOwned(SalamanderGeneral, lastErr));
    }
    SalamanderGeneral->ShowMessageBox(message.c_str(), LangStr(IDS_PLUGINNAME).c_str(), MSGBOX_ERROR);

    return FALSE;
}

void ShowOneTimeMessage(HWND HParent, int msg, BOOL* pChecked)
{
    MSGBOXEX_PARAMS params;
    const std::wstring caption = LangStr(IDS_PLUGINNAME);
    const std::wstring text = LangStr(msg);
    const std::wstring checkBoxText = LangStr(IDS_DONT_SHOW_AGAIN);

    memset(&params, 0, sizeof(params));
    params.HParent = HParent;
    params.Flags = MSGBOXEX_OK | MSGBOXEX_ICONINFORMATION | MSGBOXEX_SILENT;
    params.Caption = caption.c_str();
    params.Text = text.c_str();
    params.CheckBoxText = checkBoxText.c_str();
    params.CheckBoxValue = pChecked;
    SalamanderGeneral->SalMessageBoxEx(&params);
}

BOOL SafeWriteFile(HANDLE hFile, LPVOID lpBuffer, DWORD nBytesToWrite, DWORD* pnBytesWritten, const wchar_t* fileName)
{
    while (!gFileSystem->WriteToHandle(hFile, lpBuffer, nBytesToWrite, pnBytesWritten).success)
    {
        int lastErr = GetLastError();
        const std::wstring error = SPLGetErrorTextOwned(SalamanderGeneral, lastErr);
        if (SalamanderGeneral->DialogError(SalamanderGeneral->GetMsgBoxParent(), BUTTONS_RETRYCANCEL, fileName, error.c_str(),
                                           LangStr(IDS_WRITEERROR).c_str()) != DIALOG_RETRY)
            return FALSE;
    }
    return TRUE;
}
