// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtDialogTree.h"
#include "common/ui/DialogPalette.h"
#include "common/ui/TreeViewMetrics.h"
#include "../platform/QtDpiImage.h"

#include "common/ui/ScrollBarLayout.h"

#include <QPainter>

#include <algorithm>
#include <cwctype>

namespace sally::qt
{
namespace
{
void Fill(QImage& image, const QRect& r, SalRgb c)
{
    if (r.isEmpty())
        return;
    QPainter painter(&image);
    painter.fillRect(r, QColor(c.R, c.G, c.B));
}

}

int QtDialogTree::InsertItem(const std::wstring& text, int parent, bool expanded)
{
    Item item;
    item.text = text;
    item.parent = parent >= 0 && parent < ItemCount() ? parent : -1;
    item.level = item.parent >= 0 ? items_[static_cast<size_t>(item.parent)].level + 1 : 0;
    item.expanded = expanded;
    if (item.parent >= 0)
        items_[static_cast<size_t>(item.parent)].hasChildren = true;
    items_.push_back(item);
    return ItemCount() - 1;
}

void QtDialogTree::SetIndent(int indent)
{
    indent_ = std::max(indent, MinimumIndent);
}

void QtDialogTree::SetColors(SalRgb background, SalRgb text)
{
    background_ = background;
    textColor_ = text;
    colorsSet_ = true;
}

int QtDialogTree::ItemHeight() const
{
    return sally::ui::TreeRowHeight(TextFont().Metrics().height, images_.empty() ? 0 : images_.front().height());
}

void QtDialogTree::SetItemImage(int item, int image, int checked)
{
    if (item < 0 || item >= ItemCount())
        return;
    items_[static_cast<size_t>(item)].image = image;
    items_[static_cast<size_t>(item)].checked = checked;
    host_.Repaint();
}

int QtDialogTree::TextOffset(const Item& item) const
{
    const int linesOffset = plain_ ? indent_ * (item.level - 1) : indent_ * item.level;
    return linesOffset + indent_ + ImageWidth();
}

bool QtDialogTree::VerticalBar() const
{
    return plain_ && static_cast<int>(VisibleItems().size()) * ItemHeight() > ClientRect().height();
}

int QtDialogTree::RowsPerPage() const
{
    return std::max(1, ClientRect().height() / ItemHeight());
}

void QtDialogTree::SetFirstVisibleRow(int row)
{
    scrollY_ = std::clamp(row, 0, std::max(0, AccessibleItemCount() - RowsPerPage()));
    host_.Repaint();
}

void QtDialogTree::EnsureVisible(int item)
{
    const std::vector<int> shown = VisibleItems();
    const auto at = std::find(shown.begin(), shown.end(), item);
    if (at == shown.end())
        return;
    const int row = static_cast<int>(at - shown.begin());
    if (row < scrollY_)
        scrollY_ = row;
    else if (row >= scrollY_ + RowsPerPage())
        scrollY_ = row - RowsPerPage() + 1;
    scrollY_ = std::max(0, std::min(scrollY_, static_cast<int>(shown.size()) - RowsPerPage()));
}

int QtDialogTree::RowAt(const QPoint& p) const
{
    const QRect inner = ClientRect();
    if (p.y() < inner.top())
        return -1;
    const int row = scrollY_ + (p.y() - inner.top()) / ItemHeight();
    return row < static_cast<int>(VisibleItems().size()) ? row : -1;
}

int QtDialogTree::TextWidth(int item) const
{
    return TextFont().PlainWidth(items_[static_cast<size_t>(item)].text);
}

int QtDialogTree::TextRectWidth(int item) const
{
    return item >= 0 && item < ItemCount() ? TextWidth(item) + 4 : 0;
}

std::vector<int> QtDialogTree::VisibleItems() const
{
    std::vector<int> shown;
    for (int i = 0; i < ItemCount(); i++)
    {
        bool visible = true;
        for (int p = items_[static_cast<size_t>(i)].parent; p >= 0; p = items_[static_cast<size_t>(p)].parent)
            if (!items_[static_cast<size_t>(p)].expanded)
                visible = false;
        if (visible)
            shown.push_back(i);
    }
    return shown;
}

QRect QtDialogTree::ClientRect() const
{
    return rect_.adjusted(Edge, Edge, -Edge, -Edge);
}

void QtDialogTree::Changed(int item)
{
    if (onSelected_)
        onSelected_(item);
}

void QtDialogTree::Select(int item)
{
    if (item < 0 || item >= ItemCount() || item == selected_)
        return;
    if (selected_ >= 0 && onSelecting_ && !onSelecting_(item))
        return;
    for (int p = items_[static_cast<size_t>(item)].parent; p >= 0; p = items_[static_cast<size_t>(p)].parent)
        if (!items_[static_cast<size_t>(p)].expanded)
            Expand(p, true);
    selected_ = item;
    EnsureVisible(item);
    host_.Repaint();
    Changed(item);
}

void QtDialogTree::Expand(int item, bool expanded)
{
    if (item < 0 || item >= ItemCount() || !items_[static_cast<size_t>(item)].hasChildren ||
        items_[static_cast<size_t>(item)].expanded == expanded)
        return;
    items_[static_cast<size_t>(item)].expanded = expanded;
    if (!expanded)
        for (int p = selected_ >= 0 ? items_[static_cast<size_t>(selected_)].parent : -1; p >= 0;
             p = items_[static_cast<size_t>(p)].parent)
            if (p == item)
            {
                selected_ = item;
                Changed(item);
                break;
            }
    host_.Repaint();
    if (onExpanded_)
        onExpanded_(item, expanded);
}

void QtDialogTree::Paint(QImage& client, bool focused) const
{
    const QtControlPainter& painter = host_.Painter();
    const QtControlColors& c = painter.Colors();
    painter.TreeViewFrame(client, rect_);
    if (plain_)
    {
        PaintPlain(client, focused);
        return;
    }
    const QRect inner = ClientRect();
    const SalRgb back = colorsSet_ ? background_ : c.window;
    const SalRgb ink = colorsSet_ ? textColor_ : c.windowText;
    Fill(client, inner, back);
    QImage cell = CopyLogicalRect(client, inner);
    const QSize cellLogical = LogicalImageSize(cell);
    const int h = ItemHeight();
    const std::vector<int> shown = VisibleItems();
    const QtGdiText& text = TextFont();
    for (size_t row = static_cast<size_t>(scrollY_); row < shown.size(); row++)
    {
        const int i = shown[row];
        const Item& item = items_[static_cast<size_t>(i)];
        const int top = (static_cast<int>(row) - scrollY_) * h;
        if (top >= cellLogical.height())
            break;
        const int bottom = top + h - 1;
        const int linesOffset = indent_ * item.level;
        const int stateOffset = linesOffset + indent_;
        const int textOffset = stateOffset;
        const bool selected = i == selected_;
        SalRgb rowBack = back, rowInk = ink;
        if (selected)
        {
            rowBack = focused ? c.highlight : c.dark ? DialogDarkInactiveSelection : c.systemFace;
            rowInk = focused ? c.highlightText : ink;
        }
        Fill(cell, QRect(0, top, cellLogical.width(), bottom - top), rowBack);
        if (item.hasChildren)
            painter.TreeViewGlyph(cell, QRect(linesOffset, top, stateOffset - linesOffset, bottom - top), item.expanded);
        const int width = TextWidth(i);
        const QRect textRect(textOffset, top, width + 4, bottom - top);
        Fill(cell, textRect, rowBack);
        const int y = (top + bottom - text.Metrics().height) / 2;
        text.DrawPlain(cell, textOffset + 2, y, item.text, QColor(rowInk.R, rowInk.G, rowInk.B));
        if (selected && focused)
            painter.FocusRect(cell, textRect);
    }
    QPainter(&client).drawImage(inner.topLeft(), cell);
}

void QtDialogTree::PaintPlain(QImage& client, bool focused) const
{
    const QtControlPainter& painter = host_.Painter();
    const QtControlColors& c = painter.Colors();
    QRect inner = ClientRect();
    const bool bar = VerticalBar();
    constexpr int ScrollWidth = 17;
    if (bar)
        inner.setRight(inner.right() - ScrollWidth);
    const SalRgb back = colorsSet_ ? background_ : c.window;
    const SalRgb ink = colorsSet_ ? textColor_ : c.windowText;
    Fill(client, inner, back);
    QImage cell = CopyLogicalRect(client, inner);
    const QSize cellLogical = LogicalImageSize(cell);
    const int h = ItemHeight();
    const std::vector<int> shown = VisibleItems();
    const QtGdiText& text = TextFont();
    for (int row = scrollY_; row < static_cast<int>(shown.size()); row++)
    {
        const int i = shown[static_cast<size_t>(row)];
        const Item& item = items_[static_cast<size_t>(i)];
        const int top = (row - scrollY_) * h;
        if (top >= cellLogical.height())
            break;
        const int bottom = top + h - 1;
        const int centery = (top + bottom) / 2;
        const int textOffset = TextOffset(item);
        if (item.image >= 0 && static_cast<size_t>(item.image) < images_.size())
        {
            const QImage& image = images_[static_cast<size_t>(item.image)];
            QPainter(&cell).drawImage(textOffset - image.width(), centery - image.height() / 2, image);
        }
        const bool selected = i == selected_ && focused;
        const SalRgb rowBack = selected ? c.highlight : back, rowInk = selected ? c.highlightText : ink;
        const QRect textRect(textOffset, top, TextWidth(i) + 4, bottom - top);
        Fill(cell, textRect, rowBack);
        const int y = (top + bottom - text.Metrics().height) / 2;
        QImage part = CopyLogicalRect(cell, textRect);
        text.DrawPlain(part, 2, y - top, item.text, QColor(rowInk.R, rowInk.G, rowInk.B));
        QPainter(&cell).drawImage(textRect.topLeft(), part);
        if (selected)
            painter.FocusRect(cell, textRect);
    }
    QPainter(&client).drawImage(inner.topLeft(), cell);
    if (bar)
    {
        QtScrollBarLook look;
        look.vertical = true;
        look.window = true;
        ScrollBarInfo info;
        info.min = 0;
        info.max = static_cast<int>(shown.size()) - 1;
        info.page = RowsPerPage();
        info.pos = scrollY_;
        const QRect area(inner.right() + 1, inner.top(), ScrollWidth, inner.height());
        look.parts = ScrollBarLayoutFor(area.height(), ScrollWidth, ScrollBarMinThumb96, info);
        painter.ScrollBar(client, area, look);
    }
}

void QtDialogTree::KeyWishes(DialogKeyControl& key) const
{
    key.wantsArrows = true;
    key.wantsChars = true;
}

bool QtDialogTree::KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& typed)
{
    (void)modifiers;
    const std::vector<int> shown = VisibleItems();
    if (shown.empty())
        return false;
    const auto at = std::find(shown.begin(), shown.end(), selected_);
    const int row = at == shown.end() ? -1 : static_cast<int>(at - shown.begin());
    const int last = static_cast<int>(shown.size()) - 1;
    const int page = std::max(1, ClientRect().height() / ItemHeight() - 1);
    auto go = [&](int r) {
        Select(shown[static_cast<size_t>(std::clamp(r, 0, last))]);
        return true;
    };
    switch (key)
    {
    case Qt::Key_Up: return go(row <= 0 ? 0 : row - 1);
    case Qt::Key_Down: return go(row < 0 ? 0 : row + 1);
    case Qt::Key_Home: return go(0);
    case Qt::Key_End: return go(last);
    case Qt::Key_PageUp: return go(row - page);
    case Qt::Key_PageDown: return go(row + page);
    case Qt::Key_Left:
        if (selected_ >= 0 && items_[static_cast<size_t>(selected_)].hasChildren && items_[static_cast<size_t>(selected_)].expanded)
            Expand(selected_, false);
        else if (selected_ >= 0 && items_[static_cast<size_t>(selected_)].parent >= 0)
            Select(items_[static_cast<size_t>(selected_)].parent);
        return true;
    case Qt::Key_Right:
        if (selected_ >= 0 && items_[static_cast<size_t>(selected_)].hasChildren)
        {
            if (!items_[static_cast<size_t>(selected_)].expanded)
                Expand(selected_, true);
            else
                Select(selected_ + 1);
        }
        return true;
    case Qt::Key_Plus:
        if (selected_ >= 0)
            Expand(selected_, true);
        return true;
    case Qt::Key_Minus:
        if (selected_ >= 0)
            Expand(selected_, false);
        return true;
    default: break;
    }
    if (onChar_ && key == Qt::Key_Space && onChar_(L" "))
        return true;
    if (onChar_ && !typed.empty() && typed[0] >= 32 && onChar_(typed))
        return true;
    if (typed.size() == 1 && std::iswprint(typed[0]) && typed[0] != L' ')
    {
        const wchar_t letter = static_cast<wchar_t>(std::towupper(typed[0]));
        for (int k = 1; k <= static_cast<int>(shown.size()); k++)
        {
            const int r = (row + k) % static_cast<int>(shown.size());
            const std::wstring& name = items_[static_cast<size_t>(shown[static_cast<size_t>(r)])].text;
            if (!name.empty() && static_cast<wchar_t>(std::towupper(name[0])) == letter)
                return go(r);
        }
        return true;
    }
    return false;
}

void QtDialogTree::MousePress(const QPoint& p, Qt::MouseButton button)
{
    if (button != Qt::LeftButton)
        return;
    host_.SetFocusToId(Id(), true);
    const QRect inner = ClientRect();
    if (plain_)
    {
        const int row = RowAt(p);
        if (row < 0 || p.x() >= inner.right() + 1 - (VerticalBar() ? 17 : 0))
            return;
        const int i = VisibleItems()[static_cast<size_t>(row)];
        const int textOffset = TextOffset(items_[static_cast<size_t>(i)]);
        const int x = p.x() - inner.left();
        if (x < textOffset - ImageWidth() || x >= textOffset + TextWidth(i) + 4)
            return;
        Select(i);
        if (onItemClick_)
            onItemClick_(i);
        return;
    }
    const int row = RowAt(p);
    const std::vector<int> shown = VisibleItems();
    if (p.y() < inner.top() || row < 0 || row >= static_cast<int>(shown.size()))
        return;
    const int i = shown[static_cast<size_t>(row)];
    const Item& item = items_[static_cast<size_t>(i)];
    const int x = p.x() - inner.left();
    if (item.hasChildren && x >= indent_ * item.level && x < indent_ * (item.level + 1))
    {
        Expand(i, !item.expanded);
        return;
    }
    Select(i);
}

void QtDialogTree::MouseDoubleClick(const QPoint& p, Qt::MouseButton button)
{
    if (plain_)
    {
        MousePress(p, button);
        return;
    }
    MousePress(p, button);
    const int row = RowAt(p);
    const std::vector<int> shown = VisibleItems();
    if (button == Qt::LeftButton && row >= 0 && row < static_cast<int>(shown.size()) && shown[static_cast<size_t>(row)] == selected_)
        Expand(selected_, !Expanded(selected_));
}

SalAccessibleNode QtDialogTree::Accessible(bool focused) const
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::Outline;
    node.rect = {rect_.left(), rect_.top(), rect_.right() + 1, rect_.bottom() + 1};
    node.state.focused = focused;
    node.state.focusable = true;
    return node;
}

int QtDialogTree::AccessibleItemCount() const
{
    return static_cast<int>(VisibleItems().size());
}

SalAccessibleNode QtDialogTree::AccessibleItem(int index) const
{
    SalAccessibleNode node;
    const std::vector<int> shown = VisibleItems();
    if (index < 0 || index >= static_cast<int>(shown.size()))
        return node;
    const int i = shown[static_cast<size_t>(index)];
    const QRect inner = ClientRect();
    const int top = inner.top() + (index - scrollY_) * ItemHeight();
    node.role = SalAccessibleRole::OutlineItem;
    node.state.checked = items_[static_cast<size_t>(i)].checked == 1;
    node.name = items_[static_cast<size_t>(i)].text;
    node.value = std::to_wstring(items_[static_cast<size_t>(i)].level);
    node.rect = {inner.left(), top, inner.right() + 1, top + ItemHeight()};
    if (plain_)
    {
        const int textOffset = TextOffset(items_[static_cast<size_t>(i)]);
        node.rect = {inner.left() + textOffset - ImageWidth(), top, inner.left() + textOffset + TextWidth(i) + 4, top + ItemHeight()};
    }
    node.state.selected = i == selected_;
    node.state.offscreen = top >= inner.bottom() + 1 || top + ItemHeight() <= inner.top();
    node.state.focused = i == selected_;
    node.state.focusable = true;
    return node;
}
}
