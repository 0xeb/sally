// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtShellMenuWin.h"

#include "common/ShellVerbPolicy.h"
#include "common/Win32ShellBackgroundMenu.h"
#include "common/Win32ShellContextMenu.h"

#include <windows.h>
#include <shlobj.h>

#include <algorithm>

namespace sally::qt
{
    struct QtShellMenu::State
    {
        HWND owner = nullptr;
        HMENU menu = nullptr;                // the whole menu shown
        IContextMenu2* context = nullptr;    // the items' or the folder's menu (commands below 5000)
        sally::shell::BackgroundMenu second; // the background menu or the one New belongs to (from 5000)
        HMENU newSubmenu = nullptr;
        unsigned secondFirst = QtShellMenuBackgroundFirst; // the background or New menu's first command
        bool menuInSecond = false;                         // 'menu' is New inside the background menu

        ~State()
        {
            if (context != nullptr)
                context->Release();
            // the New submenu is a child of 'menu' (the folder's) or of the background menu shown: destroyed with it
            if (menu != nullptr && menu != second.GetMenu() && !menuInSecond)
                DestroyMenu(menu);
        }

        IContextMenu2* ContextFor(unsigned command) const
        {
            return context != nullptr && command < secondFirst ? context : second.GetInterface();
        }

        // CFilesWindow's WM_INITMENUPOPUP, WM_MEASUREITEM, WM_DRAWITEM (files_window_navigation.cpp): to the items' or
        // folder's menu and to the background or New menu alike, each owner answering its own rows
        LRESULT Message(UINT message, WPARAM wParam, LPARAM lParam) const
        {
            LRESULT result = 0, other = 0;
            if (context != nullptr)
                sally::shell::GuardedMenuMessage(context, message, wParam, lParam, &result);
            if (second.GetInterface() != nullptr)
                sally::shell::GuardedMenuMessage(second.GetInterface(), message, wParam, lParam, &other);
            return result != 0 ? result : other;
        }
    };

    namespace
    {
        HRESULT QueryVerb(IContextMenu2* menu, UINT command, std::wstring& verb)
        {
            return sally::shell::ContextMenuVerb(menu, command, verb);
        }

        HRESULT InitializeSubmenu(IContextMenu2* menu, HMENU child, UINT position)
        {
            return sally::shell::GuardedMenuMessage(menu, WM_INITMENUPOPUP, reinterpret_cast<WPARAM>(child), MAKELPARAM(position, FALSE),
                                                    nullptr);
        }

        std::wstring ItemText(HMENU menu, int position)
        {
            MENUITEMINFOW info{};
            info.cbSize = sizeof(info);
            info.fMask = MIIM_STRING;
            if (!GetMenuItemInfoW(menu, position, TRUE, &info) || info.cch == 0)
                return {};
            std::wstring text(info.cch + 1, L'\0');
            info.dwTypeData = text.data();
            info.cch = static_cast<UINT>(text.size());
            if (!GetMenuItemInfoW(menu, position, TRUE, &info))
                return {};
            text.resize(wcsnlen(text.c_str(), text.size()));
            return text;
        }

        // a 32-bit bitmap's pixels, top row first (premultiplied, as AlphaBlend takes them)
        bool BitmapPixels(HBITMAP bitmap, std::vector<std::uint32_t>& pixels, int& width, int& height)
        {
            BITMAP info{};
            if (!GetObjectW(bitmap, sizeof(info), &info) || info.bmWidth <= 0 || info.bmHeight == 0)
                return false;
            width = info.bmWidth;
            height = info.bmHeight < 0 ? -info.bmHeight : info.bmHeight;
            BITMAPINFO bi{};
            bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
            bi.bmiHeader.biWidth = width;
            bi.bmiHeader.biHeight = -height;
            bi.bmiHeader.biPlanes = 1;
            bi.bmiHeader.biBitCount = 32;
            bi.bmiHeader.biCompression = BI_RGB;
            pixels.assign(static_cast<size_t>(width) * height, 0);
            HDC dc = GetDC(nullptr);
            const int lines = GetDIBits(dc, bitmap, 0, static_cast<UINT>(height), pixels.data(), &bi, DIB_RGB_COLORS);
            ReleaseDC(nullptr, dc);
            if (lines != height)
                return false;
            if (info.bmBitsPixel != 32) // no alpha of its own: opaque
                for (std::uint32_t& px : pixels)
                    px |= 0xFF000000u;
            return true;
        }

        // the shell paints into a DIB holding the row as it stands (CMenuPopup's DrawItem: the menu font, the colours, a
        // transparent background)
        void DrawInto(const QtShellMenu::State& state, HMENU menu, UINT id, ULONG_PTR data, UINT itemState,
                      std::vector<std::uint32_t>& pixels, int pixelsWidth, const QtMenuPopupRow::DrawRequest& request)
        {
            const int height = request.height;
            BITMAPINFO bi{};
            bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
            bi.bmiHeader.biWidth = pixelsWidth;
            bi.bmiHeader.biHeight = -height;
            bi.bmiHeader.biPlanes = 1;
            bi.bmiHeader.biBitCount = 32;
            bi.bmiHeader.biCompression = BI_RGB;
            void* bits = nullptr;
            HBITMAP dib = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
            if (dib == nullptr || bits == nullptr)
                return;
            std::copy(pixels.begin(), pixels.end(), static_cast<std::uint32_t*>(bits));
            HDC dc = CreateCompatibleDC(nullptr);
            HGDIOBJ oldBitmap = SelectObject(dc, dib);
            HFONT font = CreateFontW(-request.font.pixelSize, 0, 0, 0, request.font.weight, request.font.italic, FALSE, FALSE, DEFAULT_CHARSET,
                                     OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, request.font.face.c_str());
            HGDIOBJ oldFont = SelectObject(dc, font);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(request.text.R, request.text.G, request.text.B));
            SetBkColor(dc, RGB(request.background.R, request.background.G, request.background.B));
            DRAWITEMSTRUCT dis{};
            dis.CtlType = ODT_MENU;
            dis.itemID = id;
            dis.itemAction = ODA_DRAWENTIRE;
            dis.itemState = itemState | (request.selected ? ODS_SELECTED : 0);
            dis.hwndItem = reinterpret_cast<HWND>(menu);
            dis.hDC = dc;
            dis.rcItem = {request.x, 0, request.x + request.width, height};
            dis.itemData = data;
            state.Message(WM_DRAWITEM, 0, reinterpret_cast<LPARAM>(&dis));
            GdiFlush();
            const auto* drawn = static_cast<const std::uint32_t*>(bits);
            std::copy(drawn, drawn + pixels.size(), pixels.begin());
            SelectObject(dc, oldFont);
            DeleteObject(font);
            SelectObject(dc, oldBitmap);
            DeleteDC(dc);
            DeleteObject(dib);
        }

        void WaitForSubmenuToSettle(HMENU menu);

        std::vector<QtMenuPopupRow> Convert(const std::shared_ptr<QtShellMenu>& self, const QtShellMenu::State& state, HMENU menu)
        {
            std::vector<QtMenuPopupRow> rows;
            const int count = GetMenuItemCount(menu);
            for (int i = 0; i < count; i++)
            {
                MENUITEMINFOW info{};
                info.cbSize = sizeof(info);
                info.fMask = MIIM_FTYPE | MIIM_STATE | MIIM_ID | MIIM_SUBMENU | MIIM_BITMAP | MIIM_DATA;
                if (!GetMenuItemInfoW(menu, i, TRUE, &info))
                    continue;
                QtMenuPopupRow row;
                if (info.fType & MFT_SEPARATOR)
                {
                    row.separator = true;
                    rows.push_back(std::move(row));
                    continue;
                }
                row.id = info.wID;
                row.text = ItemText(menu, i);
                row.unavailable = (info.fState & (MFS_GRAYED | MFS_DISABLED)) != 0;
                row.checked = (info.fState & MFS_CHECKED) != 0;
                row.radio = (info.fType & MFT_RADIOCHECK) != 0;
                row.isDefault = (info.fState & MFS_DEFAULT) != 0;
                const UINT itemState = (row.checked ? ODS_CHECKED : 0) | (row.unavailable ? ODS_GRAYED : 0) | (row.isDefault ? ODS_DEFAULT : 0);
                row.ownerDrawn = (info.fType & MFT_OWNERDRAW) != 0;
                row.callbackIcon = !row.ownerDrawn && info.hbmpItem == HBMMENU_CALLBACK;
                if (row.ownerDrawn || row.callbackIcon)
                {
                    const UINT id = info.wID;
                    const ULONG_PTR data = info.dwItemData;
                    row.measure = [self, &state, id, data](int& width, int& height)
                    {
                        MEASUREITEMSTRUCT mis{};
                        mis.CtlType = ODT_MENU;
                        mis.itemID = id;
                        mis.itemWidth = static_cast<UINT>(width);
                        mis.itemHeight = static_cast<UINT>(height);
                        mis.itemData = data;
                        state.Message(WM_MEASUREITEM, 0, reinterpret_cast<LPARAM>(&mis));
                        width = static_cast<int>(mis.itemWidth);
                        height = static_cast<int>(mis.itemHeight);
                    };
                    row.draw = [self, &state, menu, id, data, itemState](std::vector<std::uint32_t>& pixels, int pixelsWidth,
                                                                         const QtMenuPopupRow::DrawRequest& request)
                    {
                        DrawInto(state, menu, id, data, itemState, pixels, pixelsWidth, request);
                    };
                }
                else if (info.hbmpItem != nullptr && reinterpret_cast<UINT_PTR>(info.hbmpItem) > reinterpret_cast<UINT_PTR>(HBMMENU_POPUP_MINIMIZE))
                    BitmapPixels(info.hbmpItem, row.bitmap, row.bitmapWidth, row.bitmapHeight); // DrawCheckBitmapVista
                if (info.hSubMenu != nullptr)
                {
                    row.submenu = true;
                    const HMENU child = info.hSubMenu;
                    const UINT position = static_cast<UINT>(i);
                    // CMenuPopup sends WM_INITMENUPOPUP as the submenu opens: the shell fills it then
                    row.fill = [self, &state, child, position]
                    {
                        state.Message(WM_INITMENUPOPUP, reinterpret_cast<WPARAM>(child), MAKELPARAM(position, FALSE));
                        WaitForSubmenuToSettle(child);
                        return Convert(self, state, child);
                    };
                }
                rows.push_back(std::move(row));
            }
            return rows;
        }

        // CMenuPopup's WaitForWindowsSubmenuToSettle: a shell submenu (Send To, New, an extension's) is filled after
        // WM_INITMENUPOPUP as the shell posts its items back; the posted messages go through until the count has been
        // steady for a moment, never longer than a bound
        void WaitForSubmenuToSettle(HMENU menu)
        {
            const ULONGLONG quietMs = 150, maxMs = 600, start = GetTickCount64();
            ULONGLONG lastChange = start;
            int count = GetMenuItemCount(menu);
            for (;;)
            {
                const ULONGLONG now = GetTickCount64();
                if (now - start >= maxMs || (count > 0 && now - lastChange >= quietMs))
                    break;
                MSG msg;
                while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE | PM_QS_POSTMESSAGE | PM_QS_SENDMESSAGE))
                {
                    if (msg.message == WM_QUIT)
                    {
                        PostQuitMessage(static_cast<int>(msg.wParam)); // left for the application's loop
                        return;
                    }
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
                MsgWaitForMultipleObjects(0, nullptr, FALSE, 10, QS_POSTMESSAGE | QS_SENDMESSAGE);
                const int current = GetMenuItemCount(menu);
                if (current < 0)
                    break; // the menu went away
                if (current != count)
                {
                    count = current;
                    lastChange = GetTickCount64();
                }
            }
        }

        bool HasSeparatorAt(HMENU menu, int position)
        {
            MENUITEMINFOW info{};
            info.cbSize = sizeof(info);
            info.fMask = MIIM_FTYPE;
            return GetMenuItemInfoW(menu, position, TRUE, &info) && (info.fType & MFT_SEPARATOR);
        }

        void InsertSeparator(HMENU menu, int position)
        {
            MENUITEMINFOW info{};
            info.cbSize = sizeof(info);
            info.fMask = MIIM_FTYPE;
            info.fType = MFT_SEPARATOR;
            InsertMenuItemW(menu, static_cast<UINT>(position), TRUE, &info);
        }

        void InsertCommand(HMENU menu, int position, UINT id, const std::wstring& text, bool enabled)
        {
            std::wstring label = text;
            MENUITEMINFOW info{};
            info.cbSize = sizeof(info);
            info.fMask = MIIM_STATE | MIIM_ID | MIIM_FTYPE | MIIM_STRING;
            info.fType = MFT_STRING;
            info.fState = enabled ? MFS_ENABLED : MFS_DISABLED;
            info.wID = id;
            info.dwTypeData = label.data();
            InsertMenuItemW(menu, static_cast<UINT>(position), TRUE, &info);
        }
    } // namespace

    QtShellMenu::QtShellMenu() : state_(std::make_unique<State>()) {}

    QtShellMenu::~QtShellMenu() = default;

    std::shared_ptr<QtShellMenu> QtShellMenu::Build(std::uintptr_t owner, const QtShellMenuRequest& request)
    {
        std::shared_ptr<QtShellMenu> self(new QtShellMenu());
        State& s = *self->state_;
        s.owner = reinterpret_cast<HWND>(owner);
        UINT flags = CMF_NORMAL | CMF_EXPLORE;
        if (request.extended)
            flags |= CMF_EXTENDEDVERBS;
        if (request.kind == QtShellMenuKind::Items && request.names.size() <= 1)
            flags |= CMF_CANRENAME;
        if (request.kind == QtShellMenuKind::New)
        {
            // GetNewOrBackgroundMenuW(..., FALSE): the background menu's New submenu, the commands in the range given
            IShellFolder* folder = sally::shell::BindFolderW(request.folder.c_str());
            if (folder == nullptr)
                return nullptr;
            sally::shell::BackgroundMenuDiagnostics diagnostics;
            const HRESULT built = sally::shell::BuildBackgroundMenu(s.owner, folder, request.newFirst, request.newLast, flags, s.second, diagnostics,
                                                                    sally::shell::GuardedQueryContextMenu);
            folder->Release();
            if (FAILED(built))
                return nullptr;
            sally::shell::RemoveUselessSeparators(s.second.GetMenu());
            s.newSubmenu = sally::shell::FindNewSubmenu(s.second.GetMenu(), s.second.GetInterface(), request.newFirst, request.newLast, QueryVerb);
            if (s.newSubmenu == nullptr)
                return nullptr;
            s.secondFirst = request.newFirst;
            s.menu = s.newSubmenu;
            s.menuInSecond = true;
            return self;
        }
        s.context = request.kind == QtShellMenuKind::Network ? sally::shell::NetworkContextMenu(s.owner, request.names)
                    : request.kind == QtShellMenuKind::Items ? sally::shell::ItemsContextMenu(s.owner, request.folder.c_str(), request.names, nullptr)
                                                           : sally::shell::FolderContextMenu(s.owner, request.folder.c_str());
        if (s.context == nullptr)
            return nullptr;
        s.menu = CreatePopupMenu();
        if (s.menu == nullptr)
            return nullptr;
        // TortoiseHg keeps one map of its commands, the later query's (shellsup.cpp's note): the background menu is
        // queried after the folder's own (only Explore and Open are taken from that one), New alone before it
        if (request.kind != QtShellMenuKind::Folder)
            sally::shell::GuardedQueryContextMenu(s.context, s.menu, 0, QtShellMenuBackgroundFirst - 1, flags);
        if (request.kind != QtShellMenuKind::Items && request.kind != QtShellMenuKind::Network && !request.withoutNew)
        {
            IShellFolder* folder = sally::shell::BindFolderW(request.folder.c_str());
            if (folder != nullptr)
            {
                sally::shell::BackgroundMenuDiagnostics diagnostics;
                if (SUCCEEDED(sally::shell::BuildBackgroundMenu(s.owner, folder, QtShellMenuBackgroundFirst, 6000, flags, s.second, diagnostics,
                                                                sally::shell::GuardedQueryContextMenu)))
                {
                    sally::shell::RemoveUselessSeparators(s.second.GetMenu());
                    s.newSubmenu = sally::shell::FindNewSubmenu(s.second.GetMenu(), s.second.GetInterface(), QtShellMenuBackgroundFirst, 6000,
                                                                QueryVerb);
                }
                folder->Release();
            }
        }
        if (request.kind == QtShellMenuKind::Folder)
            sally::shell::GuardedQueryContextMenu(s.context, s.menu, 0, QtShellMenuBackgroundFirst - 1, flags);
        sally::shell::RemoveUselessSeparators(s.menu);
        if (request.kind == QtShellMenuKind::Folder)
        {
            // the folder's menu with New appended (only New: the background's other rows are not shown)
            if (s.newSubmenu != nullptr)
            {
                for (int i = GetMenuItemCount(s.second.GetMenu()) - 1; i >= 0; i--)
                {
                    MENUITEMINFOW info{};
                    info.cbSize = sizeof(info);
                    info.fMask = MIIM_SUBMENU;
                    if (GetMenuItemInfoW(s.second.GetMenu(), i, TRUE, &info) && info.hSubMenu == s.newSubmenu)
                        RemoveMenu(s.second.GetMenu(), static_cast<UINT>(i), MF_BYPOSITION);
                }
                InsertSeparator(s.menu, GetMenuItemCount(s.menu));
                std::wstring title = request.newTitle;
                MENUITEMINFOW info{};
                info.cbSize = sizeof(info);
                info.fMask = MIIM_STATE | MIIM_SUBMENU | MIIM_FTYPE | MIIM_STRING;
                info.fType = MFT_STRING;
                info.fState = MFS_ENABLED;
                info.hSubMenu = s.newSubmenu;
                info.dwTypeData = title.data();
                InsertMenuItemW(s.menu, static_cast<UINT>(GetMenuItemCount(s.menu)), TRUE, &info);
            }
        }
        else if (request.kind == QtShellMenuKind::Background && s.second.GetMenu() != nullptr)
        {
            // the background menu, headed by the folder menu's Explore and Open (by verb), then Sally's Paste rows
            HMENU background = s.second.GetMenu();
            int insert = 0;
            const int count = GetMenuItemCount(s.menu);
            for (int i = 0; i < count && insert < 2; i++)
            {
                MENUITEMINFOW info{};
                info.cbSize = sizeof(info);
                info.fMask = MIIM_STATE | MIIM_FTYPE | MIIM_ID | MIIM_SUBMENU;
                if (!GetMenuItemInfoW(s.menu, i, TRUE, &info) || info.hSubMenu != nullptr || (info.fType & MFT_SEPARATOR))
                    continue;
                std::wstring verb;
                if (sally::shell::ContextMenuVerb(s.context, info.wID, verb) != NOERROR ||
                    !(ShellVerbIs(verb, L"explore") || ShellVerbIs(verb, L"open")))
                    continue;
                std::wstring text = ItemText(s.menu, i);
                info.fMask |= MIIM_STRING;
                info.dwTypeData = text.data();
                info.cch = static_cast<UINT>(text.size());
                InsertMenuItemW(background, static_cast<UINT>(insert++), TRUE, &info);
            }
            if (insert > 0)
                InsertSeparator(background, insert++);
            InsertCommand(background, insert++, QtShellMenuPaste, request.paste, request.pasteEnabled);
            InsertCommand(background, insert++, QtShellMenuPasteShortcut, request.pasteShortcut, request.pasteShortcutEnabled);
            if (!HasSeparatorAt(background, insert))
                InsertSeparator(background, insert++);
            sally::shell::PreferFolderSharingSubmenu(s.menu, s.context, background, s.second.GetInterface(), QueryVerb, InitializeSubmenu);
            DestroyMenu(s.menu);
            s.menu = background;
        }
        return GetMenuItemCount(s.menu) > 0 ? self : nullptr;
    }

    std::vector<QtMenuPopupRow> QtShellMenu::Rows()
    {
        if (state_->menuInSecond) // Files > New: a submenu of the main menu, filled as it opens (CMenuPopup)
        {
            state_->Message(WM_INITMENUPOPUP, reinterpret_cast<WPARAM>(state_->menu), MAKELPARAM(0, FALSE));
            WaitForSubmenuToSettle(state_->menu);
        }
        return Convert(shared_from_this(), *state_, state_->menu);
    }

    std::wstring QtShellMenu::Verb(unsigned command) const
    {
        std::wstring verb;
        if (command < QtShellMenuBackgroundFirst && state_->context != nullptr)
            sally::shell::ContextMenuVerb(state_->context, command, verb);
        return verb;
    }

    bool QtShellMenu::IsNewCommand(unsigned command) const
    {
        return state_->newSubmenu != nullptr && sally::shell::MenuContainsCommand(state_->newSubmenu, command);
    }

    namespace
    {
        HRESULT GuardedInvoke(IContextMenu2* menu, CMINVOKECOMMANDINFOEX* info)
        {
            HRESULT result = E_UNEXPECTED;
            __try
            {
                result = menu->InvokeCommand(reinterpret_cast<CMINVOKECOMMANDINFO*>(info));
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                result = E_UNEXPECTED;
            }
            return result;
        }
    } // namespace

    namespace
    {
        long InvokeAt(const QtShellMenu::State& state, unsigned command, const std::wstring& directory, const POINT* at)
        {
            IContextMenu2* menu = state.ContextFor(command);
            if (menu == nullptr)
                return E_FAIL;
            CMINVOKECOMMANDINFOEX info{};
            info.cbSize = sizeof(info);
            info.fMask = CMIC_MASK_UNICODE | (at != nullptr ? CMIC_MASK_PTINVOKE : 0);
            info.hwnd = state.owner;
            // lpVerb is always LPCSTR whatever the W members; here a command offset, not a string
            const unsigned offset = menu == state.context ? command : command - state.secondFirst;
            info.lpVerb = MAKEINTRESOURCEA(offset);
            info.lpVerbW = reinterpret_cast<LPCWSTR>(info.lpVerb);
            info.lpDirectoryW = directory.c_str();
            info.nShow = SW_SHOWNORMAL;
            if (at != nullptr)
                info.ptInvoke = *at;
            return GuardedInvoke(menu, &info);
        }
    } // namespace

    long QtShellMenu::Invoke(unsigned command, const std::wstring& directory, int x, int y)
    {
        const POINT at{x, y};
        return InvokeAt(*state_, command, directory, &at);
    }

    long QtShellMenu::Invoke(unsigned command, const std::wstring& directory)
    {
        return InvokeAt(*state_, command, directory, nullptr);
    }
} // namespace sally::qt
