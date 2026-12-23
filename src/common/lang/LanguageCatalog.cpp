// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "LanguageCatalog.h"

#include <cstdlib>
#pragma push_macro("free")
#undef free
#include "yyjson/yyjson.h"
#pragma pop_macro("free")

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstring>

namespace
{
const char* const Format = "sally-lang/1";

bool WideFromUtf8(const char* text, size_t length, std::wstring& wide)
{
    wide.clear();
    wide.reserve(length);
    const unsigned char* s = reinterpret_cast<const unsigned char*>(text);
    size_t i = 0;
    while (i < length)
    {
        uint32_t c = s[i];
        size_t extra;
        if (c < 0x80)
            extra = 0;
        else if ((c & 0xE0) == 0xC0)
            extra = 1, c &= 0x1F;
        else if ((c & 0xF0) == 0xE0)
            extra = 2, c &= 0x0F;
        else if ((c & 0xF8) == 0xF0)
            extra = 3, c &= 0x07;
        else
            return false;
        if (extra > length - i - 1)
            return false;
        for (size_t k = 1; k <= extra; k++)
        {
            if ((s[i + k] & 0xC0) != 0x80)
                return false;
            c = (c << 6) | (s[i + k] & 0x3F);
        }
        i += extra + 1;
        if (sizeof(wchar_t) == 2 && c >= 0x10000)
        {
            c -= 0x10000;
            wide.push_back(static_cast<wchar_t>(0xD800 + (c >> 10)));
            wide.push_back(static_cast<wchar_t>(0xDC00 + (c & 0x3FF)));
        }
        else
            wide.push_back(static_cast<wchar_t>(c));
    }
    return true;
}

struct Json
{
    std::string Error;

    bool Fail(const std::string& what)
    {
        if (Error.empty())
            Error = what;
        return false;
    }

    std::wstring Text(yyjson_val* v, const char* what)
    {
        std::wstring out;
        if (!yyjson_is_str(v))
            Fail(std::string(what) + " is not a string");
        else if (!WideFromUtf8(yyjson_get_str(v), yyjson_get_len(v), out))
            Fail(std::string(what) + " is not valid UTF-8");
        return out;
    }

    std::string Name(yyjson_val* v, const char* what)
    {
        if (!yyjson_is_str(v))
        {
            Fail(std::string(what) + " is not a string");
            return std::string();
        }
        return std::string(yyjson_get_str(v), yyjson_get_len(v));
    }

    uint32_t Uint(yyjson_val* v, const char* what)
    {
        if (!yyjson_is_uint(v) && !(yyjson_is_sint(v) && yyjson_get_sint(v) >= 0))
        {
            Fail(std::string(what) + " is not a non-negative integer");
            return 0;
        }
        return static_cast<uint32_t>(yyjson_get_uint(v));
    }

    int Int(yyjson_val* v, const char* what)
    {
        if (!yyjson_is_int(v))
        {
            Fail(std::string(what) + " is not an integer");
            return 0;
        }
        return static_cast<int>(yyjson_get_sint(v));
    }

    std::vector<std::string> Names(yyjson_val* v, const char* what)
    {
        std::vector<std::string> out;
        if (v == nullptr)
            return out;
        if (!yyjson_is_arr(v))
        {
            Fail(std::string(what) + " is not an array");
            return out;
        }
        size_t i, n;
        yyjson_val* item;
        yyjson_arr_foreach(v, i, n, item) out.push_back(Name(item, what));
        return out;
    }

    SalLangRect Rect(yyjson_val* v, const char* what)
    {
        SalLangRect r;
        if (!yyjson_is_arr(v) || yyjson_arr_size(v) != 4)
        {
            Fail(std::string(what) + " is not [x, y, cx, cy]");
            return r;
        }
        r.X = Int(yyjson_arr_get(v, 0), what);
        r.Y = Int(yyjson_arr_get(v, 1), what);
        r.Cx = Int(yyjson_arr_get(v, 2), what);
        r.Cy = Int(yyjson_arr_get(v, 3), what);
        return r;
    }
};

struct Doc
{
    yyjson_doc* D = nullptr;
    ~Doc() { yyjson_doc_free(D); }
};

std::vector<SalLangMenuItem> MenuItems(Json& j, yyjson_val* items)
{
    std::vector<SalLangMenuItem> out;
    if (!yyjson_is_arr(items))
    {
        j.Fail("menu items are not an array");
        return out;
    }
    size_t i, n;
    yyjson_val* o;
    yyjson_arr_foreach(items, i, n, o)
    {
        SalLangMenuItem m;
        if (yyjson_obj_get(o, "separator") != nullptr)
            m.Type = SalLangMenuItem::Kind::Separator;
        else if (yyjson_val* popup = yyjson_obj_get(o, "popup"))
        {
            m.Type = SalLangMenuItem::Kind::Popup;
            m.Text = j.Text(popup, "menu popup");
            m.Flags = j.Names(yyjson_obj_get(o, "flags"), "menu flags");
            m.Items = MenuItems(j, yyjson_obj_get(o, "items"));
        }
        else
        {
            m.Name = j.Name(yyjson_obj_get(o, "name"), "menu item name");
            m.Id = j.Uint(yyjson_obj_get(o, "id"), "menu item id");
            m.Text = j.Text(yyjson_obj_get(o, "text"), "menu item text");
            m.Flags = j.Names(yyjson_obj_get(o, "flags"), "menu flags");
        }
        out.push_back(std::move(m));
    }
    return out;
}

void MergeMenuItems(Json& j, std::vector<SalLangMenuItem>& items, yyjson_val* tr)
{
    if (!yyjson_is_arr(tr) || yyjson_arr_size(tr) != items.size())
    {
        j.Fail("translated menu does not mirror the English menu");
        return;
    }
    for (size_t i = 0; i < items.size(); i++)
    {
        yyjson_val* o = yyjson_arr_get(tr, i);
        SalLangMenuItem& m = items[i];
        if (m.Type == SalLangMenuItem::Kind::Separator)
            continue;
        if (yyjson_val* text = yyjson_obj_get(o, "text"))
            m.Text = j.Text(text, "translated menu text");
        if (m.Type == SalLangMenuItem::Kind::Popup)
            MergeMenuItems(j, m.Items, yyjson_obj_get(o, "items"));
    }
}

std::wstring OptionalText(Json& j, yyjson_val* obj, const char* key)
{
    yyjson_val* v = yyjson_obj_get(obj, key);
    return v != nullptr ? j.Text(v, key) : std::wstring();
}
}

void CLanguageCatalog::Clear()
{
    ModuleName.clear();
    LanguageName.clear();
    LanguageId = 0;
    AuthorText.clear();
    WebText.clear();
    CommentText.clear();
    HelpDirText.clear();
    IncompleteText.clear();
    Strings.clear();
    Dialogs.clear();
    Menus.clear();
    Accelerators.clear();
}

bool CLanguageCatalog::Load(const std::string& english, const std::string& translation, std::string& error)
{
    Clear();
    Json j;
    Doc en, tr;
    en.D = yyjson_read(english.data(), english.size(), 0);
    if (en.D == nullptr)
    {
        error = "English catalog is not valid JSON";
        return false;
    }
    yyjson_val* root = yyjson_doc_get_root(en.D);
    if (!yyjson_is_obj(root) || !yyjson_equals_str(yyjson_obj_get(root, "format"), Format) ||
        !yyjson_equals_str(yyjson_obj_get(root, "language"), "english"))
    {
        error = "not an English sally-lang/1 catalog";
        return false;
    }
    ModuleName = j.Name(yyjson_obj_get(root, "module"), "module");
    LanguageName = "english";
    if (yyjson_val* v = yyjson_obj_get(root, "langid"))
        LanguageId = j.Uint(v, "langid");
    AuthorText = OptionalText(j, root, "author");
    WebText = OptionalText(j, root, "web");
    CommentText = OptionalText(j, root, "comment");
    HelpDirText = OptionalText(j, root, "helpDir");
    IncompleteText = OptionalText(j, root, "incomplete");

    std::unordered_map<std::string, uint32_t> stringIds;
    std::unordered_map<std::string, uint32_t> dialogIds, menuIds;
    size_t i, n;
    yyjson_val *key, *val;
    if (yyjson_val* strings = yyjson_obj_get(root, "strings"))
        yyjson_obj_foreach(strings, i, n, key, val)
        {
            const uint32_t id = j.Uint(yyjson_obj_get(val, "id"), "string id");
            if (!Strings.emplace(id, j.Text(yyjson_obj_get(val, "text"), "string text")).second)
                j.Fail("duplicate string id " + std::to_string(id));
            stringIds[std::string(yyjson_get_str(key), yyjson_get_len(key))] = id;
        }
    if (yyjson_val* dialogs = yyjson_obj_get(root, "dialogs"))
        yyjson_obj_foreach(dialogs, i, n, key, val)
        {
            SalLangDialog d;
            d.Name.assign(yyjson_get_str(key), yyjson_get_len(key));
            d.Id = j.Uint(yyjson_obj_get(val, "id"), "dialog id");
            d.Rect = j.Rect(yyjson_obj_get(val, "rect"), "dialog rect");
            d.Style = j.Names(yyjson_obj_get(val, "style"), "dialog style");
            d.ExStyle = j.Names(yyjson_obj_get(val, "exstyle"), "dialog exstyle");
            d.Caption = j.Text(yyjson_obj_get(val, "caption"), "dialog caption");
            if (yyjson_val* f = yyjson_obj_get(val, "font"))
            {
                d.HasFont = true;
                d.Font.Face = j.Text(yyjson_obj_get(f, "face"), "font face");
                d.Font.Size = j.Int(yyjson_obj_get(f, "size"), "font size");
                d.Font.Weight = j.Int(yyjson_obj_get(f, "weight"), "font weight");
                d.Font.Italic = yyjson_get_bool(yyjson_obj_get(f, "italic"));
                d.Font.Charset = j.Int(yyjson_obj_get(f, "charset"), "font charset");
            }
            d.Class = OptionalText(j, val, "class");
            if (yyjson_val* m = yyjson_obj_get(val, "menu"))
                d.Menu = j.Name(m, "dialog menu");
            if (yyjson_val* h = yyjson_obj_get(val, "helpId"))
                d.HelpId = j.Uint(h, "dialog helpId");
            size_t ci, cn;
            yyjson_val* c;
            yyjson_arr_foreach(yyjson_obj_get(val, "controls"), ci, cn, c)
            {
                SalLangControl ctl;
                ctl.Name = j.Name(yyjson_obj_get(c, "name"), "control name");
                ctl.Id = j.Uint(yyjson_obj_get(c, "id"), "control id");
                ctl.Class = j.Text(yyjson_obj_get(c, "class"), "control class");
                if (yyjson_val* a = yyjson_obj_get(c, "classAtom"))
                    ctl.ClassAtom = yyjson_get_bool(a);
                if (yyjson_val* r = yyjson_obj_get(c, "textResource"))
                    ctl.TextResource = static_cast<int>(j.Uint(r, "control textResource"));
                else
                    ctl.Text = j.Text(yyjson_obj_get(c, "text"), "control text");
                ctl.Rect = j.Rect(yyjson_obj_get(c, "rect"), "control rect");
                ctl.Style = j.Names(yyjson_obj_get(c, "style"), "control style");
                ctl.ExStyle = j.Names(yyjson_obj_get(c, "exstyle"), "control exstyle");
                if (yyjson_val* h = yyjson_obj_get(c, "helpId"))
                    ctl.HelpId = j.Uint(h, "control helpId");
                if (yyjson_val* data = yyjson_obj_get(c, "data"))
                {
                    const std::string hex = j.Name(data, "control data");
                    if (hex.size() % 2 != 0)
                        j.Fail("control data must consist of hex byte pairs");
                    for (size_t k = 0; k + 1 < hex.size(); k += 2)
                    {
                        const char* first = hex.data() + k;
                        uint8_t byte = 0;
                        const auto parsed = std::from_chars(first, first + 2, byte, 16);
                        if (parsed.ec != std::errc{} || parsed.ptr != first + 2)
                        {
                            j.Fail("control data must consist of hex byte pairs");
                            break;
                        }
                        ctl.Data.push_back(byte);
                    }
                }
                d.Controls.push_back(std::move(ctl));
            }
            dialogIds[d.Name] = d.Id;
            Dialogs.emplace(d.Id, std::move(d));
        }
    if (yyjson_val* menus = yyjson_obj_get(root, "menus"))
        yyjson_obj_foreach(menus, i, n, key, val)
        {
            SalLangMenu m;
            m.Name.assign(yyjson_get_str(key), yyjson_get_len(key));
            m.Id = j.Uint(yyjson_obj_get(val, "id"), "menu id");
            m.Items = MenuItems(j, yyjson_obj_get(val, "items"));
            menuIds[m.Name] = m.Id;
            Menus.emplace(m.Id, std::move(m));
        }
    if (yyjson_val* accs = yyjson_obj_get(root, "accelerators"))
        yyjson_obj_foreach(accs, i, n, key, val)
        {
            SalLangAcceleratorTable t;
            t.Name.assign(yyjson_get_str(key), yyjson_get_len(key));
            t.Id = j.Uint(yyjson_obj_get(val, "id"), "accelerator table id");
            size_t ei, en2;
            yyjson_val* e;
            yyjson_arr_foreach(yyjson_obj_get(val, "entries"), ei, en2, e)
            {
                SalLangAccelerator a;
                a.Key = j.Name(yyjson_obj_get(e, "key"), "accelerator key");
                a.KeyCode = j.Uint(yyjson_obj_get(e, "keyCode"), "accelerator keyCode");
                a.Name = j.Name(yyjson_obj_get(e, "name"), "accelerator name");
                a.Id = j.Uint(yyjson_obj_get(e, "id"), "accelerator id");
                a.Flags = j.Names(yyjson_obj_get(e, "flags"), "accelerator flags");
                t.Entries.push_back(std::move(a));
            }
            Accelerators.emplace(t.Id, std::move(t));
        }

    if (!translation.empty() && j.Error.empty())
    {
        tr.D = yyjson_read(translation.data(), translation.size(), 0);
        yyjson_val* troot = tr.D != nullptr ? yyjson_doc_get_root(tr.D) : nullptr;
        if (troot == nullptr || !yyjson_is_obj(troot) || !yyjson_equals_str(yyjson_obj_get(troot, "format"), Format))
            j.Fail("translation is not a sally-lang/1 catalog");
        else if (j.Name(yyjson_obj_get(troot, "module"), "module") != ModuleName)
            j.Fail("translation is for another module");
        else
        {
            LanguageName = j.Name(yyjson_obj_get(troot, "language"), "language");
            if (yyjson_val* v = yyjson_obj_get(troot, "langid"))
                LanguageId = j.Uint(v, "langid");
            AuthorText = OptionalText(j, troot, "author");
            WebText = OptionalText(j, troot, "web");
            CommentText = OptionalText(j, troot, "comment");
            HelpDirText = OptionalText(j, troot, "helpDir");
            IncompleteText = OptionalText(j, troot, "incomplete");
            if (yyjson_val* strings = yyjson_obj_get(troot, "strings"))
                yyjson_obj_foreach(strings, i, n, key, val)
                {
                    auto id = stringIds.find(std::string(yyjson_get_str(key), yyjson_get_len(key)));
                    if (id == stringIds.end())
                        j.Fail("translated string not in English: " + std::string(yyjson_get_str(key)));
                    else
                        Strings[id->second] = j.Text(yyjson_obj_get(val, "text"), "translated string");
                }
            if (yyjson_val* dialogs = yyjson_obj_get(troot, "dialogs"))
                yyjson_obj_foreach(dialogs, i, n, key, val)
                {
                    auto id = dialogIds.find(std::string(yyjson_get_str(key), yyjson_get_len(key)));
                    if (id == dialogIds.end())
                    {
                        j.Fail("translated dialog not in English: " + std::string(yyjson_get_str(key)));
                        continue;
                    }
                    SalLangDialog& d = Dialogs[id->second];
                    d.Caption = j.Text(yyjson_obj_get(val, "caption"), "translated caption");
                    if (yyjson_val* size = yyjson_obj_get(val, "size"))
                    {
                        d.Rect.Cx = j.Int(yyjson_arr_get(size, 0), "translated dialog size");
                        d.Rect.Cy = j.Int(yyjson_arr_get(size, 1), "translated dialog size");
                    }
                    yyjson_val* controls = yyjson_obj_get(val, "controls");
                    for (SalLangControl& c : d.Controls)
                    {
                        yyjson_val* o = yyjson_obj_get(controls, c.Name.c_str());
                        if (o == nullptr)
                            continue;
                        if (c.TextResource < 0)
                            c.Text = j.Text(yyjson_obj_get(o, "text"), "translated control text");
                        if (yyjson_val* r = yyjson_obj_get(o, "rect"))
                            c.Rect = j.Rect(r, "translated control rect");
                    }
                }
            if (yyjson_val* menus = yyjson_obj_get(troot, "menus"))
                yyjson_obj_foreach(menus, i, n, key, val)
                {
                    auto id = menuIds.find(std::string(yyjson_get_str(key), yyjson_get_len(key)));
                    if (id == menuIds.end())
                        j.Fail("translated menu not in English: " + std::string(yyjson_get_str(key)));
                    else
                        MergeMenuItems(j, Menus[id->second].Items, yyjson_obj_get(val, "items"));
                }
        }
    }
    if (!j.Error.empty())
    {
        error = j.Error;
        Clear();
        return false;
    }
    return true;
}

namespace
{
bool ReadWholeFile(const std::filesystem::path& path, std::string& data)
{
    data.clear();
#ifdef _WIN32
    FILE* f = _wfopen(path.c_str(), L"rb");
#else
    FILE* f = fopen(path.c_str(), "rb");
#endif
    if (f == nullptr)
        return false;
    char buffer[65536];
    size_t got;
    while ((got = fread(buffer, 1, sizeof(buffer), f)) > 0)
        data.append(buffer, got);
    const bool ok = ferror(f) == 0;
    fclose(f);
    return ok;
}
}

bool CLanguageCatalog::LoadFiles(const std::filesystem::path& english, const std::filesystem::path& translation,
                                 std::string& error)
{
    std::string en, tr;
    if (!ReadWholeFile(english, en))
    {
        Clear();
        error = "cannot read " + english.u8string();
        return false;
    }
    if (!translation.empty() && !ReadWholeFile(translation, tr))
    {
        Clear();
        error = "cannot read " + translation.u8string();
        return false;
    }
    return Load(en, tr, error);
}

bool CLanguageCatalog::FindString(unsigned id, std::wstring& text) const
{
    auto it = Strings.find(id);
    if (it == Strings.end())
    {
        text.clear();
        return false;
    }
    text = it->second;
    return true;
}

const std::wstring* CLanguageCatalog::FindStringPointer(uint32_t id) const
{
    auto it = Strings.find(id);
    return it != Strings.end() ? &it->second : nullptr;
}

const SalLangDialog* CLanguageCatalog::FindDialog(uint32_t id) const
{
    auto it = Dialogs.find(id);
    return it != Dialogs.end() ? &it->second : nullptr;
}

const SalLangMenu* CLanguageCatalog::FindMenu(uint32_t id) const
{
    auto it = Menus.find(id);
    return it != Menus.end() ? &it->second : nullptr;
}

const SalLangMenu* CLanguageCatalog::FindMenu(const std::string& name) const
{
    for (const auto& m : Menus)
        if (m.second.Name == name)
            return &m.second;
    return nullptr;
}

const SalLangAcceleratorTable* CLanguageCatalog::FindAccelerators(uint32_t id) const
{
    auto it = Accelerators.find(id);
    return it != Accelerators.end() ? &it->second : nullptr;
}

bool SalLanguageCatalogFiles(const std::filesystem::path& module, std::filesystem::path& english,
                             std::filesystem::path& translation)
{
    using string_type = std::filesystem::path::string_type;
    string_type ext = module.extension().native(), language = module.stem().native();
    for (auto* s : {&ext, &language})
        for (auto& c : *s)
            if (c >= 'A' && c <= 'Z')
                c = static_cast<typename string_type::value_type>(c - 'A' + 'a');
    const auto is = [](const string_type& s, const char* ascii) {
        return s == std::filesystem::path(ascii).native();
    };
    if (!is(ext, ".slg") && !is(ext, ".json"))
        return false;
    english = module.parent_path() / "english.json";
    translation = is(language, "english") ? std::filesystem::path() : module.parent_path() / (language + std::filesystem::path(".json").native());
    return true;
}

namespace
{
std::filesystem::path NativePath(const wchar_t* path)
{
#ifdef _WIN32
    return std::filesystem::path(path);
#else
    std::string utf8;
    for (const wchar_t* p = path; *p != 0; p++)
    {
        uint32_t c = static_cast<uint32_t>(*p);
        if (c < 0x80)
            utf8 += static_cast<char>(c);
        else if (c < 0x800)
            utf8 += static_cast<char>(0xC0 | (c >> 6)), utf8 += static_cast<char>(0x80 | (c & 0x3F));
        else if (c < 0x10000)
            utf8 += static_cast<char>(0xE0 | (c >> 12)), utf8 += static_cast<char>(0x80 | ((c >> 6) & 0x3F)),
                utf8 += static_cast<char>(0x80 | (c & 0x3F));
        else
            utf8 += static_cast<char>(0xF0 | (c >> 18)), utf8 += static_cast<char>(0x80 | ((c >> 12) & 0x3F)),
                utf8 += static_cast<char>(0x80 | ((c >> 6) & 0x3F)), utf8 += static_cast<char>(0x80 | (c & 0x3F));
    }
    return std::filesystem::path(utf8);
#endif
}
}

std::shared_ptr<const ISalStringSource> SalLanguageCatalogForModule(const wchar_t* path)
{
    return SalLoadLanguageCatalogForModule(path);
}

std::shared_ptr<const CLanguageCatalog> SalLoadLanguageCatalogForModule(const wchar_t* path)
{
    std::filesystem::path english, translation;
    if (path == nullptr || !SalLanguageCatalogFiles(NativePath(path), english, translation))
        return nullptr;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(english, ec) ||
        (!translation.empty() && !std::filesystem::is_regular_file(translation, ec)))
        return nullptr;
    auto catalog = std::make_shared<CLanguageCatalog>();
    std::string error;
    if (!catalog->LoadFiles(english, translation, error))
        return nullptr;
    return catalog;
}

std::wstring SalCatalogFileName(const std::wstring& language)
{
    return language + L".json";
}

std::vector<std::wstring> SalCatalogLanguages(const std::vector<std::wstring>& fileNames)
{
    const std::wstring suffix = L".json";
    std::vector<std::wstring> languages;
    for (const std::wstring& name : fileNames)
    {
        if (name.size() <= suffix.size() || name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0)
            continue;
        const std::wstring language = name.substr(0, name.size() - suffix.size());
        if (language.find(L'.') == std::wstring::npos)
            languages.push_back(language);
    }
    std::sort(languages.begin(), languages.end());
    languages.erase(std::unique(languages.begin(), languages.end()), languages.end());
    return languages;
}

namespace
{
std::wstring LanguageStem(const std::wstring& name)
{
    std::wstring stem = name;
    const size_t dot = stem.find_last_of(L'.');
    if (dot != std::wstring::npos)
    {
        std::wstring ext = stem.substr(dot);
        for (wchar_t& c : ext)
            if (c >= L'A' && c <= L'Z')
                c = static_cast<wchar_t>(c - L'A' + L'a');
        if (ext == L".slg" || ext == L".json")
            stem.erase(dot);
    }
    for (wchar_t& c : stem)
        if (c >= L'A' && c <= L'Z')
            c = static_cast<wchar_t>(c - L'A' + L'a');
    return stem;
}
}

std::wstring SalLanguageFileName(const std::filesystem::path& langDirectory, const std::wstring& name)
{
    if (name.empty())
        return name;
    std::error_code ec;
    for (const wchar_t* ext : {L".json", L".slg"})
    {
        const std::wstring file = LanguageStem(name) + ext;
        if (std::filesystem::is_regular_file(langDirectory / file, ec))
            return file;
    }
    return name;
}

std::wstring SalPersistedLanguageName(const std::wstring& name)
{
    return name.empty() ? name : LanguageStem(name) + L".slg";
}

bool SalSameLanguage(const std::wstring& a, const std::wstring& b)
{
    return !a.empty() && LanguageStem(a) == LanguageStem(b);
}
