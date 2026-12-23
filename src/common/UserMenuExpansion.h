// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The user menu's variables and runs, toolkit-neutral and for either path flavor (common/PathModel.h):
// - the variables of the item's command, arguments and initial directory and of an external viewer's
//   or editor's arguments (execute.cpp: CommandExpArrayW, UserMenuArgsExpArrayW,
//   UserMenuArgsValidationArrayW, InitDirExpArrayW, ArgumentsExpArrayW and their values; the grammar
//   is common/unicode/WideVariableExpansion.h's), ValidateUserMenuArguments;
// - an item's run over the panel's items (CMainWindow::UserMenu, ExpandCommand2,
//   CheckIfCanBeExecuted, GetNextFileFromPanel) and the values the CM_USERMENU_MIN..MAX command
//   computes first (the lists of selected names, the panels' paths, the names to compare:
//   CUserMenuAdvancedData);
// - what "Execute through shell" writes: native's batch file lines, the POSIX shell script.
// Native's Windows paths are the Windows flavor. POSIX paths ('/' separates, one root): $(Drive) is
// empty, so $(Drive)$(Path) is the folder; the short (DOS) forms are the long ones (a POSIX system
// has no short names, as a Windows volume without them gives the long name).

#include "PathModel.h"
#include "UserMenuItems.h"
#include "commands/UserMenuActions.h"
#include "texts.rh2"
#include "unicode/WideVariableExpansion.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace sally::usermenu
{
using sally::unicode::WideVarEntry;
using sally::unicode::WideVarError;
using sally::unicode::WideVarErrorKind;

// USRMNUARGS_MAXLEN - 1: the longest list of selected names (and arguments field)
constexpr std::size_t ArgumentsMaxLength = 32771;

// What the variables read beside the item's file
struct Environment
{
    PathFlavor flavor = NativePathFlavor();
    // GetShortPathW: a path's short (8.3) form; empty when it has none. Unset: the path itself.
    std::function<std::wstring(const std::wstring&)> shortPath;
    // GetWindowsDirectory, GetSystemDirectory; false when the system has none. Unset: none.
    std::function<bool(std::wstring&)> windowsDirectory, systemDirectory;
    std::wstring modulePath; // the program's own file (GetModuleFileName): $(SalDir) is its folder
};

// CUserMenuAdvancedData: the values computed before the item runs (BuildAdvancedData)
struct AdvancedData
{
    std::wstring listOfSelNames; // empty: none, or too long (listOfSelNamesIsEmpty says which)
    bool listOfSelNamesIsEmpty = true;
    std::wstring listOfSelFullNames;
    bool listOfSelFullNamesIsEmpty = true;
    std::wstring fullPathLeft;  // with its separator; empty: not a disk folder
    std::wstring fullPathRight;
    bool inactiveIsRight = true; // $(FullPathInactive) is the right panel's (the left one is active)
    std::wstring compareName1, compareName2;
    bool compareNamesAreDirs = false;
    bool compareNamesReversed = false; // the names come from both panels, the first from the right one
    const std::wstring& FullPathInactive() const { return inactiveIsRight ? fullPathRight : fullPathLeft; }
};

// CUserMenuValidationData: which variables the arguments use
struct Validation
{
    bool usesListOfSelNames = false;
    bool usesListOfSelFullNames = false;
    bool usesFullPathLeft = false;
    bool usesFullPathRight = false;
    bool usesFullPathInactive = false;
    bool mustHandleItemsAsGroup = false;
    bool mustHandleItemsOneByOne = false;
    // 0 none, 1 file left/right, 2 file active/inactive, 3 directory left/right, 4 directory
    // active/inactive, 5 several pairs, 6 file or directory left/right, 7 file or directory
    // active/inactive
    int usedCompareType = 0;
    bool usedCompareLeftOrActive = false;
    bool usedCompareRightOrInactive = false;
};

namespace detail
{
inline wchar_t Separator(PathFlavor flavor) { return PathSeparator(flavor); }

// GetRootPath: "C:\" for a drive's path, "\\server\share\" for a share's; POSIX "/"
inline std::wstring RootPath(PathFlavor flavor, const std::wstring& path)
{
    if (path.empty())
        return std::wstring();
    if (flavor == PathFlavor::Posix)
        return L"/";
    if (path.size() >= 2 && path[0] == L'\\' && path[1] == L'\\')
    {
        size_t s = 2;
        while (s < path.size() && path[s] != L'\\')
            s++;
        if (s < path.size())
            s++;
        while (s < path.size() && path[s] != L'\\')
            s++;
        return path.substr(0, s) + L'\\';
    }
    std::wstring root;
    root += path[0];
    root += L":\\";
    return root;
}

// SalPathAppendW: 'name' after the path and one separator (a root's own kept on POSIX)
inline void AppendName(PathFlavor flavor, std::wstring& path, const std::wstring& name)
{
    const wchar_t sep = Separator(flavor);
    size_t from = !name.empty() && name[0] == sep ? 1 : 0;
    if (!path.empty() && path.back() == sep && !(flavor == PathFlavor::Posix && path.size() == 1))
        path.pop_back();
    if (from < name.size())
    {
        if (!path.empty() && path.back() != sep)
            path += sep;
        path.append(name, from, std::wstring::npos);
    }
}

// SalPathAddBackslashW
inline void AddSeparator(PathFlavor flavor, std::wstring& path)
{
    if (!path.empty() && path.back() != Separator(flavor))
        path += Separator(flavor);
}

// RemoveDoubleBackslahesFromPath: a variable's trailing separator and the user's one become one (a
// Windows share's leading pair kept)
inline void RemoveDoubleSeparators(PathFlavor flavor, std::wstring& text)
{
    const size_t keep = flavor == PathFlavor::Windows ? 2 : 0;
    const wchar_t sep = Separator(flavor);
    if (text.length() < 3)
        return;
    size_t read = keep, write = keep;
    while (read < text.length())
    {
        if (text[read] == sep && read + 1 < text.length() && text[read + 1] == sep)
            ++read;
        text[write++] = text[read++];
    }
    text.resize(write);
}

inline std::wstring BadPath(PathFlavor flavor) { return std::wstring(1, Separator(flavor)); }
inline std::wstring BadFolder(PathFlavor flavor) { return flavor == PathFlavor::Windows ? L"C:\\" : L"/"; }

// ExecutePathValueW: the folder without its root ("\Work\"), with or without the trailing separator
inline std::wstring PathValue(PathFlavor flavor, const std::wstring& name, bool trailing)
{
    const wchar_t sep = Separator(flavor);
    const std::wstring root = RootPath(flavor, name);
    size_t rootLength = root.length();
    if (rootLength > 0 && root[rootLength - 1] == sep)
        --rootLength;
    if (rootLength > name.length())
        return BadPath(flavor);
    std::wstring path = name.substr(rootLength);
    const size_t slash = path.find_last_of(sep);
    if (slash == std::wstring::npos)
        return BadPath(flavor);
    if (trailing)
        path.resize(slash + 1);
    else if (slash == 0)
        path.resize(1); // the root keeps its separator
    else
        path.resize(slash);
    return path;
}

// ExecuteNameValueW: after the last separator
inline std::wstring NameValue(PathFlavor flavor, const std::wstring& name)
{
    const size_t slash = name.find_last_of(Separator(flavor));
    return slash == std::wstring::npos ? std::wstring() : name.substr(slash + 1);
}

// ExecuteFullNameValueW: the whole name; empty for a folder (ending with its separator)
inline std::wstring FullNameValue(PathFlavor flavor, const std::wstring& name)
{
    const size_t slash = name.find_last_of(Separator(flavor));
    return slash != std::wstring::npos && slash + 1 == name.size() ? std::wstring() : name;
}

inline std::wstring NamePartValue(PathFlavor flavor, const std::wstring& name)
{
    std::wstring value = NameValue(flavor, name);
    const size_t dot = value.find_last_of(L'.');
    if (dot != std::wstring::npos)
        value.resize(dot); // ".cvspass" is all extension, as Windows takes it
    return value;
}

inline std::wstring ExtPartValue(PathFlavor flavor, const std::wstring& name)
{
    const std::wstring value = NameValue(flavor, name);
    const size_t dot = value.find_last_of(L'.');
    return dot != std::wstring::npos ? value.substr(dot + 1) : std::wstring();
}

// ExecuteFullPathValueW: the folder with its root; a root keeps its separator
inline std::wstring FullPathValue(PathFlavor flavor, const std::wstring& name, bool trailing)
{
    std::wstring value(name);
    const size_t slash = value.find_last_of(Separator(flavor));
    if (slash == std::wstring::npos)
        return BadFolder(flavor);
    const bool root = flavor == PathFlavor::Windows ? slash == 2 && value[1] == L':' : slash == 0;
    if (trailing || root)
        value.resize(slash + 1);
    else
        value.resize(slash);
    return value;
}

// ExecuteExpDriveW: the root without its separator ("C:", "\\server\share"; POSIX empty)
inline std::wstring DriveValue(PathFlavor flavor, const std::wstring& name)
{
    std::wstring root = RootPath(flavor, name);
    if (!root.empty() && root.back() == Separator(flavor))
        root.pop_back();
    return root;
}
} // namespace detail

// ExecuteWideExpData: one expansion's inputs
struct ExpandData
{
    const Environment* environment = nullptr;
    std::wstring name;    // the item's full name (a folder's with its separator)
    std::wstring dosName; // its short form
    bool* fileNameUsed = nullptr; // set when a file variable was expanded
    const AdvancedData* advanced = nullptr; // the user menu's own variables (else none)
    std::wstring shortUnavailable; // a path whose short name was asked for and cannot be read
};

namespace detail
{
inline ExpandData& Data(void* param) { return *static_cast<ExpandData*>(param); }
inline ExpandData& Used(void* param)
{
    ExpandData& d = Data(param);
    if (d.fileNameUsed != nullptr)
        *d.fileNameUsed = true;
    return d;
}
// a DOS variable: without the item's short name the run is refused, never given an empty value or a drive's root
inline ExpandData& UsedShort(void* param)
{
    ExpandData& d = Used(param);
    if (d.dosName.empty() && !d.name.empty() && d.shortUnavailable.empty())
        d.shortUnavailable = d.name;
    return d;
}
inline PathFlavor Flavor(const ExpandData& d) { return d.environment != nullptr ? d.environment->flavor : NativePathFlavor(); }

// ExecuteDirectoryValueW: the Windows or system folder, with or without its trailing separator
inline std::wstring DirectoryValue(const ExpandData& d, bool windows, bool trailing)
{
    std::wstring value;
    const Environment* e = d.environment;
    if (e == nullptr)
        return std::wstring();
    const auto& read = windows ? e->windowsDirectory : e->systemDirectory;
    if (!read || !read(value))
        return std::wstring();
    const wchar_t sep = Separator(e->flavor);
    if (trailing && !value.empty() && value.back() != sep)
        value.push_back(sep);
    if (!trailing && !value.empty() && value.back() == sep)
        value.pop_back();
    return value;
}

// ExecuteShortDirectoryValueW
inline std::wstring ShortDirectoryValue(ExpandData& d, bool windows)
{
    const std::wstring path = DirectoryValue(d, windows, false);
    if (path.empty())
        return path;
    std::wstring shortPath = d.environment->shortPath ? d.environment->shortPath(path) : path;
    if (shortPath.empty() && d.shortUnavailable.empty())
        d.shortUnavailable = path;
    const wchar_t sep = Separator(d.environment->flavor);
    if (!shortPath.empty() && shortPath.back() != sep)
        shortPath.push_back(sep);
    return shortPath;
}

// ExecuteSalDirValueW: the program's folder
inline std::wstring SalDirValue(const ExpandData& d, bool trailing)
{
    const PathFlavor flavor = Flavor(d);
    std::wstring value = d.environment != nullptr ? d.environment->modulePath : std::wstring();
    const size_t slash = value.find_last_of(Separator(flavor));
    if (slash == std::wstring::npos)
        return BadFolder(flavor);
    const bool root = flavor == PathFlavor::Windows ? slash == 2 && value[1] == L':' : slash == 0;
    if (trailing || root)
        value.resize(slash + 1);
    else
        value.resize(slash);
    return value;
}

inline std::wstring Drive(void* p) { ExpandData& d = Used(p); return DriveValue(Flavor(d), d.name); }
inline std::wstring Path(void* p) { ExpandData& d = Used(p); return PathValue(Flavor(d), d.name, true); }
inline std::wstring DOSPath(void* p) { ExpandData& d = UsedShort(p); return PathValue(Flavor(d), d.dosName, true); }
inline std::wstring Name(void* p) { ExpandData& d = Used(p); return NameValue(Flavor(d), d.name); }
inline std::wstring DOSName(void* p) { ExpandData& d = UsedShort(p); return NameValue(Flavor(d), d.dosName); }
inline std::wstring Path2(void* p) { ExpandData& d = Used(p); return PathValue(Flavor(d), d.name, false); }
inline std::wstring FullName(void* p) { ExpandData& d = Used(p); return FullNameValue(Flavor(d), d.name); }
inline std::wstring DOSFullName(void* p) { ExpandData& d = UsedShort(p); return FullNameValue(Flavor(d), d.dosName); }
inline std::wstring NamePart(void* p) { ExpandData& d = Used(p); return NamePartValue(Flavor(d), d.name); }
inline std::wstring ExtPart(void* p) { ExpandData& d = Used(p); return ExtPartValue(Flavor(d), d.name); }
inline std::wstring DOSNamePart(void* p) { ExpandData& d = UsedShort(p); return NamePartValue(Flavor(d), d.dosName); }
inline std::wstring DOSExtPart(void* p) { ExpandData& d = UsedShort(p); return ExtPartValue(Flavor(d), d.dosName); }
inline std::wstring FullPath(void* p) { ExpandData& d = Used(p); return FullPathValue(Flavor(d), d.name, true); }
inline std::wstring DOSFullPath(void* p) { ExpandData& d = UsedShort(p); return FullPathValue(Flavor(d), d.dosName, true); }
inline std::wstring FullPath2(void* p) { ExpandData& d = Used(p); return FullPathValue(Flavor(d), d.name, false); }
inline std::wstring WinDir(void* p) { return DirectoryValue(Data(p), true, true); }
inline std::wstring SysDir(void* p) { return DirectoryValue(Data(p), false, true); }
inline std::wstring SalDir(void* p) { return SalDirValue(Data(p), true); }
inline std::wstring DOSWinDir(void* p) { return ShortDirectoryValue(Data(p), true); }
inline std::wstring DOSSysDir(void* p) { return ShortDirectoryValue(Data(p), false); }
inline std::wstring WinDir2(void* p) { return DirectoryValue(Data(p), true, false); }
inline std::wstring SysDir2(void* p) { return DirectoryValue(Data(p), false, false); }
inline std::wstring SalDir2(void* p) { return SalDirValue(Data(p), false); }
inline std::wstring FullPathInactive(void* p) { return Data(p).advanced->FullPathInactive(); }
inline std::wstring FullPathLeft(void* p) { return Data(p).advanced->fullPathLeft; }
inline std::wstring FullPathRight(void* p) { return Data(p).advanced->fullPathRight; }
inline std::wstring CompareName1(void* p) { return Data(p).advanced->compareName1; }
inline std::wstring CompareName2(void* p) { return Data(p).advanced->compareName2; }
inline std::wstring ListOfSelNames(void* p) { return Data(p).advanced->listOfSelNames; }
inline std::wstring ListOfSelFullNames(void* p) { return Data(p).advanced->listOfSelFullNames; }

// the validation table's: which variables are used
inline Validation& V(void* p) { return *static_cast<Validation*>(p); }
inline std::wstring Dummy(void*) { return std::wstring(); }
inline std::wstring OneByOne(void* p) { V(p).mustHandleItemsOneByOne = true; return std::wstring(); }
inline std::wstring UsesInactive(void* p) { V(p).usesFullPathInactive = true; return std::wstring(); }
inline std::wstring UsesLeft(void* p) { V(p).usesFullPathLeft = true; return std::wstring(); }
inline std::wstring UsesRight(void* p) { V(p).usesFullPathRight = true; return std::wstring(); }
inline void ComparePair(void* p, int type, bool first)
{
    Validation& v = V(p);
    v.mustHandleItemsAsGroup = true;
    if (v.usedCompareType == 0)
        v.usedCompareType = type;
    else if (v.usedCompareType != type)
        v.usedCompareType = 5; // several pairs
    (first ? v.usedCompareLeftOrActive : v.usedCompareRightOrInactive) = true;
}
inline std::wstring CompFileLeft(void* p) { ComparePair(p, 1, true); return std::wstring(); }
inline std::wstring CompFileRight(void* p) { ComparePair(p, 1, false); return std::wstring(); }
inline std::wstring CompDirLeft(void* p) { ComparePair(p, 3, true); return std::wstring(); }
inline std::wstring CompDirRight(void* p) { ComparePair(p, 3, false); return std::wstring(); }
inline std::wstring CompLeft(void* p) { ComparePair(p, 6, true); return std::wstring(); }
inline std::wstring CompRight(void* p) { ComparePair(p, 6, false); return std::wstring(); }
inline std::wstring CompFileActive(void* p) { ComparePair(p, 2, true); return std::wstring(); }
inline std::wstring CompFileInactive(void* p) { ComparePair(p, 2, false); return std::wstring(); }
inline std::wstring CompDirActive(void* p) { ComparePair(p, 4, true); return std::wstring(); }
inline std::wstring CompDirInactive(void* p) { ComparePair(p, 4, false); return std::wstring(); }
inline std::wstring CompActive(void* p) { ComparePair(p, 7, true); return std::wstring(); }
inline std::wstring CompInactive(void* p) { ComparePair(p, 7, false); return std::wstring(); }
inline std::wstring ListNames(void* p) { V(p).mustHandleItemsAsGroup = true; V(p).usesListOfSelNames = true; return std::wstring(); }
inline std::wstring ListFullNames(void* p) { V(p).mustHandleItemsAsGroup = true; V(p).usesListOfSelFullNames = true; return std::wstring(); }
} // namespace detail

// UserMenuArgsExpArrayW: an item's arguments
inline const WideVarEntry UserMenuArgumentVariables[] = {
    {L"Drive", detail::Drive}, {L"Path", detail::Path}, {L"Name", detail::Name},
    {L"DOSPath", detail::DOSPath}, {L"DOSName", detail::DOSName}, {L"FullName", detail::FullName},
    {L"DOSFullName", detail::DOSFullName}, {L"FullPath", detail::FullPath}, {L"WinDir", detail::WinDir},
    {L"SysDir", detail::SysDir}, {L"DOSFullPath", detail::DOSFullPath}, {L"DOSWinDir", detail::DOSWinDir},
    {L"DOSSysDir", detail::DOSSysDir}, {L"NamePart", detail::NamePart}, {L"ExtPart", detail::ExtPart},
    {L"DOSNamePart", detail::DOSNamePart}, {L"DOSExtPart", detail::DOSExtPart},
    {L"FullPathInactive", detail::FullPathInactive}, {L"FullPathLeft", detail::FullPathLeft},
    {L"FullPathRight", detail::FullPathRight}, {L"FileToCompareLeft", detail::CompareName1},
    {L"FileToCompareRight", detail::CompareName2}, {L"DirToCompareLeft", detail::CompareName1},
    {L"DirToCompareRight", detail::CompareName2}, {L"FileOrDirToCompareLeft", detail::CompareName1},
    {L"FileOrDirToCompareRight", detail::CompareName2}, {L"FileToCompareActive", detail::CompareName1},
    {L"FileToCompareInactive", detail::CompareName2}, {L"DirToCompareActive", detail::CompareName1},
    {L"DirToCompareInactive", detail::CompareName2}, {L"FileOrDirToCompareActive", detail::CompareName1},
    {L"FileOrDirToCompareInactive", detail::CompareName2}, {L"ListOfSelectedNames", detail::ListOfSelNames},
    {L"ListOfSelectedFullNames", detail::ListOfSelFullNames}, {nullptr, nullptr}};

// UserMenuArgsValidationArrayW: the same names, telling which are used (param: Validation)
inline const WideVarEntry UserMenuValidationVariables[] = {
    {L"Drive", detail::Dummy}, {L"Path", detail::Dummy}, {L"DOSPath", detail::Dummy},
    {L"FullPath", detail::Dummy}, {L"WinDir", detail::Dummy}, {L"SysDir", detail::Dummy},
    {L"DOSFullPath", detail::Dummy}, {L"DOSWinDir", detail::Dummy}, {L"DOSSysDir", detail::Dummy},
    {L"Name", detail::OneByOne}, {L"DOSName", detail::OneByOne}, {L"FullName", detail::OneByOne},
    {L"DOSFullName", detail::OneByOne}, {L"NamePart", detail::OneByOne}, {L"ExtPart", detail::OneByOne},
    {L"DOSNamePart", detail::OneByOne}, {L"DOSExtPart", detail::OneByOne},
    {L"FullPathInactive", detail::UsesInactive}, {L"FullPathLeft", detail::UsesLeft},
    {L"FullPathRight", detail::UsesRight}, {L"FileToCompareLeft", detail::CompFileLeft},
    {L"FileToCompareRight", detail::CompFileRight}, {L"DirToCompareLeft", detail::CompDirLeft},
    {L"DirToCompareRight", detail::CompDirRight}, {L"FileOrDirToCompareLeft", detail::CompLeft},
    {L"FileOrDirToCompareRight", detail::CompRight}, {L"FileToCompareActive", detail::CompFileActive},
    {L"FileToCompareInactive", detail::CompFileInactive}, {L"DirToCompareActive", detail::CompDirActive},
    {L"DirToCompareInactive", detail::CompDirInactive}, {L"FileOrDirToCompareActive", detail::CompActive},
    {L"FileOrDirToCompareInactive", detail::CompInactive}, {L"ListOfSelectedNames", detail::ListNames},
    {L"ListOfSelectedFullNames", detail::ListFullNames}, {nullptr, nullptr}};

// CommandExpArrayW: a command (the user menu's, an external viewer's or editor's)
inline const WideVarEntry CommandVariables[] = {
    {L"WinDir", detail::WinDir}, {L"SysDir", detail::SysDir}, {L"SalDir", detail::SalDir}, {nullptr, nullptr}};

// ArgumentsExpArrayW: an external viewer's or editor's arguments
inline const WideVarEntry ArgumentVariables[] = {
    {L"Drive", detail::Drive}, {L"Path", detail::Path}, {L"Name", detail::Name},
    {L"DOSPath", detail::DOSPath}, {L"DOSName", detail::DOSName}, {L"FullName", detail::FullName},
    {L"DOSFullName", detail::DOSFullName}, {L"FullPath", detail::FullPath}, {L"WinDir", detail::WinDir},
    {L"SysDir", detail::SysDir}, {L"DOSFullPath", detail::DOSFullPath}, {L"DOSWinDir", detail::DOSWinDir},
    {L"DOSSysDir", detail::DOSSysDir}, {L"NamePart", detail::NamePart}, {L"ExtPart", detail::ExtPart},
    {L"DOSNamePart", detail::DOSNamePart}, {L"DOSExtPart", detail::DOSExtPart}, {nullptr, nullptr}};

// InitDirExpArrayW: an initial directory (the folders without their trailing separator)
inline const WideVarEntry InitDirVariables[] = {
    {L"Drive", detail::Drive}, {L"Path", detail::Path2}, {L"FullPath", detail::FullPath2},
    {L"WinDir", detail::WinDir2}, {L"SysDir", detail::SysDir2}, {L"SalDir", detail::SalDir2}, {nullptr, nullptr}};

// What a missing environment variable does: true goes on with it empty
using EnvironmentMissing = std::function<bool(const WideVarError& error)>;

// ExpandWideVarStringW: 'text' expanded with 'variables'. A missing $[NAME] goes on empty when
// 'ignoreEnvironment', else asks 'missing' (none: stop); any other error stops. False with 'error'
// (an environment variable's kind when it stopped there).
inline bool ExpandText(const wchar_t* text, const WideVarEntry* variables, void* param, std::wstring& output,
                       bool ignoreEnvironment, const EnvironmentMissing& missing, WideVarError& error)
{
    output.clear();
    error = WideVarError();
    if (text == nullptr || variables == nullptr)
        return false;
    const auto resolve = [&](const wchar_t* name, int nameLength, bool execute, int requestedWidth, std::wstring& value,
                             int& measurementWidth) {
        const WideVarEntry* entry = sally::unicode::FindWideVarEntry(variables, name, nameLength);
        if (entry == nullptr)
            return sally::unicode::WideVarResolveResult::NotFound;
        if (!execute)
            return sally::unicode::WideVarResolveResult::Found;
        if (entry->Execute == nullptr)
            return sally::unicode::WideVarResolveResult::Failed;
        value = entry->Execute(param);
        measurementWidth = static_cast<int>(value.size());
        if (requestedWidth < 0)
            return sally::unicode::WideVarResolveResult::Failed;
        if (requestedWidth > 0)
        {
            const size_t width = static_cast<size_t>(requestedWidth);
            if (value.size() > width)
                value.resize(width);
            else if (value.size() < width)
                value.append(width - value.size(), L' ');
        }
        return sally::unicode::WideVarResolveResult::Found;
    };
    const auto environment = [&](const WideVarError& e) { return ignoreEnvironment || (missing && missing(e)); };
    return sally::unicode::ExpandWideVarStringCore(text, false, resolve, &output, nullptr, false, nullptr, 0,
                                                   (std::numeric_limits<size_t>::max)(), &error, environment);
}

// Whether an expansion error is said (an environment variable's stop was the user's answer)
inline bool ErrorIsShown(const WideVarError& error)
{
    return error.Kind != WideVarErrorKind::EnvironmentNotFound && error.Kind != WideVarErrorKind::EnvironmentTooLarge &&
           error.Kind != WideVarErrorKind::None && error.Kind != WideVarErrorKind::InvalidArguments;
}

// WideVarErrorResourceID: the message of an expansion error (its text takes error.Argument at %s for
// the variable kinds)
inline std::uint32_t ErrorTextId(WideVarErrorKind kind)
{
    switch (kind)
    {
    case WideVarErrorKind::UnmatchedParenthesis: return IDS_EXP_UNMATCHEDPAR;
    case WideVarErrorKind::InvalidVariableWidth: return IDS_EXP_INVALIDVARWIDTH;
    case WideVarErrorKind::VariableNotFound: return IDS_EXP_VARNOTFOUND;
    case WideVarErrorKind::VariableCallbackFailed: return IDS_EXP_INTERNALERR;
    case WideVarErrorKind::UnmatchedBracket: return IDS_EXP_UNMATCHEDBRACKET;
    case WideVarErrorKind::EnvironmentNotFound: return IDS_EXP_ENVVARNOTFOUND;
    case WideVarErrorKind::EnvironmentTooLarge: return IDS_EXP_ENVVARTOOLARGE;
    case WideVarErrorKind::UnexpectedCharacter: return IDS_EXP_UNEXPECTEDCHAR;
    case WideVarErrorKind::TrailingDollar: return IDS_EXP_TRAILINGDOLLAR;
    case WideVarErrorKind::OutputTooSmall: return IDS_EXP_SMALLBUFFER;
    default: return 0;
    }
}

// WideVarErrorText (sally_strings_waitwindow.cpp:677-689): the message of an expansion error, its string loaded by
// 'load' (an id -> the language's text); the argument goes in at the %s only for a variable not found and the two
// environment kinds (FormatStrW there), every other kind's string as it is; nothing for a kind without a message
template <class Load> std::wstring ErrorText(const WideVarError& error, Load load)
{
    const std::uint32_t id = ErrorTextId(error.Kind);
    if (id == 0)
        return std::wstring();
    std::wstring text = load(id);
    if (error.Kind == WideVarErrorKind::VariableNotFound || error.Kind == WideVarErrorKind::EnvironmentNotFound ||
        error.Kind == WideVarErrorKind::EnvironmentTooLarge)
    {
        const size_t at = text.find(L"%s");
        if (at != std::wstring::npos)
            text.replace(at, 2, error.Argument);
    }
    return text;
}

// ExpandCommand: a command's variables, then its doubled separators made one
inline bool ExpandCommandText(const Environment& environment, const std::wstring& command, std::wstring& output,
                              bool ignoreEnvironment, const EnvironmentMissing& missing, WideVarError& error)
{
    ExpandData data;
    data.environment = &environment;
    if (!ExpandText(command.c_str(), CommandVariables, &data, output, ignoreEnvironment, missing, error))
        return false;
    detail::RemoveDoubleSeparators(environment.flavor, output);
    return true;
}

// ExpandInitDir: an initial directory's variables for the item's file, then its doubled separators
inline bool ExpandInitDirText(const Environment& environment, const std::wstring& name, const std::wstring& dosName,
                              const std::wstring& initDir, std::wstring& output, bool ignoreEnvironment,
                              const EnvironmentMissing& missing, WideVarError& error)
{
    ExpandData data;
    data.environment = &environment;
    data.name = name;
    data.dosName = dosName;
    if (!ExpandText(initDir.c_str(), InitDirVariables, &data, output, ignoreEnvironment, missing, error))
        return false;
    detail::RemoveDoubleSeparators(environment.flavor, output);
    return true;
}

// ExpandUserMenuArguments
inline bool ExpandArgumentsText(const Environment& environment, const std::wstring& name, const std::wstring& dosName,
                                const std::wstring& arguments, std::wstring& output, bool* fileNameUsed,
                                const AdvancedData* advanced, bool ignoreEnvironment, const EnvironmentMissing& missing,
                                WideVarError& error, std::wstring* shortUnavailable = nullptr)
{
    ExpandData data;
    data.environment = &environment;
    data.name = name;
    data.dosName = dosName;
    data.fileNameUsed = fileNameUsed;
    data.advanced = advanced;
    std::wstring expanded;
    if (!ExpandText(arguments.c_str(), advanced != nullptr ? UserMenuArgumentVariables : ArgumentVariables, &data, expanded,
                    ignoreEnvironment, missing, error))
        return false;
    if (!data.shortUnavailable.empty()) // IDS_EXECUTE_SHORTNAMEUNAVAILABLE
    {
        if (shortUnavailable != nullptr)
            *shortUnavailable = data.shortUnavailable;
        return false;
    }
    output = std::move(expanded);
    return true;
}

// Why an item does not run (or stops), each with native's message
enum class ProblemKind
{
    None,
    Syntax,             // the arguments' syntax (Error, the expansion's text); the arguments' error positions
    Incompatible,       // IDS_INCOMPATIBLEARGS
    CompareCollision,   // IDS_COMPAREARGSCOLISION
    CompareNeedsBoth,   // IDS_COMPARENEEDSBOTHARGS
    ListOfSelNames,     // User Menu Error: IDS_EMPTYLISTOFSELNAMES or IDS_TOOLONGLISTOFSELNAMES
    ListOfSelFullNames, // IDS_EMPTYLISTOFSELFULLNAMES or IDS_TOOLONGLISTOFSELFULLNAMES
    FullPathLeft,       // IDS_NOTDEFFULLPATHLEFT
    FullPathRight,      // IDS_NOTDEFFULLPATHRIGHT
    FullPathInactive,   // IDS_NOTDEFFULLPATHINACTIVE
    Expansion,          // a run's expansion (Error, its text; nothing when the user stopped at a missing $[NAME])
    TooLong,            // IDS_USRMNUTOOLONGCMDORARGS
    ShortName,          // IDS_EXECUTE_SHORTNAMEUNAVAILABLE with the path (Problem::command)
    Start,              // a run did not start (direct: IDS_EXECERROR with the command and the system's text)
};

struct Problem
{
    ProblemKind kind = ProblemKind::None;
    WideVarError error;     // Syntax, Expansion
    bool listEmpty = false; // ListOfSelNames, ListOfSelFullNames: empty (else too long)
    std::uint32_t startError = 0; // Start
    std::wstring command;   // Start: the command that did not start
};

// The message a problem shows: its title and text ('shown' false: none)
struct ProblemMessage
{
    bool shown = false;
    std::uint32_t titleId = IDS_ERRORTITLE;
    std::uint32_t textId = 0;
    std::wstring argument; // the expansion's variable name at the text's %s
};

inline ProblemMessage MessageOf(const Problem& problem)
{
    ProblemMessage m;
    m.shown = true;
    switch (problem.kind)
    {
    case ProblemKind::Syntax:
    case ProblemKind::Expansion:
        m.shown = ErrorIsShown(problem.error);
        m.textId = ErrorTextId(problem.error.Kind);
        m.argument = problem.error.Argument;
        break;
    case ProblemKind::Incompatible: m.textId = IDS_INCOMPATIBLEARGS; break;
    case ProblemKind::CompareCollision: m.textId = IDS_COMPAREARGSCOLISION; break;
    case ProblemKind::CompareNeedsBoth: m.textId = IDS_COMPARENEEDSBOTHARGS; break;
    case ProblemKind::ListOfSelNames:
        m.titleId = IDS_USERMENUERROR;
        m.textId = problem.listEmpty ? IDS_EMPTYLISTOFSELNAMES : IDS_TOOLONGLISTOFSELNAMES;
        break;
    case ProblemKind::ListOfSelFullNames:
        m.titleId = IDS_USERMENUERROR;
        m.textId = problem.listEmpty ? IDS_EMPTYLISTOFSELFULLNAMES : IDS_TOOLONGLISTOFSELFULLNAMES;
        break;
    case ProblemKind::FullPathLeft: m.titleId = IDS_USERMENUERROR; m.textId = IDS_NOTDEFFULLPATHLEFT; break;
    case ProblemKind::FullPathRight: m.titleId = IDS_USERMENUERROR; m.textId = IDS_NOTDEFFULLPATHRIGHT; break;
    case ProblemKind::FullPathInactive: m.titleId = IDS_USERMENUERROR; m.textId = IDS_NOTDEFFULLPATHINACTIVE; break;
    case ProblemKind::TooLong: m.textId = IDS_USRMNUTOOLONGCMDORARGS; break;
    case ProblemKind::ShortName: m.textId = IDS_EXECUTE_SHORTNAMEUNAVAILABLE; m.argument = problem.command; break;
    case ProblemKind::Start: m.textId = IDS_EXECERROR; m.argument = problem.command; break;
    default: m.shown = false; break;
    }
    return m;
}

// ValidateUserMenuArguments: the arguments' syntax, then the variables they use (incompatible kinds
// and comparison pairs refused)
inline Problem ValidateArguments(const std::wstring& arguments, Validation& validation)
{
    validation = Validation();
    Problem problem;
    const auto resolve = [](const wchar_t* name, int nameLength, bool, int, std::wstring&, int&) {
        return sally::unicode::FindWideVarEntry(UserMenuArgumentVariables, name, nameLength) != nullptr
                   ? sally::unicode::WideVarResolveResult::Found
                   : sally::unicode::WideVarResolveResult::NotFound;
    };
    const auto ignore = [](const WideVarError&) { return true; };
    if (!sally::unicode::ExpandWideVarStringCore(arguments.c_str(), true, resolve, nullptr, nullptr, false, nullptr, 0,
                                                 (std::numeric_limits<size_t>::max)(), &problem.error, ignore))
    {
        problem.kind = ProblemKind::Syntax;
        return problem;
    }
    problem.error = WideVarError();
    std::wstring ignored;
    WideVarError ignoredError;
    ExpandText(arguments.c_str(), UserMenuValidationVariables, &validation, ignored, true, {}, ignoredError);
    if (validation.mustHandleItemsAsGroup && validation.mustHandleItemsOneByOne)
        problem.kind = ProblemKind::Incompatible;
    else if (validation.usedCompareType == 5)
        problem.kind = ProblemKind::CompareCollision;
    else if (validation.usedCompareType != 0 &&
             (!validation.usedCompareLeftOrActive || !validation.usedCompareRightOrInactive))
        problem.kind = ProblemKind::CompareNeedsBoth;
    return problem;
}

// CMainWindow::UserMenu's checks before any run: the arguments (ValidateUserMenuArguments), then the
// values they use that are missing (the lists, the panels' paths). The comparison pairs come next
// (CompareStep) when validation.usedCompareType is not 0.
inline Problem CheckItem(const UserMenuItemValue& item, const AdvancedData& advanced, Validation& validation)
{
    Problem problem = ValidateArguments(item.arguments, validation);
    if (problem.kind != ProblemKind::None)
        return problem;
    if (validation.usesListOfSelNames && advanced.listOfSelNames.empty())
    {
        problem.kind = ProblemKind::ListOfSelNames;
        problem.listEmpty = advanced.listOfSelNamesIsEmpty;
    }
    else if (validation.usesListOfSelFullNames && advanced.listOfSelFullNames.empty())
    {
        problem.kind = ProblemKind::ListOfSelFullNames;
        problem.listEmpty = advanced.listOfSelFullNamesIsEmpty;
    }
    else if (validation.usesFullPathLeft && advanced.fullPathLeft.empty())
        problem.kind = ProblemKind::FullPathLeft;
    else if (validation.usesFullPathRight && advanced.fullPathRight.empty())
        problem.kind = ProblemKind::FullPathRight;
    else if (validation.usesFullPathInactive && advanced.FullPathInactive().empty())
        problem.kind = ProblemKind::FullPathInactive;
    return problem;
}

// The comparison pair's names (UserMenu's switch over usedCompareType): whether files or directories
// must be asked first (the file-or-directory pairs with no name at all: IDS_COMPAREFILESORDIRS), then,
// with 'namesAreDirs' the answer, the names swapped or cleared, what is compared, and whether the
// Choose Files to Compare dialog shows ('showNames': Configuration.CnfrmShowNamesToCompare)
struct CompareStep
{
    bool askFilesOrDirectories = false;
    bool comparingFiles = true;
    bool dialog = false;
};

inline bool CompareAsksFilesOrDirectories(const Validation& validation, const AdvancedData& advanced)
{
    return (validation.usedCompareType == 6 || validation.usedCompareType == 7) && advanced.compareName1.empty() &&
           advanced.compareName2.empty();
}

inline CompareStep ResolveCompare(const Validation& validation, AdvancedData& advanced, bool showNames)
{
    CompareStep step;
    bool swapNames = false, clearNames = false;
    switch (validation.usedCompareType)
    {
    case 1:
        swapNames = advanced.compareNamesReversed;
        clearNames = advanced.compareNamesAreDirs;
        break;
    case 2:
        clearNames = advanced.compareNamesAreDirs;
        break;
    case 3:
        step.comparingFiles = false;
        swapNames = advanced.compareNamesReversed;
        clearNames = !advanced.compareNamesAreDirs;
        break;
    case 4:
        step.comparingFiles = false;
        clearNames = !advanced.compareNamesAreDirs;
        break;
    case 6:
        step.comparingFiles = !advanced.compareNamesAreDirs;
        swapNames = advanced.compareNamesReversed;
        break;
    case 7:
        step.comparingFiles = !advanced.compareNamesAreDirs;
        break;
    }
    if (clearNames)
    {
        advanced.compareName1.clear();
        advanced.compareName2.clear();
    }
    else if (swapNames)
        std::swap(advanced.compareName1, advanced.compareName2);
    step.dialog = showNames || advanced.compareName1.empty() || advanced.compareName2.empty();
    return step;
}

// CheckIfCanBeExecuted: the command line's limit (Windows 7 and later): 8191 through the shell, else
// 32764, with the space between the command and its arguments
inline bool CanBeExecuted(bool throughShell, size_t commandLength, size_t argumentsLength)
{
    const size_t length = commandLength + argumentsLength + 1;
    return throughShell ? length <= 8191 : length <= 32764; // ;! TODO hard-coded Windows limits (cmd.exe's, ShellExecuteEx's), applied on every platform
}

// The items a run walks: GetNextFileFromPanel's are the panel's folder, then the selected items' names
// in the panel's order, or (nothing selected) the caret's name, empty on ".." or in an empty panel;
// the Find window's found items each have their own folder ('paths', when given)
struct Files
{
    std::wstring path;
    std::vector<std::wstring> names;
    std::vector<std::wstring> paths; // each name's folder; empty: 'path' for all
    const std::wstring& PathOf(size_t index) const { return index < paths.size() ? paths[index] : path; }
};

// One run: the expanded command, its arguments (through the shell: in 'command', after a space) and
// the initial directory
struct Run
{
    std::wstring command, arguments, initDir;
};

// ExpandCommand2: a run's command, arguments and initial directory for the item 'longName' in 'path'
// (empty 'path': the command alone). False with the problem.
inline bool ExpandRun(const Environment& environment, const UserMenuItemValue& item, const std::wstring& path,
                      const std::wstring& longName, const AdvancedData* advanced, bool ignoreEnvironment,
                      const EnvironmentMissing& missing, Run& run, bool& fileNameUsed, Problem& problem)
{
    fileNameUsed = false;
    run = Run();
    std::wstring command;
    if (!ExpandCommandText(environment, item.command, command, ignoreEnvironment, missing, problem.error))
    {
        problem.kind = ProblemKind::Expansion;
        return false;
    }
    const PathFlavor flavor = environment.flavor;
    const wchar_t sep = PathSeparator(flavor);
    const auto shortOf = [&](const std::wstring& p) { return environment.shortPath ? environment.shortPath(p) : p; };
    if (path.empty())
    {
        if (!CanBeExecuted(item.throughShell, command.length(), 0))
        {
            problem.kind = ProblemKind::TooLong;
            return false;
        }
        run.command = std::move(command);
        return true;
    }
    std::wstring fileName = path;
    if (!fileName.empty() && fileName.back() == sep && !(flavor == PathFlavor::Posix && fileName.size() == 1))
        fileName.pop_back();
    std::wstring dosName;
    if (!longName.empty())
    {
        detail::AppendName(flavor, fileName, longName);
        dosName = shortOf(fileName);
    }
    else
    {
        if (flavor == PathFlavor::Windows && fileName.length() == 2 && fileName[1] == L':')
            fileName.push_back(L'\\'); // a drive's root
        dosName = shortOf(fileName);
        if (!dosName.empty())
            detail::AddSeparator(flavor, dosName);
        detail::AddSeparator(flavor, fileName);
    }
    std::wstring arguments, initDir, shortUnavailable;
    if (!ExpandArgumentsText(environment, fileName, dosName, item.arguments, arguments, &fileNameUsed, advanced,
                             ignoreEnvironment, missing, problem.error, &shortUnavailable) ||
        !ExpandInitDirText(environment, fileName, dosName, item.initDir, initDir, ignoreEnvironment, missing, problem.error))
    {
        problem.kind = shortUnavailable.empty() ? ProblemKind::Expansion : ProblemKind::ShortName;
        problem.command = shortUnavailable;
        return false;
    }
    if (!CanBeExecuted(item.throughShell, command.length(), arguments.length()))
    {
        problem.kind = ProblemKind::TooLong;
        return false;
    }
    run.initDir = std::move(initDir);
    if (!item.throughShell)
    {
        run.command = std::move(command);
        run.arguments = std::move(arguments);
    }
    else
        run.command = command + L' ' + arguments;
    return true;
}

// What a run does: direct, start it (false with the system's error: the walk stops); through the
// shell, add it to the script (false when it cannot be written)
using StartRun = std::function<bool(const Run& run, std::uint32_t& error)>;

struct Outcome
{
    Problem problem;
    std::vector<Run> runs;       // the runs started or written
    bool clearSelection = false; // the walk went past the last item: the panel's selection cleared
};

// CMainWindow::UserMenu's walk, after its checks and the names to compare: each item expanded
// (the first run asks about a missing $[NAME] through 'missing', later ones take it empty), a run
// for the first item and for each one whose arguments used a file variable or whose initial
// directory changed, only the first with a group variable; direct runs lose the quotes around the
// whole command. A problem stops the walk.
inline Outcome WalkItems(const UserMenuItemValue& item, const Files& files, const AdvancedData& advanced,
                         const Validation& validation, const Environment& environment, const EnvironmentMissing& missing,
                         const StartRun& start)
{
    Outcome outcome;
    std::wstring initDir, prevInitDir;
    bool firstRound = true;
    for (size_t index = 0;; index++)
    {
        if (index >= files.names.size())
        {
            outcome.clearSelection = true; // GetNextFileFromPanel past the end: SetSel(FALSE, -1)
            break;
        }
        prevInitDir = initDir;
        Run run;
        bool fileNameUsed = false;
        if (!ExpandRun(environment, item, files.PathOf(index), files.names[index], &advanced, !firstRound, missing, run,
                       fileNameUsed, outcome.problem))
        {
            initDir.clear();
            break;
        }
        initDir = run.initDir;
        if (firstRound || fileNameUsed || initDir != prevInitDir)
        {
            if (!item.throughShell && run.command.length() > 1 && run.command.front() == L'"' && run.command.back() == L'"')
            {
                run.command.erase(run.command.begin());
                run.command.pop_back();
            }
            std::uint32_t error = 0;
            if (start && !start(run, error))
            {
                outcome.problem.kind = ProblemKind::Start;
                outcome.problem.startError = error;
                outcome.problem.command = run.command;
                if (outcome.problem.command.length() > 516)
                    outcome.problem.command.replace(513, std::wstring::npos, L"...");
                break;
            }
            outcome.runs.push_back(std::move(run));
        }
        firstRound = false;
        if (validation.mustHandleItemsAsGroup)
            break; // one run for all the selected items
    }
    return outcome;
}

// The environment variables the first run will ask about, in the order it asks (the command, the
// arguments, the initial directory), up to the first error that stops it
inline std::vector<WideVarError> FirstRunMissingEnvironment(const UserMenuItemValue& item, const Files& files,
                                                            const AdvancedData& advanced, const Environment& environment)
{
    std::vector<WideVarError> asked;
    const EnvironmentMissing record = [&asked](const WideVarError& error) {
        asked.push_back(error);
        return true;
    };
    Run run;
    bool used = false;
    Problem problem;
    ExpandRun(environment, item, files.PathOf(0), files.names.empty() ? std::wstring() : files.names.front(), &advanced, false,
              record, run, used, problem);
    return asked;
}

// AppendUserMenuArgument: a name added to a list of names (a space between; quoted when it holds a
// space); false when the list would pass 'maxLength'
inline bool AppendListName(std::wstring& list, const std::wstring& name, size_t maxLength)
{
    const bool quote = name.find(L' ') != std::wstring::npos;
    const size_t required = (list.empty() ? 0 : 1) + (quote ? 2 : 0) + name.size();
    if (required > maxLength || list.size() > maxLength - required)
        return false;
    if (!list.empty())
        list.push_back(L' ');
    if (quote)
        list.push_back(L'"');
    list.append(name);
    if (quote)
        list.push_back(L'"');
    return true;
}

inline AdvancedData FindSelectionData(const std::vector<commands::UserMenuFile>& files, wchar_t separator)
{
    AdvancedData data;
    data.inactiveIsRight = false;
    data.listOfSelNamesIsEmpty = data.listOfSelFullNamesIsEmpty = files.empty();
    const auto fullName = [separator](const commands::UserMenuFile& file)
    {
        auto path = file.Path;
        if (!path.empty() && path.back() != separator)
            path += separator;
        return path + file.Name;
    };
    for (const bool full : {false, true})
    {
        auto& list = full ? data.listOfSelFullNames : data.listOfSelNames;
        for (const auto& file : files)
            if (!AppendListName(list, full ? fullName(file) : file.Name, ArgumentsMaxLength))
            {
                list.clear();
                break;
            }
    }
    if (files.size() == 1 || (files.size() == 2 && files[0].IsDirectory == files[1].IsDirectory))
    {
        data.compareNamesAreDirs = files[0].IsDirectory;
        data.compareName1 = fullName(files[0]);
        if (files.size() == 2)
            data.compareName2 = fullName(files[1]);
    }
    return data;
}

// A panel as the CM_USERMENU_MIN..MAX command reads it: its folder and its rows in the panel's order
// (directories first, ".." the first of them)
struct PanelRow
{
    std::wstring name;
    bool directory = false;
    bool selected = false; // never ".."
};

struct PanelState
{
    bool disk = false; // a disk folder (else an archive or a plugin's file system)
    std::wstring path;
    std::vector<PanelRow> rows;
    int caret = 0;
    bool upDir = false; // the first row is ".."
};

namespace detail
{
// one of the lists (the names, or the full names) of the selected rows or of the caret's one
inline void BuildList(const PanelState& panel, PathFlavor flavor, bool fullNames, std::wstring& list, bool& isEmpty)
{
    list.clear();
    bool smallBuf = false;
    const int count = static_cast<int>(panel.rows.size());
    const auto value = [&](const PanelRow& row) {
        if (!fullNames)
            return row.name;
        std::wstring full = panel.path;
        AppendName(flavor, full, row.name);
        return full;
    };
    int selected = 0;
    for (const PanelRow& row : panel.rows)
        selected += row.selected ? 1 : 0;
    if (selected > 0)
    {
        int i;
        for (i = 0; i < count; i++)
            if (panel.rows[static_cast<size_t>(i)].selected && !AppendListName(list, value(panel.rows[static_cast<size_t>(i)]), ArgumentsMaxLength))
                break;
        smallBuf = i < count;
    }
    else
    {
        const int index = panel.caret;
        if (index >= 0 && index < count && (index != 0 || !panel.upDir))
            smallBuf = !AppendListName(list, value(panel.rows[static_cast<size_t>(index)]), ArgumentsMaxLength);
    }
    if (smallBuf)
    {
        list.clear();
        isEmpty = false;
    }
    else
        isEmpty = list.empty();
}

inline bool SameNameNoCase(const std::wstring& a, const std::wstring& b, PathFlavor flavor)
{
    if (a.size() != b.size())
        return false;
    if (flavor == PathFlavor::Posix)
        return a == b;
    for (size_t i = 0; i < a.size(); i++)
        if (std::towlower(a[i]) != std::towlower(b[i]))
            return false;
    return true;
}
} // namespace detail

// The CM_USERMENU_MIN..MAX command's values (CUserMenuAdvancedData) from the active panel and the
// other one: the lists of the selected names (or the caret's), the disk panels' paths with their
// separator, the names to compare (two selected items of a kind; one selected and the caret's; the
// selected or caret's item with the other panel's single selected one, else the item of its name
// there). 'sameName' compares two names as the file system does (Windows: without case).
inline AdvancedData BuildAdvancedData(const PanelState& active, const PanelState& inactive, bool activeIsLeft, PathFlavor flavor,
                                      const std::function<bool(const std::wstring&, const std::wstring&)>& sameName = {})
{
    AdvancedData data;
    detail::BuildList(active, flavor, false, data.listOfSelNames, data.listOfSelNamesIsEmpty);
    detail::BuildList(active, flavor, true, data.listOfSelFullNames, data.listOfSelFullNamesIsEmpty);
    const PanelState& left = activeIsLeft ? active : inactive;
    const PanelState& right = activeIsLeft ? inactive : active;
    if (left.disk)
    {
        data.fullPathLeft = left.path;
        detail::AddSeparator(flavor, data.fullPathLeft);
    }
    if (right.disk)
    {
        data.fullPathRight = right.path;
        detail::AddSeparator(flavor, data.fullPathRight);
    }
    data.inactiveIsRight = activeIsLeft;

    const auto selectedRows = [](const PanelState& panel, int max) {
        std::vector<int> rows;
        for (int i = 0; i < static_cast<int>(panel.rows.size()) && static_cast<int>(rows.size()) < max; i++)
            if (panel.rows[static_cast<size_t>(i)].selected)
                rows.push_back(i);
        return rows;
    };
    const auto isDir = [](const PanelState& panel, int i) { return panel.rows[static_cast<size_t>(i)].directory; };
    const int focus = active.caret;
    const bool focusOnUpDir = focus == 0 && !active.rows.empty() && active.upDir;
    const std::vector<int> indexes = selectedRows(active, 3);
    const int selCount = static_cast<int>(indexes.size());
    const std::vector<int> tgtIndexes = inactive.disk ? selectedRows(inactive, 2) : std::vector<int>();
    const int tgtSelCount = static_cast<int>(tgtIndexes.size());
    int f1 = -1, f2 = -1;
    bool f2FromInactive = false;
    if (selCount == 2)
    {
        if (isDir(active, indexes[0]) == isDir(active, indexes[1]))
        {
            f1 = indexes[0];
            f2 = indexes[1];
            data.compareNamesAreDirs = isDir(active, indexes[0]);
        }
    }
    else if (selCount == 1)
    {
        f1 = indexes[0];
        data.compareNamesAreDirs = isDir(active, indexes[0]);
        if (!focusOnUpDir && focus != indexes[0] && tgtSelCount != 1 && focus >= 0 &&
            focus < static_cast<int>(active.rows.size()) && isDir(active, focus) == data.compareNamesAreDirs)
            f2 = focus;
    }
    else if (selCount == 0 && !focusOnUpDir && focus >= 0 && focus < static_cast<int>(active.rows.size()))
    {
        f1 = focus;
        data.compareNamesAreDirs = isDir(active, focus);
    }
    if (f1 != -1 && f2 == -1)
    {
        if (tgtSelCount == 1 && isDir(inactive, tgtIndexes[0]) == data.compareNamesAreDirs)
        {
            f2 = tgtIndexes[0];
            f2FromInactive = true;
        }
        else if (inactive.disk)
        {
            const std::wstring& name1 = active.rows[static_cast<size_t>(f1)].name;
            for (int i = 0; i < static_cast<int>(inactive.rows.size()); i++)
            {
                const std::wstring& name = inactive.rows[static_cast<size_t>(i)].name;
                const bool same = sameName ? sameName(name, name1) : detail::SameNameNoCase(name, name1, flavor);
                if (same)
                {
                    if (isDir(inactive, i) == data.compareNamesAreDirs)
                    {
                        f2 = i;
                        f2FromInactive = true;
                    }
                    break;
                }
            }
        }
    }
    if (f1 != -1)
    {
        data.compareName1 = active.path;
        detail::AppendName(flavor, data.compareName1, active.rows[static_cast<size_t>(f1)].name);
    }
    if (f2 != -1)
    {
        const PanelState& owner = f2FromInactive ? inactive : active;
        data.compareName2 = owner.path;
        detail::AppendName(flavor, data.compareName2, owner.rows[static_cast<size_t>(f2)].name);
        if (f2FromInactive && !activeIsLeft)
            data.compareNamesReversed = true;
    }
    if (!data.compareName1.empty() && data.compareName2.empty() && !activeIsLeft)
        data.compareNamesReversed = true;
    return data;
}

// GetNextFileFromPanel's items for the active panel
inline Files PanelFiles(const PanelState& panel)
{
    Files files;
    files.path = panel.path;
    for (const PanelRow& row : panel.rows)
        if (row.selected)
            files.names.push_back(row.name);
    if (files.names.empty())
    {
        const int index = panel.caret;
        const int count = static_cast<int>(panel.rows.size());
        files.names.push_back(index < 0 || index >= count || (index == 0 && panel.upDir) ? std::wstring()
                                                                                         : panel.rows[static_cast<size_t>(index)].name);
    }
    return files;
}

// What "Execute through shell" writes for a run, native's batch file lines (before the OEM code
// page): a drive's initial directory as "@C:" and "@cd "C:\dir"", then "call <command line>"
inline std::vector<std::wstring> BatchLines(const Run& run)
{
    std::vector<std::wstring> lines;
    if (run.initDir.length() >= 2 && run.initDir[1] == L':')
    {
        lines.push_back(L"@" + run.initDir.substr(0, 2));
        lines.push_back(L"@cd \"" + run.initDir + L"\"");
    }
    lines.push_back(L"call " + run.command);
    return lines;
}

// A text for the POSIX shell inside single quotes ('\'' for a quote)
inline std::wstring ShellQuote(const std::wstring& text)
{
    std::wstring quoted = L"'";
    for (wchar_t c : text)
    {
        if (c == L'\'')
            quoted += L"'\\''";
        else
            quoted += c;
    }
    return quoted + L"'";
}

// The POSIX build's script for "Execute through shell" (run by /bin/sh): it removes itself, then for
// each run goes to its initial directory and runs its command line as written (the shell's quoting,
// as cmd's is the batch file's); with 'keepOpen' ("Open shell window" without "Close shell window")
// the user's shell takes over at the end, so the terminal stays
inline std::wstring ShellScript(const std::vector<Run>& runs, bool keepOpen)
{
    std::wstring script = L"rm -f -- \"$0\"\n";
    for (const Run& run : runs)
    {
        if (!run.initDir.empty())
            script += L"cd -- " + ShellQuote(run.initDir) + L"\n";
        script += run.command + L"\n";
    }
    if (keepOpen)
        script += L"exec \"${SHELL:-/bin/sh}\"\n";
    return script;
}
} // namespace sally::usermenu
