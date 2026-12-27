// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtMainFrameSpec.h"
#include "QtMainToolBar.h"
#include "common/ui/AccessibleSpec.h"
#include "../platform/QtGdiText.h"

#include <QImage>
#include <QWidget>

#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
struct QtPluginToolBarStyle
{
    QtToolBarColors colors;
    QtMenuFontSpec font;
    qreal devicePixelRatio = 1.0;
};

struct QtPluginToolBarItem
{
    bool separator = false;
    bool enabled = true;
    bool checked = false;
    bool wholeDropDown = false;
    bool separateDropDown = false;
    bool dropDown = false;
    bool prefix = true;
    std::wstring text;
    QImage image;
};

class QtPluginToolBar final : public QWidget, public SalAccessibleProvider
{
public:
    using Items = std::vector<QtPluginToolBarItem>;
    QtPluginToolBar(const QtPluginToolBarStyle& style, std::function<Items()> items, QWidget* parent);

    static std::vector<QRect> Cells(const QtPluginToolBarStyle& style, const Items& items, int barHeight);
    static int NeededWidth(const QtPluginToolBarStyle& style, const Items& items);
    static int NeededHeight(const QtPluginToolBarStyle& style, bool text, int images);

    void SetCommand(std::function<void(int index)> command) { command_ = std::move(command); }
    void SetDropDown(std::function<void(int index)> dropDown) { dropDown_ = std::move(dropDown); }
    void SetToolTip(QtToolTip* toolTip, std::function<std::wstring(int index)> text)
    {
        hover_.SetToolTip(toolTip);
        tip_ = std::move(text);
    }

    SalAccessibleNode AccessibleSelf() const override;
    int AccessibleChildCount() const override;
    SalAccessibleNode AccessibleChild(int index) const override;
    bool AccessibleDoDefaultAction(int index) override;

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override { mousePressEvent(event); }

private:
    struct Placed
    {
        ToolBarItemLayout layout;
        int offset = 0;
    };
    static std::vector<Placed> Place(const QtPluginToolBarStyle& style, const Items& items, int barHeight);
    int ItemAt(const Items& items, const QPoint& local) const;
    int AccessibleItem(const Items& items, int index) const;
    void Drop(int index);

    QtPluginToolBarStyle style_;
    std::function<Items()> items_;
    QtGdiText text_;
    QImage arrow_, arrowGrayed_;
    QtToolBarHover hover_;
    std::function<void(int)> command_, dropDown_;
    std::function<std::wstring(int)> tip_;
    int pressed_ = -1;
    bool dropPressed_ = false;
};
}
