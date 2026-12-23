// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifdef SALLY_COMMAND_LINE_PARSER_STANDALONE
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "SalWinTypes.h"
#else
#include "precomp.h"
#endif

#include "common/CommandLineParser.h"
#include "common/SalCommandLine.h"
#include "common/ConfigProfile.h"
#include "common/StartupActions.h"

#include <new>

namespace sally::cmdline
{
namespace
{

struct OptionSpec
{
    const wchar_t* letter;
    Option option;
    bool takesValue;
};

const OptionSpec kOptions[] = {
    {L"l", Option::LeftPath, true},
    {L"r", Option::RightPath, true},
    {L"a", Option::ActivePath, true},
    {L"aj", Option::ActiveJumpListPath, true},
    {L"c", Option::ConfigFile, true},
    {L"i", Option::IconIndex, true},
    {L"t", Option::TitlePrefix, true},
    {L"o", Option::ForceOnlyOneInstance, false},
    {L"p", Option::ActivatePanel, true},
    {L"run_notepad", Option::RunNotepad, true},
    {L"profile", Option::Profile, true},
    {L"profile-default", Option::DefaultProfile, false},
    {L"do", Option::Do, true},
};

bool IsSwitchPrefix(wchar_t c) { return c == L'-'; }

}

Option ClassifyToken(const std::wstring& token)
{
    if (token.size() < 2 || !IsSwitchPrefix(token[0]))
        return Option::Unknown;
    for (const OptionSpec& spec : kOptions)
        if (sally::actions::EqualsIgnoringAsciiCase(token.c_str() + 1, spec.letter))
            return spec.option;
    return Option::Unknown;
}

bool OptionTakesValue(Option option)
{
    for (const OptionSpec& spec : kOptions)
        if (spec.option == option)
            return spec.takesValue;
    return false;
}

CommandLineRequest Parse(const std::vector<std::wstring>& tokens)
{
    CommandLineRequest result;

    for (std::size_t i = 1; i < tokens.size(); i++)
    {
        const std::wstring& token = tokens[i];
        if (token.empty())
            continue;

        const bool looksLikeSwitch = token.size() >= 2 && IsSwitchPrefix(token[0]);
        if (!looksLikeSwitch)
        {
            result.errors.push_back(L"unexpected argument: " + token);
            continue;
        }

        const Option option = ClassifyToken(token);
        if (option == Option::Unknown)
        {
            result.errors.push_back(L"unknown option: " + token);
            continue;
        }

        if (!OptionTakesValue(option))
        {
            if (option == Option::ForceOnlyOneInstance)
                result.forceOnlyOneInstance = true;
            if (option == Option::DefaultProfile)
            {
                result.profileSpecified = true;
                result.profile.clear();
            }
            continue;
        }

        if (i + 1 >= tokens.size())
        {
            if (option == Option::Profile) result.profileSpecified = true;
            result.errors.push_back(L"option " + token + L" requires a value");
            continue;
        }
        const std::wstring& value = tokens[++i];
        switch (option)
        {
        case Option::LeftPath:
            result.leftPath = value;
            break;
        case Option::RightPath:
            result.rightPath = value;
            break;
        case Option::ActivePath:
            result.activePath = value;
            result.activePathUsesHotPath = false;
            break;
        case Option::ActiveJumpListPath:
            result.activePath = value;
            result.activePathUsesHotPath = true;
            break;
        case Option::ConfigFile:
            result.configFile = value;
            result.configFileSpecified = true;
            break;
        case Option::IconIndex:
            if (value.size() == 1 && value[0] >= L'0' && value[0] <= L'3')
            {
                result.setMainWindowIconIndex = true;
                result.mainWindowIconIndex = value[0] - L'0';
            }
            break;
        case Option::TitlePrefix:
            result.titlePrefixSpecified = true;
            if (!value.empty())
            {
                result.setTitlePrefix = true;
                result.titlePrefix = value;
            }
            break;
        case Option::ActivatePanel:
            if (value.size() == 1 && value[0] >= L'0' && value[0] <= L'2')
                result.activatePanel = value[0] - L'0';
            break;
        case Option::RunNotepad:
            result.runNotepadPath = value;
            break;
        case Option::Do:
        {
            sally::actions::StartupAction action;
            if (sally::actions::FindStartupAction(value, action))
                result.actions.push_back(value);
            else
                result.errors.push_back(L"unknown action: " + value);
            break;
        }
        case Option::Profile:
            result.profileSpecified = true;
            if (!sally::profile::IsValidProfileName(value))
                result.errors.push_back(L"invalid profile name: " + value);
            result.profile = value;
            break;
        default:
            break;
        }
    }

    if (!result.profile.empty() && !result.titlePrefixSpecified)
    {
        result.setTitlePrefix = true;
        result.titlePrefix = result.profile;
    }
    return result;
}

CommandLineRequest ParseRawCommandLine(const wchar_t* commandLine)
{
    try
    {
        std::vector<std::wstring> tokens;
        if (!SalSplitCommandLine(commandLine, tokens))
        {
            CommandLineRequest failed;
            failed.errors.push_back(L"unable to tokenize command line");
            return failed;
        }
        return Parse(tokens);
    }
    catch (const std::bad_alloc&)
    {
        CommandLineRequest failed;
        try
        {
            failed.errors.push_back(L"not enough memory to parse command line");
        }
        catch (const std::bad_alloc&)
        {
        }
        return failed;
    }
}

}
