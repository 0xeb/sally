// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtScrollBar.h"

#include <QMouseEvent>
#include <QPainter>

namespace sally::qt
{
QtScrollBar::QtScrollBar(bool vertical, QWidget* parent, bool windowScrollBar)
    : QWidget(parent),
      vertical_(vertical), windowScrollBar_(windowScrollBar)
{
    setMouseTracking(true);
    setCursor(Qt::ArrowCursor);
    repeat_.setSingleShot(false);
    QObject::connect(&repeat_, &QTimer::timeout, this, [this] { Repeat(); });
}

void QtScrollBar::SetInfo(const PaneScrollInfo& info)
{
    const ScrollBarInfo next = ScrollBarNormalized(info.min, info.max, info.page, info.pos, true);
    if (next.min == info_.min && next.max == info_.max && next.page == info_.page && next.pos == info_.pos &&
        next.disabled == info_.disabled)
        return;
    info_ = next;
    setProperty("scrollPos", info_.pos);
    setProperty("scrollDisabled", info_.disabled);
    update();
}

SalAccessibleNode QtScrollBar::AccessibleSelf() const
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::ScrollBar;
    node.rect = {0, 0, width(), height()};
    node.state.unavailable = info_.disabled || !isEnabled();
    return node;
}

void QtScrollBar::SetMetrics(int arrowMetric, int minThumb)
{
    arrowMetric_ = arrowMetric;
    minThumb_ = minThumb;
    update();
}

ScrollBarParts QtScrollBar::Parts() const
{
    ScrollBarParts parts = ScrollBarLayoutFor(Length(), arrowMetric_, minThumb_, info_);
    if (dragging_ && parts.thumbSize > 0)
        parts.thumbPos = trackPos_;
    return parts;
}

ScrollBarHit QtScrollBar::HitAt(const QPoint& p) const
{
    if (!rect().contains(p))
        return ScrollBarHit::Nowhere;
    return ScrollBarHitTest(Length(), ScrollBarLayoutFor(Length(), arrowMetric_, minThumb_, info_), Along(p));
}

void QtScrollBar::paintEvent(QPaintEvent*)
{
    QImage image(size(), QImage::Format_RGB32);
    if (image.isNull())
        return;
    image.fill(Qt::white);
    QtScrollBarLook look;
    look.vertical = vertical_;
    look.window = windowScrollBar_;
    look.parts = Parts();
    setProperty("thumbPos", look.parts.thumbPos);
    setProperty("thumbSize", look.parts.thumbSize);
    look.hot = hot_;
    look.pressed = dragging_ ? ScrollBarHit::Thumb : (pressed_ != ScrollBarHit::Nowhere && HitAt(last_) == pressed_ ? pressed_ : ScrollBarHit::Nowhere);
    look.dragging = dragging_;
    look.enabled = !info_.disabled && isEnabled();
    QtControls().ScrollBar(image, image.rect(), look);
    QPainter(this).drawImage(0, 0, image);
}

void QtScrollBar::Act(ScrollBarHit part)
{
    if (!scrolled_)
        return;
    switch (part)
    {
    case ScrollBarHit::TopArrow:
        scrolled_(PaneScroll::LineUp, 0);
        break;
    case ScrollBarHit::BottomArrow:
        scrolled_(PaneScroll::LineDown, 0);
        break;
    case ScrollBarHit::TopTrack:
        scrolled_(PaneScroll::PageUp, 0);
        break;
    case ScrollBarHit::BottomTrack:
        scrolled_(PaneScroll::PageDown, 0);
        break;
    default:
        break;
    }
}

void QtScrollBar::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || info_.disabled)
        return;
    last_ = event->position().toPoint();
    pressed_ = HitAt(last_);
    if (pressed_ == ScrollBarHit::Thumb)
    {
        const ScrollBarParts parts = ScrollBarLayoutFor(Length(), arrowMetric_, minThumb_, info_);
        dragging_ = true;
        dragOffset_ = Along(last_) - parts.thumbPos;
        trackPos_ = parts.thumbPos;
    }
    else if (pressed_ != ScrollBarHit::Nowhere)
    {
        Act(pressed_);
        repeat_.start(ScrollBarFirstDelayMs);
    }
    update();
}

void QtScrollBar::Repeat()
{
    repeat_.setInterval(ScrollBarRepeatDelayMs);
    if (pressed_ != ScrollBarHit::Nowhere && HitAt(last_) == pressed_)
        Act(pressed_);
    update();
}

void QtScrollBar::mouseMoveEvent(QMouseEvent* event)
{
    last_ = event->position().toPoint();
    if (dragging_)
    {
        const ScrollBarParts parts = ScrollBarLayoutFor(Length(), arrowMetric_, minThumb_, info_);
        const int maxPos = Length() - parts.arrowSize - parts.thumbSize;
        trackPos_ = std::clamp(Along(last_) - dragOffset_, parts.arrowSize, std::max(parts.arrowSize, maxPos));
        const int value = ScrollBarThumbValue(Length(), arrowMetric_, minThumb_, info_, trackPos_);
        if (scrolled_)
            scrolled_(PaneScroll::Position, value);
        update();
        return;
    }
    const ScrollBarHit hot = HitAt(last_);
    if (hot != hot_)
    {
        hot_ = hot;
        update();
    }
    if (pressed_ != ScrollBarHit::Nowhere)
        update();
}

void QtScrollBar::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return;
    repeat_.stop();
    if (dragging_)
    {
        dragging_ = false;
        const int value = ScrollBarThumbValue(Length(), arrowMetric_, minThumb_, info_, trackPos_);
        if (scrolled_)
            scrolled_(PaneScroll::Position, value);
    }
    pressed_ = ScrollBarHit::Nowhere;
    if (scrolled_)
        scrolled_(PaneScroll::None, 0);
    update();
}

void QtScrollBar::leaveEvent(QEvent*)
{
    if (hot_ != ScrollBarHit::Nowhere)
    {
        hot_ = ScrollBarHit::Nowhere;
        update();
    }
}
}
