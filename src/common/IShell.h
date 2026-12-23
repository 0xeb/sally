// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <functional>
#include <string>
#include <vector>
#include <cstdint>
#include "SalWinTypes.h"
#ifdef _WIN32
#include <shellapi.h>
#include <shlobj.h>
#else
#define FO_MOVE 0x0001
#define FO_COPY 0x0002
#define FO_DELETE 0x0003
#define FO_RENAME 0x0004
#define FOF_SILENT 0x0004
#define FOF_NOCONFIRMATION 0x0010
#define FOF_ALLOWUNDO 0x0040
#define FOF_FILESONLY 0x0080
#define FOF_NOCONFIRMMKDIR 0x0200
#define FOF_NOERRORUI 0x0400
#define FOF_NORECURSION 0x1000
struct _ITEMIDLIST;
typedef const _ITEMIDLIST* LPCITEMIDLIST;
#ifndef SAL_SHFILEINFOW_DEFINED
#define SAL_SHFILEINFOW_DEFINED
typedef struct _SHFILEINFOW
{
    HICON hIcon;
    int iIcon;
    DWORD dwAttributes;
    wchar_t szDisplayName[MAX_PATH];
    wchar_t szTypeName[80];
} SHFILEINFOW;
#endif
#endif

struct ShellResult
{
    bool success;
    DWORD errorCode;

    static ShellResult Ok() { return {true, ERROR_SUCCESS}; }
    static ShellResult Error(DWORD err) { return {false, err}; }
};

enum class ShellFileOp
{
    Move = FO_MOVE,
    Copy = FO_COPY,
    Delete = FO_DELETE,
    Rename = FO_RENAME
};

enum ShellFileOpFlags : DWORD
{
    OpNoConfirmation = FOF_NOCONFIRMATION,
    OpSilent = FOF_SILENT,
    OpNoErrorUI = FOF_NOERRORUI,
    OpAllowUndo = FOF_ALLOWUNDO,
    OpFilesOnly = FOF_FILESONLY,
    OpNoRecursion = FOF_NORECURSION,
    OpNoConfirmMkDir = FOF_NOCONFIRMMKDIR
};

struct ShellExecResult
{
    bool success;
    HINSTANCE hInstance;
    DWORD errorCode;

    static ShellExecResult Ok(HINSTANCE h) { return {true, h, ERROR_SUCCESS}; }
    static ShellExecResult Error(DWORD err) { return {false, nullptr, err}; }
};

struct ShellExecInfo
{
    const wchar_t* file;
    const wchar_t* parameters;
    const wchar_t* verb;
    const wchar_t* directory;
    int showCommand;
    HWND hwnd;
    bool noErrorUi;

    ShellExecInfo()
        : file(nullptr)
        , parameters(nullptr)
        , verb(nullptr)
        , directory(nullptr)
        , showCommand(SW_SHOWNORMAL)
        , hwnd(nullptr)
        , noErrorUi(false)
    {
    }
};

struct ShortcutInfo
{
    std::wstring target;
    std::wstring rawTarget;
    std::wstring itemName;
};

struct FolderPickerOptions
{
    HWND owner = nullptr;
    const wchar_t* title = nullptr;
    const wchar_t* instruction = nullptr;
    const wchar_t* initialDirectory = nullptr;
    bool networkOnly = false;
};

struct ShellUndoState
{
    bool available = false;
    std::wstring caption;
};

class IShell
{
public:
    virtual ~IShell() = default;

    virtual ShellExecResult Execute(const ShellExecInfo& info) = 0;

    virtual ShellResult FileOperation(ShellFileOp operation,
                                      const std::vector<std::wstring>& sourcePaths,
                                      const std::wstring& destPath,
                                      DWORD flags,
                                      HWND hwnd = nullptr) = 0;

    virtual ShellResult GetFileInfo(const wchar_t* path,
                                    DWORD attributes,
                                    SHFILEINFOW& info,
                                    UINT flags) = 0;

    virtual ShellResult PickFolder(const FolderPickerOptions& options,
                                   std::wstring& selectedPath) = 0;

    virtual ShellResult GetKnownFolderPath(const GUID& folderId, std::wstring& path)
    { (void)folderId; (void)path; return ShellResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual ShellResult GetFileSystemPathFromIdList(LPCITEMIDLIST itemId, std::wstring& path)
    { (void)itemId; (void)path; return ShellResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual ShellResult OpenSpecialFolder(int folderId, HWND owner)
    { (void)folderId; (void)owner; return ShellResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual ShellResult OpenFolderAndSelectItem(const wchar_t* directory, const wchar_t* item, HWND owner)
    { (void)directory; (void)item; (void)owner; return ShellResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual ShellResult MoveToRecycleBin(const std::vector<std::wstring>& paths,
                                         HWND parentWnd = NULL)
    { (void)paths; (void)parentWnd; return ShellResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual void NotifyDirectoryChanged(const wchar_t* path) { (void)path; }

    virtual ShellResult ReadShortcut(const wchar_t* shortcutPath, ShortcutInfo& info)
    { (void)shortcutPath; info = ShortcutInfo(); return ShellResult::Error(ERROR_NOT_SUPPORTED); }

    virtual ShellResult ResolveShortcut(const wchar_t* shortcutPath, HWND owner, ShortcutInfo& info)
    { (void)shortcutPath; (void)owner; info = ShortcutInfo(); return ShellResult::Error(ERROR_NOT_SUPPORTED); }

    virtual ShellResult GetShellUndoState(HWND owner, ShellUndoState& state)
    { (void)owner; state = {}; return ShellResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual ShellResult UndoLastShellOperation(HWND owner)
    { (void)owner; return ShellResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual ShellResult UndoLastShellOperation(HWND owner, const std::function<bool(const ShellUndoState&)>& decide)
    { (void)owner; (void)decide; return ShellResult::Error(ERROR_CALL_NOT_IMPLEMENTED); }

    virtual void ReleaseShellUndoState() {}
};

extern IShell* gShell;

inline ShellExecResult SalShellExecute(HWND hwnd, const wchar_t* verb, const wchar_t* file,
                                       const wchar_t* parameters = nullptr, const wchar_t* directory = nullptr,
                                       int showCommand = SW_SHOWNORMAL, bool noErrorUi = false)
{
    ShellExecInfo info;
    info.hwnd = hwnd;
    info.verb = verb;
    info.file = file;
    info.parameters = parameters;
    info.directory = directory;
    info.showCommand = showCommand;
    info.noErrorUi = noErrorUi;
    return gShell->Execute(info);
}

IShell* GetWin32Shell();
