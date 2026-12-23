// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtEditLine.h"

#include "../platform/QtDpiImage.h"

#include "common/ui/EditScroll.h"
#include "common/ui/PathTextRuns.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QPainter>

#include <algorithm>
#include <cwctype>
#include <vector>

namespace sally::qt
{
void QtEditLine::SetText(const std::wstring& text)
{
    text_ = text;
    anchor_ = caret_ = 0;
    scroll_ = 0;
    firstChar_ = 0;
    undo_.Clear();
}

void QtEditLine::SetSelection(int start, int end)
{
    const int length = static_cast<int>(text_.size());
    if (start < 0)
    {
        anchor_ = caret_ = length;
    }
    else
    {
        anchor_ = std::clamp(start, 0, length);
        caret_ = end < 0 ? length : std::clamp(end, 0, length);
    }
    ScrollToCaret();
}

void QtEditLine::SelectAll()
{
    anchor_ = 0;
    caret_ = static_cast<int>(text_.size());
    ScrollToCaret();
}

int QtEditLine::SelectionStart() const
{
    return std::min(anchor_, caret_);
}

int QtEditLine::SelectionEnd() const
{
    return std::max(anchor_, caret_);
}

std::wstring QtEditLine::SelectedText() const
{
    return text_.substr(static_cast<size_t>(SelectionStart()), static_cast<size_t>(SelectionEnd() - SelectionStart()));
}

void QtEditLine::SetLayout(const QtGdiText* font, int leftMargin, int rightMargin, int width)
{
    font_ = font;
    leftMargin_ = leftMargin;
    rightMargin_ = rightMargin;
    width_ = width;
    ScrollToCaret();
}

int QtEditLine::WidthBefore(const std::vector<int>& widths, int index)
{
    if (index <= 0 || widths.empty())
        return 0;
    return widths[static_cast<size_t>(std::min<int>(index, static_cast<int>(widths.size())) - 1)];
}

std::vector<int> QtEditLine::Widths() const
{
    return font_ == nullptr ? std::vector<int>() : font_->CumulativeWidths(Shown(), mask_ == 0 && pathOrder_ && PathTextHasRightToLeft(text_));
}

int QtEditLine::CharAt(int x) const
{
    if (font_ == nullptr)
        return 0;
    const std::vector<int> widths = Widths();
    const int local = x - TextX();
    int previous = 0;
    for (size_t i = 0; i < widths.size(); i++)
    {
        if (local < (previous + widths[i] + 1) / 2)
            return static_cast<int>(i);
        previous = widths[i];
    }
    return static_cast<int>(text_.size());
}

void QtEditLine::Replace(const std::wstring& given)
{
    const int s = SelectionStart(), e = SelectionEnd();
    std::wstring with = given;
    if (limit_ != 0)
    {
        const size_t kept = text_.size() - static_cast<size_t>(e - s);
        const size_t room = kept < limit_ ? limit_ - kept : 0;
        if (with.size() > room)
        {
            with.resize(room);
            if (!with.empty() && with.back() >= 0xD800 && with.back() <= 0xDBFF)
                with.pop_back();
        }
        if (with.empty() && !given.empty() && e == s)
            return;
    }
    undo_.Replace(text_, s, e, with);
    text_.replace(static_cast<size_t>(s), static_cast<size_t>(e - s), with);
    anchor_ = caret_ = s + static_cast<int>(with.size());
    ScrollToCaret();
}

bool QtEditLine::Undo()
{
    int start = 0, end = 0;
    if (!undo_.Undo(text_, start, end))
        return false;
    anchor_ = caret_ = end;
    ScrollToCaret();
    return true;
}

void QtEditLine::MoveCaret(int to, bool extend)
{
    caret_ = std::clamp(to, 0, static_cast<int>(text_.size()));
    if (!extend)
        anchor_ = caret_;
    ScrollToCaret();
}

void QtEditLine::ScrollToCaret()
{
    const int length = static_cast<int>(text_.size());
    std::vector<int> widths;
    if (font_ != nullptr && width_ > 0)
    {
        const int room = width_ - leftMargin_ - rightMargin_;
        widths = Widths();
        firstChar_ = EditScrollFirstChar(length, caret_, firstChar_, room,
                                         [&widths](int index) { return QtEditLine::WidthBefore(widths, index); });
    }
    else
        firstChar_ = std::clamp(firstChar_, 0, length);
    if (font_ != nullptr && widths.empty())
        widths = Widths();
    scroll_ = WidthBefore(widths, firstChar_);
}

int QtEditLine::WordLeft(int from) const
{
    int i = from;
    while (i > 0 && std::iswspace(text_[static_cast<size_t>(i - 1)]))
        i--;
    while (i > 0 && !std::iswspace(text_[static_cast<size_t>(i - 1)]))
        i--;
    return i;
}

int QtEditLine::WordRight(int from) const
{
    const int n = static_cast<int>(text_.size());
    int i = from;
    while (i < n && !std::iswspace(text_[static_cast<size_t>(i)]))
        i++;
    while (i < n && std::iswspace(text_[static_cast<size_t>(i)]))
        i++;
    return i;
}

bool QtEditLine::KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& typed, bool& changed)
{
    changed = false;
    const bool shift = (modifiers & Qt::ShiftModifier) != 0, ctrl = (modifiers & Qt::ControlModifier) != 0;
    const int n = static_cast<int>(text_.size());
    switch (key)
    {
    case Qt::Key_Left:
        if (ctrl && wordBreak_.backward)
            MoveCaret(wordBreak_.backward(text_, caret_), shift);
        else
            MoveCaret(ctrl ? WordLeft(caret_) : (!shift && anchor_ != caret_ ? SelectionStart() : caret_ - 1), shift);
        return true;
    case Qt::Key_Right:
        if (ctrl && wordBreak_.forward)
            MoveCaret(wordBreak_.forward(text_, caret_), shift);
        else
            MoveCaret(ctrl ? WordRight(caret_) : (!shift && anchor_ != caret_ ? SelectionEnd() : caret_ + 1), shift);
        return true;
    case Qt::Key_Home:
        MoveCaret(0, shift);
        return true;
    case Qt::Key_End:
        MoveCaret(n, shift);
        return true;
    case Qt::Key_Backspace:
        if ((modifiers & Qt::AltModifier) != 0 && !ctrl && !shift)
        {
            changed = Undo();
            return true;
        }
        if (ctrl && !shift && wordBreak_.deleteBefore)
        {
            std::wstring text = text_;
            int caret = caret_;
            if (!wordBreak_.deleteBefore(text, SelectionStart(), SelectionEnd(), caret))
                return true;
            changed = text != text_;
            if (changed)
            {
                size_t from = 0;
                while (from < text.size() && from < text_.size() && text[from] == text_[from])
                    from++;
                size_t tail = 0;
                while (tail < text.size() - from && tail < text_.size() - from &&
                       text[text.size() - 1 - tail] == text_[text_.size() - 1 - tail])
                    tail++;
                undo_.Replace(text_, static_cast<int>(from), static_cast<int>(text_.size() - tail),
                              text.substr(from, text.size() - from - tail));
            }
            text_ = std::move(text);
            anchor_ = caret_ = caret;
            ScrollToCaret();
            return true;
        }
        if (anchor_ == caret_)
        {
            if (caret_ == 0)
                return true;
            anchor_ = ctrl ? WordLeft(caret_) : caret_ - 1;
        }
        Replace(std::wstring());
        changed = true;
        return true;
    case Qt::Key_Delete:
        if (shift && ctrl)
            return true;
        if (shift && anchor_ != caret_ && mask_ != 0)
            return true;
        if (shift && anchor_ != caret_)
            QGuiApplication::clipboard()->setText(QString::fromStdWString(SelectedText()));
        if (anchor_ == caret_)
        {
            if (shift ? caret_ == 0 : caret_ >= n)
                return true;
            anchor_ = shift ? caret_ - 1 : ctrl ? n : caret_ + 1;
        }
        Replace(std::wstring());
        changed = true;
        return true;
    default:
        break;
    }
    if (ctrl && !shift)
    {
        const std::wstring selected = SelectedText();
        switch (key)
        {
        case Qt::Key_Z:
            changed = Undo();
            return true;
        case Qt::Key_A:
            anchor_ = 0;
            MoveCaret(n, true);
            return true;
        case Qt::Key_C:
        case Qt::Key_Insert:
            if (!selected.empty() && mask_ == 0)
                QGuiApplication::clipboard()->setText(QString::fromStdWString(selected));
            return true;
        case Qt::Key_X:
            if (!selected.empty() && mask_ == 0)
            {
                QGuiApplication::clipboard()->setText(QString::fromStdWString(selected));
                Replace(std::wstring());
                changed = true;
            }
            return true;
        case Qt::Key_V:
        {
            std::wstring pasted = QGuiApplication::clipboard()->text().toStdWString();
            pasted.erase(std::remove_if(pasted.begin(), pasted.end(), [](wchar_t ch) { return ch == L'\r' || ch == L'\n'; }),
                         pasted.end());
            Replace(pasted);
            changed = true;
            return true;
        }
        default:
            return false;
        }
    }
    if (shift && key == Qt::Key_Insert)
    {
        Replace(QGuiApplication::clipboard()->text().toStdWString());
        changed = true;
        return true;
    }
    if (!typed.empty() && !ctrl && typed[0] >= 32 && typed[0] != 127)
    {
        Replace(typed);
        changed = true;
        return true;
    }
    return false;
}

void QtEditLine::Press(int x)
{
    MoveCaret(CharAt(x), false);
    selecting_ = true;
}

void QtEditLine::DoubleClick(int x)
{
    const int at = CharAt(x);
    int start = at, end = at;
    if (wordBreak_.at)
        wordBreak_.at(text_, at, start, end);
    else
    {
        start = WordLeft(std::min(at + 1, static_cast<int>(text_.size())));
        end = WordRight(at);
    }
    anchor_ = std::clamp(start, 0, static_cast<int>(text_.size()));
    MoveCaret(end, true);
    selecting_ = true;
}

void QtEditLine::Move(int x)
{
    if (selecting_)
        MoveCaret(CharAt(x), true);
}

void QtEditLine::Paint(QImage& image, const QRect& area, int textTop, const Colors& colors, bool focused,
                       bool enabled, bool caret) const
{
    if (font_ == nullptr || area.isEmpty())
        return;
    const QtGdiText& font = *font_;
    const std::vector<int> widths = Widths();
    auto at = [&](int index) { return index <= 0 || widths.empty() ? 0 : widths[static_cast<size_t>(index - 1)]; };
    const int x0 = area.left() + TextX(), lineHeight = font.Metrics().height;
    const int selStart = SelectionStart(), selEnd = SelectionEnd();
    const QRect r = area.adjusted(leftMargin_, 0, -rightMargin_, 0).intersected(LogicalImageRect(image));
    if (r.isEmpty())
        return;
    QImage cell = CopyLogicalRect(image, r);
    const int bx = x0 - r.left(), by = textTop - r.top();
    const QColor ink = enabled ? colors.text : colors.grayText;
    const QSize cellLogical = LogicalImageSize(cell);
    const QColor back(LogicalPixel(cell, std::clamp(bx, 0, cellLogical.width() - 1),
                                   std::clamp(by, 0, cellLogical.height() - 1)));
    const std::wstring shown = Shown();
    if (mask_ == 0 && pathOrder_ && PathTextHasRightToLeft(text_))
    {
        const std::vector<PathTextPiece> runs =
            PathTextSplit({PathTextPiece{false, 0, 0, static_cast<int>(text_.size()), false}}, text_, at);
        for (const PathTextPiece& run : runs)
            font.DrawScript(cell, bx + run.x, by, text_.substr(static_cast<size_t>(run.from), static_cast<size_t>(run.count)), ink, back);
        if (focused && selEnd > selStart)
        {
            const int sx = bx + at(selStart), ex = bx + at(selEnd);
            QPainter(&cell).fillRect(sx, by, ex - sx, lineHeight, colors.highlight);
            for (const PathTextPiece& run : runs)
            {
                const int from = std::max(run.from, selStart), to = std::min(run.from + run.count, selEnd);
                if (from < to)
                    font.DrawScript(cell, bx + at(from), by, text_.substr(static_cast<size_t>(from), static_cast<size_t>(to - from)),
                                    colors.highlightText, colors.highlight);
            }
        }
    }
    else
    {
        font.DrawScript(cell, bx, by, shown, ink, back);
        if (focused && selEnd > selStart)
        {
            const int sx = bx + at(selStart), ex = bx + at(selEnd);
            QPainter(&cell).fillRect(sx, by, ex - sx, lineHeight, colors.highlight);
            font.DrawScript(cell, sx, by, shown.substr(static_cast<size_t>(selStart), static_cast<size_t>(selEnd - selStart)),
                            colors.highlightText, colors.highlight);
        }
    }
    QPainter(&image).drawImage(r.topLeft(), cell);
    if (focused && caret)
    {
        const QSize imageLogical = LogicalImageSize(image);
        const int cx = x0 + at(caret_);
        if (cx >= r.left() && cx <= r.right())
            for (int y = textTop; y < textTop + lineHeight && y <= area.bottom(); y++)
                if (y >= 0 && y < imageLogical.height() && cx >= 0 && cx < imageLogical.width())
                    InvertLogicalPixel(image, cx, y);
    }
}
}
