// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../platform/QtGdiText.h"
#include "common/ui/EditUndo.h"

#include <QColor>
#include <QImage>
#include <QRect>
#include <Qt>

#include <functional>
#include <string>

namespace sally::qt
{
class QtEditLine
{
public:
    struct Colors
    {
        QColor text, grayText, highlight, highlightText;
    };

    struct WordBreak
    {
        std::function<int(const std::wstring& text, int caret)> backward, forward;
        std::function<void(const std::wstring& text, int caret, int& start, int& end)> at;
        std::function<bool(std::wstring& text, int start, int end, int& caret)> deleteBefore;
    };
    void SetWordBreak(WordBreak wordBreak) { wordBreak_ = std::move(wordBreak); }

    void SetText(const std::wstring& text);
    const std::wstring& Text() const { return text_; }
    void SetSelection(int start, int end);
    void SelectAll();
    int SelectionStart() const;
    int SelectionEnd() const;
    int Caret() const { return caret_; }
    std::wstring SelectedText() const;

    void SetLayout(const QtGdiText* font, int leftMargin, int rightMargin, int width);

    bool KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& typed, bool& changed);
    void Replace(const std::wstring& with);
    void SetLimit(size_t limit) { limit_ = limit; }
    bool Undo();
    bool CanUndo() const { return undo_.CanUndo(); }
    void SetPathOrder(bool path) { pathOrder_ = path; }
    void SetPasswordMask(wchar_t mask) { mask_ = mask; }
    size_t Limit() const { return limit_; }
    bool Password() const { return mask_ != 0; }
    void Press(int x);
    void Move(int x);
    void Release() { selecting_ = false; }
    void DoubleClick(int x);
    bool Selecting() const { return selecting_; }
    int CharAt(int x) const;
    int TextX() const { return leftMargin_ - scroll_; }

    void Paint(QImage& image, const QRect& area, int textTop, const Colors& colors, bool focused, bool enabled,
               bool caret = true) const;

private:
    size_t limit_ = 0;
    static int WidthBefore(const std::vector<int>& widths, int index);
    std::vector<int> Widths() const;
    void MoveCaret(int to, bool extend);
    void ScrollToCaret();
    int WordLeft(int from) const;
    int WordRight(int from) const;

    std::wstring text_;
    int anchor_ = 0;
    int caret_ = 0;
    int scroll_ = 0;
    int firstChar_ = 0;
    bool selecting_ = false;
    bool pathOrder_ = false;
    wchar_t mask_ = 0;
    std::wstring Shown() const { return mask_ != 0 ? std::wstring(text_.size(), mask_) : text_; }
    const QtGdiText* font_ = nullptr;
    int leftMargin_ = 0, rightMargin_ = 0, width_ = 0;
    WordBreak wordBreak_;
    EditUndo undo_;
};
}
