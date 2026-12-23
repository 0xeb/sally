// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
class QtDialogTree final : public QtDialogControl
{
public:
    using QtDialogControl::QtDialogControl;

    int InsertItem(const std::wstring& text, int parent, bool expanded);
    int ItemCount() const { return static_cast<int>(items_.size()); }
    void SetIndent(int indent);
    int Indent() const { return indent_; }
    int TextRectWidth(int item) const;
    void Select(int item);
    int Selected() const { return selected_; }
    int FirstVisibleRow() const { return scrollY_; }
    int RowsPerPage() const;
    void SetFirstVisibleRow(int row);
    void RevealSelection() { EnsureVisible(selected_); }
    void SetOnSelected(std::function<void(int item)> selected) { onSelected_ = std::move(selected); }
    void SetOnSelecting(std::function<bool(int item)> selecting) { onSelecting_ = std::move(selecting); }
    void Expand(int item, bool expanded);
    bool Expanded(int item) const { return item >= 0 && item < ItemCount() && items_[static_cast<size_t>(item)].expanded; }
    void SetOnExpanded(std::function<void(int item, bool expanded)> expanded) { onExpanded_ = std::move(expanded); }
    void SetThemed(bool themed) { themed_ = themed; }
    void SetPlain(bool plain) { plain_ = plain; }
    void SetImages(std::vector<QImage> images) { images_ = std::move(images); }
    void SetItemImage(int item, int image, int checked = -1);
    void SetOnItemClick(std::function<void(int item)> clicked) { onItemClick_ = std::move(clicked); }
    void SetOnChar(std::function<bool(const std::wstring& text)> typed) { onChar_ = std::move(typed); }
    void SetColors(SalRgb background, SalRgb text);

    void Paint(QImage& client, bool focused) const override;
    void KeyWishes(DialogKeyControl& key) const override;
    bool KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& text) override;
    void MousePress(const QPoint& p, Qt::MouseButton button) override;
    void MouseDoubleClick(const QPoint& p, Qt::MouseButton button) override;
    SalAccessibleNode Accessible(bool focused) const override;
    int AccessibleItemCount() const override;
    SalAccessibleNode AccessibleItem(int index) const override;

private:
    static constexpr int Edge = 2;
    static constexpr int MinimumIndent = 19;
    struct Item
    {
        std::wstring text;
        int parent = -1;
        int level = 0;
        bool expanded = false;
        bool hasChildren = false;
        int image = -1;
        int checked = -1;
    };
    int ImageWidth() const { return images_.empty() ? 0 : images_.front().width(); }
    int TextOffset(const Item& item) const;
    bool VerticalBar() const;
    void EnsureVisible(int item);
    int RowAt(const QPoint& p) const;
    bool plain_ = false;
    std::vector<QImage> images_;
    int scrollY_ = 0;
    std::function<void(int)> onItemClick_;
    std::function<bool(const std::wstring&)> onChar_;
    int ItemHeight() const;
    std::vector<int> VisibleItems() const;
    QRect ClientRect() const;
    int TextWidth(int item) const;
    void Changed(int item);
    void PaintPlain(QImage& client, bool focused) const;

    std::vector<Item> items_;
    int indent_ = MinimumIndent;
    int selected_ = -1;
    bool themed_ = true;
    bool colorsSet_ = false;
    SalRgb background_{255, 255, 255}, textColor_{0, 0, 0};
    std::function<void(int)> onSelected_;
    std::function<bool(int)> onSelecting_;
    std::function<void(int, bool)> onExpanded_;
};
}
