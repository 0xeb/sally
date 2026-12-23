// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtUpdateWindow.h"
#include "QtDialogControls.h"
#include "../platform/QtPlatformServices.h"
#include "common/lang/DialogTypeface.h"
#include "common/supporter/Supporter.rh"
#include "common/update/DisplayContent.h"
#include "common/update/GitHubRelease.h"
#include "plugins/shared/spl_vers.h"
#include "salupdate/salupdate.rh"

#include <QFontMetrics>
#include <QPointer>
#include <QIcon>
#include <QProcess>

#include <QFile>

#include <algorithm>
#include <cwctype>

namespace sally::qt
{
namespace
{
std::wstring NotesText(const std::wstring& display)
{
    std::wstring text;
    for (size_t i = 0; i < display.size(); ++i)
    {
        if (display[i] == L'\r')
        {
            if (i + 1 < display.size() && display[i + 1] == L'\n')
                ++i;
            text += L"\r\n";
        }
        else
            text += display[i];
    }
    while (!text.empty() && (text.back() == L'\n' || text.back() == L'\r'))
        text.pop_back();
    return text;
}
constexpr const char* ProgramVersion = VERSINFO_xstr(VERSINFO_SALAMANDER_MAJOR) "." VERSINFO_xstr(VERSINFO_SALAMANDER_MINORA) "."
    VERSINFO_xstr(VERSINFO_SALAMANDER_MINORB);

constexpr std::uint32_t IdHeadline = 100, IdInstalled = 101, IdLatest = 102, IdStatus = 103, IdNotes = 104,
                        IdInvitation = 105, IdSupport = 106, IdSupporter = 107, IdPage = 108, IdClose = 2;

SalLangControl Control(const char* name, std::uint32_t id, const wchar_t* cls, std::vector<std::string> style)
{
    SalLangControl c;
    c.Name = name;
    c.Id = id;
    c.Class = cls;
    c.Style = std::move(style);
    c.Rect = {0, 0, 10, 10};
    return c;
}

SalLangDialog WindowTemplate(const std::wstring& title, unsigned language)
{
    SalLangDialog d;
    d.Name = "SallyUpdate";
    d.Style = {"WS_POPUP", "WS_CAPTION", "WS_SYSMENU", "WS_THICKFRAME", "DS_SETFONT", "DS_FIXEDSYS"};
    d.Caption = title;
    d.HasFont = true;
    const auto localized = Sally::Appearance::LanguageDialogTypeface(language);
    d.Font.Face = localized.face != nullptr ? localized.face : L"MS Shell Dlg 2";
    d.Font.Size = 8;
    d.Font.Weight = 400;
    d.Rect = {0, 0, 480, 160};
    const std::vector<std::string> text = {"WS_CHILD", "WS_VISIBLE", "SS_LEFT", "SS_NOPREFIX"};
    d.Controls.push_back(Control("headline", IdHeadline, L"Static", text));
    d.Controls.push_back(Control("installed", IdInstalled, L"Static", text));
    d.Controls.push_back(Control("latest", IdLatest, L"Static", text));
    d.Controls.push_back(Control("status", IdStatus, L"Static", text));
    d.Controls.push_back(Control("notes", IdNotes, L"Edit",
                                 {"WS_CHILD", "WS_VISIBLE", "WS_BORDER", "WS_TABSTOP", "WS_VSCROLL", "ES_MULTILINE",
                                  "ES_READONLY"}));
    d.Controls.push_back(Control("invitation", IdInvitation, L"Static", text));
    const std::vector<std::string> button = {"WS_CHILD", "WS_VISIBLE", "WS_TABSTOP", "BS_PUSHBUTTON"};
    d.Controls.push_back(Control("support", IdSupport, L"Button", button));
    d.Controls.push_back(Control("supporter", IdSupporter, L"Button", button));
    d.Controls.push_back(Control("page", IdPage, L"Button", button));
    d.Controls.push_back(Control("close", IdClose, L"Button", {"WS_CHILD", "WS_VISIBLE", "WS_TABSTOP", "BS_DEFPUSHBUTTON"}));
    return d;
}

std::wstring Wide(const std::string& utf8)
{
    return QString::fromUtf8(utf8.data(), static_cast<int>(utf8.size())).toStdWString();
}

std::wstring PlainVersion(const std::string& tag)
{
    const std::wstring text = Wide(tag);
    return !text.empty() && (text[0] == L'v' || text[0] == L'V') ? text.substr(1) : text;
}

bool TrustedPage(const std::wstring& url)
{
    const std::wstring prefix = L"https://github.com/";
    if (url.size() <= prefix.size() || url.find_first_of(L" \"<>") != std::wstring::npos)
        return false;
    for (size_t i = 0; i < prefix.size(); i++)
        if (std::towlower(url[i]) != prefix[i])
            return false;
    return true;
}
}

QtUpdateWindow::QtUpdateWindow(std::shared_ptr<const CLanguageCatalog> updater, const CLanguageCatalog& sally,
                               bool offerSupport, const std::wstring& feedUrl, const QtControlPainter& painter,
                               QWidget* owner)
    : QtDialogHost(WindowTemplate(updater ? [&] {
          const auto* t = updater->FindStringPointer(IDS_UPDATER_TITLE);
          return t ? *t : std::wstring(L"Sally Update");
      }() : std::wstring(L"Sally Update"), sally.LangId()), painter, owner),
      updater_(std::move(updater)), sally_(sally), offerSupport_(offerSupport), feedUrl_(feedUrl)
{
    setObjectName(QStringLiteral("updateWindow"));
    setWindowIcon(owner != nullptr && !owner->windowIcon().isNull()
                      ? owner->windowIcon()
                      : QIcon(QStringLiteral(":/sally/main-icon")));
    SetHelpId(0);
    MakeModelessWindow();
    if (QtDialogControl* c = QtDialogHost::Control(IdSupport))
        c->SetText(S(IDS_SUP_SUPPORT));
    if (QtDialogControl* c = QtDialogHost::Control(IdSupporter))
        c->SetText(S(IDS_SUP_ENTER));
    if (QtDialogControl* c = QtDialogHost::Control(IdInvitation))
        c->SetText(S(IDS_SUP_INVITATION));
    if (QtDialogControl* c = QtDialogHost::Control(IdPage))
        c->SetText(U(IDS_UPDATER_RELEASE_PAGE_BUTTON));
    if (QtDialogControl* c = QtDialogHost::Control(IdClose))
        c->SetText(U(IDS_UPDATER_CLOSE_BUTTON));
    Show(View::Checking);
}

QtUpdateWindow::~QtUpdateWindow()
{
    if (fetch_ != nullptr)
    {
        fetch_->disconnect();
        fetch_->kill();
        fetch_->waitForFinished(1000);
        delete fetch_;
    }
}

std::wstring QtUpdateWindow::U(unsigned id) const
{
    const std::wstring* text = updater_ ? updater_->FindStringPointer(id) : nullptr;
    return text ? *text : std::wstring();
}

std::wstring QtUpdateWindow::S(unsigned id) const
{
    const std::wstring* text = sally_.FindStringPointer(id);
    return text ? *text : std::wstring();
}

std::wstring QtUpdateWindow::Format(unsigned id, const std::wstring& value) const
{
    std::wstring text = U(id);
    const size_t at = text.find(L"%s");
    if (at != std::wstring::npos)
        text.replace(at, 2, value);
    return text;
}

void QtUpdateWindow::Check()
{
    fetch_ = new QProcess();
    fetch_->setProcessEnvironment(QtPlatformExternalEnvironment());
    fetch_->setProgram(QStringLiteral("curl"));
    fetch_->setArguments({QStringLiteral("--fail"), QStringLiteral("--silent"), QStringLiteral("--show-error"),
                          QStringLiteral("--location"), QStringLiteral("--proto"), QStringLiteral("=https"),
                          QStringLiteral("--max-time"), QStringLiteral("30"), QStringLiteral("--max-filesize"),
                          QStringLiteral("1048576"), QStringLiteral("--header"),
                          QStringLiteral("Accept: application/vnd.github+json"), QStringLiteral("--user-agent"),
                          QStringLiteral("Sally-Updater"), QString::fromStdWString(feedUrl_)});
    QPointer<QtUpdateWindow> self(this);
    QObject::connect(fetch_, &QProcess::errorOccurred, fetch_, [self](QProcess::ProcessError error) {
        if (self != nullptr && error == QProcess::FailedToStart)
            self->Answered(-1, false, {}, {});
    });
    QObject::connect(fetch_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), fetch_,
                     [self](int code, QProcess::ExitStatus status) {
                         if (self == nullptr || self->fetch_ == nullptr)
                             return;
                         const std::string body = self->fetch_->readAllStandardOutput().toStdString();
                         const std::string error = self->fetch_->readAllStandardError().trimmed().toStdString();
                         self->Answered(status == QProcess::NormalExit ? code : -2, true, body, error);
                     });
    fetch_->start();
}

void QtUpdateWindow::ShowWhatsNew(const std::wstring& installRoot)
{
    const std::wstring version = Wide(ProgramVersion);
    setWindowTitle(QString::fromStdWString(S(IDS_SUP_WHATS_NEW) + L" \u2014 Sally " + version));
    if (QtDialogControl* c = QtDialogHost::Control(IdInstalled))
        c->SetText(Format(IDS_UPDATER_INSTALLED_VERSION, version));
    std::wstring notes;
    QFile file(QString::fromStdWString(installRoot) + QStringLiteral("/doc/release-metadata.json"));
    if (file.size() <= 512 * 1024 && file.open(QIODevice::ReadOnly))
    {
        const QByteArray bytes = file.readAll();
        Sally::Update::DisplayContent bundle;
        if (Sally::Update::ParseReleaseMetadata(std::string_view(bytes.constData(), static_cast<size_t>(bytes.size())),
                                                ProgramVersion, bundle))
            notes = Sally::Update::BuildMarkdownDisplay(
                        Sally::Update::SelectReleaseNotes(bundle, std::string("v") + ProgramVersion).Markdown)
                        .Text;
    }
    if (QtDialogControl* c = QtDialogHost::Control(IdNotes))
        c->SetText(notes.empty() ? S(IDS_SUP_NO_NOTES) : NotesText(notes));
    offline_ = true;
    Show(View::UpToDate);
    if (QtDialogControl* c = QtDialogHost::Control(IdHeadline))
        c->SetText(S(IDS_SUP_WHATS_NEW));
    Layout();
}

void QtUpdateWindow::Answered(int exitCode, bool started, const std::string& body, const std::string& error)
{
    if (fetch_ != nullptr)
    {
        fetch_->deleteLater();
        fetch_ = nullptr;
    }
    std::wstring reason;
    if (!started)
        reason = L"curl could not be started (is it installed?)";
    else if (exitCode != 0)
        reason = error.empty() ? L"curl ended with " + std::to_wstring(exitCode) : Wide(error);
    else
    {
        Sally::Update::ReleaseCheckResult result;
        std::string why;
        if (Sally::Update::BuildReleaseCheckResult(body.data(), body.size(), ProgramVersion,
                                                   Sally::Update::BuildPlatform(), result, why))
        {
            if (QtDialogControl* c = QtDialogHost::Control(IdInstalled))
                c->SetText(Format(IDS_UPDATER_INSTALLED_VERSION, Wide(ProgramVersion)));
            if (QtDialogControl* c = QtDialogHost::Control(IdLatest))
                c->SetText(Format(IDS_UPDATER_RELEASE_VERSION, PlainVersion(result.LatestVersion)));
            if (QtDialogControl* c = QtDialogHost::Control(IdNotes))
                c->SetText(NotesText(Sally::Update::BuildMarkdownDisplay(result.ReleaseNotes).Text));
            releasePage_ = Wide(result.ReleasePageUrl);
            if (QtDialogControl* c = QtDialogHost::Control(IdStatus))
                c->SetText(result.UpdateAvailable && !result.CanInstall ? U(IDS_UPDATER_NOT_INSTALLABLE) : std::wstring());
            Show(result.UpdateAvailable ? View::Newer : View::UpToDate);
            if (silent_)
            {
                if (result.UpdateAvailable)
                    Open(nullptr);
                SilentEnd(result.UpdateAvailable ? 1 : 0);
            }
            return;
        }
        reason = Wide(why);
    }
    if (QtDialogControl* c = QtDialogHost::Control(IdStatus))
        c->SetText(Format(IDS_UPDATER_CHECK_FAILED, reason));
    Show(View::Failed);
    if (silent_)
        SilentEnd(2);
}

void QtUpdateWindow::CheckSilently()
{
    silent_ = true;
    Check();
}

void QtUpdateWindow::SilentEnd(int exitCode)
{
    const auto done = silentDone;
    if (done)
        done(exitCode);
    if (!isVisible())
        deleteLater();
}

void QtUpdateWindow::Show(View view)
{
    view_ = view;
    if (QtDialogControl* c = QtDialogHost::Control(IdHeadline))
        c->SetText(view == View::Checking ? U(IDS_UPDATER_CHECKING)
                   : view == View::Newer  ? U(IDS_UPDATER_NEWER)
                   : view == View::UpToDate ? U(IDS_UPDATER_LATEST)
                                            : std::wstring());
    Layout();
}

void QtUpdateWindow::ClientResized()
{
    Layout();
}

void QtUpdateWindow::Layout()
{
    const int dpi = logicalDpiX();
    auto px = [dpi](int n) { return n * dpi / 96; };
    const QFontMetrics metrics(font());
    const int margin = px(12), width = std::max(px(100), this->width() - 2 * margin);
    const int line = metrics.height(), button = std::max(px(26), line + px(10));
    auto height = [&](std::uint32_t id) {
        const QtDialogControl* c = QtDialogHost::Control(id);
        const QString text = c ? QString::fromStdWString(c->Text()) : QString();
        return metrics.boundingRect(QRect(0, 0, width, 10000), Qt::TextWordWrap, text.isEmpty() ? QStringLiteral(" ") : text).height();
    };
    auto buttonWidth = [&](std::uint32_t id) {
        const QtDialogControl* c = QtDialogHost::Control(id);
        QString text = c ? QString::fromStdWString(c->Text()) : QString();
        text.remove(QLatin1Char('&'));
        return std::max(px(90), metrics.horizontalAdvance(text) + px(28));
    };
    auto place = [&](std::uint32_t id, bool show, int x, int y, int w, int h) {
        if (QtDialogControl* c = QtDialogHost::Control(id))
        {
            c->SetVisible(show);
            if (show)
                c->SetRect(QRect(x, y, w, h));
        }
    };
    const bool release = view_ == View::Newer || view_ == View::UpToDate;
    int y = margin;
    const int headline = height(IdHeadline);
    place(IdHeadline, view_ != View::Failed, margin, y, width, headline);
    if (view_ != View::Failed)
        y += headline + px(8);
    place(IdInstalled, release, margin, y, width, line);
    if (release)
        y += line + px(3);
    place(IdLatest, release && !offline_, margin, y, width, line);
    if (release && !offline_)
        y += line + px(6);
    const QtDialogControl* statusControl = QtDialogHost::Control(IdStatus);
    const bool status = statusControl != nullptr && !statusControl->Text().empty() && view_ != View::Checking;
    const int statusHeight = status ? height(IdStatus) + px(4) : 0;
    place(IdStatus, status, margin, y, width, statusHeight);
    y += statusHeight;
    const bool support = release && offerSupport_;
    const int footer = this->height() - margin - button;
    const bool supportFits = buttonWidth(IdSupport) + buttonWidth(IdSupporter) + px(8) <= width;
    const int invitation = support ? height(IdInvitation) + px(8) : 0;
    const int supportBlock = support ? invitation + (supportFits ? button : 2 * button + px(6)) + px(10) : 0;
    const int notesBottom = footer - px(10) - supportBlock;
    place(IdNotes, release, margin, y, width, std::max(px(20), notesBottom - y));
    int sy = notesBottom + px(10);
    place(IdInvitation, support, margin, sy, width, invitation - px(8));
    sy += invitation;
    place(IdSupport, support, margin, sy, buttonWidth(IdSupport), button);
    if (supportFits)
        place(IdSupporter, support, margin + buttonWidth(IdSupport) + px(8), sy, buttonWidth(IdSupporter), button);
    else
        place(IdSupporter, support, margin, sy + button + px(6), buttonWidth(IdSupporter), button);
    int right = this->width() - margin;
    const int closeWidth = buttonWidth(IdClose);
    place(IdClose, true, right - closeWidth, footer, closeWidth, button);
    right -= closeWidth + px(8);
    const bool page = view_ != View::Checking && !releasePage_.empty();
    place(IdPage, page, right - buttonWidth(IdPage), footer, buttonWidth(IdPage), button);
    Repaint();
}

void QtUpdateWindow::Command(std::uint32_t id)
{
    if (id == IdSupport)
    {
        if (supportSally)
            supportSally();
        return;
    }
    if (id == IdSupporter)
    {
        if (supporterKey)
            supporterKey();
        return;
    }
    if (id == IdPage)
    {
        if (openAddress && TrustedPage(releasePage_))
            openAddress(releasePage_);
        return;
    }
    if (id == IdClose)
    {
        End(static_cast<int>(id));
        return;
    }
    QtDialogHost::Command(id);
}
}
