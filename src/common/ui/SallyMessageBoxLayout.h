// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "texts.rh2"

#include <functional>
#include <string>
#include <vector>

enum SallyBoxType
{
    SallyBoxOk = 0,
    SallyBoxOkCancel = 1,
    SallyBoxAbortRetryIgnore = 2,
    SallyBoxYesNoCancel = 3,
    SallyBoxYesNo = 4,
    SallyBoxRetryCancel = 5,
    SallyBoxCancelTryContinue = 6,
    SallyBoxContinueAbort = 7,
    SallyBoxYesNoOkCancel = 8,
};
enum SallyBoxCommand
{
    SallyBoxIdOk = 1,
    SallyBoxIdCancel = 2,
    SallyBoxIdAbort = 3,
    SallyBoxIdRetry = 4,
    SallyBoxIdIgnore = 5,
    SallyBoxIdYes = 6,
    SallyBoxIdNo = 7,
    SallyBoxIdHelp = 9,
    SallyBoxIdTryAgain = 10,
    SallyBoxIdContinue = 11,
};

struct SallyBoxButton
{
    int id;
    int textId;
};

inline std::vector<SallyBoxButton> SallyMessageBoxButtons(int type, bool help)
{
    std::vector<SallyBoxButton> b;
    switch (type)
    {
    case SallyBoxOkCancel: b = {{SallyBoxIdOk, IDS_BUTTON_OK}, {SallyBoxIdCancel, IDS_BUTTON_CANCEL}}; break;
    case SallyBoxAbortRetryIgnore:
        b = {{SallyBoxIdAbort, IDS_BUTTON_ABORT}, {SallyBoxIdRetry, IDS_BUTTON_RETRY}, {SallyBoxIdIgnore, IDS_BUTTON_IGNORE}};
        break;
    case SallyBoxYesNoCancel:
        b = {{SallyBoxIdYes, IDS_BUTTON_YES}, {SallyBoxIdNo, IDS_BUTTON_NO}, {SallyBoxIdCancel, IDS_BUTTON_CANCEL}};
        break;
    case SallyBoxYesNo: b = {{SallyBoxIdYes, IDS_BUTTON_YES}, {SallyBoxIdNo, IDS_BUTTON_NO}}; break;
    case SallyBoxRetryCancel: b = {{SallyBoxIdRetry, IDS_BUTTON_RETRY}, {SallyBoxIdCancel, IDS_BUTTON_CANCEL}}; break;
    case SallyBoxCancelTryContinue:
        b = {{SallyBoxIdCancel, IDS_BUTTON_CANCEL}, {SallyBoxIdTryAgain, IDS_BUTTON_TRY}, {SallyBoxIdContinue, IDS_BUTTON_CONTINUE}};
        break;
    case SallyBoxContinueAbort: b = {{SallyBoxIdContinue, IDS_BUTTON_CONTINUE}, {SallyBoxIdAbort, IDS_BUTTON_ABORT}}; break;
    case SallyBoxYesNoOkCancel:
        b = {{SallyBoxIdYes, IDS_BUTTON_YES}, {SallyBoxIdNo, IDS_BUTTON_NO}, {SallyBoxIdOk, IDS_BUTTON_OK}, {SallyBoxIdCancel, IDS_BUTTON_CANCEL}};
        break;
    default: b = {{SallyBoxIdOk, IDS_BUTTON_OK}}; break;
    }
    if (help && type != SallyBoxYesNoOkCancel)
        b.push_back({SallyBoxIdHelp, IDS_BUTTON_HELP});
    return b;
}

inline bool SallyMessageBoxAlias(const std::wstring& aliases, int id, std::wstring& caption)
{
    const std::wstring text = aliases.substr(0, 999);
    std::vector<std::wstring> tokens;
    size_t at = 0;
    while (at < text.size())
    {
        const size_t tab = text.find(L'\t', at);
        const size_t end = tab == std::wstring::npos ? text.size() : tab;
        if (end > at)
            tokens.push_back(text.substr(at, end - at));
        at = end + 1;
    }
    for (size_t i = 0; i + 1 < tokens.size(); i += 2)
    {
        const std::wstring& t = tokens[i];
        size_t p = 0;
        while (p < t.size() && (t[p] == L' ' || (t[p] >= L'\t' && t[p] <= L'\r')))
            p++;
        bool negative = false;
        if (p < t.size() && (t[p] == L'+' || t[p] == L'-'))
            negative = t[p++] == L'-';
        long long value = 0;
        while (p < t.size() && t[p] >= L'0' && t[p] <= L'9' && value < 0x7FFFFFFF)
            value = value * 10 + (t[p++] - L'0');
        if (static_cast<int>(negative ? -value : value) == id)
        {
            caption = tokens[i + 1];
            return true;
        }
    }
    return false;
}

inline std::wstring SallyMessageBoxStripAmpersands(const std::wstring& text)
{
    std::wstring out;
    for (size_t i = 0; i < text.size(); i++)
    {
        if (text[i] != L'&')
            out += text[i];
        else if (i + 1 < text.size() && text[i + 1] == L'&')
            out += text[i++];
    }
    return out;
}

inline std::wstring SallyMessageBoxClipboardText(const std::wstring& title, const std::wstring& text,
                                                 const std::wstring& url, const std::wstring& urlText,
                                                 const std::vector<std::wstring>& buttons, const std::wstring* checkText,
                                                 bool checked)
{
    const std::wstring separator = L"---------------------------\r\n";
    std::wstring out = separator + title + L"\r\n" + separator;
    for (wchar_t c : text)
    {
        if (c == L'\n')
            out += L'\r';
        out += c;
    }
    if (!url.empty())
        out += L"\r\n" + (urlText.empty() ? std::wstring() : urlText + L" ") + url;
    out += L"\r\n" + separator;
    for (size_t i = 0; i < buttons.size(); i++)
        out += (i > 0 ? L"   [" : L"[") + SallyMessageBoxStripAmpersands(buttons[i]) + L"]";
    out += L"\r\n" + separator;
    if (checkText != nullptr)
        out += std::wstring(checked ? L"[x] " : L"[ ] ") + SallyMessageBoxStripAmpersands(*checkText) + L"\r\n" + separator;
    return out;
}

inline std::wstring SallyMessageBoxAliasMeasured(const std::wstring& caption)
{
    return SallyMessageBoxStripAmpersands(caption.substr(0, 299));
}

inline int SallyMessageBoxAliasWidth(int captionExtent, int buttonWidth)
{
    const int needed = captionExtent + buttonWidth / 2;
    return needed > buttonWidth ? needed : buttonWidth;
}

inline bool SallyMessageBoxEscapeEnabled(int type, bool escapeFlag)
{
    if (type == SallyBoxAbortRetryIgnore || type == SallyBoxYesNo)
        return escapeFlag;
    return true;
}

inline int SallyMessageBoxCancelResult(int type)
{
    if (type == SallyBoxOk)
        return SallyBoxIdOk;
    if (type == SallyBoxYesNo)
        return SallyBoxIdNo;
    return SallyBoxIdCancel;
}

struct SallyBoxRect
{
    int x = 0, y = 0, w = 0, h = 0;
    int Right() const { return x + w; }
    int Bottom() const { return y + h; }
};

struct SallyBoxSize
{
    int right = 0, bottom = 0;
};

struct SallyMessageBoxInput
{
    SallyBoxRect icon, text, button1, button2, line, check, hint;
    int clientWidth = 0, clientHeight = 0;

    bool hasIcon = true;
    std::wstring message;
    std::wstring url;
    bool hasCheck = false;
    bool hasHint = false;
    int desktopWidth = 0;
    SallyBoxSize fontTest;
    SallyBoxSize urlSize;
    int checkWidth = 0;
    int hintWidth = 0;
    std::vector<int> buttonWidths;

    std::function<SallyBoxSize(const std::wstring& text, int width)> measure;
    std::function<std::vector<int>(const std::wstring& text)> extents;
};

struct SallyMessageBoxLayout
{
    int clientWidth = 0, clientHeight = 0;
    std::wstring message;
    SallyBoxRect text, url, line, check, hint;
    std::vector<SallyBoxRect> buttons;
    int separator = 0;
};

inline std::wstring SallyMessageBoxInsertBreaks(const std::wstring& text, const std::vector<int>& extents, int maxWidth)
{
    const int length = static_cast<int>(text.size());
    if (length == 0 || static_cast<int>(extents.size()) < length)
        return std::wstring();
    std::vector<int> breaks;
    int lineLength = 0;
    int previous = 0;
    for (int i = 0; i < length; i++)
    {
        const int width = extents[static_cast<std::size_t>(i)] - previous;
        previous = extents[static_cast<std::size_t>(i)];
        if (text[static_cast<std::size_t>(i)] == L'\n')
            lineLength = 0;
        else if (lineLength + width > maxWidth)
        {
            breaks.push_back(i);
            lineLength = 0;
        }
        else
            lineLength += width;
    }
    if (breaks.empty())
        return std::wstring();
    std::wstring result = text;
    for (const int at : breaks)
        result.insert(static_cast<std::size_t>(at), 1, L'\n');
    return result;
}

inline SallyMessageBoxLayout LayoutSallyMessageBox(const SallyMessageBoxInput& in)
{
    SallyMessageBoxLayout out;
    out.message = in.message;

    const int btnBottomMargin = in.line.y - in.button1.Bottom();

    int checkLineH = 0;
    if (!in.hasCheck)
        checkLineH = in.clientHeight - in.line.y + 1;

    int iconWidth = 0, topMargin = 0, iconHeight = 0;
    if (in.hasIcon)
    {
        topMargin = in.icon.y;
        iconHeight = in.icon.h;
    }
    else
    {
        topMargin = in.text.y;
        iconWidth = in.text.x - in.icon.x;
    }

    const SallyBoxSize textR{in.text.w, in.text.h};
    const int fontCharWidth = in.fontTest.right / 15;
    const int fontCharHeight = in.fontTest.bottom;
    int maxTextWidth = static_cast<int>(in.desktopWidth / 1.8);
    if (maxTextWidth > fontCharWidth * 90)
        maxTextWidth = fontCharWidth * 90;
    SallyBoxSize tR = in.measure(out.message, maxTextWidth);
    if (tR.right > maxTextWidth)
    {
        const std::wstring broken = SallyMessageBoxInsertBreaks(out.message, in.extents(out.message), maxTextWidth);
        if (!broken.empty())
        {
            tR = in.measure(broken, maxTextWidth);
            out.message = broken;
        }
    }
    else
    {
        SallyBoxSize iter = tR;
        int goodRight;
        do
        {
            goodRight = iter.right;
            iter = in.measure(out.message, iter.right - 5);
        } while (iter.bottom == tR.bottom && iter.right < goodRight && iter.right >= 0);
        tR.right = goodRight;
    }
    if (!in.url.empty())
        tR.bottom += in.urlSize.bottom;

    int deltaY = 0;
    if (tR.bottom > iconHeight)
        deltaY = tR.bottom - iconHeight;
    if (!in.hasIcon)
        deltaY -= 2 * topMargin;
    deltaY += fontCharHeight;

    const int btnWidth = in.button1.w;
    const int btnMargin = in.button2.x - in.button1.Right();
    const int btnY = in.button1.y + deltaY;
    int totalBtnWidth = 0;
    for (std::size_t i = 0; i < in.buttonWidths.size(); i++)
        totalBtnWidth += in.buttonWidths[i] + (i > 0 ? btnMargin : 0);
    (void)btnWidth;

    const int checkAndHint = (in.hasCheck ? in.checkWidth : 0) + (in.hasHint ? in.hintWidth : 0);
    int deltaX = (tR.right > checkAndHint ? tR.right : checkAndHint) - textR.right - iconWidth;
    if (in.clientWidth + deltaX < totalBtnWidth + 2 * btnBottomMargin)
        deltaX = totalBtnWidth + 2 * btnBottomMargin - in.clientWidth;

    int textY = topMargin + (iconHeight - tR.bottom) / 2;
    if (textY < topMargin)
        textY = topMargin;
    out.text = {in.text.x - iconWidth, textY, tR.right, tR.bottom};
    if (!in.url.empty())
        out.url = {in.text.x - iconWidth, textY + tR.bottom - in.urlSize.bottom, tR.right, in.urlSize.bottom};

    out.clientWidth = in.clientWidth + deltaX;
    out.clientHeight = in.clientHeight - checkLineH + deltaY;

    int x = out.clientWidth - totalBtnWidth - btnBottomMargin;
    out.separator = btnY - btnBottomMargin + 1;
    for (const int width : in.buttonWidths)
    {
        out.buttons.push_back({x, btnY, width, in.button1.h});
        x += width + btnMargin;
    }

    if (in.hasCheck)
    {
        out.line = {in.line.x, in.line.y + deltaY, out.clientWidth - 2 * in.line.x, in.line.h};
        out.check = {in.check.x, in.check.y + deltaY, in.checkWidth + 3 * in.check.x, in.check.h};
        if (in.hasHint)
            out.hint = {out.clientWidth - in.hintWidth - in.check.x, out.check.y + (in.check.h - in.hint.h) / 2,
                        in.hintWidth, in.hint.h};
    }
    return out;
}
