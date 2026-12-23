// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <windef.h>

struct PromptResult
{
    enum Type
    {
        kOk,
        kCancel,
        kYes,
        kNo,
        kRetry,
        kIgnore,
        kSkip,
        kSkipAll,
        kFocus
    } type;
};

class IPrompter
{
public:
    virtual ~IPrompter() {}

    virtual PromptResult ConfirmOverwrite(const wchar_t* path, const wchar_t* existingInfo) = 0;
    virtual PromptResult ConfirmAdsLoss(const wchar_t* path) = 0;
    virtual PromptResult ConfirmDelete(const wchar_t* path, bool recycleBin) = 0;

    virtual void ShowError(const wchar_t* title, const wchar_t* message) = 0;
    virtual void ShowInfo(const wchar_t* title, const wchar_t* message) = 0;
    virtual void ShowError(HWND parent, const wchar_t* title, const wchar_t* message);
    virtual void ShowInfo(HWND parent, const wchar_t* title, const wchar_t* message);

    virtual PromptResult ConfirmError(const wchar_t* title, const wchar_t* message) = 0;
    virtual PromptResult ConfirmError(HWND parent, const wchar_t* title, const wchar_t* message);
    virtual PromptResult AskYesNo(const wchar_t* title, const wchar_t* message) = 0;
    virtual PromptResult AskYesNo(HWND parent, const wchar_t* title, const wchar_t* message);
    virtual PromptResult AskYesNoCancel(const wchar_t* title, const wchar_t* message) = 0;
    virtual PromptResult AskYesNoCancel(HWND parent, const wchar_t* title, const wchar_t* message);

    virtual PromptResult AskYesNoWithCheckbox(const wchar_t* title, const wchar_t* message,
                                              const wchar_t* checkboxText, bool* checkboxValue) = 0;
    virtual PromptResult AskYesNoWithCheckbox(HWND parent, const wchar_t* title, const wchar_t* message,
                                              const wchar_t* checkboxText, bool* checkboxValue);

    virtual void ShowInfoWithCheckbox(const wchar_t* title, const wchar_t* message,
                                      const wchar_t* checkboxText, bool* checkboxValue) = 0;

    virtual void ShowErrorWithCheckbox(const wchar_t* title, const wchar_t* message,
                                       const wchar_t* checkboxText, bool* checkboxValue) = 0;

    virtual PromptResult ConfirmWithCheckbox(const wchar_t* title, const wchar_t* message,
                                             const wchar_t* checkboxText, bool* checkboxValue) = 0;

    virtual PromptResult AskSkipSkipAllFocus(const wchar_t* title, const wchar_t* message) = 0;

    virtual PromptResult AskSkipSkipAllCancel(const wchar_t* title, const wchar_t* message) = 0;

    virtual PromptResult AskRetryCancel(const wchar_t* title, const wchar_t* message) = 0;
    virtual PromptResult AskRetryCancel(HWND parent, const wchar_t* title, const wchar_t* message);

    virtual void ShowErrorWithHelp(const wchar_t* title, const wchar_t* message, uint32_t helpId) = 0;

};

extern IPrompter* gPrompter;

IPrompter* GetUIPrompter();
