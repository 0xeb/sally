// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <functional>
#include <string>

extern CSalamanderGeneralAbstract* SalamanderGeneral;

class CShellMenu
{
public:
    std::function<std::wstring(unsigned, const wchar_t*)> ActionLabel;

protected:
    enum : UINT
    {
        IDM_DESKTOP_OPEN = 0x7020,
        IDM_DESKTOP_REVEAL,
        IDM_DESKTOP_COPYPATH
    };
    HWND _hWnd;
    bool _open = false;

    std::wstring Label(unsigned command, unsigned resource)
    {
        const auto* original = CZResourceString::GetString(resource);
        return ActionLabel ? ActionLabel(command, original) : std::wstring(original);
    }
    static std::wstring Text(unsigned resource) { return CZResourceString::GetString(resource); }
    static BOOL AddDesktopRows(HMENU menu, int& position)
    {
#ifdef __APPLE__
        const unsigned reveal = IDS_DISKMAP_SHELL_REVEALMAC;
#else
        const unsigned reveal = IDS_DISKMAP_SHELL_REVEAL;
#endif
        return InsertMenuW(menu, position++, MF_BYPOSITION | MF_SEPARATOR, 0, NULL) &&
               InsertMenuW(menu, position++, MF_BYPOSITION | MF_ENABLED, IDM_DESKTOP_OPEN, Text(IDS_DISKMAP_SHELL_OPENDEFAULT).c_str()) &&
               InsertMenuW(menu, position++, MF_BYPOSITION | MF_ENABLED, IDM_DESKTOP_REVEAL, Text(reveal).c_str()) &&
               InsertMenuW(menu, position++, MF_BYPOSITION | MF_ENABLED, IDM_DESKTOP_COPYPATH, Text(IDS_DISKMAP_SHELL_COPYPATH).c_str());
    }
    BOOL RunDesktopRow(int command, const wchar_t* path)
    {
        switch (command)
        {
        case IDM_DESKTOP_OPEN:
            InvokeDefaultCommand(path);
            return TRUE;
        case IDM_DESKTOP_REVEAL:
            SalRevealItemPosix(this->_hWnd, path);
            return TRUE;
        case IDM_DESKTOP_COPYPATH:
            if (SalamanderGeneral != NULL)
                SalamanderGeneral->CopyTextToClipboard(path, -1, FALSE, NULL);
            return TRUE;
        default:
            return FALSE;
        }
    }
    int Track(HMENU menu, int x, int y) { return TrackPopupMenuEx(menu, TPM_RETURNCMD, x, y, this->_hWnd, NULL); }

public:
    CShellMenu(HWND hWnd) : _hWnd(hWnd) {}
    BOOL HandleMenuMessage(UINT, WPARAM, LPARAM) { return FALSE; }

    BOOL InvokeDefaultCommand(const wchar_t* filename)
    {
        if (SalamanderGeneral == NULL || filename == NULL || *filename == L'\0')
            return FALSE;
        std::wstring path(filename);
        const size_t slash = path.find_last_of(L'/');
        if (slash == std::wstring::npos)
            return FALSE;
        if (slash + 1 == path.size())
            return FALSE;
        const std::wstring folder = slash == 0 ? std::wstring(L"/") : path.substr(0, slash);
        SalamanderGeneral->ExecuteAssociation(this->_hWnd, folder.c_str(), path.c_str() + slash + 1);
        return TRUE;
    }

#ifdef SALAMANDER
    int ShowFileMenu(const wchar_t* filename, int xPos, int yPos, BOOL canFocus, BOOL canZoomIn, BOOL canZoomOut)
#else
    int ShowFileMenu(const wchar_t* filename, int xPos, int yPos, BOOL canZoomIn, BOOL canZoomOut)
#endif
    {
        if (this->_open)
            return 0;
        HMENU menu = CreatePopupMenu();
        if (menu == NULL)
            return 0;
        this->_open = true;
        int position = 0;
        int result = 0;
        if (
#ifdef SALAMANDER
            InsertMenuW(menu, position++, MF_BYPOSITION | (canFocus ? MF_ENABLED : MF_GRAYED), IDM_FOCUS, Label(IDM_FILE_FOCUSINSALAMANDER, IDS_DISKMAP_SHELL_FOCUS).c_str()) &&
#endif
            InsertMenuW(menu, position++, MF_BYPOSITION | (canZoomIn ? MF_ENABLED : MF_GRAYED), IDM_ZOOMIN, Label(IDM_VIEW_ZOOMIN, IDS_DISKMAP_SHELL_ZOOMIN).c_str()) &&
            InsertMenuW(menu, position++, MF_BYPOSITION | (canZoomOut ? MF_ENABLED : MF_GRAYED), IDM_ZOOMOUT, Label(IDM_VIEW_ZOOMOUT, IDS_DISKMAP_SHELL_ZOOMOUT).c_str()) &&
            AddDesktopRows(menu, position))
        {
            const int command = Track(menu, xPos, yPos);
            if (command == IDM_FOCUS || command == IDM_ZOOMIN || command == IDM_ZOOMOUT)
                result = command;
            else
                RunDesktopRow(command, filename);
        }
        DestroyMenu(menu);
        this->_open = false;
        return result;
    }

#ifdef SALAMANDER
    int ShowDirMenu(const wchar_t* filename, int xPos, int yPos, BOOL canOpen, BOOL canGoto)
#else
    int ShowDirMenu(const wchar_t* filename, int xPos, int yPos, BOOL canGoto)
#endif
    {
        if (this->_open)
            return 0;
        HMENU menu = CreatePopupMenu();
        if (menu == NULL)
            return 0;
        this->_open = true;
        int position = 0;
        int result = 0;
        if (
#ifdef SALAMANDER
            InsertMenuW(menu, position++, MF_BYPOSITION | (canOpen ? MF_ENABLED : MF_GRAYED), IDM_OPEN, Label(sally::diskmap_actions::DirectoryPanel, IDS_DISKMAP_SHELL_DIROPEN).c_str()) &&
#endif
            InsertMenuW(menu, position++, MF_BYPOSITION | (canGoto ? MF_ENABLED : MF_GRAYED), IDM_GOTO, Label(sally::diskmap_actions::DirectoryParent, IDS_DISKMAP_SHELL_DIRCHANGE).c_str()) &&
            AddDesktopRows(menu, position))
        {
            const int command = Track(menu, xPos, yPos);
            if (command == IDM_OPEN || command == IDM_GOTO)
                result = command;
            else
                RunDesktopRow(command, filename);
        }
        DestroyMenu(menu);
        this->_open = false;
        return result;
    }
};
