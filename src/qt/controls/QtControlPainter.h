// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ui/MainFramePalette.h"
#include "common/ui/ScrollBarLayout.h"

#include <QImage>
#include <QRect>
#include <QSize>

#include <memory>
#include <vector>

namespace sally::qt
{
enum class QtButtonLook
{
    Normal = 1,
    Hot = 2,
    Pressed = 3,
    Disabled = 4,
    Default = 5,
};

struct QtControlColors
{
    bool dark = false;
    SalRgb face, text;
    SalRgb window, windowText;
    SalRgb highlight, highlightText;
    SalRgb grayText;
    SalRgb systemText{0, 0, 0};
    SalRgb systemFace{245, 245, 245};
    SalRgb systemHighlight{255, 255, 255};
    SalRgb systemWindow{255, 255, 255}, systemWindowText{0, 0, 0};
    SalRgb windowFrame{0, 0, 0};
    SalRgb systemGrayText{109, 109, 109};

    static QtControlColors For(const QtControlColors& light, bool darkTheme);
};

struct QtScrollBarLook
{
    bool vertical = true;
    ScrollBarParts parts;
    ScrollBarHit hot = ScrollBarHit::Nowhere;
    ScrollBarHit pressed = ScrollBarHit::Nowhere;
    bool dragging = false;
    bool enabled = true;
    bool window = false;
};

struct QtCheckLook
{
    bool radio = false;
    bool checked = false;
    bool mixed = false;
    QtButtonLook state = QtButtonLook::Normal;
};

class QtControlPainter
{
public:
    virtual ~QtControlPainter() = default;

    virtual const QtControlColors& Colors() const = 0;

    virtual void PushButton(QImage& image, const QRect& rect, QtButtonLook look, bool parentPainted = false) const = 0;
    virtual QRect PushButtonContent(const QRect& rect, QtButtonLook look) const = 0;
    virtual SalRgb PushButtonTextColor(QtButtonLook look) const = 0;

    virtual QRect ComboButtonRect(const QRect& rect, int scrollWidth) const = 0;
    virtual QRect ComboEditRect(const QRect& rect, int scrollWidth) const = 0;
    virtual void ComboBox(QImage& image, const QRect& rect, int scrollWidth, QtButtonLook buttonLook,
                          bool enabled) const = 0;

    virtual void ScrollBar(QImage& image, const QRect& rect, const QtScrollBarLook& look) const = 0;
    virtual void ScrollBarCorner(QImage& image, const QRect& rect) const = 0;

    virtual QSize CheckGlyphSize(const QtCheckLook& look) const = 0;
    virtual QRect CheckContent(const QRect& rect, const QtCheckLook& look) const = 0;
    virtual void CheckGlyph(QImage& image, const QRect& box, const QtCheckLook& look) const = 0;
    virtual bool CheckTextColor(const QtCheckLook& look, SalRgb& color) const = 0;

    virtual void GroupBoxFrame(QImage& image, const QRect& frame, const QRect& caption, bool enabled) const = 0;
    virtual bool GroupBoxTextColor(bool enabled, SalRgb& color) const = 0;

    virtual void EditOverlay(QImage& image, const QRect& edit) const = 0;

    virtual void EditFrame(QImage& image, const QRect& rect, bool enabled, bool readOnly) const = 0;

    virtual void UpDownArrow(QImage& image, const QRect& rect, bool up, QtButtonLook look) const = 0;
    virtual void TrackBar(QImage& image, const QRect& channel, const QRect& thumb, QtButtonLook look, bool focused) const = 0;
    virtual void StyledUpDownArrow(QImage& image, const QRect& rect, bool up, QtButtonLook look) const = 0;
    virtual void UpDownBuddyBackground(QImage& image, const QRect& buddy, const QRect& clip) const = 0;

    virtual void StatusBar(QImage& image, const QRect& bar, const std::vector<QRect>& panes, bool sizeGrip) const = 0;

    virtual void ListViewFrame(QImage& image, const QRect& window) const = 0;
    virtual void HeaderItem(QImage& image, const QRect& rect, int state) const = 0;
    virtual QRect HeaderItemContent(const QRect& rect, int state) const = 0;

    virtual void TreeViewFrame(QImage& image, const QRect& window) const = 0;
    virtual void TreeViewGlyph(QImage& image, const QRect& rect, bool expanded) const = 0;
    virtual void SizeGrip(QImage& image, const QRect& rect) const = 0;

    virtual void DropDownButton(QImage& image, const QRect& rect, QtButtonLook look) const = 0;

    virtual void FocusRect(QImage& image, const QRect& rect, const QPoint& origin = QPoint()) const = 0;
};

class QtSallyControlPainter final : public QtControlPainter
{
public:
    explicit QtSallyControlPainter(const QtControlColors& colors);

    const QtControlColors& Colors() const override { return colors_; }
    void PushButton(QImage& image, const QRect& rect, QtButtonLook look, bool parentPainted = false) const override;
    QRect PushButtonContent(const QRect& rect, QtButtonLook look) const override;
    SalRgb PushButtonTextColor(QtButtonLook look) const override;
    QRect ComboButtonRect(const QRect& rect, int scrollWidth) const override;
    QRect ComboEditRect(const QRect& rect, int scrollWidth) const override;
    void ComboBox(QImage& image, const QRect& rect, int scrollWidth, QtButtonLook buttonLook,
                  bool enabled) const override;
    void EditOverlay(QImage& image, const QRect& edit) const override;
    void EditFrame(QImage& image, const QRect& rect, bool enabled, bool readOnly) const override;
    void UpDownArrow(QImage& image, const QRect& rect, bool up, QtButtonLook look) const override;
    void TrackBar(QImage& image, const QRect& channel, const QRect& thumb, QtButtonLook look, bool focused) const override;
    void StyledUpDownArrow(QImage& image, const QRect& rect, bool up, QtButtonLook look) const override;
    void UpDownBuddyBackground(QImage& image, const QRect& buddy, const QRect& clip) const override;
    void DropDownButton(QImage& image, const QRect& rect, QtButtonLook look) const override;
    void StatusBar(QImage& image, const QRect& bar, const std::vector<QRect>& panes, bool sizeGrip) const override;
    void ListViewFrame(QImage& image, const QRect& window) const override;
    void TreeViewFrame(QImage& image, const QRect& window) const override;
    void TreeViewGlyph(QImage& image, const QRect& rect, bool expanded) const override;
    void SizeGrip(QImage& image, const QRect& rect) const override;
    void HeaderItem(QImage& image, const QRect& rect, int state) const override;
    QRect HeaderItemContent(const QRect& rect, int state) const override;
    void FocusRect(QImage& image, const QRect& rect, const QPoint& origin = QPoint()) const override;
    void ScrollBar(QImage& image, const QRect& rect, const QtScrollBarLook& look) const override;
    void ScrollBarCorner(QImage& image, const QRect& rect) const override;
    QSize CheckGlyphSize(const QtCheckLook& look) const override;
    QRect CheckContent(const QRect& rect, const QtCheckLook& look) const override;
    void CheckGlyph(QImage& image, const QRect& box, const QtCheckLook& look) const override;
    bool CheckTextColor(const QtCheckLook& look, SalRgb& color) const override;
    void GroupBoxFrame(QImage& image, const QRect& frame, const QRect& caption, bool enabled) const override;
    bool GroupBoxTextColor(bool enabled, SalRgb& color) const override;

private:
    QtControlColors colors_;
};

void QtSetControlPainter(std::unique_ptr<QtControlPainter> painter);
const QtControlPainter& QtControls();
const QtControlPainter& QtLightControls();
}
