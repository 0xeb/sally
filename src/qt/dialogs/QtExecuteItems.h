// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// CommandExecutes, UserMenuArgsExecutes, ArgumentsExecutes and InitDirExecutes (execute.cpp; inherited from Open
// Salamander's): what the arrows beside a program's Command, Arguments and Initial directory offer (TrackExecuteMenu)

#include "lang/lang.rh"
#include "texts.rh2"

#include <cstdint>
#include <vector>

namespace sally::qt
{
enum class QtExecuteKind : std::uint8_t
{
    Text,      // 'text' in place of the edit's selection
    Browse,    // a program's file in place of the whole text
    Separator,
    Submenu,   // the rows after it up to SubmenuEnd are its own
    SubmenuEnd
};

struct QtExecuteItem
{
    QtExecuteKind kind = QtExecuteKind::Separator;
    std::uint32_t name = 0;        // the row's string
    const wchar_t* text = nullptr; // what is put in
    int back = 0;                  // EIF_CURSOR_1: the caret this many characters before its end
};

namespace execute_items
{
inline QtExecuteItem Variable(std::uint32_t name, const wchar_t* text)
{
    return {QtExecuteKind::Text, name, text, 0};
}
inline const QtExecuteItem Line{};
inline const QtExecuteItem Environment{QtExecuteKind::Text, IDS_EXECUTE_ENV, L"$[]", 1};
}

inline std::vector<QtExecuteItem> CommandExecuteItems()
{
    using namespace execute_items;
    return {{QtExecuteKind::Browse, IDS_EXECUTE_BROWSE}, Line, Variable(IDS_EXECUTE_WINDIR, L"$(WinDir)"),
            Variable(IDS_EXECUTE_SYSDIR, L"$(SysDir)"), Variable(IDS_EXECUTE_SALDIR, L"$(SalDir)"), Line, Environment};
}

// InfoLineContentItems: the information line's variables
inline std::vector<QtExecuteItem> InfoLineExecuteItems()
{
    using namespace execute_items;
    return {Variable(IDS_FILEDATA_FILENAME, L"$(FileName)"), Variable(IDS_FILEDATA_FILESIZE, L"$(FileSize)"),
            Variable(IDS_FILEDATA_FILEDATE, L"$(FileDate)"), Variable(IDS_FILEDATA_FILETIME, L"$(FileTime)"),
            Variable(IDS_FILEDATA_FILEATTR, L"$(FileAttributes)"), Variable(IDS_FILEDATA_FILEDOSNAME, L"$(FileDOSName)")};
}

inline std::vector<QtExecuteItem> InitDirExecuteItems()
{
    using namespace execute_items;
    return {Variable(IDS_EXECUTE_FULLPATH, L"$(FullPath)"), Variable(IDS_EXECUTE_WINDIR, L"$(WinDir)"),
            Variable(IDS_EXECUTE_SYSDIR, L"$(SysDir)"), Variable(IDS_EXECUTE_SALDIR, L"$(SalDir)"),
            Variable(IDS_EXECUTE_DRIVE, L"$(Drive)"), Variable(IDS_EXECUTE_PATH, L"$(Path)"), Line, Environment};
}

// 'userMenu': with the submenu of the panels' paths, the compared names and the lists
inline std::vector<QtExecuteItem> ArgumentsExecuteItems(bool userMenu)
{
    using namespace execute_items;
    std::vector<QtExecuteItem> items = {
        Variable(IDS_EXECUTE_FULLNAME, L"$(FullName)"), Variable(IDS_EXECUTE_DRIVE, L"$(Drive)"),
        Variable(IDS_EXECUTE_PATH, L"$(Path)"), Variable(IDS_EXECUTE_NAME, L"$(Name)"),
        Variable(IDS_EXECUTE_NAMEPART, L"$(NamePart)"), Variable(IDS_EXECUTE_EXTPART, L"$(ExtPart)"), Line,
        Variable(IDS_EXECUTE_FULLPATH, L"$(FullPath)"), Variable(IDS_EXECUTE_WINDIR, L"$(WinDir)"),
        Variable(IDS_EXECUTE_SYSDIR, L"$(SysDir)"), Line,
        Variable(IDS_EXECUTE_DOSFULLNAME, L"$(DOSFullName)"), Variable(IDS_EXECUTE_DOSPATH, L"$(DOSPath)"),
        Variable(IDS_EXECUTE_DOSNAME, L"$(DOSName)"), Variable(IDS_EXECUTE_DOSNAMEPART, L"$(DOSNamePart)"),
        Variable(IDS_EXECUTE_DOSEXTPART, L"$(DOSExtPart)"), Line,
        Variable(IDS_EXECUTE_DOSFULLPATH, L"$(DOSFullPath)"), Variable(IDS_EXECUTE_DOSWINDIR, L"$(DOSWinDir)"),
        Variable(IDS_EXECUTE_DOSSYSDIR, L"$(DOSSysDir)"), Line, Environment};
    if (!userMenu)
        return items;
    const std::vector<QtExecuteItem> more = {
        Line, {QtExecuteKind::Submenu, IDS_EXECUTE_ADVANCEDMENU},
        Variable(IDS_EXECUTE_FULLPATHINACTIVE, L"$(FullPathInactive)"), Variable(IDS_EXECUTE_FULLPATHLEFT, L"$(FullPathLeft)"),
        Variable(IDS_EXECUTE_FULLPATHRIGHT, L"$(FullPathRight)"), Line,
        Variable(IDS_EXECUTE_COMPAREDFILELEFT, L"$(FileToCompareLeft)"),
        Variable(IDS_EXECUTE_COMPAREDFILERIGHT, L"$(FileToCompareRight)"), Line,
        Variable(IDS_EXECUTE_COMPAREDDIRLEFT, L"$(DirToCompareLeft)"),
        Variable(IDS_EXECUTE_COMPAREDDIRRIGHT, L"$(DirToCompareRight)"), Line,
        Variable(IDS_EXECUTE_COMPAREDLEFT, L"$(FileOrDirToCompareLeft)"),
        Variable(IDS_EXECUTE_COMPAREDRIGHT, L"$(FileOrDirToCompareRight)"), Line,
        Variable(IDS_EXECUTE_COMPAREDFILEACT, L"$(FileToCompareActive)"),
        Variable(IDS_EXECUTE_COMPAREDFILEINACT, L"$(FileToCompareInactive)"), Line,
        Variable(IDS_EXECUTE_COMPAREDDIRACT, L"$(DirToCompareActive)"),
        Variable(IDS_EXECUTE_COMPAREDDIRINACT, L"$(DirToCompareInactive)"), Line,
        Variable(IDS_EXECUTE_COMPAREDACT, L"$(FileOrDirToCompareActive)"),
        Variable(IDS_EXECUTE_COMPAREDINACT, L"$(FileOrDirToCompareInactive)"), Line,
        Variable(IDS_EXECUTE_LISTOFSELNAMES, L"$(ListOfSelectedNames)"),
        Variable(IDS_EXECUTE_LISTOFSELFULLNAMES, L"$(ListOfSelectedFullNames)"), {QtExecuteKind::SubmenuEnd}};
    items.insert(items.end(), more.begin(), more.end());
    return items;
}
}
