// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// SysMonthCal32 drop-down calendar popup for QtDialogDateTime:
// opens beneath the date picker on drop-down button click, Alt+Down, or F4;
// supports month navigation, day grid selection, Today footer, Light/Dark palettes,
// and keyboard navigation (Arrows, PageUp/PageDown, Enter commits, Esc cancels).

#include "../controls/QtControlPainter.h"
#include "../platform/QtGdiText.h"

#include <QDate>
#include <QWidget>

#include <functional>
#include <string>

namespace sally::qt
{

class QtMonthCalendarPopup final : public QWidget
{
public:
    QtMonthCalendarPopup(const QDate& initialDate, const QtControlColors& colors,
                         const QtGdiText& text,
                         std::function<void(const QDate&)> onSelect,
                         QWidget* owner);

    void ShowUnder(const QPoint& globalBottomLeft);
    QDate SelectedDate() const { return selected_; }

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    QRect HeaderRect() const;
    QRect PrevRect() const;
    QRect NextRect() const;
    QRect GridRect() const;
    QRect TodayRect() const;
    QDate FirstGridDate() const;
    QDate DateAtPoint(const QPoint& p) const;
    void Commit(const QDate& date);

    QDate selected_;
    QDate displayedMonth_; // always day 1 of displayed month
    QDate today_;
    QDate hovered_;
    QtControlColors colors_;
    const QtGdiText& text_;
    std::function<void(const QDate&)> onSelect_;
};

} // namespace sally::qt
