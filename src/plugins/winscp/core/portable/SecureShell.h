// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "SessionChannel.h"
#include "SftpFileSystem.h"
#include "SessionLog.h"
#include <memory>
#include <future>

namespace winscp {
enum class AddressFamily { Automatic, IPv4, IPv6 };
enum class ProxyMethod { None, Socks4, Socks5, Http, SshJump, Telnet, LocalCommand };
enum class ProxyDns { Automatic, Local, Remote };
struct ProxyOptions {
    ProxyMethod method = ProxyMethod::None;
    std::string host, user, privateKeyFile, fingerprint;
    unsigned port = 8080;
    bool useAgent = false, proxyLocalhost = true;
    ProxyDns dns = ProxyDns::Automatic;
    std::string command;
};
struct ConnectionOptions
{
    std::string host, user, fingerprint, privateKeyFile;
    unsigned port = 22;
    bool useAgent = false;
    std::chrono::milliseconds timeout{30000};
    unsigned keepAliveSeconds = 0;
    bool compression = false;
    AddressFamily addressFamily = AddressFamily::Automatic;
    SftpOptions sftp;
    ProxyOptions proxy;
    std::string sftpServerCommand;
    ProxyOptions upstreamProxy;
};
struct AuthenticationField { std::string text; bool echo = false; };
enum class AuthenticationScope { Destination, Proxy, UpstreamProxy };
struct AuthenticationPrompt
{
    std::string title, instruction;
    bool fromServer = false;
    bool proxy = false;
    std::string host;
    unsigned port = 0;
    std::vector<AuthenticationField> fields;
    AuthenticationScope scope = AuthenticationScope::Destination;
};
struct AuthenticationAnswer
{
    bool cancelled = true;
    std::vector<std::string> answers;
    AuthenticationAnswer() = default;
    AuthenticationAnswer(bool cancel, std::vector<std::string> values) : cancelled(cancel), answers(std::move(values)) {}
    AuthenticationAnswer(const AuthenticationAnswer&) = delete;
    AuthenticationAnswer& operator=(const AuthenticationAnswer&) = delete;
    AuthenticationAnswer(AuthenticationAnswer&& other) noexcept : cancelled(other.cancelled), answers(std::move(other.answers)) {}
    AuthenticationAnswer& operator=(AuthenticationAnswer&& other) noexcept
    { if (this != &other) { Wipe(); cancelled = other.cancelled; answers = std::move(other.answers); } return *this; }
    ~AuthenticationAnswer() { Wipe(); }
private:
    void Wipe() noexcept
    {
        for (auto& answer : answers) {
            volatile char* data = answer.empty() ? nullptr : &answer[0];
            for (std::size_t i = 0; i < answer.size(); ++i) data[i] = 0;
        }
    }
};
struct HostKeyQuestion { std::string host, keyType, key; unsigned port = 0; std::string fingerprint; };
struct ConnectionCallbacks
{
    std::function<AuthenticationAnswer(const AuthenticationPrompt&)> prompt;
    std::function<bool(const HostKeyQuestion&)> hostKey;
    // Preferred frontend boundary. The worker keeps pumping SSH while the UI
    // owns its copied question. A rejected promise cancels the pending prompt.
    std::function<std::future<AuthenticationAnswer>(AuthenticationPrompt)> promptAsync;
    std::function<std::future<bool>(HostKeyQuestion)> hostKeyAsync;
    std::function<void(const HostKeyQuestion&)> observedHostKey;
    std::function<void(const AuthenticationPrompt&, const AuthenticationAnswer&)> authenticationAnswer;
    std::function<void(DiagnosticRecord)> diagnostic;
};
struct CommandResult { std::string output, errorOutput; int exitCode = -1; };
// Port of TSecureShell's ownership and input boundary onto PuTTY's Seat API.
// Construction, callbacks, operations and destruction belong to the engine thread.
class SecureShell final : public SessionChannel
{
public:
    SecureShell();
    ~SecureShell() override;
    SecureShell(const SecureShell&) = delete;
    SecureShell& operator=(const SecureShell&) = delete;
    void Open(const ConnectionOptions&, ConnectionCallbacks = {}, const OperationContext& = {});
    CommandResult Execute(const ConnectionOptions&, const std::string& command, ConnectionCallbacks = {}, const OperationContext& = {});
    void Send(const SftpPacket&, const OperationContext& = {}) override;
    SftpPacket Receive(const OperationContext& = {}) override;
    bool Connected() const noexcept override;
    std::string Identity() const override;
    std::string Digest(std::string_view) const override;
    void Close() noexcept override;
    // Service all sessions on their owning engine thread while a queue pauses.
    static int Pump(unsigned milliseconds);
    // On the owner thread, after all connections close. A fresh worker may
    // initialize the backend after this returns successfully.
    static void Shutdown();
private:
    void Start(const ConnectionOptions&, ConnectionCallbacks, const char* command);
    struct State;
    std::unique_ptr<State> state_;
};
}
