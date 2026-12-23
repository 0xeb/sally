// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "peviewer_text.h"
#include "common/SalTimeConvert.h"

#include "common/Win32TextCodec.h"

bool EncodePeviewerReportText(std::wstring_view text, std::string& bytes) noexcept
{
    return Win32EncodeText(CP_ACP, text.data(), text.size(), bytes).Succeeded();
}

bool EncodePeviewerReportTextLossy(std::wstring_view text, std::string& bytes) noexcept
{
    return Win32EncodeTextLossy(CP_ACP, text.data(), text.size(), bytes).Succeeded();
}

bool EncodePeviewerResourceName(std::wstring_view name, std::string& bytes) noexcept
{
    if (name.empty())
    {
        std::string empty;
        bytes.swap(empty);
        return true;
    }

    if (EncodePeviewerReportText(name, bytes))
        return true;

    try
    {
        std::string placeholder("?");
        bytes.swap(placeholder);
        return true;
    }
    catch (...)
    {
        return false;
    }
}

namespace
{
bool QueryLocaleText(LCID locale, LCTYPE type, std::wstring& text)
{
    const int required = SalGetLocaleInfo(locale, type, nullptr, 0);
    if (required <= 0)
        return false;

    std::wstring staged(static_cast<size_t>(required), L'\0');
    const int written = SalGetLocaleInfo(locale, type, staged.data(), required);
    if (written <= 0)
        return false;
    staged.resize(static_cast<size_t>(written - 1));
    text.swap(staged);
    return true;
}

bool QueryDateTimePart(bool date, const SYSTEMTIME& value, std::wstring& text)
{
    const int required = date ? SalGetDateFormat(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &value, nullptr, nullptr, 0)
                              : SalGetTimeFormat(LOCALE_USER_DEFAULT, 0, &value, nullptr, nullptr, 0);
    if (required <= 0)
        return false;

    std::wstring staged(static_cast<size_t>(required), L'\0');
    const int written = date ? SalGetDateFormat(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &value, nullptr, staged.data(), required)
                             : SalGetTimeFormat(LOCALE_USER_DEFAULT, 0, &value, nullptr, staged.data(), required);
    if (written <= 0)
        return false;
    staged.resize(static_cast<size_t>(written - 1));
    text.swap(staged);
    return true;
}
}

bool GetPeviewerLocaleLanguageText(LANGID language, std::string& text) noexcept
{
    if (language == 0)
    {
        std::string empty;
        text.swap(empty);
        return true;
    }

    try
    {
        std::wstring wide;
        if (!QueryLocaleText(MAKELCID(language, SORT_DEFAULT), LOCALE_SLANGUAGE, wide))
            return false;
        return EncodePeviewerResourceName(wide, text);
    }
    catch (...)
    {
        return false;
    }
}

bool FormatPeviewerTimestamp(DWORD timestamp, std::string& text) noexcept
{
    if (timestamp == 0 || timestamp == 0xFFFFFFFF)
        return false;

    try
    {
        constexpr ULONGLONG WindowsToUnixEpoch100ns = 0x019DB1DED53E8000ULL;
        const ULONGLONG value = WindowsToUnixEpoch100ns + static_cast<ULONGLONG>(timestamp) * 10000000ULL;
        const FILETIME utc{static_cast<DWORD>(value), static_cast<DWORD>(value >> 32)};
        FILETIME local{};
        SYSTEMTIME system{};
        if (!SalFileTimeToLocalFileTime(&utc, &local) || !SalFileTimeToSystemTime(&local, &system))
            return false;

        std::wstring date;
        std::wstring clock;
        if (!QueryDateTimePart(true, system, date) || !QueryDateTimePart(false, system, clock))
            return false;

        std::string staged;
        if (!EncodePeviewerReportText(L" (" + date + L" " + clock + L")", staged))
            return false;
        text.swap(staged);
        return true;
    }
    catch (...)
    {
        return false;
    }
}
