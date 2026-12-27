// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "SecureShell.h"
#include "SftpFramer.h"
#include "PuttyBridge.h"
#include <deque>
#include <exception>
#include <thread>
#include <optional>
#include <algorithm>
#include <atomic>

namespace winscp {
namespace {
void Wipe(std::string& text) noexcept
{
    volatile char* bytes = text.empty() ? nullptr : &text[0];
    for (std::size_t i = 0; i < text.size(); ++i) bytes[i] = 0;
}
void ValidateString(const std::string& text)
{
    if (text.find('\0') != std::string::npos) throw std::invalid_argument("Connection text contains a zero byte");
}
std::string Sha256Pin(const std::string& text) {
    const auto begin = text.find("SHA256:");
    if (begin == text.npos) throw std::invalid_argument("Routed SSH connections require a SHA256 host-key fingerprint");
    const auto end = text.find_first_of(" \t\r\n", begin);
    auto result = text.substr(begin, end - begin);
    if (result.size() <= 7) throw std::invalid_argument("SSH host-key fingerprint is empty");
    return result;
}
bool SameHost(std::string a, std::string b) {
    for (auto* host : {&a, &b}) for (auto& c : *host) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return a == b;
}
}
struct SecureShell::State
{
    WinscpSsh* session = nullptr;
    ConnectionCallbacks callbacks;
    std::uint64_t diagnosticIdentity = 0;
    void Log(DiagnosticEvent event, std::uint64_t value = 0) noexcept {
        try { if (callbacks.diagnostic) callbacks.diagnostic({event, diagnosticIdentity, value}); } catch (...) {}
    }
    std::chrono::milliseconds timeout{30000};
    std::thread::id owner = std::this_thread::get_id();
    SftpFramer framer;
    std::deque<SftpPacket> packets;
    std::size_t queuedBytes = 0;
    std::exception_ptr callbackFailure;
    std::string error;
    bool rawOutput = false;
    ConnectionOptions options;
    bool authenticationProxy = false, authenticationUpstream = false;
    std::string destinationPin, proxyPin;
    CommandResult commandResult;
    std::optional<std::future<AuthenticationAnswer>> pendingPrompt;
    std::optional<AuthenticationPrompt> promptQuestion;
    std::optional<std::future<bool>> pendingHost;
    std::uint64_t pendingPromptToken = 0, pendingHostToken = 0;
    static std::vector<State*>& Registry() { static thread_local std::vector<State*> states; return states; }
    State() { Registry().push_back(this); }
    ~State()
    {
        if (owner != std::this_thread::get_id()) std::terminate();
        Close(); auto& states = Registry(); states.erase(std::find(states.begin(), states.end(), this));
    }
    void CheckOwner() const
    { if (owner != std::this_thread::get_id()) throw ConnectionError("SSH operation is outside its owning thread"); }
    void Close() noexcept
    {
        if (session) { winscp_ssh_close(session); Log(DiagnosticEvent::Disconnected); }
        session = nullptr; packets.clear(); queuedBytes = 0; framer.Reset();
        pendingPrompt.reset(); pendingHost.reset(); pendingPromptToken = pendingHostToken = 0;
        promptQuestion.reset();
    }
    static void Answer(State& state, std::uint64_t token, AuthenticationAnswer answer)
    {
        std::vector<const char*> values;
        for (const auto& value : answer.answers) { ValidateString(value); values.push_back(value.c_str()); }
        if (!winscp_ssh_answer(state.session, token, values.data(), values.size(), answer.cancelled))
            throw ConnectionError("Authentication answer does not match its prompt");
        if (!answer.cancelled && state.promptQuestion && state.callbacks.authenticationAnswer)
            state.callbacks.authenticationAnswer(*state.promptQuestion, answer);
        state.promptQuestion.reset();
        if (answer.cancelled) throw OperationCancelled();
    }
    void ProcessAnswers() noexcept
    {
        try {
            if (pendingHost && pendingHost->wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                const auto accept = pendingHost->get(); pendingHost.reset();
                const auto token = pendingHostToken; pendingHostToken = 0;
                if (!winscp_ssh_answer_host_key(session, token, accept)) throw ConnectionError("Host key answer is no longer current");
            }
            if (pendingPrompt && pendingPrompt->wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                auto answer = pendingPrompt->get(); pendingPrompt.reset();
                const auto token = pendingPromptToken; pendingPromptToken = 0;
                Answer(*this, token, std::move(answer));
            }
        } catch (...) {
            callbackFailure = std::current_exception();
            if (pendingPromptToken) winscp_ssh_answer(session, pendingPromptToken, nullptr, 0, 1);
            if (pendingHostToken) winscp_ssh_answer_host_key(session, pendingHostToken, 0);
            pendingPrompt.reset(); pendingHost.reset(); pendingPromptToken = pendingHostToken = 0;
        }
    }
    static void ProcessAll() { for (auto* state : Registry()) if (state->session) state->ProcessAnswers(); }
    template<class Predicate> void Wait(Predicate ready, const OperationContext& operation)
    {
        CheckOwner();
        auto deadline = std::chrono::steady_clock::now() + timeout;
        auto previous = std::chrono::steady_clock::now();
        bool waitingForUser = false;
        try {
            for (;;) {
                const auto tick = std::chrono::steady_clock::now();
                if (waitingForUser) deadline += tick - previous;
                previous = tick;
                ProcessAll(); waitingForUser = pendingPrompt.has_value() || pendingHost.has_value();
                const auto beforeCheckpoint = std::chrono::steady_clock::now();
                const bool cancelled = operation.cancelled && operation.cancelled();
                deadline += std::chrono::steady_clock::now() - beforeCheckpoint;
                if (cancelled) throw OperationCancelled();
                if (callbackFailure) std::rethrow_exception(callbackFailure);
                if (!error.empty()) throw ConnectionError(error);
                if (ready()) return;
                if (!session || !winscp_ssh_connected(session)) throw ConnectionError("SSH connection closed");
                const auto now = std::chrono::steady_clock::now();
                if (now >= deadline) throw ConnectionError("SSH operation timed out");
                const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
                const auto delay = static_cast<unsigned>((std::min)(std::int64_t(25), std::int64_t(remaining + 1)));
                if (SecureShell::Pump(delay) < 0) throw ConnectionError("SSH event loop failed");
            }
        } catch (const OperationCancelled&) { Log(DiagnosticEvent::Cancelled); Close(); throw; }
        catch (...) { Log(DiagnosticEvent::Failed); Close(); throw; }
    }
    static void Output(void* context, int stderrStream, const void* data, std::size_t length) noexcept
    {
        auto& state = *static_cast<State*>(context);
        if (state.rawOutput) {
            try {
                if (length > 16 * 1024 * 1024 - state.commandResult.output.size() - state.commandResult.errorOutput.size())
                    throw ConnectionError("Remote command output exceeds its 16 MiB bound");
                auto& output = stderrStream ? state.commandResult.errorOutput : state.commandResult.output;
                output.append(static_cast<const char*>(data), length);
            } catch (...) { state.callbackFailure = std::current_exception(); }
            return;
        }
        if (stderrStream) return;
        try {
            auto packets = state.framer.Feed(data, length);
            for (auto& packet : packets) {
                // Apply a session-wide bound as well as the per-packet bound.
                if (packet.Bytes().size() > 8 * SftpPacket::MaxLength - state.queuedBytes)
                    throw PacketError("SFTP receive queue exceeded its bound");
                state.queuedBytes += packet.Bytes().size();
                state.packets.push_back(std::move(packet));
            }
        } catch (...) { state.callbackFailure = std::current_exception(); }
    }
    static void Prompt(void* context, WinscpSsh* session, std::uint64_t token) noexcept
    {
        auto& state = *static_cast<State*>(context);
        AuthenticationAnswer answer;
        try {
            AuthenticationPrompt prompt;
            prompt.title = winscp_ssh_prompt_title(session);
            prompt.instruction = winscp_ssh_prompt_instruction(session);
            prompt.fromServer = winscp_ssh_prompt_from_server(session) != 0;
            prompt.proxy = state.authenticationProxy;
            prompt.scope = !prompt.proxy ? AuthenticationScope::Destination : state.authenticationUpstream ? AuthenticationScope::UpstreamProxy : AuthenticationScope::Proxy;
            state.Log(DiagnosticEvent::Authentication, static_cast<unsigned>(prompt.scope));
            const auto& route = state.authenticationUpstream ? state.options.upstreamProxy : state.options.proxy;
            prompt.host = prompt.proxy ? route.host : state.options.host;
            prompt.port = prompt.proxy ? route.port : state.options.port;
            const auto count = winscp_ssh_prompt_count(session);
            if (count > 256) throw ConnectionError("Authentication prompt has too many fields");
            for (std::size_t i = 0; i < count; ++i)
                prompt.fields.push_back({winscp_ssh_prompt_text(session, i), winscp_ssh_prompt_echo(session, i) != 0});
            state.promptQuestion = prompt;
            if (state.callbacks.promptAsync) {
                state.pendingPrompt = state.callbacks.promptAsync(std::move(prompt));
                if (!state.pendingPrompt->valid()) throw ConnectionError("Authentication callback returned no pending answer");
                state.pendingPromptToken = token; return;
            }
            if (state.callbacks.prompt) answer = state.callbacks.prompt(prompt);
            // Even an immediate frontend answer resumes from the engine loop.
            // Telnet's initial deferred negotiator callback must return before
            // its prompt callback flushes/activates the outer proxy socket.
            std::promise<AuthenticationAnswer> ready;
            state.pendingPrompt = ready.get_future(); ready.set_value(std::move(answer));
            state.pendingPromptToken = token;
        } catch (...) {
            state.callbackFailure = std::current_exception();
            winscp_ssh_answer(session, token, nullptr, 0, 1);
        }
        for (auto& value : answer.answers) Wipe(value);
    }
    static int HostKey(void* context, WinscpSsh*, std::uint64_t token, const char* host,
                       int port, const char* type, const char* key, const char* fingerprint) noexcept
    {
        auto& state = *static_cast<State*>(context);
        try {
            const HostKeyQuestion question{host, type, key, static_cast<unsigned>(port), fingerprint};
            state.Log(DiagnosticEvent::HostIdentity);
            const bool destination = SameHost(host, state.options.host) && static_cast<unsigned>(port) == state.options.port;
            if (!destination && (state.options.proxy.method != ProxyMethod::SshJump || !SameHost(host, state.options.proxy.host) || static_cast<unsigned>(port) != state.options.proxy.port))
                throw ConnectionError("SSH host identity came from an unexpected route endpoint");
            state.authenticationUpstream = false; // the jump's verified SSH negotiation has begun
            if (destination) state.authenticationProxy = false;
            if (destination) state.destinationPin = Sha256Pin(fingerprint); else state.proxyPin = Sha256Pin(fingerprint);
            if (state.options.proxy.method != ProxyMethod::None || state.options.fingerprint.find("SHA256:") != state.options.fingerprint.npos) {
                const auto& pin = destination ? state.options.fingerprint : state.options.proxy.fingerprint;
                if (!pin.empty()) {
                    if (Sha256Pin(pin) != Sha256Pin(fingerprint)) throw ConnectionError("The configured SSH host-key fingerprint did not match its endpoint");
                    if (state.callbacks.observedHostKey) state.callbacks.observedHostKey(question);
                    return 1;
                }
            }
            if (state.callbacks.observedHostKey) state.callbacks.observedHostKey(question);
            if (state.callbacks.hostKeyAsync) {
                state.pendingHost = state.callbacks.hostKeyAsync(question);
                if (!state.pendingHost->valid()) throw ConnectionError("Host-key callback returned no pending answer");
                state.pendingHostToken = token; return 2;
            }
            return state.callbacks.hostKey && state.callbacks.hostKey(question);
        } catch (...) { state.callbackFailure = std::current_exception(); return 0; }
    }
    static void Error(void* context, const char* message) noexcept
    {
        auto& state = *static_cast<State*>(context);
        try { state.error = message; } catch (...) { state.callbackFailure = std::current_exception(); }
    }
};
SecureShell::SecureShell() : state_(std::make_unique<State>()) {}
SecureShell::~SecureShell() { Close(); }
void SecureShell::Start(const ConnectionOptions& options, ConnectionCallbacks callbacks, const char* command)
{
    auto& state = *state_;
    state.CheckOwner(); Close();
    if (options.host.empty() || options.user.empty() || options.port == 0 || options.port > 65535 || options.timeout.count() <= 0 ||
        options.keepAliveSeconds > 86400 || static_cast<unsigned>(options.addressFamily) > 2 ||
        static_cast<unsigned>(options.proxy.method) > 6 || static_cast<unsigned>(options.proxy.dns) > 2 ||
        (options.proxy.method != ProxyMethod::None && options.proxy.method != ProxyMethod::LocalCommand && (options.proxy.host.empty() || !options.proxy.port || options.proxy.port > 65535)) ||
        (options.proxy.method == ProxyMethod::LocalCommand && options.proxy.command.empty()))
        throw std::invalid_argument("SSH connection options are invalid");
    for (const auto* value : {&options.host, &options.user, &options.fingerprint, &options.privateKeyFile,
        &options.proxy.host, &options.proxy.user, &options.proxy.privateKeyFile, &options.proxy.fingerprint,
        &options.proxy.command, &options.sftpServerCommand}) ValidateString(*value);
    if (options.proxy.method != ProxyMethod::None) for (const auto* pin : {&options.fingerprint, &options.proxy.fingerprint}) if (!pin->empty()) Sha256Pin(*pin);
    if (options.proxy.method == ProxyMethod::SshJump && SameHost(options.host, options.proxy.host) && options.port == options.proxy.port)
        throw std::invalid_argument("The jump host and destination must identify distinct SSH endpoints");
    const auto& upstream = options.upstreamProxy;
    if (static_cast<unsigned>(upstream.method) > 6 || upstream.method == ProxyMethod::SshJump || static_cast<unsigned>(upstream.dns) > 2 ||
        (upstream.method != ProxyMethod::None && options.proxy.method != ProxyMethod::SshJump) ||
        (upstream.method != ProxyMethod::None && upstream.method != ProxyMethod::LocalCommand && (upstream.host.empty() || !upstream.port || upstream.port > 65535)) ||
        (upstream.method == ProxyMethod::LocalCommand && upstream.command.empty())) throw std::invalid_argument("The proxy before the SSH jump is invalid");
    for (const auto* value : {&upstream.host, &upstream.user, &upstream.command}) ValidateString(*value);
    state.error.clear(); state.callbackFailure = nullptr;
    state.rawOutput = command != nullptr; state.commandResult = {};
    state.callbacks = std::move(callbacks); state.timeout = options.timeout;
    static std::atomic<std::uint64_t> nextIdentity{0}; state.diagnosticIdentity = ++nextIdentity;
    state.Log(command ? DiagnosticEvent::CommandStarted : DiagnosticEvent::Connecting);
    state.options = options; state.authenticationProxy = options.proxy.method != ProxyMethod::None;
    state.authenticationUpstream = upstream.method != ProxyMethod::None;
    state.destinationPin.clear();
    state.proxyPin.clear();
    if (!winscp_ssh_initialize()) throw ConnectionError("SSH transport could not initialize on its owning thread");
    const WinscpSshOptions settings = {options.host.c_str(), options.port, options.user.c_str(),
        options.proxy.method == ProxyMethod::None && options.fingerprint.find("SHA256:") == options.fingerprint.npos ? options.fingerprint.c_str() : "", options.privateKeyFile.c_str(), options.useAgent, command,
        options.keepAliveSeconds, options.compression, static_cast<unsigned>(options.addressFamily),
        static_cast<unsigned>(options.proxy.method), options.proxy.host.c_str(), options.proxy.user.c_str(), options.proxy.privateKeyFile.c_str(),
        options.proxy.port, static_cast<unsigned>(options.proxy.dns), options.proxy.useAgent, options.proxy.proxyLocalhost,
        options.proxy.command.c_str(), options.sftpServerCommand.c_str(),
        static_cast<unsigned>(upstream.method), upstream.port, static_cast<unsigned>(upstream.dns), upstream.host.c_str(), upstream.user.c_str(), upstream.command.c_str(), upstream.proxyLocalhost};
    const WinscpSshCallbacks handlers = {State::Output, State::Prompt, State::HostKey, State::Error};
    state.session = winscp_ssh_open(&settings, &handlers, &state);
    if (!state.session) throw ConnectionError("SSH session could not start");
}
void SecureShell::Open(const ConnectionOptions& options, ConnectionCallbacks callbacks, const OperationContext& operation)
{
    Start(options, std::move(callbacks), nullptr); auto& state = *state_;
    state.Wait([&] { return winscp_ssh_ready(state.session) != 0; }, operation);
    state.Log(DiagnosticEvent::Connected);
}
CommandResult SecureShell::Execute(const ConnectionOptions& options, const std::string& command,
    ConnectionCallbacks callbacks, const OperationContext& operation)
{
    ValidateString(command);
    if (command.empty() || command.size() > 65536) throw std::invalid_argument("The remote command is empty or exceeds its length bound");
    Start(options, std::move(callbacks), command.c_str()); auto& state = *state_;
    state.Wait([&] { return winscp_ssh_exit_code(state.session) >= 0; }, operation);
    state.commandResult.exitCode = winscp_ssh_exit_code(state.session);
    state.Log(DiagnosticEvent::CommandFinished, static_cast<std::uint64_t>(state.commandResult.exitCode));
    auto result = std::move(state.commandResult); Close(); return result;
}
void SecureShell::Send(const SftpPacket& packet, const OperationContext& operation)
{
    auto& state = *state_;
    state.Wait([&] { return winscp_ssh_ready(state.session) && winscp_ssh_send_buffer(state.session) < 256 * 1024; }, operation);
    const auto frame = packet.Frame();
    if (!winscp_ssh_send(state.session, frame.data(), frame.size())) {
        Close(); throw ConnectionError("SSH send failed");
    }
    state.Log(DiagnosticEvent::PacketSent, frame.size());
}
SftpPacket SecureShell::Receive(const OperationContext& operation)
{
    auto& state = *state_;
    state.Wait([&] { return !state.packets.empty(); }, operation);
    auto packet = std::move(state.packets.front()); state.packets.pop_front();
    state.queuedBytes -= packet.Bytes().size();
    state.Log(DiagnosticEvent::PacketReceived, packet.Bytes().size());
    return packet;
}
bool SecureShell::Connected() const noexcept { return winscp_ssh_connected(state_->session) != 0; }
std::string SecureShell::Identity() const
{
    if (!Connected() || state_->destinationPin.empty()) return {};
    SftpPacket value; value.AddString(state_->options.host); value.AddCardinal(state_->options.port);
    value.AddString(state_->options.user); value.AddString(state_->destinationPin);
    value.AddByte(static_cast<unsigned char>(state_->options.proxy.method)); value.AddString(state_->options.proxy.host);
    value.AddCardinal(state_->options.proxy.port); value.AddString(state_->options.proxy.user); value.AddString(state_->proxyPin);
    value.AddString(state_->options.proxy.command); value.AddString(state_->options.sftpServerCommand);
    const auto& upstream = state_->options.upstreamProxy;
    value.AddByte(static_cast<unsigned char>(upstream.method)); value.AddString(upstream.host); value.AddCardinal(upstream.port);
    value.AddString(upstream.user); value.AddString(upstream.command);
    return {reinterpret_cast<const char*>(value.Bytes().data()), value.Bytes().size()};
}
std::string SecureShell::Digest(std::string_view bytes) const
{
    state_->CheckOwner(); unsigned char digest[32];
    if (!winscp_sha256(bytes.data(), bytes.size(), digest)) throw ConnectionError("Computing the transfer recovery binding failed");
    constexpr char hex[] = "0123456789abcdef"; std::string result; result.reserve(64);
    for (const auto byte : digest) { result += hex[byte >> 4]; result += hex[byte & 15]; }
    return result;
}
void SecureShell::Close() noexcept { state_->Close(); }
int SecureShell::Pump(unsigned milliseconds)
{
    if (!winscp_ssh_initialize()) return -1;
    State::ProcessAll(); const auto result = winscp_ssh_poll(milliseconds); State::ProcessAll(); return result;
}
void SecureShell::Shutdown()
{
    if (!winscp_ssh_shutdown()) throw ConnectionError("SSH backend still owns live sessions or event resources");
}
}
