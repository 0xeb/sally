// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtActionKeys.h"
#include "../platform/QtPluginHost.h"
#include "common/SalHotKeys.h"
#include "common/commands/TextChordPolicy.h"
#include "plugins/shared/actions/DialogKeyPolicy.h"
#include <QKeySequence>

namespace sally::qt
{
    using namespace commands;
    namespace
    {
        unsigned HotKey(Chord c)
        {
            return c.Key | ((c.Modifiers & Shift ? 1u : 0u) | (c.Modifiers & Control ? 2u : 0u) |
                            (c.Modifiers & Alt ? 4u : 0u) | (c.Modifiers & Extended ? 8u : 0u))
                               << 8;
        }
    }

    Chord QtActionChord(const QKeyEvent& event)
    {
        const auto mods = event.modifiers();
        if (mods & (Qt::MetaModifier | Qt::GroupSwitchModifier))
            return {};
        unsigned vk = 0;
        bool ext = false;
        const int key = event.key();
        if (key == Qt::Key_Shift || key == Qt::Key_Control || key == Qt::Key_Alt || key == Qt::Key_AltGr ||
            key == Qt::Key_Meta || key == Qt::Key_unknown)
            return {};
#ifdef _WIN32
        vk = event.nativeVirtualKey();
        ext = (event.nativeScanCode() & 0x100u) != 0;
#endif
        if (!vk)
        {
            if (key >= Qt::Key_A && key <= Qt::Key_Z)
                vk = key;
            else if (key >= Qt::Key_0 && key <= Qt::Key_9)
                vk = (mods & Qt::KeypadModifier ? 0x60 : '0') + key - Qt::Key_0;
            else if (key >= Qt::Key_F1 && key <= Qt::Key_F24)
                vk = 0x70 + key - Qt::Key_F1;
            else
            {
                const std::pair<int, unsigned> keys[] = {{Qt::Key_Backspace, 8}, {Qt::Key_Tab, 9}, {Qt::Key_Backtab, 9}, {Qt::Key_Return, 13}, {Qt::Key_Enter, 13}, {Qt::Key_Escape, 27}, {Qt::Key_Space, 32}, {Qt::Key_PageUp, 33}, {Qt::Key_PageDown, 34}, {Qt::Key_End, 35}, {Qt::Key_Home, 36}, {Qt::Key_Left, 37}, {Qt::Key_Up, 38}, {Qt::Key_Right, 39}, {Qt::Key_Down, 40}, {Qt::Key_Insert, 45}, {Qt::Key_Delete, 46}, {Qt::Key_Comma, 0xbc}, {Qt::Key_Period, 0xbe}, {Qt::Key_Semicolon, 0xba}, {Qt::Key_QuoteLeft, 0xc0}, {Qt::Key_BracketLeft, 0xdb}, {Qt::Key_Backslash, 0xdc}, {Qt::Key_BracketRight, 0xdd}, {Qt::Key_Apostrophe, 0xde}, {Qt::Key_Slash, mods & Qt::KeypadModifier ? 0x6fu : 0xbfu}, {Qt::Key_Asterisk, 0x6a}, {Qt::Key_Equal, 0xbb}, {Qt::Key_Plus, mods & Qt::KeypadModifier ? 0x6bu : 0xbbu}, {Qt::Key_Minus, mods & Qt::KeypadModifier ? 0x6du : 0xbdu}};
                for (const auto& pair : keys)
                    if (pair.first == key)
                    {
                        vk = pair.second;
                        break;
                    }
                ext = key == Qt::Key_Enter || ((vk >= 33 && vk <= 46) && !(mods & Qt::KeypadModifier));
            }
        }
        if (!vk || vk > 255)
            return {};
        return {static_cast<uint16_t>(vk), static_cast<uint16_t>((mods & Qt::ControlModifier ? Control : 0) |
                                                                 (mods & Qt::AltModifier ? Alt : 0) | (mods & Qt::ShiftModifier ? Shift : 0) | (ext ? Extended : 0))};
    }

    unsigned QtSignKey(int key)
    {
        switch (key)
        {
        case Qt::Key_ParenRight: return '0';
        case Qt::Key_Exclam: return '1';
        case Qt::Key_At: return '2';
        case Qt::Key_NumberSign: return '3';
        case Qt::Key_Dollar: return '4';
        case Qt::Key_Percent: return '5';
        case Qt::Key_AsciiCircum: return '6';
        case Qt::Key_Ampersand: return '7';
        case Qt::Key_Asterisk: return '8';
        case Qt::Key_ParenLeft: return '9';
        case Qt::Key_Semicolon:
        case Qt::Key_Colon: return 0xBA;
        case Qt::Key_Plus:
        case Qt::Key_Equal: return 0xBB;
        case Qt::Key_Comma:
        case Qt::Key_Less: return 0xBC;
        case Qt::Key_Minus:
        case Qt::Key_Underscore: return 0xBD;
        case Qt::Key_Period:
        case Qt::Key_Greater: return 0xBE;
        case Qt::Key_Slash:
        case Qt::Key_Question: return 0xBF;
        case Qt::Key_QuoteLeft:
        case Qt::Key_AsciiTilde: return 0xC0;
        case Qt::Key_BracketLeft:
        case Qt::Key_BraceLeft: return 0xDB;
        case Qt::Key_Backslash:
        case Qt::Key_Bar: return 0xDC;
        case Qt::Key_BracketRight:
        case Qt::Key_BraceRight: return 0xDD;
        case Qt::Key_Apostrophe:
        case Qt::Key_QuoteDbl: return 0xDE;
        default: return 0;
        }
    }

    uint16_t QtLegacyHotKey(Chord key) { return static_cast<uint16_t>(HotKey(key)); }

    std::wstring QtActionChordText(Chord key)
    {
#ifdef _WIN32
        if (!key.Valid())
            return {};
        const auto name = [](unsigned vk, bool extended)
        {
            wchar_t buffer[96]{};
            const LONG scan = static_cast<LONG>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC) << 16) | (extended || AlwaysExtended(vk) ? 1L << 24 : 0);
            int n = GetKeyNameTextW(scan, buffer, static_cast<int>(std::size(buffer)));
            return std::wstring(buffer, static_cast<size_t>(std::max(n, 0)));
        };
        std::wstring result;
        if (key.Modifiers & Control)
            result += name(VK_CONTROL, false) + L"+";
        if (key.Modifiers & Shift)
            result += name(VK_SHIFT, false) + L"+";
        if (key.Modifiers & Alt)
            result += name(VK_MENU, false) + L"+";
        auto base = name(key.Key, key.Modifiers & Extended);
        return result + (base.empty() ? L"VK " + std::to_wstring(key.Key) : base);
#else
        if (!key.Valid())
            return {};
        int qt = 0;
        Qt::KeyboardModifiers modifiers;
        if (key.Modifiers & Control)
            modifiers |= Qt::ControlModifier;
        if (key.Modifiers & Shift)
            modifiers |= Qt::ShiftModifier;
        if (key.Modifiers & Alt)
            modifiers |= Qt::AltModifier;
        if (key.Key >= 0x70 && key.Key <= 0x87)
            qt = Qt::Key_F1 + key.Key - 0x70;
        else if (key.Key >= 0x60 && key.Key <= 0x69)
        {
            qt = Qt::Key_0 + key.Key - 0x60;
            modifiers |= Qt::KeypadModifier;
        }
        else if ((key.Key >= 'A' && key.Key <= 'Z') || (key.Key >= '0' && key.Key <= '9'))
            qt = key.Key;
        else
        {
            const std::pair<unsigned, int> keys[] = {{8, Qt::Key_Backspace}, {9, Qt::Key_Tab}, {13, key.Modifiers & Extended ? Qt::Key_Enter : Qt::Key_Return}, {27, Qt::Key_Escape}, {32, Qt::Key_Space}, {33, Qt::Key_PageUp}, {34, Qt::Key_PageDown}, {35, Qt::Key_End}, {36, Qt::Key_Home}, {37, Qt::Key_Left}, {38, Qt::Key_Up}, {39, Qt::Key_Right}, {40, Qt::Key_Down}, {45, Qt::Key_Insert}, {46, Qt::Key_Delete}, {0x6a, Qt::Key_Asterisk}, {0x6b, Qt::Key_Plus}, {0x6d, Qt::Key_Minus}, {0x6e, Qt::Key_Period}, {0x6f, Qt::Key_Slash}, {0xba, Qt::Key_Semicolon}, {0xbb, Qt::Key_Equal}, {0xbc, Qt::Key_Comma}, {0xbd, Qt::Key_Minus}, {0xbe, Qt::Key_Period}, {0xbf, Qt::Key_Slash}, {0xc0, Qt::Key_QuoteLeft}, {0xdb, Qt::Key_BracketLeft}, {0xdc, Qt::Key_Backslash}, {0xdd, Qt::Key_BracketRight}, {0xde, Qt::Key_Apostrophe}, {0x5d, Qt::Key_Menu}};
            for (const auto& pair : keys)
                if (pair.first == key.Key)
                {
                    qt = pair.second;
                    break;
                }
            if ((key.Key >= 0x6a && key.Key <= 0x6f) || ((key.Key >= 33 && key.Key <= 46) && !(key.Modifiers & Extended)))
                modifiers |= Qt::KeypadModifier;
        }
        if (!qt)
            return L"VK " + std::to_wstring(key.Key);
#if defined(Q_OS_LINUX)
        std::wstring result;
        if (key.Modifiers & Control)
            result += L"Control+";
        if (key.Modifiers & Shift)
            result += L"Shift+";
        if (key.Modifiers & Alt)
            result += L"Alt+";
        if (modifiers & Qt::KeypadModifier)
            result += L"KP_";
        switch (key.Key)
        {
        case VK_INSERT:
            return result + L"Insert";
        case VK_DELETE:
            return result + L"Delete";
        case VK_PRIOR:
            return result + L"Prior";
        case VK_NEXT:
            return result + L"Next";
        case VK_MULTIPLY:
            return result + L"Multiply";
        case VK_ADD:
            return result + L"Add";
        case VK_SUBTRACT:
            return result + L"Subtract";
        case VK_DIVIDE:
            return result + L"Divide";
        case 0x6e:
            return result + L"Decimal";
        case VK_RETURN:
            return result + ((key.Modifiers & Extended) ? L"KP_Enter" : L"Return");
        default:
            return result + QKeySequence(static_cast<Qt::Key>(qt)).toString(QKeySequence::NativeText).toStdWString();
        }
#elif defined(Q_OS_MACOS)
        std::wstring result;
        if (key.Modifiers & Control)
            result += L"Ctrl+";
        if (key.Modifiers & Shift)
            result += L"Shift+";
        if (key.Modifiers & Alt)
            result += L"Alt+";
        if (modifiers & Qt::KeypadModifier)
            result += L"Num ";
        switch (key.Key)
        {
        case VK_INSERT:
            return result + L"Insert";
        case VK_DELETE:
            return result + L"Delete";
        case VK_PRIOR:
            return result + L"PageUp";
        case VK_NEXT:
            return result + L"PageDown";
        case VK_MULTIPLY:
            return result + L"*";
        case VK_ADD:
            return result + L"+";
        case VK_SUBTRACT:
            return result + L"-";
        case VK_DIVIDE:
            return result + L"/";
        case 0x6e:
            return result + L".";
        case VK_RETURN:
            return result + L"Enter";
        default:
            return result + QKeySequence(static_cast<Qt::Key>(qt)).toString(QKeySequence::PortableText).toStdWString();
        }
#else
        return QKeySequence(QKeyCombination(modifiers, static_cast<Qt::Key>(qt))).toString(QKeySequence::NativeText).toStdWString();
#endif
#endif
    }

    bool QtActionReserved(const CommandCatalog& catalog, const BindingMap& preset, const Binding& binding)
    {
        const auto key = binding.Key;
        const unsigned mods = key.Modifiers & ~Extended;
        if (!key.Valid() || key.Key == 9 || key.Key == 27 || (key.Key == 0x73 && (mods & Alt)))
            return true;
        if (binding.Context == L"core.viewer.find" || binding.Context == L"core.viewer.offset")
            return plugin_actions::ProtectedDialogKey(key.Key, mods & Control, mods & Shift, mods & Alt, false, false, false);
        if (binding.Context != L"core.find.results" && binding.Context.rfind(L"core.find.", 0) == 0)
        {
            const bool list = binding.Context == L"core.find.settings.list" || binding.Context == L"core.find.ignore-list.list";
            const bool listKey = list && (key.Key == VK_INSERT || key.Key == VK_DELETE || key.Key == VK_F2 ||
                                          ((mods & Alt) && (key.Key == VK_UP || key.Key == VK_DOWN)));
            return !listKey && !(key.Key == VK_F1 && !mods) &&
                   plugin_actions::ProtectedDialogKey(key.Key, mods & Control, mods & Shift, mods & Alt, false, false, false);
        }
        if (catalog.Graph().IsWithin(binding.Context, L"core.viewer") &&
            ((key.Key >= VK_PRIOR && key.Key <= VK_DOWN) || key.Key == VK_APPS ||
             (key.Key == VK_F10 && (mods & Shift))))
            return true;
        if (catalog.Graph().IsWithin(binding.Context, L"core.main.edit") &&
            TextOwnsChord(key, binding.Context == L"core.main.command-line"))
            return true;
        if (!IsSallyHotKey(static_cast<uint16_t>(HotKey(key))))
            return false;
        auto overlaps = [&](const BindingList& list)
        {
            return std::any_of(list.begin(), list.end(), [&](const Binding& b)
                               { return b.Key == key && catalog.Graph().Overlaps(binding.Context, b.Context); });
        };
        for (const auto& [id, action] : catalog.All())
            if (overlaps(action.Defaults))
                return false;
        for (const auto& [id, aliases] : preset)
            if (overlaps(aliases))
                return false;
        return true;
    }
}
