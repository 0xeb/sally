// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtMainFrameSpec.h"
#include "QtMainToolBar.h"
#include "QtMainToolBarSpec.h"
#include "common/ui/AccessibleSpec.h"
#include "common/ui/IconPixels.h"
#include "../platform/QtGdiText.h"

#include "common/PathModel.h"

#include <QWidget>

#include <functional>
#include <vector>

class QPaintEvent;

namespace sally::qt
{
SalIconPixels LoadQtPluginIcon(const std::string& png, int index);
SalIconPixels QtPluginFsDefaultIcon();
SalIconPixels QtDriveBarItemIcon(const QtDriveBarSpec::Item& item);

class QtDriveBar final : public QWidget, public SalAccessibleProvider
{
public:
    QtDriveBar(const QtDriveBarSpec& spec, const QtToolBarColors& colors, const QtMenuFontSpec& envFont,
               QWidget* parent);

    int NeededHeight() const;
    void SetCurrentPath(const std::wstring& path, PathFlavor flavor);
    void SetToolTip(QtToolTip* toolTip) { hover_.SetToolTip(toolTip); }
    void SetChosen(std::function<void(int item)> chosen) { chosen_ = std::move(chosen); }

    SalAccessibleNode AccessibleSelf() const override;
    int AccessibleChildCount() const override;
    SalAccessibleNode AccessibleChild(int index) const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

public:
    int ItemAt(const QPoint& local) const;

private:
    struct Item
    {
        QtDriveBarSpec::Item spec;
        int offset = 0, width = 0, height = 0, iconX = 0, textX = 0;
        SalIconPixels icon;
        bool viaIconList = false;
    };
    int AccessibleItem(int index) const;

    QtDriveBarSpec spec_;
    QtToolBarColors colors_;
    QtGdiText text_;
    std::vector<Item> items_;
    QtToolBarHover hover_;
    std::function<void(int item)> chosen_;
};
}
