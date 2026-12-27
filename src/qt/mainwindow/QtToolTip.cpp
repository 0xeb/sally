// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtToolTip.h"
#include "../platform/QtDpiImage.h"
#include "common/ui/DialogLayout.h"

#include <QApplication>
#include <QCursor>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QPointer>
#include <QScreen>

namespace sally::qt
{
QtToolTip::QtToolTip(const QtToolTipLook& look, QWidget* parent)
    : QWidget(parent, Qt::ToolTip | Qt::FramelessWindowHint),
      look_(look),
      text_(look.font)
{
    setObjectName("toolTip");
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    create();
    ToolTipModel::Host host;
    host.cursor = [](int& x, int& y) {
        const QPoint p = QCursor::pos();
        x = p.x();
        y = p.y();
    };
    host.ownerUnderCursor = [](std::uintptr_t owner) {
        const QWidget* w = reinterpret_cast<const QWidget*>(owner);
        return w != nullptr && w->isVisible() && w->rect().contains(w->mapFromGlobal(QCursor::pos()));
    };
    host.ownerActive = [](std::uintptr_t owner) {
        const QWidget* w = reinterpret_cast<const QWidget*>(owner);
        return w != nullptr && w->window()->isActiveWindow();
    };
    host.show = [this](std::uintptr_t owner, unsigned id, int x, int y, int& length) {
        return ShowAt(reinterpret_cast<QWidget*>(owner), id, x, y, length);
    };
    host.hide = [this]() { hide(); };
    host.shown = [this]() { return isVisible(); };
    host.setTimer = [this](int ms) { timer_.start(ms); };
    host.killTimer = [this]() { timer_.stop(); };
    const int doubleClick = look_.doubleClickTime;
    host.doubleClickTime = [doubleClick]() { return doubleClick; };
    model_ = std::make_unique<ToolTipModel>(std::move(host));
    timer_.setSingleShot(false);
    QObject::connect(&timer_, &QTimer::timeout, this, [this] { model_->OnTimer(); });
}

void QtToolTip::SetCurrent(QWidget* owner, unsigned id, std::function<std::wstring(unsigned)> text)
{
    if (owner != nullptr)
        textFor_ = std::move(text);
    if (ownerNow_ != owner)
    {
        QObject::disconnect(ownerGone_);
        ownerNow_ = owner;
        if (owner != nullptr)
            ownerGone_ = QObject::connect(owner, &QObject::destroyed, this, [this] {
                ownerNow_ = nullptr;
                textFor_ = {};
                model_->SetCurrent(0, 0, 0, 0);
            });
    }
    const QPoint p = QCursor::pos();
    model_->SetCurrent(reinterpret_cast<std::uintptr_t>(owner), id, p.x(), p.y());
}

bool QtToolTip::ShowAt(QWidget* owner, unsigned id, int x, int y, int& length)
{
    hide();
    const QPointer<QWidget> kept(owner);
    const auto textFor = textFor_;
    const std::wstring text = textFor ? textFor(id) : std::wstring();
    if (kept.isNull() || text.empty())
        return false;
    length = static_cast<int>(text.size());
    return Place(owner, text, x, y, look_.cursorHeight);
}

void QtToolTip::ShowHint(QWidget* owner, const std::wstring& text, int x, int y)
{
    SetCurrent(nullptr, 0, {});
    hide();
    if (owner == nullptr || text.empty() || !Place(owner, text, x, y, 0))
        return;
    hint_ = true;
    setProperty("hint", true);
    qApp->installEventFilter(this);
}

void QtToolTip::Track(QWidget* owner, const std::wstring& text, int x, int y)
{
    if (owner == nullptr || text.empty())
    {
        hide();
        return;
    }
    Place(owner, text, x, y, 0);
}

void QtToolTip::EndHint()
{
    hint_ = false;
    setProperty("hint", false);
    hide();
    if (swallowKey_ == 0)
        qApp->removeEventFilter(this);
}

bool QtToolTip::eventFilter(QObject* watched, QEvent* event)
{
    switch (event->type())
    {
    case QEvent::ShortcutOverride:
    case QEvent::KeyPress:
    {
        auto* key = static_cast<QKeyEvent*>(event);
        if (hint_)
        {
            swallowKey_ = event->type() == QEvent::ShortcutOverride ? key->key() : 0;
            EndHint();
            return true;
        }
        if (swallowKey_ != 0 && key->key() == swallowKey_)
        {
            if (event->type() == QEvent::KeyPress)
            {
                swallowKey_ = 0;
                qApp->removeEventFilter(this);
            }
            return true;
        }
        return false;
    }
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick:
    case QEvent::NonClientAreaMouseButtonPress:
        if (hint_)
            EndHint();
        return false;
    case QEvent::Close:
    case QEvent::Hide:
        if (hint_ && watched != this && watched->isWidgetType() && static_cast<QWidget*>(watched)->isWindow())
            EndHint();
        return false;
    case QEvent::ApplicationDeactivate:
    case QEvent::WindowDeactivate:
        if (hint_ && (event->type() == QEvent::ApplicationDeactivate || watched == window()))
            EndHint();
        return false;
    default:
        return false;
    }
}

bool QtToolTip::Place(QWidget* owner, const std::wstring& text, int x, int y, int cursorHeight)
{
    shownText_ = text;
    const std::vector<std::wstring> lines = DialogTextLines(text);
    int widest = 0;
    for (const std::wstring& line : lines)
        widest = std::max(widest, text_.PlainWidth(line));
    int width = 0, height = 0;
    ToolTipWindowSize(widest, text_.Metrics().height * static_cast<int>(lines.size()), width, height);
    const QScreen* screen = owner->screen();
    const QRect g = screen_.isValid() ? screen_ : screen != nullptr ? screen->geometry() : QRect();
    int px = 0, py = 0;
    ToolTipPlace(x, y, cursorHeight, width, height, {g.left(), g.top(), g.right() + 1, g.bottom() + 1}, px, py);
    setGeometry(px, py, width, height);
    show();
    update();
    return true;
}

void QtToolTip::paintEvent(QPaintEvent*)
{
    QImage image = MakePaintImage(size(), devicePixelRatioF());
    image.fill(QColor(look_.background.R, look_.background.G, look_.background.B));
    {
        QPainter painter(&image);
        painter.setPen(QColor(look_.border.R, look_.border.G, look_.border.B));
        painter.drawRect(0, 0, width() - 1, height() - 1);
    }
    int y = 1 + ToolTipTextY;
    for (const std::wstring& line : DialogTextLines(shownText_))
    {
        text_.DrawPlain(image, 1 + ToolTipTextX, y, line, QColor(look_.text.R, look_.text.G, look_.text.B));
        y += text_.Metrics().height;
    }
    QPainter(this).drawImage(0, 0, image);
}

void QtToolTip::setVisible(bool visible)
{
    QWidget::setVisible(visible);
    setProperty("text", visible ? QString::fromStdWString(shownText_) : QString());
}
}
