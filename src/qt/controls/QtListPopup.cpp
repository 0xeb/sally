// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtListPopup.h"
#include "common/PaneViewport.h"
#include "../platform/QtDpiImage.h"

#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QWheelEvent>

#include <algorithm>

namespace sally::qt
{
namespace
{
QColor Color(const SalRgb& c) { return QColor(c.R, c.G, c.B); }
}

QtListPopup::QtListPopup(const QtGdiText& text, const QtControlColors& colors, const std::vector<std::wstring>& items,
                         int selected, std::function<void(int)> done, QWidget* owner, std::function<void(int)> keyboardSelection)
    : QWidget(owner, Qt::Popup | Qt::FramelessWindowHint),
      text_(text),
      colors_(colors),
      items_(items),
      hot_(selected),
      done_(std::move(done)),
      keyboardSelection_(std::move(keyboardSelection))
{
    setObjectName("comboList");
    setMouseTracking(true);
    setAttribute(Qt::WA_DeleteOnClose, true);
}

int QtListPopup::RowHeight() const
{
    return text_.Metrics().height;
}

void QtListPopup::Open(const QRect& combo, int droppedHeight)
{
    const int rowHeight = std::max(1, RowHeight());
    const int room = std::max(rowHeight, droppedHeight - combo.height() - 2);
    visibleRows_ = std::max(1, std::min(static_cast<int>(items_.size()), room / rowHeight));
    if (visibleItems_ > 0)
        visibleRows_ = std::max(1, std::min(static_cast<int>(items_.size()), visibleItems_));
    const int height = visibleRows_ * rowHeight + 2;
    QRect placed(combo.left(), combo.bottom() + 1, combo.width(), height);
    if (QScreen* screen = QGuiApplication::screenAt(combo.center()))
    {
        const QRect work = screen->availableGeometry();
        if (placed.bottom() > work.bottom())
        {
            const int top = std::max(combo.top() - height, work.top());
            const int bottom = std::min(top + height, work.bottom() + 1);
            const int rows = std::max(1, std::min(visibleRows_, (bottom - top - 2) / rowHeight));
            visibleRows_ = rows;
            placed = QRect(combo.left(), top, combo.width(), rows * rowHeight + 2);
        }
        if (placed.right() > work.right())
            placed.moveLeft(std::max(work.left(), work.right() + 1 - placed.width()));
    }
    top_ = std::clamp(hot_ - visibleRows_ + 1, 0, std::max(0, static_cast<int>(items_.size()) - visibleRows_));
    if (hot_ < top_)
        top_ = std::max(0, hot_);
    setGeometry(placed);
    Publish();
    show();
    activateWindow();
    setFocus(Qt::PopupFocusReason);
}

bool QtListPopup::Scrolls() const
{
    return painter_ != nullptr && static_cast<int>(items_.size()) > visibleRows_;
}

QRect QtListPopup::BarRect() const
{
    return QRect(width() - 1 - scrollWidth_, 1, scrollWidth_, height() - 2);
}

ScrollBarInfo QtListPopup::BarInfo() const
{
    return ScrollBarNormalized(0, static_cast<int>(items_.size()) - 1, visibleRows_, top_, false);
}

void QtListPopup::ScrollTo(int top)
{
    top_ = std::clamp(top, 0, std::max(0, static_cast<int>(items_.size()) - visibleRows_));
    Publish();
    update();
}

void QtListPopup::wheelEvent(QWheelEvent* event)
{
    const int rows = PaneWheelLines(wheel_, event->angleDelta().y(), std::min(3, std::max(1, visibleRows_ - 1)));
    if (rows != 0)
        ScrollTo(top_ - rows);
}

int QtListPopup::RowAt(const QPoint& p) const
{
    const int right = Scrolls() ? BarRect().left() : width() - 1;
    if (p.x() < 1 || p.x() >= right || p.y() < 1 || p.y() >= height() - 1)
        return -1;
    const int row = top_ + (p.y() - 1) / std::max(1, RowHeight());
    return row < static_cast<int>(items_.size()) ? row : -1;
}

void QtListPopup::SetHot(int row)
{
    if (items_.empty())
        return;
    row = std::clamp(row, 0, static_cast<int>(items_.size()) - 1);
    if (row < top_)
        top_ = row;
    else if (row >= top_ + visibleRows_)
        top_ = row - visibleRows_ + 1;
    hot_ = row;
    Publish();
    update();
}

SalAccessibleNode QtListPopup::AccessibleSelf() const
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::List;
    node.state.focusable = true;
    node.rect = {0, 0, width(), height()};
    return node;
}

SalAccessibleNode QtListPopup::AccessibleChild(int index) const
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::ListItem;
    if (index < 0 || index >= static_cast<int>(items_.size()))
        return node;
    node.name = items_[static_cast<size_t>(index)];
    node.state.focusable = true;
    node.state.selected = node.state.focused = index == hot_;
    node.state.offscreen = index < top_ || index >= top_ + visibleRows_;
    const int top = 1 + (index - top_) * RowHeight();
    node.rect = {1, top, width() - 1 - (Scrolls() ? scrollWidth_ : 0), top + RowHeight()};
    return node;
}

bool QtListPopup::AccessibleDoDefaultAction(int index)
{
    if (index < 0 || index >= static_cast<int>(items_.size()))
        return false;
    Finish(index);
    return true;
}

void QtListPopup::Publish()
{
    setProperty("hot", hot_);
    setProperty("rowHeight", RowHeight());
    setProperty("top", top_);
    setProperty("visibleRows", visibleRows_);
    setProperty("scrolls", Scrolls());
}

void QtListPopup::Finish(int chosen)
{
    if (finished_)
        return;
    finished_ = true;
    auto done = std::move(done_);
    close();
    if (done)
        done(chosen);
}

void QtListPopup::paintEvent(QPaintEvent*)
{
    const qreal dpr = devicePixelRatioF();
    QImage image = MakePaintImage(size(), dpr);
    image.fill(Color(colors_.window));
    const int rowHeight = RowHeight();
    const bool scrolls = Scrolls();
    const int rowWidth = width() - 2 - (scrolls ? scrollWidth_ : 0);
    for (int i = 0; i < visibleRows_ && top_ + i < static_cast<int>(items_.size()); i++)
    {
        const int row = top_ + i;
        const QRect r(1, 1 + i * rowHeight, rowWidth, rowHeight);
        const bool hot = row == hot_;
        if (hot)
        {
            QPainter p(&image);
            p.fillRect(r, Color(colors_.highlight));
        }
        QImage cell = MakePaintImage(r.size(), dpr);
        cell.fill(Color(hot ? colors_.highlight : colors_.window));
        text_.DrawPlain(cell, 1, 0, items_[static_cast<size_t>(row)], Color(hot ? colors_.highlightText : colors_.windowText));
        QPainter p(&image);
        p.drawImage(r.topLeft(), cell);
    }
    if (scrolls)
    {
        QtScrollBarLook look;
        look.vertical = true;
        look.window = true;
        const QRect bar = BarRect();
        look.parts = ScrollBarLayoutFor(bar.height(), scrollWidth_, ScrollBarMinThumb96, BarInfo());
        painter_->ScrollBar(image, bar, look);
    }
    {
        QPainter p(&image);
        p.setPen(Color(colors_.windowFrame));
        p.drawRect(0, 0, width() - 1, height() - 1);
    }
    QPainter(this).drawImage(0, 0, image);
}

void QtListPopup::mouseMoveEvent(QMouseEvent* event)
{
    const int row = RowAt(event->position().toPoint());
    if (row >= 0 && row != hot_)
        SetHot(row);
    if (parentWidget() != nullptr)
        parentWidget()->update();
}

void QtListPopup::mousePressEvent(QMouseEvent* event)
{
    if (Scrolls() && BarRect().contains(event->position().toPoint()))
    {
        const QRect bar = BarRect();
        const ScrollBarParts parts = ScrollBarLayoutFor(bar.height(), scrollWidth_, ScrollBarMinThumb96, BarInfo());
        const int page = std::max(1, visibleRows_);
        switch (ScrollBarHitTest(bar.height(), parts, event->position().toPoint().y() - bar.top()))
        {
        case ScrollBarHit::TopArrow: ScrollTo(top_ - 1); break;
        case ScrollBarHit::BottomArrow: ScrollTo(top_ + 1); break;
        case ScrollBarHit::TopTrack: ScrollTo(top_ - page); break;
        case ScrollBarHit::BottomTrack: ScrollTo(top_ + page); break;
        default: break;
        }
        return;
    }
    if (!rect().contains(event->position().toPoint()))
        Finish(-1);
}

void QtListPopup::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return;
    if (parentWidget() != nullptr)
        parentWidget()->update();
    const int row = RowAt(event->position().toPoint());
    if (row >= 0)
        Finish(row);
}

void QtListPopup::keyPressEvent(QKeyEvent* event)
{
    const bool alt = (event->modifiers() & Qt::AltModifier) != 0;
    auto select = [this](int row) {
        SetHot(row);
        if (hot_ >= 0 && keyboardSelection_)
            keyboardSelection_(hot_);
    };
    switch (event->key())
    {
    case Qt::Key_Escape:
        Finish(-1);
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        Finish(hot_);
        return;
    case Qt::Key_F4:
        Finish(keyboardSelection_ ? -1 : hot_);
        return;
    case Qt::Key_Up:
        if (alt)
            Finish(keyboardSelection_ ? -1 : hot_);
        else
            select(hot_ - 1);
        return;
    case Qt::Key_Down:
        if (alt)
            Finish(keyboardSelection_ ? -1 : hot_);
        else
            select(hot_ + 1);
        return;
    case Qt::Key_Home:
        select(0);
        return;
    case Qt::Key_End:
        select(static_cast<int>(items_.size()) - 1);
        return;
    case Qt::Key_PageUp:
        select(hot_ - std::max(1, visibleRows_ - 1));
        return;
    case Qt::Key_PageDown:
        select(hot_ + std::max(1, visibleRows_ - 1));
        return;
    default:
        break;
    }
    const QString typed = event->text();
    if (!keyboardSelection_ && typed.size() == 1 && typed[0].isPrint() &&
        (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) == 0)
    {
        const int count = static_cast<int>(items_.size());
        for (int step = 1; step <= count; step++)
        {
            const int row = (hot_ + step + count) % count;
            if (QString::fromStdWString(items_[static_cast<size_t>(row)]).startsWith(typed, Qt::CaseInsensitive))
            {
                select(row);
                return;
            }
        }
        return;
    }
    QWidget::keyPressEvent(event);
}

void QtListPopup::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    Finish(-1);
}
}
