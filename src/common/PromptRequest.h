// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

enum class PromptPresenter
{
    System,
    Sally,
    SallyEx,
};

enum class PromptButtons : std::uint32_t
{
    Ok = 0,
    OkCancel = 1,
    YesNoCancel = 3,
    YesNo = 4,
    RetryCancel = 5,
    YesNoOkCancel = 8,
};

enum class PromptIcon : std::uint32_t
{
    None = 0,
    Error = 0x10,
    Question = 0x20,
    Exclamation = 0x30,
    Information = 0x40,
};

enum PromptCommand : int
{
    PromptCommandOk = 1,
    PromptCommandCancel = 2,
    PromptCommandRetry = 4,
    PromptCommandYes = 6,
    PromptCommandNo = 7,
};

enum class PromptButtonName
{
    Skip,
    SkipAll,
    Focus,
};

struct PromptRequest
{
    PromptPresenter presenter = PromptPresenter::System;
    PromptButtons buttons = PromptButtons::Ok;
    PromptIcon icon = PromptIcon::None;
    int defaultButton = 0;
    bool escapeEnabled = false;
    bool silent = false;
    bool hint = false;
    bool help = false;
    std::uint32_t helpTopic = 0;
    std::wstring title;
    std::wstring text;
    bool titleGiven = true;
    bool textGiven = true;
    bool checkBox = false;
    bool hasCheckText = false;
    std::wstring checkText;
    bool checked = false;
    std::vector<std::pair<int, PromptButtonName>> renamed;
};

inline std::uint32_t PromptMessageBoxFlags(const PromptRequest& r)
{
    std::uint32_t flags = static_cast<std::uint32_t>(r.buttons) | static_cast<std::uint32_t>(r.icon) |
                          (static_cast<std::uint32_t>(r.defaultButton) << 8);
    if (r.help)
        flags |= 0x00004000u;
    if (r.silent)
        flags |= 0x10000000u;
    if (r.escapeEnabled)
        flags |= 0x20000000u;
    if (r.hint)
        flags |= 0x40000000u;
    return flags;
}

template <typename Word>
std::wstring PromptRenamedButtons(const PromptRequest& r, Word word)
{
    std::wstring names;
    for (const auto& [command, name] : r.renamed)
    {
        if (!names.empty())
            names += L'\t';
        names += std::to_wstring(command) + L'\t' + word(name);
    }
    return names;
}

enum class PromptMethod
{
    ShowError,
    ShowInfo,
    ConfirmError,
    AskYesNo,
    AskYesNoCancel,
    AskYesNoWithCheckbox,
    ShowInfoWithCheckbox,
    ShowErrorWithCheckbox,
    ConfirmWithCheckbox,
    AskSkipSkipAllFocus,
    AskSkipSkipAllCancel,
    AskRetryCancel,
    ShowErrorWithHelp,
};

inline PromptRequest MakePromptRequest(PromptMethod method, const wchar_t* title, const wchar_t* text,
                                       bool owned = false)
{
    PromptRequest r;
    r.titleGiven = title != nullptr;
    r.textGiven = text != nullptr;
    if (title != nullptr)
        r.title = title;
    if (text != nullptr)
        r.text = text;
    const PromptPresenter plain = owned ? PromptPresenter::Sally : PromptPresenter::System;
    switch (method)
    {
    case PromptMethod::ShowError:
        r.presenter = plain;
        r.icon = PromptIcon::Exclamation;
        break;
    case PromptMethod::ShowInfo:
        r.presenter = plain;
        r.icon = PromptIcon::Information;
        break;
    case PromptMethod::ConfirmError:
        r.presenter = plain;
        r.buttons = PromptButtons::OkCancel;
        r.icon = PromptIcon::Exclamation;
        break;
    case PromptMethod::AskYesNo:
        r.presenter = plain;
        r.buttons = PromptButtons::YesNo;
        r.icon = PromptIcon::Question;
        break;
    case PromptMethod::AskYesNoCancel:
        r.presenter = plain;
        r.buttons = PromptButtons::YesNoCancel;
        r.icon = PromptIcon::Question;
        break;
    case PromptMethod::AskYesNoWithCheckbox:
        r.presenter = PromptPresenter::SallyEx;
        r.buttons = PromptButtons::YesNo;
        r.icon = PromptIcon::Question;
        r.escapeEnabled = r.silent = r.hint = true;
        r.checkBox = true;
        break;
    case PromptMethod::ShowInfoWithCheckbox:
        r.presenter = PromptPresenter::SallyEx;
        r.icon = PromptIcon::Information;
        r.hint = true;
        r.checkBox = true;
        break;
    case PromptMethod::ShowErrorWithCheckbox:
        r.presenter = PromptPresenter::SallyEx;
        r.icon = PromptIcon::Error;
        r.checkBox = true;
        break;
    case PromptMethod::ConfirmWithCheckbox:
        r.presenter = PromptPresenter::SallyEx;
        r.buttons = PromptButtons::OkCancel;
        r.icon = PromptIcon::Question;
        r.hint = true;
        r.checkBox = true;
        break;
    case PromptMethod::AskSkipSkipAllFocus:
        r.presenter = PromptPresenter::SallyEx;
        r.buttons = PromptButtons::YesNoOkCancel;
        r.icon = PromptIcon::Exclamation;
        r.defaultButton = 2;
        r.silent = true;
        r.renamed = {{PromptCommandYes, PromptButtonName::Skip}, {PromptCommandNo, PromptButtonName::SkipAll},
                     {PromptCommandOk, PromptButtonName::Focus}};
        break;
    case PromptMethod::AskSkipSkipAllCancel:
        r.presenter = PromptPresenter::SallyEx;
        r.buttons = PromptButtons::YesNoCancel;
        r.icon = PromptIcon::Exclamation;
        r.defaultButton = 2;
        r.silent = true;
        r.renamed = {{PromptCommandYes, PromptButtonName::Skip}, {PromptCommandNo, PromptButtonName::SkipAll}};
        break;
    case PromptMethod::AskRetryCancel:
        r.presenter = PromptPresenter::Sally;
        r.buttons = PromptButtons::RetryCancel;
        r.icon = PromptIcon::Exclamation;
        break;
    case PromptMethod::ShowErrorWithHelp:
        r.presenter = PromptPresenter::SallyEx;
        r.icon = PromptIcon::Exclamation;
        r.help = true;
        break;
    }
    return r;
}

enum class PromptAnswer
{
    Ok,
    Cancel,
    Yes,
    No,
    Retry,
    Ignore,
    Skip,
    SkipAll,
    Focus,
};

inline PromptAnswer PromptAnswerFor(PromptMethod method, int command)
{
    switch (method)
    {
    case PromptMethod::ConfirmError:
    case PromptMethod::ConfirmWithCheckbox:
        return command == PromptCommandOk ? PromptAnswer::Ok : PromptAnswer::Cancel;
    case PromptMethod::AskYesNo:
    case PromptMethod::AskYesNoWithCheckbox:
        return command == PromptCommandYes ? PromptAnswer::Yes : PromptAnswer::No;
    case PromptMethod::AskYesNoCancel:
        return command == PromptCommandYes ? PromptAnswer::Yes : command == PromptCommandNo ? PromptAnswer::No : PromptAnswer::Cancel;
    case PromptMethod::AskSkipSkipAllFocus:
        return command == PromptCommandYes ? PromptAnswer::Skip : command == PromptCommandNo ? PromptAnswer::SkipAll : PromptAnswer::Focus;
    case PromptMethod::AskSkipSkipAllCancel:
        return command == PromptCommandYes ? PromptAnswer::Skip : command == PromptCommandNo ? PromptAnswer::SkipAll : PromptAnswer::Cancel;
    case PromptMethod::AskRetryCancel:
        return command == PromptCommandRetry ? PromptAnswer::Retry : PromptAnswer::Cancel;
    default:
        return PromptAnswer::Ok;
    }
}

enum class WorkerPromptKind
{
    ErrorRetryCancel,
    ErrorSkipSkipAllCancel,
    ConfirmYesNoCancel,
    ConfirmYesNo,
};

inline PromptRequest WorkerObserverPromptRequest(WorkerPromptKind kind, const std::wstring& title,
                                                 const std::wstring& text)
{
    PromptMethod method = PromptMethod::AskRetryCancel;
    switch (kind)
    {
    case WorkerPromptKind::ErrorRetryCancel: method = PromptMethod::AskRetryCancel; break;
    case WorkerPromptKind::ErrorSkipSkipAllCancel: method = PromptMethod::AskSkipSkipAllCancel; break;
    case WorkerPromptKind::ConfirmYesNoCancel: method = PromptMethod::AskYesNoCancel; break;
    case WorkerPromptKind::ConfirmYesNo: method = PromptMethod::AskYesNo; break;
    }
    return MakePromptRequest(method, title.c_str(), text.c_str());
}
