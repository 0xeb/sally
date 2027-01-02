// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "Frontend.h"
#include "../platform/FilenameCodec.h"
#include "../platform/LegacyRegistry.h"
#include "UiDispatcher.h"
#include "Dialogs.h"
#include "Queue.h"
#include "SftpFileSystem.h"
#include "FileOperations.h"
#include "Transfers.h"
#include "SiteConfiguration.h"
#include "Synchronizer.h"
#include "DirectoryWatcher.h"
#include "FileMasks.h"
#include "SiteManagement.h"
#include <fstream>
#include <map>
#include <set>
#include <array>
#include <mutex>

namespace winscp::sdk {
namespace {
HINSTANCE module;
CSalamanderGeneralAbstract* general = nullptr;
std::wstring fsName;
std::set<CPluginFSInterfaceAbstract*> fileSystems; // UI-thread-owned SDK objects
struct Session
{
    SecureShell ssh;
    SftpFileSystem fs{ssh};
    ConnectionOptions options;
    std::string directory;
    std::optional<HostKeyQuestion> serverKey;
    std::shared_ptr<Secret> credential;
    std::shared_ptr<Secret> proxyCredential;
    std::shared_ptr<Secret> upstreamCredential;
    std::vector<HostKeyQuestion> identities;
};
struct BackgroundTransferSession
{
    Session session;
    LocalFiles local;
    std::unique_ptr<TransferTask> task; // destroyed before the session's SSH handles
    explicit BackgroundTransferSession(const std::filesystem::path& path) : local(path) {}
};
struct BackgroundRemoteSession { Session session; std::unique_ptr<RemoteTransferTask> task; };
void CommitHostKeys(const std::vector<HostKeyRecord>& staged, unsigned& trustSlot)
{
    struct Request {
        const std::vector<HostKeyRecord>* keys;
        unsigned previous, next;
        bool written = false;
        std::exception_ptr error;
        static void WINAPI Save(BOOL load, HKEY key, CSalamanderRegistryAbstract* registry, void* param)
        {
            auto& value = *static_cast<Request*>(param);
            try {
                if (load || !key) throw ConnectionError("SSH server identities cannot be saved without a writable Sally profile");
                RegistrySites storage(key, registry, L"HostKeys"); value.next = SaveHostKeys(storage, *value.keys, value.previous); value.written = true;
                SetLastError(ERROR_SUCCESS);
            } catch (...) { value.error = std::current_exception(); }
        }
    };
    Request request{&staged, trustSlot, trustSlot, false, {}};
    SetLastError(ERROR_SUCCESS); general->CallLoadOrSaveConfiguration(FALSE, &Request::Save, &request);
    const auto error = GetLastError();
    if (request.error) std::rethrow_exception(request.error);
    if (!request.written || error != ERROR_SUCCESS) throw ConnectionError("The SSH server identity was not saved. Use Accept Once or a writable Sally profile.");
    trustSlot = request.next;
}
struct PendingLogin { ConnectionOptions options; Secret password; std::string savedSite; };
struct PanelEntry { RemoteFile file; bool directory = false; std::string linkTarget; };
struct ListingMetadata { RemoteAttributes attributes; std::string linkTarget; };
struct ColumnPreferences
{
    bool shown[4] = {true, true, true, false};
    unsigned width[2][4] = {}, fixed[2][4] = {};
} columnPreferences;
const CFileData** columnFile = nullptr;
int* columnIsDir = nullptr;
wchar_t* columnBuffer = nullptr;
int* columnLength = nullptr;
DWORD* columnRow = nullptr;
CPluginDataInterfaceAbstract** columnInterface = nullptr;
DWORD* columnKind = nullptr;
class ListingData final : public FileDataDefaults
{
public:
    BOOL WINAPI CallReleaseForFiles() override { return TRUE; }
    BOOL WINAPI CallReleaseForDirs() override { return TRUE; }
    void WINAPI ReleasePluginData(CFileData& file, BOOL) override
    { delete reinterpret_cast<ListingMetadata*>(file.PluginData); file.PluginData = 0; }
    static void WINAPI Text()
    {
        if (!columnLength || !columnFile || !*columnFile || !columnBuffer || !columnKind) return;
        *columnLength = 0;
        try {
        const auto* metadata = reinterpret_cast<const ListingMetadata*>((*columnFile)->PluginData);
        if (!metadata || (columnIsDir && *columnIsDir == 2)) return;
        std::wstring text; const auto& attributes = metadata->attributes;
        if (*columnKind == 1 && attributes.permissions) {
            const auto mode = *attributes.permissions;
            for (unsigned i = 0; i < 9; ++i) text += mode & (1u << (8 - i)) ? L"rwx"[i % 3] : L'-';
            if (mode & 04000) text[2] = mode & 0100 ? L's' : L'S';
            if (mode & 02000) text[5] = mode & 0010 ? L's' : L'S';
            if (mode & 01000) text[8] = mode & 0001 ? L't' : L'T';
        } else if (*columnKind == 2 || *columnKind == 3) {
            const auto& token = *columnKind == 2 ? attributes.owner : attributes.group;
            text = token.name.empty() ? token.id ? std::to_wstring(*token.id) : std::wstring{} : Wide(token.name);
        } else if (*columnKind == 4) text = Wide(metadata->linkTarget);
        const auto count = (std::min)(text.size(), std::size_t(TRANSFER_BUFFER_MAX));
        std::copy_n(text.data(), count, columnBuffer); *columnLength = static_cast<int>(count);
        } catch (...) { *columnLength = 0; }
    }
    void WINAPI SetupView(BOOL left, CSalamanderViewAbstract* view, const wchar_t*, const CFileData*) override
    {
        view->GetTransferVariables(columnFile, columnIsDir, columnBuffer, columnLength, columnRow, columnInterface, columnKind);
        if (view->GetViewMode() != VIEW_MODE_DETAILED) return;
        for (int i = view->GetColumnsCount() - 1; i > 0; --i)
            if (view->GetColumn(i)->ID == COLUMN_ID_ATTRIBUTES) view->DeleteColumn(i);
        const wchar_t* labels[] = {L"Rights", L"Owner", L"Group", L"Link target"};
        for (unsigned i = 0; i < 4; ++i) if (columnPreferences.shown[i]) {
            CColumn column{}; wcscpy(column.Name, labels[i]); wcscpy(column.Description, labels[i]);
            column.ID = COLUMN_ID_CUSTOM; column.CustomData = i + 1; column.GetText = &Text; column.LeftAlignment = 1;
            column.Width = columnPreferences.width[left ? 0 : 1][i]; column.FixedWidth = columnPreferences.fixed[left ? 0 : 1][i];
            view->InsertColumn(view->GetColumnsCount(), &column);
        }
    }
    void WINAPI ColumnFixedWidthShouldChange(BOOL left, const CColumn* column, int value) override
    { if (column && column->CustomData >= 1 && column->CustomData <= 4) columnPreferences.fixed[left ? 0 : 1][column->CustomData - 1] = value != 0; }
    void WINAPI ColumnWidthWasChanged(BOOL left, const CColumn* column, int value) override
    { if (column && column->CustomData >= 1 && column->CustomData <= 4 && value >= 0 && value <= 65535) columnPreferences.width[left ? 0 : 1][column->CustomData - 1] = static_cast<unsigned>(value); }
};
class Runtime
{
public:
    Runtime() : ui(module, general->GetMainWindowHWND()), queue(true, [this] { if (!closing.load()) SecureShell::Pump(0); }) {}
    ~Runtime() { try { Stop(); } catch (...) {} }
    void Stop()
    {
        if (stopped) {
            if (!stopError.empty()) throw ConnectionError(stopError);
            return;
        }
        closing = true;
        ui.Stop();
        for (const auto& item : queue.Items())
            if (item.state != QueueState::Completed && item.state != QueueState::Failed && item.state != QueueState::Cancelled) queue.Cancel(item.id);
        queue.SetEnabled(true);
        const auto cleanup = queue.Add("Close sessions", [&](const OperationContext&) { sessions.clear(); SecureShell::Shutdown(); });
        while (!queue.Wait(cleanup, std::chrono::milliseconds(20))) PumpUi();
        const auto result = queue.Get(cleanup);
        queue.Shutdown();
        if (result.state != QueueState::Completed) stopError = result.error.empty() ? "SSH worker cleanup failed" : result.error;
        stopped = true;
        if (!stopError.empty()) throw ConnectionError(stopError);
    }
    template<class Function> auto Call(std::wstring title, Function function, bool foreground = true) -> std::invoke_result_t<Function, const OperationContext&>
    {
        using Result = std::invoke_result_t<Function, const OperationContext&>;
        for (const auto& item : queue.Items()) if (item.active && !item.cooperative && item.state == QueueState::Paused) {
            const auto choice = general->SalMessageBox(general->GetMainWindowHWND(),
                L"A background transfer is paused. Resume it to continue this operation?\r\nChoose No to cancel the transfer.",
                L"WinSCP", MB_YESNOCANCEL | MB_ICONQUESTION | MB_DEFBUTTON3);
            if (choice == IDYES) queue.Resume(item.id);
            else if (choice == IDNO) queue.Cancel(item.id);
            else throw OperationCancelled();
        }
        auto promise = std::make_shared<std::promise<Result>>(); auto answer = promise->get_future();
        struct Busy
        {
            HWND parent; BOOL enabled;
            explicit Busy(const std::wstring& title) : parent(general->GetMainWindowHWND()), enabled(IsWindowEnabled(parent))
            { EnableWindow(parent, FALSE); general->CreateSafeWaitWindow(title.c_str(), L"WinSCP", 200, TRUE, parent); }
            ~Busy() { general->DestroySafeWaitWindow(); EnableWindow(parent, enabled); if (enabled) general->RestoreFocusInSourcePanel(); }
        };
        std::unique_ptr<Busy> busy;
        if (foreground) busy = std::make_unique<Busy>(title);
        const auto id = queue.Add(Utf8(title), [promise, function = std::move(function)](const OperationContext& context) mutable {
            try {
                if constexpr (std::is_void_v<Result>) { function(context); promise->set_value(); }
                else promise->set_value(function(context));
            } catch (...) { promise->set_exception(std::current_exception()); throw; }
        });
        while (!queue.Wait(id, std::chrono::milliseconds(0))) {
            if (foreground && general->GetSafeWaitWindowClosePressed()) queue.Cancel(id);
            PumpUi();
        }
        const auto status = queue.Get(id).state;
        queue.Remove(id);
        if (status == QueueState::Cancelled) throw OperationCancelled();
        if constexpr (std::is_void_v<Result>) answer.get(); else return answer.get();
    }
    void CallSteps(const std::wstring& title, TransferQueue::StepFactory factory)
    {
        struct Progress { std::mutex mutex; std::optional<OperationContext::TransferProgress> value; };
        const auto progress = std::make_shared<Progress>();
        const HWND parent = general->GetMainWindowHWND(); const BOOL enabled = IsWindowEnabled(parent);
        struct WaitWindow {
            HWND parent; BOOL enabled;
            ~WaitWindow() { general->DestroySafeWaitWindow(); EnableWindow(parent, enabled); if (enabled) general->RestoreFocusInSourcePanel(); }
        } wait{parent, enabled};
        EnableWindow(parent, FALSE); general->CreateSafeWaitWindow(title.c_str(), L"WinSCP", 200, TRUE, parent);
        const auto id = queue.AddPeriodic(Utf8(title), [factory = std::move(factory), progress] {
            auto step = factory();
            return [step = std::move(step), progress](const OperationContext& context) mutable {
                auto reporting = context;
                reporting.transferProgress = [progress](const OperationContext::TransferProgress& value) { std::lock_guard lock(progress->mutex); progress->value = value; };
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(8);
                for (unsigned budget = 0; budget < 32; ++budget) {
                    if (step(reporting)) return true;
                    if (std::chrono::steady_clock::now() >= deadline) break;
                }
                return false;
            };
        }, std::chrono::milliseconds(1));
        auto nextProgress = std::chrono::steady_clock::now();
        while (!queue.Wait(id, std::chrono::milliseconds(0))) {
            if (general->GetSafeWaitWindowClosePressed()) queue.Cancel(id);
            if (std::chrono::steady_clock::now() >= nextProgress) {
                std::optional<OperationContext::TransferProgress> value;
                { std::lock_guard lock(progress->mutex); value = progress->value; }
                if (value) {
                    auto text = title + L"\r\n" + Wide(value->path) + L"\r\n";
                    if (value->unit == OperationContext::ProgressUnit::Items) text += L"Processed entries: " + std::to_wstring(value->transferredBytes);
                    else if (value->scanning) text += L"Calculating source size...";
                    else {
                        text += L"File: " + std::to_wstring(value->fileBytes) + L" / " + std::to_wstring(value->fileSize) + L" bytes\r\nTransferred: " + std::to_wstring(value->transferredBytes) + L" bytes";
                        if (value->sourceSize) text += L"; source size: " + std::to_wstring(*value->sourceSize) + L" bytes";
                    }
                    general->SetSafeWaitWindowText(text.c_str());
                }
                nextProgress = std::chrono::steady_clock::now() + std::chrono::milliseconds(100);
            }
            PumpUi();
        }
        const auto result = queue.Get(id); queue.Remove(id);
        if (result.state == QueueState::Cancelled) throw OperationCancelled();
        if (result.state != QueueState::Completed) throw ConnectionError(result.error.empty() ? "The stepped operation failed" : result.error);
    }
    ConnectionCallbacks Callbacks(std::shared_ptr<Secret> password, bool provided, bool privateKey,
        std::vector<HostKeyQuestion> expected, std::shared_ptr<Secret> proxyPassword, bool proxyPrivateKey, std::shared_ptr<Secret> upstreamPassword)
    {
        ConnectionCallbacks callbacks;
        auto used = std::make_shared<bool>(false);
        auto proxyUsed = std::make_shared<bool>(false);
        auto upstreamUsed = std::make_shared<bool>(false);
        callbacks.promptAsync = [this, password, provided, privateKey, used, proxyPassword, proxyPrivateKey, proxyUsed, upstreamPassword, upstreamUsed](AuthenticationPrompt question) {
            const bool proxyFields = question.fields.size() == 1 && !question.fields[0].echo;
            const bool upstream = question.scope == AuthenticationScope::UpstreamProxy;
            const auto credential = upstream ? upstreamPassword : proxyPassword;
            const auto credentialUsed = upstream ? upstreamUsed : proxyUsed;
            if (question.proxy && credential && !credential->Empty() && (upstream || !proxyPrivateKey) && !*credentialUsed && !question.fromServer && proxyFields) {
                *credentialUsed = true;
                std::vector<std::string> values; values.emplace_back(credential->View()); *credential = Secret();
                std::promise<AuthenticationAnswer> answer; auto result = answer.get_future();
                answer.set_value(AuthenticationAnswer{false, std::move(values)}); return result;
            }
            if (!question.proxy && provided && !privateKey && !*used && !question.fromServer && question.fields.size() == 1 && !question.fields[0].echo) {
                *used = true;
                std::vector<std::string> values; values.emplace_back(password->View()); *password = Secret();
                std::promise<AuthenticationAnswer> answer; auto result = answer.get_future();
                answer.set_value(AuthenticationAnswer{false, std::move(values)}); return result;
            }
            return ui.Async([question = std::move(question)] { return AuthenticateDialog(module, general->GetMainWindowHWND(), question); });
        };
        callbacks.hostKeyAsync = [this, expected = std::move(expected)](HostKeyQuestion question) {
            return ui.Async([this, expected, question = std::move(question)] {
                const auto state = ClassifyHostKey(hostKeys, question);
                if (!expected.empty()) {
                    const auto found = std::find_if(expected.begin(), expected.end(), [&](const auto& identity) {
                        return question.port == identity.port && general->StrICmp(Wide(question.host).c_str(), Wide(identity.host).c_str()) == 0;
                    });
                    return state != HostKeyState::Revoked && found != expected.end() && question.key == found->key && question.keyType == found->keyType;
                }
                if (!trustDamaged && state == HostKeyState::Trusted) return true;
                std::string previous;
                for (const auto& key : hostKeys) if (key.port == question.port && key.keyType == question.keyType &&
                    general->StrICmp(Wide(key.host).c_str(), Wide(question.host).c_str()) == 0) {
                    previous = key.fingerprint; break;
                }
                const auto decision = HostKeyDialog(module, general->GetMainWindowHWND(), question, state, previous, !trustDamaged);
                if (decision == HostKeyDecision::Reject || state == HostKeyState::Revoked) return false;
                if (decision == HostKeyDecision::Once) return true;
                auto staged = hostKeys; TrustHostKey(staged, question);
                CommitHostKeys(staged, trustSlot); hostKeys.swap(staged); return true;
            });
        };
        return callbacks;
    }
    ConnectionCallbacks SessionCallbacks(Session& session, bool provided = true)
    {
        auto password = std::make_shared<Secret>(session.credential ? session.credential->View() : std::string_view{});
        auto proxyPassword = std::make_shared<Secret>(session.proxyCredential ? session.proxyCredential->View() : std::string_view{});
        auto upstreamPassword = std::make_shared<Secret>(session.upstreamCredential ? session.upstreamCredential->View() : std::string_view{});
        auto callbacks = Callbacks(password, provided && !password->Empty(), !session.options.privateKeyFile.empty(), session.identities,
            proxyPassword, session.options.proxy.method == ProxyMethod::SshJump && !session.options.proxy.privateKeyFile.empty(), upstreamPassword);
        callbacks.diagnostic = [log = diagnosticLog](DiagnosticRecord value) { log->Record(value); };
        callbacks.authenticationAnswer = [&session](const AuthenticationPrompt& question, const AuthenticationAnswer& answer) {
            if (question.fromServer || question.fields.size() != 1 || question.fields[0].echo || answer.answers.size() != 1) return;
            const bool upstream = question.scope == AuthenticationScope::UpstreamProxy;
            const bool keyFile = upstream ? false : question.proxy ? session.options.proxy.method == ProxyMethod::SshJump && !session.options.proxy.privateKeyFile.empty() : !session.options.privateKeyFile.empty();
            if (keyFile) return; // A key passphrase must never become a server or proxy password.
            auto& credential = upstream ? session.upstreamCredential : question.proxy ? session.proxyCredential : session.credential;
            if (!credential) credential = std::make_shared<Secret>();
            *credential = Secret(answer.answers[0]);
        };
        callbacks.observedHostKey = [&session](const HostKeyQuestion& question) {
            if (question.host == session.options.host && question.port == session.options.port) session.serverKey = question;
            const auto found = std::find_if(session.identities.begin(), session.identities.end(), [&](const auto& key) {
                return key.host == question.host && key.port == question.port;
            });
            if (found == session.identities.end()) session.identities.push_back(question); else *found = question;
        };
        return callbacks;
    }
    Session& Get(std::uint64_t identity, const OperationContext& context)
    {
        auto& value = *sessions.at(identity);
        if (!value.fs.Connected()) {
            value.fs.Reset();
            auto callbacks = SessionCallbacks(value);
            value.ssh.Open(value.options, std::move(callbacks), context);
            value.fs.Startup(context, value.options.sftp, CreateSftpPathCodec(value.options.sftp.filenameEncoding));
        }
        return value;
    }
    template<class Function> auto ReadSession(std::uint64_t identity, const OperationContext& context, Function function)
        -> std::invoke_result_t<Function, Session&>
    {
        for (unsigned attempt = 0; ; ++attempt) {
            auto& value = Get(identity, context);
            try { return function(value); }
            catch (const OperationCancelled&) { throw; }
            catch (const ConnectionError&) {
                if (attempt) throw;
                value.fs.Reset();
            }
        }
    }
    TransferOptions CopyOptions(const TransferDialogOptions& dialog, const std::string& root)
    {
        TransferOptions options; options.copy = dialog.attributes; options.copy.textMode = dialog.textMode; options.preserveTime = dialog.preserveTime; options.move = dialog.move;
        options.names = dialog.names;
        options.names.changeCase = [](const std::string& text, bool upper) {
            auto wide = Wide(text);
            if (!(upper ? SPLToUpperCaseOwned(general, wide) : SPLToLowerCaseOwned(general, wide)))
                throw ConnectionError("The host could not convert this copy filename's case");
            return Utf8(wide);
        };
        options.resumeSupport = dialog.resumeSupport; options.resumeThreshold = static_cast<std::uint64_t>(dialog.resumeThresholdKiB) * 1024;
#ifndef _WIN32
        options.copy.localEol = "\n";
#endif
        if (!dialog.localEol.empty()) options.copy.localEol = dialog.localEol;
        options.copy.remoteEol = dialog.remoteEol; options.copy.removeBom = dialog.removeBom; options.copy.removeCtrlZ = dialog.removeCtrlZ;
        options.bytesPerSecond = static_cast<std::uint64_t>(dialog.speedKiB) * 1024;
        options.nameMask = Utf8(dialog.nameMask);
        static constexpr TransferDecision policies[] = {TransferDecision::Ask, TransferDecision::Overwrite, TransferDecision::Skip,
            TransferDecision::Resume, TransferDecision::Append, TransferDecision::NewerOnly, TransferDecision::DifferentSize};
        if (dialog.conflictPolicy >= std::size(policies)) throw std::invalid_argument("Invalid existing-file policy");
        options.existing = policies[dialog.conflictPolicy];
#ifdef _WIN32
        if (!dialog.upload) options.destinationCompare = [](std::string_view left, std::string_view right) {
            return general->StrICmp(Wide(left).c_str(), Wide(right).c_str());
        };
#endif
        const auto compare = [](std::string_view left, std::string_view right) { return general->StrICmp(Wide(left).c_str(), Wide(right).c_str()); };
        const FileMasks masks(Utf8(dialog.masks), compare);
        options.include = [masks, root](const TreeEntry& entry) { return masks.Matches(entry, root); };
        if (dialog.automaticText) {
            const FileMasks textMasks(Utf8(dialog.textMasks), compare);
            options.textMode = [textMasks, root](const TreeEntry& entry) { return textMasks.Matches(entry, root); };
        }
        auto all = std::make_shared<TransferDecision>(TransferDecision::Ask);
        options.conflict = [this, all](const TransferConflict& question, const OperationContext& context) {
            if (*all != TransferDecision::Ask) return *all;
            auto answer = ui.Async([question, all] {
                const auto text = L"The destination already contains '" + Wide(question.path) + L"'.\r\n\r\nOverwrite this file?\r\nChoose No to skip it.";
                BOOL applyAll = FALSE;
                MSGBOXEX_PARAMS parameters{}; parameters.HParent = general->GetMainWindowHWND(); parameters.Text = text.c_str();
                parameters.Caption = L"WinSCP - Confirm Overwrite"; parameters.Flags = MB_YESNOCANCEL | MB_ICONQUESTION | MB_DEFBUTTON3;
                parameters.CheckBoxText = L"Apply this choice to &all remaining files"; parameters.CheckBoxValue = &applyAll;
                const auto choice = general->SalMessageBoxEx(&parameters);
                const auto decision = choice == IDYES ? TransferDecision::Overwrite : choice == IDNO ? TransferDecision::Skip : TransferDecision::Cancel;
                if (applyAll && decision != TransferDecision::Cancel) *all = decision;
                return decision;
            });
            while (answer.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) {
                if (context.cancelled && context.cancelled()) throw OperationCancelled();
                if (SecureShell::Pump(10) < 0) throw ConnectionError("SSH event loop failed while waiting for a transfer decision");
            }
            return answer.get();
        };
        return options;
    }
    bool ChooseTransfer(HWND parent, TransferDialogOptions& options)
    {
        if (!TransferDialog(module, parent, options)) return false;
        if (!options.rememberDefaults) return true;
        if (copySettingsDamaged) throw ConnectionError("Copy defaults were not overwritten because their damaged configuration was retained");
        struct Request {
            const TransferDialogOptions* options; unsigned previous, next; bool written = false; std::exception_ptr error;
            static void WINAPI Save(BOOL load, HKEY key, CSalamanderRegistryAbstract* registry, void* param) {
                auto& value = *static_cast<Request*>(param);
                try {
                    if (load || !key) throw ConnectionError("Copy defaults require a writable Sally profile");
                    RegistrySites storage(key, registry, L"CopySettings"); value.next = SaveTransferSettings(storage, *value.options, value.previous); value.written = true;
                } catch (...) { value.error = std::current_exception(); }
            }
        } request{&options, copySettingsSlot, copySettingsSlot};
        general->CallLoadOrSaveConfiguration(FALSE, &Request::Save, &request);
        if (request.error) std::rethrow_exception(request.error);
        if (!request.written) throw ConnectionError("Copy defaults could not be saved");
        copyDefaults = DecodeTransferSettings(EncodeTransferSettings(options)); copySettingsSlot = request.next;
        return true;
    }
    void ApplyDiagnosticSettings(const LogOptions& options)
    {
        if (diagnosticSettingsDamaged) throw ConnectionError("Diagnostic settings were retained because their configuration is damaged");
        EncodeDiagnosticSettings(options); const auto previous = diagnosticLog->Options(); diagnosticLog->Configure(options);
        try {
            struct Request {
                const LogOptions* options; unsigned previous, next; bool written = false; std::exception_ptr error;
                static void WINAPI Save(BOOL load, HKEY key, CSalamanderRegistryAbstract* registry, void* param) {
                    auto& value = *static_cast<Request*>(param);
                    try {
                        if (load || !key) throw ConnectionError("Diagnostic settings require a writable Sally profile");
                        RegistrySites storage(key, registry, L"DiagnosticSettings"); value.next = SaveDiagnosticSettings(storage, *value.options, value.previous); value.written = true;
                    } catch (...) { value.error = std::current_exception(); }
                }
            } request{&options, diagnosticSettingsSlot, diagnosticSettingsSlot};
            general->CallLoadOrSaveConfiguration(FALSE, &Request::Save, &request);
            if (request.error) std::rethrow_exception(request.error);
            if (!request.written) throw ConnectionError("Diagnostic settings could not be saved");
            diagnosticSettingsSlot = request.next;
        } catch (...) { try { diagnosticLog->Configure(previous); } catch (...) {} throw; }
    }
    TransferStats TransferSelection(const std::wstring& title, std::uint64_t identity,
        const std::filesystem::path& localRoot, const std::string& remoteRoot, std::vector<std::string> names,
        TransferDialogOptions dialog, std::function<void(const TransferItemResult&)> itemResult, bool upload)
    {
        auto result = std::make_shared<TransferStats>();
        CallSteps(title, [identity, localRoot, remoteRoot, names = std::move(names), dialog, itemResult = std::move(itemResult), upload, result, this] {
            struct State {
                explicit State(const std::filesystem::path& root) : local(root) {}
                LocalFiles local;
                std::unique_ptr<TransferTask> task;
            };
            auto state = std::make_shared<State>(localRoot);
            return [state, identity, localRoot, remoteRoot, names, dialog, itemResult, upload, result, this](const OperationContext& context) {
                if (!state->task) {
                    auto& session = Get(identity, context);
                    auto options = CopyOptions(dialog, upload ? localRoot.u8string() : remoteRoot); options.itemResult = itemResult;
                    state->task = std::make_unique<TransferTask>(state->local, session.fs, remoteRoot, names, upload, std::move(options), context);
                }
                if (!state->task->Step(context)) return false;
                *result = state->task->Stats(); return true;
            };
        });
        return *result;
    }
    std::uint64_t Background(std::string title, std::uint64_t session, TransferQueue::StepFactory factory, bool paused)
    {
        const auto job = queue.AddStepped(std::move(title), std::move(factory), paused);
        backgroundSessions[job] = session; return job;
    }
    std::vector<std::uint64_t> ActiveTransfers(std::uint64_t session = 0)
    {
        std::vector<std::uint64_t> result;
        for (const auto& item : queue.Items()) {
            const auto owner = backgroundSessions.find(item.id);
            if (owner != backgroundSessions.end() && (!session || owner->second == session) &&
                item.state != QueueState::Completed && item.state != QueueState::Failed && item.state != QueueState::Cancelled)
                result.push_back(item.id);
        }
        return result;
    }
    static void PumpUi()
    {
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 20, QS_ALLINPUT);
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) { PostQuitMessage(static_cast<int>(message.wParam)); break; }
            TranslateMessage(&message); DispatchMessageW(&message);
        }
    }
    UiDispatcher ui;
    std::atomic<bool> closing{false};
    bool stopped = false;
    std::string stopError;
    std::shared_ptr<SessionLog> diagnosticLog = std::make_shared<SessionLog>(BeginDiagnosticFile);
    TransferQueue queue;
    std::map<std::uint64_t, std::unique_ptr<Session>> sessions;
    std::map<std::uint64_t, std::uint64_t> backgroundSessions; // UI-thread-owned queue/session leases
    std::uint64_t next = 0;
    // UI-thread-only handoff from the login dialog to ChangePath. Credentials
    // never enter the path sent through the host or its histories.
    std::optional<PendingLogin> pendingLogin;
    // Configuration and its opaque envelopes are owned by the UI thread.
    std::vector<SavedSite> sites;
    unsigned siteSlot = 0;
    TransferDialogOptions copyDefaults;
    unsigned copySettingsSlot = 0;
    bool copySettingsDamaged = false;
    unsigned diagnosticSettingsSlot = 0;
    bool diagnosticSettingsDamaged = false;
    bool confirmDetach = true, confirmUpload = true;
    bool configurationDamaged = false;
    std::vector<HostKeyRecord> hostKeys;
    unsigned trustSlot = 0;
    bool trustDamaged = false;
};
std::unique_ptr<Runtime> runtime;
SessionAddress ParsePath(std::wstring_view text)
{
    return ParseSessionPath(Utf8(text), runtime->sites, [](std::string_view left, std::string_view right) {
        return general->StrICmp(Wide(left).c_str(), Wide(right).c_str()) == 0;
    });
}
void Error(HWND parent, const std::exception& failure)
{
    try { general->SalMessageBox(parent, Wide(failure.what()).c_str(), L"WinSCP", MB_OK | MB_ICONERROR); }
    catch (...) { general->SalMessageBox(parent, L"The operation failed.", L"WinSCP", MB_OK | MB_ICONERROR); }
}
bool Write(CSalamanderStringBuffer* buffer, const std::wstring& text)
{ return buffer && sally::plugin_abi::WriteStringBuffer(*buffer, text); }
std::wstring Read(CSalamanderStringBuffer* buffer)
{
    std::wstring value;
    if (!buffer || !sally::plugin_abi::ReadStringBuffer(*buffer, value)) throw std::runtime_error("Host path buffer is invalid");
    return value;
}
std::filesystem::path LocalPath(const std::wstring& text)
{
#ifdef _WIN32
    return std::filesystem::path(text);
#else
    return std::filesystem::u8path(Utf8(text));
#endif
}
std::vector<std::string> Selection(int panel, int files, int directories)
{
    std::vector<std::string> names;
    if (files || directories) {
        int index = 0;
        while (const auto* file = general->GetPanelSelectedItem(panel, &index, nullptr)) names.push_back(Utf8(file->Name));
    } else if (const auto* file = general->GetPanelFocusedItem(panel, nullptr)) names.push_back(Utf8(file->Name));
    if (names.empty()) throw std::runtime_error("Remote selection is no longer available");
    return names;
}
class SelectionCompletion
{
public:
    explicit SelectionCompletion(int panel) : panel_(panel) {}
    ~SelectionCompletion() {
        try {
            int index = 0;
            while (const auto* file = general->GetPanelSelectedItem(panel_, &index, nullptr)) {
                const auto name = Utf8(file->Name);
                if (completed_->count(name) != 0)
                {
                    general->SelectPanelItem(panel_, file, FALSE);
                }
            }
            general->RepaintChangedItems(panel_);
        } catch (...) {}
    }
    auto Callback() const {
        return [completed = completed_](const TransferItemResult& result) {
            if (result.state == TransferItemState::Completed) completed->insert(result.path);
        };
    }
private:
    int panel_;
    std::shared_ptr<std::set<std::string>> completed_ = std::make_shared<std::set<std::string>>();
};
void CompleteLogin(const ConnectionOptions& options, Secret& password, LoginSelection& selection, HWND parent)
{
    auto find = [](const std::string& name) {
        return std::find_if(runtime->sites.begin(), runtime->sites.end(), [&](const auto& site) {
            return general->StrICmp(Wide(site.name).c_str(), Wide(name).c_str()) == 0;
        });
    };
    if (selection.useStoredPassword) {
        const auto stored = find(selection.storedSite);
        if (stored == runtime->sites.end() || !SameSession(options, stored->connection))
            throw ConnectionError("The stored password belongs to a different server or user");
        password = DecryptSitePassword(general, parent, stored->passwordEnvelope);
    }
    if (!selection.save) return;
    if (runtime->configurationDamaged) throw ConnectionError("Saved sessions cannot be changed until their damaged configuration is recovered");
    const auto existing = find(selection.name);
    if (existing != runtime->sites.end() && !SftpAvailable(existing->protocol))
        throw ConnectionError("The unavailable profile was retained. Choose another session name to save this SFTP connection.");
    if (existing != runtime->sites.end() && selection.storedSite != existing->name) {
        const auto choice = general->SalMessageBox(parent, L"A saved session already has this name. Replace its settings?", L"WinSCP", MB_YESNOCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2);
        if (choice == IDCANCEL) throw OperationCancelled();
        if (choice != IDYES) return;
    }
    SavedSite site = existing == runtime->sites.end() ? SavedSite{} : *existing;
    site.name = selection.name; site.connection = options; site.remoteDirectory = selection.remoteDirectory; site.localDirectory = selection.localDirectory;
    site.passwordEnvelope = selection.savePassword ? EncryptSitePassword(general, parent, password) : std::vector<std::uint8_t>{};
    auto staged = runtime->sites;
    if (existing == runtime->sites.end()) staged.push_back(std::move(site));
    else staged[static_cast<std::size_t>(existing - runtime->sites.begin())] = std::move(site);
    EncodeSites(staged); // validate the complete snapshot before replacing its model
    runtime->sites.swap(staged);
}
class FileSystem final : public FileSystemDefaults
{
public:
    std::uint64_t session = 0;
    ConnectionOptions options;
    std::string directory;
    std::string savedSite;
    bool detached = false;
    unsigned remoteVersion = 3;
    void RememberDirectories() noexcept
    {
        try {
            if (!runtime || runtime->configurationDamaged || savedSite.empty() || directory.empty()) return;
            const auto site = std::find_if(runtime->sites.begin(), runtime->sites.end(), [&](const SavedSite& value) { return value.name == savedSite && value.kind == SiteKind::Site; });
            if (site == runtime->sites.end() || !site->updateDirectories || !SameSession(site->connection, options)) return;
            site->remoteDirectory = directory;
            int panel = 0, type = 0; std::wstring local;
            if (!general->GetPanelWithPluginFS(this, panel)) return;
            const int other = panel == PANEL_LEFT ? PANEL_RIGHT : panel == PANEL_RIGHT ? PANEL_LEFT : panel == PANEL_TARGET ? PANEL_SOURCE : PANEL_TARGET;
            if (SPLGetPanelPathOwned(general, other, local, &type) && type == PATH_TYPE_WINDOWS) site->localDirectory = Utf8(local);
        } catch (...) {}
    }
    void Close(bool foreground = true)
    {
        if (!session || !runtime) return;
        RememberDirectories();
        const auto identity = session;
        const auto active = runtime->ActiveTransfers(identity);
        if (!active.empty() && foreground && general->SalMessageBox(general->GetMainWindowHWND(),
            L"Background transfers are in progress for this connection. Cancel them and disconnect?", L"WinSCP",
            MB_YESNOCANCEL | MB_ICONEXCLAMATION | MB_DEFBUTTON3) != IDYES) throw OperationCancelled();
        for (const auto job : active) runtime->queue.Cancel(job);
        for (const auto job : active) while (!runtime->queue.Wait(job, std::chrono::milliseconds(0))) Runtime::PumpUi();
        runtime->Call(L"Disconnecting...", [identity](const OperationContext&) { runtime->sessions.erase(identity); }, foreground);
        session = 0; directory.clear();
    }
    BOOL WINAPI GetCurrentPath(CSalamanderStringBuffer* userPart) override
    { try { return Write(userPart, Wide(CanonicalSessionPath(options, directory))); } catch (...) { return FALSE; } }
    BOOL WINAPI GetRootPath(CSalamanderStringBuffer* userPart) override
    { try { return Write(userPart, Wide(CanonicalSessionPath(options, "/"))); } catch (...) { return FALSE; } }
    BOOL WINAPI GetFullName(CFileData& file, int isDir, CSalamanderStringBuffer* fullName) override
    {
        try {
            const auto parent = directory.find_last_of('/');
            const auto remote = isDir == 2 ? (parent == 0 || parent == std::string::npos ? "/" : directory.substr(0, parent)) :
                directory + (directory == "/" ? "" : "/") + Utf8(file.Name);
            return Write(fullName, Wide(CanonicalSessionPath(options, remote)));
        } catch (...) { return FALSE; }
    }
    BOOL WINAPI GetFullFSPath(HWND, const wchar_t* name, CSalamanderStringBuffer* path, BOOL& success) override
    {
        success = FALSE;
        try {
            if (!path || !path->Data || !name) return FALSE;
            const auto parsed = ParsePath(path->Data);
            const auto remote = parsed.connection ? CanonicalSessionPath(*parsed.connection, parsed.path) :
                CanonicalSessionPath(options, !parsed.path.empty() && parsed.path.front() == '/' ? parsed.path : directory + '/' + parsed.path);
            success = Write(path, std::wstring(name) + L':' + Wide(remote));
            return TRUE;
        } catch (...) { return FALSE; }
    }
    BOOL WINAPI IsOurPath(int, int, const wchar_t* userPart) override
    { try { return session && MatchesSession(options, ParsePath(userPart)); } catch (...) { return FALSE; } }
    BOOL WINAPI IsCurrentPath(int current, int desired, const wchar_t* userPart) override
    {
        if (!IsOurPath(current, desired, userPart)) return FALSE;
        try { const auto parsed = ParsePath(userPart); return parsed.path == directory; } catch (...) { return FALSE; }
    }
    BOOL WINAPI ChangePath(int, CSalamanderStringBuffer*, int, const wchar_t* userPart,
        CSalamanderStringBuffer* cutFileName, BOOL* pathWasCut, BOOL, int) override
    {
        try {
            auto parsed = ParsePath(userPart);
            if (!SftpAvailable(parsed.protocol)) throw ConnectionError("SCP support is deferred. This profile has not been changed.");
            if (pathWasCut) *pathWasCut = FALSE;
            if (cutFileName) Write(cutFileName, L"");
            if (!session || !MatchesSession(options, parsed)) {
                auto connect = parsed.connection.value_or(ConnectionOptions{});
                auto boundSite = parsed.savedSite;
                auto password = std::make_shared<Secret>(std::move(parsed.password));
                bool provided = parsed.passwordSpecified;
                if (!provided && runtime->pendingLogin && SameSession(connect, runtime->pendingLogin->options)) {
                    connect = runtime->pendingLogin->options;
                    *password = std::move(runtime->pendingLogin->password);
                    boundSite = runtime->pendingLogin->savedSite;
                    runtime->pendingLogin.reset(); provided = true;
                }
                if (!provided && !parsed.savedSite.empty()) {
                    const auto found = std::find_if(runtime->sites.begin(), runtime->sites.end(), [&](const auto& site) { return site.name == parsed.savedSite; });
                    if (found != runtime->sites.end() && !found->passwordEnvelope.empty()) {
                        *password = DecryptSitePassword(general, general->GetMainWindowHWND(), found->passwordEnvelope); provided = true;
                    }
                }
                if (connect.host.empty() || connect.user.empty()) {
                    LoginSelection selection; selection.remoteDirectory = parsed.path;
                    if (!ConnectDialog(module, general->GetMainWindowHWND(), connect, *password, &selection, &runtime->sites)) return FALSE;
                    CompleteLogin(connect, *password, selection, general->GetMainWindowHWND()); parsed.path = selection.remoteDirectory;
                    boundSite = selection.save ? selection.name : selection.storedSite;
                    provided = true;
                }
                if (session) Close();
                const auto requested = parsed.path;
                auto credential = std::make_shared<Secret>(password->View());
                auto proxyCredential = std::make_shared<Secret>();
                auto upstreamCredential = std::make_shared<Secret>();
                if (!boundSite.empty()) {
                    const auto found = std::find_if(runtime->sites.begin(), runtime->sites.end(), [&](const auto& site) { return site.name == boundSite; });
                    if (found != runtime->sites.end() && !found->proxyPasswordEnvelope.empty())
                        *proxyCredential = DecryptSitePassword(general, general->GetMainWindowHWND(), found->proxyPasswordEnvelope);
                    if (found != runtime->sites.end() && connect.upstreamProxy.method != ProxyMethod::None && !found->upstreamPasswordEnvelope.empty())
                        *upstreamCredential = DecryptSitePassword(general, general->GetMainWindowHWND(), found->upstreamPasswordEnvelope);
                }
                const auto id = runtime->Call(L"Connecting to server...", [connect, credential, proxyCredential, upstreamCredential, provided, requested](const OperationContext& context) {
                    auto value = std::make_unique<Session>(); value->options = connect;
                    value->credential = credential; value->proxyCredential = proxyCredential;
                    value->upstreamCredential = upstreamCredential;
                    auto callbacks = runtime->SessionCallbacks(*value, provided);
                    value->ssh.Open(connect, std::move(callbacks), context);
                    value->fs.Startup(context, connect.sftp, CreateSftpPathCodec(connect.sftp.filenameEncoding));
                    value->directory = requested.empty() ? value->fs.HomeDirectory() : value->fs.RealPath(requested, context);
                    if (value->fs.ReadFile(value->directory, true, context).type != RemoteFileType::Directory)
                        throw ConnectionError("The requested remote path is not a directory");
                    const auto identity = ++runtime->next; const auto version = value->fs.Version();
                    runtime->sessions.emplace(identity, std::move(value)); return std::make_pair(identity, version);
                });
                session = id.first; remoteVersion = id.second; options = std::move(connect); savedSite = std::move(boundSite);
            }
            const auto requested = parsed.path;
            const auto identity = session;
            directory = runtime->Call(L"Opening remote directory...", [identity, requested](const OperationContext& context) {
                return runtime->ReadSession(identity, context, [&](Session& value) {
                const auto path = requested.empty() ? value.directory : requested.front() == '/' ? requested : value.directory + '/' + requested;
                const auto canonical = value.fs.RealPath(path, context);
                if (value.fs.ReadFile(canonical, true, context).type != RemoteFileType::Directory)
                    throw ConnectionError("The requested remote path is not a directory");
                value.directory = canonical; return canonical;
                });
            });
            RememberDirectories();
            return TRUE;
        } catch (const OperationCancelled&) { return FALSE; }
        catch (const std::exception& failure) { Error(general->GetMainWindowHWND(), failure); return FALSE; }
    }
    BOOL WINAPI ListCurrentPath(CSalamanderDirectoryAbstract* listing, CPluginDataInterfaceAbstract*& data, int& icons, BOOL) override
    {
        data = nullptr; icons = pitSimple;
        try {
            const auto identity = session;
            auto files = runtime->Call(L"Reading remote directory...", [identity](const OperationContext& context) {
                return runtime->ReadSession(identity, context, [&](Session& value) {
                auto entries = value.fs.ReadDirectory(value.directory, context);
                std::vector<PanelEntry> result;
                for (auto& entry : entries) {
                    bool directory = entry.attributes.type == RemoteFileType::Directory;
                    std::string linkTarget;
                    if (entry.attributes.type == RemoteFileType::Symlink) {
                        try { directory = value.fs.ReadFile(value.directory + '/' + entry.name, true, context).type == RemoteFileType::Directory; }
                        catch (const SftpStatusError&) {}
                        try { linkTarget = value.fs.ReadLink(value.directory + '/' + entry.name, context); }
                        catch (const SftpStatusError&) {}
                    }
                    result.push_back({std::move(entry), directory, std::move(linkTarget)});
                }
                return result;
                });
            });
            if (directory != "/") { RemoteFile parent; parent.name = ".."; parent.attributes.type = RemoteFileType::Directory; files.insert(files.begin(), PanelEntry{std::move(parent), true}); }
            data = new ListingData;
            for (const auto& entry : files) {
                const auto& remote = entry.file;
                auto metadata = std::make_unique<ListingMetadata>(ListingMetadata{remote.attributes, entry.linkTarget});
                CFileData file{};
                file.PluginData = reinterpret_cast<DWORD_PTR>(metadata.get());
                const auto name = Wide(remote.name);
                file.Name = general->DupStr(name.c_str()); if (!file.Name) throw std::bad_alloc();
                file.NameLen = static_cast<int>(name.size());
                const bool isDirectory = entry.directory;
                auto* dot = isDirectory ? nullptr : wcsrchr(file.Name, L'.');
                file.Ext = dot ? dot + 1 : file.Name + file.NameLen;
                const auto size = remote.attributes.size.value_or(0);
                file.Size = CQuadWord(static_cast<DWORD>(size), static_cast<DWORD>(size >> 32));
                file.Attr = isDirectory ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
                file.Hidden = !remote.name.empty() && remote.name.front() == '.' && remote.name != "..";
                file.IsLink = remote.attributes.type == RemoteFileType::Symlink;
                file.IconOverlayIndex = ICONOVERLAYINDEX_NOTUSED;
                if (remote.attributes.modified && remote.attributes.modified->seconds >= -11644473600LL) {
                    const auto time = static_cast<std::uint64_t>(remote.attributes.modified->seconds + 11644473600LL) * 10000000;
                    file.LastWrite.dwLowDateTime = static_cast<DWORD>(time); file.LastWrite.dwHighDateTime = static_cast<DWORD>(time >> 32);
                }
                if (!(isDirectory ? listing->AddDir(nullptr, file, nullptr) : listing->AddFile(nullptr, file, nullptr))) {
                    general->Free(file.Name); throw std::runtime_error("Adding a remote file to the panel failed");
                }
                metadata.release();
            }
            return TRUE;
        } catch (const OperationCancelled&) { return FALSE; }
        catch (const std::exception& failure) { Error(general->GetMainWindowHWND(), failure); return FALSE; }
    }
    BOOL WINAPI TryCloseOrDetach(BOOL force, BOOL canDetach, BOOL& detach, int reason) override
    {
        detach = FALSE;
        if (!session) return TRUE;
        try {
            if (!force && canDetach && reason == FSTRYCLOSE_CHANGEPATH) {
                if (!runtime->confirmDetach) { detach = TRUE; detached = true; return TRUE; }
                const auto choice = DetachDialog(module, general->GetMainWindowHWND());
                if (choice == IDCANCEL) return FALSE;
                if (choice == IDC_WINSCP_KEEP) { detach = TRUE; detached = true; return TRUE; }
            }
            Close(!force); return TRUE;
        } catch (...) { return force; }
    }
    BOOL WINAPI GetChangeDriveOrDisconnectItem(const wchar_t* name, wchar_t*& title, HICON& icon, BOOL& destroyIcon) override
    {
        try {
            if (!session) return FALSE;
            auto path = std::wstring(name ? name : fsName.c_str()) + L':' + Wide(CanonicalSessionPath(options, directory));
            std::wstring caption = L"\t";
            for (const auto ch : path) {
                if (ch == L'\t') caption += L"\\t";
                else if (ch == L'\r') caption += L"\\r";
                else if (ch == L'\n') caption += L"\\n";
                else { caption += ch; if (ch == L'&') caption += ch; }
            }
            caption += L"\tSFTP";
            title = general->DupStr(caption.c_str()); icon = nullptr; destroyIcon = FALSE; return title != nullptr;
        } catch (...) { return FALSE; }
    }
    void WINAPI Event(int event, DWORD) override
    {
        if (event == FSE_ATTACHED) detached = false;
        if (event == FSE_PATHCHANGED && session) {
            RememberDirectories();
            int panel = 0;
            if (general->GetPanelWithPluginFS(this, panel))
                general->ShowSecurityIcon(panel, TRUE, TRUE, L"The Communication is Encrypted (SSH-2)");
        }
    }
    BOOL WINAPI CreateDir(const wchar_t*, int mode, HWND parent, CSalamanderStringBuffer* newName, BOOL& cancel) override
    {
        cancel = FALSE;
        if (mode != 2) return FALSE; // use the host's standard F7 dialog
        try {
            if (!newName || !newName->Data) throw std::invalid_argument("Directory name is missing");
            const auto name = Utf8(newName->Data); const auto identity = session;
            runtime->Call(L"Creating remote directory...", [identity, name](const OperationContext& context) {
                auto& value = runtime->Get(identity, context); FileOperations(value.fs, value.directory).CreateDirectory(name, context);
            });
            general->PostRefreshPanelFS(this, TRUE); return TRUE;
        } catch (const OperationCancelled&) { cancel = TRUE; return FALSE; }
        catch (const std::exception& failure) { Error(parent, failure); return FALSE; }
    }
    BOOL WINAPI QuickRename(const wchar_t*, int mode, HWND parent, CFileData& file, BOOL,
        CSalamanderStringBuffer* newName, BOOL& cancel) override
    {
        cancel = FALSE;
        if (mode != 2) return FALSE; // use the host's standard F2 dialog
        try {
            if (!newName || !newName->Data) throw std::invalid_argument("New name is missing");
            const auto name = Utf8(newName->Data), old = Utf8(file.Name); const auto identity = session;
            runtime->Call(L"Renaming remote item...", [identity, name, old](const OperationContext& context) {
                auto& value = runtime->Get(identity, context); FileOperations(value.fs, value.directory).Rename(old, name, context);
            });
            general->PostRefreshPanelFS(this); return TRUE;
        } catch (const OperationCancelled&) { cancel = TRUE; return FALSE; }
        catch (const std::exception& failure) { Error(parent, failure); return FALSE; }
    }
    BOOL WINAPI Delete(const wchar_t*, int mode, HWND parent, int panel, int selectedFiles, int selectedDirs, BOOL& cancelOrError) override
    {
        cancelOrError = FALSE;
        if (mode != 2) return FALSE; // use the host's delete confirmation
        try {
            auto names = Selection(panel, selectedFiles, selectedDirs);
            const auto identity = session; const auto root = directory;
            runtime->CallSteps(L"Deleting remote items...", [identity, root, names = std::move(names)] {
                auto owned = std::make_shared<std::unique_ptr<RemoteMutationTask>>();
                return [identity, root, names, owned](const OperationContext& context) {
                    if (!*owned) { auto& value = runtime->Get(identity, context); *owned = std::make_unique<RemoteMutationTask>(value.fs, root, names, context); }
                    return (*owned)->Step(context);
                };
            });
            general->PostRefreshPanelFS(this); return TRUE;
        } catch (const OperationCancelled&) { cancelOrError = TRUE; }
        catch (const std::exception& failure) { cancelOrError = TRUE; Error(parent, failure); }
        general->PostRefreshPanelFS(this); return TRUE;
    }
    BOOL WINAPI CopyOrMoveFromFS(BOOL copy, int mode, const wchar_t*, HWND parent, int panel, int selectedFiles, int selectedDirs,
        CSalamanderStringBuffer* targetPath, BOOL& operationMask, BOOL& cancelOrHandle, HWND) override
    {
        operationMask = TRUE; cancelOrHandle = FALSE;
        if (mode == 2) { cancelOrHandle = TRUE; return FALSE; } // native host's path normalization
        SelectionCompletion completion(panel); const auto itemResult = completion.Callback();
        try {
            TransferDialogOptions dialog = runtime->copyDefaults; dialog.target = Read(targetPath); dialog.move = !copy;
            if (dialog.target.empty()) {
                int type = 0; SPLGetPanelPathOwned(general, PANEL_TARGET, dialog.target, &type);
            }
            if (mode == 1 || mode == 4) {
                if (!runtime->ChooseTransfer(parent, dialog)) { cancelOrHandle = TRUE; return TRUE; }
            } else if (mode != 3 && mode != 5) return FALSE;
            auto target = dialog.target;
            if (const auto zero = target.find(L'\0'); zero != std::wstring::npos) {
                auto mask = target.substr(zero + 1); while (!mask.empty() && mask.back() == L'\0') mask.pop_back();
                if (!mask.empty()) dialog.nameMask = std::move(mask);
                target.resize(zero);
            }
            const auto prefix = fsName + L':';
            if (target.compare(0, prefix.size(), prefix) == 0) {
                auto parsed = ParsePath(target.substr(prefix.size()));
                if (!SftpAvailable(parsed.protocol) || !MatchesSession(options, parsed))
                    throw ConnectionError("Choose a destination on this SFTP server or a local directory");
                if (dialog.automaticText) throw ConnectionError("Same-server operations preserve binary bytes; automatic text conversion is unavailable");
                const auto destination = parsed.path.empty() ? directory : parsed.path.front() == '/' ? parsed.path : directory + '/' + parsed.path;
                auto names = Selection(panel, selectedFiles, selectedDirs); const auto identity = session;
                const auto sourceRoot = directory;
                if (dialog.background) {
                    runtime->Background(copy ? "Duplicate remote items" : "Move remote items", identity,
                        [identity, names = std::move(names), destination, sourceRoot, dialog, panel] {
                            const auto primary = runtime->sessions.find(identity);
                            if (primary == runtime->sessions.end()) throw ConnectionError("The original connection has closed; reconnect and queue this transfer again");
                            auto owned = std::make_shared<BackgroundRemoteSession>();
                            owned->session.options = primary->second->options; owned->session.credential = primary->second->credential;
                            owned->session.proxyCredential = primary->second->proxyCredential; owned->session.upstreamCredential = primary->second->upstreamCredential; owned->session.identities = primary->second->identities;
                            return [owned, names, destination, sourceRoot, dialog, panel](const OperationContext& context) {
                                if (!owned->task) {
                                    auto& session = owned->session;
                                    session.ssh.Open(session.options, runtime->SessionCallbacks(session), context);
                                    session.fs.Startup(context, session.options.sftp, CreateSftpPathCodec(session.options.sftp.filenameEncoding));
                                    owned->task = std::make_unique<RemoteTransferTask>(session.fs, sourceRoot, names, destination, runtime->CopyOptions(dialog, sourceRoot), context);
                                }
                                if (!owned->task->Step(context)) return false;
                                runtime->ui.Async([panel] { general->PostRefreshPanelPath(panel, TRUE); general->PostRefreshPanelPath(PANEL_TARGET, TRUE); });
                                return true;
                            };
                        }, dialog.initiallyPaused);
                    cancelOrHandle = TRUE; return TRUE;
                }
                auto report = std::make_shared<TransferStats>();
                runtime->CallSteps(copy ? L"Duplicating remote items..." : L"Moving remote items...",
                    [identity, names = std::move(names), destination, sourceRoot, dialog, itemResult, report] {
                        auto task = std::make_shared<std::unique_ptr<RemoteTransferTask>>();
                        return [identity, names, destination, sourceRoot, dialog, itemResult, report, task](const OperationContext& context) {
                            if (!*task) {
                                auto& value = runtime->Get(identity, context); auto settings = runtime->CopyOptions(dialog, sourceRoot); settings.itemResult = itemResult;
                                *task = std::make_unique<RemoteTransferTask>(value.fs, sourceRoot, names, destination, std::move(settings), context);
                            }
                            if (!(*task)->Step(context)) return false;
                            *report = (*task)->Stats(); return true;
                        };
                    });
                const auto& stats = *report;
                cancelOrHandle = stats.skipped != 0;
                if (!cancelOrHandle) Write(targetPath, L"");
                general->PostRefreshPanelFS(this, TRUE); general->PostRefreshPanelPath(PANEL_TARGET, TRUE);
                return TRUE;
            }
            auto localPath = LocalPath(target);
            if (localPath.filename() == "*" || localPath.filename() == "*.*") localPath = localPath.parent_path();
            if (!localPath.is_absolute() || !std::filesystem::is_directory(localPath))
                throw std::runtime_error("Choose an existing local destination directory");
            auto names = Selection(panel, selectedFiles, selectedDirs); const auto identity = session;
            if (dialog.background) {
                const auto remoteRoot = directory;
                runtime->Background("Download selected files", identity, [identity, localPath, names = std::move(names), dialog, remoteRoot, panel] {
                    const auto primary = runtime->sessions.find(identity);
                    if (primary == runtime->sessions.end()) throw ConnectionError("The original connection has closed; reconnect and queue this transfer again");
                    auto owned = std::make_shared<BackgroundTransferSession>(localPath);
                    owned->session.options = primary->second->options; owned->session.serverKey = primary->second->serverKey;
                    owned->session.credential = primary->second->credential;
                    owned->session.proxyCredential = primary->second->proxyCredential; owned->session.upstreamCredential = primary->second->upstreamCredential; owned->session.identities = primary->second->identities;
                    return [owned, names, dialog, remoteRoot, panel](const OperationContext& context) mutable {
                        if (!owned->task) {
                            auto& session = owned->session;
                            session.ssh.Open(session.options, runtime->SessionCallbacks(session), context);
                            session.fs.Startup(context, session.options.sftp, CreateSftpPathCodec(session.options.sftp.filenameEncoding));
                            auto options = runtime->CopyOptions(dialog, remoteRoot);
                            owned->task = std::make_unique<TransferTask>(owned->local, session.fs, remoteRoot, names, false, std::move(options), context);
                        }
                        if (!owned->task->Step(context)) return false;
                        runtime->ui.Async([panel] {
                            general->PostRefreshPanelPath(panel, TRUE);
                            general->PostRefreshPanelPath(panel == PANEL_LEFT ? PANEL_RIGHT : panel == PANEL_RIGHT ? PANEL_LEFT : PANEL_TARGET, TRUE);
                        });
                        return true;
                    };
                }, dialog.initiallyPaused);
                cancelOrHandle = TRUE; return TRUE;
            }
            const auto stats = runtime->TransferSelection(L"Downloading selected files...", identity, localPath, directory,
                std::move(names), dialog, itemResult, false);
            cancelOrHandle = stats.skipped != 0;
            if (!cancelOrHandle) Write(targetPath, L"");
            general->PostRefreshPanelPath(panel == PANEL_LEFT ? PANEL_RIGHT : panel == PANEL_RIGHT ? PANEL_LEFT : PANEL_TARGET, TRUE);
            if (!copy) general->PostRefreshPanelFS(this, TRUE);
            return TRUE;
        } catch (const OperationCancelled&) { cancelOrHandle = TRUE; return TRUE; }
        catch (const std::exception& failure) { cancelOrHandle = TRUE; Error(parent, failure); return TRUE; }
    }
    BOOL WINAPI CopyOrMoveFromDiskToFS(BOOL copy, int mode, const wchar_t* name, HWND parent, const wchar_t* sourcePath,
        SalEnumSelection2 next, void* nextParam, int, int, CSalamanderStringBuffer* targetPath, BOOL* invalidOrCancel) override
    {
        if (invalidOrCancel) *invalidOrCancel = FALSE;
        SelectionCompletion completion(PANEL_SOURCE); const auto itemResult = completion.Callback();
        try {
            if (mode == 1) return session ? Write(targetPath, std::wstring(name) + L':' + Wide(CanonicalSessionPath(options, directory))) : FALSE;
            if (!sourcePath || !next) throw std::runtime_error("Transfer source is not available");
            auto target = Read(targetPath);
            const auto prefix = std::wstring(name) + L':';
            if (target.compare(0, prefix.size(), prefix) == 0) target.erase(0, prefix.size());
            auto parsed = ParsePath(target);
            if (!SftpAvailable(parsed.protocol)) throw ConnectionError("SCP support is deferred. This profile has not been changed.");
            if (session && !MatchesSession(options, parsed)) return FALSE; // let the host open a separate session
            if (!session && !ChangePath(0, nullptr, 0, target.c_str(), nullptr, nullptr, FALSE, 3)) {
                if (invalidOrCancel) *invalidOrCancel = TRUE;
                return TRUE;
            }
            const auto destination = parsed.path.empty() ? directory : parsed.path.front() == '/' ? parsed.path : directory + '/' + parsed.path;
            TransferDialogOptions dialog = runtime->copyDefaults; dialog.target = Wide(destination); dialog.move = !copy; dialog.upload = true;
            if (runtime->confirmUpload && !runtime->ChooseTransfer(parent, dialog)) { if (invalidOrCancel) *invalidOrCancel = TRUE; return TRUE; }
            const auto selectedDestination = Utf8(dialog.target);
            std::vector<std::string> names;
            for (;;) {
                int error = SALENUM_SUCCESS;
                const auto* item = next(parent, 0, nullptr, nullptr, nullptr, nullptr, nullptr, nextParam, &error);
                if (error != SALENUM_SUCCESS) throw OperationCancelled();
                if (!item) break;
                names.push_back(Utf8(item));
            }
            if (names.empty()) throw std::runtime_error("Local selection is no longer available");
            const auto localPath = LocalPath(sourcePath); const auto identity = session;
            if (dialog.background) {
                runtime->Background("Upload selected files", identity, [identity, localPath, names = std::move(names), selectedDestination, dialog] {
                    const auto primary = runtime->sessions.find(identity);
                    if (primary == runtime->sessions.end()) throw ConnectionError("The original connection has closed; reconnect and queue this transfer again");
                    auto owned = std::make_shared<BackgroundTransferSession>(localPath);
                    owned->session.options = primary->second->options; owned->session.serverKey = primary->second->serverKey;
                    owned->session.credential = primary->second->credential;
                    owned->session.proxyCredential = primary->second->proxyCredential; owned->session.upstreamCredential = primary->second->upstreamCredential; owned->session.identities = primary->second->identities;
                    return [owned, names, localPath, selectedDestination, dialog](const OperationContext& context) mutable {
                        if (!owned->task) {
                            auto& session = owned->session;
                            session.ssh.Open(session.options, runtime->SessionCallbacks(session), context);
                            session.fs.Startup(context, session.options.sftp, CreateSftpPathCodec(session.options.sftp.filenameEncoding));
                            auto options = runtime->CopyOptions(dialog, localPath.u8string());
                            owned->task = std::make_unique<TransferTask>(owned->local, session.fs, selectedDestination, names, true, std::move(options), context);
                        }
                        if (!owned->task->Step(context)) return false;
                        runtime->ui.Async([] { general->PostRefreshPanelPath(PANEL_SOURCE, TRUE); general->PostRefreshPanelPath(PANEL_TARGET, TRUE); });
                        return true;
                    };
                }, dialog.initiallyPaused);
                return TRUE;
            }
            const auto stats = runtime->TransferSelection(L"Uploading selected files...", identity, localPath, selectedDestination,
                std::move(names), dialog, itemResult, true);
            if (invalidOrCancel) *invalidOrCancel = stats.skipped != 0;
            general->PostRefreshPanelFS(this); return TRUE;
        } catch (const OperationCancelled&) { if (invalidOrCancel) *invalidOrCancel = TRUE; }
        catch (const std::exception& failure) { if (invalidOrCancel) *invalidOrCancel = TRUE; Error(parent, failure); }
        general->PostRefreshPanelFS(this); return TRUE;
    }
    void WINAPI ViewFile(const wchar_t* name, HWND parent, CSalamanderForViewFileOnFSAbstract* host, CFileData& file) override
    {
        try {
            if (!host) throw std::runtime_error("Viewer cache is not available");
            const auto leaf = Utf8(file.Name);
            const auto remote = directory + (directory == "/" ? "" : "/") + leaf;
            struct CacheLease
            {
                CSalamanderForViewFileOnFSAbstract* host;
                std::wstring key;
                BOOL exists = FALSE, prepared = FALSE, lockOwner = FALSE;
                bool allocated = false;
                HANDLE lock = nullptr;
                CQuadWord size{0, 0};
                ~CacheLease() { if (allocated) host->FreeFileNameInCache(key.c_str(), exists, prepared, size, lock, lockOwner, FALSE); }
            } lease{host, std::wstring(name) + L':' + Wide(CanonicalSessionPath(options, remote)) + L"\x1f" +
                std::to_wstring(file.Size.Value) + L':' + std::to_wstring(file.LastWrite.dwHighDateTime) + L':' + std::to_wstring(file.LastWrite.dwLowDateTime)};
            const auto* cached = host->AllocFileNameInCache(parent, lease.key.c_str(), file.Name, nullptr, lease.exists);
            if (!cached) return;
            lease.allocated = true;
            const std::wstring cacheName(cached);
            const auto localPath = LocalPath(cacheName);
            if (!lease.exists) {
                const auto identity = session;
                const auto bytes = runtime->Call(L"Preparing remote file for viewing...", [identity, remote, localPath](const OperationContext& context) {
                    auto& value = runtime->Get(identity, context);
                    const auto before = value.fs.ReadFile(remote, true, context);
                    if (before.type != RemoteFileType::Regular) throw std::runtime_error("Viewer source is not an ordinary file");
                    LocalFiles local(localPath.parent_path()); auto output = local.BeginWrite(localPath.filename().u8string());
                    Terminal transfer(value.fs); const auto size = transfer.Download(remote, output->Stream(), {}, context);
                    const auto after = value.fs.ReadFile(remote, true, context);
                    if ((before.size && size != *before.size) || before.size != after.size || before.type != after.type ||
                        before.modified.has_value() != after.modified.has_value() || (before.modified &&
                        (before.modified->seconds != after.modified->seconds || before.modified->nanoseconds != after.modified->nanoseconds)))
                        throw std::runtime_error("Remote viewer source changed during download");
                    if (before.modified) output->SetModified(*before.modified);
                    output->Commit(false); return size;
                });
                lease.size = CQuadWord(static_cast<DWORD>(bytes), static_cast<DWORD>(bytes >> 32)); lease.prepared = TRUE;
            }
            host->OpenViewer(parent, cacheName.c_str(), &lease.lock, &lease.lockOwner);
        } catch (const OperationCancelled&) {}
        catch (const std::exception& failure) { Error(parent, failure); }
    }
    void Properties(HWND parent, int panel, int files, int directories)
    {
        try {
            const auto names = Selection(panel, files, directories); const auto identity = session; const auto root = directory;
            auto collected = std::make_shared<PropertiesDialogOptions>();
            runtime->CallSteps(L"Reading remote properties...", [identity, root, names, collected] {
                return [identity, root, names, collected, index = std::size_t(0), first = true, generation = std::optional<std::uint64_t>{}](const OperationContext& context) mutable {
                    if (index == names.size()) return true;
                    auto& value = runtime->Get(identity, context); auto& options = *collected;
                    if (!generation) generation = value.fs.Generation();
                    if (*generation != value.fs.Generation()) throw ConnectionError("The connection changed while collecting properties");
                    options.namedOwners = value.fs.Version() >= 4;
                    const auto& name = names[index++];
                    if (name == "." || name == ".." || name.find('/') != std::string::npos) throw std::invalid_argument("Select an ordinary remote entry");
                    const auto path = root + (root == "/" ? "" : "/") + name;
                    const auto attributes = value.fs.ReadFile(path, false, context);
                    if (options.summary.size() < 50000) {
                        options.summary += Wide(name) + L"\r\n";
                        options.summary += attributes.type == RemoteFileType::Directory ? L"Directory" : attributes.type == RemoteFileType::Symlink ? L"Symbolic link" : L"File";
                        if (attributes.size) options.summary += L" - " + std::to_wstring(*attributes.size) + L" bytes";
                        if (attributes.type == RemoteFileType::Symlink) options.summary += L" -> " + Wide(value.fs.ReadLink(path, context)) + L" (metadata changes will skip links)";
                        options.summary += L"\r\n\r\n";
                    }
                    if (first) { options.initial = attributes; first = false; }
                    else {
                        if (options.initial.permissions != attributes.permissions) options.initial.permissions.reset();
                        if (options.initial.owner.id != attributes.owner.id || options.initial.owner.name != attributes.owner.name) options.initial.owner = {};
                        if (options.initial.group.id != attributes.group.id || options.initial.group.name != attributes.group.name) options.initial.group = {};
                        if (options.initial.modified.has_value() != attributes.modified.has_value() || (options.initial.modified &&
                            (options.initial.modified->seconds != attributes.modified->seconds || options.initial.modified->nanoseconds != attributes.modified->nanoseconds))) options.initial.modified.reset();
                    }
                    if (context.transferProgress) context.transferProgress({path, 0, 0, index, {}, false, OperationContext::ProgressUnit::Items});
                    return index == names.size();
                };
            });
            auto options = std::move(*collected);
            if (!PropertiesDialog(module, parent, options)) return;
            const auto& changes = options.changes;
            if (!changes.permissions && !changes.owner.id && !changes.group.id && changes.owner.name.empty() && changes.group.name.empty() && !changes.modified) return;
            const auto stats = std::make_shared<MetadataStats>();
            runtime->CallSteps(L"Changing remote properties...", [identity, root, names, options, stats] {
                auto owned = std::make_shared<std::unique_ptr<RemoteMutationTask>>();
                return [identity, root, names, options, stats, owned](const OperationContext& context) {
                    if (!*owned) {
                        auto& value = runtime->Get(identity, context);
                        *owned = std::make_unique<RemoteMutationTask>(value.fs, root, names, options.changes, options.recursive, options.directoryExecute, context);
                    }
                    const bool done = (*owned)->Step(context); if (done) *stats = (*owned)->Stats(); return done;
                };
            });
            general->PostRefreshPanelFS(this, TRUE);
            if (stats->skippedLinks) general->SalMessageBox(parent, L"Symbolic links were skipped; their targets were not changed.", L"WinSCP - Properties", MB_OK | MB_ICONINFORMATION);
        } catch (const OperationCancelled&) { general->PostRefreshPanelFS(this, TRUE); }
        catch (const std::exception& failure) { general->PostRefreshPanelFS(this, TRUE); Error(parent, failure); }
    }
    void WINAPI ShowProperties(const wchar_t*, HWND parent, int panel, int files, int directories) override { Properties(parent, panel, files, directories); }
    void CreateLink(HWND parent)
    {
        std::wstring name, target;
        if (!CreateLinkDialog(module, parent, name, target)) return;
        const auto identity = session; const auto root = directory;
        runtime->Call(L"Creating remote symbolic link...", [identity, root, name = Utf8(name), target = Utf8(target)](const OperationContext& context) {
            if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos) throw std::invalid_argument("Enter a single remote link name");
            auto& value = runtime->Get(identity, context);
            value.fs.CreateSymlink(target, root + (root == "/" ? "" : "/") + name, context);
        });
        general->PostRefreshPanelFS(this, TRUE);
    }
    BOOL WINAPI ChangeAttributes(const wchar_t*, HWND parent, int panel, int files, int directories) override { Properties(parent, panel, files, directories); return TRUE; }
    BOOL WINAPI ExecuteCommandLine(HWND parent, CSalamanderStringBuffer* command, int& from, int& to) override
    {
        try {
            const auto text = Utf8(Read(command)); const auto identity = session;
            const auto result = runtime->Call(L"Executing remote command...", [identity, text](const OperationContext& context) {
                auto& value = runtime->Get(identity, context);
                auto callbacks = runtime->SessionCallbacks(value);
                std::string quoted = "'";
                for (char c : value.directory) { if (c == '\'') quoted += "'\\''"; else quoted += c; }
                quoted += '\'';
                SecureShell exec;
                return exec.Execute(value.options, "cd -- " + quoted + " && (\n" + text + "\n)", std::move(callbacks), context);
            });
            general->PostRefreshPanelFS(this, TRUE);
            InformationDialog(module, parent, L"WinSCP - Remote Command", L"Exit status: " + std::to_wstring(result.exitCode) +
                L"\r\n\r\nStandard output:\r\n" + Wide(result.output) + L"\r\n\r\nStandard error:\r\n" + Wide(result.errorOutput));
            from = to = 0; return Write(command, L"");
        } catch (const OperationCancelled&) { return FALSE; }
        catch (const std::exception& failure) { Error(parent, failure); return FALSE; }
    }
    DWORD WINAPI GetSupportedServices() override
    { return FS_SERVICE_SHOWINFO | FS_SERVICE_GETCHANGEDRIVEORDISCONNECTITEM | FS_SERVICE_CREATEDIR | (remoteVersion >= 2 ? FS_SERVICE_QUICKRENAME : 0) | FS_SERVICE_DELETE | FS_SERVICE_COPYFROMFS | FS_SERVICE_COPYFROMDISKTOFS | FS_SERVICE_MOVEFROMFS | FS_SERVICE_MOVEFROMDISKTOFS | FS_SERVICE_VIEWFILE | FS_SERVICE_SHOWPROPERTIES | FS_SERVICE_CHANGEATTRS | FS_SERVICE_SHOWSECURITYINFO | FS_SERVICE_COMMANDLINE; }
    void WINAPI ShowSecurityInfo(HWND parent) override
    {
        try {
            const auto identity = session;
            const auto text = runtime->Call(L"Reading connection information...", [identity](const OperationContext& context) {
                const auto& value = runtime->Get(identity, context);
                auto text = L"SSH-2 encrypted connection\r\nSFTP protocol version: " + std::to_wstring(value.fs.Version()) + L"\r\n" +
                    Wide(CanonicalSessionPath(value.options, value.directory));
                if (value.serverKey) text += L"\r\n\r\nServer identity:\r\n" + Wide(value.serverKey->fingerprint);
                else if (!value.options.fingerprint.empty()) text += L"\r\n\r\nPinned server identity:\r\n" + Wide(value.options.fingerprint);
                text += L"\r\n\r\nConfigured connection settings:\r\nTimeout (milliseconds): " + std::to_wstring(value.options.timeout.count()) +
                    L"\r\nKeepalive (seconds): " + std::to_wstring(value.options.keepAliveSeconds) +
                    L"\r\nCompression requested: " + (value.options.compression ? std::wstring(L"Yes") : std::wstring(L"No")) +
                    L"\r\nAddress family: " + (value.options.addressFamily == AddressFamily::IPv4 ? std::wstring(L"IPv4") :
                        value.options.addressFamily == AddressFamily::IPv6 ? std::wstring(L"IPv6") : std::wstring(L"Automatic"));
                text += L"\r\nSFTP maximum version: " + std::to_wstring(value.options.sftp.maximumVersion) +
                    L"\r\nSigned legacy timestamps: " + (value.options.sftp.signedLegacyTimes ? std::wstring(L"Yes") : std::wstring(L"No")) +
                    L"\r\nFilename encoding: " + Wide(value.options.sftp.filenameEncoding);
                return text;
            }, false);
            InformationDialog(module, parent, L"WinSCP - Connection Security", text);
        } catch (const std::exception& failure) { Error(parent, failure); }
    }
    void WINAPI ShowInfoDialog(const wchar_t*, HWND parent) override
    { const auto text = Wide(CanonicalSessionPath(options, directory)); general->SalMessageBox(parent, text.c_str(), L"WinSCP - SFTP", MB_OK | MB_ICONINFORMATION); }
};
class Factory final : public FsFactoryDefaults
{
public:
    CPluginFSInterfaceAbstract* WINAPI OpenFS(const wchar_t*, int) override
    { auto* fs = new FileSystem; fileSystems.insert(fs); return fs; }
    void WINAPI CloseFS(CPluginFSInterfaceAbstract* value) override
    { auto* fs = static_cast<FileSystem*>(value); try { fs->Close(false); } catch (...) {} fileSystems.erase(value); delete fs; }
    BOOL WINAPI ConvertPathToInternal(const wchar_t*, int, CSalamanderStringBuffer*) override { return TRUE; }
    BOOL WINAPI ConvertPathToExternal(const wchar_t*, int, CSalamanderStringBuffer*) override { return TRUE; }
    void WINAPI ExecuteChangeDriveMenuItem(int panel) override
    {
        const auto defaults = DefaultSavedSite(runtime->sites);
        ConnectionOptions options = defaults.connection; Secret password;
        try {
            LoginSelection selection; selection.remoteDirectory = defaults.remoteDirectory; selection.localDirectory = defaults.localDirectory;
            if (!ConnectDialog(module, general->GetMainWindowHWND(), options, password, &selection, &runtime->sites)) return;
            CompleteLogin(options, password, selection, general->GetMainWindowHWND());
            // Keep credentials transient until ChangePath consumes them. The FS
            // canonical path replaces this input before returning to the host.
            const auto path = CanonicalSessionPath(options, selection.remoteDirectory);
            runtime->pendingLogin = PendingLogin{options, std::move(password), selection.save ? selection.name : selection.storedSite};
            const auto connected = general->ChangePanelPathToPluginFS(panel, fsName.c_str(), Wide(path).c_str());
            if (connected && !selection.localDirectory.empty())
                general->ChangePanelPathToDisk(panel == PANEL_LEFT ? PANEL_RIGHT : panel == PANEL_RIGHT ? PANEL_LEFT : PANEL_TARGET, Wide(selection.localDirectory).c_str());
            runtime->pendingLogin.reset();
        } catch (const OperationCancelled&) { runtime->pendingLogin.reset(); }
        catch (const std::exception& failure) { runtime->pendingLogin.reset(); Error(general->GetMainWindowHWND(), failure); }
    }
    void WINAPI ExecuteOnFS(int panel, CPluginFSInterfaceAbstract* value, const wchar_t*, int, CFileData& file, int isDir) override
    {
        if (!isDir) return;
        try {
            auto* fs = static_cast<FileSystem*>(value);
            const auto path = Wide(CanonicalSessionPath(fs->options, fs->directory + '/' + Utf8(file.Name)));
            general->ChangePanelPathToPluginFS(panel, fsName.c_str(), path.c_str());
        } catch (const std::exception& failure) { Error(general->GetMainWindowHWND(), failure); }
    }
    BOOL WINAPI DisconnectFS(HWND parent, BOOL inPanel, int panel, CPluginFSInterfaceAbstract* value, const wchar_t*, int) override
    {
        try {
            static_cast<FileSystem*>(value)->Close();
            if (!inPanel) return general->CloseDetachedFS(parent, value);
            general->DisconnectFSFromPanel(parent, panel);
            return general->GetPanelPluginFS(panel) != value;
        } catch (...) { return FALSE; }
    }
};
Factory factory;
FileSystem* PanelFileSystem(int panel)
{
    auto* fs = general->GetPanelPluginFS(panel);
    return fileSystems.count(fs) ? static_cast<FileSystem*>(fs) : nullptr;
}
enum Command { Connect = 1, Disconnect, Synchronize, Monitor, Queue, ServerIdentities, Preferences, CreateLink, SavedSessions, LogCommand, HelpCommand };
void EditSavedSessions(HWND parent)
{
    if (runtime->configurationDamaged) throw ConnectionError("Saved sessions cannot be changed until their damaged configuration is recovered");
    SessionManagerActions actions;
    actions.nameEqual = [](std::string_view left, std::string_view right) { return general->StrICmp(Wide(left).c_str(), Wide(right).c_str()) == 0; };
    actions.renamed = [](const std::string& from, const std::string& to) {
        for (auto* value : fileSystems) {
            auto* filesystem = static_cast<FileSystem*>(value);
            if (filesystem->savedSite == from) filesystem->savedSite = to;
        }
    };
    actions.edit = [](HWND owner, SavedSite& site) {
        if (site.kind != SiteKind::Defaults && !SftpAvailable(site.protocol))
            throw ConnectionError("This profile uses an unavailable protocol. Its settings were retained; rename or duplicate it without changing its protocol.");
        SiteEditResult edited; edited.site = site;
        if (!EditSavedSiteDialog(module, owner, edited)) return false;
        if (edited.site.kind == SiteKind::Defaults) { edited.site.passwordEnvelope.clear(); edited.site.proxyPasswordEnvelope.clear(); edited.site.upstreamPasswordEnvelope.clear(); }
        else if (!edited.keepPassword) edited.site.passwordEnvelope = edited.password.Empty() ? std::vector<std::uint8_t>{} : EncryptSitePassword(general, owner, edited.password);
        if (edited.site.kind != SiteKind::Defaults && !edited.keepProxyPassword)
            edited.site.proxyPasswordEnvelope = edited.proxyPassword.Empty() ? std::vector<std::uint8_t>{} : EncryptSitePassword(general, owner, edited.proxyPassword);
        if (edited.site.kind != SiteKind::Defaults && !edited.keepUpstreamPassword)
            edited.site.upstreamPasswordEnvelope = edited.upstreamPassword.Empty() ? std::vector<std::uint8_t>{} : EncryptSitePassword(general, owner, edited.upstreamPassword);
        site = std::move(edited.site); return true;
    };
    actions.browse = [](HWND owner, std::wstring& path) {
        OPENFILENAMEW select{}; select.lStructSize = sizeof(select); select.hwndOwner = owner;
        select.lpstrTitle = L"Import WinSCP Sessions"; select.lpstrFilter = L"WinSCP settings\0*.ini;*.reg\0All files\0*.*\0\0";
        select.Flags = OFN_FILEMUSTEXIST | OFN_EXPLORER;
        std::vector<std::wstring> selected; if (!path.empty()) selected.push_back(path);
        if (!SPLSafeGetOpenFileNamesOwned(general, &select, selected) || selected.size() != 1) return false;
        path = std::move(selected.front()); return true;
    };
    const auto protectImported = [](HWND owner, std::vector<SavedSite> sites) {
        for (auto& site : sites) {
            for (auto field = site.legacyValues.begin(); field != site.legacyValues.end();) {
                auto key = field->first;
                std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return c >= 'A' && c <= 'Z' ? c + 'a' - 'A' : c; });
                if (key.find("password") == key.npos && key.find("passphrase") == key.npos) { ++field; continue; }
                Secret original(field->second);
                volatile char* bytes = field->second.empty() ? nullptr : &field->second[0];
                for (std::size_t i = 0; i < field->second.size(); ++i) bytes[i] = 0;
                auto envelope = EncryptSitePassword(general, owner, original);
                site.legacyPasswordEnvelopes.emplace_back(field->first, std::move(envelope));
                field = site.legacyValues.erase(field);
            }
        }
        return sites;
    };
#ifdef _WIN32
    actions.importRegistry = [protectImported](HWND owner) {
        auto bytes = ReadWinScpRegistryExport(HKEY_CURRENT_USER, L"Software\\Martin Prikryl\\WinSCP 2\\Sessions");
        struct Wipe { std::string& value; ~Wipe() { volatile char* p = value.empty() ? nullptr : &value[0]; for (std::size_t i = 0; i < value.size(); ++i) p[i] = 0; } } wipe{bytes};
        return protectImported(owner, ImportWinScpRegistryExport(bytes));
    };
#endif
    actions.importFile = [protectImported](HWND owner, const std::wstring& name) {
        const auto path = std::filesystem::absolute(LocalPath(name)); LocalFiles files(path.parent_path());
        auto input = files.OpenRead(path.filename().u8string()); std::string bytes; std::array<char, 65536> block;
        for (;;) {
            input->read(block.data(), static_cast<std::streamsize>(block.size())); const auto count = input->gcount();
            if (input->bad() || (input->fail() && !input->eof())) throw ConnectionError("Reading the selected WinSCP INI file failed");
            if (static_cast<std::size_t>(count) > 4 * 1024 * 1024 - bytes.size()) throw ConnectionError("WinSCP INI exceeds its import bound");
            bytes.append(block.data(), static_cast<std::size_t>(count)); if (input->eof()) break;
        }
        if (bytes.size() >= 2 && (bytes.substr(0, 2) == "\xff\xfe" || bytes.substr(0, 2) == "\xfe\xff")) {
            const bool little = static_cast<unsigned char>(bytes[0]) == 255;
            if (bytes.size() % 2) throw ConnectionError("WinSCP INI contains truncated UTF-16");
            auto word = [&](std::size_t at) { const auto a = static_cast<unsigned char>(bytes[at]), b = static_cast<unsigned char>(bytes[at+1]); return little ? a | (unsigned(b) << 8) : (unsigned(a) << 8) | b; };
            std::wstring text;
            for (std::size_t at = 2; at < bytes.size(); at += 2) {
                unsigned scalar = word(at);
                if (scalar >= 0xd800 && scalar <= 0xdbff) {
                    if (bytes.size() - at < 4) throw ConnectionError("WinSCP INI contains a truncated surrogate pair");
                    const auto low = word(at + 2); if (low < 0xdc00 || low > 0xdfff) throw ConnectionError("WinSCP INI contains an invalid surrogate pair");
                    scalar = 0x10000 + ((scalar - 0xd800) << 10) + low - 0xdc00; at += 2;
                } else if (scalar >= 0xdc00 && scalar <= 0xdfff) throw ConnectionError("WinSCP INI contains an unpaired surrogate");
                if constexpr (sizeof(wchar_t) == 2) {
                    if (scalar >= 0x10000) { text.push_back(static_cast<wchar_t>(0xd800 + ((scalar - 0x10000) >> 10))); text.push_back(static_cast<wchar_t>(0xdc00 + ((scalar - 0x10000) & 1023))); }
                    else text.push_back(static_cast<wchar_t>(scalar));
                } else text.push_back(static_cast<wchar_t>(scalar));
            }
            bytes = Utf8(text);
        }
        struct Wipe { std::string& value; ~Wipe() { volatile char* p = value.empty() ? nullptr : &value[0]; for (std::size_t i = 0; i < value.size(); ++i) p[i] = 0; } } wipe{bytes};
        auto view = std::string_view(bytes); if (view.substr(0, 3) == "\xef\xbb\xbf") view.remove_prefix(3);
        auto sites = view.rfind("Windows Registry Editor Version 5.00", 0) == 0 || view.rfind("REGEDIT4", 0) == 0 ? ImportWinScpRegistryExport(bytes) : ImportWinScpIni(bytes);
        return protectImported(owner, std::move(sites));
    };
    SavedSessionsDialog(module, parent, runtime->sites, actions);
}
void EditPreferences(HWND parent)
{
    PreferencesDialogOptions staged;
    std::copy_n(columnPreferences.shown, 4, staged.columns.begin());
    staged.confirmDetach = runtime->confirmDetach; staged.confirmUpload = runtime->confirmUpload;
    if (!PreferencesDialog(module, parent, staged)) return;
    std::copy(staged.columns.begin(), staged.columns.end(), columnPreferences.shown);
    runtime->confirmDetach = staged.confirmDetach; runtime->confirmUpload = staged.confirmUpload;
    general->PostRefreshPanelPath(PANEL_SOURCE, TRUE); general->PostRefreshPanelPath(PANEL_TARGET, TRUE);
}
void EditHostKeys(HWND parent)
{
    auto staged = runtime->hostKeys;
    if (!HostKeysDialog(module, parent, staged, runtime->trustDamaged)) return;
    CommitHostKeys(staged, runtime->trustSlot); runtime->hostKeys.swap(staged);
}
void SynchronizePanels(HWND parent, bool monitor)
{
    auto* filesystem = PanelFileSystem(PANEL_SOURCE);
    const int localPanel = filesystem ? PANEL_TARGET : PANEL_SOURCE;
    if (!filesystem) filesystem = PanelFileSystem(PANEL_TARGET);
    if (!filesystem || !filesystem->session) throw std::runtime_error("Open an SFTP connection opposite a local directory first");
    SynchronizeDialogOptions options; int type = 0;
    if (!SPLGetPanelPathOwned(general, localPanel, options.localDirectory, &type) || type != PATH_TYPE_WINDOWS)
        throw std::runtime_error("Synchronization requires a local directory in the opposite panel");
    options.remoteDirectory = Wide(filesystem->directory); options.monitor = monitor;
    if (!SynchronizeDialog(module, parent, options)) return;
    const auto localRoot = LocalPath(options.localDirectory); const auto remoteRoot = Utf8(options.remoteDirectory);
    const FileMasks masks(Utf8(options.masks), [](std::string_view left, std::string_view right) { return general->StrICmp(Wide(left).c_str(), Wide(right).c_str()); });
    options.comparison.include = [masks, remoteRoot](const TreeEntry& entry) { return masks.Matches(entry, remoteRoot); };
    const auto identity = filesystem->session;
    if (!monitor) {
        auto collected = std::make_shared<std::vector<SynchronizeItem>>();
        runtime->CallSteps(L"Comparing directories...", [identity, localRoot, remoteRoot, comparison = options.comparison, collected] {
            struct State {
                explicit State(const std::filesystem::path& root) : local(root) {}
                LocalFiles local;
                std::unique_ptr<SynchronizeScanTask> task;
            };
            auto state = std::make_shared<State>(localRoot);
            return [state, collected, identity, remoteRoot, comparison](const OperationContext& context) {
                if (!state->task) {
                    auto& session = runtime->Get(identity, context);
                    state->task = std::make_unique<SynchronizeScanTask>(state->local, session.fs, remoteRoot, comparison, context);
                }
                if (!state->task->Step(context)) return false;
                *collected = state->task->Items(); return true;
            };
        });
        if (!SynchronizePreviewDialog(module, parent, *collected)) return;
        auto report = std::make_shared<SynchronizeReport>();
        try {
            runtime->CallSteps(L"Synchronizing directories...", [identity, localRoot, remoteRoot, collected, report] {
                struct State {
                    State(const std::filesystem::path& root, std::shared_ptr<SynchronizeReport> output) : local(root), report(std::move(output)) {}
                    ~State() { if (task) *report = task->Report(); }
                    LocalFiles local;
                    std::shared_ptr<SynchronizeReport> report;
                    std::unique_ptr<Synchronizer> synchronizer;
                    std::unique_ptr<SynchronizeApplyTask> task;
                };
                auto state = std::make_shared<State>(localRoot, report);
                return [state, identity, remoteRoot, collected](const OperationContext& context) {
                    if (!state->task) {
                        auto& session = runtime->Get(identity, context);
                        state->synchronizer = std::make_unique<Synchronizer>(state->local, session.fs, remoteRoot, context);
                        state->task = state->synchronizer->BeginApply(*collected);
                    }
                    return state->task->Step(context);
                };
            });
        } catch (const OperationCancelled&) { report->cancelled = true; report->error = "Synchronization cancelled; completed changes retained"; }
        general->PostRefreshPanelFS(filesystem, TRUE); general->PostRefreshPanelPath(localPanel, TRUE);
        SynchronizeResultDialog(module, parent, *collected, *report); return;
    }
    struct Status
    {
        std::mutex mutex;
        std::wstring text = L"Starting directory monitor...";
        void Set(std::wstring value) { std::lock_guard<std::mutex> lock(mutex); text = std::move(value); }
        std::wstring Get() { std::lock_guard<std::mutex> lock(mutex); return text; }
    };
    auto status = std::make_shared<Status>();
    const auto job = runtime->queue.AddPeriodic("Keep remote directory updated", [identity, localRoot, remoteRoot, options, status] {
        try {
            struct State {
                explicit State(const std::filesystem::path& root) : local(root) {}
                LocalFiles local;
                DirectoryWatcher watcher;
                OperationContext context;
                std::unique_ptr<SynchronizeScanTask> scan;
                std::unique_ptr<Synchronizer> synchronizer;
                std::unique_ptr<SynchronizeApplyTask> apply;
                std::uint64_t generation = 0;
                std::uint64_t synchronizations = 0;
                unsigned reconnectFailures = 0;
                KeepUpToDate::Clock::time_point retryAt = KeepUpToDate::Clock::time_point::min();
            };
            auto state = std::make_shared<State>(localRoot);
            state->watcher.Start(localRoot, options.comparison.recurse);
            auto controller = std::make_shared<KeepUpToDate>(std::chrono::milliseconds(400), [identity, remoteRoot, options, status, state] {
                status->Set(L"Reconciling local changes...");
                auto& session = runtime->Get(identity, state->context);
                state->generation = session.fs.Generation();
                state->scan = std::make_unique<SynchronizeScanTask>(state->local, session.fs, remoteRoot, options.comparison, state->context);
            });
            controller->Start(KeepUpToDate::Clock::now(), options.initialSynchronize);
            if (!options.initialSynchronize) status->Set(L"Watching local directory\r\n" + options.localDirectory);
            return [identity, localRoot, remoteRoot, options, status, state, controller](const OperationContext& context) {
              try {
                state->context = context;
                if (context.cancelled && context.cancelled()) throw OperationCancelled();
                auto& session = *runtime->sessions.at(identity);
                const auto event = state->watcher.Poll(std::chrono::milliseconds(0));
                const auto now = KeepUpToDate::Clock::now();
                if ((state->scan || state->apply) && state->generation != session.fs.Generation()) {
                    state->apply.reset(); state->synchronizer.reset(); state->scan.reset();
                    controller->NotifyOverflow(now);
                }
                if (event.lost) { state->watcher.Stop(); state->watcher.Start(localRoot, options.comparison.recurse); controller->NotifyOverflow(now); }
                else if (event.overflow) controller->NotifyOverflow(now);
                else if (event.changed) controller->NotifyChange(now);
                if (!session.fs.Connected()) controller->NotifyOverflow(now);
                if (now >= state->retryAt) {
                    try {
                        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(8);
                        for (unsigned budget = 0; budget < 32; ++budget) {
                        if (state->scan) {
                            if (state->scan->Step(context)) {
                                state->synchronizer = std::make_unique<Synchronizer>(state->local, session.fs, remoteRoot, context);
                                state->apply = state->synchronizer->BeginApply(state->scan->Items());
                                state->scan.reset();
                            }
                        } else if (state->apply) {
                            if (state->apply->Step(context)) {
                                const auto report = state->apply->Report();
                                state->apply.reset(); state->synchronizer.reset();
                                if (!report.complete) {
                                    if (report.cancelled) throw OperationCancelled();
                                    throw std::runtime_error(report.error.empty() ? "Directory synchronization did not complete" : report.error);
                                }
                                state->reconnectFailures = 0; state->retryAt = KeepUpToDate::Clock::time_point::min();
                                status->Set(L"Watching local directory\r\n" + options.localDirectory + L"\r\nRemote: " + options.remoteDirectory +
                                    L"\r\nCompleted reconciliations: " + std::to_wstring(++state->synchronizations));
                            }
                        } else if (!controller->Tick(now)) break;
                        if (std::chrono::steady_clock::now() >= deadline) break;
                        }
                    } catch (const OperationCancelled&) { throw; }
                    catch (const std::exception& failure) {
                        if (session.fs.Connected() || state->reconnectFailures >= 5) throw;
                        state->apply.reset(); state->synchronizer.reset(); state->scan.reset();
                        const auto delay = 1u << state->reconnectFailures++;
                        state->retryAt = KeepUpToDate::Clock::now() + std::chrono::seconds(delay);
                        controller->NotifyOverflow(state->retryAt);
                        status->Set(L"Connection lost; reconnect attempt " + std::to_wstring(state->reconnectFailures) +
                            L" of 5 in " + std::to_wstring(delay) + L" seconds.\r\n" + Wide(failure.what()));
                    }
                }
                return false;
              } catch (const OperationCancelled&) { controller->Stop(); status->Set(L"Stopped; completed changes retained"); throw; }
              catch (const std::exception& failure) { controller->Stop(); status->Set(L"Monitoring failed:\r\n" + Wide(failure.what())); throw; }
            };
        } catch (const OperationCancelled&) { status->Set(L"Stopped; completed changes retained"); throw; }
        catch (const std::exception& failure) { status->Set(L"Monitoring failed:\r\n" + Wide(failure.what())); throw; }
    }, std::chrono::milliseconds(25));
    runtime->backgroundSessions[job] = identity;
    try { MonitorDialog(module, parent, [status] { return status->Get(); }); }
    catch (...) {
        runtime->queue.Cancel(job);
        while (!runtime->queue.Wait(job, std::chrono::milliseconds(0))) Runtime::PumpUi();
        runtime->queue.Remove(job); runtime->backgroundSessions.erase(job);
        throw;
    }
    runtime->queue.Cancel(job);
    while (!runtime->queue.Wait(job, std::chrono::milliseconds(0))) Runtime::PumpUi();
    runtime->queue.Remove(job); runtime->backgroundSessions.erase(job);
    general->PostRefreshPanelFS(filesystem, TRUE);
}
class Menu final : public MenuDefaults
{
public:
    DWORD WINAPI GetMenuItemState(int id, DWORD) override
    {
        if (id == Connect || id == Queue || id == ServerIdentities || id == Preferences || id == SavedSessions || id == LogCommand || id == HelpCommand) return MENU_ITEM_STATE_ENABLED;
        const bool sourceConnected = PanelFileSystem(PANEL_SOURCE) != nullptr;
        if (id == CreateLink) return sourceConnected && PanelFileSystem(PANEL_SOURCE)->remoteVersion >= 3 ? MENU_ITEM_STATE_ENABLED : 0;
        const bool connected = sourceConnected || PanelFileSystem(PANEL_TARGET);
        if (id == Disconnect) return sourceConnected ? MENU_ITEM_STATE_ENABLED : 0;
        int source = 0, target = 0; std::wstring path;
        SPLGetPanelPathOwned(general, PANEL_SOURCE, path, &source);
        SPLGetPanelPathOwned(general, PANEL_TARGET, path, &target);
        return connected && (source == PATH_TYPE_WINDOWS || target == PATH_TYPE_WINDOWS) ? MENU_ITEM_STATE_ENABLED : 0;
    }
    BOOL WINAPI ExecuteMenuItem(CSalamanderForOperationsAbstract*, HWND parent, int id, DWORD) override
    {
        try {
            if (id == Connect) factory.ExecuteChangeDriveMenuItem(PANEL_SOURCE);
            else if (id == Disconnect) general->PostSalamanderCommand(SALCMD_DISCONNECT);
            else if (id == Synchronize || id == Monitor) SynchronizePanels(parent, id == Monitor);
            else if (id == Queue) QueueDialog(module, parent, runtime->queue);
            else if (id == ServerIdentities) EditHostKeys(parent);
            else if (id == Preferences) EditPreferences(parent);
            else if (id == SavedSessions) EditSavedSessions(parent);
            else if (id == LogCommand) SessionLogDialog(module, parent, *runtime->diagnosticLog, [](const LogOptions& options) { runtime->ApplyDiagnosticSettings(options); });
            else if (id == HelpCommand) ShowWinScpHelp(parent);
            else if (id == CreateLink) { if (auto* source = PanelFileSystem(PANEL_SOURCE)) source->CreateLink(parent); }
        } catch (const OperationCancelled&) {}
        catch (const std::exception& failure) { Error(parent, failure); }
        return FALSE;
    }
};
Menu menu;
class Plugin final : public PluginDefaults
{
public:
    void WINAPI ReleasePluginDataInterface(CPluginDataInterfaceAbstract* data) override { delete static_cast<ListingData*>(data); }
    void WINAPI Configuration(HWND parent) override { EditPreferences(parent); }
    void WINAPI About(HWND parent) override { general->SalMessageBox(parent, L"WinSCP SFTP client", L"WinSCP", MB_OK | MB_ICONINFORMATION); }
    void WINAPI LoadConfiguration(HWND parent, HKEY key, CSalamanderRegistryAbstract* registry) override
    {
        runtime->configurationDamaged = false;
        runtime->copySettingsDamaged = false; runtime->copyDefaults = TransferDialogOptions{}; runtime->copySettingsSlot = 0;
        runtime->diagnosticSettingsDamaged = false; runtime->diagnosticSettingsSlot = 0; runtime->diagnosticLog->Configure({});
        runtime->confirmDetach = runtime->confirmUpload = true;
        columnPreferences = ColumnPreferences{};
        runtime->trustDamaged = false; runtime->hostKeys.clear(); runtime->trustSlot = 0;
        if (!key) { runtime->sites.clear(); runtime->siteSlot = 0; return; }
        try {
            RegistrySites storage(key, registry); auto snapshot = LoadSites(storage);
            runtime->sites = std::move(snapshot.sites); runtime->siteSlot = snapshot.slot;
            for (unsigned i = 0; i < 4; ++i) {
                const auto suffix = std::to_wstring(i + 1); DWORD value;
                if (registry->GetValue(key, (L"ColumnShown" + suffix).c_str(), REG_DWORD, &value, sizeof(value)) && value <= 1)
                    columnPreferences.shown[i] = value != 0;
                for (unsigned side = 0; side < 2; ++side) {
                    const auto prefix = side == 0 ? L"LeftColumn" : L"RightColumn";
                    if (registry->GetValue(key, (prefix + std::wstring(L"Width") + suffix).c_str(), REG_DWORD, &value, sizeof(value)) && value <= 65535)
                        columnPreferences.width[side][i] = value;
                    if (registry->GetValue(key, (prefix + std::wstring(L"Fixed") + suffix).c_str(), REG_DWORD, &value, sizeof(value)) && value <= 1)
                        columnPreferences.fixed[side][i] = value;
                }
            }
            DWORD concurrency = 2;
            for (const auto& preference : {std::pair{L"ConfirmDetach", &runtime->confirmDetach}, {L"ConfirmUpload", &runtime->confirmUpload}}) {
                DWORD value = 1;
                if (registry->GetValue(key, preference.first, REG_DWORD, &value, sizeof(value)) && value <= 1) *preference.second = value != 0;
            }
            if (registry->GetValue(key, L"TransferConcurrency", REG_DWORD, &concurrency, sizeof(concurrency)) && concurrency >= 1 && concurrency <= 32)
                runtime->queue.SetConcurrency(concurrency);
            if (snapshot.recovered) general->SalMessageBox(parent, L"The previous valid saved-session snapshot was recovered. The damaged record was retained.", L"WinSCP", MB_OK | MB_ICONEXCLAMATION);
        } catch (const std::exception& failure) { runtime->configurationDamaged = true; Error(parent, failure); }
        try {
            RegistrySites storage(key, registry, L"CopySettings"); auto snapshot = LoadTransferSettings(storage);
            runtime->copyDefaults = std::move(snapshot.options); runtime->copySettingsSlot = snapshot.slot;
            if (snapshot.recovered) general->SalMessageBox(parent, L"The previous valid copy defaults were recovered. The damaged record was retained.", L"WinSCP", MB_OK | MB_ICONEXCLAMATION);
        } catch (const std::exception& failure) { runtime->copySettingsDamaged = true; Error(parent, failure); }
        try {
            RegistrySites storage(key, registry, L"DiagnosticSettings"); auto snapshot = LoadDiagnosticSettings(storage);
            runtime->diagnosticLog->Configure(snapshot.options); runtime->diagnosticSettingsSlot = snapshot.slot;
            if (snapshot.recovered) general->SalMessageBox(parent, L"Previous diagnostic settings were recovered. The damaged record was retained.", L"WinSCP", MB_OK | MB_ICONEXCLAMATION);
        } catch (const std::exception& failure) { runtime->diagnosticSettingsDamaged = true; Error(parent, failure); }
        try {
            RegistrySites storage(key, registry, L"HostKeys"); auto snapshot = LoadHostKeys(storage);
            runtime->hostKeys = std::move(snapshot.keys); runtime->trustSlot = snapshot.slot;
            if (snapshot.recovered) general->SalMessageBox(parent, L"The previous valid SSH server identity snapshot was recovered. The damaged record was retained.", L"WinSCP", MB_OK | MB_ICONEXCLAMATION);
        } catch (const std::exception& failure) { runtime->trustDamaged = true; Error(parent, failure); }
    }
    void WINAPI SaveConfiguration(HWND parent, HKEY key, CSalamanderRegistryAbstract* registry) override
    {
        for (auto* value : fileSystems) static_cast<FileSystem*>(value)->RememberDirectories();
        try {
            if (runtime->configurationDamaged) throw ConnectionError("Saved sessions were not overwritten because their configuration could not be loaded");
            RegistrySites storage(key, registry); runtime->siteSlot = SaveSites(storage, runtime->sites, runtime->siteSlot);
            const DWORD concurrency = runtime->queue.Concurrency();
            auto write = [&](const std::wstring& name, DWORD value) {
                if (!registry->SetValue(key, name.c_str(), REG_DWORD, &value, sizeof(value))) throw ConnectionError("The WinSCP preferences could not be saved");
            };
            write(L"ConfirmDetach", runtime->confirmDetach); write(L"ConfirmUpload", runtime->confirmUpload);
            for (unsigned i = 0; i < 4; ++i) {
                const auto suffix = std::to_wstring(i + 1); write(L"ColumnShown" + suffix, columnPreferences.shown[i]);
                for (unsigned side = 0; side < 2; ++side) {
                    const auto prefix = side == 0 ? L"LeftColumn" : L"RightColumn";
                    write(prefix + std::wstring(L"Width") + suffix, columnPreferences.width[side][i]);
                    write(prefix + std::wstring(L"Fixed") + suffix, columnPreferences.fixed[side][i]);
                }
            }
            if (!registry->SetValue(key, L"TransferConcurrency", REG_DWORD, &concurrency, sizeof(concurrency))) throw ConnectionError("The transfer concurrency setting could not be saved");
            if (!runtime->trustDamaged) {
                RegistrySites identities(key, registry, L"HostKeys"); runtime->trustSlot = SaveHostKeys(identities, runtime->hostKeys, runtime->trustSlot);
            }
        } catch (const std::exception& failure) { Error(parent, failure); }
    }
    void WINAPI PasswordManagerEvent(HWND parent, int event) override
    {
        if (event != PME_MASTERPASSWORDCREATED && event != PME_MASTERPASSWORDCHANGED && event != PME_MASTERPASSWORDREMOVED) return;
        try {
            if (runtime->configurationDamaged) throw ConnectionError("Saved passwords could not be updated because their configuration could not be loaded");
            ReencryptSitePasswords(general, parent, runtime->sites);
        } catch (const OperationCancelled&) {}
        catch (const std::exception& failure) { Error(parent, failure); }
    }
    BOOL WINAPI Release(HWND parent, BOOL force) override
    {
        try {
            if (runtime && !force && !runtime->ActiveTransfers().empty() && general->SalMessageBox(parent,
                L"Background transfers are in progress. Cancel them and close WinSCP?", L"WinSCP",
                MB_YESNOCANCEL | MB_ICONEXCLAMATION | MB_DEFBUTTON3) != IDYES) return FALSE;
            if (runtime) runtime->Stop(); general->RemoveFilesFromCache((fsName + L':').c_str()); runtime.reset(); return TRUE;
        }
        catch (const std::exception& failure) { if (!force) Error(parent, failure); return FALSE; }
    }
    CPluginInterfaceForFSAbstract* WINAPI GetInterfaceForFS() override { return &factory; }
    CPluginInterfaceForMenuExtAbstract* WINAPI GetInterfaceForMenuExt() override { return &menu; }
    void WINAPI Connect(HWND, CSalamanderConnectAbstract* host) override
    {
        host->SetChangeDriveMenuItem(L"\tWinSCP (SFTP Client)", -1);
        host->AddMenuItem(-1, L"&Connect to Server...", SALHOTKEY('W', HOTKEYF_CONTROL | HOTKEYF_ALT | HOTKEYF_SHIFT), sdk::Connect, TRUE, 0, 0, MENU_SKILLLEVEL_ALL);
        host->AddMenuItem(-1, L"&Disconnect...", 0, Disconnect, TRUE, 0, 0, MENU_SKILLLEVEL_ALL);
        host->AddMenuItem(-1, L"&Synchronize...", 0, Synchronize, TRUE, 0, 0, MENU_SKILLLEVEL_ALL);
        host->AddMenuItem(-1, L"&Keep Remote Directory Up To Date...", 0, Monitor, TRUE, 0, 0, MENU_SKILLLEVEL_ALL);
        host->AddMenuItem(-1, L"Transfer &Queue...", 0, Queue, TRUE, 0, 0, MENU_SKILLLEVEL_ALL);
        host->AddMenuItem(-1, L"Server &Identities...", 0, ServerIdentities, TRUE, 0, 0, MENU_SKILLLEVEL_ALL);
        host->AddMenuItem(-1, L"&Preferences...", 0, Preferences, TRUE, 0, 0, MENU_SKILLLEVEL_ALL);
        host->AddMenuItem(-1, L"Create &Link...", 0, CreateLink, TRUE, 0, 0, MENU_SKILLLEVEL_ALL);
        host->AddMenuItem(-1, L"Saved Se&ssions...", 0, SavedSessions, TRUE, 0, 0, MENU_SKILLLEVEL_ALL);
        host->AddMenuItem(-1, L"Session Lo&g...", 0, LogCommand, TRUE, 0, 0, MENU_SKILLLEVEL_ALL);
        host->AddMenuItem(-1, L"&Help...", 0, HelpCommand, TRUE, 0, 0, MENU_SKILLLEVEL_ALL);
    }
};
Plugin plugin;
}
}

#ifdef _WIN32
#define WINSCP_ENTRY extern "C" __declspec(dllexport)
#else
#define WINSCP_ENTRY
#endif
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID)
{ if (reason == DLL_PROCESS_ATTACH) winscp::sdk::module = instance; return TRUE; }
WINSCP_ENTRY int WINAPI SalamanderPluginGetReqVer() { return LAST_VERSION_OF_SALAMANDER; }
WINSCP_ENTRY int WINAPI SalamanderPluginGetSDKVer() { return LAST_VERSION_OF_SALAMANDER; }
WINSCP_ENTRY CPluginInterfaceAbstract* WINAPI SalamanderPluginEntry(CSalamanderPluginEntryAbstract* host)
{
    using namespace winscp::sdk;
    general = host->GetSalamanderGeneral();
    InitializeWinScpDialogs(module, general);
    try {
        if (!host->SetBasicPluginData(L"WinSCP (SFTP Client)", FUNCTION_FILESYSTEM | FUNCTION_LOADSAVECONFIGURATION | FUNCTION_CONFIGURATION, L"0.1", L"WinSCP and Sally Authors",
            L"SFTP file system", L"WinSCPPortable", nullptr, L"sftp")) return nullptr;
        fsName = SPLGetPluginFSNameOwned(general, 0);
        runtime = std::make_unique<Runtime>(); general->SetPluginUsesPasswordManager(); return &plugin;
    } catch (const std::exception& failure) { runtime.reset(); Error(general->GetMainWindowHWND(), failure); return nullptr; }
}
