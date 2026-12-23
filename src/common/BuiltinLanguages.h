// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

#include <cstddef>
#include <string>
#include <vector>

namespace sally::languages
{

struct BuiltinLanguage
{
    LANGID LangId;
    const wchar_t* Tag;
    const wchar_t* PersistedName;
};

inline constexpr BuiltinLanguage kBuiltinLanguages[] = {
    {0x0409, L"en-US", L"english.slg"},
    {0x0405, L"cs-CZ", L"czech.slg"},
    {0x041B, L"sk-SK", L"slovak.slg"},
    {0x0407, L"de-DE", L"german.slg"},
    {0x040C, L"fr-FR", L"french.slg"},
    {0x0C0A, L"es-ES", L"spanish.slg"},
    {0x0413, L"nl-NL", L"dutch.slg"},
    {0x040E, L"hu-HU", L"hungarian.slg"},
    {0x0418, L"ro-RO", L"romanian.slg"},
    {0x0419, L"ru-RU", L"russian.slg"},
    {0x0804, L"zh-CN", L"chinesesimplified.slg"},
    {0x0412, L"ko-KR", L"korean.slg"},
    {0x0401, L"ar-SA", L"arabic.slg"},
};

inline constexpr LANGID kEnglishLangId = 0x0409;
inline constexpr const wchar_t* kEnglishTag = L"en-US";

namespace detail
{
inline wchar_t AsciiLower(wchar_t c)
{
    return (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c - L'A' + L'a') : c;
}

inline bool EqualsNoCase(const wchar_t* a, const wchar_t* b)
{
    if (a == nullptr || b == nullptr)
        return false;
    for (; *a != 0 && *b != 0; ++a, ++b)
    {
        if (AsciiLower(*a) != AsciiLower(*b))
            return false;
    }
    return *a == *b;
}

inline std::wstring PrimarySubtag(const std::wstring& tag)
{
    std::wstring primary;
    for (wchar_t c : tag)
    {
        if (c == L'-' || c == L'_')
            break;
        primary.push_back(AsciiLower(c));
    }
    return primary;
}

inline bool IsTraditionalChinese(const std::wstring& tag)
{
    std::wstring lower;
    for (wchar_t c : tag)
        lower.push_back(c == L'_' ? L'-' : AsciiLower(c));
    if (lower.compare(0, 3, L"zh-") != 0)
        return false;
    if (lower.find(L"-hant") != std::wstring::npos)
        return true;
    if (lower.find(L"-hans") != std::wstring::npos)
        return false;
    const std::wstring region = lower.substr(3);
    return region == L"tw" || region == L"hk" || region == L"mo";
}
}

inline const BuiltinLanguage* FindByLangId(LANGID langId)
{
    for (const BuiltinLanguage& language : kBuiltinLanguages)
    {
        if (language.LangId == langId)
            return &language;
    }
    return nullptr;
}

inline LANGID LangIdFromPersistedName(const wchar_t* persistedName)
{
    for (const BuiltinLanguage& language : kBuiltinLanguages)
    {
        if (detail::EqualsNoCase(language.PersistedName, persistedName))
            return language.LangId;
    }
    return 0;
}

inline LANGID LangIdFromTag(const wchar_t* tag)
{
    for (const BuiltinLanguage& language : kBuiltinLanguages)
    {
        if (detail::EqualsNoCase(language.Tag, tag))
            return language.LangId;
    }
    return 0;
}

inline const wchar_t* PersistedNameFromLangId(LANGID langId)
{
    const BuiltinLanguage* language = FindByLangId(langId);
    return language != nullptr ? language->PersistedName : nullptr;
}

inline const wchar_t* TagFromLangId(LANGID langId)
{
    const BuiltinLanguage* language = FindByLangId(langId);
    return language != nullptr ? language->Tag : nullptr;
}

inline bool Contains(const std::vector<LANGID>& available, LANGID langId)
{
    for (LANGID id : available)
    {
        if (id == langId)
            return true;
    }
    return false;
}

inline LANGID ChooseDefault(const std::vector<LANGID>& available,
                            const std::vector<std::wstring>& userPreferredTags, bool* exact)
{
    if (exact != nullptr)
        *exact = false;
    for (const std::wstring& userTag : userPreferredTags)
    {
        if (userTag.empty())
            continue;
        const LANGID exactId = LangIdFromTag(userTag.c_str());
        if (exactId != 0 && Contains(available, exactId))
        {
            if (exact != nullptr)
                *exact = true;
            return exactId;
        }
        if (detail::IsTraditionalChinese(userTag))
            continue;
        const std::wstring primary = detail::PrimarySubtag(userTag);
        for (const BuiltinLanguage& language : kBuiltinLanguages)
        {
            if (Contains(available, language.LangId) &&
                detail::PrimarySubtag(language.Tag) == primary)
            {
                if (exact != nullptr)
                    *exact = true;
                return language.LangId;
            }
        }
    }
    return kEnglishLangId;
}

inline LANGID ChooseConfiguredOrDefault(const wchar_t* persistedName,
                                       const std::vector<LANGID>& available,
                                       const std::vector<std::wstring>& userPreferredTags)
{
    LANGID configured = LangIdFromTag(persistedName);
    if (configured == 0)
        configured = LangIdFromPersistedName(persistedName);
    return configured != 0 && Contains(available, configured)
               ? configured
               : ChooseDefault(available, userPreferredTags, nullptr);
}

inline std::wstring PreferredUILanguagesList(LANGID langId, ULONG* count)
{
    const wchar_t* tag = TagFromLangId(langId);
    std::wstring list;
    ULONG languages = 0;
    if (tag != nullptr && langId != kEnglishLangId)
    {
        list.append(tag);
        list.push_back(L'\0');
        ++languages;
    }
    list.append(kEnglishTag);
    list.push_back(L'\0');
    ++languages;
    list.push_back(L'\0');
    if (count != nullptr)
        *count = languages;
    return list;
}

inline std::vector<std::wstring> SplitMultiString(const wchar_t* multiString, std::size_t length)
{
    std::vector<std::wstring> tags;
    if (multiString == nullptr)
        return tags;
    std::size_t start = 0;
    for (std::size_t i = 0; i < length; ++i)
    {
        if (multiString[i] == L'\0')
        {
            if (i == start)
                break;
            tags.emplace_back(multiString + start, i - start);
            start = i + 1;
        }
    }
    return tags;
}

}
