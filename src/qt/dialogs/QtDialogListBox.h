// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <vector>

#include "QtDialogHost.h"
#include "common/ui/ScrollBarLayout.h"
#include "../controls/QtEditLine.h"

#include <functional>

namespace sally::qt
{
class QtDialogListBox final : public QtDialogControl
{
public:
    using QtDialogControl::QtDialogControl;

    void FitWholeRows(int itemHeight);
    void SetItemHeight(int height);
    int ItemHeight() const { return itemHeight_; }

    void SetExtendedSelection(bool on) { extended_ = on; }
    void SetSel(int row, bool on);
    bool IsSelected(int row) const;
    int SelCount() const;
    std::vector<int> SelectedRows() const;
    void SetRowName(std::function<std::wstring(int row)> name) { rowName_ = std::move(name); }
    void SetTextRows(std::function<std::wstring(int)> text);
    void SetEditableRows(std::function<std::wstring(int)> text,
                         std::function<const QtGdiText&(int)> font = {});
    void SetHorizontalExtent(int extent) { horizontalExtent_=extent; left_=0; host_.Repaint(); }

    void ResetContent();
    void InsertRow(int index);
    void DeleteRow(int index);
    void SetCurSel(int index);
    int Count() const { return count_; }
    int Selected() const { return selected_; }
    int TopIndex() const { return top_; }

    using DrawRow = std::function<void(QImage& image, const QRect& rect, int row, bool selected, bool listFocused)>;
    void SetDrawRow(DrawRow draw) { drawRow_ = std::move(draw); }
    void SetBackground(SalRgb background) { background_ = background; }
    void SetSelChange(std::function<void(int row)> changed) { selChange_ = std::move(changed); }
    void SetOnPress(std::function<bool(int row, const QPoint& p)> press) { press_ = std::move(press); }
    void SetDoubleClick(std::function<void()> doubleClick) { doubleClick_ = std::move(doubleClick); }
    void SetDragList(std::function<bool(int row)> begin, std::function<void(const QPoint& p)> dragging,
                     std::function<void(const QPoint& p)> dropped)
    {
        dragBegin_ = std::move(begin);
        dragging_ = std::move(dragging);
        dropped_ = std::move(dropped);
    }
    bool Dragging() const { return drag_; }
    int DropRow() const { return dropRow_; }

    void EditRow(const std::wstring& text, int start = 0, int end = -1);
    bool Editing() const { return editing_; }
    void EndEdit(bool keep);
    void SetOnEndEdit(std::function<void(int row, const std::wstring* text)> end) { endEdit_ = std::move(end); }
    void TypeIntoEdit(const std::wstring& text);
    void SetEditInset(int width) { editInset_ = width; }
    void SetOnKey(std::function<bool(int key, Qt::KeyboardModifiers modifiers, const std::wstring& text)> key)
    {
        onKey_ = std::move(key);
    }

    int RowAt(const QPoint& p) const;
    QRect RowRect(int row) const;
    QRect ClientRect() const;
    void SetTopIndex(int top);

    void Paint(QImage& client, bool focused) const override;
    void KeyWishes(DialogKeyControl& key) const override;
    bool KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& text) override;
    void MousePress(const QPoint& p, Qt::MouseButton button) override;
    void MouseDoubleClick(const QPoint& p, Qt::MouseButton button) override;
    void MouseMove(const QPoint& p, Qt::MouseButtons buttons) override;
    void MouseRelease(const QPoint& p, Qt::MouseButton button) override;
    bool Wheel(const QPoint& p, const QPoint& angleDelta) override;
    void FocusChanged(bool focused) override;
    SalAccessibleNode Accessible(bool focused) const override;
    int AccessibleItemCount() const override { return count_; }
    SalAccessibleNode AccessibleItem(int index) const override;

private:
    static constexpr int Edge = 2;
    int PageSize() const;
    int MaxTop() const;
    QRect BarRect() const;
    QRect HorizontalBarRect() const;
    ScrollBarInfo BarInfo() const;
    void MakeVisible(int row, bool fully);
    void MoveCaret(int row);
    void Notify();

    void SelectOnly(int row);
    void SelectRange(int from, int to, bool keepOthers);

    bool extended_ = false;
    bool stringRows_ = false, horizontalDrag_ = false;
    int horizontalExtent_ = 0, left_ = 0;
    std::vector<bool> sel_;
    int anchor_ = 0;
    std::function<std::wstring(int)> rowName_;
    std::function<bool(int, const QPoint&)> press_;
    int itemHeight_ = 16;
    int count_ = 0;
    int selected_ = -1;
    int caret_ = 0;
    int top_ = 0;
    SalRgb background_{255, 255, 255};
    DrawRow drawRow_;
    std::function<void(int)> selChange_;
    std::function<void()> doubleClick_;
    std::function<bool(int)> dragBegin_;
    std::function<void(const QPoint&)> dragging_, dropped_;
    bool drag_ = false;
    int dropRow_ = -1;
    bool captured_ = false;
    bool thumbDrag_ = false;
    int wheelY_ = 0;
    int thumbOffset_ = 0;
    bool editing_ = false;
    mutable QtEditLine editLine_;
    int editInset_ = 0;
    std::function<void(int, const std::wstring*)> endEdit_;
    std::function<bool(int, Qt::KeyboardModifiers, const std::wstring&)> onKey_;
    void PaintEdit(QImage& client) const;
};
}
