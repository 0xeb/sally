// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtMainToolBarSpec.h"
#include "common/ui/ToolBarLayout.h"
#include "QtToolBarImages.h"
#include "common/ui/AccessibleSpec.h"
#include "common/ui/MainFramePalette.h"

#include <QImage>
#include <QWidget>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class QMouseEvent;
class QPaintEvent;

namespace sally::qt
{
class QtToolTip;
struct QtToolBarColors
{
    SalRgb face, separatorDark, separatorLight, arrow, arrowGrayed;
    SalRgb text, ditherFace, ditherHighlight, edgeShadow, edgeLight;
    SalRgb textShadow, textHilight;
    bool dark = false;

    static QtToolBarColors For(const MainFramePaletteColors& system, SalRgb buttonText, bool darkTheme);
};

void QtDrawPressedFrame(QImage& cell, int l, int t, int r, int b, const QtToolBarColors& colors);
void QtDrawToolBarFrame(QImage& cell, int l, int t, int r, int b, const QtToolBarColors& colors, ToolBarFrame frame);

struct QtToolBarTracker
{
    int hot = -1;
    bool Move(int hit)
    {
        if (hit == hot)
            return false;
        hot = hit;
        return true;
    }
    bool Leave()
    {
        return Move(-1);
    }
};

class QtToolBarHover
{
public:
    void SetToolTip(QtToolTip* toolTip) { toolTip_ = toolTip; }
    void SetOwner(QWidget* bar)
    {
        owner_ = bar;
        Publish();
    }
    int Hot() const { return tracker_.hot; }
    bool Move(QWidget* bar, int hit, std::function<std::wstring(unsigned item)> text);
    bool Leave();
    void Dismiss();
    bool Rehover(int hit)
    {
        const bool changed = tracker_.Move(hit);
        Publish();
        return changed;
    }

    void Press(int item);
    bool Pressed(int item) const { return item != -1 && item == down_ && downPressed_; }
    bool Down() const { return down_ != -1; }
    int Release(int hit);

private:
    void Publish() const;

    QtToolBarTracker tracker_;
    QWidget* owner_ = nullptr;
    QtToolTip* toolTip_ = nullptr;
    int down_ = -1;
    bool downPressed_ = false;
};

class QtMainToolBar final : public QWidget, public SalAccessibleProvider
{
public:
    QtMainToolBar(const QtTopToolBarSpec& spec, const QtToolBarColors& colors,
                  std::shared_ptr<const QtToolBarImages> images, QWidget* parent);

    int NeededHeight() const;
    int NeededWidth() const;

    void SetButtons(const std::wstring& buttons);
    const std::wstring& Buttons() const { return spec_.buttons; }
    void SetCustomizing(bool customizing);
    void SetCustomize(std::function<void()> customize) { customize_ = std::move(customize); }

    SalAccessibleNode AccessibleSelf() const override;
    int AccessibleChildCount() const override;
    SalAccessibleNode AccessibleChild(int index) const override;

    void SetDropDown(std::function<void(int tbbe, const QRect& global)> dropDown) { dropDown_ = std::move(dropDown); }
    void SetCommand(std::function<void(int tbbe)> command) { command_ = std::move(command); }
    void SetItemEnabled(int tbbe, bool enabled);
    void SetItemChecked(int tbbe, bool checked);
    void SetPressed(int item);
    void SetToolTip(QtToolTip* toolTip) { hover_.SetToolTip(toolTip); }
    using ShortcutHint = std::function<std::optional<std::wstring>(unsigned)>;
    void SetShortcutHint(ShortcutHint hint) { shortcutHint_=std::move(hint); }

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void Layout();
    void PaintVertical(QImage& image) const;
    struct Item
    {
        int tbbe = -1;
        unsigned id = 0;
        int offset = 0, width = 0, height = 0;
        int iconX = 0, innerX = 0, outerX = 0;
        bool innerDrop = false, outerDrop = false;
        bool grayed = false;
        bool checked = false;
        std::wstring tooltip;
    };
    int AccessibleItem(int index) const;
    std::wstring EffectiveTip(const Item& item) const;
    ShortcutHint shortcutHint_;
    int ItemAt(const QPoint& local) const;
    QtToolBarHover hover_;

    QtTopToolBarSpec spec_;
    QtToolBarColors colors_;
    std::shared_ptr<const QtToolBarImages> images_;
    std::vector<Item> items_;
    QImage arrow_, arrowGrayed_;
    std::function<void(int, const QRect&)> dropDown_;
    std::function<void(int)> command_;
    std::function<void()> customize_;
    int pressed_ = -1;
    bool customizing_ = false;
};
}
