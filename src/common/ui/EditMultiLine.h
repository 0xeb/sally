// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

namespace sally::ui
{
class EditMultiLine
{
public:
    using Width = std::function<int(const std::wstring&)>;

    void SetText(const std::wstring& text)
    {
        text_ = Normalized(text);
        caret_ = anchor_ = 0;
        first_ = 0;
        xOffset_ = 0;
        afterWrap_ = false;
        Split();
    }
    void SetWrap(int viewWidth, const Width& width)
    {
        wrap_ = std::max(0, viewWidth);
        measure_ = width;
        Split();
    }
    int Wrap() const { return wrap_; }
    const std::wstring& Text() const { return text_; }
    void SetLimit(size_t limit) { limit_ = limit; }

    int Caret() const { return caret_; }
    int SelectionStart() const { return std::min(caret_, anchor_); }
    int SelectionEnd() const { return std::max(caret_, anchor_); }
    void SetSelection(int start, int end)
    {
        const int size = static_cast<int>(text_.size());
        if (start < 0)
        {
            anchor_ = caret_;
            return;
        }
        if (end < 0 || end > size)
            end = size;
        anchor_ = Clamp(start);
        caret_ = Clamp(end);
        afterWrap_ = false;
    }
    void SelectAll() { SetSelection(0, -1); }

    int LineCount() const { return static_cast<int>(starts_.size()); }
    int LineOf(int offset) const
    {
        const auto it = std::upper_bound(starts_.begin(), starts_.end(), offset);
        return std::max(0, static_cast<int>(it - starts_.begin()) - 1);
    }
    int CaretLine() const
    {
        const int line = LineOf(caret_);
        return afterWrap_ && line > 0 && caret_ == LineStart(line) ? line - 1 : line;
    }
    int LineStart(int line) const { return starts_[static_cast<size_t>(std::clamp(line, 0, LineCount() - 1))]; }
    int LineLength(int line) const
    {
        return lengths_[static_cast<size_t>(std::clamp(line, 0, LineCount() - 1))];
    }
    std::wstring Line(int line) const { return text_.substr(static_cast<size_t>(LineStart(line)), static_cast<size_t>(LineLength(line))); }
    int FirstVisible() const { return first_; }
    int XOffset() const { return xOffset_; }

    bool Replace(const std::wstring& typed)
    {
        const std::wstring with = Normalized(typed);
        const int start = SelectionStart(), end = SelectionEnd();
        if (with.empty() && start == end)
            return false;
        if (limit_ != 0 && text_.size() - static_cast<size_t>(end - start) + with.size() > limit_)
            return false;
        text_.replace(static_cast<size_t>(start), static_cast<size_t>(end - start), with);
        caret_ = anchor_ = start + static_cast<int>(with.size());
        afterWrap_ = false;
        Split();
        return true;
    }
    bool Backspace()
    {
        if (caret_ == anchor_)
        {
            if (caret_ == 0)
                return false;
            anchor_ = caret_ - (caret_ >= 2 && text_[static_cast<size_t>(caret_ - 1)] == L'\n' ? 2 : 1);
        }
        return Replace(std::wstring());
    }
    bool Delete()
    {
        if (caret_ == anchor_)
        {
            if (caret_ >= static_cast<int>(text_.size()))
                return false;
            anchor_ = caret_ + (text_[static_cast<size_t>(caret_)] == L'\r' ? 2 : 1);
        }
        return Replace(std::wstring());
    }
    std::wstring SelectedText() const
    {
        return text_.substr(static_cast<size_t>(SelectionStart()), static_cast<size_t>(SelectionEnd() - SelectionStart()));
    }

    void Left(bool extend)
    {
        if (!extend && caret_ != anchor_)
            MoveTo(SelectionStart(), false);
        else if (caret_ > 0)
            MoveTo(caret_ - (caret_ >= 2 && text_[static_cast<size_t>(caret_ - 1)] == L'\n' ? 2 : 1), extend);
    }
    void Right(bool extend)
    {
        if (!extend && caret_ != anchor_)
            MoveTo(SelectionEnd(), false);
        else if (caret_ < static_cast<int>(text_.size()))
            MoveTo(caret_ + (text_[static_cast<size_t>(caret_)] == L'\r' ? 2 : 1), extend);
    }
    void Home(bool extend, bool document) { MoveTo(document ? 0 : LineStart(CaretLine()), extend); }
    void End(bool extend, bool document)
    {
        MoveToLine(document ? LineCount() - 1 : CaretLine(), static_cast<int>(text_.size()), extend);
    }
    void Vertical(int lines, bool extend, const Width& width)
    {
        const int line = CaretLine();
        const int x = width(text_.substr(static_cast<size_t>(LineStart(line)), static_cast<size_t>(caret_ - LineStart(line))));
        const int to = std::clamp(line + lines, 0, LineCount() - 1);
        MoveToLine(to, ColumnAt(to, x, width), extend);
    }
    void MoveToLine(int line, int column, bool extend)
    {
        line = std::clamp(line, 0, LineCount() - 1);
        MoveTo(LineStart(line) + std::min(column, LineLength(line)), extend);
        afterWrap_ = LineOf(caret_) > line;
    }
    int ColumnAt(int line, int x, const Width& width) const
    {
        const std::wstring s = Line(line);
        int best = 0, bestDistance = x < 0 ? -x : x;
        for (size_t i = 1; i <= s.size(); i++)
        {
            const int w = width(s.substr(0, i));
            const int d = w > x ? w - x : x - w;
            if (d < bestDistance)
            {
                best = static_cast<int>(i);
                bestDistance = d;
            }
            if (w > x)
                break;
        }
        return best;
    }
    void MoveTo(int offset, bool extend)
    {
        caret_ = Clamp(offset);
        afterWrap_ = false;
        if (!extend)
            anchor_ = caret_;
    }

    void ScrollCaret(int visibleLines, int viewWidth, const Width& width)
    {
        const int line = CaretLine();
        visibleLines = std::max(1, visibleLines);
        if (line < first_)
            first_ = line;
        else if (line >= first_ + visibleLines)
            first_ = line - visibleLines + 1;
        const int x = width(text_.substr(static_cast<size_t>(LineStart(line)), static_cast<size_t>(caret_ - LineStart(line))));
        const int step = std::max(1, viewWidth / 3);
        while (x < xOffset_)
            xOffset_ = std::max(0, xOffset_ - step);
        while (viewWidth > 0 && x >= xOffset_ + viewWidth)
            xOffset_ += step;
    }
    void SetFirstVisible(int line) { first_ = std::clamp(line, 0, LineCount() - 1); }
    void SetXOffset(int x) { xOffset_ = std::max(0, x); }

private:
    static std::wstring Normalized(const std::wstring& text)
    {
        std::wstring out;
        out.reserve(text.size());
        for (size_t i = 0; i < text.size(); i++)
        {
            if (text[i] == L'\r')
            {
                out += L"\r\n";
                if (i + 1 < text.size() && text[i + 1] == L'\n')
                    i++;
            }
            else if (text[i] == L'\n')
                out += L"\r\n";
            else
                out += text[i];
        }
        return out;
    }
    int Clamp(int offset) const
    {
        offset = std::clamp(offset, 0, static_cast<int>(text_.size()));
        if (offset > 0 && offset < static_cast<int>(text_.size()) && text_[static_cast<size_t>(offset)] == L'\n' &&
            text_[static_cast<size_t>(offset - 1)] == L'\r')
            offset--;
        return offset;
    }
    void Split()
    {
        starts_.clear();
        lengths_.clear();
        const int size = static_cast<int>(text_.size());
        for (int at = 0;;)
        {
            int end = at;
            while (end < size && !(text_[static_cast<size_t>(end)] == L'\r' && end + 1 < size && text_[static_cast<size_t>(end + 1)] == L'\n'))
                end++;
            for (int length; wrap_ > 0 && measure_ && (length = Fitting(at, end)) < end - at; at += length)
                Add(at, length);
            Add(at, end - at);
            if (end >= size)
                break;
            at = end + 2;
        }
        first_ = std::min(first_, LineCount() - 1);
    }
    void Add(int start, int length)
    {
        starts_.push_back(start);
        lengths_.push_back(length);
    }
    int WidthOf(int start, int length) const { return measure_(text_.substr(static_cast<size_t>(start), static_cast<size_t>(length))); }
    int Fitting(int start, int end) const
    {
        const int length = end - start;
        if (WidthOf(start, length) <= wrap_)
            return length;
        int fits = 0;
        for (int next = 0; next < length; fits = next)
        {
            while (next < length && text_[static_cast<size_t>(start + next)] != L' ')
                next++;
            while (next < length && text_[static_cast<size_t>(start + next)] == L' ')
                next++;
            if (WidthOf(start, next) > wrap_)
                break;
        }
        if (fits > 0)
            return fits;
        while (fits < length && WidthOf(start, fits + 1) <= wrap_)
            fits++;
        return std::max(1, fits);
    }

    std::wstring text_;
    std::vector<int> starts_{0}, lengths_{0};
    int wrap_ = 0;
    Width measure_;
    bool afterWrap_ = false;
    int caret_ = 0, anchor_ = 0;
    int first_ = 0, xOffset_ = 0;
    size_t limit_ = 0;
};
}
