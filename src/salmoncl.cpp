// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "salmoncl.h"
#include "common/Win32EarlyStartupRegistry.h"
#include "common/Win32SalmonClient.h"

namespace
{
std::wstring GetStartupLanguageTag()
{
    std::wstring languageTag;
    const std::wstring keyName = std::wstring(SalamanderConfigurationRoots[0]) + L"\\" + SALAMANDER_CONFIG_REG;
    HKEY hKey = NULL;
    LONG res = NOHANDLES(RegOpenKeyExW(HKEY_CURRENT_USER, keyName.c_str(), 0, KEY_READ, &hKey));
    if (res == ERROR_SUCCESS)
    {
        DWORD valueType = 0;
        DWORD bufferSize = 0;
        res = sally::registry::QueryValueForEarlyStartupW(hKey, CONFIG_LANGUAGE_REG,
                                                          &valueType, NULL, &bufferSize);
        if ((res == ERROR_SUCCESS || res == ERROR_MORE_DATA) && valueType == REG_SZ && bufferSize > 0)
        {
            std::vector<wchar_t> buffer(bufferSize / sizeof(wchar_t) + 1, L'\0');
            res = sally::registry::QueryValueForEarlyStartupW(hKey, CONFIG_LANGUAGE_REG,
                                                              &valueType, reinterpret_cast<BYTE*>(buffer.data()), &bufferSize);
            if (res == ERROR_SUCCESS && valueType == REG_SZ)
                languageTag.assign(buffer.data());
        }
        RegCloseKey(hKey);
    }
    return languageTag;
}
}

BOOL SalmonInit()
{
    const std::wstring slgName = GetStartupLanguageTag();
    return sally::salmon::Win32SalmonClient::Instance().Init(slgName.c_str(), false) ? TRUE : FALSE;
}

void SalmonSetLanguage(const wchar_t* languageTag)
{
    const std::wstring title = HLanguage != NULL ? SALAMANDER_TEXT_VERSIONW() : L"";
    const std::wstring text = HLanguage != NULL ? LoadStrW(IDS_SALMON_NOT_RUNNING) : L"";
    sally::salmon::Win32SalmonClient::Instance().SetLanguage(languageTag != NULL ? languageTag : L"", title, text);
}

void SalmonCheckBugs()
{
    const std::wstring title = HLanguage != NULL ? SALAMANDER_TEXT_VERSIONW() : L"";
    const std::wstring text = HLanguage != NULL ? LoadStrW(IDS_SALMON_NOT_RUNNING) : L"";
    sally::salmon::Win32SalmonClient::Instance().CheckBugs(title, text);
}

const wchar_t* SalmonFireAndWait(const EXCEPTION_POINTERS* e)
{
    const std::wstring path = sally::salmon::Win32SalmonClient::Instance().FireAndWait(e);
    static wchar_t bugReportPath[MAX_PATH];
    wcsncpy_s(bugReportPath, path.c_str(), _TRUNCATE);
    return bugReportPath;
}
