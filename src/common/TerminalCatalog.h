// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "CommandShellFlow.h"
#include "SalCommandLine.h"

#include <cwctype>
#include <functional>
#include <string>
#include <vector>

enum class TerminalPlatform
{
    Linux,
    Mac,
};

struct TerminalInfo
{
    std::wstring id;
    std::wstring name;
    std::wstring path;
    bool application = false;
};

struct TerminalCatalog
{
    std::vector<TerminalInfo> terminals;
    int systemDefault = -1;
};

struct TerminalLookup
{
    std::function<std::wstring(const std::wstring& name)> variable;
    std::function<std::wstring(const std::wstring& program)> findOnPath;
    std::function<bool(const std::wstring& path, std::wstring& text)> readText;
    std::function<std::wstring(const std::wstring& path)> realPath;
    std::function<bool(const std::wstring& path)> exists;
};

namespace terminal_catalog_detail
{
struct Known
{
    const wchar_t* id;
    const wchar_t* name;
    const wchar_t* desktopId;
    const wchar_t* before;
    const wchar_t* flag;
};

inline const std::vector<Known>& LinuxTerminals()
{
    static const std::vector<Known> table = {
        {L"ptyxis", L"Ptyxis", L"org.gnome.Ptyxis.desktop", L"--new-window", L"--working-directory="},
        {L"gnome-terminal", L"GNOME Terminal", L"org.gnome.Terminal.desktop", L"", L"--working-directory="},
        {L"kgx", L"GNOME Console", L"org.gnome.Console.desktop", L"", L"--working-directory="},
        {L"konsole", L"Konsole", L"org.kde.konsole.desktop", L"", L"--workdir"},
        {L"xfce4-terminal", L"Xfce Terminal", L"xfce4-terminal.desktop", L"", L"--working-directory="},
        {L"mate-terminal", L"MATE Terminal", L"mate-terminal.desktop", L"", L"--working-directory="},
        {L"tilix", L"Tilix", L"com.gexperts.Tilix.desktop", L"", L"--working-directory="},
        {L"terminator", L"Terminator", L"terminator.desktop", L"", L"--working-directory="},
        {L"kitty", L"kitty", L"kitty.desktop", L"", L"--directory"},
        {L"alacritty", L"Alacritty", L"Alacritty.desktop", L"", L"--working-directory"},
        {L"wezterm", L"WezTerm", L"org.wezfurlong.wezterm.desktop", L"start", L"--cwd"},
        {L"foot", L"foot", L"foot.desktop", L"", L"--working-directory="},
        {L"xterm", L"XTerm", L"xterm.desktop", L"", L""},
    };
    return table;
}

inline const Known* KnownById(const std::wstring& id)
{
    for (const Known& k : LinuxTerminals())
        if (id == k.id)
            return &k;
    return nullptr;
}

inline std::wstring BaseName(const std::wstring& path)
{
    const size_t slash = path.find_last_of(L'/');
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

inline std::wstring Trim(const std::wstring& s)
{
    size_t a = 0, b = s.size();
    while (a < b && std::iswspace(s[a]))
        a++;
    while (b > a && std::iswspace(s[b - 1]))
        b--;
    return s.substr(a, b - a);
}

inline std::vector<std::wstring> Lines(const std::wstring& text)
{
    std::vector<std::wstring> lines;
    size_t start = 0;
    while (start <= text.size())
    {
        size_t end = text.find(L'\n', start);
        if (end == std::wstring::npos)
            end = text.size();
        lines.push_back(Trim(text.substr(start, end - start)));
        start = end + 1;
    }
    return lines;
}

inline std::vector<std::wstring> Split(const std::wstring& s, wchar_t separator)
{
    std::vector<std::wstring> parts;
    size_t start = 0;
    for (;;)
    {
        const size_t end = s.find(separator, start);
        const std::wstring part = s.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
        if (!part.empty())
            parts.push_back(part);
        if (end == std::wstring::npos)
            return parts;
        start = end + 1;
    }
}

inline std::wstring Lower(std::wstring s)
{
    for (wchar_t& c : s)
        c = static_cast<wchar_t>(std::towlower(c));
    return s;
}

inline std::vector<std::wstring> TerminalListFiles(const TerminalLookup& lookup)
{
    std::vector<std::wstring> folders;
    std::wstring configHome = lookup.variable(L"XDG_CONFIG_HOME");
    if (configHome.empty() && !lookup.variable(L"HOME").empty())
        configHome = lookup.variable(L"HOME") + L"/.config";
    if (!configHome.empty())
        folders.push_back(configHome);
    std::wstring configDirs = lookup.variable(L"XDG_CONFIG_DIRS");
    if (configDirs.empty())
        configDirs = L"/etc/xdg";
    for (const std::wstring& dir : Split(configDirs, L':'))
        folders.push_back(dir);
    const std::vector<std::wstring> desktops = Split(lookup.variable(L"XDG_CURRENT_DESKTOP"), L':');
    std::vector<std::wstring> files;
    for (const std::wstring& folder : folders)
    {
        for (const std::wstring& desktop : desktops)
            files.push_back(folder + L"/" + Lower(desktop) + L"-xdg-terminals.list");
        files.push_back(folder + L"/xdg-terminals.list");
    }
    return files;
}
}

inline TerminalCatalog DetectTerminals(TerminalPlatform platform, const TerminalLookup& lookup)
{
    using namespace terminal_catalog_detail;
    TerminalCatalog catalog;
    if (platform == TerminalPlatform::Mac)
    {
        std::wstring open = lookup.findOnPath ? lookup.findOnPath(L"open") : std::wstring();
        if (open.empty())
            open = L"/usr/bin/open";
        catalog.terminals.push_back({L"Terminal", L"Terminal", open, true});
        if (lookup.exists(L"/Applications/iTerm.app"))
            catalog.terminals.push_back({L"iTerm", L"iTerm", open, true});
        catalog.systemDefault = 0;
        return catalog;
    }

    for (const Known& k : LinuxTerminals())
    {
        const std::wstring path = lookup.findOnPath(k.id);
        if (!path.empty())
            catalog.terminals.push_back({k.id, k.name, path});
    }
    auto indexOf = [&catalog](const std::wstring& id) {
        for (size_t i = 0; i < catalog.terminals.size(); i++)
            if (catalog.terminals[i].id == id)
                return static_cast<int>(i);
        return -1;
    };
    auto launcher = [&catalog](const std::wstring& id, const std::wstring& path) {
        catalog.terminals.insert(catalog.terminals.begin(), {id, id, path});
        catalog.systemDefault = 0;
    };

    const std::wstring terminal = lookup.variable(L"TERMINAL");
    if (!terminal.empty())
    {
        const std::wstring path = terminal.find(L'/') != std::wstring::npos ? terminal : lookup.findOnPath(terminal);
        if (!path.empty())
        {
            const int index = indexOf(BaseName(terminal));
            if (index >= 0)
                catalog.systemDefault = index;
            else
                launcher(BaseName(terminal), path);
            return catalog;
        }
    }
    for (const std::wstring& file : TerminalListFiles(lookup))
    {
        std::wstring text;
        if (!lookup.readText(file, text))
            continue;
        for (std::wstring line : Lines(text))
        {
            if (line.empty() || line[0] == L'#' || line[0] == L'-')
                continue;
            if (line[0] == L'+')
                line.erase(0, 1);
            line = line.substr(0, line.find(L':'));
            for (const Known& k : LinuxTerminals())
                if (line == k.desktopId && indexOf(k.id) >= 0)
                {
                    catalog.systemDefault = indexOf(k.id);
                    return catalog;
                }
        }
    }
    {
        std::wstring configHome = lookup.variable(L"XDG_CONFIG_HOME");
        if (configHome.empty() && !lookup.variable(L"HOME").empty())
            configHome = lookup.variable(L"HOME") + L"/.config";
        std::wstring text;
        if (!configHome.empty() && lookup.readText(configHome + L"/kdeglobals", text))
        {
            bool general = false;
            for (const std::wstring& line : Lines(text))
            {
                if (!line.empty() && line[0] == L'[')
                    general = line == L"[General]";
                else if (general && line.rfind(L"TerminalApplication=", 0) == 0)
                {
                    const std::vector<std::wstring> words = Split(line.substr(20), L' ');
                    const int index = words.empty() ? -1 : indexOf(BaseName(words[0]));
                    if (index >= 0)
                    {
                        catalog.systemDefault = index;
                        return catalog;
                    }
                }
            }
        }
    }
    const std::wstring exec = lookup.findOnPath(L"xdg-terminal-exec");
    if (!exec.empty())
    {
        launcher(L"xdg-terminal-exec", exec);
        return catalog;
    }
    const std::wstring alternative = lookup.findOnPath(L"x-terminal-emulator");
    if (!alternative.empty())
    {
        std::wstring name = BaseName(lookup.realPath(alternative));
        const std::wstring wrapper = L".wrapper";
        if (name.size() > wrapper.size() && name.compare(name.size() - wrapper.size(), wrapper.size(), wrapper) == 0)
            name.resize(name.size() - wrapper.size());
        const int index = indexOf(name);
        if (index >= 0)
            catalog.systemDefault = index;
        else
            launcher(L"x-terminal-emulator", alternative);
        return catalog;
    }
    if (!catalog.terminals.empty())
        catalog.systemDefault = 0;
    return catalog;
}

inline const TerminalInfo* TerminalFor(const TerminalCatalog& catalog, const ShellTarget& target)
{
    if (target.kind == ShellTargetKind::SystemTerminal)
        return catalog.systemDefault >= 0 ? &catalog.terminals[static_cast<size_t>(catalog.systemDefault)] : nullptr;
    if (target.kind == ShellTargetKind::Terminal)
        for (const TerminalInfo& t : catalog.terminals)
            if (t.id == target.profileName)
                return &t;
    return nullptr;
}

inline std::vector<ShellChoice> TerminalShellChoices(const TerminalCatalog& catalog, const std::wstring& systemDefaultLabel)
{
    std::vector<ShellChoice> choices;
    ShellTarget system;
    system.kind = ShellTargetKind::SystemTerminal;
    std::wstring label = systemDefaultLabel;
    const size_t at = label.find(L"%s");
    if (at != std::wstring::npos)
        label.replace(at, 2, catalog.systemDefault >= 0 ? catalog.terminals[static_cast<size_t>(catalog.systemDefault)].name : std::wstring());
    choices.push_back({system, label});
    for (const TerminalInfo& t : catalog.terminals)
    {
        ShellTarget target;
        target.kind = ShellTargetKind::Terminal;
        target.profileName = t.id;
        choices.push_back({target, t.name});
    }
    return choices;
}

inline std::wstring TerminalCommandLine(const TerminalInfo& terminal, const std::wstring& folder)
{
    using namespace terminal_catalog_detail;
    std::wstring line = L"\"" + terminal.path + L"\"";
    if (terminal.application)
    {
        line += L" -a " + SalQuoteCommandLineArgument(terminal.id);
        if (!folder.empty())
            line += L" " + SalQuoteCommandLineArgument(folder);
        return line;
    }
    const Known* known = KnownById(terminal.id);
    if (known == nullptr)
        return line;
    if (known->before[0] != 0)
        line += L" " + std::wstring(known->before);
    const std::wstring flag = known->flag;
    if (flag.empty() || folder.empty())
        return line;
    if (flag.back() == L'=')
        line += L" " + SalQuoteCommandLineArgument(flag + folder);
    else
        line += L" " + flag + L" " + SalQuoteCommandLineArgument(folder);
    return line;
}

inline const wchar_t* TerminalRunFlag(const std::wstring& id)
{
    static const wchar_t* const flags[][2] = {
        {L"ptyxis", L"--"},      {L"gnome-terminal", L"--"}, {L"kgx", L"--"},          {L"konsole", L"-e"},
        {L"xfce4-terminal", L"-x"}, {L"mate-terminal", L"-x"}, {L"tilix", L"--command="}, {L"terminator", L"-x"},
        {L"kitty", L""},         {L"alacritty", L"-e"},      {L"wezterm", L"--"},      {L"foot", L""},
        {L"xterm", L"-e"},       {L"xdg-terminal-exec", L""},
    };
    for (const auto& flag : flags)
        if (id == flag[0])
            return flag[1];
    return L"-e";
}

inline const wchar_t* TerminalTitleFlag(const std::wstring& id)
{
    static const wchar_t* const flags[][2] = {
        {L"gnome-terminal", L"--title="}, {L"kgx", L"--title="},       {L"xfce4-terminal", L"--title="},
        {L"mate-terminal", L"--title="},  {L"tilix", L"--title="},     {L"terminator", L"--title="},
        {L"kitty", L"--title"},           {L"alacritty", L"--title"},  {L"foot", L"--title="},
        {L"xterm", L"-T"},                {L"x-terminal-emulator", L"-T"},
    };
    for (const auto& flag : flags)
        if (id == flag[0])
            return flag[1];
    return L"";
}

inline std::wstring TerminalRunCommandLine(const TerminalInfo& terminal, const std::wstring& folder,
                                           const std::vector<std::wstring>& command, const std::wstring& title = std::wstring())
{
    std::wstring line = TerminalCommandLine(terminal, folder);
    if (command.empty())
        return line;
    if (terminal.application)
        return line + L" " + SalQuoteCommandLineArgument(command.back());
    const std::wstring titleFlag = TerminalTitleFlag(terminal.id);
    if (!title.empty() && !titleFlag.empty())
    {
        if (titleFlag.back() == L'=')
            line += L" " + SalQuoteCommandLineArgument(titleFlag + title);
        else
            line += L" " + titleFlag + L" " + SalQuoteCommandLineArgument(title);
    }
    const std::wstring flag = TerminalRunFlag(terminal.id);
    if (!flag.empty() && flag.back() == L'=')
    {
        std::wstring joined;
        for (const std::wstring& word : command)
            joined += (joined.empty() ? L"" : L" ") + SalQuoteCommandLineArgument(word);
        return line + L" " + SalQuoteCommandLineArgument(flag + joined);
    }
    if (!flag.empty())
        line += L" " + flag;
    for (const std::wstring& word : command)
        line += L" " + SalQuoteCommandLineArgument(word);
    return line;
}
