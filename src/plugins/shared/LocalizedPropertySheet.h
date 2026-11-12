// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <windows.h>
#include <commctrl.h>
#include <vector>
#include <algorithm>
#include "../../common/DialogFont.h"

namespace sally::ui
{
inline LANGID ProcessDialogLanguage()
{
    ULONG languages = 0, count = 0;
    if (!GetProcessPreferredUILanguages(MUI_LANGUAGE_ID, &languages, nullptr, &count) || !count) return 0;
    for (unsigned attempt = 0; attempt < 3; ++attempt)
    {
        std::vector<wchar_t> text(count);
        if (GetProcessPreferredUILanguages(MUI_LANGUAGE_ID, &languages, text.data(), &count))
        {
            unsigned language = 0;
            for (const auto unit : text)
            {
                if (!unit) return language <= 0xffff ? static_cast<LANGID>(language) : 0;
                const auto digit = unit >= L'0' && unit <= L'9' ? unit - L'0' :
                    unit >= L'A' && unit <= L'F' ? unit - L'A' + 10 :
                    unit >= L'a' && unit <= L'f' ? unit - L'a' + 10 : 16;
                if (digit > 15 || language > 0xfff) return 0;
                language = language * 16 + digit;
            }
            return 0;
        }
        if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || !count) return 0;
    }
    return 0;
}

// The modal PropertySheetW call owns this font through every page, centering
// callback and native teardown. Pages retain their resource fonts and geometry.
// No HWND subclass is needed: WinLib's temporary centering controller may detach
// by restoring GWLP_WNDPROC, independently of native comctl32 subclasses.
inline constexpr UINT PropertySheetLanguageFontMessage = WM_APP + 0x1ab9;
class PropertySheetLanguageFont
{
    struct OwnedFont { HWND Control; HFONT Font = nullptr; };
    std::vector<OwnedFont> Fonts;
    HWND Window = nullptr;
    bool Applying = false;
public:
    PropertySheetLanguageFont() = default;
    PropertySheetLanguageFont(const PropertySheetLanguageFont&) = delete;
    PropertySheetLanguageFont& operator=(const PropertySheetLanguageFont&) = delete;
    ~PropertySheetLanguageFont() { for (const auto& font : Fonts) if (font.Font) DeleteObject(font.Font); }
    bool Apply(HWND sheet, LANGID language = 0) noexcept
    {
        if (Applying || !sheet || (Window && Window != sheet) ||
            GetWindowThreadProcessId(sheet, nullptr) != GetCurrentThreadId()) return false;
        Applying = true;
        struct Reset { bool& Value; ~Reset() { Value = false; } } reset{Applying};
        try
        {
            if (!language) language = ProcessDialogLanguage();
            if (language != 0x0804 && language != 0x0412) return false;
            Window = sheet;
            bool applied = false;
            // Dialog roots may not retain WM_GETFONT. Use each visible control's
            // own font so custom faces and independently chosen metrics survive.
            for (auto child = GetWindow(sheet, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
            {
                const auto id = GetDlgCtrlID(child);
                if (id != 0x3020 && id != IDOK && id != IDCANCEL && id != 0x3021 && id != IDHELP) continue;
                auto source = reinterpret_cast<HFONT>(SendMessageW(child, WM_GETFONT, 0, 0));
                if (!source) source = reinterpret_cast<HFONT>(SendMessageW(sheet, WM_GETFONT, 0, 0));
                if (!source) source = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
                LOGFONTW original{};
                if (GetObjectW(source, sizeof(original), &original) != sizeof(original)) continue;
                bool defaultFace = false;
                for (const auto face : {L"MS Shell Dlg", L"MS Shell Dlg 2", L"Segoe UI", L"Tahoma",
                    L"Microsoft Sans Serif", L"Microsoft YaHei UI", L"Malgun Gothic"})
                    if (_wcsicmp(original.lfFaceName, face) == 0) defaultFace = true;
                if (!defaultFace) continue;
                const auto requested = Sally::Appearance::LocalizedDialogFont(original, language);
                auto owner = std::find_if(Fonts.begin(), Fonts.end(), [&](const OwnedFont& font) { return font.Control == child; });
                if (owner != Fonts.end() && source == owner->Font &&
                    original.lfCharSet == requested.lfCharSet && _wcsicmp(original.lfFaceName, requested.lfFaceName) == 0)
                { applied = true; continue; }
                if (owner == Fonts.end()) { Fonts.push_back({child}); owner = Fonts.end() - 1; }
                const auto replacement = CreateFontIndirectW(&requested);
                if (!replacement) continue;
                const auto retired = owner->Font;
                owner->Font = replacement;
                SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(replacement), FALSE);
                if (retired) DeleteObject(retired);
                applied = true;
            }
            return applied;
        }
        catch (...) { return false; }
    }
};
} // namespace sally::ui
