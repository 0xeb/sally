// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDirectoryLine.h"
#include "common/PanelTabs.h"
#include "common/PanelSynchronization.h"

namespace sally::qt
{
    class QtPanelTabStrip final : public QWidget, public SalAccessibleProvider
    {
    public:
        QtPanelTabStrip(const QtDirectoryLineColors& colors, const QtMenuFontSpec& font, QWidget* parent);
        tabs::PanelTabSet tabs;
        std::function<void(uint32_t)> activate;
        std::function<void()> focusPanel;
        std::function<void(unsigned, uint32_t)> command;
        std::function<void(uint32_t, QPoint, bool)> menu;
        std::function<void(uint32_t, const QPoint&)> sortMenu;
        bool newerOnTop = false;
        std::wstring sortDescription;
        std::function<void(uint32_t, size_t)> moveToGap;
        std::wstring newLabel;
        std::function<std::wstring(const tabs::TabRecord&)> errorTitle;
        std::function<tabs::SynchronizationState(const tabs::TabRecord&)> linkState;
        std::wstring newTip, limitTip;
        int NeededHeight() const;
        void Refresh();
        void SetActivePanel(bool active);
        SalAccessibleNode AccessibleSelf() const override;
        int AccessibleChildCount() const override;
        SalAccessibleNode AccessibleChild(int index) const override;
        bool AccessibleDoDefaultAction(int index) override;

    protected:
        void paintEvent(QPaintEvent*) override;
        void mousePressEvent(QMouseEvent*) override;
        void mouseDoubleClickEvent(QMouseEvent*) override;
        void mouseMoveEvent(QMouseEvent*) override;
        void mouseReleaseEvent(QMouseEvent*) override;
        void leaveEvent(QEvent*) override;
        void wheelEvent(QWheelEvent*) override;
        bool event(QEvent*) override;

    private:
        std::wstring Title(const tabs::TabRecord& tab) const;
        bool NewTabDisabled() const;
        tabs::StripLayout Layout() const;
        QRect CloseRect(const tabs::StripLayout::Slot&) const;
        QRect SortRect(const tabs::StripLayout::Slot&) const;
        QtDirectoryLineColors colors_;
        QtGdiText text_;
        std::unique_ptr<QtGdiText> badgeText_;
        bool activePanel_ = false, dragging_ = false;
        QPoint hover_{-1, -1}, pressed_;
        uint32_t dragId_ = 0;
        int wheelDelta_ = 0;
    };
}
