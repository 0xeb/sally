// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtPluginToolBar.h"

#include "QtMenuPopup.h"
#include "QtSalSvg.h"
#include "QtToolTip.h"
#include "../platform/QtDpiImage.h"
#include "common/ui/DriveBarSpec.h"
#include "common/ui/ToolBarLayout.h"

#include <QCursor>
#include <QFile>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QTimer>

#include <algorithm>
#include <map>
#include <memory>

namespace sally::qt
{
namespace
{
QColor ToQColor(const SalRgb& rgb)
{
    return QColor(rgb.R, rgb.G, rgb.B);
}
QImage Arrow(SalRgb color)
{
    QFile svg(QStringLiteral(":/sally/arrow-down"));
    return QtSalSvg::Rasterize(svg.open(QIODevice::ReadOnly) ? svg.readAll() : QByteArray(), color);
}
const QtGdiText& Measure(const QtMenuFontSpec& font)
{
    thread_local std::map<std::pair<std::wstring, int>, std::unique_ptr<QtGdiText>> fonts;
    auto& slot = fonts[{font.face, font.pixelSize * 2000 + font.weight * 2 + (font.italic ? 1 : 0)}];
    if (!slot)
        slot = std::make_unique<QtGdiText>(font);
    return *slot;
}
std::wstring Prefixed(const QtPluginToolBarItem& item)
{
    if (item.prefix)
        return item.text;
    std::wstring text;
    for (const wchar_t c : item.text)
        text.append(c == L'&' ? 2 : 1, c);
    return text;
}
constexpr int SeparateDropDownWidth(int arrow)
{
    return 2 + arrow + 2;
}
}

QtPluginToolBar::QtPluginToolBar(const QtPluginToolBarStyle& style, std::function<Items()> items, QWidget* parent)
    : QWidget(parent),
      style_(style),
      items_(std::move(items)),
      text_(style.font),
      arrow_(Arrow(style.colors.arrow)),
      arrowGrayed_(Arrow(style.colors.arrowGrayed))
{
    setObjectName(QStringLiteral("pluginToolBar"));
    setMouseTracking(true);
    hover_.SetOwner(this);
    setAttribute(Qt::WA_OpaquePaintEvent);
}

std::vector<QtPluginToolBar::Placed> QtPluginToolBar::Place(const QtPluginToolBarStyle& style, const Items& items, int barHeight)
{
    static const int arrowWidth = Arrow(SalRgb{0, 0, 0}).width();
    const QtGdiText& text = Measure(style.font);
    std::vector<Placed> placed;
    int offset = 0;
    for (const QtPluginToolBarItem& item : items)
    {
        Placed p;
        p.offset = offset;
        if (item.separator)
        {
            p.layout.width = ToolBarSeparatorWidth;
            p.layout.height = barHeight;
        }
        else
        {
            ToolBarItemSpec in;
            in.image = !item.image.isNull();
            in.imageWidth = LogicalImageSize(item.image).width();
            in.imageHeight = LogicalImageSize(item.image).height();
            in.text = !item.text.empty();
            in.textWidth = in.text ? text.TextWidth(Prefixed(item)) : 0;
            in.fontHeight = text.Metrics().height;
            in.innerDropDown = item.wholeDropDown;
            in.outerDropDown = item.separateDropDown;
            in.dropDownWidth = arrowWidth;
            p.layout = ComputeToolBarItem(in, ToolBarPaddingSpec());
        }
        offset += p.layout.width;
        placed.push_back(p);
    }
    return placed;
}

std::vector<QRect> QtPluginToolBar::Cells(const QtPluginToolBarStyle& style, const Items& items, int barHeight)
{
    std::vector<QRect> cells;
    for (const Placed& p : Place(style, items, barHeight))
        cells.emplace_back(p.offset, ToolBarItemTop(barHeight, p.layout.height), p.layout.width, p.layout.height);
    return cells;
}

int QtPluginToolBar::NeededWidth(const QtPluginToolBarStyle& style, const Items& items)
{
    const auto placed = Place(style, items, 0);
    return placed.empty() ? 0 : placed.back().offset + placed.back().layout.width;
}

int QtPluginToolBar::NeededHeight(const QtPluginToolBarStyle& style, bool text, int images)
{
    return ToolBarNeededHeight(text, text ? Measure(style.font).Metrics().height : 0, images > 0, images, false, 0, 0);
}

void QtPluginToolBar::paintEvent(QPaintEvent*)
{
    const int w = width(), h = height();
    if (w <= 0 || h <= 0)
        return;
    QImage bar = MakePaintImage(size(), devicePixelRatioF());
    bar.fill(ToQColor(style_.colors.face));
    const Items items = items_();
    const auto placed = Place(style_, items, h);
    for (size_t i = 0; i < items.size() && placed[i].offset < w; ++i)
    {
        const QtPluginToolBarItem& item = items[i];
        const ToolBarItemLayout& at = placed[i].layout;
        QImage cell = MakePaintImage(at.width, h, devicePixelRatioF());
        cell.fill(ToQColor(style_.colors.face));
        if (item.separator)
        {
            QPainter painter(&cell);
            const int x = ToolBarSeparatorX(at.width);
            painter.fillRect(x, 1, 1, h - 2, ToQColor(style_.colors.separatorDark));
            if (!style_.colors.dark)
                painter.fillRect(x + 1, 1, 1, h - 2, ToQColor(style_.colors.separatorLight));
        }
        else
        {
            const int index = static_cast<int>(i);
            const int top = ToolBarItemTop(h, at.height);
            const bool open = index == pressed_;
            const ToolBarItemLook look =
                ToolBarItemLookFor(index == hover_.Hot(), item.checked, (open && !dropPressed_) || hover_.Pressed(index),
                                   open && dropPressed_, !item.enabled, false, item.separateDropDown);
            const QImage& arrow = item.enabled ? arrow_ : arrowGrayed_;
            const int down = look.bodyDown ? 1 : 0;
            if (look.body != ToolBarFrame::None)
            {
                const int right = item.separateDropDown ? at.width - SeparateDropDownWidth(arrow.width()) : at.width;
                if (look.dither)
                    for (int y = top + 1; y < top + at.height - 1; ++y)
                        for (int x = 1; x < right - 1; ++x)
                            SetLogicalPixel(cell, x, y,
                                          ToQColor(ToolBarDitherIsHighlight(x, y, top) ? style_.colors.ditherHighlight
                                                                                       : style_.colors.ditherFace)
                                              .rgb());
                QtDrawToolBarFrame(cell, 0, top, right, top + at.height, style_.colors, look.body);
                if (look.dropDown != ToolBarFrame::None)
                    QtDrawToolBarFrame(cell, right, top, at.width, top + at.height, style_.colors, look.dropDown);
            }
            if (!item.image.isNull())
                QPainter(&cell).drawImage(at.iconX + down, ToolBarImageY(top, at.height, LogicalImageSize(item.image).height(), look.bodyDown),
                                          item.image);
            if (!item.text.empty())
            {
                const int y = top + down + (at.height - text_.Metrics().height) / 2;
                const std::wstring text = Prefixed(item);
                if (!item.enabled)
                    text_.Draw(cell, at.textX + down + 1, y + 1, text, ToQColor(style_.colors.textHilight), false);
                text_.Draw(cell, at.textX + down, y, text, ToQColor(item.enabled ? style_.colors.text : style_.colors.textShadow), false);
            }
            const int y = ToolBarDropDownY(top, at.height, arrow.height());
            if (item.wholeDropDown)
                QtSalSvg::Blend(cell, at.innerX + down, y + down, arrow);
            if (item.separateDropDown)
                QtSalSvg::Blend(cell, at.outerX, y + (look.dropDownDown ? 1 : 0), arrow);
        }
        QPainter(&bar).drawImage(placed[i].offset, 0, cell);
    }
    QPainter(this).drawImage(0, 0, bar);
}

int QtPluginToolBar::ItemAt(const Items& items, const QPoint& local) const
{
    const auto placed = Place(style_, items, height());
    for (size_t i = 0; i < placed.size(); ++i)
        if (ToolBarItemHit(false, width(), height(), placed[i].offset, placed[i].layout.width, placed[i].layout.height,
                           items[i].separator, local.x(), local.y()))
            return static_cast<int>(i);
    return -1;
}

void QtPluginToolBar::mouseMoveEvent(QMouseEvent* event)
{
    const Items items = items_();
    const int hit = ItemAt(items, event->position().toPoint());
    QPointer<QtPluginToolBar> self(this);
    if (hover_.Move(this, hit, [self, hit](unsigned) {
            return self && self->tip_ ? self->tip_(hit) : std::wstring();
        }))
        update();
}

void QtPluginToolBar::leaveEvent(QEvent* event)
{
    if (hover_.Leave())
        update();
    QWidget::leaveEvent(event);
}

void QtPluginToolBar::Drop(int index)
{
    if (!dropDown_)
        return;
    pressed_ = index;
    update();
    QPointer<QtPluginToolBar> self(this);
    QTimer::singleShot(0, this, [self, index] {
        if (!self)
            return;
        self->dropDown_(index);
        if (!self)
            return;
        self->pressed_ = -1;
        self->hover_.Rehover(self->ItemAt(self->items_(), self->mapFromGlobal(QCursor::pos())));
        self->update();
    });
}

void QtPluginToolBar::mousePressEvent(QMouseEvent* event)
{
    hover_.Dismiss();
    if (event->button() != Qt::LeftButton || pressed_ != -1 || QtMenuPopup::SwallowedPress(event))
        return;
    const Items items = items_();
    const QPoint local = event->position().toPoint();
    const int hit = ItemAt(items, local);
    if (hit < 0 || items[static_cast<size_t>(hit)].separator || !items[static_cast<size_t>(hit)].enabled)
        return;
    const QtPluginToolBarItem& item = items[static_cast<size_t>(hit)];
    const Placed at = Place(style_, items, height())[static_cast<size_t>(hit)];
    dropPressed_ = item.separateDropDown && local.x() >= at.offset + at.layout.width - SeparateDropDownWidth(arrow_.width());
    if (item.dropDown || item.wholeDropDown || dropPressed_)
        Drop(hit);
    else
    {
        hover_.Press(hit);
        update();
    }
}

void QtPluginToolBar::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || !hover_.Down())
        return;
    const Items items = items_();
    const int clicked = hover_.Release(ItemAt(items, event->position().toPoint()));
    update();
    if (clicked >= 0 && clicked < static_cast<int>(items.size()) && items[static_cast<size_t>(clicked)].enabled && command_)
        command_(clicked);
}

int QtPluginToolBar::AccessibleItem(const Items& items, int index) const
{
    for (size_t i = 0; i < items.size(); ++i)
        if (!items[i].separator && index-- == 0)
            return static_cast<int>(i);
    return -1;
}

SalAccessibleNode QtPluginToolBar::AccessibleSelf() const
{
    return AccessibleSurface(SalAccessibleRole::ToolBar, std::wstring(), {0, 0, width(), height()});
}

int QtPluginToolBar::AccessibleChildCount() const
{
    const Items items = items_();
    return static_cast<int>(std::count_if(items.begin(), items.end(), [](const auto& item) { return !item.separator; }));
}

SalAccessibleNode QtPluginToolBar::AccessibleChild(int index) const
{
    const Items items = items_();
    const int i = AccessibleItem(items, index);
    if (i < 0)
        return SalAccessibleNode();
    const QtPluginToolBarItem& item = items[static_cast<size_t>(i)];
    const QRect r = Cells(style_, items, height())[static_cast<size_t>(i)];
    SalAccessibleNode node = AccessibleTooltipButton(tip_ ? tip_(i) : item.text, std::wstring(), L"Press",
                                                     {r.left(), r.top(), r.right() + 1, r.bottom() + 1});
    if (!item.text.empty())
        node.value = item.text;
    node.state.unavailable = !item.enabled;
    node.state.checked = item.checked;
    return node;
}

bool QtPluginToolBar::AccessibleDoDefaultAction(int index)
{
    const Items items = items_();
    const int i = AccessibleItem(items, index);
    if (i < 0 || !items[static_cast<size_t>(i)].enabled)
        return false;
    if (items[static_cast<size_t>(i)].wholeDropDown)
        Drop(i);
    else
        QTimer::singleShot(0, this, [this, i] {
            if (command_)
                command_(i);
        });
    return true;
}
}
