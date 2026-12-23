// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>

inline bool SalSplitCommandLine(const wchar_t* commandLine, std::vector<std::wstring>& arguments)
{
    arguments.clear();
    if (commandLine == nullptr || commandLine[0] == L'\0')
        return true;
    int count = 0;
    wchar_t** argv = ::CommandLineToArgvW(commandLine, &count);
    if (argv == nullptr)
        return false;
    try
    {
        arguments.reserve(size_t(count));
        for (int i = 0; i < count; i++)
            arguments.emplace_back(argv[i]);
    }
    catch (...)
    {
        ::LocalFree(argv);
        throw;
    }
    ::LocalFree(argv);
    return true;
}
#else
inline bool SalSplitCommandLine(const wchar_t* commandLine, std::vector<std::wstring>& arguments)
{
    arguments.clear();
    if (commandLine == nullptr || commandLine[0] == L'\0')
        return true;
    const wchar_t* s = commandLine;
    std::wstring current;
    if (*s == L'"')
    {
        for (s++; *s != 0 && *s != L'"'; s++)
            current += *s;
        if (*s == L'"')
            s++;
    }
    else
    {
        for (; *s != 0 && *s != L' ' && *s != L'\t'; s++)
            current += *s;
    }
    arguments.push_back(current);
    current.clear();
    while (*s == L' ' || *s == L'\t')
        s++;
    if (*s == 0)
        return true;

    int quotes = 0;
    size_t slashes = 0;
    bool inArgument = true;
    while (*s != 0)
    {
        if ((*s == L' ' || *s == L'\t') && quotes == 0)
        {
            arguments.push_back(current);
            current.clear();
            slashes = 0;
            while (*s == L' ' || *s == L'\t')
                s++;
            inArgument = *s != 0;
        }
        else if (*s == L'\\')
        {
            current += *s++;
            slashes++;
        }
        else if (*s == L'"')
        {
            if ((slashes & 1) == 0)
            {
                current.erase(current.size() - slashes / 2);
                quotes++;
            }
            else
            {
                current.erase(current.size() - slashes / 2 - 1);
                current += L'"';
            }
            s++;
            slashes = 0;
            while (*s == L'"')
            {
                if (++quotes == 3)
                {
                    current += L'"';
                    quotes = 0;
                }
                s++;
            }
            if (quotes == 2)
                quotes = 0;
        }
        else
        {
            current += *s++;
            slashes = 0;
        }
    }
    if (inArgument)
        arguments.push_back(current);
    return true;
}
#endif

inline std::wstring SalQuoteCommandLineArgument(const std::wstring& value)
{
    std::wstring quoted(L"\"");
    size_t slashCount = 0;
    for (wchar_t ch : value)
    {
        if (ch == L'\\')
        {
            slashCount++;
            continue;
        }

        if (ch == L'\"')
        {
            quoted.append(slashCount * 2 + 1, L'\\');
            quoted.push_back(L'\"');
        }
        else
        {
            quoted.append(slashCount, L'\\');
            quoted.push_back(ch);
        }
        slashCount = 0;
    }
    quoted.append(slashCount * 2, L'\\');
    quoted.push_back(L'\"');
    return quoted;
}
