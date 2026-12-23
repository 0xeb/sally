// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../platform/QtGdiText.h"
#include "QtControlPainter.h"
#include "common/ui/AccessibleSpec.h"

#include <QWidget>

#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
class QtListPopup final : public QWidget, public SalAccessibleProvider
{
public:
    QtListPopup(const QtGdiText& text, const QtControlColors& colors, const std::vector<std::wstring>& items,
                int selected, std::function<void(int)> done, QWidget* owner,
                std::function<void(int)> keyboardSelection = {});

    void Open(const QRect& combo, int droppedHeight);
    int RowHeight() const;
    void SetScrollBarPainter(const QtControlPainter& painter, int scrollWidth)
    {
        painter_ = &painter;
        scrollWidth_ = scrollWidth;
    }
    void SetVisibleItems(int count) { visibleItems_ = count; }
    int Hot() const { return hot_; }
    const std::vector<std::wstring>& Items() const { return items_; }

    SalAccessibleNode AccessibleSelf() const override;
    int AccessibleChildCount() const override { return static_cast<int>(items_.size()); }
    SalAccessibleNode AccessibleChild(int index) const override;
    bool AccessibleDoDefaultAction(int index) override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    int RowAt(const QPoint& p) const;
    void SetHot(int row);
    void Finish(int chosen);
    void Publish();
    bool Scrolls() const;
    QRect BarRect() const;
    ScrollBarInfo BarInfo() const;
    void ScrollTo(int top);

    const QtGdiText& text_;
    QtControlColors colors_;
    std::vector<std::wstring> items_;
    int hot_ = -1;
    int top_ = 0;
    int wheel_ = 0;
    int visibleRows_ = 0;
    std::function<void(int)> done_;
    std::function<void(int)> keyboardSelection_;
    bool finished_ = false;
    const QtControlPainter* painter_ = nullptr;
    int scrollWidth_ = 17;
    int visibleItems_ = 0;
};
}
