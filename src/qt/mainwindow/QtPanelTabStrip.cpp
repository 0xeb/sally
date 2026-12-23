// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtPanelTabStrip.h"
#include "QtMainFrameSpec.h"
#include "../controls/QtControlPainter.h"
#include "common/ui/DrawTextEllipsis.h"
#include "common/ui/SynchronizationMarker.h"
#include "common/PanelSort.h"
#include "common/PathModel.h"
#include "../platform/QtDpiImage.h"
#include "resource.rh2"

#include <QApplication>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>
#include <QVariant>

namespace sally::qt
{
    using namespace tabs;
    namespace
    {
        QColor Rgb(const SalRgb& c) { return QColor(c.R, c.G, c.B); }
        QColor ColorRef(uint32_t c) { return QColor(c & 255, (c >> 8) & 255, (c >> 16) & 255); }
        QColor Blend(QColor base, QColor over, int amount)
        {
            const auto mix = [amount](int a, int b) { return (a * (255 - amount) + b * amount) / 255; };
            return QColor(mix(base.red(), over.red()), mix(base.green(), over.green()), mix(base.blue(), over.blue()));
        }
    }

    QtPanelTabStrip::QtPanelTabStrip(const QtDirectoryLineColors& colors, const QtMenuFontSpec& font, QWidget* parent)
        : QWidget(parent), colors_(colors), text_(font)
    {
        setObjectName(QStringLiteral("tabBar"));
        setAttribute(Qt::WA_OpaquePaintEvent);
        setMouseTracking(true);
        setFocusPolicy(Qt::NoFocus);
        auto glyph = font;
        const int h = text_.Metrics().height;
        glyph.pixelSize = std::max(8, StripHeight(h) - StripAccentHeight(h) - 8);
        badgeText_ = std::make_unique<QtGdiText>(glyph);
        Refresh();
    }

    int QtPanelTabStrip::NeededHeight() const { return StripHeight(text_.Metrics().height); }

    StripLayout QtPanelTabStrip::Layout() const
    {
        const int h = text_.Metrics().height;
        std::vector<int> widths;
        int minWidth = h * 4;
        for (const auto& tab : tabs.Records())
        {
            const int extra = (tab.PairKey ? StripMarkerSize(h) : 0) +
                              (tab.Role == TabRole::Tree ? StripCloseSize(h) + StripSortWidth(h) : 0);
            widths.push_back(text_.PlainWidth(Title(tab)) + 3 * StripPadding(h) + 2 * StripCloseSize(h) + extra);
            minWidth = std::max(minWidth, h * 4 + extra);
        }
        return LayOutStrip(widths, tabs.Active(), {width(), minWidth, h * 16, h + 8, h + 8});
    }

    QRect QtPanelTabStrip::CloseRect(const StripLayout::Slot& slot) const
    {
        const int h = text_.Metrics().height, size = StripCloseSize(h);
        return QRect(slot.Right - StripPadding(h) / 2 - 1 - size, (height() + 2 - size) / 2, size, size);
    }

    QRect QtPanelTabStrip::SortRect(const StripLayout::Slot& slot) const
    {
        const int h = text_.Metrics().height;
        const int right = CloseRect(slot).left() - StripCloseSize(h) - StripPadding(h) / 2;
        const int top = StripAccentHeight(h) + 2;
        return QRect(right - StripSortWidth(h), top, StripSortWidth(h), height() - 2 - top);
    }

    std::wstring QtPanelTabStrip::Title(const tabs::TabRecord& tab) const
    {
        auto title = tab.PairKey && errorTitle ? errorTitle(tab) : std::wstring();
        return title.empty() ? DisplayTitle(tab) : title;
    }

    bool QtPanelTabStrip::NewTabDisabled() const
    {
        return tabs.IsFull() || (tabs.ActiveTab().PairKey && errorTitle && !errorTitle(tabs.ActiveTab()).empty());
    }

    void QtPanelTabStrip::Refresh()
    {
        QVariantList list;
        for (const auto& tab : tabs.Records())
            list.append(QVariantMap{{"id", tab.Id}, {"title", QString::fromStdWString(Title(tab))}, {"path", QString::fromStdWString(FullLocation(tab, PathSeparator(NativePathFlavor())))}, {"locked", tab.Locked}, {"lightColor", static_cast<int>(tab.LightColor)}, {"darkColor", static_cast<int>(tab.DarkColor)}});
        setProperty("tabs", list);
        setProperty("activeTabId", tabs.ActiveTab().Id);
        update();
    }

    void QtPanelTabStrip::SetActivePanel(bool active)
    {
        if (active != activePanel_)
        {
            activePanel_ = active;
            update();
        }
    }

    void QtPanelTabStrip::paintEvent(QPaintEvent*)
    {
        if (size().isEmpty())
            return;
        QImage image = MakePaintImage(size(), devicePixelRatioF());
        const bool dark = colors_.dark;
        const QColor edge = dark ? QColor(62, 62, 66) : colors_.frameShadow;
        const QColor face = dark ? QColor(30, 30, 31) : colors_.face;
        const QColor hotFace = dark ? QColor(52, 52, 56) : colors_.frameHighlight;
        const QColor active = dark ? (activePanel_ ? QColor(64, 64, 70) : QColor(46, 46, 50))
                              : !colors_.captionShown ? QColor(QtControls().Colors().window.R, QtControls().Colors().window.G, QtControls().Colors().window.B)
                                                      : Rgb(activePanel_ ? colors_.caption.ActiveBk : colors_.caption.InactiveBk);
        const QColor normalInk = dark ? QColor(200, 200, 200) : Rgb(colors_.buttonText);
        const int fh = text_.Metrics().height;
        const auto layout = Layout();
        const auto hit = HitTestStrip(layout, hover_.x());
        image.fill(dark ? QColor(24, 24, 25) : colors_.face);
        auto fill = [&](QRect rect, QColor color)
        { QPainter(&image).fillRect(rect, color); };
        auto label = [&](QRect rect, std::wstring text, QColor color, bool centered, const QtGdiText* custom = nullptr)
        {
            const auto& renderer = custom ? *custom : text_;
            if (rect.isEmpty())
                return;
            if (!centered && text_.PlainWidth(text) > rect.width())
            {
                text.resize(DrawTextFitBeforeEllipsis(text, rect.width(), [this](const std::wstring& part)
                                                      { return text_.PlainWidth(part); }));
                text += L"...";
            }
            QImage cell = CopyLogicalRect(image, rect);
            renderer.DrawPlain(cell, centered ? (rect.width() - renderer.PlainWidth(text)) / 2 : 0,
                               rect.height() / 2 - renderer.Metrics().height / 2, text, color);
            QPainter p(&image);
            BlitLogicalImage(p, rect, cell, QRect(QPoint(), rect.size()));
        };
        fill(QRect(0, height() - 1, width(), 1), edge);
        for (size_t i = 0; i < tabs.Count(); ++i)
        {
            const auto& slot = layout.Slots[i];
            if (!slot.Visible)
                continue;
            const auto& tab = tabs.At(i);
            const bool selected = i == tabs.Active();
            const bool hot = hit.Kind == StripHitKind::Tab && hit.Index == i;
            const int top = selected ? 1 : 3;
            TabColorShades shades{};
            const bool colored = ShadesFor(tab.ColorFor(dark), dark, shades);
            QColor bg = colored ? ColorRef(shades.Tint) : selected ? active
                                                            : hot        ? hotFace
                                                                         : face;
            if (colored && hot && !selected)
                bg = Blend(bg, dark ? Qt::white : Qt::black, dark ? 26 : 14);
            const QColor normalTabInk = colored ? ColorRef(shades.Text) : !selected ? normalInk
                                                             : dark        ? (activePanel_ ? QColor(235, 235, 235) : QColor(190, 190, 190))
                                                                           : Rgb(activePanel_ ? colors_.caption.ActiveText : colors_.caption.InactiveText);
            const QColor ink = !tab.Dormant ? normalTabInk : colored ? Blend(normalTabInk, ColorRef(shades.Tint), 110)
                                                  : dark ? QColor(140, 140, 140) : Rgb(QtControls().Colors().systemGrayText);
            const int tw = slot.Right - slot.Left - 1;
            fill(QRect(slot.Left, top, tw, height() - top - (selected ? 0 : 1)), bg);
            if (selected)
                fill(QRect(slot.Left, top, tw, StripAccentHeight(fh)),
                     colored ? ColorRef(shades.Line) : activePanel_ ? Rgb(QtControls().Colors().highlight)
                                                   : dark           ? QColor(90, 90, 96)
                                                                    : Rgb(QtControls().Colors().systemGrayText));
            fill(QRect(slot.Right - 1, 1, 1, height() - 2), edge);
            const QRect close = CloseRect(slot);
            const QRect arrow = close.translated(-close.width(), 0);
            int left = slot.Left + StripPadding(fh);
            const bool tree = tab.Role == TabRole::Tree;
            if (tree)
            {
                const int x = left + 2, y = (top + height()) / 2;
                QPainter p(&image);
                p.setPen(ink);
                p.setBrush(Qt::white);
                p.drawLine(x, y - 5, x, y + 5);
                p.drawLine(x, y, x + 4, y);
                p.drawLine(x, y + 5, x + 4, y + 5);
                p.drawRect(x + 4, y - 2, 3, 3);
                p.drawRect(x + 4, y + 3, 3, 3);
                left += StripCloseSize(fh);
            }
            if (tab.PairKey)
            {
                const int size = StripMarkerSize(fh);
                const QRect area(left + 1, top + (height() - top - size) / 2 + 1, size - 2, size - 2);
                auto pt = [&](int x, int y) { return area.topLeft() + QPoint(x * area.width() / 20, y * area.height() / 20); };
                auto rect = [&](int l, int t, int r, int b) { return QRect(pt(l, t), pt(r, b) - QPoint(1, 1)); };
                QPainter p(&image);
                p.setPen(QPen(ink, std::max(1, area.width() / 12)));
                sally::ui::DrawMarker(tab.SyncMarker,
                    [&](int l, int t, int r, int b) { p.drawEllipse(rect(l, t, r, b).adjusted(0, 0, -1, -1)); },
                    [&](int l, int t, int r, int b) { p.drawRect(rect(l, t, r, b).adjusted(0, 0, -1, -1)); },
                    [&](std::initializer_list<sally::ui::MarkerPoint> points, bool closed = false) {
                        QPolygon polygon;
                        for (auto v : points)
                            polygon << pt(v.x, v.y);
                        if (closed) polygon << polygon.first();
                        p.drawPolyline(polygon);
                    },
                    [&](int l, int t, int r, int b, int sx, int sy, int ex, int ey) {
                        const auto a = rect(l, t, r, b);
                        const QLineF start(a.center(), pt(sx, sy)), end(a.center(), pt(ex, ey));
                        p.drawArc(a, qRound(start.angle() * 16), qRound(start.angleTo(end) * 16));
                    },
                    [&](unsigned value) {
                        p.end();
                        label(area, std::to_wstring(value), ink, true);
                    });
                if (!p.isActive())
                {
                    p.begin(&image);
                    p.setPen(QPen(ink, std::max(1, area.width() / 12)));
                }
                const auto status = linkState ? linkState(tab) : tabs::SynchronizationState::Unlinked;
                auto stroke = [&](QPoint a, QPoint b) {
                    const auto delta = b - a;
                    if (!delta.isNull())
                        p.drawLine(a, b - QPoint((delta.x() > 0) - (delta.x() < 0), (delta.y() > 0) - (delta.y() < 0)));
                };
                if (status == tabs::SynchronizationState::Unavailable)
                {
                    stroke(pt(13, 13), pt(19, 19));
                    stroke(pt(19, 13), pt(13, 19));
                }
                else if (status == tabs::SynchronizationState::Paused)
                {
                    stroke(pt(14, 13), pt(14, 19));
                    stroke(pt(18, 13), pt(18, 19));
                }
                else if (status == tabs::SynchronizationState::Following)
                    for (int at : {11, 14, 17})
                        p.drawEllipse(rect(at, 16, at + 1, 18).adjusted(0, 0, -1, -1));
                left += size;
            }
            const QRect sort = SortRect(slot);
            if (tree)
            {
                QPainter p(&image);
                p.setPen(ink);
                p.drawRect(sort.adjusted(0, 0, -1, -1));
                p.end();
                const bool date = tab.SortType == stTime;
                const QRect criterion = sort.adjusted(3, 0, 2 - sort.width() / 2, 0);
                if (date)
                {
                    QPainter calendar(&image);
                    calendar.setPen(ink);
                    const int s = std::max(8, std::min(fh - 3, sort.height() - 4));
                    const int x = criterion.left(), y = sort.y() + (sort.height() - s) / 2;
                    calendar.drawRect(x, y + 2, s - 1, s - 3);
                    calendar.drawLine(x, y + s / 3 + 2, x + s - 1, y + s / 3 + 2);
                    for (int at : {s / 3, 2 * s / 3}) calendar.drawLine(x + at, y, x + at, y + 3);
                    calendar.drawLine(x + 3, y + s - 3, x + s - 4, y + s - 3);
                }
                else label(criterion, L"A", ink, true, badgeText_.get());
                label(sort.adjusted(criterion.right() - sort.left(), 0, 0, 0),
                      tab.ReverseSort != (date && newerOnTop) ? L"\u2193" : L"\u2191", ink, true, badgeText_.get());
            }
            label(QRect(left, top, (tree ? sort.left() : arrow.left()) - 2 - left, height() - top), Title(tab), ink, false);
            label(arrow, L"\u25be", ink, true);
            if (tab.Locked)
            {
                QPainter p(&image);
                p.setPen(ink);
                const int w = close.width(), x = close.left(), y = close.top();
                p.fillRect(x + w / 6, y + w / 2 - 1, w - 2 * (w / 6), w - w / 2, ink);
                p.drawRect(x + w / 3, y + w / 4, w - 2 * (w / 3) - 1, w / 2 - w / 4);
            }
            else if (tabs.Count() > 1 && (hot || selected))
            {
                QPainter p(&image);
                if (close.contains(hover_))
                    p.fillRect(close, dark ? QColor(80, 80, 86) : edge);
                p.setPen(normalTabInk);
                const int d = close.width() / 4;
                p.drawLine(close.topLeft() + QPoint(d, d), close.bottomRight() - QPoint(d, d));
                p.drawLine(close.topRight() + QPoint(-d, d), close.bottomLeft() + QPoint(d, -d));
            }
        }
        if (dragging_)
        {
            const auto gap = DropGapAt(layout, hover_.x());
            int x = -1;
            if (gap < layout.Slots.size() && layout.Slots[gap].Visible)
                x = layout.Slots[gap].Left;
            else
                for (const auto& slot : layout.Slots)
                    if (slot.Visible)
                        x = slot.Right - 1;
            if (x >= 0)
                fill(QRect(std::max(0, x - 1), 1, x + 2 - std::max(0, x - 1), height() - 1), Rgb(QtControls().Colors().highlight));
        }
        if (layout.Overflow)
        {
            QRect more(layout.OverflowLeft, 3, (layout.NewTab ? layout.NewTabLeft : width()) - layout.OverflowLeft, height() - 4);
            fill(more, face);
            label(more.adjusted(0, 0, 0, 1), L"\u25be", normalInk, true);
        }
        if (layout.NewTab)
        {
            QRect plus(layout.NewTabLeft, 3, width() - layout.NewTabLeft, height() - 4);
            fill(plus, hit.Kind == StripHitKind::NewTab && !NewTabDisabled() ? hotFace : face);
            fill(QRect(plus.x(), 1, 1, height() - 2), edge);
            label(plus.adjusted(0, 0, 0, 1), L"+", NewTabDisabled() ? (dark ? QColor(110, 110, 116) : Rgb(QtControls().Colors().systemGrayText)) : normalInk, true);
        }
        QPainter(this).drawImage(0, 0, image);
    }

    void QtPanelTabStrip::mousePressEvent(QMouseEvent* e)
    {
        pressed_ = e->position().toPoint();
        const auto layout = Layout();
        const auto hit = HitTestStrip(layout, pressed_.x());
        dragId_ = 0;
        dragging_ = false;
        if (e->button() != Qt::LeftButton)
            return;
        if (focusPanel)
            focusPanel();
        if (hit.Kind == StripHitKind::Tab)
        {
            const auto id = tabs.At(hit.Index).Id;
            const auto close = CloseRect(layout.Slots[hit.Index]);
            const auto arrow = close.translated(-close.width(), 0);
            if (tabs.At(hit.Index).Role == TabRole::Tree && SortRect(layout.Slots[hit.Index]).contains(pressed_) && sortMenu)
                sortMenu(id, mapToGlobal(SortRect(layout.Slots[hit.Index]).bottomRight() + QPoint(0, 1)));
            else if (arrow.contains(pressed_))
            {
                if (menu)
                    menu(id, mapToGlobal(QPoint(arrow.left(), arrow.bottom() + 1)), false);
            }
            else if (close.contains(pressed_) && tabs.Count() > 1 && !tabs.At(hit.Index).Locked)
            {
                if (command)
                    command(CM_TAB_CLOSE, id);
            }
            else if (activate)
            {
                dragId_ = id;
                activate(id);
            }
        }
        else if (hit.Kind == StripHitKind::NewTab && !NewTabDisabled() && command)
            command(CM_TAB_NEW, tabs.ActiveTab().Id);
        else if (hit.Kind == StripHitKind::Overflow && menu)
            menu(tabs.ActiveTab().Id, mapToGlobal(QPoint(layout.OverflowLeft, height())), true);
    }

    void QtPanelTabStrip::mouseDoubleClickEvent(QMouseEvent* e)
    {
        if (e->button() == Qt::LeftButton && HitTestStrip(Layout(), e->position().toPoint().x()).Kind == StripHitKind::None && command)
            command(CM_TAB_NEW, tabs.ActiveTab().Id);
        else
            mousePressEvent(e);
    }

    void QtPanelTabStrip::mouseMoveEvent(QMouseEvent* e)
    {
        hover_ = e->position().toPoint();
        if (dragId_ && (e->buttons() & Qt::LeftButton) && (hover_ - pressed_).manhattanLength() >= QApplication::startDragDistance())
            dragging_ = true;
        update();
    }
    void QtPanelTabStrip::mouseReleaseEvent(QMouseEvent* e)
    {
        const auto hit = HitTestStrip(Layout(), e->position().toPoint().x());
        if (e->button() == Qt::RightButton && menu)
            menu(hit.Kind == StripHitKind::Tab ? tabs.At(hit.Index).Id : tabs.ActiveTab().Id, e->globalPosition().toPoint(), false);
        if (e->button() == Qt::MiddleButton && hit.Kind == StripHitKind::Tab && command)
            command(CM_TAB_CLOSE, tabs.At(hit.Index).Id);
        if (e->button() == Qt::LeftButton && dragging_ && moveToGap)
            moveToGap(dragId_, DropGapAt(Layout(), e->position().toPoint().x()));
        dragId_ = 0;
        dragging_ = false;
        update();
    }
    void QtPanelTabStrip::leaveEvent(QEvent*)
    {
        hover_ = {-1, -1};
        update();
    }
    void QtPanelTabStrip::wheelEvent(QWheelEvent* e)
    {
        const int delta = e->angleDelta().y();
        if ((wheelDelta_ > 0) != (delta > 0) || tabs.Count() < 2)
            wheelDelta_ = 0;
        if (tabs.Count() < 2 || delta == 0)
            return;
        wheelDelta_ += delta;
        while (std::abs(wheelDelta_) >= 120)
        {
            const bool back = wheelDelta_ > 0;
            wheelDelta_ += back ? -120 : 120;
            if (command)
                command(back ? CM_TAB_PREV : CM_TAB_NEXT, tabs.ActiveTab().Id);
        }
        e->accept();
    }
    bool QtPanelTabStrip::event(QEvent* e)
    {
        if (e->type() == QEvent::ToolTip)
        {
            auto* tip = static_cast<QHelpEvent*>(e);
            const auto hit = HitTestStrip(Layout(), tip->pos().x());
            const auto text = hit.Kind == StripHitKind::NewTab ? (tabs.IsFull() ? limitTip : newTip) : hit.Kind == StripHitKind::Tab ? FullLocation(tabs.At(hit.Index), PathSeparator(NativePathFlavor()))
                                                                                                          : std::wstring();
            QToolTip::showText(tip->globalPos(), QString::fromStdWString(text), this);
            return true;
        }
        return QWidget::event(e);
    }
    SalAccessibleNode QtPanelTabStrip::AccessibleSelf() const
    {
        return AccessibleSurface(SalAccessibleRole::PageTabList, {}, {0, 0, width(), height()});
    }
    int QtPanelTabStrip::AccessibleChildCount() const
    {
        return static_cast<int>(tabs.Count()) + 1 + (tabs.ActiveTab().Role == TabRole::Tree);
    }
    SalAccessibleNode QtPanelTabStrip::AccessibleChild(int index) const
    {
        const auto layout = Layout();
        if (index == static_cast<int>(tabs.Count()) + 1 && tabs.ActiveTab().Role == TabRole::Tree)
        {
            const auto& slot = layout.Slots[tabs.Active()];
            const auto rect = SortRect(slot);
            auto node = AccessibleSurface(SalAccessibleRole::PushButton, sortDescription,
                                          {rect.left(), rect.top(), rect.right() + 1, rect.bottom() + 1});
            node.state.invisible = !slot.Visible;
            return node;
        }
        if (index == static_cast<int>(tabs.Count()))
        {
            auto node = AccessibleSurface(SalAccessibleRole::PushButton, newLabel, {layout.NewTabLeft, 0, width(), height()});
            node.state.unavailable = NewTabDisabled();
            return node;
        }
        if (index < 0 || static_cast<size_t>(index) >= tabs.Count())
            return {};
        const auto& slot = layout.Slots[index];
        auto node = AccessibleSurface(SalAccessibleRole::PageTab, Title(tabs.At(index)), {slot.Left, 0, slot.Right, height()});
        node.state.selected = static_cast<size_t>(index) == tabs.Active();
        node.state.invisible = !slot.Visible;
        return node;
    }
    bool QtPanelTabStrip::AccessibleDoDefaultAction(int index)
    {
        if (index == static_cast<int>(tabs.Count()) + 1 && tabs.ActiveTab().Role == TabRole::Tree && sortMenu)
            sortMenu(tabs.ActiveTab().Id, mapToGlobal(SortRect(Layout().Slots[tabs.Active()]).bottomRight() + QPoint(0, 1)));
        else if (index == static_cast<int>(tabs.Count()) && command && !NewTabDisabled())
            command(CM_TAB_NEW, tabs.ActiveTab().Id);
        else if (index >= 0 && static_cast<size_t>(index) < tabs.Count() && activate)
            activate(tabs.At(index).Id);
        else
            return false;
        return true;
    }
}
