// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtControlPainter.h"
#include "common/PaneViewport.h"
#include "common/ui/ScrollBarLayout.h"
#include "common/ui/AccessibleSpec.h"

#include <QTimer>
#include <QWidget>

#include <functional>

namespace sally::qt
{
class QtScrollBar final : public QWidget, public SalAccessibleProvider
{
public:
    QtScrollBar(bool vertical, QWidget* parent, bool windowScrollBar = false);

    void SetInfo(const PaneScrollInfo& info);
    void SetScrolled(std::function<void(PaneScroll code, int pos)> scrolled) { scrolled_ = std::move(scrolled); }
    void SetMetrics(int arrowMetric, int minThumb);

    SalAccessibleNode AccessibleSelf() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    int Length() const { return vertical_ ? height() : width(); }
    int Along(const QPoint& p) const { return vertical_ ? p.y() : p.x(); }
    ScrollBarParts Parts() const;
    ScrollBarHit HitAt(const QPoint& p) const;
    void Act(ScrollBarHit part);
    void Repeat();

    bool vertical_;
    bool windowScrollBar_;
    ScrollBarInfo info_;
    int arrowMetric_ = 17;
    int minThumb_ = ScrollBarMinThumb96;
    ScrollBarHit hot_ = ScrollBarHit::Nowhere;
    ScrollBarHit pressed_ = ScrollBarHit::Nowhere;
    bool dragging_ = false;
    int dragOffset_ = 0;
    int trackPos_ = 0;
    QPoint last_;
    QTimer repeat_;
    std::function<void(PaneScroll, int)> scrolled_;
};
}
