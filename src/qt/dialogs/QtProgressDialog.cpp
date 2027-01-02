// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtProgressDialog.h"

#include "QtDialogControls.h"
#include "QtMessageBox.h"
#include "../platform/QtPlatformServices.h"
#include "lang/lang.rh"
#include "texts.rh2"

#include <QApplication>
#include <QDateTime>
#include <QEvent>
#include <QElapsedTimer>

#include <algorithm>
#include <cstdlib>
#include <cstring>

#if defined(Q_OS_LINUX)
#include <QGuiApplication>
#include <QWindow>
#include <QtGui/qguiapplication_platform.h>

#include <dlfcn.h>
#include <xcb/xcb.h>
#endif

namespace sally::qt
{
namespace
{
constexpr DWORD StatusPeriod = 500;

std::wstring String(const CLanguageCatalog& catalog, unsigned id)
{
    std::wstring s;
    catalog.FindString(id, s);
    return s;
}

void SetUrgency(QWidget* widget, bool urgent)
{
#if defined(Q_OS_LINUX) && QT_CONFIG(xcb)
    auto* x11 = qApp != nullptr ? qApp->nativeInterface<QNativeInterface::QX11Application>() : nullptr;
    QWindow* window = widget->windowHandle();
    if (x11 == nullptr || x11->connection() == nullptr || window == nullptr)
        return;
    using GetProperty = xcb_get_property_cookie_t (*)(xcb_connection_t*, uint8_t, xcb_window_t, xcb_atom_t, xcb_atom_t,
                                                      uint32_t, uint32_t);
    using GetReply = xcb_get_property_reply_t* (*)(xcb_connection_t*, xcb_get_property_cookie_t, xcb_generic_error_t**);
    using Value = void* (*)(const xcb_get_property_reply_t*);
    using Length = int (*)(const xcb_get_property_reply_t*);
    using ChangeProperty = xcb_void_cookie_t (*)(xcb_connection_t*, uint8_t, xcb_window_t, xcb_atom_t, xcb_atom_t,
                                                 uint8_t, uint32_t, const void*);
    using Flush = int (*)(xcb_connection_t*);
    static void* const xcb = dlopen("libxcb.so.1", RTLD_NOW | RTLD_NOLOAD);
    if (xcb == nullptr)
        return;
    auto get = reinterpret_cast<GetProperty>(dlsym(xcb, "xcb_get_property"));
    auto reply = reinterpret_cast<GetReply>(dlsym(xcb, "xcb_get_property_reply"));
    auto value = reinterpret_cast<Value>(dlsym(xcb, "xcb_get_property_value"));
    auto length = reinterpret_cast<Length>(dlsym(xcb, "xcb_get_property_value_length"));
    auto change = reinterpret_cast<ChangeProperty>(dlsym(xcb, "xcb_change_property"));
    auto flush = reinterpret_cast<Flush>(dlsym(xcb, "xcb_flush"));
    if (!get || !reply || !value || !length || !change || !flush)
        return;
    xcb_connection_t* c = x11->connection();
    const auto id = static_cast<xcb_window_t>(window->winId());
    constexpr xcb_atom_t WmHints = 35;
    constexpr uint32_t UrgencyHint = 1u << 8;
    uint32_t hints[9] = {};
    if (xcb_get_property_reply_t* r = reply(c, get(c, 0, id, WmHints, WmHints, 0, 9), nullptr))
    {
        const int bytes = length(r);
        std::memcpy(hints, value(r), static_cast<size_t>(std::min<int>(bytes, sizeof hints)));
        std::free(r);
    }
    hints[0] = urgent ? (hints[0] | UrgencyHint) : (hints[0] & ~UrgencyHint);
    change(c, XCB_PROP_MODE_REPLACE, id, WmHints, WmHints, 32, 9, hints);
    flush(c);
#else
    (void)widget;
    (void)urgent;
#endif
}

DWORD TickCount()
{
    static QElapsedTimer clock = [] {
        QElapsedTimer t;
        t.start();
        return t;
    }();
    return static_cast<DWORD>(clock.elapsed());
}
}

const SalLangDialog* QtProgressDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_PROGRESSDLG);
}

QtProgressDialog::QtProgressDialog(const CLanguageCatalog& catalog, const std::wstring& caption, wchar_t separator,
                                   const QtControlPainter& painter, QWidget* centreOn, Callbacks callbacks, bool showStatus)
    : QtDialogHost(*Template(catalog), painter, centreOn,
                   [showStatus](DialogLayout& layout, const QtGdiText&, const DialogBaseUnits&) {
                       if (showStatus)
                           return;
                       int height = 0;
                       for (DialogControlLayout& item : layout.controls)
                           if (item.control->Id == IDT_STATUS)
                           {
                               height = item.rect.cy;
                               item.style &= ~0x10000000u;
                           }
                       for (DialogControlLayout& item : layout.controls)
                           if (item.control->Id == IDB_MINIMIZE || item.control->Id == IDB_PAUSERESUME || item.control->Id == 2)
                               item.rect.y -= height;
                       layout.clientHeight -= height;
                   }),
      catalog_(catalog),
      caption_(caption),
      separator_(separator),
      centreOn_(centreOn),
      callbacks_(std::move(callbacks)),
      showStatus_(showStatus)
{
    setParent(nullptr, Qt::Window | Qt::MSWindowsFixedSizeDialogHint | Qt::WindowTitleHint | Qt::WindowSystemMenuHint |
                           Qt::WindowMinimizeButtonHint | Qt::WindowCloseButtonHint);
    setWindowModality(Qt::NonModal);
    if (QtDialogControl* pause = Control(IDB_PAUSERESUME))
        pause->SetText(String(catalog, IDS_PROGDLGPAUSE));
    file_ = ReplaceControl<QtDialogProgressBar>(IDF_OPERATION);
    total_ = ReplaceControl<QtDialogProgressBar>(IDF_SUMMARY);
    if (auto* pause = dynamic_cast<QtDialogPushButton*>(Control(IDB_PAUSERESUME)); pause != nullptr && showStatus)
    {
        pause->SetSallyButton(QtDialogPushButton::SallyDropDown);
        pause->SetDropDown([this](const QRect& button, bool keyboard) { DropMenu(button, keyboard); });
    }
    for (const std::uint32_t id : {static_cast<std::uint32_t>(IDS_OPERATION), static_cast<std::uint32_t>(IDT_STATUS)})
        if (auto* text = dynamic_cast<QtDialogStatic*>(Control(id)))
            text->SetSallyText(true);
    UpdateTitle();
    statusTimer_.setInterval(static_cast<int>(StatusPeriod));
    QObject::connect(&statusTimer_, &QTimer::timeout, this, [this] { UpdateStatus(); });
}

void QtProgressDialog::Show()
{
    Open(nullptr);
    UpdateStatus();
    UpdateTaskbar();
    statusTimer_.start();
}

void QtProgressDialog::changeEvent(QEvent* event)
{
    QtDialogHost::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange && isMinimized() != minimized_)
    {
        minimized_ = isMinimized();
        if (callbacks_.minimized)
            callbacks_.minimized(minimized_);
    }
}

void QtProgressDialog::Finish()
{
    statusTimer_.stop();
    End(1);
}

void QtProgressDialog::SetOperation(const std::wstring& operation, const std::wstring& source, const std::wstring& preposition,
                                    const std::wstring& target)
{
    if (QtDialogControl* text = Control(IDS_OPERATION))
        text->SetText(operation);
    SetPathText(IDS_SOURCE, source, separator_);
    if (QtDialogControl* text = Control(IDS_PREPOSITION))
        text->SetText(preposition);
    SetPathText(IDS_TARGET, target, separator_);
    Repaint();
}

QtProgressDialog::~QtProgressDialog()
{
    QtPlatformTaskbarProgress(static_cast<std::uintptr_t>(winId()), -1, false);
}

void QtProgressDialog::UpdateTaskbar()
{
    const bool paused = paused_;
    if (property("taskbarProgress").toInt() == summary_ && property("taskbarPaused").toBool() == paused &&
        property("taskbarProgress").isValid())
        return;
    setProperty("taskbarProgress", summary_);
    setProperty("taskbarPaused", paused);
    QtPlatformTaskbarProgress(static_cast<std::uintptr_t>(winId()), summary_, paused);
}

void QtProgressDialog::SetProgress(int file, int total)
{
    if (file_ != nullptr)
        file_->SetProgress(file);
    if (total_ != nullptr)
        total_->SetProgress(total);
    if (total != summary_)
    {
        summary_ = total;
        UpdateTitle();
    }
}

void QtProgressDialog::SetAsking(bool asking)
{
    if (asking && isMinimized())
    {
        const bool was = testAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_ShowWithoutActivating, true);
        showNormal();
        setAttribute(Qt::WA_ShowWithoutActivating, was);
        UpdateTitle();
    }
    if (asking && !isActiveWindow())
    {
        QApplication::alert(this);
        SetUrgency(this, true);
        urgent_ = true;
        setProperty("alerts", property("alerts").toInt() + 1);
    }
    else if (!asking && urgent_)
    {
        SetUrgency(this, false);
        urgent_ = false;
    }
    asking_ = asking;
    UpdateStatus();
}

void QtProgressDialog::UpdateTitle()
{
    const std::wstring title =
        paused_ ? ProgressPausedTitle(String(catalog_, autoPaused_ ? IDS_PROGDLGQUEUEPAUSED : IDS_PROGDLGPAUSED),
                                      autoPaused_ && !queueSubject_.empty() ? queueSubject_ : caption_)
                : ProgressTitle(summary_, caption_);
    if (windowTitle().toStdWString() != title)
        setWindowTitle(QString::fromStdWString(title));
    UpdateTaskbar();
}

void QtProgressDialog::UpdateStatus()
{
    QtDialogControl* status = Control(IDT_STATUS);
    if (status == nullptr || !callbacks_.status || !showStatus_)
        return;
    ProgressStatusInput in = callbacks_.status();
    in.running = !paused_ && !asking_ && !askingCancel_ && !menuOpen_;
    ProgressStatusFormats f;
    f.copied = String(catalog_, IDS_PROGDLGSTATUSCOPY);
    f.moved = String(catalog_, IDS_PROGDLGSTATUSMOVE);
    f.speed = String(catalog_, IDS_PROGDLGTRRATE);
    f.speedLimit = String(catalog_, IDS_PROGDLGTRRATELIM);
    f.timeLeft = String(catalog_, IDS_PROGDLGTIMELEFT);
    f.hours = String(catalog_, IDS_PROGDLGHOURS);
    f.minutes = String(catalog_, IDS_PROGDLGMINUTES);
    f.seconds = String(catalog_, IDS_PROGDLGSECS);
    f.size = callbacks_.size;
    const std::wstring text = ProgressStatusText(in, f, pacing_, TickCount(), StatusPeriod);
    if (status->Text() != text)
    {
        status->SetText(text);
        Repaint();
    }
}

void QtProgressDialog::DropMenu(const QRect& button, bool keyboard)
{
    if (menuOpen_ || !callbacks_.menu)
        return;
    menuOpen_ = true;
    auto* pause = dynamic_cast<QtDialogPushButton*>(Control(IDB_PAUSERESUME));
    if (pause != nullptr)
        pause->SetDropPressed(true);
    const bool wasPaused = paused_;
    if (!wasPaused && callbacks_.paused)
        callbacks_.paused(true);
    UpdateStatus();
    auto resume = [this, wasPaused]() {
        menuOpen_ = false;
        if (!wasPaused && !paused_ && callbacks_.paused)
            callbacks_.paused(false);
        UpdateStatus();
    };
    const QRect global(mapToGlobal(button.topLeft()), button.size());
    callbacks_.menu(global, keyboard, paused_, [this, pause, resume](unsigned id) {
        if (pause != nullptr)
            pause->SetDropPressed(false);
        if (id == 2 && callbacks_.speedLimit)
        {
            callbacks_.speedLimit(resume);
            return;
        }
        if (id == 3 && callbacks_.autoPause)
            callbacks_.autoPause();
        resume();
        if (id == 1)
            QTimer::singleShot(0, this, [this] { Command(IDB_PAUSERESUME); });
    });
}

void QtProgressDialog::SetPaused(bool paused)
{
    autoPaused_ = false;
    if (paused_ == paused)
    {
        UpdateTitle();
        return;
    }
    paused_ = paused;
    if (QtDialogControl* pause = Control(IDB_PAUSERESUME))
        pause->SetText(String(catalog_, paused ? IDS_PROGDLGRESUME : IDS_PROGDLGPAUSE));
    if (callbacks_.paused)
        callbacks_.paused(paused);
    if (callbacks_.queuePaused)
        callbacks_.queuePaused(paused);
    UpdateTitle();
    UpdateStatus();
    Repaint();
}

void QtProgressDialog::SetAutoPaused()
{
    paused_ = true;
    autoPaused_ = true;
    if (QtDialogControl* pause = Control(IDB_PAUSERESUME))
        pause->SetText(String(catalog_, IDS_PROGDLGRESUME));
    if (callbacks_.paused)
        callbacks_.paused(true);
    UpdateTitle();
    UpdateStatus();
    Repaint();
    QTimer::singleShot(0, this, [this] { showMinimized(); });
}

void QtProgressDialog::StartAutoPaused(const std::wstring& from, const std::wstring& to)
{
    paused_ = true;
    autoPaused_ = true;
    if (QtDialogControl* pause = Control(IDB_PAUSERESUME))
        pause->SetText(String(catalog_, IDS_PROGDLGRESUME));
    if (callbacks_.paused)
        callbacks_.paused(true);
    if (!from.empty() && !to.empty())
        SetOperation(String(catalog_, IDS_COPYINGFROM), from, String(catalog_, IDS_COPYINGTO), to);
    UpdateTitle();
    UpdateStatus();
    Repaint();
}

void QtProgressDialog::Command(std::uint32_t id)
{
    if (id == IDB_PAUSERESUME)
    {
        SetPaused(!paused_);
        return;
    }
    if (id == IDB_MINIMIZE)
    {
        showMinimized();
        return;
    }
    if (id == 2)
    {
        if (askingCancel_)
            return;
        askingCancel_ = true;
        const bool wasPaused = paused_;
        if (!wasPaused && callbacks_.paused)
            callbacks_.paused(true);
        UpdateStatus();
        QtMessageBox::Start(String(catalog_, IDS_QUESTION), String(catalog_, IDS_CANCELOPERATION), QtSystemIcon::Question,
                            Painter(), this, [this, wasPaused](int answer) {
                                askingCancel_ = false;
                                if (answer == 6)
                                {
                                    if (QtDialogControl* pause = Control(IDB_PAUSERESUME))
                                        pause->SetEnabled(false);
                                    if (callbacks_.cancelled)
                                        callbacks_.cancelled();
                                    return;
                                }
                                if (!wasPaused && callbacks_.paused)
                                    callbacks_.paused(false);
                                UpdateStatus();
                            },
                            QtMessageBoxButtons::YesNo);
        return;
    }
    QtDialogHost::Command(id);
}
}
