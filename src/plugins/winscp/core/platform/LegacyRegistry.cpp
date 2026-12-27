// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "LegacyRegistry.h"
#ifdef _WIN32
#include <vector>
#include <stdexcept>
#include <cstdint>
#include <cstring>

namespace winscp {
namespace {
struct Key {
    HKEY value = nullptr;
    ~Key() { if (value) RegCloseKey(value); }
};
std::string Utf8Registry(const wchar_t* text, std::size_t length) {
    if (!length) return {};
    if (length > 65536) throw std::runtime_error("WinSCP registry text exceeds its import bound");
    const auto count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, static_cast<int>(length), nullptr, 0, nullptr, nullptr);
    if (!count) throw std::runtime_error("WinSCP registry text contains invalid UTF-16");
    std::string result(count, '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, static_cast<int>(length), result.data(), count, nullptr, nullptr) != count)
        throw std::runtime_error("Converting WinSCP registry text failed");
    if (result.find_first_of("\r\n\0", 0, 3) != result.npos) throw std::runtime_error("WinSCP registry text contains a line separator or zero byte");
    return result;
}
std::string QuoteRegistry(const std::string& value) {
    std::string result = "\"";
    for (const auto c : value) { if (c == '"' || c == '\\') result += '\\'; result += c; }
    return result + '"';
}
struct Information { DWORD children = 0, childLength = 0, values = 0, nameLength = 0, valueLength = 0; FILETIME written{}; };
Information Inspect(HKEY key) {
    Information value;
    if (RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, &value.children, &value.childLength, nullptr, &value.values,
        &value.nameLength, &value.valueLength, nullptr, &value.written) != ERROR_SUCCESS)
        throw std::runtime_error("Reading WinSCP registry information failed");
    if (value.children > 10000 || value.childLength > 65536 || value.values > 1024 || value.nameLength > 65536 || value.valueLength > 131072)
        throw std::runtime_error("WinSCP registry data exceeds its import bound");
    return value;
}
bool Unchanged(const FILETIME& a, const FILETIME& b) { return a.dwLowDateTime == b.dwLowDateTime && a.dwHighDateTime == b.dwHighDateTime; }
}
std::string ReadWinScpRegistryExport(HKEY root, const std::wstring& sessionsKey) {
    Key sessions;
    const auto opened = RegOpenKeyExW(root, sessionsKey.c_str(), 0, KEY_READ, &sessions.value);
    if (opened == ERROR_FILE_NOT_FOUND) throw std::runtime_error("No current-user WinSCP registry sessions were found");
    if (opened != ERROR_SUCCESS) throw std::runtime_error("Opening current-user WinSCP registry sessions failed");
    const auto original = Inspect(sessions.value);
    std::string result = "Windows Registry Editor Version 5.00\n";
    std::vector<wchar_t> name(static_cast<std::size_t>(original.childLength) + 1);
    for (DWORD i = 0; i < original.children; ++i) {
        DWORD length = static_cast<DWORD>(name.size());
        if (RegEnumKeyExW(sessions.value, i, name.data(), &length, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
            throw std::runtime_error("WinSCP registry sessions changed during import");
        const auto sessionName = Utf8Registry(name.data(), length);
        if (sessionName.find_first_of("[]\\") != sessionName.npos) throw std::runtime_error("WinSCP registry session name is invalid");
        Key session;
        if (RegOpenKeyExW(sessions.value, std::wstring(name.data(), length).c_str(), 0, KEY_READ, &session.value) != ERROR_SUCCESS)
            throw std::runtime_error("Opening an imported WinSCP session failed");
        const auto initial = Inspect(session.value);
        if (initial.children) throw std::runtime_error("WinSCP registry session contains unexpected nested keys");
        result += "[HKEY_CURRENT_USER\\Software\\Martin Prikryl\\WinSCP 2\\Sessions\\" + sessionName + "]\n";
        std::vector<wchar_t> valueName(static_cast<std::size_t>(initial.nameLength) + 1);
        std::vector<wchar_t> bytes(static_cast<std::size_t>(initial.valueLength) / sizeof(wchar_t) + 1);
        for (DWORD field = 0; field < initial.values; ++field) {
            DWORD nameSize = static_cast<DWORD>(valueName.size()), byteSize = static_cast<DWORD>(bytes.size() * sizeof(wchar_t)), type = 0;
            if (RegEnumValueW(session.value, field, valueName.data(), &nameSize, nullptr, &type, reinterpret_cast<BYTE*>(bytes.data()), &byteSize) != ERROR_SUCCESS)
                throw std::runtime_error("WinSCP registry session changed during import");
            result += QuoteRegistry(Utf8Registry(valueName.data(), nameSize)) + '=';
            if (type == REG_DWORD && byteSize == sizeof(DWORD)) {
                DWORD number = 0; std::memcpy(&number, bytes.data(), sizeof(number));
                constexpr char digits[] = "0123456789abcdef"; result += "dword:";
                for (int shift = 28; shift >= 0; shift -= 4) result += digits[(number >> shift) & 15];
            } else if ((type == REG_SZ || type == REG_EXPAND_SZ) && byteSize >= sizeof(wchar_t) && byteSize % sizeof(wchar_t) == 0 && bytes[byteSize / sizeof(wchar_t) - 1] == 0) {
                result += QuoteRegistry(Utf8Registry(bytes.data(), byteSize / sizeof(wchar_t) - 1));
            } else throw std::runtime_error("WinSCP registry session has an unsupported value type");
            result += '\n';
            if (result.size() > 4 * 1024 * 1024) throw std::runtime_error("WinSCP registry export exceeds its import bound");
        }
        if (!Unchanged(initial.written, Inspect(session.value).written)) throw std::runtime_error("WinSCP registry session changed during import");
    }
    if (!Unchanged(original.written, Inspect(sessions.value).written)) throw std::runtime_error("WinSCP registry sessions changed during import");
    return result;
}
}
#endif
