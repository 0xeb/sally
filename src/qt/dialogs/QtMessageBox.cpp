// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtMessageBox.h"

#include "QtDialogControls.h"
#include "common/ui/MessageBoxLayout.h"
#include "common/ui/DialogLayout.h"
#include "common/ui/TextWrap.h"
#include <QEventLoop>
#include <QKeyEvent>
#include <QPointer>

namespace sally::qt
{
namespace
{
constexpr std::uint32_t MsgBoxIdIcon = 1088;
constexpr std::uint32_t MsgBoxIdText = 65535;

SalLangControl Control(const char* name, std::uint32_t id, const wchar_t* cls, const std::wstring& text,
                       SalLangRect rect, std::vector<std::string> style)
{
    SalLangControl c;
    c.Name = name;
    c.Id = id;
    c.Class = cls;
    c.Text = text;
    c.Rect = rect;
    c.Style = std::move(style);
    return c;
}

struct ButtonSpec
{
    const char* name;
    std::uint32_t id;
    const wchar_t* text;
    SalLangRect rect;
};

std::vector<ButtonSpec> ButtonsOf(QtMessageBoxButtons buttons)
{
    if (buttons == QtMessageBoxButtons::YesNoCancel)
        return {{"IDYES", 6, L"&Yes", {16, 56, 50, 14}},
                {"IDNO", 7, L"&No", {74, 56, 50, 14}},
                {"IDCANCEL", 2, L"Cancel", {306, 56, 50, 14}}};
    if (buttons == QtMessageBoxButtons::RetryCancel)
        return {{"IDRETRY", 4, L"&Retry", {190, 56, 50, 14}},
                {"IDCANCEL", 2, L"Cancel", {306, 56, 50, 14}}};
    if (buttons == QtMessageBoxButtons::YesNo || buttons == QtMessageBoxButtons::YesNoDefaultNo)
        return {{"IDYES", 6, L"&Yes", {16, 56, 50, 14}},
                {"IDNO", 7, L"&No", {74, 56, 50, 14}}};
    if (buttons == QtMessageBoxButtons::OkCancel || buttons == QtMessageBoxButtons::OkCancelDefaultCancel)
        return {{"IDOK", 1, L"OK", {248, 56, 50, 14}},
                {"IDCANCEL", 2, L"Cancel", {306, 56, 50, 14}}};
    return {{"IDOK", 1, L"OK", {248, 56, 50, 14}}};
}

SalLangDialog Template(const std::wstring& title, const std::wstring& text, QtMessageBoxButtons buttons,
                       const std::vector<std::pair<int, std::wstring>>& aliasNames = {})
{
    SalLangDialog d;
    d.Name = "MSGBOX";
    d.Rect = {100, 80, 216, 168};
    d.Style = {"DS_MODALFRAME", "DS_SETFONT", "WS_POPUP", "WS_VISIBLE", "WS_CAPTION", "WS_SYSMENU"};
    d.Caption = title;
    d.HasFont = true;
    d.Font.Face = L"MS Shell Dlg";
    d.Font.Size = 8;
    d.Font.Weight = 400;
    d.Controls.push_back(Control("MSGBOX_IDICON", MsgBoxIdIcon, L"Static", L"", {8, 20, 16, 16},
                                 {"WS_CHILD", "WS_VISIBLE", "SS_ICON"}));
    std::vector<ButtonSpec> set = ButtonsOf(buttons);
    for (ButtonSpec& spec : set)
        for (const auto& [id, name] : aliasNames)
            if (spec.id == id)
                spec.text = name.c_str();
    for (size_t i = 0; i < set.size(); i++)
    {
        std::vector<std::string> style = {"WS_CHILD", "WS_VISIBLE", "WS_TABSTOP"};
        if (i == 0)
            style.push_back("WS_GROUP");
        if (i == (buttons == QtMessageBoxButtons::YesNoDefaultNo || buttons == QtMessageBoxButtons::OkCancelDefaultCancel ? 1u : 0u))
            style.push_back("BS_DEFPUSHBUTTON");
        d.Controls.push_back(Control(set[i].name, set[i].id, L"Button", set[i].text, set[i].rect, style));
    }
    d.Controls.push_back(Control("MSGBOX_IDTEXT", MsgBoxIdText, L"Static", text, {32, 4, 176, 48},
                                 {"WS_CHILD", "WS_VISIBLE", "WS_GROUP", "SS_NOPREFIX"}));
    return d;
}

std::unique_ptr<QtControlPainter> SystemPainter(const QtControlPainter& painter)
{
    QtControlColors colors = painter.Colors();
    colors.dark = false;
    colors.face = colors.systemFace;
    colors.text = colors.systemText;
    colors.window = colors.systemWindow;
    colors.windowText = colors.systemWindowText;
    colors.grayText = QtSystemGrayText();
    return std::make_unique<QtSallyControlPainter>(colors);
}
}

QtMessageBox::QtMessageBox(const std::wstring& title, const std::wstring& text, QtSystemIcon icon,
                           const QtControlPainter& painter, QWidget* owner, QtMessageBoxButtons buttons,
                           const std::vector<std::pair<int, std::wstring>>& aliasNames)
    : QtDialogHost(Template(title, text, buttons, aliasNames), painter, owner,
                   [&text, buttons](DialogLayout& layout, const QtGdiText& font, const DialogBaseUnits&) {
                       const size_t count = ButtonsOf(buttons).size();
                       DialogControlLayout& iconItem = layout.controls[0];
                       DialogControlLayout& textItem = layout.controls[count + 1];
                       MessageBoxInput in;
                       in.iconLeft = iconItem.rect.x;
                       in.iconWidth = in.iconHeight = 32;
                       in.buttons = static_cast<int>(count);
                       in.buttonTextWidth = 1;
                       for (size_t i = 0; i < count; i++)
                           in.buttonTextWidth = std::max(in.buttonTextWidth, font.TextWidth(layout.controls[i + 1].control->Text));
                       in.buttonTextHeight = std::max(1, font.Metrics().height);
                       const std::vector<std::wstring> lines =
                           WrapTextLines(text, textItem.rect.cx, [&font](const std::wstring& s) { return font.PlainWidth(s); });
                       in.textWidth = 0;
                       for (const std::wstring& line : lines)
                       {
                           const size_t end = line.find_last_not_of(L' ');
                           in.textWidth = std::max(in.textWidth, font.PlainWidth(end == std::wstring::npos ? std::wstring() : line.substr(0, end + 1)));
                       }
                       in.textHeight = font.Metrics().height * static_cast<int>(lines.size());
                       in.borderWidth = QtMessageBoxFrameWidth();
                       const MessageBoxLayout box = LayoutMessageBox(in);
                       layout.clientWidth = box.clientWidth;
                       layout.clientHeight = box.clientHeight;
                       iconItem.rect = {box.icon.left, box.icon.top, box.icon.right - box.icon.left,
                                        box.icon.bottom - box.icon.top};
                       textItem.rect = {box.text.left, box.text.top, box.text.right - box.text.left,
                                        box.text.bottom - box.text.top};
                       for (size_t i = 0; i < count; i++)
                           layout.controls[i + 1].rect = {box.buttonsLeft + static_cast<int>(i) * (box.buttonWidth + box.buttonSpace),
                                                          box.buttonsTop, box.buttonWidth, box.buttonHeight};
                   }, SystemPainter(painter))
{
    buttons_ = buttons;
    centreOnWorkArea_ = true;
    if (buttons == QtMessageBoxButtons::YesNoDefaultNo)
    {
        SetFocusToId(7);
        KeepOwnFocus();
    }
    if (buttons == QtMessageBoxButtons::OkCancelDefaultCancel)
    {
        SetFocusToId(2);
        KeepOwnFocus();
    }
    if (auto* image = dynamic_cast<QtDialogIcon*>(Control(MsgBoxIdIcon)))
    {
        QImage drawn;
        if (QtDrawSystemIcon(icon, 32, Painter().Colors().face, drawn))
            image->SetImage(drawn);
    }
}

void QtMessageBox::Start(const std::wstring& title, const std::wstring& text, QtSystemIcon icon,
                        const QtControlPainter& painter, QWidget* owner, std::function<void(int)> ended,
                        QtMessageBoxButtons buttons)
{
    auto* box = new QtMessageBox(title, text, icon, painter, owner, buttons);
    box->setObjectName(QStringLiteral("messageBox"));
    box->Open([box, ended](int result) {
        if (ended)
            ended(result);
        box->deleteLater();
    });
}

int QtMessageBox::Show(const std::wstring& title, const std::wstring& text, QtSystemIcon icon,
                       const QtControlPainter& painter, QWidget* owner)
{
    QtMessageBox box(title, text, icon, painter, owner);
    return box.Execute();
}

void QtMessageBox::Command(std::uint32_t id)
{
    if (id == 2 && (buttons_ == QtMessageBoxButtons::YesNo || buttons_ == QtMessageBoxButtons::YesNoDefaultNo))
        return;
    End(static_cast<int>(id));
}

int QtMessageBox::ShellDecision(const std::wstring& title, const std::wstring& text, QtSystemIcon icon,
                                const QtControlPainter& painter, QWidget* owner, QtMessageBoxButtons buttons)
{
    QEventLoop loop;
    int answer = 2;
    bool ended = false;
    QPointer<QtMessageBox> box = new QtMessageBox(title, text, icon, painter, owner, buttons);
    box->setObjectName(QStringLiteral("messageBox"));
    box->freshInput_ = true;
    QObject::connect(box, &QObject::destroyed, &loop, &QEventLoop::quit);
    box->Open([&](int result)
              {
        answer = result;
        ended = true;
        loop.quit(); });
    if (box && !ended)
        loop.exec(QEventLoop::DialogExec);
    delete box.data();
    return answer;
}

void QtMessageBox::keyPressEvent(QKeyEvent* event)
{
    if (freshInput_ && event->isAutoRepeat())
    {
        event->accept();
        return;
    }
    QtDialogHost::keyPressEvent(event);
}
}
