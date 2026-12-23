// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtMainClientSpec.h"
#include "QtMainFrameSpec.h"
#include "QtMainToolBar.h"
#include "common/ui/AccessibleSpec.h"
#include "common/ui/BottomBarSpec.h"
#include "common/ui/MainFramePalette.h"
#include "../platform/QtGdiText.h"

#include <QColor>
#include <QImage>
#include <QWidget>

#include <functional>
#include <map>
#include <optional>
#include <memory>
#include <vector>

class QEvent;
class QPaintEvent;

namespace sally::qt
{
struct QtBottomBarColors
{
    SalRgb face, text, textShadow, textHilight;
    bool dark = false;
    QtToolBarColors frame;

    static QtBottomBarColors For(const MainFramePaletteColors& system, SalRgb buttonText, bool darkTheme);
};

class QtBottomToolBar final : public QWidget, public SalAccessibleProvider
{
public:
    QtBottomToolBar(const QtBottomBarSpec& spec, const QtBottomBarColors& colors, const QtMenuFontSpec& envFont,
                    const QtAccessibleNames& names, QWidget* parent);
    ~QtBottomToolBar() override;

    int NeededHeight() const;
    void SetWindowActive(bool active);
    void SetMenuLoop(bool open);
    void SetToolTip(QtToolTip* toolTip) { hover_.SetToolTip(toolTip); }
    void SetModalMenu(bool open);
    void SetCommand(std::function<void(int)> command) { command_ = std::move(command); }
    int ButtonAt(const QPoint& global) const;
    BottomBarState State() const { return state_; }
    void SetEnabled(std::function<std::optional<bool>(int tbbe)> enabled) { enabled_ = std::move(enabled); }
    void RefreshEnabled();
    struct BindingHint
    {
        unsigned command = 0;
        std::wstring label, shortcut, description, namedAction;
    };
    using BindingHints = std::map<std::pair<int,int>,BindingHint>;
    void SetBindingHints(BindingHints hints, std::function<bool(const BindingHint&)> enabled, std::function<void(const BindingHint&)> invoke);

    SalAccessibleNode AccessibleSelf() const override;
    int AccessibleChildCount() const override;
    SalAccessibleNode AccessibleChild(int index) const override;

protected:
    void paintEvent(QPaintEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    const BindingHint* Hint(int row, int key) const;
    void MeasureKeys();
    BindingHints hints_;
    std::function<bool(const BindingHint&)> namedEnabled_;
    std::function<void(const BindingHint&)> namedCommand_;
    struct Item
    {
        int offset = 0;
        int width = 0;
        int height = 0;
        int iconX = 0;
        int textX = 0;
        std::wstring label;
        bool grayed = false;
        const QtBottomBarSpec::Key* recording = nullptr;
    };
    QtToolBarHover hover_;
    int ItemAt(const QPoint& local) const;
    void UpdateState();
    void Layout();
    int AccessibleItem(int index) const;
    QImage CapStrip(bool enabled) const;

    std::function<void(int)> command_;
    std::function<std::optional<bool>(int tbbe)> enabled_;
    bool Grayed(int key, const std::wstring& label, const QtBottomBarSpec::Key* recording) const;
    QtBottomBarSpec spec_;
    QtBottomBarColors colors_;
    QtGdiText text_;
    std::unique_ptr<QtGdiText> capText_;
    QtAccessibleNames names_;
    BottomBarCapSize cap_ = {17, 13};
    int labelGap_ = 3;
    std::vector<int> widths_;
    QImage enabledCaps_, grayedCaps_;
    std::vector<Item> items_;
    BottomBarState state_ = BottomBarState::Normal;
    bool windowActive_ = true;
    bool menuLoop_ = false;
    bool modalMenu_ = false;
    bool shift_ = false, ctrl_ = false, alt_ = false;
};
}
