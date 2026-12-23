// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtPrompt.h"
#include "QtMessageBox.h"
#include "QtSallyMessageBox.h"
#include "common/lang/LanguageCatalog.h"
#include "texts.rh2"

namespace sally::qt
{
namespace
{
QtSystemIcon IconOf(PromptIcon icon)
{
    switch (icon)
    {
    case PromptIcon::Error: return QtSystemIcon::Hand;
    case PromptIcon::Question: return QtSystemIcon::Question;
    case PromptIcon::Information: return QtSystemIcon::Asterisk;
    default: return QtSystemIcon::Exclamation;
    }
}

std::wstring Word(const CLanguageCatalog& catalog, std::uint32_t id)
{
    const std::wstring* text = catalog.FindStringPointer(id);
    return text != nullptr ? *text : std::wstring();
}
}

void QtPresentPrompt(const PromptRequest& request, const CLanguageCatalog& catalog, const QtControlPainter& painter,
                     QWidget* owner, std::function<void(int command, bool checked)> answered)
{
    auto done = [answered, checked = request.checked](int command) {
        if (answered)
            answered(command, checked);
    };
    if (request.presenter == PromptPresenter::System)
    {
        QtMessageBoxButtons buttons = QtMessageBoxButtons::Ok;
        switch (request.buttons)
        {
        case PromptButtons::OkCancel: buttons = QtMessageBoxButtons::OkCancel; break;
        case PromptButtons::YesNoCancel: buttons = QtMessageBoxButtons::YesNoCancel; break;
        case PromptButtons::YesNo:
            buttons = request.defaultButton == 1 ? QtMessageBoxButtons::YesNoDefaultNo : QtMessageBoxButtons::YesNo;
            break;
        case PromptButtons::RetryCancel: buttons = QtMessageBoxButtons::RetryCancel; break;
        default: break;
        }
        QtMessageBox::Start(request.title, request.text, IconOf(request.icon), painter, owner, done, buttons);
        return;
    }
    QtSallyMessageBoxSpec box;
    box.title = request.title;
    box.text = request.text;
    box.type = static_cast<int>(request.buttons);
    box.help = request.help;
    box.hasIcon = request.icon != PromptIcon::None;
    box.icon = IconOf(request.icon);
    box.defaultButton = request.defaultButton;
    box.escapeEnabled = request.escapeEnabled;
    if (request.checkBox && request.hasCheckText)
        box.checkText = request.checkText;
    box.hint = request.hint;
    box.checked = request.checked;
    box.aliases = PromptRenamedButtons(request, [&catalog](PromptButtonName name) {
        return Word(catalog, name == PromptButtonName::Skip      ? IDS_MSGBOXBTN_SKIP
                             : name == PromptButtonName::SkipAll ? IDS_MSGBOXBTN_SKIPALL
                                                                 : IDS_MSGBOXBTN_FOCUS);
    });
    QtSallyMessageBox::Start(catalog, box, painter, owner, [answered](int command, bool checked) {
        if (answered)
            answered(command, checked);
    });
}
}
