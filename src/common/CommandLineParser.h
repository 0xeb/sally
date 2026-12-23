// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"

#include <string>
#include <vector>

namespace sally::cmdline
{

enum class Option
{
    LeftPath,
    RightPath,
    ActivePath,
    ActiveJumpListPath,
    ConfigFile,
    IconIndex,
    TitlePrefix,
    ForceOnlyOneInstance,
    ActivatePanel,
    RunNotepad,
    Profile,
    DefaultProfile,
    Do,
    Unknown,
};

struct CommandLineRequest
{
    std::wstring leftPath;
    std::wstring rightPath;
    std::wstring activePath;
    std::wstring configFile;
    std::wstring titlePrefix;
    std::wstring runNotepadPath;
    std::wstring profile;
    bool profileSpecified = false;
    std::vector<std::wstring> actions;

    bool activePathUsesHotPath = false;
    bool configFileSpecified = false;
    bool titlePrefixSpecified = false;
    bool setTitlePrefix = false;
    bool forceOnlyOneInstance = false;
    bool setMainWindowIconIndex = false;
    DWORD mainWindowIconIndex = 0;
    DWORD activatePanel = 0;

    DWORD requestUID = 0;
    DWORD requestTimestamp = 0;

    std::vector<std::wstring> positional;

    std::vector<std::wstring> errors;

    bool ok() const { return errors.empty(); }
};

Option ClassifyToken(const std::wstring& token);

bool OptionTakesValue(Option option);

CommandLineRequest Parse(const std::vector<std::wstring>& tokens);

CommandLineRequest ParseRawCommandLine(const wchar_t* commandLine);

}
