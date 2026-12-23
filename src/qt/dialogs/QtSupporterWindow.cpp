// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtSupporterWindow.h"
#include "QtDialogControls.h"
#include "QtMessageBox.h"
#include "common/supporter/Supporter.rh"
#include "common/supporter/SupporterSummary.h"
#include "common/lang/DialogTypeface.h"
#include "../platform/QtThemeParts.h"

#include <QContextMenuEvent>
#include <QFile>
#include <QFileDialog>
#include <QFontMetrics>
#include <QPointer>
#include <QTimer>

#include <algorithm>

namespace sally::qt
{
namespace
{
constexpr std::uint32_t Input = 1001, Preview = 1002, Import = 1004, Save = 1005, Title = 1006, PasteLabel = 1010,
                        StatusLabel = 1011, DateLabels = 1012, DateValues = 1013, LocalName = 1014, Hint = 1015,
                        ImportHint = 1016, IdClose = 2;
constexpr std::uint32_t KeyExport = 1007, KeyRemove = 1008, KeyReplace = 1014;

SalLangControl Control(const char* name, std::uint32_t id, const wchar_t* cls, std::vector<std::string> style,
                       const std::wstring& text = {})
{
    SalLangControl c;
    c.Name = name;
    c.Id = id;
    c.Class = cls;
    c.Text = text;
    c.Style = std::move(style);
    c.Rect = {0, 0, 10, 10};
    return c;
}

std::wstring CatalogText(const CLanguageCatalog& catalog, unsigned id)
{
    const std::wstring* text = catalog.FindStringPointer(id);
    return text ? *text : std::wstring();
}

constexpr unsigned HubOnline = 100, HubKey = 101;

int HubButtonWidth(const QtGdiText& font, const DialogBaseUnits& base, const std::wstring& text)
{
    return std::max(DialogMulDiv(50, base.x, 4), font.TextWidth(text) + 2);
}

std::wstring DialogFace(const CLanguageCatalog& catalog, const wchar_t* usual)
{
    const auto localized = Sally::Appearance::LanguageDialogTypeface(catalog.LangId());
    return localized.face != nullptr ? localized.face : usual;
}

SalLangDialog HubTemplate(const CLanguageCatalog& catalog)
{
    SalLangDialog d;
    d.Name = "SupportHub";
    d.Style = {"WS_POPUP", "WS_CAPTION", "WS_SYSMENU", "DS_MODALFRAME", "DS_SETFONT"};
    d.Caption = CatalogText(catalog, IDS_SUP_SUPPORT);
    d.HasFont = true;
    d.Font.Face = DialogFace(catalog, L"MS Shell Dlg");
    d.Font.Size = 8;
    d.Font.Weight = 400;
    d.Rect = {0, 0, 250, 80};
    const std::vector<std::string> label = {"WS_CHILD", "WS_VISIBLE", "SS_LEFT", "SS_NOPREFIX"};
    d.Controls.push_back(Control("heading", 0, L"Static", label, d.Caption));
    d.Controls.push_back(Control("body", 0, L"Static", label));
    const std::vector<std::string> button = {"WS_CHILD", "WS_VISIBLE", "WS_TABSTOP", "BS_PUSHBUTTON"};
    d.Controls.push_back(Control("online", HubOnline, L"Button", button, CatalogText(catalog, IDS_SUP_ONLINE)));
    d.Controls.push_back(Control("key", HubKey, L"Button", button, CatalogText(catalog, IDS_SUP_ENTER)));
    d.Controls.push_back(Control("close", DialogIdCancel, L"Button", {"WS_CHILD", "WS_VISIBLE", "WS_TABSTOP", "BS_DEFPUSHBUTTON"},
                                 CatalogText(catalog, IDS_SUP_CLOSE)));
    return d;
}

SalLangDialog WindowTemplate(const CLanguageCatalog& catalog, bool entry)
{
    SalLangDialog d;
    d.Name = entry ? "SallySupporterKeyEntry" : "SallySupporterDetails";
    d.Style = {"WS_POPUP", "WS_CAPTION", "WS_SYSMENU", "WS_THICKFRAME", "DS_SETFONT", "DS_FIXEDSYS"};
    d.Caption = CatalogText(catalog, entry ? IDS_SUP_ENTER : IDS_SUP_TITLE);
    d.HasFont = true;
    d.Font.Face = DialogFace(catalog, L"MS Shell Dlg 2");
    d.Font.Size = 8;
    d.Font.Weight = 400;
    d.Rect = entry ? SalLangRect{0, 0, 373, 233} : SalLangRect{0, 0, 347, 148};
    const std::vector<std::string> text = {"WS_CHILD", "WS_VISIBLE", "SS_LEFT", "SS_NOPREFIX"};
    d.Controls.push_back(Control("paste", PasteLabel, L"Static", text, CatalogText(catalog, IDS_SUP_PASTE)));
    d.Controls.push_back(Control("key", Input, L"Edit",
                                 {"WS_CHILD", "WS_VISIBLE", "WS_BORDER", "WS_TABSTOP", "WS_VSCROLL", "ES_MULTILINE",
                                  "ES_AUTOVSCROLL"}));
    d.Controls.push_back(Control("import", Import, L"Button", {"WS_CHILD", "WS_VISIBLE", "WS_TABSTOP", "BS_PUSHBUTTON"},
                                 CatalogText(catalog, IDS_SUP_IMPORT)));
    d.Controls.push_back(Control("importHint", ImportHint, L"Static", text, CatalogText(catalog, IDS_SUP_IMPORT_HINT)));
    d.Controls.push_back(Control("holder", Preview, L"Static", text));
    d.Controls.push_back(Control("state", StatusLabel, L"Static", text));
    d.Controls.push_back(Control("dateLabels", DateLabels, L"Static", text));
    d.Controls.push_back(Control("dates", DateValues, L"Static", text));
    d.Controls.push_back(Control("hint", Hint, L"Static", text, CatalogText(catalog, IDS_SUP_ENTRY_HINT)));
    d.Controls.push_back(Control("title", Title, L"Button",
                                 {"WS_CHILD", "WS_VISIBLE", "WS_TABSTOP", "BS_AUTOCHECKBOX", "BS_MULTILINE"},
                                 CatalogText(catalog, IDS_SUP_SHOW_TITLE)));
    d.Controls.push_back(Control("localName", LocalName, L"Static", text, CatalogText(catalog, IDS_SUP_LOCAL_NAME)));
    if (entry)
        d.Controls.push_back(Control("save", Save, L"Button", {"WS_CHILD", "WS_VISIBLE", "WS_TABSTOP", "BS_DEFPUSHBUTTON"},
                                     CatalogText(catalog, IDS_SUP_SAVE_KEY)));
    d.Controls.push_back(Control("close", IdClose, L"Button",
                                 {"WS_CHILD", "WS_VISIBLE", "WS_TABSTOP", entry ? "BS_PUSHBUTTON" : "BS_DEFPUSHBUTTON"},
                                 CatalogText(catalog, entry ? IDS_SUP_CANCEL : IDS_SUP_CLOSE)));
    return d;
}

std::wstring Wide(const std::string& utf8)
{
    return QString::fromUtf8(utf8.data(), static_cast<int>(utf8.size())).toStdWString();
}

std::string Utf8(const std::wstring& text)
{
    return QString::fromStdWString(text).toUtf8().toStdString();
}

}

QtSupportHub::QtSupportHub(const CLanguageCatalog& catalog, QWidget* owner)
    : QtDialogHost(HubTemplate(catalog), QtLightControls(), owner,
                   [&catalog](DialogLayout& layout, const QtGdiText& font, const DialogBaseUnits& base)
                   {
                       int buttons = 0;
                       for (size_t i = 2; i < layout.controls.size(); ++i)
                       {
                           const auto& item = *layout.controls[i].control;
                           int width = HubButtonWidth(font, base, item.Text);
                           if (item.Id == HubKey)
                               width = std::max(width, HubButtonWidth(font, base, CatalogText(catalog, IDS_SUP_DETAILS)));
                           buttons += width;
                       }
                       layout.clientWidth = std::max(layout.clientWidth - QtMessageBoxFrameWidth(), buttons + 4 * DialogMulDiv(5, base.y, 8));
                   }),
      catalog_(catalog), heading_(QtDialogFont(L"MS Shell Dlg", 10, 700, false))
{
    setObjectName(QStringLiteral("supportHub"));
    ControlAtIndex(0)->SetOwnFont(&heading_);
    KeepOwnFocus();
}

void QtSupportHub::Refresh(const Sally::Supporter::Preferences& state)
{
    using namespace Sally::Supporter;
    const auto certificate = VerifyCertificate(state.Token, NowUtc(), BuiltinPublicKeys());
    const auto text = [this](unsigned id)
    { return CatalogText(catalog_, id); };
    const auto body = text(IDS_SUP_INVITATION) + L"\n\n" + FormatSupporterSummary(certificate, text, Wide);
    ControlAtIndex(1)->SetText(body);
    Control(HubKey)->SetText(text(certificate.Authentic() ? IDS_SUP_DETAILS : IDS_SUP_ENTER));
    const auto& base = BaseUnits();
    const int gap = DialogMulDiv(5, base.y, 8);
    int y = gap;
    for (size_t index = 0; index < 2; ++index)
    {
        const auto size = static_cast<QtDialogStatic*>(ControlAtIndex(index))->WrapPlainText(ClientWidth() - 2 * gap);
        SetControlRectAt(index, QRect(QPoint(gap, y), size));
        y += size.height() + gap;
    }
    const int height = DialogMulDiv(14, base.y, 8);
    int right = ClientWidth() - 2;
    for (size_t index = 5; index-- > 2;)
    {
        const int width = HubButtonWidth(Text(), base, ControlAtIndex(index)->Text());
        SetControlRectAt(index, {right - width, y, width, height});
        right -= width + gap;
    }
    SetClientHeight(y + height + DialogMulDiv(3, base.y, 8));
    SetFocusToId(DialogIdCancel);
}

void QtSupportHub::Command(std::uint32_t id)
{
    if (id == HubOnline && online)
        online();
    else if (id == HubKey && key)
        key();
    else
        QtDialogHost::Command(id);
}

QtSupporterWindow::QtSupporterWindow(const CLanguageCatalog& catalog, Read read, Write write, bool enterKey,
                                     const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(WindowTemplate(catalog, enterKey || !Sally::Supporter::VerifyCertificate(
                                                         read ? read().Token : std::string(), Sally::Supporter::NowUtc(),
                                                         Sally::Supporter::BuiltinPublicKeys()).Authentic()),
                   painter, owner),
      catalog_(catalog), read_(std::move(read)), write_(std::move(write))
{
    setObjectName(QStringLiteral("supporterWindow"));
    SetHelpId(0);
    const Sally::Supporter::Preferences original = read_ ? read_() : Sally::Supporter::Preferences();
    const auto kept =
        Sally::Supporter::VerifyCertificate(original.Token, Sally::Supporter::NowUtc(), Sally::Supporter::BuiltinPublicKeys());
    entry_ = enterKey || !kept.Authentic();
    if (auto* title = dynamic_cast<QtDialogCheck*>(Control(Title)))
        title->SetChecked(original.ShowNameInTitle);
    ShowCandidate(entry_ ? Sally::Supporter::Certificate{} : kept);
    SetFocusToId(entry_ ? Input : IdClose);
    if (!entry_)
        if (auto* close = dynamic_cast<QtDialogPushButton*>(Control(IdClose)))
        {
            close->SetSallyButton(QtDialogPushButton::SallyDropDown);
            close->SetDropDown([this](const QRect&, bool) { ShowKeyMenu(); });
        }
}

void QtSupporterWindow::ShowKeyMenu()
{
    QtDialogControl* close = Control(IdClose);
    if (!openMenu_ || close == nullptr)
        return;
    auto* button = dynamic_cast<QtDialogPushButton*>(close);
    if (button != nullptr)
        button->SetDropPressed(true);
    const QRect global(mapToGlobal(close->Rect().topLeft()), close->Rect().size());
    QPointer<QtSupporterWindow> self(this);
    openMenu_({{KeyReplace, T(IDS_SUP_REPLACE)}, {KeyExport, T(IDS_SUP_EXPORT)}, {0, std::wstring()}, {KeyRemove, T(IDS_SUP_REMOVE)}},
              global, [self, button](unsigned id) {
                  if (self == nullptr)
                      return;
                  if (button != nullptr)
                      button->SetDropPressed(false);
                  if (id != 0)
                      QTimer::singleShot(0, self, [self, id] {
                          if (self != nullptr)
                              self->Command(id);
                      });
              });
}

void QtSupporterWindow::contextMenuEvent(QContextMenuEvent* event)
{
    QtDialogControl* close = Control(IdClose);
    const bool onClose = close != nullptr &&
                         (event->reason() == QContextMenuEvent::Mouse ? close->Rect().contains(event->pos())
                                                                      : FocusedId() == IdClose);
    if (!entry_ && onClose)
    {
        ShowKeyMenu();
        event->accept();
        return;
    }
    QtDialogHost::contextMenuEvent(event);
}

void QtSupporterWindow::ReplaceKey()
{
    QtSupporterWindow entry(catalog_, read_, write_, true, Painter(), this);
    entry.Execute();
    if (!entry.Changed() || !read_)
        return;
    changed_ = true;
    const Sally::Supporter::Preferences now = read_();
    ShowCandidate(Sally::Supporter::VerifyCertificate(now.Token, Sally::Supporter::NowUtc(), Sally::Supporter::BuiltinPublicKeys()));
    if (auto* title = dynamic_cast<QtDialogCheck*>(Control(Title)))
        title->SetChecked(now.ShowNameInTitle);
    Repaint();
}

void QtSupporterWindow::ExportKey()
{
    const auto certificate = Sally::Supporter::VerifyCertificate(read_ ? read_().Token : std::string(), Sally::Supporter::NowUtc(),
                                                                 Sally::Supporter::BuiltinPublicKeys());
    if (!certificate.Authentic())
    {
        if (QtDialogControl* c = Control(Hint))
            c->SetText(T(IDS_SUP_INVALID));
        Layout();
        return;
    }
    QPointer<QtSupporterWindow> self(this);
    const std::string token = certificate.Token;
    QtMessageBox::Start(T(IDS_SUP_TITLE), T(IDS_SUP_EXPORT_NOTICE), QtSystemIcon::Question, Painter(), this,
                        [self, token](int answer) {
                            if (self == nullptr || answer != 6)
                                return;
                            const QString path = QFileDialog::getSaveFileName(
                                self, QString::fromStdWString(self->T(IDS_SUP_EXPORT)), QStringLiteral("supporter.sally-license"),
                                QString::fromStdWString(self->T(IDS_SUP_KEY_FILE)) + QStringLiteral(" (*.sally-license)"));
                            if (path.isEmpty())
                                return;
                            QFile file(path);
                            const QByteArray bytes = QByteArray::fromStdString(token + "\n");
                            if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) || file.write(bytes) != bytes.size())
                            {
                                if (QtDialogControl* c = self->Control(Hint))
                                    c->SetText(self->T(IDS_SUP_WRITE_FAILED));
                                self->Layout();
                            }
                        },
                        QtMessageBoxButtons::YesNoDefaultNo);
}

void QtSupporterWindow::RemoveKey()
{
    QPointer<QtSupporterWindow> self(this);
    QtMessageBox::Start(T(IDS_SUP_TITLE), T(IDS_SUP_REMOVE_CONFIRM), QtSystemIcon::Question, Painter(), this,
                        [self](int answer) {
                            if (self == nullptr || answer != 6 || !self->read_)
                                return;
                            auto next = self->read_();
                            next.Token.clear();
                            next.ShowNameInTitle = false;
                            if (self->Persist(next, Sally::Supporter::CertificateField | Sally::Supporter::TitleField))
                                self->End(static_cast<int>(IdClose));
                        },
                        QtMessageBoxButtons::YesNoDefaultNo);
}

std::wstring QtSupporterWindow::T(unsigned id) const
{
    return CatalogText(catalog_, id);
}

void QtSupporterWindow::ShowCandidate(Sally::Supporter::Certificate candidate)
{
    using Sally::Supporter::Status;
    candidate_ = std::move(candidate);
    const bool authentic = candidate_.Authentic();
    if (QtDialogControl* c = Control(Preview))
        c->SetText(authentic ? Wide(candidate_.Holder) : std::wstring());
    const unsigned status = candidate_.State == Status::Active ? IDS_SUP_ACTIVE
                            : candidate_.State == Status::NotYetValid ? IDS_SUP_FUTURE
                                                                      : IDS_SUP_EXPIRED;
    if (QtDialogControl* c = Control(StatusLabel))
        c->SetText(authentic ? T(status) : std::wstring());
    if (QtDialogControl* c = Control(DateLabels))
        c->SetText(T(IDS_SUP_SUPPORT_STARTS) + L"\n" + T(IDS_SUP_END_EXCLUSIVE));
    if (QtDialogControl* c = Control(DateValues))
        c->SetText(authentic ? Sally::Supporter::SupporterUtcDate(candidate_.ValidFrom) + L"\n" +
                                   Sally::Supporter::SupporterUtcDate(candidate_.ValidUntil)
                             : std::wstring());
    if (QtDialogControl* c = Control(Hint))
        c->SetText(candidate_.State == Status::Missing ? T(IDS_SUP_ENTRY_HINT) : T(IDS_SUP_INVALID));
    if (entry_)
        if (QtDialogControl* save = Control(Save))
            save->SetEnabled(authentic);
    Layout();
}

void QtSupporterWindow::ValidateInput()
{
    const QtDialogControl* input = Control(Input);
    ShowCandidate(Sally::Supporter::VerifyCertificate(Utf8(input ? input->Text() : std::wstring()), Sally::Supporter::NowUtc(),
                                                Sally::Supporter::BuiltinPublicKeys()));
}

void QtSupporterWindow::EditUpdated(std::uint32_t id)
{
    if (id == Input && entry_)
        ValidateInput();
}

void QtSupporterWindow::ImportFile()
{
    const QString path = QFileDialog::getOpenFileName(this, QString::fromStdWString(T(IDS_SUP_IMPORT)), QString(),
                                                      QString::fromStdWString(T(IDS_SUP_KEY_FILE)) +
                                                          QStringLiteral(" (*.sally-license);;* (*)"));
    if (path.isEmpty())
        return;
    QFile file(path);
    QByteArray bytes;
    if (file.open(QIODevice::ReadOnly))
        bytes = file.read(4097);
    const auto candidate = Sally::Supporter::VerifyCertificate(
        std::string_view(bytes.constData(), static_cast<size_t>(bytes.size())), Sally::Supporter::NowUtc(),
        Sally::Supporter::BuiltinPublicKeys(), true);
    if (!candidate.Authentic())
    {
        if (QtDialogControl* c = Control(Hint))
            c->SetText(T(IDS_SUP_INVALID));
        Layout();
        return;
    }
    if (QtDialogControl* input = Control(Input))
        input->SetText(Wide(candidate.Token));
    ValidateInput();
}

bool QtSupporterWindow::Persist(const Sally::Supporter::Preferences& next, unsigned fields)
{
    if (!write_ || !write_(next, fields))
    {
        if (QtDialogControl* c = Control(Hint))
            c->SetText(T(IDS_SUP_WRITE_FAILED));
        Layout();
        return false;
    }
    changed_ = true;
    return true;
}

void QtSupporterWindow::Clicked(std::uint32_t id)
{
    if (id != Title || entry_ || !read_)
        return;
    auto* box = dynamic_cast<QtDialogCheck*>(Control(Title));
    auto next = read_();
    const bool previous = next.ShowNameInTitle;
    next.ShowNameInTitle =
        Sally::Supporter::VerifyCertificate(next.Token, Sally::Supporter::NowUtc(), Sally::Supporter::BuiltinPublicKeys())
            .Authentic() &&
        box != nullptr && box->Checked();
    const bool saved = Persist(next, Sally::Supporter::TitleField);
    if (box != nullptr)
        box->SetChecked(saved ? next.ShowNameInTitle : previous);
    Repaint();
}

void QtSupporterWindow::Command(std::uint32_t id)
{
    if (id == Import && entry_)
    {
        ImportFile();
        return;
    }
    if (id == Save && entry_)
    {
        ValidateInput();
        if (!candidate_.Authentic() || !read_)
            return;
        auto next = read_();
        next.ShowNameInTitle = Sally::Supporter::VerifyCertificate(next.Token, Sally::Supporter::NowUtc(),
                                                                   Sally::Supporter::BuiltinPublicKeys())
                                   .Authentic() &&
                               next.ShowNameInTitle;
        next.Token = candidate_.Token;
        if (Persist(next, Sally::Supporter::CertificateField | Sally::Supporter::TitleField))
            End(static_cast<int>(Save));
        return;
    }
    if (id == IdClose || id == DialogIdCancel)
    {
        End(static_cast<int>(IdClose));
        return;
    }
    if (!entry_ && id == KeyReplace)
        return ReplaceKey();
    if (!entry_ && id == KeyExport)
        return ExportKey();
    if (!entry_ && id == KeyRemove)
        return RemoveKey();
    QtDialogHost::Command(id);
}

void QtSupporterWindow::ClientResized()
{
    Layout();
}

void QtSupporterWindow::Layout()
{
    const int dpi = logicalDpiX();
    auto px = [dpi](int n) { return n * dpi / 96; };
    const QFontMetrics metrics(font());
    const int margin = px(20), gap = px(10), width = std::max(px(100), this->width() - 2 * margin);
    const int line = metrics.height(), button = std::max(px(28), line + px(10));
    auto height = [&](const std::wstring& text, int w) {
        return metrics.boundingRect(QRect(0, 0, w, 10000), Qt::TextWordWrap,
                                    text.empty() ? QStringLiteral(" ") : QString::fromStdWString(text))
            .height();
    };
    auto textOf = [&](std::uint32_t id) {
        const QtDialogControl* c = Control(id);
        return c ? c->Text() : std::wstring();
    };
    auto buttonWidth = [&](std::uint32_t id) {
        QString text = QString::fromStdWString(textOf(id));
        text.remove(QLatin1Char('&'));
        return std::max(px(90), metrics.horizontalAdvance(text) + px(28));
    };
    auto place = [&](std::uint32_t id, bool show, int x, int y, int w, int h) {
        if (QtDialogControl* c = Control(id))
        {
            c->SetVisible(show);
            if (show)
                c->SetRect(QRect(x, y, w, h));
        }
    };
    const int footer = this->height() - margin - button;
    const int closeWidth = buttonWidth(IdClose) + (entry_ ? 0 : 22);
    place(IdClose, true, this->width() - margin - closeWidth, footer, closeWidth, button);
    if (entry_)
        place(Save, true, this->width() - margin - closeWidth - gap - buttonWidth(Save), footer, buttonWidth(Save), button);
    int y = margin;
    const bool authentic = candidate_.Authentic();
    const int inner = width - (entry_ ? px(24) : 0);
    const int nameHeight = authentic ? height(textOf(Preview), inner) : 0;
    const int statusHeight = authentic ? height(textOf(StatusLabel), inner) : 0;
    const int dateLabelWidth = std::min(px(150), inner / 2);
    const int datesHeight = authentic ? std::max(height(textOf(DateLabels), dateLabelWidth),
                                                 height(textOf(DateValues), inner - dateLabelWidth - gap))
                                      : 0;
    if (entry_)
    {
        const int labelHeight = height(textOf(PasteLabel), width);
        place(PasteLabel, true, margin, y, width, labelHeight);
        y += labelHeight + px(8);
        const int previewHeight = authentic ? nameHeight + statusHeight + datesHeight + px(32) : px(72);
        const int inputHeight = std::max(px(46), std::min(px(90), footer - y - button - previewHeight - px(44)));
        place(Input, true, margin, y, width, inputHeight);
        y += inputHeight + gap;
        const int importWidth = buttonWidth(Import);
        place(Import, true, margin, y, importWidth, button);
        place(ImportHint, true, margin + importWidth + gap, y + px(3), std::max(px(20), width - importWidth - gap), button);
        y += button + px(16) + px(10);
    }
    else
    {
        for (std::uint32_t id : std::initializer_list<std::uint32_t>{PasteLabel, Input, Import, ImportHint})
            place(id, false, 0, 0, 0, 0);
    }
    const int x = margin + (entry_ ? px(12) : 0);
    place(Hint, entry_ && !authentic, x, y, inner, height(textOf(Hint), inner));
    place(Preview, authentic, x, y, inner, nameHeight);
    if (authentic)
        y += nameHeight + px(4);
    place(StatusLabel, authentic, x, y, inner, statusHeight);
    if (authentic)
        y += statusHeight + px(12);
    place(DateLabels, authentic, x, y, dateLabelWidth, datesHeight);
    place(DateValues, authentic, x + dateLabelWidth + gap, y, std::max(px(20), inner - dateLabelWidth - gap), datesHeight);
    y += datesHeight + px(24);
    const int titleHeight = height(textOf(Title), width - px(24)) + px(4);
    place(Title, !entry_, margin, y, width, titleHeight);
    y += titleHeight + px(4);
    place(LocalName, !entry_, margin + px(24), y, width - px(24), height(textOf(LocalName), width - px(24)));
    Repaint();
}
}
