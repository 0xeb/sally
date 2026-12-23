// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtDialogListBox.h"

#include "../platform/QtDpiImage.h"
#include "common/ui/DialogPalette.h"
#include "common/PaneViewport.h"

#include <QGuiApplication>
#include <QPainter>

#include <algorithm>

namespace sally::qt
{
namespace
{
void FillRect(QImage& image, const QRect& r, SalRgb c)
{
    QPainter(&image).fillRect(r, QColor(c.R, c.G, c.B));
}
}

void QtDialogListBox::SetTextRows(std::function<std::wstring(int)> text)
{
    stringRows_ = true;
    SetBackground(host_.Painter().Colors().window);
    SetRowName(text);
    SetItemHeight(TextFont().Metrics().height);
    if (!(Style() & 0x0100  ))
    {
        FitWholeRows(16);
        FitWholeRows(itemHeight_);
    }
    SetDrawRow([this, text = std::move(text)](QImage& image, const QRect& r, int row, bool selected, bool)
               {
        const auto& c=host_.Painter().Colors();
        const auto bg=selected?c.highlight:c.window, fg=selected?c.highlightText:c.windowText;
        auto cell=MakePaintImage(r.size(),image.devicePixelRatio());
        cell.fill(QColor(bg.R,bg.G,bg.B));
        TextFont().DrawPlain(cell,1-left_,0,text(row),QColor(fg.R,fg.G,fg.B));
        QPainter(&image).drawImage(r.topLeft(),cell); });
}

void QtDialogListBox::SetEditableRows(std::function<std::wstring(int)> text, std::function<const QtGdiText&(int)> font)
{
    FitWholeRows(16);
    SetItemHeight(std::max(16, TextFont().Metrics().height + 4));
    SetBackground(host_.Painter().Colors().window);
    SetRowName(text);
    SetDrawRow([this, text = std::move(text), font = std::move(font)](QImage& image, const QRect& rect, int i, bool selected, bool focused)
               {
        const auto& c = host_.Painter().Colors();
        const auto bg = !selected ? c.window : focused ? (c.dark ? DialogDarkHighlight : c.highlight)
                                                       : (c.dark ? DialogDarkInactiveSelection : c.systemFace);
        const auto fg = selected && focused ? c.highlightText : c.windowText;
        auto cell = MakePaintImage(rect.size(), image.devicePixelRatio());
        cell.fill(QColor(bg.R, bg.G, bg.B));
        if (i + 1 < Count())
        {
            const auto& face = font ? font(i) : TextFont();
            face.DrawPlain(cell, 4, (rect.height() - face.Metrics().height) / 2, text(i), QColor(fg.R, fg.G, fg.B));
        }
        else
            host_.Painter().FocusRect(cell, QRect(4, 2, std::max(1, rect.width() / 3 - 4), rect.height() - 4));
        QPainter(&image).drawImage(rect.topLeft(), cell);
        if (focused && selected)
            host_.Painter().FocusRect(image, rect); });
}

void QtDialogListBox::FitWholeRows(int itemHeight)
{
    const int client = rect_.height() - 2 * Edge;
    const int remaining = itemHeight > 0 ? client % itemHeight : 0;
    if (client > itemHeight && remaining != 0)
        rect_.setHeight(rect_.height() - remaining);
}

void QtDialogListBox::SetItemHeight(int height)
{
    if (height > 0)
        itemHeight_ = height;
    top_ = std::min(top_, MaxTop());
    host_.Repaint();
}

QRect QtDialogListBox::ClientRect() const
{
    if(stringRows_)
    {
        const auto inner=rect_.adjusted(Edge,Edge,-Edge,-Edge);
        const bool horizontal=horizontalExtent_>inner.width();
        const bool vertical = (Style() & 0x1000  ) ||
                              count_ * static_cast<int64_t>(itemHeight_) > inner.height() - (horizontal ? host_.ScrollWidth() : 0);
        const int width=std::max(0,inner.width()-(vertical?host_.ScrollWidth():0));
        return {inner.x(),inner.y(),width,std::max(0,inner.height()-(horizontalExtent_>width?host_.ScrollWidth():0))};
    }
    return QRect(rect_.left() + Edge, rect_.top() + Edge, std::max(0, rect_.width() - 2 * Edge - host_.ScrollWidth()),
                 std::max(0, rect_.height() - 2 * Edge));
}

QRect QtDialogListBox::BarRect() const
{
    const QRect client = ClientRect();
    if(stringRows_ && client.width()>=rect_.width()-2*Edge) return {};
    return QRect(client.right() + 1, client.top(), host_.ScrollWidth(), client.height());
}

QRect QtDialogListBox::HorizontalBarRect() const
{
    const auto client=ClientRect();
    if(!stringRows_ || horizontalExtent_<=client.width()) return {};
    return {client.x(),client.bottom()+1,client.width(),host_.ScrollWidth()};
}

int QtDialogListBox::PageSize() const
{
    return std::max(1, ClientRect().height() / std::max(1, itemHeight_));
}

int QtDialogListBox::MaxTop() const
{
    return std::max(0, count_ - PageSize());
}

ScrollBarInfo QtDialogListBox::BarInfo() const
{
    return ScrollBarNormalized(0, count_ - 1, PageSize(), top_, true);
}

void QtDialogListBox::SetTopIndex(int top)
{
    top_ = std::clamp(top, 0, MaxTop());
    host_.Repaint();
}

void QtDialogListBox::MakeVisible(int row, bool fully)
{
    if (row < 0 || row >= count_)
        return;
    int top;
    if (row <= top_)
        top = row;
    else
    {
        const int page = PageSize();
        if (row < top_ + page)
            return;
        if (!fully && row == top_ + page && ClientRect().height() > page * itemHeight_)
            return;
        top = row - page + 1;
    }
    SetTopIndex(top);
}

void QtDialogListBox::ResetContent()
{
    count_ = 0;
    selected_ = -1;
    sel_.clear();
    anchor_ = 0;
    caret_ = 0;
    top_ = 0;
    host_.Repaint();
}

void QtDialogListBox::InsertRow(int index)
{
    if (index < 0 || index > count_)
        index = count_;
    count_++;
    sel_.insert(sel_.begin() + std::min<size_t>(static_cast<size_t>(index), sel_.size()), false);
    if (count_ == 1)
    {
        caret_ = 0;
        MakeVisible(0, false);
    }
    else if (index <= selected_)
        selected_++;
    host_.Repaint();
}

void QtDialogListBox::DeleteRow(int index)
{
    if (index < 0 || index >= count_)
        return;
    if (count_ == 1)
    {
        ResetContent();
        return;
    }
    count_--;
    if (static_cast<size_t>(index) < sel_.size())
        sel_.erase(sel_.begin() + index);
    if (count_ == PageSize())
        SetTopIndex(0);
    if (index == selected_)
        selected_ = -1;
    else if (index < selected_)
        selected_--;
    if (caret_ >= count_)
        caret_ = std::max(0, count_ - 1);
    host_.Repaint();
}

void QtDialogListBox::SetCurSel(int index)
{
    if (index >= 0 && index < count_)
    {
        caret_ = index;
        MakeVisible(index, true);
        selected_ = index;
    }
    else if (index == -1)
        selected_ = -1;
    host_.Repaint();
}

int QtDialogListBox::RowAt(const QPoint& p) const
{
    const QRect client = ClientRect();
    if (!client.contains(p))
        return -1;
    const int row = top_ + (p.y() - client.top()) / std::max(1, itemHeight_);
    return row < count_ ? row : -1;
}

QRect QtDialogListBox::RowRect(int row) const
{
    const QRect client = ClientRect();
    return QRect(client.left(), client.top() + (row - top_) * itemHeight_, client.width(), itemHeight_);
}

void QtDialogListBox::Paint(QImage& client, bool focused) const
{
    const QtControlPainter& painter = host_.Painter();
    painter.ListViewFrame(client, rect_);
    const QRect inner = ClientRect();
    QImage rows = MakePaintImage(inner.size(), client.devicePixelRatio());
    rows.fill(QColor(background_.R, background_.G, background_.B));
    int y = 0;
    for (int row = top_; row < count_ && y < inner.height(); row++, y += itemHeight_)
        if (drawRow_)
            drawRow_(rows, QRect(0, y, inner.width(), itemHeight_), row, IsSelected(row), focused);
    if (y < inner.height())
        FillRect(rows, QRect(0, y, inner.width(), inner.height() - y), background_);
    if (stringRows_ && focused && caret_ >= top_ && caret_ < count_)
        painter.FocusRect(rows, QRect(0, (caret_ - top_) * itemHeight_, inner.width(), itemHeight_));
    QPainter(&client).drawImage(inner.topLeft(), rows);
    QtScrollBarLook look;
    look.vertical = true;
    look.window = true;
    const ScrollBarInfo info = BarInfo();
    const QRect bar = BarRect();
    look.parts = ScrollBarLayoutFor(bar.height(), host_.ScrollWidth(), ScrollBarMinThumb96, info);
    look.pressed = thumbDrag_ ? ScrollBarHit::Thumb : ScrollBarHit::Nowhere;
    look.dragging = thumbDrag_;
    if(!bar.isEmpty()) painter.ScrollBar(client, bar, look);
    const QRect horizontal=HorizontalBarRect();
    if(!horizontal.isEmpty())
    {
        look.vertical=false;look.dragging=horizontalDrag_;
        look.pressed=horizontalDrag_?ScrollBarHit::Thumb:ScrollBarHit::Nowhere;
        const auto hor=ScrollBarNormalized(0,horizontalExtent_-1,inner.width(),left_,false);
        look.parts=ScrollBarLayoutFor(horizontal.width(),host_.ScrollWidth(),ScrollBarMinThumb96,hor);
        painter.ScrollBar(client,horizontal,look);
        if(!bar.isEmpty()) painter.ScrollBarCorner(client,{bar.x(),horizontal.y(),bar.width(),horizontal.height()});
    }
    PaintEdit(client);
}

void QtDialogListBox::EditRow(const std::wstring& text, int start, int end)
{
    if (editing_ || selected_ < 0)
        return;
    editing_ = true;
    editLine_.SetText(text);
    editLine_.SetSelection(start, end);
    MakeVisible(selected_, true);
    host_.SetFocusToId(id_);
    host_.Repaint();
}

void QtDialogListBox::EndEdit(bool keep)
{
    if (!editing_)
        return;
    editing_ = false;
    const std::wstring text = editLine_.Text();
    if (endEdit_)
        endEdit_(selected_, keep && !text.empty() ? &text : nullptr);
    host_.Repaint();
}

void QtDialogListBox::TypeIntoEdit(const std::wstring& text)
{
    if (!editing_)
        return;
    editLine_.Replace(text);
    host_.Repaint();
}

void QtDialogListBox::PaintEdit(QImage& client) const
{
    if (!editing_ || selected_ < 0)
        return;
    const QtControlColors& c = host_.Painter().Colors();
    const QtGdiText& text = TextFont();
    const QRect box = RowRect(selected_).adjusted(editInset_, 0, 0, 0).intersected(ClientRect());
    if (box.isEmpty())
        return;
    QImage cell = MakePaintImage(box.size(), client.devicePixelRatio());
    cell.fill(QColor(c.windowFrame.R, c.windowFrame.G, c.windowFrame.B));
    const QRect inner = QRect(QPoint(0, 0), box.size()).adjusted(1, 1, -1, -1);
    FillRect(cell, inner, c.systemWindow);
    editLine_.SetLayout(&text, 1, 1, inner.width());
    editLine_.Paint(cell, inner, inner.top() + (inner.height() - text.Metrics().height) / 2,
                    {QColor(c.systemWindowText.R, c.systemWindowText.G, c.systemWindowText.B),
                     QColor(c.systemGrayText.R, c.systemGrayText.G, c.systemGrayText.B),
                     QColor(c.highlight.R, c.highlight.G, c.highlight.B),
                     QColor(c.highlightText.R, c.highlightText.G, c.highlightText.B)},
                    true, true);
    QPainter(&client).drawImage(box.topLeft(), cell);
}

void QtDialogListBox::KeyWishes(DialogKeyControl& key) const
{
    key.wantsArrows = true;
    key.wantsChars = true;
    if (editing_)
        key.wantsAllKeys = true;
}

void QtDialogListBox::MoveCaret(int row)
{
    if (row < 0 || row >= count_)
        return;
    selected_ = row;
    caret_ = row;
    MakeVisible(row, true);
    host_.Repaint();
}

void QtDialogListBox::Notify()
{
    if (selChange_)
        selChange_(selected_);
}

bool QtDialogListBox::KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& typed)
{
    if(!HorizontalBarRect().isEmpty() && (key==Qt::Key_Left || key==Qt::Key_Right))
    {
        left_=std::clamp(left_+(key==Qt::Key_Left?-1:1)*TextFont().Metrics().aveCharWidth,0,horizontalExtent_-ClientRect().width());
        host_.Repaint();return true;
    }
    if (editing_)
    {
        if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Escape || key == Qt::Key_F2)
        {
            EndEdit(key == Qt::Key_Return || key == Qt::Key_Enter);
            return true;
        }
        if (key == Qt::Key_Tab || key == Qt::Key_Backtab)
        {
            EndEdit(true);
            return false;
        }
        editLine_.SetLayout(&TextFont(), 1, 1, 1 << 20);
        bool changed = false;
        editLine_.KeyPress(key, modifiers, typed, changed);
        host_.Repaint();
        return true;
    }
    if (onKey_ && onKey_(key, modifiers, typed))
        return true;
    if (count_ == 0)
        return false;
    int caret = -1;
    switch (key)
    {
    case Qt::Key_Left:
    case Qt::Key_Up:
        caret = std::max(0, caret_ - 1);
        break;
    case Qt::Key_Right:
    case Qt::Key_Down:
        caret = std::min(count_ - 1, caret_ + 1);
        break;
    case Qt::Key_PageUp:
        caret = std::max(0, caret_ - PageSize() + 1);
        break;
    case Qt::Key_PageDown:
        caret = std::min(count_ - 1, caret_ + PageSize() - 1);
        break;
    case Qt::Key_Home:
        caret = 0;
        break;
    case Qt::Key_End:
        caret = count_ - 1;
        break;
    case Qt::Key_Space:
        if (!extended_)
            return false;
        SetSel(caret_, !IsSelected(caret_));
        anchor_ = caret_;
        Notify();
        return true;
    default:
        return false;
    }
    if (extended_)
    {
        caret_ = caret;
        MakeVisible(caret, true);
        if (modifiers & Qt::ShiftModifier)
            SelectRange(anchor_, caret, false);
        else if (!(modifiers & Qt::ControlModifier))
            SelectOnly(caret);
        host_.Repaint();
        Notify();
        return true;
    }
    if (selected_ != caret_)
        caret = caret_;
    MoveCaret(caret);
    Notify();
    return true;
}

void QtDialogListBox::MousePress(const QPoint& p, Qt::MouseButton button)
{
    if (!Enabled() || button != Qt::LeftButton)
        return;
    if (editing_)
        EndEdit(true);
    host_.SetFocusToId(id_);
    const auto horizontal=HorizontalBarRect();
    if(horizontal.contains(p))
    {
        const int page=horizontal.width(),line=TextFont().Metrics().aveCharWidth;
        const auto info=ScrollBarNormalized(0,horizontalExtent_-1,page,left_,false);
        const auto parts=ScrollBarLayoutFor(page,host_.ScrollWidth(),ScrollBarMinThumb96,info);
        switch(ScrollBarHitTest(page,parts,p.x()-horizontal.x()))
        {
        case ScrollBarHit::TopArrow:left_-=line;break;
        case ScrollBarHit::BottomArrow:left_+=line;break;
        case ScrollBarHit::TopTrack:left_-=page;break;
        case ScrollBarHit::BottomTrack:left_+=page;break;
        case ScrollBarHit::Thumb:horizontalDrag_=true;thumbOffset_=p.x()-horizontal.x()-parts.thumbPos;break;
        default:break;
        }
        left_=std::clamp(left_,0,horizontalExtent_-page);
        host_.Repaint();return;
    }
    const QRect bar = BarRect();
    if (bar.contains(p))
    {
        const ScrollBarInfo info = BarInfo();
        if (info.disabled)
            return;
        const ScrollBarParts parts = ScrollBarLayoutFor(bar.height(), host_.ScrollWidth(), ScrollBarMinThumb96, info);
        switch (ScrollBarHitTest(bar.height(), parts, p.y() - bar.top()))
        {
        case ScrollBarHit::TopArrow:
            SetTopIndex(top_ - 1);
            break;
        case ScrollBarHit::BottomArrow:
            SetTopIndex(top_ + 1);
            break;
        case ScrollBarHit::TopTrack:
            SetTopIndex(top_ - PageSize());
            break;
        case ScrollBarHit::BottomTrack:
            SetTopIndex(top_ + PageSize());
            break;
        case ScrollBarHit::Thumb:
            thumbDrag_ = true;
            thumbOffset_ = p.y() - bar.top() - parts.thumbPos;
            host_.Repaint();
            break;
        default:
            break;
        }
        return;
    }
    const int row = RowAt(p);
    if (press_ && row >= 0)
    {
        const QRect r = RowRect(row);
        if (press_(row, p - r.topLeft()))
            return;
    }
    drag_ = dragBegin_ && dragBegin_(row);
    captured_ = !drag_;
    if (row < 0)
        return;
    if (extended_)
    {
        const Qt::KeyboardModifiers held = QGuiApplication::keyboardModifiers();
        caret_ = row;
        MakeVisible(row, false);
        if (held & Qt::ShiftModifier)
            SelectRange(anchor_, row, (held & Qt::ControlModifier) != 0);
        else if (held & Qt::ControlModifier)
        {
            SetSel(row, !IsSelected(row));
            anchor_ = row;
        }
        else
            SelectOnly(row);
        host_.Repaint();
        Notify();
        return;
    }
    const bool changed = row != selected_;
    caret_ = row;
    MakeVisible(row, false);
    selected_ = row;
    host_.Repaint();
    if (changed)
        Notify();
}

void QtDialogListBox::SetSel(int row, bool on)
{
    if (!extended_)
    {
        SetCurSel(on ? row : -1);
        return;
    }
    sel_.resize(static_cast<size_t>(count_), false);
    if (row == -1)
        std::fill(sel_.begin(), sel_.end(), on);
    else if (row >= 0 && row < count_)
        sel_[static_cast<size_t>(row)] = on;
    host_.Repaint();
}

bool QtDialogListBox::IsSelected(int row) const
{
    if (!extended_)
        return row == selected_;
    return row >= 0 && static_cast<size_t>(row) < sel_.size() && sel_[static_cast<size_t>(row)];
}

int QtDialogListBox::SelCount() const
{
    if (!extended_)
        return selected_ >= 0 ? 1 : 0;
    return static_cast<int>(std::count(sel_.begin(), sel_.end(), true));
}

std::vector<int> QtDialogListBox::SelectedRows() const
{
    std::vector<int> rows;
    for (int row = 0; row < count_; row++)
        if (IsSelected(row))
            rows.push_back(row);
    return rows;
}

void QtDialogListBox::SelectOnly(int row)
{
    sel_.assign(static_cast<size_t>(count_), false);
    if (row >= 0 && row < count_)
        sel_[static_cast<size_t>(row)] = true;
    anchor_ = row;
}

void QtDialogListBox::SelectRange(int from, int to, bool keepOthers)
{
    if (!keepOthers)
        sel_.assign(static_cast<size_t>(count_), false);
    sel_.resize(static_cast<size_t>(count_), false);
    for (int row = std::min(from, to); row <= std::max(from, to); row++)
        if (row >= 0 && row < count_)
            sel_[static_cast<size_t>(row)] = true;
}

void QtDialogListBox::MouseDoubleClick(const QPoint& p, Qt::MouseButton button)
{
    if (!Enabled() || button != Qt::LeftButton || BarRect().contains(p))
        return;
    if (doubleClick_)
        doubleClick_();
}

bool QtDialogListBox::Wheel(const QPoint&, const QPoint& angleDelta)
{
    if (!Enabled() || angleDelta.y() == 0 || BarRect().isEmpty() || BarInfo().disabled)
        return false;
    const int rows = PaneWheelLines(wheelY_, angleDelta.y(), std::min(3, std::max(1, PageSize())));
    if (rows != 0)
        SetTopIndex(top_ - rows);
    return true;
}

void QtDialogListBox::MouseMove(const QPoint& p, Qt::MouseButtons buttons)
{
    if(horizontalDrag_ && (buttons&Qt::LeftButton))
    {
        const auto r=HorizontalBarRect();
        left_=ScrollBarThumbValue(r.width(),host_.ScrollWidth(),ScrollBarMinThumb96,
            ScrollBarNormalized(0,horizontalExtent_-1,r.width(),left_,false),p.x()-r.x()-thumbOffset_);
        host_.Repaint();return;
    }
    if (thumbDrag_ && (buttons & Qt::LeftButton))
    {
        const QRect bar = BarRect();
        const ScrollBarInfo info = BarInfo();
        SetTopIndex(ScrollBarThumbValue(bar.height(), host_.ScrollWidth(), ScrollBarMinThumb96, info,
                                        p.y() - bar.top() - thumbOffset_));
        return;
    }
    if (drag_ && (buttons & Qt::LeftButton))
    {
        if (dragging_)
            dragging_(p);
        return;
    }
    if (captured_ && (buttons & Qt::LeftButton))
    {
        const QRect client = ClientRect();
        int row = top_ + (std::clamp(p.y(), client.top(), client.bottom()) - client.top()) / std::max(1, itemHeight_);
        row = std::clamp(row, 0, count_ - 1);
        if (count_ > 0 && row != selected_)
        {
            caret_ = row;
            MakeVisible(row, false);
            selected_ = row;
            host_.Repaint();
            Notify();
        }
    }
}

void QtDialogListBox::MouseRelease(const QPoint& p, Qt::MouseButton button)
{
    if (button != Qt::LeftButton)
        return;
    if(horizontalDrag_){horizontalDrag_=false;host_.Repaint();return;}
    if (thumbDrag_)
    {
        thumbDrag_ = false;
        host_.Repaint();
        return;
    }
    captured_ = false;
    if (drag_)
    {
        drag_ = false;
        dropRow_ = RowAt(p);
        if (dropped_)
            dropped_(p);
    }
}

void QtDialogListBox::FocusChanged(bool focused)
{
    if (!focused && editing_)
        EndEdit(true);
    host_.Repaint();
}

SalAccessibleNode QtDialogListBox::Accessible(bool focused) const
{
    SalAccessibleNode node = QtDialogControl::Accessible(focused);
    node.role = SalAccessibleRole::List;
    node.state.focusable = true;
    return node;
}

SalAccessibleNode QtDialogListBox::AccessibleItem(int index) const
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::ListItem;
    if (index < 0 || index >= count_)
        return node;
    node.state.selected = IsSelected(index);
    node.state.focused = index == caret_;
    if (rowName_)
        node.name = rowName_(index);
    const QRect r = RowRect(index);
    node.rect = {r.left(), r.top(), r.left() + r.width(), r.top() + r.height()};
    return node;
}
}
