// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <string>
#include <vector>

#include "../../common/CommandLineParser.h"

namespace sally::qt
{
class QtStartupContext
{
public:
    static QtStartupContext FromArguments(int argc, char* argv[])
    {
        QtStartupContext context;
        context.arguments_.reserve(static_cast<std::size_t>(argc));
        bool afterExtensionOption = false;
        for (int index = 0; index < argc; ++index)
        {
            const std::string argument = argv[index] != nullptr ? argv[index] : "";
            const bool wasAfterExtensionOption = afterExtensionOption;
            afterExtensionOption = false;
            if (argument == "--qt-theme" && index + 1 < argc && argv[index + 1] != nullptr)
            {
                context.darkTheme_ = std::string(argv[++index]) == "dark";
                context.themeGiven_ = true;
            }
            else if (argument == "--qt-language" && index + 1 < argc && argv[index + 1] != nullptr)
            {
                const std::string language = argv[++index];
                context.language_.assign(language.begin(), language.end());
            }
            else if (argument == "--qt-split" && index + 1 < argc && argv[index + 1] != nullptr)
            {
                context.splitPercent_ = std::atof(argv[++index]);
            }
            else if ((argument == "--qt-directory-line" || argument == "--qt-status-line") && index + 1 < argc &&
                     argv[index + 1] != nullptr)
            {
                (argument == "--qt-directory-line" ? context.directoryLine_ : context.statusLine_) =
                    std::atoi(argv[++index]) != 0 ? 1 : 0;
            }
            else if ((argument == "--qt-drive-bar2" || argument == "--qt-plugin-bar" || argument == "--qt-user-menu-bar" ||
                      argument == "--qt-user-menu-labels" || argument == "--qt-hot-paths-bar" ||
                      argument == "--qt-middle-bar" || argument == "--qt-command-line") &&
                     index + 1 < argc && argv[index + 1] != nullptr)
            {
                int& flag = argument == "--qt-drive-bar2"       ? context.driveBar2_
                            : argument == "--qt-plugin-bar"     ? context.pluginBar_
                            : argument == "--qt-user-menu-bar" ? context.userMenuBar_
                            : argument == "--qt-hot-paths-bar" ? context.hotPathsBar_
                            : argument == "--qt-middle-bar" ? context.middleToolBar_
                            : argument == "--qt-command-line" ? context.commandLine_
                                                                : context.userMenuLabels_;
                flag = std::atoi(argv[++index]) != 0 ? 1 : 0;
            }
            else if (argument == "--qt-command-history" && index + 1 < argc && argv[index + 1] != nullptr)
            {
                context.commandHistorySet_ = true;
                context.commandHistory_.clear();
                const std::string lines = argv[++index];
                size_t begin = 0;
                while (begin <= lines.size() && !lines.empty())
                {
                    const size_t end = std::min(lines.find('|', begin), lines.size());
                    context.commandHistory_.emplace_back(lines.begin() + static_cast<std::ptrdiff_t>(begin),
                                                         lines.begin() + static_cast<std::ptrdiff_t>(end));
                    begin = end + 1;
                }
            }
            else if (argument == "--qt-settings" && index + 1 < argc && argv[index + 1] != nullptr)
            {
                context.settings_ = argv[++index];
            }
            else if (argument == "--qt-panel-path" && index + 1 < argc && argv[index + 1] != nullptr)
            {
                context.panelPath_ = argv[++index];
                context.panelPathSet_ = true;
            }
            else if (argument == "--qt-keyboard-cues" && index + 1 < argc && argv[index + 1] != nullptr)
            {
                const std::string value = argv[++index];
                context.keyboardCues_ = value == "shown" ? 1 : value == "hidden" ? 0 : -1;
            }
            else if (index > 0 && IsQtOption(argument) != QtOption::None)
            {
                context.arguments_.push_back(argument);
                if (IsQtOption(argument) == QtOption::WithValue && index + 1 < argc && argv[index + 1] != nullptr)
                    context.arguments_.push_back(argv[++index]);
            }
            else if (index > 0 && IsSallyToken(argument, wasAfterExtensionOption))
            {
                context.sallySwitches_.push_back(argument);
                if (argument.size() > 1 && argument[0] == '-' && SallyOptionTakesValue(argument) && index + 1 < argc &&
                    argv[index + 1] != nullptr)
                    context.sallySwitches_.push_back(argv[++index]);
            }
            else
            {
                context.arguments_.push_back(argument);
                afterExtensionOption = argument.rfind("--", 0) == 0;
            }
        }
        return context;
    }

    const std::vector<std::string>& SallySwitches() const { return sallySwitches_; }

    const std::vector<std::string>& Arguments() const
    {
        return arguments_;
    }

    bool IsDarkTheme() const
    {
        return darkTheme_;
    }
    bool ThemeGiven() const
    {
        return themeGiven_;
    }
    QtStartupContext WithoutOverrides() const
    {
        QtStartupContext context = *this;
        context.splitPercent_ = -1;
        context.panelPath_.clear();
        context.panelPathSet_ = false;
        context.directoryLine_ = context.statusLine_ = -1;
        context.driveBar2_ = context.pluginBar_ = context.userMenuBar_ = context.userMenuLabels_ = -1;
        context.hotPathsBar_ = context.middleToolBar_ = context.commandLine_ = -1;
        context.commandHistorySet_ = false;
        return context;
    }

    double SplitPercent() const
    {
        return splitPercent_;
    }

    const std::string& Settings() const { return settings_; }

    const std::string& PanelPath() const { return panelPath_; }

    int KeyboardCues() const { return keyboardCues_; }
    bool HasPanelPath() const { return panelPathSet_; }

    int DirectoryLine() const
    {
        return directoryLine_;
    }

    int StatusLine() const
    {
        return statusLine_;
    }

    int DriveBar2() const
    {
        return driveBar2_;
    }

    int PluginBar() const
    {
        return pluginBar_;
    }

    int UserMenuBar() const
    {
        return userMenuBar_;
    }

    int UserMenuLabels() const
    {
        return userMenuLabels_;
    }

    int HotPathsBar() const
    {
        return hotPathsBar_;
    }

    int MiddleToolBar() const
    {
        return middleToolBar_;
    }

    int CommandLine() const
    {
        return commandLine_;
    }

    bool CommandHistorySet() const { return commandHistorySet_; }
    const std::vector<std::wstring>& CommandHistory() const { return commandHistory_; }

    const std::wstring& Language() const
    {
        return language_;
    }

private:
    enum class QtOption
    {
        None,
        Flag,
        WithValue,
    };

    static QtOption IsQtOption(const std::string& argument)
    {
        static const char* const withValue[] = {"-platform", "-platformpluginpath", "-platformtheme", "-plugin",
                                                "-qwindowgeometry", "-qwindowicon", "-qwindowtitle", "-style",
                                                "-stylesheet", "-session", "-display", "-geometry"};
        static const char* const flags[] = {"-reverse", "-widgetcount", "-nograb", "-dograb", "-sync"};
        for (const char* name : withValue)
            if (argument == name)
                return QtOption::WithValue;
        for (const char* name : flags)
            if (argument == name)
                return QtOption::Flag;
        if (argument.rfind("-qmljsdebugger=", 0) == 0)
            return QtOption::Flag;
        return QtOption::None;
    }

    static bool IsSallyToken(const std::string& argument, bool afterExtensionOption)
    {
        if (argument.rfind("--", 0) == 0)
            return false;
        if (!argument.empty() && argument[0] == '-')
            return true;
        return !afterExtensionOption;
    }

    static bool SallyOptionTakesValue(const std::string& argument)
    {
        const std::wstring token(argument.begin(), argument.end());
        return sally::cmdline::OptionTakesValue(sally::cmdline::ClassifyToken(token));
    }

    std::vector<std::string> arguments_;
    std::vector<std::string> sallySwitches_;
    bool darkTheme_ = false;
    bool themeGiven_ = false;
    std::wstring language_;
    double splitPercent_ = -1;
    std::string panelPath_;
    bool panelPathSet_ = false;
    int keyboardCues_ = -1;
    std::string settings_;
    int directoryLine_ = -1;
    int statusLine_ = -1;
    int driveBar2_ = -1;
    int pluginBar_ = -1;
    int userMenuBar_ = -1;
    int userMenuLabels_ = -1;
    int hotPathsBar_ = -1;
    int middleToolBar_ = -1;
    int commandLine_ = -1;
    bool commandHistorySet_ = false;
    std::vector<std::wstring> commandHistory_;
};
}
