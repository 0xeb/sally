// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtSallyMessageBox.h"
#include "../platform/QtDpiImage.h"

#include "QtDialogControls.h"
#include "common/ui/MainFramePalette.h"
#include "common/ui/TextWrap.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QScreen>
#include <QUrl>

namespace sally::qt
{
namespace
{
constexpr std::uint32_t IdIcon = 2476, IdText = 2477, IdCheck = 2478, IdLine = 2479,
                        IdHint = 2484, IdUrl = 2485;

std::wstring String(const CLanguageCatalog& catalog, int id)
{
    const auto* text = catalog.FindStringPointer(static_cast<std::uint32_t>(id));
    return text ? *text : std::wstring();
}

SalLangControl Control(const char* name, std::uint32_t id, const wchar_t* cls, const std::wstring& text, SalLangRect rect,
                       std::vector<std::string> style, bool visible)
{
    SalLangControl c;
    c.Name = name;
    c.Id = id;
    c.Class = cls;
    c.Text = text;
    c.Rect = rect;
    style.insert(style.begin(), "WS_CHILD");
    if (visible)
        style.insert(style.begin() + 1, "WS_VISIBLE");
    c.Style = std::move(style);
    return c;
}

struct CheckParts
{
    std::wstring text, label, hint;
    bool hasHint = false;
};
CheckParts SplitCheck(const QtSallyMessageBoxSpec& spec)
{
    CheckParts parts;
    const size_t first = spec.checkText.find(L'\t');
    if (spec.hint)
    {
        const size_t second = first == std::wstring::npos ? first : spec.checkText.find(L'\t', first + 1);
        if (first != std::wstring::npos && first > 0 && second != std::wstring::npos)
        {
            parts.text = spec.checkText.substr(0, first);
            parts.label = spec.checkText.substr(first + 1, second - first - 1);
            parts.hint = spec.checkText.substr(second + 1);
            parts.hasHint = true;
            return parts;
        }
        parts.text = spec.checkText;
        return parts;
    }
    parts.text = first == std::wstring::npos ? spec.checkText : spec.checkText.substr(0, first);
    return parts;
}

constexpr SalLangRect IconRect = {10, 12, 21, 20}, TextRect = {40, 12, 174, 8}, UrlRect = {40, 21, 174, 8}, LineRect = {3, 67, 221, 1},
                      CheckRect = {7, 71, 161, 12}, HintRect = {184, 73, 35, 8};
constexpr SalLangRect ButtonRects[4] = {{7, 46, 50, 14}, {61, 46, 50, 14}, {115, 46, 50, 14}, {169, 46, 50, 14}};

SalLangDialog Template(const CLanguageCatalog& catalog, const QtSallyMessageBoxSpec& spec)
{
    SalLangDialog d;
    d.Name = "IDD_MSGBOX";
    d.Id = 2475;
    d.Rect = {23, 147, 227, 87};
    d.Style = {"DS_SETFONT", "DS_MODALFRAME", "DS_NOIDLEMSG", "DS_FIXEDSYS", "WS_POPUP", "WS_VISIBLE", "WS_CAPTION", "WS_SYSMENU"};
    d.Caption = spec.title;
    d.HasFont = true;
    d.Font.Face = L"MS Shell Dlg";
    d.Font.Size = 8;
    d.Font.Weight = 400;
    const CheckParts check = SplitCheck(spec);
    const bool hasCheck = !spec.checkText.empty();
    if (spec.hasIcon)
        d.Controls.push_back(Control("IDI_MSGBOX_ICON", IdIcon, L"Static", L"", IconRect, {"WS_GROUP", "SS_ICON"}, true));
    d.Controls.push_back(Control("IDS_MSGBOX_TEXT", IdText, L"Static", spec.text, TextRect,
                                 {"WS_GROUP", "SS_LEFT", "SS_NOPREFIX"}, true));
    if (!spec.url.empty())
        d.Controls.push_back(Control("IDS_MSGBOX_URL", IdUrl, L"Static", spec.urlText.empty() ? spec.url : spec.urlText, UrlRect,
                                     {"WS_GROUP", "SS_LEFT", "SS_NOPREFIX", "WS_TABSTOP"}, true));
    const std::vector<SallyBoxButton> buttons = SallyMessageBoxButtons(spec.type, spec.help);
    for (size_t i = 0; i < buttons.size() && i < 4; i++)
    {
        std::vector<std::string> style = {"WS_TABSTOP"};
        if (i == 0)
            style.push_back("WS_GROUP");
        style.push_back(static_cast<int>(i) == spec.defaultButton ? "BS_DEFPUSHBUTTON" : "BS_PUSHBUTTON");
        std::wstring caption;
        if (!SallyMessageBoxAlias(spec.aliases, buttons[i].id, caption))
            caption = String(catalog, buttons[i].textId);
        d.Controls.push_back(Control("IDC_MSGBOX", static_cast<std::uint32_t>(buttons[i].id), L"Button", caption,
                                     ButtonRects[i], style, true));
    }
    if (hasCheck)
    {
        d.Controls.push_back(Control("IDC_MSGBOX_LINE", IdLine, L"Static", L"", LineRect, {"WS_GROUP", "SS_ETCHEDHORZ"}, true));
        d.Controls.push_back(Control("IDS_MSGBOX_CHECK", IdCheck, L"Button", check.text, CheckRect,
                                     {"WS_TABSTOP", "BS_AUTOCHECKBOX"}, true));
        if (check.hasHint)
            d.Controls.push_back(Control("IDS_MSGBOX_HINT", IdHint, L"Static", check.label, HintRect,
                                         {"WS_GROUP", "WS_TABSTOP", "SS_RIGHT"}, true));
    }
    return d;
}

DialogControlLayout* Item(DialogLayout& layout, std::uint32_t id)
{
    for (DialogControlLayout& item : layout.controls)
        if (item.control != nullptr && item.control->Id == id)
            return &item;
    return nullptr;
}

SallyBoxRect BoxRect(const DialogPixelRect& r)
{
    return {r.x, r.y, r.cx, r.cy};
}
DialogPixelRect PixelRect(const SallyBoxRect& r)
{
    return {r.x, r.y, r.w, r.h};
}
}

QtSallyMessageBox::QtSallyMessageBox(const CLanguageCatalog& catalog, const QtSallyMessageBoxSpec& spec,
                                     const QtControlPainter& painter, QWidget* owner,
                                     std::function<void(const QPoint&, const std::wstring&)> showHint)
    : QtSallyMessageBox(catalog, spec, painter, owner, std::move(showHint), std::make_shared<Laid>())
{
}

QtSallyMessageBox::QtSallyMessageBox(const CLanguageCatalog& catalog, const QtSallyMessageBoxSpec& spec,
                                     const QtControlPainter& painter, QWidget* owner,
                                     std::function<void(const QPoint&, const std::wstring&)> showHint,
                                     std::shared_ptr<Laid> laid)
    : QtDialogHost(Template(catalog, spec), painter, owner,
                   [&spec, owner, laid](DialogLayout& layout, const QtGdiText& font, const DialogBaseUnits& base) {
                       const CheckParts check = SplitCheck(spec);
                       SallyMessageBoxInput in;
                       auto pixels = [&base](const SalLangRect& r) { return BoxRect(DialogUnitsToPixels(r, base)); };
                       in.icon = pixels(IconRect);
                       in.text = pixels(TextRect);
                       in.button1 = pixels(ButtonRects[0]);
                       in.button2 = pixels(ButtonRects[1]);
                       in.line = pixels(LineRect);
                       in.check = pixels(CheckRect);
                       in.hint = pixels(HintRect);
                       in.clientWidth = layout.clientWidth;
                       in.clientHeight = layout.clientHeight;
                       in.hasIcon = spec.hasIcon;
                       in.message = spec.text;
                       if (!spec.url.empty())
                       {
                           in.url = spec.urlText.empty() ? spec.url : spec.urlText;
                           in.urlSize.right = font.PlainWidth(in.url);
                           in.urlSize.bottom = font.Metrics().height;
                       }
                       in.hasCheck = !spec.checkText.empty();
                       in.hasHint = in.hasCheck && check.hasHint;
                       QWidget* top = owner != nullptr ? owner->window() : nullptr;
                       QScreen* screen = top != nullptr ? top->screen() : QGuiApplication::primaryScreen();
                       in.desktopWidth = screen != nullptr ? screen->availableGeometry().width() : 1024;
                       in.fontTest = {font.PlainWidth(L"ABCDEabcde12345"), font.Metrics().height};
                       in.measure = [&font](const std::wstring& text, int width) {
                           const std::vector<std::wstring> lines =
                               WrapTextLines(text, width, [&font](const std::wstring& s) { return font.PlainWidth(s); });
                           SallyBoxSize size;
                           for (std::wstring line : lines)
                           {
                               while (!line.empty() && line.back() == L' ')
                                   line.pop_back();
                               size.right = std::max(size.right, font.PlainWidth(line));
                           }
                           size.bottom = font.Metrics().height * static_cast<int>(lines.size());
                           return size;
                       };
                       in.extents = [&font](const std::wstring& text) { return font.CumulativeWidths(text); };
                       in.checkWidth = font.TextWidth(check.text);
                       in.hintWidth = font.TextWidth(check.label);
                       const std::vector<SallyBoxButton> buttons = SallyMessageBoxButtons(spec.type, spec.help);
                       for (size_t i = 0; i < buttons.size(); i++)
                       {
                           std::wstring caption;
                           in.buttonWidths.push_back(SallyMessageBoxAlias(spec.aliases, buttons[i].id, caption)
                                                         ? SallyMessageBoxAliasWidth(font.PlainWidth(SallyMessageBoxAliasMeasured(caption)), in.button1.w)
                                                         : in.button1.w);
                       }
                       const SallyMessageBoxLayout box = LayoutSallyMessageBox(in);
                       layout.clientWidth = box.clientWidth;
                       layout.clientHeight = box.clientHeight;
                       if (DialogControlLayout* icon = Item(layout, IdIcon))
                           icon->rect.cx = icon->rect.cy = 32;
                       if (DialogControlLayout* text = Item(layout, IdText))
                           text->rect = PixelRect(box.text);
                       if (DialogControlLayout* url = Item(layout, IdUrl))
                           url->rect = PixelRect(box.url);
                       for (size_t i = 0; i < box.buttons.size() && i < buttons.size(); i++)
                           if (DialogControlLayout* button = Item(layout, static_cast<std::uint32_t>(buttons[i].id)))
                               button->rect = PixelRect(box.buttons[i]);
                       if (DialogControlLayout* line = Item(layout, IdLine))
                           line->rect = PixelRect(box.line);
                       if (DialogControlLayout* checkBox = Item(layout, IdCheck))
                           checkBox->rect = PixelRect(box.check);
                       if (DialogControlLayout* hint = Item(layout, IdHint))
                           hint->rect = PixelRect(box.hint);
                       laid->separator = box.separator;
                       laid->message = box.message;
                   }),
      spec_(spec), separator_(laid->separator), message_(laid->message)
{
    if (message_ != spec.text)
        if (auto* text = Control(IdText))
            text->SetText(message_);
    if (spec.hasIcon)
        if (auto* image = dynamic_cast<QtDialogIcon*>(Control(IdIcon)))
        {
            QImage drawn;
            const QtControlColors& c = Painter().Colors();
            if (QtDrawSystemIcon(spec.icon, 32, c.dark ? c.face : c.window, drawn))
                image->SetImage(drawn);
        }
    if (auto* box = dynamic_cast<QtDialogCheck*>(Control(IdCheck)))
        box->SetChecked(spec.checked);
    if (auto* link = dynamic_cast<QtDialogLink*>(Control(IdUrl)))
        link->SetAction([url = spec.url] { QDesktopServices::openUrl(QUrl(QString::fromStdWString(url))); });
    const CheckParts check = SplitCheck(spec);
    if (auto* link = dynamic_cast<QtDialogLink*>(Control(IdHint)))
        link->SetHint([showHint, hint = check.hint](const QPoint& at) {
            if (showHint)
                showHint(at, hint);
        }, check.hint);
    const std::vector<SallyBoxButton> buttons = SallyMessageBoxButtons(spec.type, spec.help);
    if (spec.defaultButton >= 0 && spec.defaultButton < static_cast<int>(buttons.size()))
    {
        SetFocusToId(static_cast<std::uint32_t>(buttons[static_cast<size_t>(spec.defaultButton)].id));
        KeepOwnFocus();
    }
}

void QtSallyMessageBox::Start(const CLanguageCatalog& catalog, const QtSallyMessageBoxSpec& spec,
                              const QtControlPainter& painter, QWidget* owner, std::function<void(int, bool)> ended,
                              std::function<void(const QPoint&, const std::wstring&)> showHint)
{
    auto* box = new QtSallyMessageBox(catalog, spec, painter, owner, std::move(showHint));
    box->setObjectName(QStringLiteral("sallyMessageBox"));
    box->Open([box, ended](int result) {
        const bool checked = box->Checked();
        box->deleteLater();
        if (ended)
            ended(result, checked);
    });
}

bool QtSallyMessageBox::Checked() const
{
    auto* box = dynamic_cast<QtDialogCheck*>(Control(IdCheck));
    return box != nullptr && box->Visible() && box->Checked();
}

bool QtSallyMessageBox::ForwardedKey(std::uint32_t id, int key, Qt::KeyboardModifiers modifiers)
{
    (void)id;
    const Qt::KeyboardModifiers held = modifiers & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier);
    if (key != Qt::Key_C || held != Qt::ControlModifier)
        return false;
    std::vector<std::wstring> captions;
    for (const SallyBoxButton& button : SallyMessageBoxButtons(spec_.type, spec_.help))
        if (const QtDialogControl* control = Control(static_cast<std::uint32_t>(button.id)))
            captions.push_back(control->Text());
    const QtDialogControl* check = Control(IdCheck);
    const std::wstring checkText = check != nullptr ? check->Text() : std::wstring();
    const std::wstring text = SallyMessageBoxClipboardText(spec_.title, spec_.text, spec_.url, spec_.urlText, captions,
                                                           check != nullptr && check->Visible() ? &checkText : nullptr,
                                                           Checked());
    QGuiApplication::clipboard()->setText(QString::fromStdWString(text));
    return true;
}

void QtSallyMessageBox::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_F1 && (event->modifiers() & (Qt::AltModifier | Qt::ControlModifier | Qt::ShiftModifier)) == 0)
    {
        if (spec_.help)
            Command(SallyBoxIdHelp);
        return;
    }
    QtDialogHost::keyPressEvent(event);
}

void QtSallyMessageBox::Command(std::uint32_t id)
{
    switch (id)
    {
    case SallyBoxIdHelp:
        if (spec_.onHelp)
            spec_.onHelp();
        return;
    case SallyBoxIdCancel:
        if (!SallyMessageBoxEscapeEnabled(spec_.type, spec_.escapeEnabled))
            return;
        End(SallyMessageBoxCancelResult(spec_.type));
        return;
    case SallyBoxIdOk:
    case SallyBoxIdAbort:
    case SallyBoxIdRetry:
    case SallyBoxIdIgnore:
    case SallyBoxIdYes:
    case SallyBoxIdNo:
    case SallyBoxIdTryAgain:
    case SallyBoxIdContinue:
        End(static_cast<int>(id));
        return;
    default:
        return;
    }
}

SalAccessibleNode QtSallyMessageBox::AccessibleSelf() const
{
    auto node = QtDialogHost::AccessibleSelf();
    node.name = spec_.title;
    return node;
}

void QtSallyMessageBox::PaintBackground(QImage& client) const
{
    const QtControlColors& c = Painter().Colors();
    QPainter painter(&client);
    auto color = [](SalRgb rgb) { return QColor(rgb.R, rgb.G, rgb.B); };
    const QSize logical = LogicalImageSize(client);
    const int w = logical.width(), h = logical.height();
    if (c.dark)
    {
        painter.fillRect(0, 0, w, h, color(c.face));
        painter.fillRect(0, separator_, w, 1, color(MainFrameDarkPalette.Border));
        return;
    }
    painter.fillRect(0, 0, w, separator_, color(c.window));
    painter.fillRect(0, separator_, w, 1, QColor(227, 227, 227));
    painter.fillRect(0, separator_ + 1, w, h - separator_ - 1, color(c.face));
}

bool QtSallyMessageBox::StaticOnWindow(std::uint32_t id) const
{
    return id == IdIcon || id == IdText || id == IdUrl;
}
}
