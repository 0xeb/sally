// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SiteManagement.h"
#include <algorithm>
#include <charconv>
#include <map>
#include <set>

namespace winscp {
namespace {
std::string Lower(std::string value) {
    for (auto& c : value) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return value;
}
bool Equal(std::string_view a, std::string_view b) { return Lower(std::string(a)) == Lower(std::string(b)); }
void Name(const std::string& name) {
    StrictUtf8Path(name);
    if (name.empty() || name.size() > 65536 || name.find_first_of("\r\n\t\\") != name.npos)
        throw std::invalid_argument("Saved session name is invalid");
    std::size_t begin = 0;
    for (;;) {
        const auto end = name.find('/', begin); const auto part = name.substr(begin, end - begin);
        if (part.empty() || part == "." || part == "..") throw std::invalid_argument("Saved session folder path is invalid");
        if (end == name.npos) return;
        begin = end + 1;
    }
}
std::string Trim(std::string value) {
    const auto begin = value.find_first_not_of(" \t\r");
    if (begin == value.npos) return {};
    return value.substr(begin, value.find_last_not_of(" \t\r") - begin + 1);
}
std::string Unmunge(std::string_view value) {
    std::string result;
    auto hex = [](char c) -> unsigned {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        throw std::invalid_argument("WinSCP INI contains invalid percent encoding");
    };
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (value[i] != '%') result += value[i];
        else {
            if (value.size() - i < 3) throw std::invalid_argument("WinSCP INI percent encoding is truncated");
            result += static_cast<char>(hex(value[i+1]) * 16 + hex(value[i+2])); i += 2;
        }
    }
    return StrictUtf8Path(result);
}
int Number(const std::string& value) {
    int result = 0; const auto parsed = std::from_chars(value.data(), value.data() + value.size(), result);
    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) throw std::invalid_argument("WinSCP INI contains an invalid number");
    return result;
}
}
SavedSite DefaultSavedSite(const std::vector<SavedSite>& sites) {
    for (const auto& site : sites) if (site.kind == SiteKind::Defaults) return site;
    SavedSite defaults; defaults.kind = SiteKind::Defaults; return defaults;
}
SavedSite NewSavedSite(const std::vector<SavedSite>& sites, std::string name) {
    Name(name); auto result = DefaultSavedSite(sites); result.kind = SiteKind::Site; result.name = std::move(name);
    result.passwordEnvelope.clear(); result.proxyPasswordEnvelope.clear(); result.upstreamPasswordEnvelope.clear(); result.legacyPasswordEnvelopes.clear(); return result;
}
void RenameSavedSite(std::vector<SavedSite>& sites, const std::string& from, const std::string& to, SessionNameEqual equal) {
    Name(from); Name(to); if (!equal) equal = Equal;
    const auto source = std::find_if(sites.begin(), sites.end(), [&](const SavedSite& site) { return equal(site.name, from); });
    if (source == sites.end() || source->kind == SiteKind::Defaults) throw std::invalid_argument("Saved session no longer exists");
    const bool folder = source->kind == SiteKind::Folder;
    if (folder && to.size() > from.size() && to[from.size()] == '/' && equal(to.substr(0, from.size()), from))
        throw std::invalid_argument("A session folder cannot be moved inside itself");
    auto staged = sites;
    for (auto& site : staged) if (equal(site.name, from) || (folder && site.name.size() > from.size() && site.name[from.size()] == '/' && equal(site.name.substr(0, from.size()), from)))
        site.name = to + site.name.substr(from.size());
    for (std::size_t i = 0; i < staged.size(); ++i) for (std::size_t j = 0; j < i; ++j)
        if (equal(staged[i].name, staged[j].name)) throw std::invalid_argument("Saved session rename would replace an existing record");
    EncodeSites(staged); sites.swap(staged);
}
std::vector<SavedSite> ImportWinScpIni(std::string_view input) {
    if (input.size() > 4 * 1024 * 1024) throw std::invalid_argument("WinSCP INI exceeds its import bound");
    if (input.substr(0, 3) == "\xef\xbb\xbf") input.remove_prefix(3);
    StrictUtf8Path(input);
    std::vector<SavedSite> result; SavedSite* site = nullptr; std::set<std::string> fields, names;
    while (!input.empty()) {
        const auto end = input.find('\n'); auto raw = std::string(input.substr(0, end));
        if (!raw.empty() && raw.back() == '\r') raw.pop_back();
        auto line = Trim(raw);
        input = end == input.npos ? std::string_view{} : input.substr(end + 1);
        if (line.size() > 65536) throw std::invalid_argument("WinSCP INI line exceeds its bound");
        if (line.empty() || line.front() == ';' || line.front() == '#') continue;
        if (line.front() == '[') {
            if (line.back() != ']') throw std::invalid_argument("WinSCP INI section is unterminated");
            site = nullptr; fields.clear(); const auto section = line.substr(1, line.size() - 2);
            if (section.size() < 9 || !Equal(section.substr(0, 9), "Sessions\\")) continue;
            auto name = Unmunge(section.substr(9)); Name(name);
            if (!names.insert(Lower(name)).second) throw std::invalid_argument("WinSCP INI session names collide");
            if (result.size() >= 10000) throw std::invalid_argument("WinSCP INI contains too many sessions");
            result.emplace_back(); site = &result.back(); site->name = std::move(name);
            if (Equal(site->name, "Default Settings")) { site->kind = SiteKind::Defaults; site->name.clear(); }
            continue;
        }
        if (!site) continue;
        const auto separator = raw.find('=');
        if (separator == raw.npos) throw std::invalid_argument("WinSCP INI setting has no value separator");
        const auto key = Trim(raw.substr(0, separator)), value = raw.substr(separator + 1), lower = Lower(key);
        if (key.empty() || !fields.insert(lower).second || fields.size() > 1024) throw std::invalid_argument("WinSCP INI has ambiguous or excessive fields");
        site->legacyValues.emplace_back(key, value);
        if (lower == "hostname") site->connection.host = Unmunge(value);
        else if (lower == "username") site->connection.user = Unmunge(value);
        else if (lower == "portnumber") { const int port = Number(value); if (port <= 0 || port > 65535) throw std::invalid_argument("Imported port is invalid"); site->connection.port = static_cast<unsigned>(port); }
        else if (lower == "fsprotocol") {
            const auto protocol = Number(value); site->protocol = protocol == 2 ? SessionProtocol::Sftp : protocol == 1 ? SessionProtocol::SftpWithScpFallback : protocol == 0 ? SessionProtocol::Scp : SessionProtocol::Unsupported;
        }
        else if (lower == "publickeyfile") site->connection.privateKeyFile = Unmunge(value);
        else if (lower == "sftpserver") site->connection.sftpServerCommand = Unmunge(value);
        else if (lower == "remotedirectory") site->remoteDirectory = Unmunge(value);
        else if (lower == "localdirectory") site->localDirectory = Unmunge(value);
        else if (lower == "compression" || lower == "tryagent" || lower == "updatedirectories") {
            const auto flag = Number(value); if (flag != 0 && flag != 1) throw std::invalid_argument("Imported flag is invalid");
            if (lower == "compression") site->connection.compression = flag != 0;
            else if (lower == "tryagent") site->connection.useAgent = flag != 0;
            else site->updateDirectories = flag != 0;
        }
        else if (lower == "sftpmaxversion") {
            const auto version = Number(value); if (version < -1) throw std::invalid_argument("Imported SFTP maximum is invalid");
            site->connection.sftp.maximumVersion = version == -1 ? 5 : static_cast<unsigned>((std::min)(version, 5));
        }
    }
    for (auto& imported : result) {
        std::map<std::string, std::string> values;
        for (const auto& value : imported.legacyValues) values.emplace(Lower(value.first), value.second);
        auto text = [&](const char* key, std::string fallback = {}) { const auto found = values.find(key); return found == values.end() ? fallback : Unmunge(found->second); };
        auto number = [&](const char* key, int fallback) { const auto found = values.find(key); return found == values.end() ? fallback : Number(found->second); };
        auto flag = [&](const char* key, bool fallback) { const auto value = number(key, fallback); if (value != 0 && value != 1) throw std::invalid_argument("Imported route flag is invalid"); return value != 0; };
        auto& proxy = imported.connection.proxy;
        const auto method = number("proxymethod", 0), dns = number("proxydns", 1);
        const bool tunnel = flag("tunnel", false);
        if (method < 0 || dns < 0 || dns > 2) throw std::invalid_argument("Imported proxy setting is invalid");
        if (method > 5) { imported.protocol = SessionProtocol::Unsupported; continue; }
        proxy.method = tunnel ? ProxyMethod::SshJump : method == 4 ? ProxyMethod::Telnet : method == 5 ? ProxyMethod::LocalCommand : static_cast<ProxyMethod>(method);
        if (method >= 4) { const auto field = values.find("proxytelnetcommand"); proxy.command = field == values.end() ? (method == 4 ? "connect %host %port\\n" : "") : field->second; }
        const auto port = number(tunnel ? "tunnelportnumber" : "proxyport", tunnel ? 22 : 8080);
        if (port <= 0 || port > 65535) throw std::invalid_argument("Imported proxy port is invalid");
        proxy.port = static_cast<unsigned>(port); proxy.host = text(tunnel ? "tunnelhostname" : "proxyhost");
        proxy.user = text(tunnel ? "tunnelusername" : "proxyusername");
        if (tunnel) {
            const auto separator = proxy.host.rfind('@');
            if (separator != proxy.host.npos) { proxy.user = proxy.host.substr(0, separator); proxy.host.erase(0, separator + 1); }
        }
        proxy.privateKeyFile = tunnel ? text("tunnelpublickeyfile") : "";
        proxy.fingerprint = tunnel ? text("tunnelhostkey") : "";
        proxy.dns = dns == 0 ? ProxyDns::Local : dns == 2 ? ProxyDns::Remote : ProxyDns::Automatic;
        proxy.proxyLocalhost = tunnel || flag("proxylocalhost", false); proxy.useAgent = tunnel && imported.connection.useAgent;
        if (proxy.method != ProxyMethod::None && proxy.method != ProxyMethod::LocalCommand && proxy.host.empty()) throw std::invalid_argument("Imported proxy host is missing");
        if (method && tunnel) {
            auto& upstream = imported.connection.upstreamProxy;
            upstream.method = method == 4 ? ProxyMethod::Telnet : method == 5 ? ProxyMethod::LocalCommand : static_cast<ProxyMethod>(method);
            upstream.host = text("proxyhost"); upstream.user = text("proxyusername");
            const auto upstreamPort = number("proxyport", 8080);
            if (upstreamPort <= 0 || upstreamPort > 65535 || (method != 5 && upstream.host.empty())) throw std::invalid_argument("Imported upstream proxy endpoint is invalid");
            upstream.port = static_cast<unsigned>(upstreamPort); upstream.dns = dns == 0 ? ProxyDns::Local : dns == 2 ? ProxyDns::Remote : ProxyDns::Automatic;
            upstream.proxyLocalhost = flag("proxylocalhost", false);
            const auto command = values.find("proxytelnetcommand"); if (command != values.end()) upstream.command = command->second;
        }
    }
    EncodeSites(result); return result;
}
std::vector<SavedSite> MergeImportedSites(const std::vector<SavedSite>& existing, const std::vector<SavedSite>& imported, SessionNameEqual equal) {
    if (!equal) equal = Equal;
    auto result = existing;
    for (auto site : imported) {
        auto exists = [&](const std::string& name) { return std::any_of(result.begin(), result.end(), [&](const SavedSite& current) { return equal(name, current.name); }); };
        if (site.kind == SiteKind::Folder && std::any_of(result.begin(), result.end(), [&](const SavedSite& current) { return current.kind == SiteKind::Folder && equal(site.name, current.name); })) continue;
        if (site.kind == SiteKind::Defaults && exists("")) { site.name = "Imported Default Settings"; site.kind = SiteKind::Site; }
        const auto original = site.name;
        for (unsigned suffix = 2; exists(site.name); ++suffix) {
            if (suffix > 10001) throw std::invalid_argument("Too many imported session name collisions");
            site.name = original + " (imported " + std::to_string(suffix) + ')';
        }
        result.push_back(std::move(site));
    }
    EncodeSites(result); return result;
}
}
