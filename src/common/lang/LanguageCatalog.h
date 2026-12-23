// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../SalStringSource.h"

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

struct SalLangRect
{
    int X = 0, Y = 0, Cx = 0, Cy = 0;
};

struct SalLangFont
{
    std::wstring Face;
    int Size = 0;
    int Weight = 0;
    bool Italic = false;
    int Charset = 0;
};

struct SalLangControl
{
    std::string Name;
    uint32_t Id = 0;
    std::wstring Class;
    bool ClassAtom = true;
    std::wstring Text;
    int TextResource = -1;
    SalLangRect Rect;
    std::vector<std::string> Style;
    std::vector<std::string> ExStyle;
    uint32_t HelpId = 0;
    std::vector<uint8_t> Data;
};

struct SalLangDialog
{
    std::string Name;
    uint32_t Id = 0;
    SalLangRect Rect;
    std::vector<std::string> Style;
    std::vector<std::string> ExStyle;
    std::wstring Caption;
    bool HasFont = false;
    SalLangFont Font;
    std::wstring Class;
    std::string Menu;
    uint32_t HelpId = 0;
    std::vector<SalLangControl> Controls;
};

struct SalLangMenuItem
{
    enum class Kind
    {
        Item,
        Popup,
        Separator
    };
    Kind Type = Kind::Item;
    std::string Name;
    uint32_t Id = 0;
    std::wstring Text;
    std::vector<std::string> Flags;
    std::vector<SalLangMenuItem> Items;
};

struct SalLangMenu
{
    std::string Name;
    uint32_t Id = 0;
    std::vector<SalLangMenuItem> Items;
};

struct SalLangAccelerator
{
    std::string Key;
    uint32_t KeyCode = 0;
    std::string Name;
    uint32_t Id = 0;
    std::vector<std::string> Flags;
};

struct SalLangAcceleratorTable
{
    std::string Name;
    uint32_t Id = 0;
    std::vector<SalLangAccelerator> Entries;
};

class CLanguageCatalog : public ISalStringSource
{
public:
    bool Load(const std::string& english, const std::string& translation, std::string& error);
    bool LoadFiles(const std::filesystem::path& english, const std::filesystem::path& translation,
                   std::string& error);

    bool FindString(unsigned id, std::wstring& text) const override;
    const std::wstring* FindStringPointer(uint32_t id) const;
    const SalLangDialog* FindDialog(uint32_t id) const;
    const SalLangMenu* FindMenu(uint32_t id) const;
    const SalLangMenu* FindMenu(const std::string& name) const;
    const SalLangAcceleratorTable* FindAccelerators(uint32_t id) const;

    size_t StringCount() const { return Strings.size(); }
    size_t DialogCount() const { return Dialogs.size(); }
    size_t MenuCount() const { return Menus.size(); }

    const std::string& Module() const { return ModuleName; }
    const std::string& Language() const { return LanguageName; }
    unsigned LangId() const { return LanguageId; }
    const std::wstring& Author() const { return AuthorText; }
    const std::wstring& Web() const { return WebText; }
    const std::wstring& Comment() const { return CommentText; }
    const std::wstring& HelpDir() const { return HelpDirText; }
    const std::wstring& Incomplete() const { return IncompleteText; }

private:
    void Clear();

    std::string ModuleName, LanguageName;
    unsigned LanguageId = 0;
    std::wstring AuthorText, WebText, CommentText, HelpDirText, IncompleteText;
    std::unordered_map<uint32_t, std::wstring> Strings;
    std::map<uint32_t, SalLangDialog> Dialogs;
    std::map<uint32_t, SalLangMenu> Menus;
    std::map<uint32_t, SalLangAcceleratorTable> Accelerators;
};

bool SalLanguageCatalogFiles(const std::filesystem::path& module, std::filesystem::path& english,
                             std::filesystem::path& translation);

std::shared_ptr<const CLanguageCatalog> SalLoadLanguageCatalogForModule(const wchar_t* path);
std::shared_ptr<const ISalStringSource> SalLanguageCatalogForModule(const wchar_t* path);

#define SAL_CATALOG_ENGLISH L"english"
std::wstring SalCatalogFileName(const std::wstring& language);
std::vector<std::wstring> SalCatalogLanguages(const std::vector<std::wstring>& fileNames);

std::wstring SalLanguageFileName(const std::filesystem::path& langDirectory, const std::wstring& name);
std::wstring SalPersistedLanguageName(const std::wstring& name);
bool SalSameLanguage(const std::wstring& a, const std::wstring& b);
