// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "IPrompter.h"
#include "../common/PromptRequest.h"
#include "DeletePromptPolicy.h"
#include "../mainwnd.h"
#include "../dialogs.h"
#include "../common/unicode/helpers.h"

IPrompter* gPrompter = nullptr;

class CUIPrompter : public IPrompter
{
    // Safe accessor: returns NULL if MainWindow hasn't been created yet
    HWND GetDefaultParentHWND()
    {
        return (MainWindow != NULL) ? MainWindow->HWindow : NULL;
    }

    HWND ResolveParentHWND(HWND parent)
    {
        if (parent != NULL && IsWindow(parent))
            return parent;
        return GetDefaultParentHWND();
    }

public:
    PromptResult ConfirmOverwrite(const wchar_t* path, const wchar_t* existingInfo) override
    {
        wchar_t buf[1024];
        buf[0] = 0;
        if (path != NULL)
            SalStrCopyN(buf, path, _countof(buf));
        if (existingInfo != NULL)
        {
            size_t len = wcslen(buf);
            if (len + 2 < _countof(buf))
            {
                buf[len++] = L'\n';
                buf[len] = 0;
                SalStrCopyN(buf + len, existingInfo, (int)(_countof(buf) - len));
            }
        }
        int res = MessageBoxW(GetDefaultParentHWND(), buf, L"Confirm Overwrite",
                              MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2);
        return res == IDYES ? PromptResult{PromptResult::kYes} : PromptResult{PromptResult::kNo};
    }

    PromptResult ConfirmAdsLoss(const wchar_t* path) override
    {
        int res = MessageBoxW(GetDefaultParentHWND(), path, L"Alternate Data Streams",
                              MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2);
        return res == IDYES ? PromptResult{PromptResult::kYes} : PromptResult{PromptResult::kNo};
    }

    PromptResult ConfirmDelete(const wchar_t* path, bool recycleBin) override
    {
        int res = MessageBoxW(GetDefaultParentHWND(), path,
                              recycleBin ? L"Confirm Delete (Recycle)" : L"Confirm Delete",
                              DeletePromptPolicy::ConfirmDeleteMessageBoxFlags());
        return DeletePromptPolicy::MapConfirmDeleteResult(res);
    }

    // The request shown by its presenter, as before the contract: MessageBoxW, SalMessageBoxW or
    // SalMessageBoxEx with the same flags; the box's command, the check box's value written back
    int Present(PromptRequest& request, HWND owner)
    {
        const DWORD flags = PromptMessageBoxFlags(request);
        const wchar_t* text = request.textGiven ? request.text.c_str() : NULL;
        const wchar_t* title = request.titleGiven ? request.title.c_str() : NULL;
        if (request.presenter == PromptPresenter::System)
            return MessageBoxW(owner, text, title, flags);
        if (request.presenter == PromptPresenter::Sally)
            return SalMessageBoxW(owner, text, title, flags);
        MSGBOXEX_PARAMS params;
        memset(&params, 0, sizeof(params));
        params.HParent = owner;
        params.Flags = flags;
        params.Caption = title;
        params.Text = text;
        if (request.help)
        {
            params.ContextHelpId = request.helpTopic;
            params.HelpCallback = MessageBoxHelpCallback;
        }
        BOOL cbVal = request.checked ? TRUE : FALSE;
        if (request.checkBox)
        {
            params.CheckBoxText = request.hasCheckText ? request.checkText.c_str() : NULL;
            params.CheckBoxValue = &cbVal;
        }
        const std::wstring aliasBtnNames = PromptRenamedButtons(request, [](PromptButtonName name) {
            return std::wstring(LoadStrW(name == PromptButtonName::Skip      ? IDS_MSGBOXBTN_SKIP
                                         : name == PromptButtonName::SkipAll ? IDS_MSGBOXBTN_SKIPALL
                                                                             : IDS_MSGBOXBTN_FOCUS));
        });
        if (!request.renamed.empty())
            params.AliasBtnNames = aliasBtnNames.c_str();
        const int res = SalMessageBoxEx(&params);
        if (request.checkBox)
            request.checked = cbVal != FALSE;
        return res;
    }

    static PromptResult Result(PromptMethod method, int command)
    {
        return {static_cast<PromptResult::Type>(PromptAnswerFor(method, command))};
    }

    // a method's request shown over 'owner'
    PromptResult Ask(PromptMethod method, HWND owner, const wchar_t* title, const wchar_t* message, bool owned)
    {
        PromptRequest request = MakePromptRequest(method, title, message, owned);
        return Result(method, Present(request, owner));
    }

    // the check box's methods: its text and value in, the value out
    PromptResult AskChecked(PromptMethod method, HWND owner, const wchar_t* title, const wchar_t* message,
                            const wchar_t* checkboxText, bool* checkboxValue)
    {
        PromptRequest request = MakePromptRequest(method, title, message);
        request.hasCheckText = checkboxText != NULL;
        if (checkboxText != NULL)
            request.checkText = checkboxText;
        request.checked = checkboxValue != NULL && *checkboxValue;
        const int command = Present(request, owner);
        if (checkboxValue)
            *checkboxValue = request.checked;
        return Result(method, command);
    }

    void ShowError(const wchar_t* title, const wchar_t* message) override
    {
        Ask(PromptMethod::ShowError, GetDefaultParentHWND(), title, message, false);
    }

    void ShowError(HWND parent, const wchar_t* title, const wchar_t* message) override
    {
        Ask(PromptMethod::ShowError, ResolveParentHWND(parent), title, message, true);
    }

    void ShowInfo(const wchar_t* title, const wchar_t* message) override
    {
        Ask(PromptMethod::ShowInfo, GetDefaultParentHWND(), title, message, false);
    }

    void ShowInfo(HWND parent, const wchar_t* title, const wchar_t* message) override
    {
        Ask(PromptMethod::ShowInfo, ResolveParentHWND(parent), title, message, true);
    }

    PromptResult ConfirmError(const wchar_t* title, const wchar_t* message) override
    {
        return Ask(PromptMethod::ConfirmError, GetDefaultParentHWND(), title, message, false);
    }

    PromptResult ConfirmError(HWND parent, const wchar_t* title, const wchar_t* message) override
    {
        return Ask(PromptMethod::ConfirmError, ResolveParentHWND(parent), title, message, true);
    }

    PromptResult AskYesNo(const wchar_t* title, const wchar_t* message) override
    {
        return Ask(PromptMethod::AskYesNo, GetDefaultParentHWND(), title, message, false);
    }

    PromptResult AskYesNo(HWND parent, const wchar_t* title, const wchar_t* message) override
    {
        return Ask(PromptMethod::AskYesNo, ResolveParentHWND(parent), title, message, true);
    }

    PromptResult AskYesNoCancel(const wchar_t* title, const wchar_t* message) override
    {
        return Ask(PromptMethod::AskYesNoCancel, GetDefaultParentHWND(), title, message, false);
    }

    PromptResult AskYesNoCancel(HWND parent, const wchar_t* title, const wchar_t* message) override
    {
        return Ask(PromptMethod::AskYesNoCancel, ResolveParentHWND(parent), title, message, true);
    }

    PromptResult AskYesNoWithCheckbox(const wchar_t* title, const wchar_t* message,
                                      const wchar_t* checkboxText, bool* checkboxValue) override
    {
        return AskYesNoWithCheckbox(NULL, title, message, checkboxText, checkboxValue);
    }

    PromptResult AskYesNoWithCheckbox(HWND parent, const wchar_t* title, const wchar_t* message,
                                      const wchar_t* checkboxText, bool* checkboxValue) override
    {
        return AskChecked(PromptMethod::AskYesNoWithCheckbox, ResolveParentHWND(parent), title, message, checkboxText,
                          checkboxValue);
    }

    void ShowInfoWithCheckbox(const wchar_t* title, const wchar_t* message,
                              const wchar_t* checkboxText, bool* checkboxValue) override
    {
        AskChecked(PromptMethod::ShowInfoWithCheckbox, GetDefaultParentHWND(), title, message, checkboxText, checkboxValue);
    }

    void ShowErrorWithCheckbox(const wchar_t* title, const wchar_t* message,
                               const wchar_t* checkboxText, bool* checkboxValue) override
    {
        AskChecked(PromptMethod::ShowErrorWithCheckbox, GetDefaultParentHWND(), title, message, checkboxText, checkboxValue);
    }

    PromptResult ConfirmWithCheckbox(const wchar_t* title, const wchar_t* message,
                                     const wchar_t* checkboxText, bool* checkboxValue) override
    {
        return AskChecked(PromptMethod::ConfirmWithCheckbox, GetDefaultParentHWND(), title, message, checkboxText,
                          checkboxValue);
    }

    PromptResult AskSkipSkipAllFocus(const wchar_t* title, const wchar_t* message) override
    {
        return Ask(PromptMethod::AskSkipSkipAllFocus, GetDefaultParentHWND(), title, message, false);
    }

    PromptResult AskSkipSkipAllCancel(const wchar_t* title, const wchar_t* message) override
    {
        return Ask(PromptMethod::AskSkipSkipAllCancel, GetDefaultParentHWND(), title, message, false);
    }

    PromptResult AskRetryCancel(const wchar_t* title, const wchar_t* message) override
    {
        return Ask(PromptMethod::AskRetryCancel, GetDefaultParentHWND(), title, message, false);
    }

    PromptResult AskRetryCancel(HWND parent, const wchar_t* title, const wchar_t* message) override
    {
        return Ask(PromptMethod::AskRetryCancel, ResolveParentHWND(parent), title, message, true);
    }

    void ShowErrorWithHelp(const wchar_t* title, const wchar_t* message, uint32_t helpId) override
    {
        PromptRequest request = MakePromptRequest(PromptMethod::ShowErrorWithHelp, title, message);
        request.helpTopic = helpId;
        Present(request, GetDefaultParentHWND());
    }
};

IPrompter* GetUIPrompter()
{
    static CUIPrompter prompter;
    return &prompter;
}

// Non-virtual ANSI convenience overloads — convert and forward to wide versions.
void IPrompter::ShowError(HWND parent, const wchar_t* title, const wchar_t* message)
{
    (void)parent;
    ShowError(title, message);
}

void IPrompter::ShowInfo(HWND parent, const wchar_t* title, const wchar_t* message)
{
    (void)parent;
    ShowInfo(title, message);
}

PromptResult IPrompter::ConfirmError(HWND parent, const wchar_t* title, const wchar_t* message)
{
    (void)parent;
    return ConfirmError(title, message);
}

PromptResult IPrompter::AskYesNo(HWND parent, const wchar_t* title, const wchar_t* message)
{
    (void)parent;
    return AskYesNo(title, message);
}

PromptResult IPrompter::AskYesNoCancel(HWND parent, const wchar_t* title, const wchar_t* message)
{
    (void)parent;
    return AskYesNoCancel(title, message);
}

PromptResult IPrompter::AskYesNoWithCheckbox(HWND parent, const wchar_t* title, const wchar_t* message,
                                             const wchar_t* checkboxText, bool* checkboxValue)
{
    (void)parent;
    return AskYesNoWithCheckbox(title, message, checkboxText, checkboxValue);
}

PromptResult IPrompter::AskRetryCancel(HWND parent, const wchar_t* title, const wchar_t* message)
{
    (void)parent;
    return AskRetryCancel(title, message);
}
