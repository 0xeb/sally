// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtMainToolBar.h"

#include "QtMenuPopup.h"
#include "QtSalSvg.h"
#include "common/ui/MainToolBarButtons.h"
#include "common/ui/DriveBarSpec.h"
#include "common/ui/ToolBarLayout.h"

#include <QFile>
#include "QtToolTip.h"

#include <QCursor>
#include <QMouseEvent>
#include <QPainter>

#include <algorithm>

namespace sally::qt
{
namespace
{
QColor ToQColor(const SalRgb& rgb)
{
    return QColor(rgb.R, rgb.G, rgb.B);
}

constexpr int TopToolBarVertical = 1;

ToolBarPaddingSpec TopToolBarPadding()
{
    ToolBarPaddingSpec padding;
    padding.iconLeft = 2;
    padding.iconRight = 3;
    return padding;
}
}

QtToolBarColors QtToolBarColors::For(const MainFramePaletteColors& system, SalRgb buttonText, bool darkTheme)
{
    QtToolBarColors colors;
    colors.face = darkTheme ? ToolBarDarkColors.Face : system.Fill;
    colors.separatorDark = darkTheme ? ToolBarDarkSeparator : system.LineDark;
    colors.separatorLight = system.LineLight;
    colors.arrow = buttonText;
    colors.arrowGrayed = system.LineDark;
    colors.text = darkTheme ? ToolBarDarkColors.Text : buttonText;
    colors.ditherFace = darkTheme ? ToolBarDarkDitherFace : system.Fill;
    colors.ditherHighlight = darkTheme ? ToolBarDarkDitherHighlight : system.LineLight;
    colors.edgeShadow = system.LineDark;
    colors.edgeLight = system.LineLight;
    colors.textShadow = darkTheme ? ToolBarDarkColors.TextShadow : system.LineDark;
    colors.textHilight = darkTheme ? ToolBarDarkColors.TextHilight : system.LineLight;
    colors.dark = darkTheme;
    return colors;
}

QtMainToolBar::QtMainToolBar(const QtTopToolBarSpec& spec, const QtToolBarColors& colors,
                             std::shared_ptr<const QtToolBarImages> images, QWidget* parent)
    : QWidget(parent),
      spec_(spec),
      colors_(colors),
      images_(std::move(images))
{
    setMouseTracking(true);
    hover_.SetOwner(this);
    setAttribute(Qt::WA_OpaquePaintEvent);
    QFile svg(QStringLiteral(":/sally/arrow-down"));
    const QByteArray arrowSvg = svg.open(QIODevice::ReadOnly) ? svg.readAll() : QByteArray();
    arrow_ = QtSalSvg::Rasterize(arrowSvg, colors.arrow);
    arrowGrayed_ = QtSalSvg::Rasterize(arrowSvg, colors.arrowGrayed);
    Layout();
}

void QtMainToolBar::SetButtons(const std::wstring& buttons)
{
    spec_.buttons = buttons;
    hover_.Leave();
    pressed_ = -1;
    Layout();
    update();
}

void QtMainToolBar::SetCustomizing(bool customizing)
{
    if (customizing_ != customizing)
    {
        customizing_ = customizing;
        setProperty("customizing", customizing);
        update();
    }
}

void QtMainToolBar::Layout()
{
    items_.clear();
    const ToolBarPaddingSpec padding = TopToolBarPadding();
    const int iconSize = images_ != nullptr ? images_->IconSize() : 16;
    const int barHeight = NeededHeight();
    int offset = 0;
    for (const MainToolBarItem& loaded : MainToolBarLoad(spec_.kind, spec_.buttons))
    {
        const int tbbe = loaded.separator ? -1 : loaded.tbbe;
        Item item;
        item.tbbe = tbbe;
        item.id = loaded.id;
        item.offset = offset;
        if (tbbe == -1 && spec_.vertical)
        {
            item.height = ToolBarSeparatorWidth;
        }
        else if (tbbe == -1)
        {
            item.width = ToolBarSeparatorWidth;
            item.height = barHeight - 2 * TopToolBarVertical;
        }
        else
        {
            const MainToolBarButtonLook& look = MainToolBarButtons[tbbe];
            if (look.ImageIndex == 0xFFFF)
                continue;
            ToolBarItemSpec in;
            in.image = true;
            in.imageWidth = iconSize;
            in.imageHeight = iconSize;
            in.innerDropDown = look.WholeDropDown && !spec_.vertical;
            in.outerDropDown = look.DropDown && !spec_.vertical;
            in.dropDownWidth = arrow_.width();
            const ToolBarItemLayout l = ComputeToolBarItem(in, padding);
            item.width = l.width;
            item.height = l.height;
            item.iconX = l.iconX;
            item.innerX = l.innerX;
            item.outerX = l.outerX;
            item.innerDrop = in.innerDropDown;
            item.outerDrop = in.outerDropDown;
            if (static_cast<size_t>(tbbe) < spec_.tooltips.size())
                item.tooltip = ToolTipFromResource(spec_.tooltips[static_cast<size_t>(tbbe)], false);
            const std::wstring name = AccessibleTooltipName(item.tooltip);
            item.grayed = item.id == 0 ||
                          std::find(spec_.unavailable.begin(), spec_.unavailable.end(), name) != spec_.unavailable.end();
        }
        offset += spec_.vertical ? item.height : item.width;
        items_.push_back(item);
    }
    setProperty("buttons", QString::fromStdWString(MainToolBarSave(MainToolBarLoad(spec_.kind, spec_.buttons))));
}

int QtMainToolBar::NeededWidth() const
{
    int width = 0;
    for (const Item& item : items_)
        width = std::max(width, item.width);
    return width;
}

int QtMainToolBar::NeededHeight() const
{
    const int iconSize = images_ != nullptr ? images_->IconSize() : 16;
    return ToolBarNeededHeight(false, 0, true, iconSize, false, iconSize, TopToolBarVertical);
}

void QtMainToolBar::paintEvent(QPaintEvent* event)
{
    (void)event;
    const int w = width(), h = height();
    if (w <= 0 || h <= 0)
        return;
    QImage image(size(), QImage::Format_RGB32);
    image.fill(ToQColor(colors_.face));
    const int iconSize = images_ != nullptr ? images_->IconSize() : 16;
    if (spec_.vertical)
    {
        PaintVertical(image);
        QPainter(this).drawImage(0, 0, image);
        return;
    }
    for (size_t index = 0; index < items_.size(); index++)
    {
        const Item& item = items_[index];
        if (item.offset >= w)
            break;
        QImage cell(item.width, h, QImage::Format_RGB32);
        cell.fill(ToQColor(colors_.face));
        const int top = ToolBarItemTop(h, item.height);
        if (item.tbbe == -1)
        {
            QPainter painter(&cell);
            const int x = ToolBarSeparatorX(item.width);
            painter.fillRect(x, 1, 1, h - 2, ToQColor(colors_.separatorDark));
            if (!colors_.dark)
                painter.fillRect(x + 1, 1, 1, h - 2, ToQColor(colors_.separatorLight));
        }
        else
        {
            const bool grayed = item.grayed && !customizing_;
            const ToolBarItemLook look = ToolBarItemLookFor(static_cast<int>(index) == hover_.Hot(), item.checked,
                                                            static_cast<int>(index) == pressed_ || hover_.Pressed(static_cast<int>(index)), false, grayed,
                                                            customizing_, item.outerDrop);
            const QImage& arrow = grayed ? arrowGrayed_ : arrow_;
            if (look.body != ToolBarFrame::None)
            {
                const int bodyRight = item.outerDrop ? item.width - (2 + arrow.width() + 2) : item.width;
                if (look.dither)
                    for (int y = top + 1; y < top + item.height - 1; y++)
                        for (int x = 1; x < bodyRight - 1; x++)
                            cell.setPixel(x, y, ToQColor(ToolBarDitherIsHighlight(x, y, top) ? colors_.ditherHighlight
                                                                                             : colors_.ditherFace)
                                                    .rgb());
                QtDrawToolBarFrame(cell, 0, top, bodyRight, top + item.height, colors_, look.body);
                if (look.dropDown != ToolBarFrame::None)
                    QtDrawToolBarFrame(cell, bodyRight, top, item.width, top + item.height, colors_, look.dropDown);
            }
            const int down = look.bodyDown ? 1 : 0;
            if (images_ != nullptr)
                images_->Draw(cell, MainToolBarButtons[item.tbbe].ImageIndex, item.iconX + down,
                              ToolBarImageY(top, item.height, iconSize, look.bodyDown), grayed, look.checked);
            const int y = ToolBarDropDownY(top, item.height, arrow.height());
            if (item.innerDrop)
                QtSalSvg::Blend(cell, item.innerX + down, y + down, arrow);
            if (item.outerDrop)
                QtSalSvg::Blend(cell, item.outerX, y + (look.dropDownDown ? 1 : 0), arrow);
        }
        QPainter(&image).drawImage(item.offset, 0, cell);
    }
    QPainter(this).drawImage(0, 0, image);
}

int QtMainToolBar::AccessibleItem(int index) const
{
    int found = -1;
    for (size_t i = 0; i < items_.size(); i++)
        if (items_[i].tbbe != -1 && ++found == index)
            return static_cast<int>(i);
    return -1;
}

SalAccessibleNode QtMainToolBar::AccessibleSelf() const
{
    return AccessibleSurface(SalAccessibleRole::ToolBar, spec_.accessibleName, {0, 0, width(), height()});
}

int QtMainToolBar::AccessibleChildCount() const
{
    int count = 0;
    while (AccessibleItem(count) != -1)
        count++;
    return count;
}

void QtMainToolBar::PaintVertical(QImage& image) const
{
    const int w = width(), h = height();
    const int iconSize = images_ != nullptr ? images_->IconSize() : 16;
    for (const Item& item : items_)
    {
        if (item.offset >= h)
            break;
        QImage cell(w, item.height, QImage::Format_RGB32);
        cell.fill(ToQColor(colors_.face));
        if (item.tbbe == -1)
        {
            QPainter painter(&cell);
            const int y = item.height / 2 - 1;
            painter.fillRect(1, y, w - 2, 1, ToQColor(colors_.separatorDark));
            if (!colors_.dark)
                painter.fillRect(1, y + 1, w - 2, 1, ToQColor(colors_.separatorLight));
        }
        else
        {
            const int index = static_cast<int>(&item - items_.data());
            const int centerOffset = (w - item.width) / 2;
            const bool grayed = item.grayed && !customizing_;
            const ToolBarItemLook look = ToolBarItemLookFor(index == hover_.Hot(), false, hover_.Pressed(index), false,
                                                            grayed, customizing_, false);
            if (look.body != ToolBarFrame::None)
                QtDrawToolBarFrame(cell, 0, centerOffset, item.width, centerOffset + item.height, colors_, look.body);
            if (images_ != nullptr)
                images_->Draw(cell, MainToolBarButtons[item.tbbe].ImageIndex, item.iconX + (look.bodyDown ? 1 : 0),
                              ToolBarImageY(centerOffset, item.height, iconSize, look.bodyDown), grayed);
        }
        QPainter(&image).drawImage(0, item.offset, cell);
    }
}

std::wstring QtMainToolBar::EffectiveTip(const Item& item) const
{
    if(shortcutHint_ && item.tbbe>=0 && static_cast<size_t>(item.tbbe)<spec_.tooltips.size())
        if(auto hint=shortcutHint_(item.id))
        {
            auto text=ToolTipFromResource(spec_.tooltips[item.tbbe],true);
            if(!hint->empty()) text+=L" ("+*hint+L")";
            return text;
        }
    return item.tooltip;
}

SalAccessibleNode QtMainToolBar::AccessibleChild(int index) const
{
    const int i = AccessibleItem(index);
    if (i < 0)
        return SalAccessibleNode();
    const Item& item = items_[static_cast<size_t>(i)];
    const ToolBarItemRectangle r = ToolBarItemRect(spec_.vertical, width(), height(), item.offset, item.width, item.height);
    SalAccessibleNode node = AccessibleTooltipButton(EffectiveTip(item), std::wstring(), spec_.press, {r.left, r.top, r.right, r.bottom});
    node.state.unavailable = item.grayed;
    node.state.checked = item.checked;
    return node;
}

void QtDrawPressedFrame(QImage& cell, int l, int t, int r, int b, const QtToolBarColors& colors)
{
    QtDrawToolBarFrame(cell, l, t, r, b, colors, ToolBarFrame::Sunken);
}

void QtDrawToolBarFrame(QImage& cell, int l, int t, int r, int b, const QtToolBarColors& colors, ToolBarFrame frame)
{
    const bool sunken = frame == ToolBarFrame::Sunken;
    QPainter painter(&cell);
    auto line = [&](int x0, int y0, int x1, int y1, SalRgb c) {
        painter.fillRect(std::min(x0, x1), std::min(y0, y1), std::abs(x1 - x0) + 1, std::abs(y1 - y0) + 1,
                         QColor(c.R, c.G, c.B));
    };
    if (colors.dark)
    {
        const SalRgb upperLeft = sunken ? ToolBarDarkFrameShadow : ToolBarDarkFrameLight;
        const SalRgb lowerRight = sunken ? ToolBarDarkFrameLight : ToolBarDarkFrameShadow;
        line(l, t, r - 1, t, ToolBarDarkFrameBorder);
        line(r - 1, t, r - 1, b - 1, ToolBarDarkFrameBorder);
        line(l, b - 1, r - 1, b - 1, ToolBarDarkFrameBorder);
        line(l, t, l, b - 1, ToolBarDarkFrameBorder);
        if (r - l > 2 && b - t > 2)
        {
            line(l + 1, t + 2, l + 1, b - 2, upperLeft);
            line(l + 1, t + 1, r - 3, t + 1, upperLeft);
            line(r - 2, t + 1, r - 2, b - 3, lowerRight);
            line(l + 2, b - 2, r - 2, b - 2, lowerRight);
        }
        return;
    }
    const SalRgb upperLeft = sunken ? colors.edgeShadow : colors.edgeLight;
    const SalRgb lowerRight = sunken ? colors.edgeLight : colors.edgeShadow;
    painter.fillRect(l, t, r - l, 1, QColor(upperLeft.R, upperLeft.G, upperLeft.B));
    painter.fillRect(l, t, 1, b - t, QColor(upperLeft.R, upperLeft.G, upperLeft.B));
    painter.fillRect(l, b - 1, r - l, 1, QColor(lowerRight.R, lowerRight.G, lowerRight.B));
    painter.fillRect(r - 1, t, 1, b - t, QColor(lowerRight.R, lowerRight.G, lowerRight.B));
}

void QtMainToolBar::SetPressed(int item)
{
    pressed_ = item;
    if (item == -1)
        hover_.Rehover(ItemAt(mapFromGlobal(QCursor::pos())));
    update();
}

int QtMainToolBar::ItemAt(const QPoint& local) const
{
    for (size_t i = 0; i < items_.size(); i++)
    {
        const Item& item = items_[i];
        if (ToolBarItemHit(spec_.vertical, width(), height(), item.offset, item.width, item.height, item.tbbe == -1,
                           local.x(), local.y()))
            return static_cast<int>(i);
    }
    return -1;
}

bool QtToolBarHover::Move(QWidget* bar, int hit, std::function<std::wstring(unsigned item)> text)
{
    const bool wasPressed = downPressed_;
    const bool changed = tracker_.Move(ToolBarPointerHot(hit, down_, downPressed_)) || wasPressed != downPressed_;
    if (toolTip_ != nullptr)
    {
        if (hit < 0)
            toolTip_->SetCurrent(nullptr, 0, {});
        else
            toolTip_->SetCurrent(bar, static_cast<unsigned>(hit), std::move(text));
    }
    Publish();
    return changed;
}

bool QtToolBarHover::Leave()
{
    Dismiss();
    if (down_ != -1)
        return false;
    const bool changed = tracker_.Leave();
    Publish();
    return changed;
}

void QtToolBarHover::Publish() const
{
    if (owner_ == nullptr)
        return;
    owner_->setProperty("hot", tracker_.hot);
    owner_->setProperty("pressed", downPressed_ ? down_ : -1);
}

void QtToolBarHover::Press(int item)
{
    Dismiss();
    down_ = item;
    downPressed_ = true;
    tracker_.Move(item);
    Publish();
}

int QtToolBarHover::Release(int hit)
{
    Dismiss();
    const int clicked = ToolBarPointerClick(hit, down_);
    down_ = -1;
    downPressed_ = false;
    tracker_.Leave();
    Publish();
    return clicked;
}

void QtToolBarHover::Dismiss()
{
    if (toolTip_ != nullptr)
        toolTip_->SetCurrent(nullptr, 0, {});
}

void QtMainToolBar::SetItemEnabled(int tbbe, bool enabled)
{
    for (Item& item : items_)
        if (item.tbbe == tbbe && item.grayed == enabled && item.id != 0)
        {
            item.grayed = !enabled;
            update();
        }
}

void QtMainToolBar::SetItemChecked(int tbbe, bool checked)
{
    for (Item& item : items_)
        if (item.tbbe == tbbe && item.checked != checked)
        {
            item.checked = checked;
            update();
        }
}

void QtMainToolBar::mouseMoveEvent(QMouseEvent* event)
{
    const int hit = ItemAt(mapFromGlobal(event->globalPosition().toPoint()));
    if (hover_.Move(this, hit, [this](unsigned i) { return i < items_.size() ? EffectiveTip(items_[i]) : std::wstring(); }))
        update();
    QWidget::mouseMoveEvent(event);
}

void QtMainToolBar::leaveEvent(QEvent* event)
{
    if (hover_.Leave())
        update();
    QWidget::leaveEvent(event);
}

void QtMainToolBar::mousePressEvent(QMouseEvent* event)
{
    hover_.Dismiss();
    if (QtMenuPopup::SwallowedPress(event))
        return;
    const int x = mapFromGlobal(event->globalPosition().toPoint()).x();
    for (size_t i = 0; i < items_.size(); i++)
    {
        const Item& item = items_[i];
        if (item.tbbe != -1 && item.innerDrop && !item.grayed && x >= item.offset && x < item.offset + item.width &&
            dropDown_ && !spec_.vertical)
        {
            SetPressed(static_cast<int>(i));
            const int top = ToolBarItemTop(height(), item.height);
            dropDown_(item.tbbe, QRect(mapToGlobal(QPoint(item.offset, top)), QSize(item.width, item.height)));
            return;
        }
    }
    const int hit = ItemAt(mapFromGlobal(event->globalPosition().toPoint()));
    if (event->button() == Qt::LeftButton && hit != -1 && dropDown_ && !spec_.vertical)
    {
        const Item& item = items_[static_cast<size_t>(hit)];
        if (item.outerDrop && !item.grayed && x >= item.offset + item.width - (2 + arrow_.width() + 2))
        {
            SetPressed(hit);
            const int top = ToolBarItemTop(height(), item.height);
            dropDown_(item.tbbe, QRect(mapToGlobal(QPoint(item.offset, top)), QSize(item.width, item.height)));
            return;
        }
    }
    if (event->button() == Qt::LeftButton && hit != -1 && !items_[static_cast<size_t>(hit)].grayed &&
        !(items_[static_cast<size_t>(hit)].outerDrop && x >= items_[static_cast<size_t>(hit)].offset + items_[static_cast<size_t>(hit)].width - (2 + arrow_.width() + 2)))
    {
        hover_.Press(hit);
        update();
        return;
    }
    QWidget::mousePressEvent(event);
}

void QtMainToolBar::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && ItemAt(mapFromGlobal(event->globalPosition().toPoint())) == -1)
    {
        hover_.Dismiss();
        if (customize_)
            customize_();
        return;
    }
    mousePressEvent(event);
}

void QtMainToolBar::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && hover_.Down())
    {
        const int clicked = hover_.Release(ItemAt(mapFromGlobal(event->globalPosition().toPoint())));
        update();
        if (clicked != -1 && command_ && !items_[static_cast<size_t>(clicked)].grayed)
            command_(items_[static_cast<size_t>(clicked)].tbbe);
        return;
    }
    QWidget::mouseReleaseEvent(event);
}
}
