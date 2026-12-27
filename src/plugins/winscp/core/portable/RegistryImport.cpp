// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SiteManagement.h"
#include <charconv>

namespace winscp {
namespace {
std::string TrimRegistry(std::string_view value) {
    const auto first = value.find_first_not_of(" \t\r");
    if (first == value.npos) return {};
    return std::string(value.substr(first, value.find_last_not_of(" \t\r") - first + 1));
}
std::string QuotedRegistry(std::string_view value, std::size_t& at) {
    if (at >= value.size() || value[at++] != '"') throw std::invalid_argument("Registry text requires a quoted string");
    std::string result;
    while (at < value.size()) {
        auto c = value[at++];
        if (c == '"') return result;
        if (c == '\\') {
            if (at == value.size() || (value[at] != '\\' && value[at] != '"')) throw std::invalid_argument("Registry string has an invalid escape");
            c = value[at++];
        }
        if (c == '\r' || c == '\n' || c == '\0') throw std::invalid_argument("Registry string contains a line separator or zero byte");
        result += c;
    }
    throw std::invalid_argument("Registry string is unterminated");
}
bool EqualRegistry(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? c + 'a' - 'A' : c; };
        if (lower(a[i]) != lower(b[i])) return false;
    }
    return true;
}
}
std::vector<SavedSite> ImportWinScpRegistryExport(std::string_view input) {
    if (input.size() > 4 * 1024 * 1024) throw std::invalid_argument("WinSCP registry export exceeds its import bound");
    if (input.substr(0, 3) == "\xef\xbb\xbf") input.remove_prefix(3);
    StrictUtf8Path(input);
    constexpr std::string_view prefix = "HKEY_CURRENT_USER\\Software\\Martin Prikryl\\WinSCP 2\\Sessions\\";
    bool header = false, selected = false; std::string ini;
    while (!input.empty()) {
        const auto end = input.find('\n'); const auto line = TrimRegistry(input.substr(0, end));
        input = end == input.npos ? std::string_view{} : input.substr(end + 1);
        if (line.size() > 65536) throw std::invalid_argument("Registry export line exceeds its bound");
        if (line.empty() || line.front() == ';') continue;
        if (!header) {
            if (line != "Windows Registry Editor Version 5.00" && line != "REGEDIT4") throw std::invalid_argument("The file is not a Windows registry export");
            header = true; continue;
        }
        if (line.front() == '[') {
            selected = false;
            if (line.back() != ']') throw std::invalid_argument("Registry export key is unterminated");
            auto key = std::string_view(line).substr(1, line.size()-2); const bool deleting = !key.empty() && key.front() == '-';
            if (deleting) key.remove_prefix(1);
            if (key.size() <= prefix.size() || !EqualRegistry(key.substr(0, prefix.size()), prefix)) continue;
            if (deleting || key.substr(prefix.size()).find('\\') != key.npos) throw std::invalid_argument("WinSCP registry import requires ordinary session records");
            selected = true; ini += "[Sessions\\" + std::string(key.substr(prefix.size())) + "]\n"; continue;
        }
        if (!selected) continue;
        std::size_t at = 0; const auto key = QuotedRegistry(line, at);
        if (key.empty() || key.find_first_of("=\r\n") != key.npos || at >= line.size() || line[at++] != '=') throw std::invalid_argument("Registry export assignment is invalid");
        std::string value;
        if (at < line.size() && line[at] == '"') {
            value = QuotedRegistry(line, at);
            if (at != line.size()) throw std::invalid_argument("Registry string has trailing data");
        } else {
            const auto raw = std::string_view(line).substr(at);
            if (raw.size() != 14 || !EqualRegistry(raw.substr(0, 6), "dword:")) throw std::invalid_argument("Registry import supports string and DWORD session values");
            std::uint32_t number = 0; const auto parsed = std::from_chars(raw.data()+6, raw.data()+raw.size(), number, 16);
            if (parsed.ec != std::errc{} || parsed.ptr != raw.data()+raw.size()) throw std::invalid_argument("Registry DWORD is invalid");
            value = std::to_string(number);
        }
        ini += key + '=' + value + '\n';
        if (ini.size() > 4 * 1024 * 1024) throw std::invalid_argument("Imported registry session data exceeds its bound");
    }
    if (!header) throw std::invalid_argument("Registry export header is missing");
    return ImportWinScpIni(ini);
}
}
