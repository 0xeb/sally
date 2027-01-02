// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SessionData.h"
#include <algorithm>

namespace winscp {
namespace {
int Hex(char ch)
{ return ch >= '0' && ch <= '9' ? ch-'0' : ch >= 'a' && ch <= 'f' ? ch-'a'+10 : ch >= 'A' && ch <= 'F' ? ch-'A'+10 : -1; }
bool EqualAscii(std::string_view a, std::string_view b)
{
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        auto lower = [](char ch) { return ch >= 'A' && ch <= 'Z' ? ch + ('a'-'A') : ch; };
        if (lower(a[i]) != lower(b[i])) return false;
    }
    return true;
}
std::string Decode(std::string_view input)
{ auto decoded = Secret::FromEncoded(input); return std::string(decoded.View()); }
std::string EncodeUser(std::string_view user)
{
    constexpr char hex[] = "0123456789ABCDEF";
    std::string result;
    for (const auto byte : user) {
        const auto ch = static_cast<unsigned char>(byte);
        if (ch >= 128 || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
            (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.' || ch == '~') result += byte;
        else { result += '%'; result += hex[ch >> 4]; result += hex[ch & 15]; }
    }
    return result;
}
unsigned Port(std::string_view input)
{
    if (input.empty()) throw std::invalid_argument("Session port is missing");
    unsigned value = 0;
    for (const auto ch : input) {
        if (ch < '0' || ch > '9' || value > 6553 || (value == 6553 && ch > '5'))
            throw std::invalid_argument("Session port is invalid");
        value = value * 10 + static_cast<unsigned>(ch - '0');
    }
    if (!value) throw std::invalid_argument("Session port is invalid");
    return value;
}
}
Secret::Secret(std::string_view value) : bytes_(value.begin(), value.end()) {}
Secret::~Secret() { Wipe(); }
void Secret::Wipe() noexcept
{ volatile char* data = bytes_.data(); for (std::size_t i = 0; i < bytes_.size(); ++i) data[i] = 0; }
Secret::Secret(Secret&& other) noexcept : bytes_(std::move(other.bytes_)) {}
Secret& Secret::operator=(Secret&& other) noexcept
{ if (this != &other) { Wipe(); bytes_ = std::move(other.bytes_); } return *this; }
std::string_view Secret::View() const noexcept
{ return {bytes_.empty() ? "" : bytes_.data(), bytes_.size()}; }
Secret Secret::FromEncoded(std::string_view input)
{
    Secret output;
    output.bytes_.reserve(input.size());
    for (std::size_t i = 0; i < input.size(); ++i) {
        char byte = input[i];
        if (byte == '%') {
            if (input.size() - i < 3 || Hex(input[i+1]) < 0 || Hex(input[i+2]) < 0)
                throw std::invalid_argument("Session information has an invalid escape");
            byte = static_cast<char>(Hex(input[i+1]) * 16 + Hex(input[i+2])); i += 2;
        }
        if (!byte) throw std::invalid_argument("Session information contains a zero byte");
        output.bytes_.push_back(byte);
    }
    return output;
}
bool SftpAvailable(SessionProtocol protocol) noexcept
{ return protocol == SessionProtocol::Sftp || protocol == SessionProtocol::SftpWithScpFallback; }
SessionAddress ParseSessionPath(std::string_view input, const std::vector<SavedSite>& sites, SessionNameEqual sameName)
{
    if (input.find('\0') != std::string_view::npos) throw std::invalid_argument("Session path contains a zero byte");
    SessionAddress address;
    std::optional<SessionProtocol> forced;
    for (const auto prefix : {std::string_view("sftp:"), std::string_view("scp:"), std::string_view("winscp:")}) {
        if (input.size() >= prefix.size() && EqualAscii(input.substr(0, prefix.size()), prefix)) {
            if (prefix == "sftp:") forced = SessionProtocol::Sftp;
            if (prefix == "scp:") forced = SessionProtocol::Scp;
            input.remove_prefix(prefix.size()); break;
        }
    }
    if (input.substr(0, 2) != "//") { address.path = std::string(input); if (forced) address.protocol = *forced; return address; }
    input.remove_prefix(2);
    if (!sameName) sameName = EqualAscii;
    const SavedSite* saved = nullptr;
    for (const auto& site : sites) {
        if (site.kind != SiteKind::Site) continue;
        if (site.name.empty() || site.name.size() > input.size() || (saved && saved->name.size() >= site.name.size())) continue;
        if ((site.name.size() == input.size() || input[site.name.size()] == '/') && sameName(site.name, input.substr(0, site.name.size()))) saved = &site;
    }
    if (saved) {
        address.savedSite = saved->name; address.connection = saved->connection;
        address.protocol = forced.value_or(saved->protocol); address.portSpecified = true;
        address.path = input.size() == saved->name.size() ? saved->remoteDirectory : std::string(input.substr(saved->name.size()));
        return address;
    }
    const auto slash = input.find('/');
    auto endpoint = input.substr(0, slash);
    address.path = slash == std::string_view::npos ? std::string() : std::string(input.substr(slash));
    ConnectionOptions options;
    const SavedSite* defaults = nullptr;
    for (const auto& site : sites) if (site.kind == SiteKind::Defaults) { defaults = &site; options = site.connection; break; }
    const auto at = endpoint.rfind('@');
    if (at != std::string_view::npos) {
        const auto info = endpoint.substr(0, at); endpoint.remove_prefix(at+1);
        const auto colon = info.find(':');
        options.user = Decode(info.substr(0, colon));
        if (colon != std::string_view::npos) {
            address.passwordSpecified = true;
            address.password = Secret::FromEncoded(info.substr(colon+1));
        }
    }
    if (endpoint.empty()) throw std::invalid_argument("Session host is missing");
    if (endpoint.front() == '[') {
        const auto bracket = endpoint.find(']');
        if (bracket == std::string_view::npos || bracket < 2) throw std::invalid_argument("Session IPv6 host is invalid");
        options.host = std::string(endpoint.substr(1, bracket-1));
        if (options.host.find(':') == std::string::npos) throw std::invalid_argument("Session IPv6 host is invalid");
        const auto suffix = endpoint.substr(bracket+1);
        if (!suffix.empty()) {
            if (suffix.front() != ':') throw std::invalid_argument("Session IPv6 port is invalid");
            options.port = Port(suffix.substr(1)); address.portSpecified = true;
        }
    } else {
        const auto colon = endpoint.find(':');
        options.host = std::string(endpoint.substr(0, colon));
        if (colon != std::string_view::npos) { options.port = Port(endpoint.substr(colon+1)); address.portSpecified = true; }
    }
    if (options.host.empty() || options.host.find_first_of("@[]\\\r\n\t ") != std::string::npos)
        throw std::invalid_argument("Session host is invalid");
    if (defaults && (!EqualAscii(options.host, defaults->connection.host) || options.port != defaults->connection.port)) options.fingerprint.clear();
    address.connection = std::move(options); address.protocol = forced.value_or(defaults ? defaults->protocol : SessionProtocol::Sftp); return address;
}
std::string CanonicalSessionPath(const ConnectionOptions& options, const std::string& path)
{
    if (options.host.empty() || options.port == 0 || options.port > 65535 || options.host.find_first_of("@[]\\/\r\n\t ") != std::string::npos || options.host.find('\0') != std::string::npos ||
        options.user.find('\0') != std::string::npos || path.find('\0') != std::string::npos)
        throw std::invalid_argument("Cannot format invalid session information");
    auto result = std::string("//");
    if (!options.user.empty()) result += EncodeUser(options.user) + '@';
    result += options.host.find(':') == std::string::npos ? options.host : '[' + options.host + ']';
    if (options.port != 22) result += ':' + std::to_string(options.port);
    if (!path.empty()) result += (path.front() == '/' ? "" : "/") + path;
    return result;
}
bool SameSession(const ConnectionOptions& a, const ConnectionOptions& b)
{ return EqualAscii(a.host, b.host) && a.user == b.user && a.port == b.port; }
bool MatchesSession(const ConnectionOptions& current, const SessionAddress& candidate)
{
    if (!candidate.connection) return true;
    const auto& other = *candidate.connection;
    return EqualAscii(current.host, other.host) && (other.user.empty() || current.user == other.user) &&
        (!candidate.portSpecified || current.port == other.port);
}
}
