// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "7zip.h"
#include "7zclient.h"

#include "7zthreads.h"
#include "dialogs.h"
#include "7zip.rh"
#include "7zip.rh2"
#include "lang/lang.rh"

LRESULT Dispatch7ZipProgress(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam, CSalamanderForOperationsAbstract* operations)
{
    if (WM_7ZIP == uMsg)
    {
        if (!operations && (wParam == WM_7ZIP_PROGRESS || wParam == WM_7ZIP_SETTOTAL || wParam == WM_7ZIP_ADDTEXT)) return E_ABORT;
        switch (wParam)
        {
        case WM_7ZIP_PROGRESS:
            if (!operations->ProgressSetSize(*(CQuadWord*)lParam, CQuadWord(-1, -1), TRUE))
            { // Canceled by the user
                operations->ProgressDialogAddText(LangStr(IDS_CANCELING_OPERATION).c_str(), FALSE);
                operations->ProgressEnableCancel(FALSE);
                return E_ABORT;
            }
            return S_OK;

        case WM_7ZIP_SETTOTAL:
            operations->ProgressSetTotalSize(*(CQuadWord*)lParam, CQuadWord(-1, -1));
            return S_OK;

        case WM_7ZIP_ADDTEXT:
            operations->ProgressDialogAddText((wchar_t*)lParam, TRUE); // delayed paint, to avoid slow down by frequent refresh
            return S_OK;

        case WM_7ZIP_CREATEFILE:
        {
            // Ask whether to overwrite existing file
            CCreateFileParams* cfp = (CCreateFileParams*)lParam;

            HANDLE file = SalamanderSafeFile->SafeFileCreate(cfp->FileName, GENERIC_WRITE, FILE_SHARE_READ,
                                                             FILE_ATTRIBUTE_NORMAL, FALSE, hWnd, cfp->Name,
                                                             cfp->FileInfo, cfp->pSilent, TRUE, cfp->pSkip, NULL, 0, NULL, NULL);

            if (file == INVALID_HANDLE_VALUE)
            {
                return 1;
            }
            gFileSystem->CloseFileHandle(file);
            return 0;
        }

        case WM_7ZIP_SHOWMBOXEX:
            // Wide slot. WM_7ZIP_SHOWMBOXEX is this plugin's own private
            // message, so both ends move together and no other component sees the change.
            return SalamanderGeneral->SalMessageBoxEx((MSGBOXEX_PARAMS*)lParam);

        case WM_7ZIP_DIALOGERROR:
        {
            CDialogErrorParams* dep = (CDialogErrorParams*)lParam;

            return SalamanderGeneral->DialogError(hWnd, dep->Flags, dep->FileName,
                                                  dep->Error, LangStr(IDS_PACK_UPDATE_ERROR).c_str());
        }

        case WM_7ZIP_PASSWORD:
        {
            CEnterPasswordDialog dlg(hWnd);
            int res = (int)dlg.Execute();

            if (IDOK == res)
                dlg.TakePassword(*reinterpret_cast<std::wstring*>(lParam));
            return res;
        }
        }

        return 0;
    }

    return DefWindowProcW(hWnd, uMsg, wParam, lParam);
}

namespace
{
struct TaskProgressState
{
    CSalamanderForOperationsAbstract* Operations = nullptr;
    bool Live = true;
};
LRESULT CALLBACK TaskProgress(HWND window, UINT message, WPARAM low, LPARAM high, UINT_PTR, DWORD_PTR value)
{
    const auto& state = *reinterpret_cast<TaskProgressState*>(value);
    if (!state.Live || message != WM_7ZIP) return DefSubclassProc(window, message, low, high);
    return Dispatch7ZipProgress(window, message, low, high, state.Operations);
}
}

//
// worker threads
//

unsigned WINAPI DecompressThreadProcBody(LPVOID lpParameter)
{
    CDecompressParamObject* dpo = (CDecompressParamObject*)lpParameter;

    HRESULT result = (dpo->Archive)->Extract(dpo->FileIndex, dpo->Count, BoolToInt(dpo->Test), dpo->Callback);

    return result;
}

DWORD WINAPI DecompressThreadProc(LPVOID lpParameter)
{
    return SalamanderDebug->CallWithCallStack(DecompressThreadProcBody, lpParameter);
}

namespace
{
std::atomic_bool TaskActive{false};
}
HRESULT LaunchAndDo7ZipTask(CSalamanderForOperationsAbstract* operations, LPTHREAD_START_ROUTINE threadProc,
                           LPVOID args, decltype(&CreateThread) creator)
{
    sally::archive_actions::Call actionCall;
    if (!actionCall) return E_ABORT;
    if (TaskActive.exchange(true)) return E_UNEXPECTED;
    struct TaskScope
    {
        HWND Window = nullptr;
        std::unique_ptr<TaskProgressState> State;
        ~TaskScope()
        {
            if (State) State->Live = false;
            if (Window && IsWindow(Window) && State)
            {
                const auto id = reinterpret_cast<UINT_PTR>(State.get());
                if (!RemoveWindowSubclass(Window, TaskProgress, id))
                {
                    DWORD_PTR retained = 0;
                    if (GetWindowSubclass(Window, TaskProgress, id, &retained) && retained == reinterpret_cast<DWORD_PTR>(State.get()))
                    {
                        // A retained native layer must never use expired operation
                        // state or point into an unmapped provider.
                        sally::plugin_actions::ViewerThreadLifetime::RetainModuleUntilExit();
                        State.release();
                    }
                }
            }
            TaskActive = false;
        }
    } scope;
    if (!operations || !threadProc || !creator) return E_INVALIDARG;
    scope.Window = operations->ProgressGetHWND();
    if (!scope.Window || !IsWindow(scope.Window)) return E_INVALIDARG;
    scope.State = std::make_unique<TaskProgressState>();
    scope.State->Operations = operations;
    SetLastError(ERROR_SUCCESS);
    if (!SetWindowSubclass(scope.Window, TaskProgress, reinterpret_cast<UINT_PTR>(scope.State.get()), reinterpret_cast<DWORD_PTR>(scope.State.get())))
    {
        const DWORD error = GetLastError();
        return HRESULT_FROM_WIN32(error ? error : ERROR_GEN_FAILURE);
    }
    DWORD threadId;
    HANDLE hThread;

    SetLastError(ERROR_SUCCESS);
    hThread = creator(NULL, 0, threadProc, args, 0, &threadId);

    if (!hThread)
    {
        const DWORD error = GetLastError();
        return HRESULT_FROM_WIN32(error ? error : ERROR_GEN_FAILURE);
    }

    for (;;)
    {
        if (WAIT_OBJECT_0 == MsgWaitForMultipleObjects(1, &hThread, FALSE, INFINITE, QS_ALLEVENTS | QS_SENDMESSAGE))
        {
            // Thread exited
            DWORD exitCode;

            SalGetExitCodeThread(hThread, &exitCode);
            SalCloseThread(hThread);
            return exitCode; // Our thread body func returns HRESULT
        }

        MSG msg;
        while (PeekMessageW(&msg, SalamanderGeneral->GetMainWindowHWND(), 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    return S_OK;
}

HRESULT DoDecompress(CSalamanderForOperationsAbstract* salamander, CDecompressParamObject* dpo)
{
    HRESULT result = LaunchAndDo7ZipTask(salamander, DecompressThreadProc, dpo);

    if (result == E_STOPEXTRACTION)
    {
        result = S_OK;
    }
    if ((result != E_ABORT) && (result != S_OK))
    {
        int label = dpo->Test ? IDS_TEST_ERROR : IDS_UNPACK_ERROR;

        if (FAILED(result) && ((FACILITY_WIN32 << 16) == (result & 0x7FFF0000)))
        {
            // LastError error encoded into HRESULT
            // There is something strange: E_OUTOFMEMORY as 0x8007000EL prints as "Not enough storage is available to complete this operation"
            // even when not truncated to 16 bits while 0x80000002L prints as "Ran out of memory"
            SysError(label, (result == E_OUTOFMEMORY) ? 0x80000002L : (result & 0xFFFF), FALSE);
        }
        else
        {
            Error(label, FALSE, result);
        }
        result = E_ABORT; // Do not display any other dialog
    }
    return result;
}

unsigned WINAPI UpdateThreadProcBody(LPVOID lpParameter)
{
    CUpdateParamObject* upo = (CUpdateParamObject*)lpParameter;

    HRESULT result = (upo->Archive)->UpdateItems(upo->Stream, upo->Count, upo->Callback);

    return result;
}

DWORD WINAPI UpdateThreadProc(LPVOID lpParameter)
{
    return SalamanderDebug->CallWithCallStack(UpdateThreadProcBody, lpParameter);
}

HRESULT DoUpdate(CSalamanderForOperationsAbstract* salamander, CUpdateParamObject* upo)
{
    return LaunchAndDo7ZipTask(salamander, UpdateThreadProc, upo);
}

////////////////////////////////

// AddCallStackObject gets called by our code embedded in 7za.dll

struct AddCallStackObjectParam
{
    unsigned int(__stdcall* StartAddress)(void*);
    LPVOID Parameter;
};

unsigned __stdcall AddCallStackObject(void* param)
{
    AddCallStackObjectParam* p = (AddCallStackObjectParam*)param;
    return SalamanderDebug->CallWithCallStack(p->StartAddress, p->Parameter);
}
