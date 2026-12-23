// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtLanguage.h"
#include "platform/QtPlatformServices.h"
#include "texts.rh2"

#include <QCoreApplication>
#include <QString>

#include <filesystem>

namespace sally::qt
{
namespace
{
std::filesystem::path ProgramDirectory()
{
    const QString directory = QtPlatformDataDirectory();
#ifdef _WIN32
    return std::filesystem::path(directory.toStdWString());
#else
    return std::filesystem::path(directory.toStdString());
#endif
}
}

bool QtLanguage::Load(const std::wstring& name, std::string& error)
{
    const std::filesystem::path lang = ProgramDirectory() / "lang";
    const std::wstring file = SalLanguageFileName(lang, name.empty() ? std::wstring(L"english") : name);
    std::filesystem::path english, translation;
    if (!SalLanguageCatalogFiles(lang / file, english, translation))
    {
        error = "not a language catalog: " + (lang / file).u8string();
        return false;
    }
    return catalog_.LoadFiles(english, translation, error);
}

std::wstring QtLanguage::String(uint32_t id) const
{
    std::wstring text;
    catalog_.FindString(id, text);
    return text;
}

namespace
{
struct BuiltinName
{
    unsigned langId;
    const wchar_t* tag;
    const wchar_t* name;
};
constexpr BuiltinName BuiltinNames[] = {
    {0x0409, L"en-US", L"English (United States)"},
    {0x0405, L"cs-CZ", L"\u010De\u0161tina (\u010Cesko)"},
    {0x041B, L"sk-SK", L"sloven\u010Dina (Slovensko)"},
    {0x0407, L"de-DE", L"Deutsch (Deutschland)"},
    {0x040C, L"fr-FR", L"fran\u00E7ais (France)"},
    {0x0C0A, L"es-ES", L"espa\u00F1ol (Espa\u00F1a)"},
    {0x0413, L"nl-NL", L"Nederlands (Nederland)"},
    {0x040E, L"hu-HU", L"magyar (Magyarorsz\u00E1g)"},
    {0x0418, L"ro-RO", L"rom\u00E2n\u0103 (Rom\u00E2nia)"},
    {0x0419, L"ru-RU", L"\u0440\u0443\u0441\u0441\u043A\u0438\u0439 (\u0420\u043E\u0441\u0441\u0438\u044F)"},
    {0x0804, L"zh-CN", L"\u4E2D\u6587 (\u7B80\u4F53, \u4E2D\u56FD)"},
    {0x0412, L"ko-KR", L"\uD55C\uAD6D\uC5B4(\uB300\uD55C\uBBFC\uAD6D)"},
    {0x0401, L"ar-SA", L"\u0627\u0644\u0639\u0631\u0628\u064A\u0629 (\u0627\u0644\u0645\u0645\u0644\u0643\u0629 \u0627\u0644\u0639\u0631\u0628\u064A\u0629 \u0627\u0644\u0633\u0639\u0648\u062F\u064A\u0629)"},
};

std::wstring NativeDisplayName(const BuiltinName& builtin)
{
#ifdef _WIN32
    wchar_t name[LOCALE_NAME_MAX_LENGTH * 4];
    if (GetLocaleInfoEx(builtin.tag, LOCALE_SNATIVEDISPLAYNAME, name, static_cast<int>(sizeof(name) / sizeof(name[0]))) > 0)
        return name;
    return builtin.tag;
#else
    return builtin.name;
#endif
}

bool ReadCatalog(const std::filesystem::path& lang, const std::wstring& name, CLanguageCatalog& catalog)
{
    std::filesystem::path english, translation;
    if (!SalLanguageCatalogFiles(lang / SalLanguageFileName(lang, name), english, translation))
        return false;
    std::string error;
    return catalog.LoadFiles(english, translation, error);
}

std::vector<std::filesystem::path> CatalogNames(const std::filesystem::path& lang)
{
    std::vector<std::filesystem::path> names;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(lang, ec))
        if (entry.is_regular_file(ec) && entry.path().extension() == ".json")
            names.push_back(entry.path().filename());
    return names;
}
}

std::wstring QtLanguageDisplayName(const std::wstring& persistedName)
{
    CLanguageCatalog catalog;
    const std::filesystem::path lang = ProgramDirectory() / "lang";
    if (!ReadCatalog(lang, persistedName.empty() ? std::wstring(L"english.slg") : persistedName, catalog))
        return std::wstring();
    for (const BuiltinName& builtin : BuiltinNames)
        if (builtin.langId == catalog.LangId())
            return NativeDisplayName(builtin);
    return std::wstring();
}

std::vector<QtLanguageInfo> QtBuiltinLanguages()
{
    std::vector<QtLanguageInfo> languages;
    const std::filesystem::path lang = ProgramDirectory() / "lang";
    std::vector<std::pair<unsigned, QtLanguageInfo>> found;
    for (const std::filesystem::path& file : CatalogNames(lang))
    {
        CLanguageCatalog catalog;
        if (!ReadCatalog(lang, file.wstring(), catalog))
            continue;
        QtLanguageInfo info;
        info.persistedName = SalPersistedLanguageName(file.wstring());
        catalog.FindString(IDS_LANGMETA_AUTHOR, info.author);
        catalog.FindString(IDS_LANGMETA_WEB, info.web);
        catalog.FindString(IDS_LANGMETA_COMMENT, info.comment);
        found.emplace_back(catalog.LangId(), std::move(info));
    }
    for (const BuiltinName& builtin : BuiltinNames)
        for (auto& [langId, info] : found)
            if (langId == builtin.langId && info.displayName.empty())
            {
                info.displayName = NativeDisplayName(builtin);
                languages.push_back(info);
                break;
            }
    return languages;
}
}
