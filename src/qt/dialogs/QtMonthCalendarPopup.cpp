// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtMonthCalendarPopup.h"
#include "../platform/QtDpiImage.h"

#include <QGuiApplication>
#include <QKeyEvent>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>

namespace sally::qt
{
namespace
{
constexpr int kPopupWidth = 226;
constexpr int kPopupHeight = 162;
constexpr int kHeaderHeight = 26;
constexpr int kWeekdayHeight = 18;
constexpr int kFooterHeight = 22;
constexpr int kMargin = 4;

QColor ToQColor(const SalRgb& rgb)
{
    return QColor(rgb.R, rgb.G, rgb.B);
}
} // namespace

QtMonthCalendarPopup::QtMonthCalendarPopup(const QDate& initialDate, const QtControlColors& colors,
                                           const QtGdiText& text,
                                           std::function<void(const QDate&)> onSelect,
                                           QWidget* owner)
    : QWidget(owner, Qt::Popup | Qt::FramelessWindowHint),
      selected_(initialDate.isValid() ? initialDate : QDate::currentDate()),
      displayedMonth_(selected_.year(), selected_.month(), 1),
      today_(QDate::currentDate()),
      colors_(colors),
      text_(text),
      onSelect_(std::move(onSelect))
{
    setObjectName("monthCalendarPopup");
    setAttribute(Qt::WA_DeleteOnClose, true);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setFixedSize(kPopupWidth, kPopupHeight);
}

void QtMonthCalendarPopup::ShowUnder(const QPoint& globalBottomLeft)
{
    QPoint pos = globalBottomLeft;
    if (const QScreen* screen = QGuiApplication::screenAt(pos))
    {
        const QRect avail = screen->availableGeometry();
        if (pos.x() + width() > avail.right())
            pos.setX(avail.right() - width());
        if (pos.y() + height() > avail.bottom())
            pos.setY(globalBottomLeft.y() - height() - 22);
        if (pos.x() < avail.left())
            pos.setX(avail.left());
        if (pos.y() < avail.top())
            pos.setY(avail.top());
    }
    move(pos);
    show();
    setFocus();
}

QRect QtMonthCalendarPopup::HeaderRect() const
{
    return QRect(1, 1, width() - 2, kHeaderHeight);
}

QRect QtMonthCalendarPopup::PrevRect() const
{
    return QRect(6, 4, 20, kHeaderHeight - 6);
}

QRect QtMonthCalendarPopup::NextRect() const
{
    return QRect(width() - 26, 4, 20, kHeaderHeight - 6);
}

QRect QtMonthCalendarPopup::GridRect() const
{
    const int top = 1 + kHeaderHeight + kWeekdayHeight + 2;
    const int bottom = height() - kFooterHeight - 2;
    return QRect(kMargin, top, width() - 2 * kMargin, bottom - top);
}

QRect QtMonthCalendarPopup::TodayRect() const
{
    return QRect(kMargin, height() - kFooterHeight, width() - 2 * kMargin, kFooterHeight - 2);
}

QDate QtMonthCalendarPopup::FirstGridDate() const
{
    // Sunday-first 6x7 grid matching Windows SysMonthCal32 default layout.
    const int dow = displayedMonth_.dayOfWeek() % 7; // Qt: Mon=1..Sun=7 -> Sun=0..Sat=6
    return displayedMonth_.addDays(-dow);
}

QDate QtMonthCalendarPopup::DateAtPoint(const QPoint& p) const
{
    const QRect grid = GridRect();
    if (!grid.contains(p))
        return {};
    const int col = ((p.x() - grid.left()) * 7) / grid.width();
    const int row = ((p.y() - grid.top()) * 6) / grid.height();
    if (col < 0 || col >= 7 || row < 0 || row >= 6)
        return {};
    return FirstGridDate().addDays(row * 7 + col);
}

void QtMonthCalendarPopup::Commit(const QDate& date)
{
    if (!date.isValid())
        return;
    selected_ = date;
    auto cb = std::move(onSelect_);
    close();
    if (cb)
        cb(selected_);
}

void QtMonthCalendarPopup::paintEvent(QPaintEvent*)
{
    QImage canvas = MakePaintImage(size(), devicePixelRatioF());
    const SalRgb bg = colors_.window;
    const SalRgb fg = colors_.windowText;
    const SalRgb muted = colors_.grayText;
    const SalRgb headerBg = colors_.dark ? colors_.face : colors_.highlight;
    const SalRgb headerFg = colors_.dark ? colors_.text : colors_.highlightText;
    const SalRgb border = colors_.windowFrame;

    {
        QPainter p(&canvas);
        p.fillRect(QRect(0, 0, width(), height()), ToQColor(bg));
        p.setPen(ToQColor(border));
        p.drawRect(0, 0, width() - 1, height() - 1);

        // Header bar
        p.fillRect(HeaderRect(), ToQColor(headerBg));

        // Prev / Next month arrows
        auto drawArrow = [&](const QRect& r, bool left) {
            const int cx = r.center().x();
            const int cy = r.center().y();
            QPolygon poly;
            if (left)
                poly << QPoint(cx - 3, cy) << QPoint(cx + 2, cy - 4) << QPoint(cx + 2, cy + 4);
            else
                poly << QPoint(cx + 3, cy) << QPoint(cx - 2, cy - 4) << QPoint(cx - 2, cy + 4);
            p.setPen(Qt::NoPen);
            p.setBrush(ToQColor(headerFg));
            p.drawPolygon(poly);
        };
        drawArrow(PrevRect(), true);
        drawArrow(NextRect(), false);

        // Weekday separator
        const int sepY = 1 + kHeaderHeight + kWeekdayHeight;
        p.setPen(ToQColor(muted));
        p.drawLine(kMargin + 2, sepY, width() - kMargin - 2, sepY);
    }

    // Header title ("Month YYYY")
    const int textH = text_.Metrics().height;
    const QLocale loc = QLocale::system();
    const std::wstring title = (loc.monthName(displayedMonth_.month()) + QStringLiteral(" %1").arg(displayedMonth_.year())).toStdWString();
    const int titleW = text_.PlainWidth(title);
    const QRect hdr = HeaderRect();
    text_.DrawPlain(canvas, hdr.left() + (hdr.width() - titleW) / 2, hdr.top() + (hdr.height() - textH) / 2, title, ToQColor(headerFg));

    // Weekday names (Sun..Sat)
    const QRect grid = GridRect();
    const int cellW = grid.width() / 7;
    const int cellH = grid.height() / 6;
    const int wdY = 1 + kHeaderHeight + (kWeekdayHeight - textH) / 2;
    for (int col = 0; col < 7; col++)
    {
        const int qtDow = col == 0 ? 7 : col; // Sun=7, Mon=1..Sat=6
        QString shortDay = loc.dayName(qtDow, QLocale::ShortFormat);
        if (shortDay.size() > 2)
            shortDay = shortDay.left(2);
        const std::wstring wday = shortDay.toStdWString();
        const int w = text_.PlainWidth(wday);
        const int cellLeft = grid.left() + col * cellW;
        text_.DrawPlain(canvas, cellLeft + (cellW - w) / 2, wdY, wday, ToQColor(colors_.dark ? colors_.text : colors_.highlight));
    }

    // 6x7 day cells
    const QDate first = FirstGridDate();
    for (int row = 0; row < 6; row++)
    {
        for (int col = 0; col < 7; col++)
        {
            const QDate d = first.addDays(row * 7 + col);
            const QRect cell(grid.left() + col * cellW, grid.top() + row * cellH, cellW, cellH);
            const bool inMonth = d.month() == displayedMonth_.month() && d.year() == displayedMonth_.year();
            const bool isSelected = d == selected_;
            const bool isToday = d == today_;
            const bool isHovered = d == hovered_ && !isSelected;

            SalRgb cellBg = bg;
            SalRgb cellFg = inMonth ? fg : muted;
            if (isSelected)
            {
                cellBg = colors_.highlight;
                cellFg = colors_.highlightText;
            }
            else if (isHovered)
            {
                cellBg = colors_.face;
            }
            if (isSelected || isHovered || isToday)
            {
                QPainter p(&canvas);
                if (isSelected || isHovered)
                    p.fillRect(cell.adjusted(1, 1, -1, -1), ToQColor(cellBg));
                if (isToday)
                {
                    p.setPen(QColor(200, 32, 32));
                    p.drawRect(cell.adjusted(1, 1, -2, -2));
                }
            }
            const std::wstring num = std::to_wstring(d.day());
            const int nw = text_.PlainWidth(num);
            text_.DrawPlain(canvas, cell.left() + (cell.width() - nw) / 2, cell.top() + (cell.height() - textH) / 2, num, ToQColor(cellFg));
        }
    }

    // Today footer
    const QRect foot = TodayRect();
    {
        QPainter p(&canvas);
        p.setPen(QColor(200, 32, 32));
        p.drawRect(foot.left() + 6, foot.top() + 5, 14, foot.height() - 10);
    }
    const std::wstring todayText = (QStringLiteral("Today: ") + loc.toString(today_, QLocale::ShortFormat)).toStdWString();
    text_.DrawPlain(canvas, foot.left() + 26, foot.top() + (foot.height() - textH) / 2, todayText, ToQColor(fg));

    QPainter widgetPainter(this);
    widgetPainter.drawImage(0, 0, canvas);
}

void QtMonthCalendarPopup::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
    {
        close();
        return;
    }
    const QPoint p = event->position().toPoint();
    if (!rect().contains(p))
    {
        close();
        return;
    }
    if (PrevRect().contains(p))
    {
        displayedMonth_ = displayedMonth_.addMonths(-1);
        update();
        return;
    }
    if (NextRect().contains(p))
    {
        displayedMonth_ = displayedMonth_.addMonths(1);
        update();
        return;
    }
    if (TodayRect().contains(p))
    {
        Commit(today_);
        return;
    }
    const QDate clicked = DateAtPoint(p);
    if (clicked.isValid())
    {
        Commit(clicked);
        return;
    }
}

void QtMonthCalendarPopup::mouseMoveEvent(QMouseEvent* event)
{
    const QDate next = DateAtPoint(event->position().toPoint());
    if (next != hovered_)
    {
        hovered_ = next;
        update();
    }
}

void QtMonthCalendarPopup::keyPressEvent(QKeyEvent* event)
{
    switch (event->key())
    {
    case Qt::Key_Escape:
        close();
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        Commit(selected_);
        return;
    case Qt::Key_Left:
        selected_ = selected_.addDays(-1);
        break;
    case Qt::Key_Right:
        selected_ = selected_.addDays(1);
        break;
    case Qt::Key_Up:
        selected_ = selected_.addDays(-7);
        break;
    case Qt::Key_Down:
        selected_ = selected_.addDays(7);
        break;
    case Qt::Key_PageUp:
        selected_ = selected_.addMonths(-1);
        break;
    case Qt::Key_PageDown:
        selected_ = selected_.addMonths(1);
        break;
    case Qt::Key_Home:
        selected_ = QDate(selected_.year(), selected_.month(), 1);
        break;
    case Qt::Key_End:
        selected_ = QDate(selected_.year(), selected_.month(), selected_.daysInMonth());
        break;
    default:
        QWidget::keyPressEvent(event);
        return;
    }
    displayedMonth_ = QDate(selected_.year(), selected_.month(), 1);
    update();
}

} // namespace sally::qt
