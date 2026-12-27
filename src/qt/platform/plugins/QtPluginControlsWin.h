// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// What CSalamanderGUI and CSalamanderGeneral do to the Win32 windows of a plugin: progress bars, links and arrow buttons
// over controls of its dialogs (native: gui.cpp), the word break of its edit lines (editwnd.cpp), shortened subjects and
// the safe wait window (sally_strings_waitwindow.cpp). Windows only; include it after QtPluginSdk.h.

#include "common/CommandLineEdit.h"
#include "common/ui/ProgressDialogText.h"
#include "common/ui/StaticTextFit.h"
#include "common/ui/WaitWindowLayout.h"
#include "../../mainwindow/QtSalSvg.h"

#include <QFile>
#include <QImage>

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "comctl32.lib") // SetWindowSubclass

namespace sally::qt::plugincontrols
{
inline std::wstring WindowText(HWND window)
{
    std::wstring text(static_cast<size_t>(std::max(0, GetWindowTextLengthW(window))) + 1, L'\0');
    text.resize(static_cast<size_t>(std::max(0, GetWindowTextW(window, text.data(), static_cast<int>(text.size())))));
    return text;
}

// A control of the plugin's dialog that Sally draws and drives; deleted with its window
class Control
{
public:
    explicit Control(HWND window) : window_(window) { SetWindowSubclass(window, Procedure, Id, reinterpret_cast<DWORD_PTR>(this)); }
    virtual ~Control() = default;
    Control(const Control&) = delete;
    Control& operator=(const Control&) = delete;

protected:
    virtual LRESULT Proc(UINT message, WPARAM wParam, LPARAM lParam) { return DefSubclassProc(window_, message, wParam, lParam); }
    HFONT Font() const
    {
        const auto font = reinterpret_cast<HFONT>(SendMessageW(GetParent(window_), WM_GETFONT, 0, 0));
        return font != nullptr ? font : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    }
    HWND window_;

private:
    static constexpr UINT_PTR Id = 0x5153; // its own among a window's subclasses
    static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR data)
    {
        auto* self = reinterpret_cast<Control*>(data);
        if (message != WM_NCDESTROY)
            return self->Proc(message, wParam, lParam);
        RemoveWindowSubclass(window, Procedure, Id);
        delete self;
        return DefSubclassProc(window, message, wParam, lParam);
    }
};

// CProgressBar: the part done in the selection's colours with the percentage (or a text) across both; -1: a block that
// moves by itself for SetSelfMoveTime, or by one step with each call
class ProgressBar final : public CGUIProgressBarAbstract, public Control
{
public:
    explicit ProgressBar(HWND window) : Control(window) {}

    // any thread may call them: the message crosses to the window's
    void WINAPI SetProgress(DWORD progress, const wchar_t* text) override
    {
        SendMessageW(window_, SetMessage, progress, reinterpret_cast<LPARAM>(text));
    }
    void WINAPI SetProgress2(const CQuadWord& current, const CQuadWord& total, const wchar_t* text) override
    {
        SetProgress(current >= total ? (total.Value == 0 ? 0 : 1000) : static_cast<DWORD>((current * CQuadWord(1000, 0) / total).Value), text);
    }
    void WINAPI SetSelfMoveTime(DWORD time) override { moveTime_ = time; }
    void WINAPI SetSelfMoveSpeed(DWORD time) override
    {
        speed_ = time;
        if (moving_)
            SetTimer(window_, MoveTimer, speed_, nullptr);
    }
    void WINAPI Stop() override
    {
        if (moving_)
            KillTimer(window_, MoveTimer);
        moving_ = false;
    }

private:
    static constexpr UINT SetMessage = WM_APP + 601;
    static constexpr UINT_PTR MoveTimer = 601;
    static constexpr DWORD Unknown = static_cast<DWORD>(-1);

    LRESULT Proc(UINT message, WPARAM wParam, LPARAM lParam) override
    {
        switch (message)
        {
        case SetMessage:
            Set(static_cast<DWORD>(wParam), reinterpret_cast<const wchar_t*>(lParam));
            return 0;
        case WM_TIMER:
            if (wParam != MoveTimer)
                break;
            if (moveTime_ != INFINITE && GetTickCount() - since_ > moveTime_)
                Stop();
            else
                Step();
            return 0;
        case WM_ERASEBKGND:
            return TRUE;
        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            Paint(BeginPaint(window_, &ps));
            EndPaint(window_, &ps);
            return 0;
        }
        }
        return Control::Proc(message, wParam, lParam);
    }
    void Set(DWORD progress, const wchar_t* text)
    {
        const std::wstring now = text != nullptr ? text : L"";
        const bool changed = now != text_;
        text_ = now;
        if (progress == Unknown)
        {
            if (moveTime_ == 0)
                return Step();
            since_ = GetTickCount();
            if (moving_)
                return; // drawn with the next timer
            moving_ = true;
            SetTimer(window_, MoveTimer, speed_, nullptr);
            return Step();
        }
        Stop();
        progress = std::min<DWORD>(progress, 1000); // a file that still grows may report more
        if (progress == progress_ && !changed)
            return;
        progress_ = progress;
        Redraw();
    }
    void Step()
    {
        RECT r;
        GetClientRect(window_, &r);
        if (progress_ != Unknown)
        {
            progress_ = Unknown;
            at_ = 0;
            right_ = true;
        }
        else
        {
            at_ += right_ ? 4 : -4;
            if (at_ > r.right - 2 || at_ < 0)
            {
                at_ = std::max<LONG>(0, std::min<LONG>(at_, r.right - 2));
                right_ = !right_;
            }
        }
        Redraw();
    }
    // at once: the work may keep the window's thread from its messages
    void Redraw()
    {
        InvalidateRect(window_, nullptr, FALSE);
        UpdateWindow(window_);
    }
    void Paint(HDC screen)
    {
        RECT all;
        GetClientRect(window_, &all);
        const HDC dc = CreateCompatibleDC(screen);
        const HBITMAP bitmap = CreateCompatibleBitmap(screen, all.right, all.bottom);
        const HGDIOBJ oldBitmap = SelectObject(dc, bitmap), oldFont = SelectObject(dc, Font());
        RECT done = {1, 1, 1, all.bottom - 1};
        std::wstring shown;
        if (progress_ == Unknown)
        {
            done.left = std::max<LONG>(1, at_ + 2 - all.bottom * 2);
            done.right = std::min<LONG>(all.right - 1, at_ + 1 + all.bottom * 2);
        }
        else
        {
            done.right = 1 + MulDiv(all.right - 2, static_cast<int>(progress_), 1000);
            shown = text_.empty() ? ProgressBarText(static_cast<int>(progress_)) : text_;
        }
        const auto part = [&](const RECT& area, int face, int ink) {
            const int saved = SaveDC(dc);
            IntersectClipRect(dc, area.left, area.top, area.right, area.bottom);
            FillRect(dc, &area, GetSysColorBrush(face));
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, GetSysColor(ink));
            RECT whole = all;
            DrawTextW(dc, shown.c_str(), static_cast<int>(shown.size()), &whole, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            RestoreDC(dc, saved);
        };
        part(all, COLOR_WINDOW, COLOR_WINDOWTEXT);
        if (done.right > done.left)
            part(done, COLOR_HIGHLIGHT, COLOR_HIGHLIGHTTEXT);
        FrameRect(dc, &all, GetSysColorBrush(COLOR_BTNSHADOW));
        BitBlt(screen, 0, 0, all.right, all.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, oldFont);
        SelectObject(dc, oldBitmap);
        DeleteObject(bitmap);
        DeleteDC(dc);
    }

    DWORD progress_ = 0, moveTime_ = 0, speed_ = 50, since_ = 0;
    std::wstring text_;
    LONG at_ = 0;
    bool right_ = true, moving_ = false;
};

// CHyperLink: a static text as a link. A click on the text, Space or Enter opens its file or address, posts its command,
// or shows its hint; the context menu copies it
class HyperLink final : public CGUIHyperLinkAbstract, public Control
{
public:
    using Open = std::function<void(const std::wstring& file)>;

    // 'copy': the menu's text
    HyperLink(HWND window, DWORD flags, Open open, std::wstring copy)
        : Control(window), flags_(flags), open_(std::move(open)), copy_(std::move(copy)), text_(WindowText(window))
    {
        SetWindowLongPtrW(window, GWL_STYLE, GetWindowLongPtrW(window, GWL_STYLE) | SS_NOTIFY);
        InvalidateRect(window, nullptr, TRUE);
    }
    ~HyperLink() override { DestroyTip(); }

    BOOL WINAPI SetText(const wchar_t* text) override
    {
        text_ = text != nullptr ? text : L"";
        return SetWindowTextW(window_, text_.c_str());
    }
    const wchar_t* WINAPI GetText() override { return text_.c_str(); }
    void WINAPI SetActionOpen(const wchar_t* file) override { Act(file, 0, nullptr); }
    void WINAPI SetActionPostCommand(WORD command) override { Act(nullptr, command, nullptr); }
    BOOL WINAPI SetActionShowHint(const wchar_t* text) override
    {
        Act(nullptr, 0, text);
        return TRUE;
    }
    BOOL WINAPI SetToolTipText(const wchar_t* text) override
    {
        tip_ = text != nullptr ? text : L"";
        DestroyTip();
        return TRUE;
    }
    void WINAPI SetToolTip(HWND, DWORD) override {} // the text comes from the plugin's window: not served

private:
    void Act(const wchar_t* file, WORD command, const wchar_t* hint)
    {
        file_ = file != nullptr ? file : L"";
        command_ = command;
        hint_ = hint != nullptr ? hint : L"";
    }
    LRESULT Proc(UINT message, WPARAM wParam, LPARAM lParam) override
    {
        switch (message)
        {
        case WM_GETDLGCODE: // Enter is the link's while it has the keyboard, not the default button's
            if (const auto* key = reinterpret_cast<const MSG*>(lParam); key != nullptr && key->message == WM_KEYDOWN && key->wParam == VK_RETURN)
                return DLGC_WANTMESSAGE;
            return DLGC_BUTTON;
        case WM_SETTEXT:
            text_ = lParam != 0 ? reinterpret_cast<const wchar_t*>(lParam) : L"";
            InvalidateRect(window_, nullptr, TRUE);
            break;
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
        case WM_ENABLE:
            InvalidateRect(window_, nullptr, TRUE);
            break;
        case WM_NCHITTEST:
            return HTCLIENT;
        case WM_SETCURSOR:
            SetCursor(LoadCursorW(nullptr, OnText() ? IDC_HAND : IDC_ARROW));
            return TRUE;
        case WM_MOUSEMOVE:
            if (tipWindow_ == nullptr && !tip_.empty())
                ShowTip(tip_, false);
            break;
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
            if (OnText())
            {
                SetCapture(window_);
                if ((GetWindowLongPtrW(window_, GWL_STYLE) & WS_TABSTOP) != 0)
                    SetFocus(window_);
            }
            return 0;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
            if (GetCapture() == window_)
            {
                ReleaseCapture();
                if (OnText())
                    message == WM_LBUTTONUP ? Run() : Menu(GetMessagePos());
            }
            return 0;
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            if (wParam == VK_SPACE || wParam == VK_RETURN)
                Run();
            else if (wParam == VK_APPS || (wParam == VK_F10 && GetKeyState(VK_SHIFT) < 0))
            {
                RECT r;
                GetWindowRect(window_, &r);
                Menu(static_cast<DWORD>(MAKELPARAM(r.left, r.bottom)));
            }
            else
                break;
            return 0;
        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            Paint(BeginPaint(window_, &ps));
            EndPaint(window_, &ps);
            return 0;
        }
        }
        return Control::Proc(message, wParam, lParam);
    }
    RECT TextRect(HDC dc) const
    {
        RECT all, r = {};
        GetClientRect(window_, &all);
        DrawTextW(dc, text_.c_str(), static_cast<int>(text_.size()), &r, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
        const LONG width = std::min(r.right, all.right);
        const LONG_PTR type = GetWindowLongPtrW(window_, GWL_STYLE) & SS_TYPEMASK;
        const LONG left = type == SS_RIGHT ? all.right - width : type == SS_CENTER ? (all.right - width) / 2 : 0;
        return {left, 0, left + width, std::min(r.bottom, all.bottom)};
    }
    bool OnText() const
    {
        const DWORD at = GetMessagePos();
        POINT p = {static_cast<short>(LOWORD(at)), static_cast<short>(HIWORD(at))};
        ScreenToClient(window_, &p);
        const HDC dc = GetDC(window_);
        const HGDIOBJ old = SelectObject(dc, Font());
        const RECT r = TextRect(dc);
        SelectObject(dc, old);
        ReleaseDC(window_, dc);
        return PtInRect(&r, p) != FALSE;
    }
    void Paint(HDC dc)
    {
        RECT all;
        GetClientRect(window_, &all);
        const auto face = reinterpret_cast<HBRUSH>(
            SendMessageW(GetParent(window_), WM_CTLCOLORSTATIC, reinterpret_cast<WPARAM>(dc), reinterpret_cast<LPARAM>(window_)));
        FillRect(dc, &all, face != nullptr ? face : GetSysColorBrush(COLOR_BTNFACE));
        LOGFONTW shape = {};
        GetObjectW(Font(), sizeof(shape), &shape);
        shape.lfUnderline = (flags_ & STF_UNDERLINE) != 0;
        if ((flags_ & STF_BOLD) != 0)
            shape.lfWeight = FW_BOLD;
        const HFONT font = CreateFontIndirectW(&shape);
        const HGDIOBJ old = SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        // CStaticText::WindowProc: a link's own blue, not the system's hot colour
        SetTextColor(dc, !IsWindowEnabled(window_)                ? GetSysColor(COLOR_GRAYTEXT)
                         : (flags_ & STF_HYPERLINK_COLOR) != 0 ? RGB(0, 0, 255)
                                                               : GetSysColor(COLOR_BTNTEXT));
        RECT r = TextRect(dc);
        DrawTextW(dc, text_.c_str(), static_cast<int>(text_.size()), &r, DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        if (GetFocus() == window_)
            DrawFocusRect(dc, &r);
        SelectObject(dc, old);
        DeleteObject(font);
    }
    void Run()
    {
        if (!file_.empty() && open_)
            open_(file_);
        if (command_ != 0)
            PostMessageW(GetParent(window_), WM_COMMAND, command_, 0);
        if (!hint_.empty())
            ShowTip(hint_, true);
    }
    void Menu(DWORD at)
    {
        const HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, 1, copy_.c_str());
        const BOOL chosen = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_RIGHTBUTTON, static_cast<short>(LOWORD(at)),
                                             static_cast<short>(HIWORD(at)), window_, nullptr);
        DestroyMenu(menu);
        const std::wstring& text = hint_.empty() ? text_ : hint_;
        if (chosen != 1 || !OpenClipboard(window_))
            return;
        const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
        if (const HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes))
        {
            if (void* to = GlobalLock(memory))
                memcpy(to, text.c_str(), bytes);
            GlobalUnlock(memory);
            EmptyClipboard();
            if (SetClipboardData(CF_UNICODETEXT, memory) == nullptr)
                GlobalFree(memory);
        }
        CloseClipboard();
    }
    // 'now': a hint, shown below the link until the pointer leaves or a key or click comes
    void ShowTip(const std::wstring& text, bool now)
    {
        DestroyTip();
        tipWindow_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0, 0, 0, window_, nullptr,
                                     nullptr, nullptr);
        TTTOOLINFOW info = {sizeof(info)};
        info.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        info.hwnd = GetParent(window_);
        info.uId = reinterpret_cast<UINT_PTR>(window_);
        info.lpszText = const_cast<wchar_t*>(text.c_str());
        SendMessageW(tipWindow_, TTM_SETMAXTIPWIDTH, 0, 600);
        SendMessageW(tipWindow_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
        if (now)
            SendMessageW(tipWindow_, TTM_POPUP, 0, 0);
    }
    void DestroyTip()
    {
        if (tipWindow_ != nullptr)
            DestroyWindow(tipWindow_);
        tipWindow_ = nullptr;
    }

    DWORD flags_;
    Open open_;
    std::wstring copy_, text_, file_, hint_, tip_;
    WORD command_ = 0;
    HWND tipWindow_ = nullptr;
};

// ChangeToArrowButton (BTF_RIGHTARROW): the push button with a right arrow instead of its text
class ArrowButton final : public Control
{
public:
    explicit ArrowButton(HWND window) : Control(window) { InvalidateRect(window, nullptr, TRUE); }

private:
    LRESULT Proc(UINT message, WPARAM wParam, LPARAM lParam) override
    {
        const LRESULT result = Control::Proc(message, wParam, lParam);
        if (message != WM_PAINT && message != BM_SETSTATE && message != WM_ENABLE && message != WM_SETFOCUS && message != WM_KILLFOCUS)
            return result;
        RECT r;
        GetClientRect(window_, &r);
        const HDC dc = GetDC(window_);
        // the button's own middle over its text, then the arrow
        const LONG half = std::max<LONG>(2, (r.bottom - r.top) / 6), x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2;
        const COLORREF face = GetPixel(dc, x, r.top + 4);
        const HBRUSH middle = CreateSolidBrush(face == CLR_INVALID ? GetSysColor(COLOR_BTNFACE) : face);
        const RECT inner = {r.left + 4, r.top + 4, r.right - 4, r.bottom - 4};
        FillRect(dc, &inner, middle);
        DeleteObject(middle);
        const POINT arrow[] = {{x - half / 2, y - half}, {x - half / 2, y + half}, {x + half - half / 2, y}};
        const HGDIOBJ brush = SelectObject(dc, GetSysColorBrush(IsWindowEnabled(window_) ? COLOR_BTNTEXT : COLOR_GRAYTEXT));
        const HGDIOBJ pen = SelectObject(dc, GetStockObject(NULL_PEN));
        Polygon(dc, arrow, 3);
        SelectObject(dc, pen);
        SelectObject(dc, brush);
        if (GetFocus() == window_)
            DrawFocusRect(dc, &inner);
        ReleaseDC(window_, dc);
        return result;
    }
};

// CColorArrowButton: a push button whose face is "ABC" in the text colour on the background colour, and a small arrow
class ColorArrowButton final : public CGUIColorArrowButtonAbstract, public Control
{
public:
    ColorArrowButton(HWND window, bool arrow) : Control(window), arrow_(arrow) { InvalidateRect(window, nullptr, TRUE); }
    void WINAPI SetColor(COLORREF textColor, COLORREF bkgndColor) override
    {
        text_ = textColor;
        background_ = bkgndColor;
        InvalidateRect(window_, nullptr, TRUE);
    }
    void WINAPI SetTextColor(COLORREF textColor) override { SetColor(textColor, background_); }
    void WINAPI SetBkgndColor(COLORREF bkgndColor) override { SetColor(text_, bkgndColor); }
    COLORREF WINAPI GetTextColor() override { return text_; }
    COLORREF WINAPI GetBkgndColor() override { return background_; }

private:
    LRESULT Proc(UINT message, WPARAM wParam, LPARAM lParam) override
    {
        if (message == WM_ERASEBKGND)
            return TRUE;
        if (message == WM_PAINT)
        {
            PAINTSTRUCT ps;
            Paint(BeginPaint(window_, &ps));
            EndPaint(window_, &ps);
            return 0;
        }
        const LRESULT result = Control::Proc(message, wParam, lParam);
        // the button draws its own state at once: over it
        if (message == BM_SETSTATE || message == BM_SETSTYLE || message == WM_ENABLE || message == WM_SETFOCUS || message == WM_KILLFOCUS ||
            message == WM_SETTEXT || message == WM_LBUTTONDOWN || message == WM_LBUTTONUP || message == WM_MOUSEMOVE || message == WM_MOUSELEAVE)
        {
            const LRESULT state = SendMessageW(window_, BM_GETSTATE, 0, 0);
            if (message != WM_MOUSEMOVE || state != state_)
                RedrawWindow(window_, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
            state_ = state;
        }
        return result;
    }
    // CButton's WM_PAINT with CColorArrowButton::PaintFace
    void Paint(HDC screen)
    {
        RECT all;
        GetClientRect(window_, &all);
        const HDC dc = CreateCompatibleDC(screen);
        const HBITMAP bitmap = CreateCompatibleBitmap(screen, all.right, all.bottom);
        const HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
        const bool enabled = IsWindowEnabled(window_) != FALSE, focused = GetFocus() == window_;
        const LRESULT state = SendMessageW(window_, BM_GETSTATE, 0, 0);
        const bool down = enabled && (state & BST_PUSHED) != 0, hot = (state & BST_HOT) != 0;
        FillRect(dc, &all, GetSysColorBrush(COLOR_BTNFACE));
        if (const HTHEME theme = OpenThemeData(window_, L"Button"))
        {
            DrawThemeBackground(theme, dc, 1 /* BP_PUSHBUTTON */, !enabled ? 4 : down ? 3 : hot ? 2 : focused ? 5 : 1, &all, nullptr);
            CloseThemeData(theme);
        }
        else
            DrawFrameControl(dc, &all, DFC_BUTTON, DFCS_BUTTONPUSH | (down ? DFCS_PUSHED : 0));
        RECT face = {all.left + 4, all.top + 4, all.right - 4, all.bottom - 4}, sample = face;
        const UINT dpi = std::max(96u, GetDpiForWindow(window_));
        QImage arrow;
        if (arrow_)
        {
            QFile file(QStringLiteral(":/sally/arrow-right"));
            const COLORREF ink = GetSysColor(enabled ? COLOR_BTNTEXT : COLOR_BTNSHADOW);
            if (file.open(QIODevice::ReadOnly))
                arrow = QtSalSvg::RasterizeHeight(file.readAll(), SalRgb{GetRValue(ink), GetGValue(ink), GetBValue(ink)},
                                                  static_cast<int>(MulDiv(16, dpi, 96) / 2.5));
            sample.right -= static_cast<int>(arrow.width() * 2.5);
        }
        const HBRUSH back = CreateSolidBrush(background_);
        const HPEN frame = CreatePen(PS_SOLID, 0, GetSysColor(COLOR_WINDOWFRAME));
        const HGDIOBJ oldBrush = SelectObject(dc, back), oldPen = SelectObject(dc, frame);
        Rectangle(dc, sample.left, sample.top, sample.right, sample.bottom);
        SelectObject(dc, oldPen);
        SelectObject(dc, oldBrush);
        DeleteObject(frame);
        DeleteObject(back);
        LOGFONTW shape = {};
        GetObjectW(Font(), sizeof(shape), &shape);
        shape.lfHeight += 1;
        const HFONT font = CreateFontIndirectW(&shape);
        const HGDIOBJ oldFont = SelectObject(dc, font);
        ::SetTextColor(dc, text_);
        SetBkMode(dc, TRANSPARENT);
        DrawTextW(dc, L"ABC", -1, &sample, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(dc, oldFont);
        DeleteObject(font);
        if (!arrow.isNull())
            Blend(dc, sample.right + (face.right - sample.right - static_cast<int>(arrow.width() * 0.6)) / 2,
                  sample.top + (sample.bottom - sample.top - arrow.height()) / 2, arrow);
        if (focused)
        {
            const RECT focus = {all.left + 3, all.top + 3, all.right - 3, all.bottom - 3};
            ::SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
            SetBkColor(dc, GetSysColor(COLOR_BTNFACE));
            DrawFocusRect(dc, &focus);
        }
        BitBlt(screen, 0, 0, all.right, all.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, oldBitmap);
        DeleteObject(bitmap);
        DeleteDC(dc);
    }
    // the sprite's premultiplied pixels over the button
    static void Blend(HDC dc, int x, int y, const QImage& sprite)
    {
        BITMAPINFO info = {};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), sprite.width(), -sprite.height(), 1, 32, BI_RGB};
        void* bits = nullptr;
        const HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bitmap == nullptr)
            return;
        for (int row = 0; row < sprite.height(); row++)
            memcpy(static_cast<BYTE*>(bits) + static_cast<size_t>(row) * sprite.width() * 4, sprite.constScanLine(row),
                   static_cast<size_t>(sprite.width()) * 4);
        const HDC from = CreateCompatibleDC(dc);
        const HGDIOBJ old = SelectObject(from, bitmap);
        const BLENDFUNCTION over = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        GdiAlphaBlend(dc, x, y, sprite.width(), sprite.height(), from, 0, 0, sprite.width(), sprite.height(), over);
        SelectObject(from, old);
        DeleteDC(from);
        DeleteObject(bitmap);
    }

    bool arrow_;
    COLORREF text_ = 0, background_ = 0x00FFFFFF;
    LRESULT state_ = 0;
};

// CToolbarHeader: a caption over a list with small buttons at its right end. A click posts WM_COMMAND with the caption's id
// and TLBHDR_* to the plugin's window
class ToolbarHeader final : public CGUIToolbarHeaderAbstract, public Control
{
public:
    ToolbarHeader(HWND window, HWND align, DWORD buttons) : Control(window), notify_(GetParent(window))
    {
        static const wchar_t* const signs[TLBHDR_COUNT] = {L"\x270E", L"+", L"\x2715", L"\x21C5", L"\x2191", L"\x2193"};
        SetWindowLongPtrW(window, GWL_STYLE, GetWindowLongPtrW(window, GWL_STYLE) | WS_CLIPCHILDREN);
        RECT r, unit = {0, 0, 12, 11};
        MapDialogRect(notify_, &unit);
        if (unit.bottom == 11 && GetDpiForWindow(window) != 0) // not a dialog
            unit = {0, 0, MulDiv(22, GetDpiForWindow(window), 96), MulDiv(20, GetDpiForWindow(window), 96)};
        GetWindowRect(align != nullptr ? align : window, &r);
        const LONG width = r.right - r.left;
        POINT at = {r.left, align != nullptr ? r.top - unit.bottom - 2 : r.top};
        ScreenToClient(notify_, &at);
        SetWindowPos(window, nullptr, at.x, at.y, width, unit.bottom + 2, SWP_NOZORDER);
        LONG x = width;
        for (int i = TLBHDR_COUNT; i-- > 0;)
            if ((buttons & (1u << i)) != 0)
            {
                x -= unit.right;
                buttons_[i] = CreateWindowExW(0, L"Button", signs[i], WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, x, 1, unit.right, unit.bottom, window,
                                              reinterpret_cast<HMENU>(static_cast<INT_PTR>(i + 1)), GetModuleHandleW(nullptr), nullptr);
                SendMessageW(buttons_[i], WM_SETFONT, reinterpret_cast<WPARAM>(Font()), FALSE);
            }
    }
    void WINAPI EnableToolbar(DWORD enableMask) override
    {
        for (int i = 0; i < TLBHDR_COUNT; i++)
            if (buttons_[i] != nullptr)
                EnableWindow(buttons_[i], (enableMask & (1u << i)) != 0);
    }
    void WINAPI CheckToolbar(DWORD checkMask) override
    {
        for (int i = 0; i < TLBHDR_COUNT; i++)
            if (buttons_[i] != nullptr)
                SendMessageW(buttons_[i], BM_SETSTATE, (checkMask & (1u << i)) != 0, 0);
    }
    void WINAPI SetNotifyWindow(HWND window) override { notify_ = window; }

private:
    LRESULT Proc(UINT message, WPARAM wParam, LPARAM lParam) override
    {
        if (message != WM_COMMAND)
            return Control::Proc(message, wParam, lParam);
        PostMessageW(notify_, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(window_), LOWORD(wParam)), reinterpret_cast<LPARAM>(window_));
        return 0;
    }
    HWND notify_;
    HWND buttons_[TLBHDR_COUNT] = {};
};

// InstallWordBreakProc: an edit line (or a combo box's) moves by Sally's words, and Ctrl+Backspace deletes one
class WordBreakEdit final : public Control
{
public:
    explicit WordBreakEdit(HWND edit) : Control(edit) { SendMessageW(edit, EM_SETWORDBREAKPROC, 0, reinterpret_cast<LPARAM>(Break)); }

private:
    static bool& RightBreak()
    {
        static thread_local bool state = false;
        return state;
    }
    static int CALLBACK Break(LPWSTR text, int current, int length, int code)
    {
        const std::wstring all(text, static_cast<size_t>(std::max(0, length)));
        if (code == WB_LEFT)
            return CommandLineWordLeft(all, std::min(current, length), length, RightBreak());
        if (code == WB_RIGHT)
            return CommandLineWordRight(all, std::min(current, length), length, RightBreak());
        RightBreak() = true; // WB_ISDELIMITER
        return current >= 0 && current < length && CommandLineWordDelimiter(text[current]);
    }
    LRESULT Proc(UINT message, WPARAM wParam, LPARAM lParam) override
    {
        if (message == WM_CHAR && wParam == 127) // what Ctrl+Backspace types
            return 0;
        if (message != WM_KEYDOWN || wParam != VK_BACK || GetKeyState(VK_CONTROL) >= 0 || GetKeyState(VK_MENU) < 0 || GetKeyState(VK_SHIFT) < 0)
            return Control::Proc(message, wParam, lParam);
        DWORD start = 0, end = 0;
        SendMessageW(window_, EM_GETSEL, reinterpret_cast<WPARAM>(&start), reinterpret_cast<LPARAM>(&end));
        const std::wstring text = WindowText(window_);
        end = std::min<DWORD>(end, static_cast<DWORD>(text.size()));
        start = static_cast<DWORD>(CommandLineWordLeft(text + L' ', static_cast<int>(end), static_cast<int>(end) + 1, RightBreak()));
        SendMessageW(window_, EM_SETSEL, start, end);
        SendMessageW(window_, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(L""));
        return 0;
    }
};

inline BOOL InstallWordBreak(HWND window)
{
    const auto edit = [](HWND candidate) {
        wchar_t name[16];
        return candidate != nullptr && GetClassNameW(candidate, name, 16) != 0 && _wcsicmp(name, L"edit") == 0;
    };
    if (!edit(window) && !edit(window = window != nullptr ? GetWindow(window, GW_CHILD) : nullptr))
        return FALSE;
    new WordBreakEdit(window);
    return TRUE;
}

// SetSubjectTruncatedText: 'name' put into 'format' (%s) and shortened in its middle so that the whole fits the control
inline void SetSubject(HWND window, const std::wstring& format, const std::wstring& name, bool doubleAmpersands)
{
    const size_t at = format.find(L"%s");
    std::wstring text = format;
    if (at != std::wstring::npos)
    {
        text.replace(at, 2, name);
        RECT r;
        SIZE whole = {}, dots = {};
        GetClientRect(window, &r);
        const HDC dc = GetDC(window);
        const HGDIOBJ old = SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(window, WM_GETFONT, 0, 0)));
        std::vector<int> widths(text.size() + 1);
        GetTextExtentExPointW(dc, text.c_str(), static_cast<int>(text.size()), 0, nullptr, widths.data(), &whole);
        GetTextExtentPoint32W(dc, L"...", 3, &dots);
        SelectObject(dc, old);
        ReleaseDC(window, dc);
        text = StaticTextInsertionEllipsis(text, static_cast<int>(at), static_cast<int>(name.size()), widths.data(), whole.cx, r.right, dots.cx);
    }
    if (doubleAmpersands)
        for (size_t i = text.find(L'&'); i != std::wstring::npos; i = text.find(L'&', i + 2))
            text.insert(i, 1, L'&');
    SetWindowTextW(window, text.c_str());
}

// The safe wait window: on a thread of its own, so that it shows and can be closed while the caller works. One at a time;
// only the thread that opened it changes it
class SafeWait
{
public:
    static SafeWait& Instance()
    {
        static SafeWait wait;
        return wait;
    }
    void Open(const std::wstring& text, const std::wstring& caption, int delay, bool closeButton, HWND over)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (shown_)
            return;
        closePressed_ = false;
        owner_ = GetCurrentThreadId();
        shown_ = std::make_shared<Window>();
        shown_->text = text;
        shown_->caption = caption;
        shown_->delay = std::max(0, delay);
        shown_->closeButton = closeButton;
        shown_->over = over;
        shown_->pressed = &closePressed_;
        shown_->ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        std::thread([window = shown_] { Run(*window); }).detach();
        WaitForSingleObject(shown_->ready, INFINITE); // its message queue is there: what follows reaches it
    }
    void Close()
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (!Mine())
            return;
        PostThreadMessageW(shown_->thread, WM_QUIT, 0, 0);
        shown_.reset();
    }
    void Show(bool show)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (Mine())
            PostThreadMessageW(shown_->thread, ShowMessage, show, 0);
    }
    void SetText(const std::wstring& text)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (!Mine())
            return;
        {
            const std::lock_guard<std::mutex> window(shown_->guard);
            shown_->text = text;
        }
        PostThreadMessageW(shown_->thread, TextMessage, 0, 0);
    }
    bool ClosePressed() const { return closePressed_; }

private:
    static constexpr UINT ShowMessage = WM_APP + 1, TextMessage = WM_APP + 2;
    static constexpr UINT_PTR DelayTimer = 1;
    struct Window
    {
        std::mutex guard; // of 'text'
        std::wstring text, caption;
        int delay = 0;
        bool closeButton = false;
        HWND over = nullptr;
        std::atomic<bool>* pressed = nullptr;
        HANDLE ready = nullptr;
        DWORD thread = 0;
        HWND window = nullptr;
        HFONT font = nullptr;
        WaitWindowLayout layout;
        ~Window()
        {
            if (ready != nullptr)
                CloseHandle(ready);
        }
    };
    bool Mine() const { return shown_ != nullptr && owner_ == GetCurrentThreadId(); }

    static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        switch (self != nullptr ? message : WM_NULL)
        {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_CLOSE:
            *self->pressed = true;
            return 0;
        case WM_TIMER:
            KillTimer(window, DelayTimer);
            ShowWindow(window, SW_SHOWNOACTIVATE);
            return 0;
        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            const HDC dc = BeginPaint(window, &ps);
            const HGDIOBJ old = SelectObject(dc, self->font);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
            const WaitWindowLayout& l = self->layout;
            RECT r = {l.textLeft, l.textTop, l.textLeft + l.text.cx, l.textTop + l.text.cy};
            const std::lock_guard<std::mutex> lock(self->guard);
            DrawTextW(dc, self->text.c_str(), static_cast<int>(self->text.size()), &r, DT_LEFT | DT_NOPREFIX | (l.wrap ? DT_WORDBREAK : 0));
            SelectObject(dc, old);
            EndPaint(window, &ps);
            return 0;
        }
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }
    static void Place(Window& self)
    {
        MONITORINFO monitor = {sizeof(monitor)};
        GetMonitorInfoW(MonitorFromWindow(self.over, MONITOR_DEFAULTTOPRIMARY), &monitor);
        const RECT work = monitor.rcWork;
        const HDC dc = GetDC(self.window);
        const HGDIOBJ old = SelectObject(dc, self.font);
        {
            const std::lock_guard<std::mutex> lock(self.guard);
            const auto measure = [&](int width, UINT flags) {
                RECT r = {0, 0, width, 0};
                DrawTextW(dc, self.text.c_str(), static_cast<int>(self.text.size()), &r, DT_CALCRECT | DT_LEFT | DT_NOPREFIX | flags);
                return WaitWindowSize{r.right, r.bottom};
            };
            self.layout = WaitWindowLayoutFor(measure(0, 0), work.right - work.left, [&](int width) { return measure(width, DT_WORDBREAK); });
        }
        SelectObject(dc, old);
        ReleaseDC(self.window, dc);
        RECT r = {0, 0, self.layout.clientWidth, self.layout.clientHeight}, over = work;
        AdjustWindowRectEx(&r, static_cast<DWORD>(GetWindowLongPtrW(self.window, GWL_STYLE)), FALSE,
                           static_cast<DWORD>(GetWindowLongPtrW(self.window, GWL_EXSTYLE)));
        if (self.over != nullptr && !IsIconic(self.over))
            GetWindowRect(self.over, &over);
        const LONG width = r.right - r.left, height = r.bottom - r.top;
        const LONG x = std::max(work.left, std::min<LONG>(work.right - width, (over.left + over.right - width) / 2));
        const LONG y = std::max(work.top, std::min<LONG>(work.bottom - height, (over.top + over.bottom - height) / 2));
        SetWindowPos(self.window, HWND_TOP, x, y, width, height, SWP_NOACTIVATE);
        InvalidateRect(self.window, nullptr, TRUE);
    }
    static void Run(Window& self)
    {
        MSG message;
        self.thread = GetCurrentThreadId();
        PeekMessageW(&message, nullptr, WM_USER, WM_USER, PM_NOREMOVE); // makes the queue
        static const ATOM type = [] {
            WNDCLASSW c = {};
            c.lpfnWndProc = Procedure;
            c.hInstance = GetModuleHandleW(nullptr);
            c.hCursor = LoadCursorW(nullptr, IDC_WAIT);
            c.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
            c.lpszClassName = L"SallyPluginWait";
            return RegisterClassW(&c);
        }();
        NONCLIENTMETRICSW metrics = {sizeof(metrics)};
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
        self.font = CreateFontIndirectW(&metrics.lfMessageFont);
        self.window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, MAKEINTATOM(type), self.caption.c_str(),
                                      WS_POPUP | WS_CAPTION | (self.closeButton ? WS_SYSMENU : 0), 0, 0, 10, 10, nullptr, nullptr,
                                      GetModuleHandleW(nullptr), nullptr);
        SetWindowLongPtrW(self.window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&self));
        Place(self);
        if (self.delay == 0)
            ShowWindow(self.window, SW_SHOWNOACTIVATE);
        else
            SetTimer(self.window, DelayTimer, static_cast<UINT>(self.delay), nullptr);
        SetEvent(self.ready);
        while (GetMessageW(&message, nullptr, 0, 0) > 0)
        {
            if (message.hwnd == nullptr && message.message == ShowMessage)
            {
                KillTimer(self.window, DelayTimer);
                ShowWindow(self.window, message.wParam != 0 ? SW_SHOWNOACTIVATE : SW_HIDE);
            }
            else if (message.hwnd == nullptr && message.message == TextMessage)
                Place(self);
            DispatchMessageW(&message);
        }
        DestroyWindow(self.window);
        DeleteObject(self.font);
    }

    std::mutex mutex_;
    std::shared_ptr<Window> shown_;
    DWORD owner_ = 0;
    std::atomic<bool> closePressed_{false};
};

// GetFileIcon, GetFileIconFromPIDL: the shell's icon in 16, 32 or 48 pixels; the caller's to destroy
inline HICON ShellIcon(const wchar_t* path, LPCITEMIDLIST pidl, DWORD attributes, int pixels)
{
    SHFILEINFOW info = {};
    const UINT how = SHGFI_SYSICONINDEX | (pidl != nullptr ? SHGFI_PIDL : 0) | (attributes != 0 ? SHGFI_USEFILEATTRIBUTES : 0);
    const auto* what = pidl != nullptr ? reinterpret_cast<const wchar_t*>(pidl) : path;
    if (what == nullptr || SHGetFileInfoW(what, attributes, &info, sizeof(info), how) == 0)
        return nullptr;
    IImageList* list = nullptr;
    HICON icon = nullptr;
    if (SUCCEEDED(SHGetImageList(pixels <= 16 ? SHIL_SMALL : pixels <= 32 ? SHIL_LARGE : SHIL_EXTRALARGE, IID_PPV_ARGS(&list))))
    {
        list->GetIcon(info.iIcon, ILD_TRANSPARENT, &icon);
        list->Release();
    }
    return icon;
}
} // namespace sally::qt::plugincontrols
