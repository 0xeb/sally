// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtMainToolBar.h"
#include "QtMainToolBarSpec.h"

#include <functional>
#include "common/ui/AccessibleSpec.h"
#include "common/ui/IconPixels.h"

#include <QImage>
#include <QWidget>

#include <vector>

class QPaintEvent;

namespace sally::qt
{
class QtPluginsBar final : public QWidget, public SalAccessibleProvider
{
public:
    QtPluginsBar(const QtPluginBarSpec& spec, const QtToolBarColors& colors, QWidget* parent);

    int NeededHeight() const;
    void SetDropDown(std::function<void(const QtPluginBarSpec::Item&, const QRect&)> dropDown)
    {
        dropDown_ = std::move(dropDown);
    }
    void SetPressed(int index);
    void SetToolTip(QtToolTip* toolTip) { hover_.SetToolTip(toolTip); }

    SalAccessibleNode AccessibleSelf() const override;
    int AccessibleChildCount() const override;
    SalAccessibleNode AccessibleChild(int index) const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    struct Item
    {
        QtPluginBarSpec::Item spec;
        int offset = 0, width = 0, height = 0, iconX = 0, innerX = 0;
        SalIconPixels icon;
        bool viaIconList = true;
    };

    QtPluginBarSpec spec_;
    QtToolBarColors colors_;
    QImage arrow_;
    std::vector<Item> items_;
    std::function<void(const QtPluginBarSpec::Item&, const QRect&)> dropDown_;
    int pressed_ = -1;
    QtToolBarHover hover_;
    int ItemAt(const QPoint& local) const;
};
}
