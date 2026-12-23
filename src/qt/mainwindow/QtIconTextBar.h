// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtMainFrameSpec.h"
#include "QtMainToolBar.h"
#include "QtMainToolBarSpec.h"
#include "common/ui/AccessibleSpec.h"
#include "common/ui/IconPixels.h"
#include "../platform/QtGdiText.h"

#include <QImage>
#include <QWidget>

#include <functional>

#include <vector>

class QMouseEvent;
class QPaintEvent;

namespace sally::qt
{
class QtIconTextBar final : public QWidget, public SalAccessibleProvider
{
public:
    QtIconTextBar(const QtIconTextBarSpec& spec, const QtToolBarColors& colors, const QtMenuFontSpec& envFont,
                  QWidget* parent);

    void SetItems(const std::vector<QtIconTextBarSpec::Item>& items);
    void SetCommand(std::function<void(unsigned)> command) { command_ = std::move(command); }
    int NeededHeight() const;
    void SetUnavailable(bool unavailable);
    void SetDropDown(std::function<void(const QtIconTextBarSpec::Item&, const QRect&)> dropDown)
    {
        dropDown_ = std::move(dropDown);
    }
    void SetPressed(int item);
    void SetToolTip(QtToolTip* toolTip) { hover_.SetToolTip(toolTip); }

    SalAccessibleNode AccessibleSelf() const override;
    int AccessibleChildCount() const override;
    SalAccessibleNode AccessibleChild(int index) const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    struct Item
    {
        QtIconTextBarSpec::Item spec;
        int offset = 0, width = 0, height = 0, iconX = 0, textX = 0, innerX = 0;
        SalIconPixels icon;
    };
    int AccessibleItem(int index) const;

    QtIconTextBarSpec spec_;
    QtToolBarColors colors_;
    QtGdiText text_;
    QImage arrow_, arrowGrayed_;
    bool unavailable_ = false;
    std::vector<Item> items_;
    QtToolBarHover hover_;
    int ItemAt(const QPoint& local) const;
    std::function<void(const QtIconTextBarSpec::Item&, const QRect&)> dropDown_;
    std::function<void(unsigned)> command_;
    int pressed_ = -1;
};

SalIconPixels QtIconTextBarItemIcon(const QtIconTextBarSpec::Item& item);
}
