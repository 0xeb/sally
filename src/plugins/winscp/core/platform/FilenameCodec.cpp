// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "FilenameCodec.h"
#include <algorithm>
#include <cctype>
#include <limits>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <iconv.h>
#include <langinfo.h>
#include <locale.h>
#include <cerrno>
#endif

namespace winscp {
namespace {
constexpr std::size_t Bound = 4 * 1024 * 1024;
#ifdef _WIN32
std::wstring Wide(std::string_view value, UINT page) {
    if (value.size() > Bound || value.find('\0') != value.npos) throw std::invalid_argument("Filename exceeds its encoding bounds");
    if (value.empty()) return {};
    const auto flags = page == CP_UTF8 ? MB_ERR_INVALID_CHARS : 0;
    const int count = MultiByteToWideChar(page, flags, value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (!count) throw std::invalid_argument("Filename cannot be decoded using its configured encoding");
    std::wstring result(count, L'\0');
    if (MultiByteToWideChar(page, flags, value.data(), static_cast<int>(value.size()), result.data(), count) != count)
        throw std::invalid_argument("Filename decoding failed");
    return result;
}
std::string Narrow(const std::wstring& value, UINT page) {
    if (value.empty()) return {};
    BOOL replacement = FALSE;
    auto* used = page == CP_UTF8 ? nullptr : &replacement;
    const auto flags = page == CP_UTF8 ? WC_ERR_INVALID_CHARS : WC_NO_BEST_FIT_CHARS;
    const int count = WideCharToMultiByte(page, flags, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, used);
    if (!count || replacement) throw std::invalid_argument("Filename cannot be represented using its configured encoding");
    std::string result(count, '\0');
    if (WideCharToMultiByte(page, flags, value.data(), static_cast<int>(value.size()), result.data(), count, nullptr, used) != count || replacement)
        throw std::invalid_argument("Filename encoding failed");
    return result;
}
#else
std::string Convert(std::string_view value, const std::string& from, const std::string& to) {
    if (value.size() > Bound || value.find('\0') != value.npos) throw std::invalid_argument("Filename exceeds its encoding bounds");
    const auto converter = iconv_open(to.c_str(), from.c_str());
    if (converter == reinterpret_cast<iconv_t>(-1)) throw std::invalid_argument("Filename encoding is not supported");
    struct Close { iconv_t handle; ~Close() { iconv_close(handle); } } close{converter};
    std::string result(value.size() * 4 + 32, '\0');
    char* input = const_cast<char*>(value.data()); std::size_t remaining = value.size();
    char* output = result.data(); std::size_t available = result.size();
    if (iconv(converter, &input, &remaining, &output, &available) == static_cast<std::size_t>(-1) || remaining ||
        iconv(converter, nullptr, nullptr, &output, &available) == static_cast<std::size_t>(-1))
        throw std::invalid_argument("Filename cannot be converted using its configured encoding");
    result.resize(result.size() - available); return result;
}
#endif
}
SftpPathCodec CreateSftpPathCodec(const std::string& encoding) {
    if (encoding.empty() || encoding.size() > 80 || encoding.find('\0') != encoding.npos || encoding.find('/') != encoding.npos)
        throw std::invalid_argument("Filename encoding name is invalid");
    auto name = encoding;
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    if (name == "UTF-8" || name == "UTF8" || name == "65001" || name == "CP65001") return {};
#ifdef _WIN32
    UINT page = 0;
    if (name == "SYSTEM") page = GetACP();
    else {
        if (name == "ISO-8859-1") name = "28591";
        if (name.rfind("WINDOWS-", 0) == 0) name.erase(0, 8);
        if (name.rfind("CP", 0) == 0) name.erase(0, 2);
        if (name.empty() || name.size() > 5 || name.find_first_not_of("0123456789") != name.npos)
            throw std::invalid_argument("Use UTF-8, System or a Windows code page such as CP1252");
        page = static_cast<UINT>(std::stoul(name));
    }
    if (!IsValidCodePage(page)) throw std::invalid_argument("Filename code page is unavailable");
    if (page == CP_UTF8) return {};
    if (Narrow(L"./a/A_", page) != "./a/A_") throw std::invalid_argument("Filename encoding must preserve ASCII path separators");
    return {
        [page](std::string_view text) {
            const auto checked = StrictUtf8Path(text); const auto wide = Wide(checked, CP_UTF8); auto bytes = Narrow(wide, page);
            if (Wide(bytes, page) != wide) throw std::invalid_argument("Filename conversion is not reversible"); return bytes;
        },
        [page](std::string_view bytes) {
            const auto wide = Wide(bytes, page);
            if (Narrow(wide, page) != bytes) throw std::invalid_argument("Filename conversion is not reversible");
            return StrictUtf8Path(Narrow(wide, CP_UTF8));
        }
    };
#else
    if (name == "SYSTEM") {
        const auto locale = newlocale(LC_CTYPE_MASK, "", nullptr);
        if (!locale) throw std::invalid_argument("System filename locale is unavailable");
        name = nl_langinfo_l(CODESET, locale); freelocale(locale);
    } else if (name.find_first_not_of("0123456789") == name.npos) name = name == "28591" ? "ISO-8859-1" : "CP" + name;
    Convert({}, name, "UTF-8"); Convert({}, "UTF-8", name);
    if (Convert("./a/A_", "UTF-8", name) != "./a/A_") throw std::invalid_argument("Filename encoding must preserve ASCII path separators");
    return {
        [name](std::string_view text) {
            const auto checked = StrictUtf8Path(text); auto bytes = Convert(checked, "UTF-8", name);
            if (Convert(bytes, name, "UTF-8") != checked)
                throw std::invalid_argument("Filename conversion is not reversible");
            return bytes;
        },
        [name](std::string_view bytes) {
            auto text = StrictUtf8Path(Convert(bytes, name, "UTF-8"));
            if (Convert(text, "UTF-8", name) != bytes)
                throw std::invalid_argument("Filename conversion is not reversible");
            return text;
        }
    };
#endif
}
}
