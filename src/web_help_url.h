// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <cwchar>
#include <cwctype>
#include <string>

struct WebHelpTopic
{
    const wchar_t* manual;
    unsigned long id;
    const wchar_t* page;
};

enum class WebHelpRequest
{
    Contents,
    Search,
    Topic,
};

inline std::wstring WebHelpManualKey(const wchar_t* helpFileName)
{
    if (helpFileName == nullptr || *helpFileName == L'\0')
        return L"sally";
    std::wstring name(helpFileName);
    const size_t slash = name.find_last_of(L"\\/");
    if (slash != std::wstring::npos)
        name.erase(0, slash + 1);
    const size_t dot = name.find_last_of(L'.');
    if (dot != std::wstring::npos)
        name.erase(dot);
    for (wchar_t& c : name)
        c = static_cast<wchar_t>(std::towlower(c));
    return name.empty() ? std::wstring(L"sally") : name;
}

inline bool WebHelpRequestForCommand(int command, WebHelpRequest& request)
{
    switch (command)
    {
    case 0:
        request = WebHelpRequest::Contents;
        return true;
    case 1:
    case 2:
        request = WebHelpRequest::Search;
        return true;
    case 3:
        request = WebHelpRequest::Topic;
        return true;
    }
    return false;
}

inline const wchar_t* FindWebHelpPage(const WebHelpTopic* topics, size_t count, const std::wstring& manual,
                                      unsigned long id)
{
    for (size_t i = 0; i < count; i++)
    {
        if (topics[i].id == id && manual == topics[i].manual)
            return topics[i].page;
    }
    return nullptr;
}

inline std::wstring BuildWebHelpUrl(const wchar_t* siteRoot, const std::wstring& manual,
                                    WebHelpRequest request, const wchar_t* page)
{
    std::wstring url(siteRoot != nullptr ? siteRoot : L"");
    while (!url.empty() && url.back() == L'/')
        url.pop_back();
    url += L"/manual/";
    if (request == WebHelpRequest::Search)
        return url + L"?search";
    if (request == WebHelpRequest::Topic && page != nullptr && *page != L'\0')
    {
        if (std::wcschr(page, L'/') != nullptr)
            return url + page + L".html";
        return url + manual + L"/" + page + L".html";
    }
    if (manual != L"sally")
        url += manual + L"/";
    return url;
}
