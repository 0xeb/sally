// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "SecureShell.h"
#include <optional>

namespace winscp {
// Ephemeral input only. Stored sites hold the password manager's opaque envelope.
class Secret
{
public:
    Secret() = default;
    explicit Secret(std::string_view);
    ~Secret();
    Secret(const Secret&) = delete;
    Secret& operator=(const Secret&) = delete;
    Secret(Secret&&) noexcept;
    Secret& operator=(Secret&&) noexcept;
    std::string_view View() const noexcept;
    bool Empty() const noexcept { return View().empty(); }
    static Secret FromEncoded(std::string_view);
private:
    void Wipe() noexcept;
    std::vector<char> bytes_;
};
enum class SessionProtocol { Sftp, Scp, SftpWithScpFallback, Unsupported };
enum class SiteKind { Site, Folder, Defaults };
bool SftpAvailable(SessionProtocol) noexcept;
struct SavedSite
{
    std::string name;
    SiteKind kind = SiteKind::Site;
    ConnectionOptions connection;
    SessionProtocol protocol = SessionProtocol::Sftp;
    std::string remoteDirectory, localDirectory;
    bool updateDirectories = false;
    std::vector<std::uint8_t> passwordEnvelope;
    std::vector<std::uint8_t> proxyPasswordEnvelope;
    std::vector<std::uint8_t> upstreamPasswordEnvelope;
    std::vector<std::pair<std::string, std::vector<std::uint8_t>>> legacyPasswordEnvelopes;
    // Import preserves unported legacy values instead of silently rewriting them.
    std::vector<std::pair<std::string, std::string>> legacyValues;
};
struct SessionAddress
{
    std::optional<ConnectionOptions> connection;
    Secret password;
    std::string path, savedSite;
    SessionProtocol protocol = SessionProtocol::Sftp;
    bool portSpecified = false, passwordSpecified = false;
};
using SessionNameEqual = std::function<bool(std::string_view, std::string_view)>;
SessionAddress ParseSessionPath(std::string_view, const std::vector<SavedSite>& = {}, SessionNameEqual = {});
std::string CanonicalSessionPath(const ConnectionOptions&, const std::string& remotePath);
bool SameSession(const ConnectionOptions&, const ConnectionOptions&);
bool MatchesSession(const ConnectionOptions&, const SessionAddress&);
}
