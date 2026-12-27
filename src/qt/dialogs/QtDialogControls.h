// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ui/EditMultiLine.h"

#include "common/SalWinTypes.h"

class QTimer;

#include "QtDialogHost.h"
#include "../controls/QtEditLine.h"
#include "common/ui/IconPixels.h"
#include "common/ui/DateTimeFields.h"
#include "common/ui/ScrollBarLayout.h"
#include "common/ui/EditLineWrap.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace sally::qt
{
class QtDialogStatic final : public QtDialogControl
{
public:
    using QtDialogControl::QtDialogControl;
    QSize WrapPlainText(int width);
    void Paint(QImage& client, bool focused) const override;
    SalAccessibleNode Accessible(bool focused) const override;
    void SetShownText(const std::wstring& shown)
    {
        shown_ = shown;
        host_.Repaint();
    }
    void SetSallyText(bool sally)
    {
        sallyText_ = sally;
        host_.Repaint();
    }

private:
    std::wstring shown_;
    bool sallyText_ = false;
};

class QtDialogIcon final : public QtDialogControl
{
public:
    using QtDialogControl::QtDialogControl;
    void SetImage(const QImage& image);
    void Paint(QImage& client, bool focused) const override;

private:
    QImage image_;
};

class QtDialogPushButton final : public QtDialogControl
{
public:
    using QtDialogControl::QtDialogControl;
    void Paint(QImage& client, bool focused) const override;
    bool KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& text) override;
    void KeyRelease(int key);
    void MousePress(const QPoint& p, Qt::MouseButton button) override;
    void MouseMove(const QPoint& p, Qt::MouseButtons buttons) override;
    void MouseRelease(const QPoint& p, Qt::MouseButton button) override;
    void MouseLeave() override;
    void FocusChanged(bool focused) override;
    void Click() override;
    SalAccessibleNode Accessible(bool focused) const override;

    enum SallyFlags : std::uint32_t
    {
        SallyRightArrow = 1,
        SallyMore = 2,
        SallyCheckBox = 4,
        SallyDropDown = 8,
        SallyColorArrow = 16,
        SallyColor = 32,
    };
    void SetColorSample(SalRgb text, SalRgb background);
    void SetSallyButton(std::uint32_t flags, const SalIconPixels* icon = nullptr);
    void SetChecked(bool checked);
    bool Checked() const { return checked_; }
    void SetDropDown(std::function<void(const QRect& button, bool keyboard)> dropped) { dropped_ = std::move(dropped); }
    void SetDropPressed(bool pressed);
    void KeyWishes(DialogKeyControl& key) const override;

private:
    QtButtonLook Look(bool focused) const;
    int DropPartWidth() const;
    std::function<void(const QRect&, bool)> dropped_;
    bool dropPressed_ = false;
    void PaintSally(QImage& client, bool focused) const;
    bool sally_ = false;
    std::uint32_t sallyFlags_ = 0;
    SalIconPixels icon_;
    SalRgb sampleText_{0, 0, 0}, sampleBack_{255, 255, 255};
    mutable std::unique_ptr<QtGdiText> sampleFont_;
    bool checked_ = false;
    bool pushed_ = false;
    bool hot_ = false;
    bool mouseDown_ = false;
    bool spaceDown_ = false;
};

class QtDialogProgressBar final : public QtDialogControl
{
public:
    using QtDialogControl::QtDialogControl;
    void SetProgress(int permille);
    int Progress() const { return progress_; }
    void Paint(QImage& client, bool focused) const override;
    SalAccessibleNode Accessible(bool focused) const override;

private:
    int progress_ = 0;
};

class QtDialogCheck final : public QtDialogControl
{
public:
    using QtDialogControl::QtDialogControl;
    bool Checked() const { return checked_; }
    void SetChecked(bool checked);
    int CheckState() const { return mixed_ ? 2 : checked_ ? 1 : 0; }
    void SetCheckState(int state);
    bool Radio() const { return (style_ & 0xF) == 0x4 || (style_ & 0xF) == 0x9; }
    bool ThreeState() const { return (style_ & 0xF) == 0x5 || (style_ & 0xF) == 0x6; }
    bool Automatic() const { return (style_ & 0xF) == 0x9 || (style_ & 0xF) == 0x3 || (style_ & 0xF) == 0x6; }
    void Paint(QImage& client, bool focused) const override;
    bool KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& text) override;
    void KeyRelease(int key);
    void MousePress(const QPoint& p, Qt::MouseButton button) override;
    void MouseMove(const QPoint& p, Qt::MouseButtons buttons) override;
    void MouseRelease(const QPoint& p, Qt::MouseButton button) override;
    void MouseLeave() override;
    void Click() override;
    SalAccessibleNode Accessible(bool focused) const override;

private:
    bool checked_ = false;
    bool mixed_ = false;
    bool pushed_ = false;
    bool hot_ = false;
    bool mouseDown_ = false;
    bool spaceDown_ = false;
};

class QtDialogStatusBar : public QtDialogControl
{
public:
    using QtDialogControl::QtDialogControl;
    void SetParts(std::vector<int> rights);
    void SetPartText(size_t part, const std::wstring& text);
    void UseSystemPalette() { systemPalette_ = true; }
    void Paint(QImage& client, bool focused) const override;
    SalAccessibleNode Accessible(bool focused) const override;

protected:
    std::vector<QRect> PartBounds() const;
    const std::vector<std::wstring>& PartTexts() const { return texts_; }

private:
    std::vector<int> parts_;
    std::vector<std::wstring> texts_;
    bool systemPalette_ = false;
};

class QtDialogListView final : public QtDialogControl
{
public:
    using QtDialogControl::QtDialogControl;
    void InsertColumn(const std::wstring& text, bool right);
    int ColumnCount() const { return static_cast<int>(columns_.size()); }
    void SetColumnWidth(size_t column, int cx);
    int ColumnWidth(size_t column) const { return column < columns_.size() ? columns_[column].width : 0; }
    int ClientWidth() const { return rect_.width() - 2 * Edge; }
    int RowsWidth() const { return RowsRect().width(); }
    int StringWidth(const std::wstring& text) const;

    void SetItemCount(int count);
    int ItemCount() const { return itemCount_; }
    void SetDisplayInfo(std::function<std::wstring(int item, int column)> text, std::function<int(int item)> image);
    void SetSmallImages(std::vector<SalIconPixels> images);
    void SetColors(SalRgb background, SalRgb textBackground, SalRgb text);
    using CustomCell = std::function<bool(QImage& cell, const QRect& box, int item, int column, bool selected, bool listFocused)>;
    void SetCustomCell(CustomCell custom) { customCell_ = std::move(custom); }
    void SetItemState(int item, bool focused, bool selected);
    void InsertItem(int item);
    void ShowItem(int item);
    int FocusedItem() const { return focused_; }
    QRect LabelRect(int item) const;
    bool Selected(int item) const { return item >= 0 && static_cast<size_t>(item) < selected_.size() && selected_[item]; }
    int SelectedCount() const;
    void SetOnChanged(std::function<void()> changed) { changed_ = std::move(changed); }
    void SetOnKeyDown(std::function<bool(int key, Qt::KeyboardModifiers modifiers)> keyDown) { keyDown_ = std::move(keyDown); }
    void SetEnterToOwner(bool owner) { enterToOwner_ = owner; }
    void SetOnDoubleClick(std::function<void(int item)> doubleClick) { doubleClick_ = std::move(doubleClick); }
    void SetOnContextMenu(std::function<void(const QPoint&)> open) { contextMenu_ = std::move(open); }
    using ItemColors = std::function<bool(int item, SalRgb& background, SalRgb& text)>;
    void SetItemColors(ItemColors colors) { itemColors_ = std::move(colors); }
    void SetOnColumnClick(std::function<void(int column)> columnClick) { columnClick_ = std::move(columnClick); }
    void SetItemStates(const std::vector<bool>& selected, int focused);

    void SetCheckBoxes(bool on);
    void SetNoColumnHeader(bool on) { noColumnHeader_ = on; }
    void SetShowSelectionAlways(bool on) { showSelectionAlways_ = on; }
    bool ItemChecked(int item) const { return item >= 0 && static_cast<size_t>(item) < checked_.size() && checked_[item]; }
    void SetItemChecked(int item, bool checked);
    void SetOnChecked(std::function<void(int item, bool checked)> toggled) { checkedChanged_ = std::move(toggled); }
    void SetOnChecking(std::function<bool(int item)> checking) { checking_ = std::move(checking); }
    void SetCheckVisible(std::function<bool(int)> visible) { checkVisible_ = std::move(visible); }
    void SetFullRowSelect(bool on) { fullRowSelect_ = on; host_.Repaint(); }
    void EditLabel(int item);
    bool Editing() const { return editItem_ >= 0; }
    void SetOnBeginLabelEdit(std::function<void(int item)> begin) { beginEdit_ = std::move(begin); }
    void SetCanEditLabel(std::function<bool(int item)> can) { canEdit_ = std::move(can); }
    void SetOnEndLabelEdit(std::function<void(int item, const std::wstring* text)> end) { endEdit_ = std::move(end); }
    void EndLabelEdit(bool keep);
    std::wstring EditText() const { return editLine_.Text(); }
    void SetOnChar(std::function<bool(const std::wstring& text)> typed) { typed_ = std::move(typed); }
    void TypeIntoEdit(const std::wstring& text);
    void SetItemText();
    void SetItemIndent(std::function<int(int item)> indent) { indent_ = std::move(indent); }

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
    int AccessibleItemCount() const override { return itemCount_; }
    SalAccessibleNode AccessibleItem(int index) const override;

private:
    static constexpr int Edge = 2;
    static constexpr int TrailingPadding = 12;
    struct Column
    {
        std::wstring text;
        int width = 0;
        bool right = false;
    };
    int HeaderHeight() const;
    bool noColumnHeader_ = false;
    bool showSelectionAlways_ = true;
    int TotalWidth() const;
    int HeaderColumnAt(const QPoint& p) const;
    bool HorizontalBar() const;
    int ItemHeight() const;
    QRect RowsRect() const;
    int CountPerPage() const;
    void FocusItem(int item, Qt::KeyboardModifiers modifiers);
    void EnsureVisible(int item);
    void PaintRow(QImage& cell, const QPoint& origin, int item, bool listFocused, QRect& focusRect) const;
    void BarRects(QRect& vertical, QRect& horizontal) const;
    ScrollBarInfo VerticalInfo() const;
    ScrollBarInfo HorizontalInfo(const QRect& horizontal) const;
    void ScrollToRow(int top);
    void ScrollToX(int x);
    std::vector<Column> columns_;
    int scrollX_ = 0;
    int thumbDrag_ = 0;
    int thumbOffset_ = 0;
    int wheelY_ = 0, wheelX_ = 0;
    int pressedColumn_ = -1;
    ItemColors itemColors_;
    std::function<void(int)> columnClick_;
    int scrollY_ = 0;
    int itemCount_ = 0;
    int focused_ = -1;
    int anchor_ = -1;
    std::vector<bool> selected_;
    std::function<std::wstring(int, int)> text_;
    std::function<int(int)> image_;
    std::vector<SalIconPixels> images_;
    SalRgb background_{255, 255, 255}, textBackground_{255, 255, 255}, textColor_{0, 0, 0};
    bool colorsSet_ = false;
    CustomCell customCell_;
    std::function<void()> changed_;
    std::function<bool(int, Qt::KeyboardModifiers)> keyDown_;
    std::function<void(int)> doubleClick_;
    std::function<void(const QPoint&)> contextMenu_;
    int HitItem(const QPoint& p) const;
    bool HitStateIcon(const QPoint& p, int item) const;
    QSize StateSize() const;
    void PaintEdit(QImage& client) const;
    bool checkBoxes_ = false;
    bool enterToOwner_ = true;
    bool fullRowSelect_ = false;
    std::function<int(int)> indent_;
    int IndentWidth(int item) const { return indent_ ? indent_(item) * 16 : 0; }
    std::vector<bool> checked_;
    std::function<void(int, bool)> checkedChanged_;
    int editItem_ = -1;
    int editCandidate_ = -1;
    mutable QtEditLine editLine_;
    std::function<void(int)> beginEdit_;
    std::function<bool(int)> canEdit_;
    std::function<bool(int)> checking_;
    std::function<bool(int)> checkVisible_;
    std::function<void(int, const std::wstring*)> endEdit_;
    std::function<bool(const std::wstring&)> typed_;
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

class QtDialogToolbarHeader final : public QtDialogControl
{
public:
    using QtDialogControl::QtDialogControl;
    void Align(const QRect& align, unsigned mask, std::vector<std::wstring> names);
    void EnableButtons(unsigned mask);
    void CheckButtons(unsigned mask)
    {
        checkedMask_ = mask;
        host_.Repaint();
    }
    unsigned Enabled() const { return enabled_; }
    void InvokeButton(int button);
    bool InvokeAccessibleItem(int index);
    void SetOnButton(std::function<void(int button)> clicked) { clicked_ = std::move(clicked); }

    void Paint(QImage& client, bool focused) const override;
    void MousePress(const QPoint& p, Qt::MouseButton button) override;
    void MouseMove(const QPoint& p, Qt::MouseButtons buttons) override;
    void MouseRelease(const QPoint& p, Qt::MouseButton button) override;
    void MouseLeave() override;
    SalAccessibleNode Accessible(bool focused) const override;
    int AccessibleItemCount() const override { return static_cast<int>(buttons_.size()); }
    SalAccessibleNode AccessibleItem(int index) const override;

private:
    static constexpr int ItemSize = 22;
    QRect BarRect() const;
    QRect ButtonRect(size_t index) const;
    int ButtonAt(const QPoint& p) const;
    std::vector<int> buttons_;
    std::vector<std::wstring> names_;
    unsigned enabled_ = 0;
    unsigned checkedMask_ = 0;
    int hot_ = -1, pressed_ = -1;
    std::function<void(int)> clicked_;
};

class QtDialogTrackBar final : public QtDialogControl
{
public:
    QtDialogTrackBar(QtDialogHost& host, const DialogControlLayout& item) : QtDialogControl(host, item) {}
    void SetRange(int minimum, int maximum);
    int Position() const { return position_; }
    void SetPosition(int position);
    void SetMoved(std::function<void(int)> moved) { moved_ = std::move(moved); }
    void Paint(QImage& client, bool focused) const override;
    void KeyWishes(DialogKeyControl& key) const override { key.wantsArrows = true; }
    bool KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& text) override;
    void MousePress(const QPoint& p, Qt::MouseButton button) override;
    void MouseMove(const QPoint& p, Qt::MouseButtons buttons) override;
    void MouseRelease(const QPoint& p, Qt::MouseButton button) override;
    void MouseLeave() override;
    SalAccessibleNode Accessible(bool focused) const override;

private:
    QRect ThumbRect() const;
    void Move(int position);
    int minimum_ = 0, maximum_ = 100, position_ = 0;
    int grabbed_ = -1;
    bool hot_ = false;
    std::function<void(int)> moved_;
};

class QtDialogHotKey final : public QtDialogControl
{
public:
    QtDialogHotKey(QtDialogHost& host, const DialogControlLayout& item) : QtDialogControl(host, item) {}
    std::uint16_t HotKey() const { return hotKey_; }
    void SetHotKey(std::uint16_t hotKey);
    void SetEmptyText(const std::wstring& text) { empty_ = text; }
    std::wstring Text() const override;
    void Paint(QImage& client, bool focused) const override;
    bool FirstKey(const QKeyEvent& event) override;
    void KeyUp(const QKeyEvent& event) override;
    void FocusChanged(bool focused) override;
    void MousePress(const QPoint& p, Qt::MouseButton button) override;
    SalAccessibleNode Accessible(bool focused) const override;

private:
    void Take(std::uint16_t hotKey);
    std::uint16_t hotKey_ = 0;
    std::uint16_t held_ = 0;
    std::wstring empty_ = L"None";
};

class QtDialogUpDown final : public QtDialogControl
{
public:
    QtDialogUpDown(QtDialogHost& host, const DialogControlLayout& item, std::uint32_t buddyId, int minimum, int maximum);
    ~QtDialogUpDown() override;
    void Paint(QImage& client, bool focused) const override;
    void MousePress(const QPoint& p, Qt::MouseButton button) override;
    void MouseMove(const QPoint& p, Qt::MouseButtons buttons) override;
    void MouseRelease(const QPoint& p, Qt::MouseButton button) override;
    void MouseLeave() override;
    SalAccessibleNode Accessible(bool focused) const override;
    void Step(int delta);
    QRect ArrowRect(bool up) const;

private:
    std::uint32_t buddyId_;
    int minimum_, maximum_;
    int pressed_ = 0, hot_ = 0;
    std::unique_ptr<QTimer> repeat_;
};

class QtDialogDateTime final : public QtDialogControl
{
public:
    QtDialogDateTime(QtDialogHost& host, const DialogControlLayout& item);
    void SetFormat(std::function<std::wstring(const SYSTEMTIME&)> format) { format_ = std::move(format); }
    void SetValue(const SYSTEMTIME& value, bool valid);
    bool Value(SYSTEMTIME& value) const;
    bool TimeFormat() const { return (style_ & 0x1) != 0; }
    bool ShowNone() const { return (style_ & 0x2) != 0; }
    int SelectedField() const { return select_; }
    void Paint(QImage& client, bool focused) const override;
    void KeyWishes(DialogKeyControl& key) const override;
    bool KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& text) override;
    void MousePress(const QPoint& p, Qt::MouseButton button) override;
    void FocusChanged(bool focused) override;
    SalAccessibleNode Accessible(bool focused) const override;
    std::wstring Text() const override;

private:
    QRect ClientRect() const;
    QRect CheckRect() const;
    QRect ButtonRect() const;
    std::vector<DateTimeField> Fields() const;
    std::vector<QRect> FieldRects(const std::vector<DateTimeField>& fields) const;
    void Changed();
    void Step(int delta);
    void Select(int field);
    void ApplyEntered();
    void OpenCalendar();
    SYSTEMTIME value_{};
    bool valid_ = true;
    int select_ = -1;
    std::wstring entered_;
    std::function<std::wstring(const SYSTEMTIME&)> format_;
};

class QtDialogGroupBox final : public QtDialogControl
{
public:
    using QtDialogControl::QtDialogControl;
    void Paint(QImage& client, bool focused) const override;
    bool HitTest(const QPoint&) const override { return false; }
    SalAccessibleNode Accessible(bool focused) const override;
};

class QtDialogLink final : public QtDialogControl
{
public:
    using QtDialogControl::QtDialogControl;
    void SetHint(std::function<void(const QPoint& screenAt)> show, std::wstring text)
    {
        showHint_ = std::move(show);
        hint_ = std::move(text);
    }
    static std::function<void(const QPoint& at, std::function<void()> copy)> copyMenu;
    void Click() override { ShowHint(); }
    void SetAction(std::function<void()> action, bool underline = true)
    {
        action_ = std::move(action);
        underline_ = underline;
    }
    void Paint(QImage& client, bool focused) const override;
    void KeyWishes(DialogKeyControl& key) const override;
    bool KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& text) override;
    void MousePress(const QPoint& p, Qt::MouseButton button) override;
    void MouseRelease(const QPoint& p, Qt::MouseButton button) override;
    bool HitTest(const QPoint& p) const override;
    SalAccessibleNode Accessible(bool focused) const override;

private:
    int TextWidth() const;
    int XOffset() const;
    void ShowHint();
    void OpenCopyMenu(const QPoint& at);
    std::function<void(const QPoint&)> showHint_;
    std::wstring hint_;
    std::function<void()> action_;
    bool underline_ = true;
};

class QtDialogEdit final : public QtDialogControl
{
public:
    QtDialogEdit(QtDialogHost& host, const DialogControlLayout& item);
    void SetLimit(size_t limit) { line_.SetLimit(limit); }
    void ReserveTrailingSpace(int width) { trailingSpace_=width; }
    void CreatedBeforeLayout() { beforeLayout_ = true; }

    std::wstring Text() const override { return line_.Text(); }
    void SetText(const std::wstring& text) override;
    void SetEditSelection(int start, int end);
    void SetCue(const std::wstring& cue) { cue_ = cue; }
    void SetPasswordMask(wchar_t mask) { line_.SetPasswordMask(mask); }
    void ReplaceSelection(const std::wstring& text, int back = 0);
    int SelectionStart() const { return line_.SelectionStart(); }
    int SelectionEnd() const { return line_.SelectionEnd(); }
    void SetKeyHook(std::function<bool(int key)> hook) { keyHook_ = std::move(hook); }
    void SetFont(const QtMenuFontSpec& font);

    void Paint(QImage& client, bool focused) const override;
    void KeyWishes(DialogKeyControl& key) const override;
    bool KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& text) override;
    void MousePress(const QPoint& p, Qt::MouseButton button) override;
    void MouseMove(const QPoint& p, Qt::MouseButtons buttons) override;
    void MouseRelease(const QPoint& p, Qt::MouseButton button) override;
    bool Wheel(const QPoint& p, const QPoint& angleDelta) override;
    SalAccessibleNode Accessible(bool focused) const override;

    void FocusChanged(bool focused) override;

private:
    void Layout() const;
    void LayoutLine(QtEditLine& line) const;
    QRect ClientRect() const;
    QRect FormatRect() const;

    std::wstring cue_;
    const QtGdiText& Font() const { return font_ != nullptr ? *font_ : TextFont(); }
    void PaintLines(QImage& client, const QRect& format) const;
    struct WrappedView
    {
        std::vector<EditWrappedLine> lines;
        int left = 0, right = 0, width = 0, visible = 1;
        QRect bar;
    };
    WrappedView Wrapped(const QRect& format) const;
    ScrollBarInfo WrappedInfo(const WrappedView& view) const;
    void ScrollToLine(int first);
    mutable QtEditLine line_;
    int firstLine_ = 0;
    bool thumbDrag_ = false;
    int thumbOffset_ = 0, wheelY_ = 0;
    bool readOnly_ = false;
    bool multiline_ = false;
    bool beforeLayout_ = false;
    int trailingSpace_ = 0;
    std::function<bool(int)> keyHook_;
    std::unique_ptr<QtGdiText> font_;
};

class QtDialogMultiEdit final : public QtDialogControl
{
public:
    QtDialogMultiEdit(QtDialogHost& host, const DialogControlLayout& item);

    std::wstring Text() const override { return model_.Text(); }
    void SetText(const std::wstring& text) override;
    void SetEditSelection(int start, int end);
    void ReplaceSelection(const std::wstring& text);
    void SetLimit(size_t limit) { model_.SetLimit(limit); }
    int LineCount() const
    {
        Rewrap();
        return model_.LineCount();
    }
    int FirstVisible() const { return model_.FirstVisible(); }
    int SelectionStart() const { return model_.SelectionStart(); }
    int SelectionEnd() const { return model_.SelectionEnd(); }

    void Paint(QImage& client, bool focused) const override;
    void KeyWishes(DialogKeyControl& key) const override;
    bool KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& text) override;
    void MousePress(const QPoint& p, Qt::MouseButton button) override;
    void MouseMove(const QPoint& p, Qt::MouseButtons buttons) override;
    void MouseRelease(const QPoint& p, Qt::MouseButton button) override;
    bool Wheel(const QPoint& p, const QPoint& angleDelta) override;
    void FocusChanged(bool focused) override;
    SalAccessibleNode Accessible(bool focused) const override;

private:
    QRect ClientRect() const;
    QRect FormatRect() const;
    int VisibleLines() const;
    int Margin() const;
    void Changed();
    void ShowCaret();
    QRect VerticalBar() const;
    QRect HorizontalBar() const;
    ScrollBarInfo VerticalInfo() const;
    ScrollBarInfo HorizontalInfo() const;
    void ScrollToLine(int first);
    void ScrollToX(int x);

    void Rewrap() const;

    mutable sally::ui::EditMultiLine model_;
    int thumbDrag_ = 0;
    int thumbOffset_ = 0;
    int wheelY_ = 0, wheelX_ = 0;
    bool readOnly_ = false;
    bool wantReturn_ = false;
};

class QtDialogCombo final : public QtDialogControl
{
public:
    void SetOwnFont(const QtGdiText* text) override
    {
        QtDialogControl::SetOwnFont(text);
        rect_.setHeight(TextFont().Metrics().height + 8);
    }
    QtDialogCombo(QtDialogHost& host, const DialogControlLayout& item);

    std::wstring Text() const override { return line_.Text(); }
    void SetText(const std::wstring& text) override;
    void SetItems(std::vector<std::wstring> items) { items_ = std::move(items); }
    const std::vector<std::wstring>& Items() const { return items_; }
    void SetCurrent(int index)
    {
        if (index < 0 || index >= static_cast<int>(items_.size()))
            return;
        itemIndex_ = index;
        SetText(items_[index]);
    }
    void SetEditSelection(int start, int end);
    void ReplaceSelection(const std::wstring& text, int back = 0);
    int SelectionStart() const { return line_.SelectionStart(); }
    int SelectionEnd() const { return line_.SelectionEnd(); }
    bool Dropped() const { return dropped_; }
    void SetChanged(std::function<void()> changed) { changed_ = std::move(changed); }
    void SetPathOrder(bool path) { line_.SetPathOrder(path); }
    class Suggester
    {
    public:
        virtual ~Suggester() = default;
        virtual bool Shown() const = 0;
        virtual bool WantsAllKeys() const = 0;
        virtual bool KeyPress(int key) = 0;
        virtual void Typed() = 0;
        virtual void Close() = 0;
    };
    void SetSuggester(std::unique_ptr<Suggester> suggester) { suggester_ = std::move(suggester); }
    void SetSuggested(const std::wstring& text);

    void Paint(QImage& client, bool focused) const override;
    void KeyWishes(DialogKeyControl& key) const override;
    bool KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& text) override;
    void MousePress(const QPoint& p, Qt::MouseButton button) override;
    void MouseMove(const QPoint& p, Qt::MouseButtons buttons) override;
    void MouseRelease(const QPoint& p, Qt::MouseButton button) override;
    void FocusChanged(bool focused) override;
    SalAccessibleNode Accessible(bool focused) const override;

private:
    std::unique_ptr<Suggester> suggester_;
    QRect EditRect() const;
    void Layout() const;
    void SelectItem(int index);
    void Drop();
    void MouseLeave() override;

    mutable QtEditLine line_;
    std::function<void()> changed_;
    std::vector<std::wstring> items_;
    int itemIndex_ = -1;
    int droppedHeight_ = 0;
    bool dropped_ = false;
    bool hot_ = false;
};

class QtDialogListCombo final : public QtDialogControl
{
public:
    void SetOwnFont(const QtGdiText* text) override
    {
        QtDialogControl::SetOwnFont(text);
        rect_.setHeight(TextFont().Metrics().height + 8);
    }
    QtDialogListCombo(QtDialogHost& host, const DialogControlLayout& item);

    std::wstring Text() const override;
    void SetItems(std::vector<std::wstring> items);
    void SetSelected(int index);
    int Selected() const { return selected_; }
    bool Dropped() const { return dropped_; }
    void SetSelChange(std::function<void(int)> changed) { selChange_ = std::move(changed); }
    void SetDroppedWidth(int width) { droppedWidth_ = width; }

    void Paint(QImage& client, bool focused) const override;
    void KeyWishes(DialogKeyControl& key) const override;
    bool KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& text) override;
    void MousePress(const QPoint& p, Qt::MouseButton button) override;
    SalAccessibleNode Accessible(bool focused) const override;

private:
    void Drop();
    void Select(int index);

    std::vector<std::wstring> items_;
    std::function<void(int)> selChange_;
    int selected_ = -1;
    int droppedHeight_ = 0;
    int droppedWidth_ = 0;
    bool dropped_ = false;
};
}
