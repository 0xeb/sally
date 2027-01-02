// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CopyNames.h"
#include "SftpFileSystem.h"
#include <algorithm>

namespace winscp {
namespace {
void Validate(const std::string& name) {
    StrictUtf8Path(name);
    if (name.empty() || name == "." || name == ".." || name.find('/') != name.npos)
        throw std::invalid_argument("Copy name transformation produced an invalid component");
}
int Hex(char ch) { return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1; }
bool Invalid(unsigned char ch) { return ch < 32 || std::string_view("<>:\"/\\|?*").find(static_cast<char>(ch)) != std::string_view::npos; }
bool Token(unsigned char ch) { return Invalid(ch) || ch == '%'; }
bool Device(std::string name) {
    name.resize(name.find('.') == name.npos ? name.size() : name.find('.'));
    while (!name.empty() && name.back() == ' ') name.pop_back();
    for (auto& ch : name) if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
    return name == "CON" || name == "AUX" || name == "PRN" || name == "NUL" ||
        (name.size() == 4 && (name.compare(0, 3, "COM") == 0 || name.compare(0, 3, "LPT") == 0) && name[3] >= '1' && name[3] <= '9');
}
std::string Change(const std::string& name, bool upper, const CopyNameOptions& options) {
    if (options.changeCase) return options.changeCase(name, upper);
    auto result = name;
    for (auto& ch : result) {
        if (static_cast<unsigned char>(ch) >= 128) throw std::invalid_argument("Unicode copy-name case changes require the platform string adapter");
        if (upper && ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
        else if (!upper && ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
    }
    return result;
}
std::size_t Characters(std::string_view text) {
    return static_cast<std::size_t>(std::count_if(text.begin(), text.end(), [](char ch) { return (static_cast<unsigned char>(ch) & 0xc0) != 0x80; }));
}
std::string Case(std::string name, const CopyNameOptions& options) {
    switch (options.nameCase) {
    case CopyNameCase::NoChange: break;
    case CopyNameCase::Upper: name = Change(name, true, options); break;
    case CopyNameCase::Lower: name = Change(name, false, options); break;
    case CopyNameCase::FirstUpper: {
        std::size_t end = 1; while (end < name.size() && (static_cast<unsigned char>(name[end]) & 0xc0) == 0x80) ++end;
        name = Change(name.substr(0, end), true, options) + Change(name.substr(end), false, options); break;
    }
    case CopyNameCase::LowerShort: {
        const auto dot = name.find('.');
        if (Characters(name) <= 12 && (dot == name.npos || Characters(std::string_view(name).substr(0, dot)) < 9) && name == Change(name, true, options))
            name = Change(name, false, options);
        break;
    }
    default: throw std::invalid_argument("Invalid copy-name case policy");
    }
    return name;
}
std::string Restore(const std::string& name) {
    std::string result;
    for (std::size_t i = 0; i < name.size(); ++i) {
        if (name[i] == '%' && name.size() - i >= 3 && Hex(name[i+1]) >= 0 && Hex(name[i+2]) >= 0) {
            const auto ch = static_cast<unsigned char>((Hex(name[i+1]) << 4) | Hex(name[i+2]));
            if (ch && (Token(ch) || ((ch == ' ' || ch == '.') && i + 3 == name.size()))) { result += static_cast<char>(ch); i += 2; continue; }
            if (!ch && (i + 3 == name.size() || name[i+3] == '.') && Device(name.substr(0, i) + name.substr(i+3))) { i += 2; continue; }
        }
        result += name[i];
    }
    return result;
}
std::string Escape(const std::string& name, const CopyNameOptions& options) {
    constexpr char hex[] = "0123456789ABCDEF"; std::string result;
    for (std::size_t i = 0; i < name.size(); ++i) {
        const auto ch = static_cast<unsigned char>(name[i]); bool invalid = Invalid(ch) || ((ch == ' ' || ch == '.') && i + 1 == name.size());
        if (options.invalid == InvalidNamePolicy::Tokens && ch == '%' && name.size() - i >= 3 && Hex(name[i+1]) >= 0 && Hex(name[i+2]) >= 0) {
            const auto decoded = static_cast<unsigned char>((Hex(name[i+1]) << 4) | Hex(name[i+2]));
            invalid = Token(decoded) || ((decoded == '.' || decoded == ' ') && i + 3 == name.size()) ||
                (!decoded && (i + 3 == name.size() || name[i+3] == '.') && Device(name.substr(0, i) + name.substr(i+3)));
        }
        if (!invalid) result += static_cast<char>(ch);
        else if (options.invalid == InvalidNamePolicy::Replace) result += options.replacement;
        else { result += '%'; result += hex[ch >> 4]; result += hex[ch & 15]; }
    }
    if (Device(result)) result.insert(result.find('.') == result.npos ? result.size() : result.find('.'), options.invalid == InvalidNamePolicy::Replace ? std::string(1, options.replacement) : "%00");
    return result;
}
}
std::string MapCopyName(std::string name, bool upload, const CopyNameOptions& options) {
    Validate(name); name = Case(std::move(name), options); Validate(name);
    if (static_cast<unsigned>(options.invalid) > static_cast<unsigned>(InvalidNamePolicy::Off)) throw std::invalid_argument("Invalid local filename policy");
    if (options.windowsLocal && options.invalid != InvalidNamePolicy::Off) {
        if (options.invalid == InvalidNamePolicy::Replace && (Invalid(static_cast<unsigned char>(options.replacement)) || options.replacement == ' ' || options.replacement == '.'))
            throw std::invalid_argument("Choose an ordinary replacement character for local names");
        name = upload ? (options.invalid == InvalidNamePolicy::Tokens ? Restore(name) : name) : Escape(name, options);
    }
    Validate(name); return name;
}
}
