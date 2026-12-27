// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "Frontend.h"
#include "Dialogs.h"
#include "common/SalLanguageUi.h"
#include "SessionData.h"
#include "FileMasks.h"
#include "../platform/FilenameCodec.h"
#include <ctime>
#include <iomanip>
#include <sstream>

namespace winscp::sdk {
namespace {
std::wstring Text(HWND dialog, int id)
{
    const auto control = GetDlgItem(dialog, id);
    const int length = GetWindowTextLengthW(control);
    if (length < 0 || length > 65536) throw std::runtime_error("Dialog input exceeds its bound");
    std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
    const int copied = GetWindowTextW(control, text.data(), length + 1);
    text.resize(static_cast<std::size_t>(copied)); return text;
}
template<class String> struct Scrub
{
    String& text;
    ~Scrub() { volatile typename String::value_type* bytes = text.empty() ? nullptr : &text[0]; for (std::size_t i = 0; i < text.size(); ++i) bytes[i] = 0; }
};
struct RouteData {
    ProxyOptions options; Secret password; bool stored, keep, allowPassword, loading = true; std::exception_ptr error;
    HINSTANCE module = nullptr; ProxyOptions upstream; Secret upstreamPassword; bool upstreamStored = false, upstreamKeep = false, allowUpstream = false;
};
INT_PTR CALLBACK RouteProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp)
{
    if (WinScpDialogHelp(dialog, message, HelpTopic::Connection)) return TRUE;
    auto* data = reinterpret_cast<RouteData*>(GetWindowLongPtrW(dialog, DWLP_USER));
    try {
        if (message == WM_INITDIALOG) {
            data = reinterpret_cast<RouteData*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp);
            for (const auto* value : {L"None", L"SOCKS4 / SOCKS4a", L"SOCKS5", L"HTTP CONNECT", L"SSH jump host", L"Telnet command", L"Local command"})
                SendDlgItemMessageW(dialog, IDC_WINSCP_METHOD, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(value));
            SendDlgItemMessageW(dialog, IDC_WINSCP_METHOD, CB_SETCURSEL, static_cast<unsigned>(data->options.method), 0);
            for (const auto* value : {L"Automatic", L"Local", L"Remote"})
                SendDlgItemMessageW(dialog, IDC_WINSCP_DNS, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(value));
            SendDlgItemMessageW(dialog, IDC_WINSCP_DNS, CB_SETCURSEL, static_cast<unsigned>(data->options.dns), 0);
            SetDlgItemTextW(dialog, IDC_WINSCP_HOST, Wide(data->options.host).c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_PORT, std::to_wstring(data->options.port).c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_USER, Wide(data->options.user).c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_KEYFILE, Wide(data->options.privateKeyFile).c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_PIN, Wide(data->options.fingerprint).c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_PROXYCOMMAND, Wide(data->options.command).c_str());
            if (!data->password.Empty()) {
                auto password = Wide(data->password.View()); Scrub<std::wstring> wipe{password};
                SetDlgItemTextW(dialog, IDC_WINSCP_PASSWORD, password.c_str());
            }
            CheckDlgButton(dialog, IDC_WINSCP_KEEPSECRET, data->stored && data->keep ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(dialog, IDC_WINSCP_LOCALHOST, data->options.proxyLocalhost ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(dialog, IDC_WINSCP_AGENT, data->options.useAgent ? BST_CHECKED : BST_UNCHECKED);
            EnableWindow(GetDlgItem(dialog, IDC_WINSCP_KEEPSECRET), data->stored && data->allowPassword);
            EnableWindow(GetDlgItem(dialog, IDC_WINSCP_PASSWORD), data->allowPassword && !(data->stored && data->keep));
            if (!data->allowUpstream) SetWindowTextW(dialog, L"WinSCP - Proxy Before SSH Jump");
            EnableWindow(GetDlgItem(dialog, IDC_WINSCP_UPSTREAMROUTE), data->allowUpstream && data->options.method == ProxyMethod::SshJump);
            data->loading = false; return TRUE;
        }
        if (message != WM_COMMAND || !data) return FALSE;
        const auto id = LOWORD(wp), notification = HIWORD(wp);
        if (!data->loading && ((notification == EN_CHANGE && (id == IDC_WINSCP_HOST || id == IDC_WINSCP_PORT || id == IDC_WINSCP_USER)) ||
            (notification == CBN_SELCHANGE && id == IDC_WINSCP_METHOD))) {
            CheckDlgButton(dialog, IDC_WINSCP_KEEPSECRET, BST_UNCHECKED);
            EnableWindow(GetDlgItem(dialog, IDC_WINSCP_PASSWORD), data->allowPassword);
            if (id != IDC_WINSCP_USER) SetDlgItemTextW(dialog, IDC_WINSCP_PIN, L"");
            EnableWindow(GetDlgItem(dialog, IDC_WINSCP_UPSTREAMROUTE), data->allowUpstream && SendDlgItemMessageW(dialog, IDC_WINSCP_METHOD, CB_GETCURSEL, 0, 0) == 4);
        }
        if (id == IDC_WINSCP_UPSTREAMROUTE && data->allowUpstream) {
            ProxyConnectionDialog(data->module, dialog, data->upstream, data->allowPassword ? &data->upstreamPassword : nullptr,
                &data->upstreamKeep, data->upstreamStored); return TRUE;
        }
        if (id == IDC_WINSCP_KEEPSECRET) {
            EnableWindow(GetDlgItem(dialog, IDC_WINSCP_PASSWORD), data->allowPassword && IsDlgButtonChecked(dialog, id) != BST_CHECKED); return TRUE;
        }
        if (id == IDCANCEL) { EndDialog(dialog, IDCANCEL); return TRUE; }
        if (id == IDOK) {
            const auto method = SendDlgItemMessageW(dialog, IDC_WINSCP_METHOD, CB_GETCURSEL, 0, 0);
            const auto dns = SendDlgItemMessageW(dialog, IDC_WINSCP_DNS, CB_GETCURSEL, 0, 0);
            BOOL valid = FALSE; const auto port = GetDlgItemInt(dialog, IDC_WINSCP_PORT, &valid, FALSE);
            const auto host = Utf8(Text(dialog, IDC_WINSCP_HOST));
            const auto command = Utf8(Text(dialog, IDC_WINSCP_PROXYCOMMAND));
            if (!data->allowUpstream && method == 4) {
                MessageBoxW(dialog, L"Choose an external proxy before this SSH jump.", L"WinSCP", MB_OK | MB_ICONINFORMATION); return TRUE;
            }
            if (method < 0 || method > 6 || dns < 0 || dns > 2 || (method && method != 6 && (!valid || !port || port > 65535 || host.empty())) || (method == 6 && command.empty())) {
                MessageBoxW(dialog, L"Select a method and enter a proxy host and port from 1 to 65535.", L"WinSCP", MB_OK | MB_ICONINFORMATION); return TRUE;
            }
            const auto user = Utf8(Text(dialog, IDC_WINSCP_USER));
            data->options.fingerprint = Utf8(Text(dialog, IDC_WINSCP_PIN));
            data->options.method = static_cast<ProxyMethod>(method); data->options.host = host; data->options.port = valid && port ? port : 8080;
            data->options.user = user; data->options.dns = static_cast<ProxyDns>(dns);
            data->options.command = command;
            data->options.privateKeyFile = Utf8(Text(dialog, IDC_WINSCP_KEYFILE));
            data->options.useAgent = IsDlgButtonChecked(dialog, IDC_WINSCP_AGENT) == BST_CHECKED;
            data->options.proxyLocalhost = IsDlgButtonChecked(dialog, IDC_WINSCP_LOCALHOST) == BST_CHECKED;
            data->keep = IsDlgButtonChecked(dialog, IDC_WINSCP_KEEPSECRET) == BST_CHECKED;
            if (data->allowPassword && !data->keep) {
                auto password = Text(dialog, IDC_WINSCP_PASSWORD); Scrub<std::wstring> wipe{password};
                auto bytes = Utf8(password); Scrub<std::string> wipeBytes{bytes}; data->password = Secret(bytes);
            }
            if (method != 4) data->upstream = {};
            ConnectionOptions validate; validate.proxy = data->options; validate.upstreamProxy = data->upstream;
            SavedSite site; site.connection = validate; site.name = "validate"; EncodeSites({site});
            EndDialog(dialog, IDOK); return TRUE;
        }
    } catch (const std::invalid_argument& error) { MessageBoxW(dialog, Wide(error.what()).c_str(), L"WinSCP", MB_OK | MB_ICONINFORMATION); return TRUE; }
    catch (...) { if (data) data->error = std::current_exception(); EndDialog(dialog, IDCANCEL); }
    return FALSE;
}
struct AdvancedData { ConnectionOptions options; std::exception_ptr error; HINSTANCE module = nullptr; };
INT_PTR CALLBACK AdvancedProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp)
{
    if (WinScpDialogHelp(dialog, message, HelpTopic::Connection)) return TRUE;
    auto* data = reinterpret_cast<AdvancedData*>(GetWindowLongPtrW(dialog, DWLP_USER));
    try {
        if (message == WM_INITDIALOG) {
            data = reinterpret_cast<AdvancedData*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp);
            const auto timeout = data->options.timeout.count();
            SetDlgItemTextW(dialog, IDC_WINSCP_TIMEOUT, std::to_wstring(timeout / 1000 + (timeout % 1000 != 0)).c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_KEEPALIVE, std::to_wstring(data->options.keepAliveSeconds).c_str());
            CheckDlgButton(dialog, IDC_WINSCP_COMPRESSION, data->options.compression ? BST_CHECKED : BST_UNCHECKED);
            for (const auto* value : {L"Automatic", L"IPv4", L"IPv6"})
                SendDlgItemMessageW(dialog, IDC_WINSCP_ADDRESS, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(value));
            SendDlgItemMessageW(dialog, IDC_WINSCP_ADDRESS, CB_SETCURSEL, static_cast<unsigned>(data->options.addressFamily), 0);
            for (unsigned version = 0; version <= 5; ++version) {
                const auto text = std::to_wstring(version);
                SendDlgItemMessageW(dialog, IDC_WINSCP_VERSION, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
            }
            SendDlgItemMessageW(dialog, IDC_WINSCP_VERSION, CB_SETCURSEL, data->options.sftp.maximumVersion, 0);
            CheckDlgButton(dialog, IDC_WINSCP_SIGNEDTIMES, data->options.sftp.signedLegacyTimes ? BST_CHECKED : BST_UNCHECKED);
            for (const auto* value : {L"Automatic", L"Standard", L"OpenSSH"})
                SendDlgItemMessageW(dialog, IDC_WINSCP_LINKORDER, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(value));
            SendDlgItemMessageW(dialog, IDC_WINSCP_LINKORDER, CB_SETCURSEL, static_cast<unsigned>(data->options.sftp.symlinkOrder), 0);
            for (const auto* value : {L"UTF-8", L"System", L"CP1252", L"ISO-8859-1"})
                SendDlgItemMessageW(dialog, IDC_WINSCP_ENCODING, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(value));
            SetDlgItemTextW(dialog, IDC_WINSCP_ENCODING, Wide(data->options.sftp.filenameEncoding).c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_SERVERCOMMAND, Wide(data->options.sftpServerCommand).c_str());
            return TRUE;
        }
        if (message == WM_COMMAND && data) {
            if (LOWORD(wp) == IDC_WINSCP_ROUTE) { ProxyConnectionDialog(data->module, dialog, data->options.proxy, nullptr, nullptr, false, &data->options.upstreamProxy); return TRUE; }
            if (LOWORD(wp) == IDOK) {
                BOOL timeoutValid = FALSE, keepAliveValid = FALSE;
                const auto timeout = GetDlgItemInt(dialog, IDC_WINSCP_TIMEOUT, &timeoutValid, FALSE);
                const auto keepAlive = GetDlgItemInt(dialog, IDC_WINSCP_KEEPALIVE, &keepAliveValid, FALSE);
                const auto family = SendDlgItemMessageW(dialog, IDC_WINSCP_ADDRESS, CB_GETCURSEL, 0, 0);
                const auto version = SendDlgItemMessageW(dialog, IDC_WINSCP_VERSION, CB_GETCURSEL, 0, 0);
                const auto links = SendDlgItemMessageW(dialog, IDC_WINSCP_LINKORDER, CB_GETCURSEL, 0, 0);
                if (!timeoutValid || timeout == 0 || timeout > 3600 || !keepAliveValid || keepAlive > 86400 || family < 0 || family > 2) {
                    MessageBoxW(dialog, L"Enter a timeout from 1 to 3600 seconds and a keepalive interval from 0 to 86400 seconds.",
                        L"WinSCP", MB_OK | MB_ICONINFORMATION); return TRUE;
                }
                data->options.timeout = std::chrono::seconds(timeout); data->options.keepAliveSeconds = keepAlive;
                data->options.compression = IsDlgButtonChecked(dialog, IDC_WINSCP_COMPRESSION) == BST_CHECKED;
                data->options.addressFamily = static_cast<AddressFamily>(family);
                if (version < 0 || version > 5 || links < 0 || links > 2) return TRUE;
                data->options.sftp.maximumVersion = static_cast<unsigned>(version);
                data->options.sftp.signedLegacyTimes = IsDlgButtonChecked(dialog, IDC_WINSCP_SIGNEDTIMES) == BST_CHECKED;
                data->options.sftp.symlinkOrder = static_cast<SymlinkOrder>(links);
                const auto encoding = Utf8(Text(dialog, IDC_WINSCP_ENCODING));
                try { CreateSftpPathCodec(encoding); }
                catch (const std::invalid_argument&) {
                    MessageBoxW(dialog, L"Enter a supported filename encoding such as UTF-8, System or CP1252.", L"WinSCP", MB_OK | MB_ICONINFORMATION);
                    return TRUE;
                }
                data->options.sftp.filenameEncoding = encoding;
                data->options.sftpServerCommand = Utf8(Text(dialog, IDC_WINSCP_SERVERCOMMAND));
                EndDialog(dialog, IDOK); return TRUE;
            }
            if (LOWORD(wp) == IDCANCEL) { EndDialog(dialog, IDCANCEL); return TRUE; }
        }
    } catch (...) { if (data) data->error = std::current_exception(); EndDialog(dialog, IDCANCEL); }
    return FALSE;
}
struct ConnectData
{
    HINSTANCE module;
    ConnectionOptions* options;
    Secret* password;
    LoginSelection* selection;
    std::vector<SavedSite>* sites;
    bool loading = true;
    std::exception_ptr error;
    std::vector<std::size_t> siteRows;
};
int ChosenSite(HWND dialog, const ConnectData& data)
{
    const auto index = static_cast<int>(SendDlgItemMessageW(dialog, IDC_WINSCP_SITE, CB_GETCURSEL, 0, 0));
    return data.sites && index >= 0 && static_cast<std::size_t>(index) < data.siteRows.size() ? static_cast<int>(data.siteRows[static_cast<std::size_t>(index)]) : -1;
}
void SiteRows(HWND dialog, ConnectData& data) {
    data.siteRows.clear(); SendDlgItemMessageW(dialog, IDC_WINSCP_SITE, CB_RESETCONTENT, 0, 0);
    if (data.sites) for (std::size_t i = 0; i < data.sites->size(); ++i) if (data.sites->at(i).kind == SiteKind::Site) {
        SendDlgItemMessageW(dialog, IDC_WINSCP_SITE, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Wide(data.sites->at(i).name).c_str()));
        data.siteRows.push_back(i);
    }
}
void ConnectionControls(HWND dialog, ConnectData& data)
{
    data.loading = true;
    SetDlgItemTextW(dialog, IDC_WINSCP_HOST, Wide(data.options->host).c_str());
    SetDlgItemTextW(dialog, IDC_WINSCP_PORT, std::to_wstring(data.options->port).c_str());
    SetDlgItemTextW(dialog, IDC_WINSCP_USER, Wide(data.options->user).c_str());
    SetDlgItemTextW(dialog, IDC_WINSCP_KEYFILE, Wide(data.options->privateKeyFile).c_str());
    SetDlgItemTextW(dialog, IDC_WINSCP_REMOTE, data.selection ? Wide(data.selection->remoteDirectory).c_str() : L"");
    CheckDlgButton(dialog, IDC_WINSCP_AGENT, data.options->useAgent ? BST_CHECKED : BST_UNCHECKED);
    data.loading = false;
}
INT_PTR CALLBACK ConnectProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp)
{
    if (WinScpDialogHelp(dialog, message, HelpTopic::Connection)) return TRUE;
    auto* data = reinterpret_cast<ConnectData*>(GetWindowLongPtrW(dialog, DWLP_USER));
    try {
        if (message == WM_INITDIALOG) {
            data = reinterpret_cast<ConnectData*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp);
            ConnectionControls(dialog, *data);
            SiteRows(dialog, *data);
            for (const auto id : {IDC_WINSCP_SAVESITE, IDC_WINSCP_SAVEPASSWORD, IDC_WINSCP_SITE, IDC_WINSCP_REMOTE})
                EnableWindow(GetDlgItem(dialog, id), data->selection != nullptr);
            EnableWindow(GetDlgItem(dialog, IDC_WINSCP_DELETESITE), FALSE);
            EnableWindow(GetDlgItem(dialog, IDC_WINSCP_USESTORED), FALSE);
            return TRUE;
        }
        if (message == WM_COMMAND && data) {
            const auto id = LOWORD(wp), notification = HIWORD(wp);
            if (id == IDC_WINSCP_ADVANCED) {
                AdvancedData advanced{*data->options, {}, data->module};
                const auto result = SalDialogBoxParam(data->module,
                    IDD_WINSCP_ADVANCED, dialog, AdvancedProcedure, reinterpret_cast<LPARAM>(&advanced));
                if (advanced.error) std::rethrow_exception(advanced.error);
                if (result == IDOK) *data->options = std::move(advanced.options);
                return TRUE;
            }
            if (id == IDC_WINSCP_SITE && notification == CBN_SELCHANGE) {
                const int index = ChosenSite(dialog, *data);
                if (index >= 0) {
                    const auto& site = data->sites->at(static_cast<std::size_t>(index));
                    *data->options = site.connection;
                    if (data->selection) data->selection->remoteDirectory = site.remoteDirectory;
                    if (data->selection) data->selection->localDirectory = site.localDirectory;
                    ConnectionControls(dialog, *data);
                    SetDlgItemTextW(dialog, IDC_WINSCP_PASSWORD, L"");
                    const auto stored = !site.passwordEnvelope.empty();
                    EnableWindow(GetDlgItem(dialog, IDC_WINSCP_USESTORED), stored);
                    CheckDlgButton(dialog, IDC_WINSCP_USESTORED, stored ? BST_CHECKED : BST_UNCHECKED);
                    CheckDlgButton(dialog, IDC_WINSCP_SAVEPASSWORD, stored ? BST_CHECKED : BST_UNCHECKED);
                    CheckDlgButton(dialog, IDC_WINSCP_SAVESITE, BST_UNCHECKED);
                    EnableWindow(GetDlgItem(dialog, IDC_WINSCP_DELETESITE), TRUE);
                }
                return TRUE;
            }
            if (id == IDC_WINSCP_SITE && notification == CBN_EDITCHANGE) {
                CheckDlgButton(dialog, IDC_WINSCP_USESTORED, BST_UNCHECKED);
                EnableWindow(GetDlgItem(dialog, IDC_WINSCP_USESTORED), FALSE);
                EnableWindow(GetDlgItem(dialog, IDC_WINSCP_DELETESITE), FALSE);
            }
            if (!data->loading && notification == EN_CHANGE &&
                (id == IDC_WINSCP_HOST || id == IDC_WINSCP_PORT || id == IDC_WINSCP_USER || id == IDC_WINSCP_PASSWORD)) {
                CheckDlgButton(dialog, IDC_WINSCP_USESTORED, BST_UNCHECKED);
                if (id == IDC_WINSCP_HOST || id == IDC_WINSCP_PORT) data->options->fingerprint.clear();
            }
            if (id == IDC_WINSCP_DELETESITE) {
                const int index = ChosenSite(dialog, *data);
                if (index >= 0 && MessageBoxW(dialog, L"Delete this saved session?", L"WinSCP", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES) {
                    data->sites->erase(data->sites->begin() + index);
                    SiteRows(dialog, *data);
                    SendDlgItemMessageW(dialog, IDC_WINSCP_SITE, CB_SETCURSEL, -1, 0);
                    SetDlgItemTextW(dialog, IDC_WINSCP_SITE, L"");
                    CheckDlgButton(dialog, IDC_WINSCP_USESTORED, BST_UNCHECKED);
                    EnableWindow(GetDlgItem(dialog, IDC_WINSCP_USESTORED), FALSE);
                    EnableWindow(GetDlgItem(dialog, IDC_WINSCP_DELETESITE), FALSE);
                }
                return TRUE;
            }
        }
        if (message == WM_COMMAND && LOWORD(wp) == IDOK && data) {
            auto options = *data->options;
            options.host = Utf8(Text(dialog, IDC_WINSCP_HOST)); options.user = Utf8(Text(dialog, IDC_WINSCP_USER));
            BOOL valid = FALSE;
            options.port = GetDlgItemInt(dialog, IDC_WINSCP_PORT, &valid, FALSE);
            if (!valid || options.port == 0 || options.port > 65535) return TRUE;
            options.privateKeyFile = Utf8(Text(dialog, IDC_WINSCP_KEYFILE));
            options.useAgent = IsDlgButtonChecked(dialog, IDC_WINSCP_AGENT) == BST_CHECKED;
            CanonicalSessionPath(options, "");
            if (options.host.empty() || options.user.empty()) return TRUE;
            const int index = ChosenSite(dialog, *data);
            if (index >= 0 && !SftpAvailable(data->sites->at(static_cast<std::size_t>(index)).protocol)) {
                MessageBoxW(dialog, L"This saved profile uses an unavailable protocol. Its settings have not been changed.", L"WinSCP", MB_OK | MB_ICONINFORMATION); return TRUE;
            }
            if (data->selection) {
                LoginSelection selection;
                selection.localDirectory = data->selection->localDirectory;
                selection.name = Utf8(Text(dialog, IDC_WINSCP_SITE));
                selection.remoteDirectory = Utf8(Text(dialog, IDC_WINSCP_REMOTE));
                selection.save = IsDlgButtonChecked(dialog, IDC_WINSCP_SAVESITE) == BST_CHECKED;
                selection.savePassword = IsDlgButtonChecked(dialog, IDC_WINSCP_SAVEPASSWORD) == BST_CHECKED;
                selection.useStoredPassword = IsDlgButtonChecked(dialog, IDC_WINSCP_USESTORED) == BST_CHECKED;
                if (selection.save && selection.name.empty()) {
                    MessageBoxW(dialog, L"Enter a session name before saving the session.", L"WinSCP", MB_OK | MB_ICONINFORMATION); return TRUE;
                }
                if (index >= 0) selection.storedSite = data->sites->at(static_cast<std::size_t>(index)).name;
                *data->selection = std::move(selection);
            }
            auto widePassword = Text(dialog, IDC_WINSCP_PASSWORD);
            Scrub<std::wstring> wipeWide{widePassword};
            auto password = Utf8(widePassword); Scrub<std::string> wipePassword{password};
            *data->password = Secret(password);
            *data->options = std::move(options); SetDlgItemTextW(dialog, IDC_WINSCP_PASSWORD, L""); EndDialog(dialog, IDOK); return TRUE;
        }
        if (message == WM_COMMAND && LOWORD(wp) == IDCANCEL) { SetDlgItemTextW(dialog, IDC_WINSCP_PASSWORD, L""); EndDialog(dialog, IDCANCEL); return TRUE; }
    } catch (...) { if (data) data->error = std::current_exception(); EndDialog(dialog, IDCANCEL); }
    return FALSE;
}
struct AuthData { const AuthenticationPrompt* question; std::vector<std::string>* answers; std::size_t field; std::exception_ptr error; };
INT_PTR CALLBACK AuthProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp)
{
    if (WinScpDialogHelp(dialog, message, HelpTopic::Connection)) return TRUE;
    auto* data = reinterpret_cast<AuthData*>(GetWindowLongPtrW(dialog, DWLP_USER));
    try {
        if (message == WM_INITDIALOG) {
            data = reinterpret_cast<AuthData*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp);
            auto instruction = data->question->instruction;
            if (!data->question->host.empty()) instruction = (data->question->scope == AuthenticationScope::UpstreamProxy ? "Proxy before SSH jump: " : data->question->proxy ? "Proxy / tunnel: " : "Destination: ") + data->question->host + ':' + std::to_string(data->question->port) + "\r\n\r\n" + instruction;
            SetDlgItemTextW(dialog, IDC_WINSCP_DESCRIPTION, Wide(instruction).c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_PROMPT, Wide(data->question->fields[data->field].text).c_str());
            SendDlgItemMessageW(dialog, IDC_WINSCP_ANSWER, EM_SETPASSWORDCHAR, data->question->fields[data->field].echo ? 0 : L'\x25cf', 0);
            return TRUE;
        }
        if (message == WM_COMMAND && LOWORD(wp) == IDOK && data) {
            auto wide = Text(dialog, IDC_WINSCP_ANSWER); Scrub<std::wstring> wipeWide{wide};
            auto answer = Utf8(wide); Scrub<std::string> wipeAnswer{answer}; data->answers->push_back(answer);
            SetDlgItemTextW(dialog, IDC_WINSCP_ANSWER, L""); EndDialog(dialog, IDOK); return TRUE;
        }
        if (message == WM_COMMAND && LOWORD(wp) == IDCANCEL) { SetDlgItemTextW(dialog, IDC_WINSCP_ANSWER, L""); EndDialog(dialog, IDCANCEL); return TRUE; }
    } catch (...) { if (data) data->error = std::current_exception(); EndDialog(dialog, IDCANCEL); }
    return FALSE;
}
struct HostData { const HostKeyQuestion* question; HostKeyState state; std::string previous; bool allowSave; };
INT_PTR CALLBACK HostProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp)
{
    if (WinScpDialogHelp(dialog, message, HelpTopic::Trust)) return TRUE;
    if (message == WM_INITDIALOG) {
        const auto* data = reinterpret_cast<const HostData*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp);
        const auto* question = data->question;
        try {
            auto text = Wide(question->host + ":" + std::to_string(question->port) + "\r\n\r\n" + question->fingerprint);
            if (!data->previous.empty()) text += L"\r\n\r\nPrevious: " + Wide(data->previous);
            if (data->state == HostKeyState::Changed) {
                SetWindowTextW(dialog, L"WinSCP - SSH Host Key Changed");
                SetDlgItemTextW(dialog, IDC_WINSCP_HOSTKEYNOTICE, L"WARNING: The server's identity has changed. Reject unless its owner independently confirms this new fingerprint.");
            } else if (data->state == HostKeyState::Revoked) {
                SetDlgItemTextW(dialog, IDC_WINSCP_HOSTKEYNOTICE, L"This server key was revoked. The connection cannot be accepted.");
                EnableWindow(GetDlgItem(dialog, IDC_WINSCP_ACCEPTONCE), FALSE);
            }
            EnableWindow(GetDlgItem(dialog, IDC_WINSCP_ACCEPTSAVE), data->allowSave && data->state != HostKeyState::Revoked);
            SetDlgItemTextW(dialog, IDC_WINSCP_DESCRIPTION, text.c_str());
        } catch (...) { EndDialog(dialog, IDCANCEL); }
        return TRUE;
    }
    if (message == WM_COMMAND) {
        const auto* data = reinterpret_cast<HostData*>(GetWindowLongPtrW(dialog, DWLP_USER));
        const int id = LOWORD(wp);
        if (id == IDCANCEL || (data && data->state != HostKeyState::Revoked &&
            (id == IDC_WINSCP_ACCEPTONCE || (id == IDC_WINSCP_ACCEPTSAVE && data->allowSave)))) {
            EndDialog(dialog, id); return TRUE;
        }
    }
    return FALSE;
}
INT_PTR CALLBACK DetachProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM)
{
    if (WinScpDialogHelp(dialog, message, HelpTopic::Connection)) return TRUE;
    if (message == WM_COMMAND && (LOWORD(wp) == IDC_WINSCP_DISCONNECT || LOWORD(wp) == IDC_WINSCP_KEEP || LOWORD(wp) == IDCANCEL))
        { EndDialog(dialog, LOWORD(wp)); return TRUE; }
    return message == WM_INITDIALOG;
}
struct LogData { SessionLog* log; const std::function<void(const LogOptions&)>* apply; std::exception_ptr error; };
void LogControls(HWND dialog) {
    const bool enabled = IsDlgButtonChecked(dialog, IDC_WINSCP_LOGENABLED) == BST_CHECKED;
    for (const auto id : {IDC_WINSCP_LOGDIRECTORY, IDC_WINSCP_LOGDIRECTORYLABEL, IDC_WINSCP_LOGSIZE, IDC_WINSCP_LOGSIZELABEL}) EnableWindow(GetDlgItem(dialog, id), enabled);
}
void RefreshLog(HWND dialog, const LogData& data) {
    const auto snapshot = data.log->Snapshot();
    auto text = Wide(snapshot.text); if (text.size() > 32768) text.erase(0, text.size() - 32768);
    if (Text(dialog, IDC_WINSCP_SUMMARY) != text) SetDlgItemTextW(dialog, IDC_WINSCP_SUMMARY, text.c_str());
    SetDlgItemTextW(dialog, IDC_WINSCP_LOGERROR, Wide(snapshot.error).c_str());
}
INT_PTR CALLBACK LogProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp) {
    if (WinScpDialogHelp(dialog, message, HelpTopic::Diagnostics)) return TRUE;
    auto* data = reinterpret_cast<LogData*>(GetWindowLongPtrW(dialog, DWLP_USER));
    try {
        if (message == WM_INITDIALOG) {
            data = reinterpret_cast<LogData*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp);
            const auto options = data->log->Options();
            CheckDlgButton(dialog, IDC_WINSCP_LOGENABLED, options.enabled ? BST_CHECKED : BST_UNCHECKED);
            SetDlgItemTextW(dialog, IDC_WINSCP_LOGDIRECTORY, Wide(options.directory.u8string()).c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_LOGSIZE, std::to_wstring(options.maxBytes / 1024).c_str());
            LogControls(dialog); RefreshLog(dialog, *data); SetTimer(dialog, 1, 1000, nullptr); return TRUE;
        }
        if (message == WM_TIMER && data) { RefreshLog(dialog, *data); return TRUE; }
        if (message == WM_DESTROY) { KillTimer(dialog, 1); return TRUE; }
        if (message == WM_COMMAND && data) {
            if (LOWORD(wp) == IDCANCEL) { EndDialog(dialog, IDCANCEL); return TRUE; }
            if (LOWORD(wp) == IDC_WINSCP_LOGENABLED) { LogControls(dialog); return TRUE; }
            if (LOWORD(wp) == IDC_WINSCP_LOGCLEAR) { data->log->Clear(); RefreshLog(dialog, *data); return TRUE; }
            if (LOWORD(wp) == IDC_WINSCP_LOGAPPLY) {
                try {
                    LogOptions staged; staged.enabled = IsDlgButtonChecked(dialog, IDC_WINSCP_LOGENABLED) == BST_CHECKED;
                    staged.directory = std::filesystem::u8path(Utf8(Text(dialog, IDC_WINSCP_LOGDIRECTORY)));
                    BOOL valid = FALSE; const auto size = GetDlgItemInt(dialog, IDC_WINSCP_LOGSIZE, &valid, FALSE);
                    if (!valid || size < 1 || size > 16384) throw std::invalid_argument("Choose a diagnostic file size between 1 and 16384 KiB");
                    staged.maxBytes = std::uint64_t(size) * 1024; (*data->apply)(staged); RefreshLog(dialog, *data);
                } catch (const std::exception& error) { MessageBoxW(dialog, Wide(error.what()).c_str(), L"WinSCP - Session Log", MB_OK | MB_ICONEXCLAMATION); }
                return TRUE;
            }
        }
    } catch (...) { if (data) data->error = std::current_exception(); EndDialog(dialog, IDCANCEL); }
    return FALSE;
}
struct CopyNamesData { CopyNameOptions value; std::exception_ptr error; };
INT_PTR CALLBACK CopyNamesProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp)
{
    if (WinScpDialogHelp(dialog, message, HelpTopic::Transfers)) return TRUE;
    auto* data = reinterpret_cast<CopyNamesData*>(GetWindowLongPtrW(dialog, DWLP_USER));
    try {
        if (message == WM_INITDIALOG) {
            data = reinterpret_cast<CopyNamesData*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp);
            for (const auto* label : {L"No change", L"Uppercase", L"Lowercase", L"First letter uppercase", L"Lowercase short uppercase names"})
                SendDlgItemMessageW(dialog, IDC_WINSCP_NAMECASE, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
            SendDlgItemMessageW(dialog, IDC_WINSCP_NAMECASE, CB_SETCURSEL, static_cast<unsigned>(data->value.nameCase), 0);
            for (const auto* label : {L"Encode as %XX (reversible)", L"Replace with underscore", L"Leave unchanged"})
                SendDlgItemMessageW(dialog, IDC_WINSCP_INVALIDNAME, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
            SendDlgItemMessageW(dialog, IDC_WINSCP_INVALIDNAME, CB_SETCURSEL, static_cast<unsigned>(data->value.invalid), 0);
            CheckDlgButton(dialog, IDC_WINSCP_WINDOWSNAMES, data->value.windowsLocal ? BST_CHECKED : BST_UNCHECKED); return TRUE;
        }
        if (message == WM_COMMAND && data) {
            if (LOWORD(wp) == IDCANCEL) { EndDialog(dialog, IDCANCEL); return TRUE; }
            if (LOWORD(wp) == IDOK) {
                const auto mode = SendDlgItemMessageW(dialog, IDC_WINSCP_NAMECASE, CB_GETCURSEL, 0, 0);
                const auto policy = SendDlgItemMessageW(dialog, IDC_WINSCP_INVALIDNAME, CB_GETCURSEL, 0, 0);
                if (mode < 0 || mode > 4 || policy < 0 || policy > 2) return TRUE;
                data->value.nameCase = static_cast<CopyNameCase>(mode); data->value.invalid = static_cast<InvalidNamePolicy>(policy);
                data->value.windowsLocal = IsDlgButtonChecked(dialog, IDC_WINSCP_WINDOWSNAMES) == BST_CHECKED; data->value.replacement = '_';
                EndDialog(dialog, IDOK); return TRUE;
            }
        }
    } catch (...) { if (data) data->error = std::current_exception(); EndDialog(dialog, IDCANCEL); }
    return FALSE;
}
struct CopyAttributesData { CopyParam value; std::exception_ptr error; };
void EnableCopyRights(HWND dialog) {
    const bool enabled = IsDlgButtonChecked(dialog, IDC_WINSCP_COPYRIGHTS) == BST_CHECKED;
    for (const auto id : {IDC_WINSCP_COPYRIGHTSVALUE, IDC_WINSCP_COPYRIGHTSLABEL, IDC_WINSCP_COPYDIRECTORYX}) EnableWindow(GetDlgItem(dialog, id), enabled);
}
INT_PTR CALLBACK CopyAttributesProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp)
{
    if (WinScpDialogHelp(dialog, message, HelpTopic::Transfers)) return TRUE;
    auto* data = reinterpret_cast<CopyAttributesData*>(GetWindowLongPtrW(dialog, DWLP_USER));
    try {
        if (message == WM_INITDIALOG) {
            data = reinterpret_cast<CopyAttributesData*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp);
            const auto& value = data->value;
            for (const auto& pair : {std::pair{IDC_WINSCP_COPYREADONLY, value.preserveReadOnly}, {IDC_WINSCP_COPYRIGHTS, value.preserveRights},
                {IDC_WINSCP_COPYDIRECTORYX, value.addExecuteDirectories}, {IDC_WINSCP_COPYIGNOREPERMS, value.ignorePermissionErrors},
                {IDC_WINSCP_COPYCALCULATESIZE, value.calculateSize}, {IDC_WINSCP_COPYCLEARARCHIVE, value.clearArchive}})
                CheckDlgButton(dialog, pair.first, pair.second ? BST_CHECKED : BST_UNCHECKED);
            std::wostringstream rights; rights << std::oct << value.remotePermissions; SetDlgItemTextW(dialog, IDC_WINSCP_COPYRIGHTSVALUE, rights.str().c_str());
#ifndef _WIN32
            EnableWindow(GetDlgItem(dialog, IDC_WINSCP_COPYCLEARARCHIVE), FALSE);
#endif
            EnableCopyRights(dialog); return TRUE;
        }
        if (message == WM_COMMAND && data) {
            if (LOWORD(wp) == IDC_WINSCP_COPYRIGHTS) { EnableCopyRights(dialog); return TRUE; }
            if (LOWORD(wp) == IDCANCEL) { EndDialog(dialog, IDCANCEL); return TRUE; }
            if (LOWORD(wp) == IDOK) {
                auto checked = [&](int id) { return IsDlgButtonChecked(dialog, id) == BST_CHECKED; };
                const auto text = Text(dialog, IDC_WINSCP_COPYRIGHTSVALUE);
                if (text.empty() || text.size() > 4 || text.find_first_not_of(L"01234567") != text.npos) {
                    MessageBoxW(dialog, L"Enter up to four octal digits (0 to 7) for upload rights.", L"WinSCP - Transfer Attributes", MB_OK | MB_ICONINFORMATION); return TRUE;
                }
                data->value.remotePermissions = std::stoul(text, nullptr, 8);
                data->value.preserveReadOnly = checked(IDC_WINSCP_COPYREADONLY); data->value.preserveRights = checked(IDC_WINSCP_COPYRIGHTS);
                data->value.addExecuteDirectories = checked(IDC_WINSCP_COPYDIRECTORYX); data->value.ignorePermissionErrors = checked(IDC_WINSCP_COPYIGNOREPERMS);
                data->value.calculateSize = checked(IDC_WINSCP_COPYCALCULATESIZE);
#ifdef _WIN32
                data->value.clearArchive = checked(IDC_WINSCP_COPYCLEARARCHIVE);
#else
                data->value.clearArchive = false;
#endif
                EndDialog(dialog, IDOK); return TRUE;
            }
        }
    } catch (...) { if (data) data->error = std::current_exception(); EndDialog(dialog, IDCANCEL); }
    return FALSE;
}
struct TransferData { TransferDialogOptions* options; std::exception_ptr error; HINSTANCE module = nullptr; };
INT_PTR CALLBACK TransferProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp)
{
    if (WinScpDialogHelp(dialog, message, HelpTopic::Transfers)) return TRUE;
    auto* data = reinterpret_cast<TransferData*>(GetWindowLongPtrW(dialog, DWLP_USER));
    try {
        if (message == WM_INITDIALOG) {
            data = reinterpret_cast<TransferData*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp);
            SetDlgItemTextW(dialog, IDC_WINSCP_TARGET, data->options->target.c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_MASKS, data->options->masks.c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_TEXTMASKS, data->options->textMasks.c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_SPEED, std::to_wstring(data->options->speedKiB).c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_NAMEMASK, data->options->nameMask.c_str());
            for (const auto* label : {L"Ask", L"Overwrite", L"Skip", L"Resume (binary only)", L"Append", L"Overwrite if source is newer", L"Overwrite if sizes differ"})
                SendDlgItemMessageW(dialog, IDC_WINSCP_CONFLICT, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
            SendDlgItemMessageW(dialog, IDC_WINSCP_CONFLICT, CB_SETCURSEL, data->options->conflictPolicy, 0);
            for (const auto* label : {L"On", L"Smart (large files)", L"Off"})
                SendDlgItemMessageW(dialog, IDC_WINSCP_RESUMESUPPORT, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
            SendDlgItemMessageW(dialog, IDC_WINSCP_RESUMESUPPORT, CB_SETCURSEL, static_cast<unsigned>(data->options->resumeSupport), 0);
            SetDlgItemTextW(dialog, IDC_WINSCP_RESUMETHRESHOLD, std::to_wstring(data->options->resumeThresholdKiB).c_str());
            if (data->options->move) {
                SetWindowTextW(dialog, L"WinSCP - Move Files");
                SetDlgItemTextW(dialog, IDC_WINSCP_TARGETLABEL, L"Move selected files and directories t&o:");
                SetDlgItemTextW(dialog, IDOK, L"&Move");
            }
            CheckDlgButton(dialog, IDC_WINSCP_TEXTMODE, data->options->textMode ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(dialog, IDC_WINSCP_PRESERVETIME, data->options->preserveTime ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(dialog, IDC_WINSCP_BACKGROUND, data->options->background ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(dialog, IDC_WINSCP_STARTPAUSED, data->options->initiallyPaused ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(dialog, IDC_WINSCP_AUTOTEXT, data->options->automaticText ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(dialog, IDC_WINSCP_COPYDEFAULTS, data->options->rememberDefaults ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(dialog, IDC_WINSCP_REMOVEBOM, data->options->removeBom ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(dialog, IDC_WINSCP_REMOVECTRLZ, data->options->removeCtrlZ ? BST_CHECKED : BST_UNCHECKED);
            EnableWindow(GetDlgItem(dialog, IDC_WINSCP_TEXTMODE), !data->options->automaticText);
            for (const auto id : {IDC_WINSCP_LOCALEOL, IDC_WINSCP_REMOTEEOL}) {
                for (const auto* label : {L"LF", L"CRLF", L"CR"}) SendDlgItemMessageW(dialog, id, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
                auto eol = id == IDC_WINSCP_LOCALEOL ? data->options->localEol : data->options->remoteEol;
                if (eol.empty()) {
#ifdef _WIN32
                    eol = "\r\n";
#else
                    eol = "\n";
#endif
                }
                SendDlgItemMessageW(dialog, id, CB_SETCURSEL, eol == "\r\n" ? 1 : eol == "\r" ? 2 : 0, 0);
            }
            EnableWindow(GetDlgItem(dialog, IDC_WINSCP_STARTPAUSED), data->options->background);
            SendDlgItemMessageW(dialog, IDC_WINSCP_TARGET, EM_SETSEL, 0, -1);
            return TRUE;
        }
        if (message == WM_COMMAND && LOWORD(wp) == IDC_WINSCP_BACKGROUND && data) {
            const auto background = IsDlgButtonChecked(dialog, IDC_WINSCP_BACKGROUND) == BST_CHECKED;
            EnableWindow(GetDlgItem(dialog, IDC_WINSCP_STARTPAUSED), background); return TRUE;
        }
        if (message == WM_COMMAND && LOWORD(wp) == IDC_WINSCP_COPYNAMES && data) {
            FileNameSettingsDialog(data->module, dialog, data->options->names); return TRUE;
        }
        if (message == WM_COMMAND && LOWORD(wp) == IDC_WINSCP_COPYATTRIBUTES && data) {
            TransferAttributesDialog(data->module, dialog, data->options->attributes); return TRUE;
        }
        if (message == WM_COMMAND && LOWORD(wp) == IDC_WINSCP_AUTOTEXT && data) {
            EnableWindow(GetDlgItem(dialog, IDC_WINSCP_TEXTMODE), IsDlgButtonChecked(dialog, IDC_WINSCP_AUTOTEXT) != BST_CHECKED); return TRUE;
        }
        if (message == WM_COMMAND && LOWORD(wp) == IDOK && data) {
            try {
                auto options = *data->options; options.target = Text(dialog, IDC_WINSCP_TARGET);
                if (options.target.empty()) return TRUE;
                options.masks = Text(dialog, IDC_WINSCP_MASKS); options.textMasks = Text(dialog, IDC_WINSCP_TEXTMASKS);
                options.nameMask = Text(dialog, IDC_WINSCP_NAMEMASK);
                const auto policy = SendDlgItemMessageW(dialog, IDC_WINSCP_CONFLICT, CB_GETCURSEL, 0, 0);
                if (policy < 0 || policy > 6) throw std::invalid_argument("Choose an existing-file policy");
                options.conflictPolicy = static_cast<unsigned>(policy);
                const auto resume = SendDlgItemMessageW(dialog, IDC_WINSCP_RESUMESUPPORT, CB_GETCURSEL, 0, 0);
                BOOL validThreshold = FALSE; options.resumeThresholdKiB = GetDlgItemInt(dialog, IDC_WINSCP_RESUMETHRESHOLD, &validThreshold, FALSE);
                if (resume < 0 || resume > 2 || !validThreshold) throw std::invalid_argument("Choose a recovery policy and a valid threshold in KiB");
                options.resumeSupport = static_cast<ResumeSupport>(resume);
                FileMasks validateMasks(Utf8(options.masks)); FileMasks validateText(Utf8(options.textMasks));
                auto checked = [&](int id) { return IsDlgButtonChecked(dialog, id) == BST_CHECKED; };
                options.textMode = checked(IDC_WINSCP_TEXTMODE); options.automaticText = checked(IDC_WINSCP_AUTOTEXT);
                options.preserveTime = checked(IDC_WINSCP_PRESERVETIME); options.background = checked(IDC_WINSCP_BACKGROUND);
                options.initiallyPaused = options.background && checked(IDC_WINSCP_STARTPAUSED);
                options.rememberDefaults = checked(IDC_WINSCP_COPYDEFAULTS);
                options.removeBom = checked(IDC_WINSCP_REMOVEBOM); options.removeCtrlZ = checked(IDC_WINSCP_REMOVECTRLZ);
                BOOL validSpeed = FALSE;
                options.speedKiB = GetDlgItemInt(dialog, IDC_WINSCP_SPEED, &validSpeed, FALSE);
                if (!validSpeed || options.speedKiB > 1048576) throw std::invalid_argument("Enter a speed limit between 0 and 1048576 KiB/s");
                auto eol = [&](int id) {
                    const auto index = SendDlgItemMessageW(dialog, id, CB_GETCURSEL, 0, 0);
                    if (index < 0 || index > 2) throw std::invalid_argument("Choose local and remote line endings");
                    return index == 1 ? "\r\n" : index == 2 ? "\r" : "\n";
                };
                options.localEol = eol(IDC_WINSCP_LOCALEOL); options.remoteEol = eol(IDC_WINSCP_REMOTEEOL);
                *data->options = std::move(options); EndDialog(dialog, IDOK); return TRUE;
            } catch (const std::invalid_argument& failure) {
                MessageBoxW(dialog, Wide(failure.what()).c_str(), L"WinSCP - Transfer Settings", MB_OK | MB_ICONINFORMATION); return TRUE;
            }
        }
        if (message == WM_COMMAND && LOWORD(wp) == IDCANCEL) { EndDialog(dialog, IDCANCEL); return TRUE; }
    } catch (...) { if (data) data->error = std::current_exception(); EndDialog(dialog, IDCANCEL); }
    return FALSE;
}
}
bool ConnectDialog(HINSTANCE module, HWND parent, ConnectionOptions& options, Secret& password, LoginSelection* selection, std::vector<SavedSite>* sites)
{
    ConnectData data{module, &options, &password, selection, sites, true, {}, {}};
    const auto result = SalDialogBoxParam(module, IDD_WINSCP_CONNECT, parent, ConnectProcedure, reinterpret_cast<LPARAM>(&data));
    if (data.error) std::rethrow_exception(data.error);
    return result == IDOK;
}
bool ProxyConnectionDialog(HINSTANCE module, HWND parent, ProxyOptions& options, Secret* password, bool* keep, bool stored,
    ProxyOptions* upstream, Secret* upstreamPassword, bool* keepUpstream, bool upstreamStored) {
    RouteData data{options, Secret(password ? password->View() : std::string_view{}), stored, keep && *keep, password != nullptr, true, {}};
    data.module = module; data.allowUpstream = upstream != nullptr;
    if (upstream) data.upstream = *upstream;
    data.upstreamPassword = Secret(upstreamPassword ? upstreamPassword->View() : std::string_view{});
    data.upstreamStored = upstreamStored; data.upstreamKeep = keepUpstream && *keepUpstream;
    const auto result = SalDialogBoxParam(module, IDD_WINSCP_ROUTE, parent, RouteProcedure, reinterpret_cast<LPARAM>(&data));
    if (data.error) std::rethrow_exception(data.error);
    if (result != IDOK) return false;
    options = std::move(data.options); if (password) *password = std::move(data.password); if (keep) *keep = data.keep;
    if (upstream) *upstream = std::move(data.upstream);
    if (upstreamPassword) *upstreamPassword = std::move(data.upstreamPassword);
    if (keepUpstream) *keepUpstream = data.upstreamKeep;
    return true;
}
bool AdvancedConnectionDialog(HINSTANCE module, HWND parent, ConnectionOptions& options) {
    AdvancedData data{options, {}, module};
    const auto result = SalDialogBoxParam(module, IDD_WINSCP_ADVANCED, parent, AdvancedProcedure, reinterpret_cast<LPARAM>(&data));
    if (data.error) std::rethrow_exception(data.error);
    if (result == IDOK) { options = std::move(data.options); return true; } return false;
}
AuthenticationAnswer AuthenticateDialog(HINSTANCE module, HWND parent, const AuthenticationPrompt& question)
{
    AuthenticationAnswer answer{false, {}};
    answer.answers.reserve(question.fields.size());
    for (std::size_t field = 0; field < question.fields.size(); ++field) {
        AuthData data{&question, &answer.answers, field, {}};
        const auto result = SalDialogBoxParam(module, IDD_WINSCP_AUTHENTICATE, parent, AuthProcedure, reinterpret_cast<LPARAM>(&data));
        if (data.error) std::rethrow_exception(data.error);
        if (result != IDOK) { answer.cancelled = true; break; }
    }
    return answer;
}
HostKeyDecision HostKeyDialog(HINSTANCE module, HWND parent, const HostKeyQuestion& question, HostKeyState state, const std::string& previous, bool allowSave)
{
    HostData data{&question, state, previous, allowSave};
    const auto result = SalDialogBoxParam(module, IDD_WINSCP_HOSTKEY, parent, HostProcedure, reinterpret_cast<LPARAM>(&data));
    return result == IDC_WINSCP_ACCEPTONCE ? HostKeyDecision::Once : result == IDC_WINSCP_ACCEPTSAVE ? HostKeyDecision::Save : HostKeyDecision::Reject;
}
int DetachDialog(HINSTANCE module, HWND parent)
{ return static_cast<int>(SalDialogBoxParam(module, IDD_WINSCP_DETACH, parent, DetachProcedure, 0)); }
bool TransferDialog(HINSTANCE module, HWND parent, TransferDialogOptions& options)
{
    TransferData data{&options, {}, module};
    const auto result = SalDialogBoxParam(module, IDD_WINSCP_TRANSFER, parent, TransferProcedure, reinterpret_cast<LPARAM>(&data));
    if (data.error) std::rethrow_exception(data.error);
    return result == IDOK;
}
void SessionLogDialog(HINSTANCE module, HWND parent, SessionLog& log, const std::function<void(const LogOptions&)>& apply)
{
    LogData data{&log, &apply, {}};
    SalDialogBoxParam(module, IDD_WINSCP_SESSIONLOG, parent, LogProcedure, reinterpret_cast<LPARAM>(&data));
    if (data.error) std::rethrow_exception(data.error);
}
bool TransferAttributesDialog(HINSTANCE module, HWND parent, CopyParam& options)
{
    CopyAttributesData data{options, {}};
    const auto result = SalDialogBoxParam(module, IDD_WINSCP_COPYATTRIBUTES, parent, CopyAttributesProcedure, reinterpret_cast<LPARAM>(&data));
    if (data.error) std::rethrow_exception(data.error);
    if (result != IDOK) return false;
    options = std::move(data.value); return true;
}
bool FileNameSettingsDialog(HINSTANCE module, HWND parent, CopyNameOptions& options)
{
    CopyNamesData data{options, {}};
    const auto result = SalDialogBoxParam(module, IDD_WINSCP_COPYNAMES, parent, CopyNamesProcedure, reinterpret_cast<LPARAM>(&data));
    if (data.error) std::rethrow_exception(data.error);
    if (result != IDOK) return false;
    options = std::move(data.value); return true;
}

namespace {
struct SyncData { SynchronizeDialogOptions* options; std::exception_ptr error; };
INT_PTR CALLBACK SyncProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp)
{
    if (WinScpDialogHelp(dialog, message, HelpTopic::Synchronization)) return TRUE;
    auto* data = reinterpret_cast<SyncData*>(GetWindowLongPtrW(dialog, DWLP_USER));
    try {
        if (message == WM_INITDIALOG) {
            data = reinterpret_cast<SyncData*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp);
            const auto& options = *data->options; const auto& compare = options.comparison;
            SetDlgItemTextW(dialog, IDC_WINSCP_LOCAL, options.localDirectory.c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_REMOTE, options.remoteDirectory.c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_MASKS, options.masks.c_str());
            for (const auto* label : {L"Local to remote", L"Remote to local", L"Both directions"})
                SendDlgItemMessageW(dialog, IDC_WINSCP_DIRECTION, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
            SendDlgItemMessageW(dialog, IDC_WINSCP_DIRECTION, CB_SETCURSEL, static_cast<int>(compare.direction), 0);
            for (const auto& field : {std::pair<int, bool>{IDC_WINSCP_COMPARETIME, compare.compareTime},
                    {IDC_WINSCP_COMPARESIZE, compare.compareSize}, {IDC_WINSCP_MIRROR, compare.mirror},
                    {IDC_WINSCP_EXISTING, compare.existingOnly}, {IDC_WINSCP_DELETIONS, compare.deleteExtraneous},
                    {IDC_WINSCP_TIMESTAMPS, compare.timestampsOnly}, {IDC_WINSCP_RECURSE, compare.recurse},
                    {IDC_WINSCP_INITIAL, options.initialSynchronize}})
                CheckDlgButton(dialog, field.first, field.second ? BST_CHECKED : BST_UNCHECKED);
            ShowWindow(GetDlgItem(dialog, IDC_WINSCP_INITIAL), options.monitor ? SW_SHOW : SW_HIDE);
            if (options.monitor) {
                SetWindowTextW(dialog, L"WinSCP - Keep Remote Directory Up To Date");
                SetDlgItemTextW(dialog, IDOK, L"&Start");
                EnableWindow(GetDlgItem(dialog, IDC_WINSCP_DIRECTION), FALSE);
                EnableWindow(GetDlgItem(dialog, IDC_WINSCP_DELETIONS), FALSE);
                EnableWindow(GetDlgItem(dialog, IDC_WINSCP_TIMESTAMPS), FALSE);
            }
            return TRUE;
        }
        if (message == WM_COMMAND && LOWORD(wp) == IDOK && data) {
            auto& options = *data->options;
            options.localDirectory = Text(dialog, IDC_WINSCP_LOCAL); options.remoteDirectory = Text(dialog, IDC_WINSCP_REMOTE);
            options.masks = Text(dialog, IDC_WINSCP_MASKS); FileMasks validateMasks(Utf8(options.masks));
            if (options.localDirectory.empty() || options.remoteDirectory.empty()) return TRUE;
            auto checked = [&](int id) { return IsDlgButtonChecked(dialog, id) == BST_CHECKED; };
            auto& compare = options.comparison;
            const auto direction = SendDlgItemMessageW(dialog, IDC_WINSCP_DIRECTION, CB_GETCURSEL, 0, 0);
            if (direction < 0 || direction > 2) return TRUE;
            compare.direction = static_cast<SynchronizeDirection>(direction);
            compare.compareTime = checked(IDC_WINSCP_COMPARETIME); compare.compareSize = checked(IDC_WINSCP_COMPARESIZE);
            compare.mirror = checked(IDC_WINSCP_MIRROR); compare.existingOnly = checked(IDC_WINSCP_EXISTING);
            compare.deleteExtraneous = checked(IDC_WINSCP_DELETIONS); compare.timestampsOnly = checked(IDC_WINSCP_TIMESTAMPS);
            compare.recurse = checked(IDC_WINSCP_RECURSE); options.initialSynchronize = checked(IDC_WINSCP_INITIAL);
            if (compare.timestampsOnly && (!compare.compareTime || compare.deleteExtraneous)) {
                MessageBoxW(dialog, L"Timestamp-only synchronization requires time comparison and cannot delete files.", L"WinSCP", MB_OK | MB_ICONINFORMATION); return TRUE;
            }
            EndDialog(dialog, IDOK); return TRUE;
        }
        if (message == WM_COMMAND && LOWORD(wp) == IDCANCEL) { EndDialog(dialog, IDCANCEL); return TRUE; }
    } catch (...) { if (data) data->error = std::current_exception(); EndDialog(dialog, IDCANCEL); }
    return FALSE;
}
const wchar_t* ActionName(SynchronizeAction action)
{
    switch (action) {
    case SynchronizeAction::UploadNew: return L"Upload new";
    case SynchronizeAction::UploadUpdate: return L"Upload update";
    case SynchronizeAction::DownloadNew: return L"Download new";
    case SynchronizeAction::DownloadUpdate: return L"Download update";
    case SynchronizeAction::DeleteLocal: return L"Delete local";
    case SynchronizeAction::DeleteRemote: return L"Delete remote";
    case SynchronizeAction::UploadTimestamp: return L"Set remote timestamp";
    case SynchronizeAction::DownloadTimestamp: return L"Set local timestamp";
    default: return L"Conflict";
    }
}
struct ChecklistData { std::vector<SynchronizeItem>* items; const SynchronizeReport* report; std::exception_ptr error; };
void ChecklistSummary(HWND dialog, const ChecklistData& data)
{
    std::wstring text;
    if (data.report) {
        text = data.report->complete ? L"Completed\r\n" : data.report->cancelled ? L"Cancelled; completed changes retained\r\n" : L"Synchronization incomplete\r\n";
        if (!data.report->error.empty()) text += Wide(data.report->error) + L"\r\n";
    } else if (data.items->empty()) text = L"No differences\r\n";
    std::size_t index = 0;
    for (const auto& item : *data.items) {
        if (text.size() > 55000) { text += L"\r\nMore items are available in the Item list.\r\n"; break; }
        if (data.report && index < data.report->items.size()) {
            const auto& result = data.report->items[index];
            text += result.state == SynchronizeItemState::Completed ? L"Completed: " : result.state == SynchronizeItemState::Failed ? L"Failed: " :
                result.state == SynchronizeItemState::Skipped ? L"Skipped: " : L"Pending: ";
            if (!result.error.empty()) text += Wide(result.error) + L" - ";
        } else text += item.checked ? L"[x] " : L"[ ] ";
        text += std::wstring(ActionName(item.action)) + L" - " + Wide(item.path);
        if (!item.reason.empty()) text += L" (" + Wide(item.reason) + L")";
        text += L"\r\n"; ++index;
    }
    SetDlgItemTextW(dialog, IDC_WINSCP_SUMMARY, text.c_str());
}
void ChecklistSelection(HWND dialog, const ChecklistData& data)
{
    const auto index = SendDlgItemMessageW(dialog, IDC_WINSCP_ITEM, CB_GETCURSEL, 0, 0);
    const bool valid = index >= 0 && static_cast<std::size_t>(index) < data.items->size();
    EnableWindow(GetDlgItem(dialog, IDC_WINSCP_CHECKED), valid && !data.report && data.items->at(index).action != SynchronizeAction::Conflict);
    CheckDlgButton(dialog, IDC_WINSCP_CHECKED, valid && data.items->at(index).checked ? BST_CHECKED : BST_UNCHECKED);
}
INT_PTR CALLBACK ChecklistProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp)
{
    if (WinScpDialogHelp(dialog, message, HelpTopic::Synchronization)) return TRUE;
    auto* data = reinterpret_cast<ChecklistData*>(GetWindowLongPtrW(dialog, DWLP_USER));
    try {
        if (message == WM_INITDIALOG) {
            data = reinterpret_cast<ChecklistData*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp);
            for (const auto& item : *data->items) {
                const auto label = std::wstring(ActionName(item.action)) + L" - " + Wide(item.path);
                SendDlgItemMessageW(dialog, IDC_WINSCP_ITEM, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
            }
            SendDlgItemMessageW(dialog, IDC_WINSCP_ITEM, CB_SETCURSEL, 0, 0);
            ChecklistSummary(dialog, *data); ChecklistSelection(dialog, *data);
            if (data->report) {
                SetWindowTextW(dialog, L"WinSCP - Synchronization Results"); SetDlgItemTextW(dialog, IDOK, L"Close");
                for (const int id : {IDC_WINSCP_ALL, IDC_WINSCP_NONE, IDCANCEL}) ShowWindow(GetDlgItem(dialog, id), SW_HIDE);
            } else EnableWindow(GetDlgItem(dialog, IDOK), !data->items->empty());
            return TRUE;
        }
        if (message == WM_COMMAND && data) {
            const int id = LOWORD(wp);
            if (id == IDC_WINSCP_ITEM && HIWORD(wp) == CBN_SELCHANGE) { ChecklistSelection(dialog, *data); return TRUE; }
            if (!data->report && id == IDC_WINSCP_CHECKED) {
                const auto index = SendDlgItemMessageW(dialog, IDC_WINSCP_ITEM, CB_GETCURSEL, 0, 0);
                if (index >= 0 && static_cast<std::size_t>(index) < data->items->size()) {
                    auto& item = data->items->at(index);
                    if (item.action != SynchronizeAction::Conflict) item.checked = IsDlgButtonChecked(dialog, IDC_WINSCP_CHECKED) == BST_CHECKED;
                }
                ChecklistSummary(dialog, *data); return TRUE;
            }
            if (!data->report && (id == IDC_WINSCP_ALL || id == IDC_WINSCP_NONE)) {
                for (auto& item : *data->items) item.checked = id == IDC_WINSCP_ALL && item.action != SynchronizeAction::Conflict;
                ChecklistSummary(dialog, *data); ChecklistSelection(dialog, *data); return TRUE;
            }
            if (id == IDOK || id == IDCANCEL) { EndDialog(dialog, id); return TRUE; }
        }
    } catch (...) { if (data) data->error = std::current_exception(); EndDialog(dialog, IDCANCEL); }
    return FALSE;
}
struct MonitorData { const std::function<std::wstring()>* status; std::exception_ptr error; };
INT_PTR CALLBACK MonitorProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp)
{
    if (WinScpDialogHelp(dialog, message, HelpTopic::Synchronization)) return TRUE;
    auto* data = reinterpret_cast<MonitorData*>(GetWindowLongPtrW(dialog, DWLP_USER));
    try {
        if (message == WM_INITDIALOG) {
            data = reinterpret_cast<MonitorData*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp);
            SetDlgItemTextW(dialog, IDC_WINSCP_STATUS, (*data->status)().c_str()); SetTimer(dialog, 1, 200, nullptr); return TRUE;
        }
        if (message == WM_TIMER && data) { SetDlgItemTextW(dialog, IDC_WINSCP_STATUS, (*data->status)().c_str()); return TRUE; }
        if (message == WM_COMMAND && (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)) { EndDialog(dialog, LOWORD(wp)); return TRUE; }
        if (message == WM_DESTROY) KillTimer(dialog, 1);
    } catch (...) { if (data) data->error = std::current_exception(); EndDialog(dialog, IDCANCEL); }
    return FALSE;
}
const wchar_t* QueueStateName(QueueState state)
{
    switch (state) {
    case QueueState::Queued: return L"Queued"; case QueueState::Running: return L"Running";
    case QueueState::Paused: return L"Paused"; case QueueState::Cancelling: return L"Cancelling";
    case QueueState::Completed: return L"Completed"; case QueueState::Failed: return L"Failed";
    default: return L"Cancelled";
    }
}
struct QueueData { TransferQueue* queue; std::vector<QueueItem> rows; std::exception_ptr error; };
void RefreshQueue(HWND dialog, QueueData& data)
{
    const auto selected = SendDlgItemMessageW(dialog, IDC_WINSCP_ITEM, CB_GETCURSEL, 0, 0);
    const auto identity = selected >= 0 && static_cast<std::size_t>(selected) < data.rows.size() ? data.rows[selected].id : 0;
    auto rows = data.queue->Items();
    bool changed = rows.size() != data.rows.size();
    for (std::size_t i = 0; !changed && i < rows.size(); ++i)
        changed = rows[i].id != data.rows[i].id || rows[i].state != data.rows[i].state;
    data.rows = std::move(rows);
    if (changed) {
        SendDlgItemMessageW(dialog, IDC_WINSCP_ITEM, CB_RESETCONTENT, 0, 0);
        int select = 0;
        for (std::size_t i = 0; i < data.rows.size(); ++i) {
            const auto& row = data.rows[i]; const auto label = std::wstring(QueueStateName(row.state)) + L" - " + Wide(row.title);
            SendDlgItemMessageW(dialog, IDC_WINSCP_ITEM, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
            if (row.id == identity) select = static_cast<int>(i);
        }
        SendDlgItemMessageW(dialog, IDC_WINSCP_ITEM, CB_SETCURSEL, select, 0);
    }
    const auto index = SendDlgItemMessageW(dialog, IDC_WINSCP_ITEM, CB_GETCURSEL, 0, 0);
    const QueueItem* row = index >= 0 && static_cast<std::size_t>(index) < data.rows.size() ? &data.rows[index] : nullptr;
    std::wstring text = row ? std::wstring(QueueStateName(row->state)) + L"\r\n" + Wide(row->title) + L"\r\nTransferred bytes: " + std::to_wstring(row->transferred) : L"No transfers";
    if (row && row->transfer) {
        const auto& value = *row->transfer; text += L"\r\n" + Wide(value.path);
        if (value.unit == OperationContext::ProgressUnit::Items) text += L"\r\nProcessed entries: " + std::to_wstring(value.transferredBytes);
        else if (value.scanning) text += L"\r\nCalculating source size...";
        else {
            text += L"\r\nFile bytes: " + std::to_wstring(value.fileBytes) + L" / " + std::to_wstring(value.fileSize);
            if (value.sourceSize) text += L"\r\nSource size: " + std::to_wstring(*value.sourceSize) + L" bytes";
        }
    }
    if (row && !row->error.empty()) text += L"\r\n" + Wide(row->error);
    SetDlgItemTextW(dialog, IDC_WINSCP_STATUS, text.c_str());
    for (const int id : {IDC_WINSCP_PAUSE, IDC_WINSCP_RESUME, IDC_WINSCP_CANCELJOB, IDC_WINSCP_RETRY, IDC_WINSCP_REMOVE, IDC_WINSCP_FIRST}) {
        bool enabled = false;
        if (row) {
            const auto state = row->state; const bool finished = state == QueueState::Completed || state == QueueState::Failed || state == QueueState::Cancelled;
            enabled = id == IDC_WINSCP_PAUSE ? state == QueueState::Queued || state == QueueState::Running : id == IDC_WINSCP_RESUME ? state == QueueState::Paused :
                id == IDC_WINSCP_CANCELJOB ? !finished && state != QueueState::Cancelling : id == IDC_WINSCP_RETRY ? state == QueueState::Failed || state == QueueState::Cancelled :
                id == IDC_WINSCP_REMOVE ? finished : !row->active && (state == QueueState::Queued || state == QueueState::Paused);
        }
        EnableWindow(GetDlgItem(dialog, id), enabled);
    }
}
INT_PTR CALLBACK QueueProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp)
{
    if (WinScpDialogHelp(dialog, message, HelpTopic::Queue)) return TRUE;
    auto* data = reinterpret_cast<QueueData*>(GetWindowLongPtrW(dialog, DWLP_USER));
    try {
        if (message == WM_INITDIALOG) {
            data = reinterpret_cast<QueueData*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp);
            SetDlgItemTextW(dialog, IDC_WINSCP_CONCURRENCY, std::to_wstring(data->queue->Concurrency()).c_str());
            RefreshQueue(dialog, *data); SetTimer(dialog, 1, 200, nullptr); return TRUE;
        }
        if (message == WM_TIMER && data) { RefreshQueue(dialog, *data); return TRUE; }
        if (message == WM_COMMAND && data) {
            const int id = LOWORD(wp);
            if (id == IDOK || id == IDCANCEL) { EndDialog(dialog, id); return TRUE; }
            if (id == IDC_WINSCP_SETCONCURRENCY) {
                BOOL valid = FALSE;
                const auto count = GetDlgItemInt(dialog, IDC_WINSCP_CONCURRENCY, &valid, FALSE);
                if (!valid || count < 1 || count > 32) {
                    MessageBoxW(dialog, L"Enter a simultaneous-transfer limit between 1 and 32.", L"WinSCP", MB_OK | MB_ICONINFORMATION); return TRUE;
                }
                data->queue->SetConcurrency(count); return TRUE;
            }
            const auto index = SendDlgItemMessageW(dialog, IDC_WINSCP_ITEM, CB_GETCURSEL, 0, 0);
            if (index >= 0 && static_cast<std::size_t>(index) < data->rows.size()) {
                const auto identity = data->rows[index].id;
                switch (id) {
                case IDC_WINSCP_PAUSE: data->queue->Pause(identity); break;
                case IDC_WINSCP_RESUME: data->queue->Resume(identity); break;
                case IDC_WINSCP_CANCELJOB: data->queue->Cancel(identity); break;
                case IDC_WINSCP_RETRY: data->queue->Retry(identity); break;
                case IDC_WINSCP_REMOVE: data->queue->Remove(identity); break;
                case IDC_WINSCP_FIRST: {
                    for (const auto& row : data->rows) if (!row.active && (row.state == QueueState::Queued || row.state == QueueState::Paused)) {
                        data->queue->MoveBefore(identity, row.id); break;
                    }
                    break;
                }
                }
            }
            RefreshQueue(dialog, *data);
            if (data->rows.empty()) SetFocus(GetDlgItem(dialog, IDOK));
            return TRUE;
        }
        if (message == WM_DESTROY) KillTimer(dialog, 1);
    } catch (...) { if (data) data->error = std::current_exception(); EndDialog(dialog, IDCANCEL); }
    return FALSE;
}
}
bool SynchronizeDialog(HINSTANCE module, HWND parent, SynchronizeDialogOptions& options)
{
    SyncData data{&options, {}};
    const auto result = SalDialogBoxParam(module, IDD_WINSCP_SYNC, parent, SyncProcedure, reinterpret_cast<LPARAM>(&data));
    if (data.error) std::rethrow_exception(data.error);
    return result == IDOK;
}
bool SynchronizePreviewDialog(HINSTANCE module, HWND parent, std::vector<SynchronizeItem>& items)
{
    ChecklistData data{&items, nullptr, {}};
    const auto result = SalDialogBoxParam(module, IDD_WINSCP_CHECKLIST, parent, ChecklistProcedure, reinterpret_cast<LPARAM>(&data));
    if (data.error) std::rethrow_exception(data.error);
    return result == IDOK;
}
void SynchronizeResultDialog(HINSTANCE module, HWND parent, const std::vector<SynchronizeItem>& items, const SynchronizeReport& report)
{
    // Result mode never changes the checklist.
    ChecklistData data{const_cast<std::vector<SynchronizeItem>*>(&items), &report, {}};
    SalDialogBoxParam(module, IDD_WINSCP_CHECKLIST, parent, ChecklistProcedure, reinterpret_cast<LPARAM>(&data));
    if (data.error) std::rethrow_exception(data.error);
}
void MonitorDialog(HINSTANCE module, HWND parent, const std::function<std::wstring()>& status)
{
    MonitorData data{&status, {}};
    SalDialogBoxParam(module, IDD_WINSCP_MONITOR, parent, MonitorProcedure, reinterpret_cast<LPARAM>(&data));
    if (data.error) std::rethrow_exception(data.error);
}
void QueueDialog(HINSTANCE module, HWND parent, TransferQueue& queue)
{
    QueueData data{&queue, {}, {}};
    SalDialogBoxParam(module, IDD_WINSCP_QUEUE, parent, QueueProcedure, reinterpret_cast<LPARAM>(&data));
    if (data.error) std::rethrow_exception(data.error);
}
namespace {
std::wstring UtcTime(RemoteTime value)
{
    const auto seconds = static_cast<std::time_t>(value.seconds); std::tm utc{};
#ifdef _WIN32
    if (gmtime_s(&utc, &seconds)) throw std::invalid_argument("The remote timestamp cannot be displayed");
#else
    if (!gmtime_r(&seconds, &utc)) throw std::invalid_argument("The remote timestamp cannot be displayed");
#endif
    std::wostringstream text; text.imbue(std::locale::classic()); text << std::put_time(&utc, L"%Y-%m-%d %H:%M:%S"); return text.str();
}
RemoteTime ParseUtc(const std::wstring& value)
{
    std::tm time{}; std::wistringstream text(value); text.imbue(std::locale::classic());
    if (!(text >> std::get_time(&time, L"%Y-%m-%d %H:%M:%S"))) throw std::invalid_argument("Enter the UTC time as YYYY-MM-DD HH:MM:SS");
    text >> std::ws; if (!text.eof()) throw std::invalid_argument("The UTC time has unexpected trailing text");
#ifdef _WIN32
    const auto seconds = _mkgmtime64(&time);
#else
    const auto seconds = timegm(&time);
#endif
    if (seconds < 0 || static_cast<std::uint64_t>(seconds) > 0xffffffffu) throw std::invalid_argument("This SFTP server requires a modification time between 1970 and 2106");
    RemoteTime result{static_cast<std::int64_t>(seconds), 0};
    if (UtcTime(result) != value) throw std::invalid_argument("Enter a valid calendar date and time with two-digit month, day, hour, minute and second");
    return result;
}
std::uint32_t Number(const std::wstring& text, unsigned base, std::uint32_t limit)
{
    if (text.empty() || text.size() > 16) throw std::invalid_argument("Enter a numeric value");
    std::uint64_t result = 0;
    for (const auto character : text) {
        if (character < L'0' || character >= L'0' + base) throw std::invalid_argument(base == 8 ? "Permissions must contain octal digits from 0 to 7" : "Owner and group IDs must contain decimal digits");
        result = result * base + character - L'0';
        if (result > limit) throw std::invalid_argument("The entered numeric value exceeds its allowed range");
    }
    return static_cast<std::uint32_t>(result);
}
struct PropertiesData { PropertiesDialogOptions* options; std::exception_ptr error; };
INT_PTR CALLBACK PropertiesProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp)
{
    if (WinScpDialogHelp(dialog, message, HelpTopic::Properties)) return TRUE;
    auto* data = reinterpret_cast<PropertiesData*>(GetWindowLongPtrW(dialog, DWLP_USER));
    try {
        if (message == WM_INITDIALOG) {
            data = reinterpret_cast<PropertiesData*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp);
            SetDlgItemTextW(dialog, IDC_WINSCP_SUMMARY, data->options->summary.c_str());
            const auto& initial = data->options->initial;
            if (initial.permissions) {
                std::wostringstream text; text << std::oct << std::setfill(L'0') << std::setw(4) << (*initial.permissions & 07777);
                SetDlgItemTextW(dialog, IDC_WINSCP_PERMISSIONS, text.str().c_str());
            }
            if (initial.owner.id) SetDlgItemTextW(dialog, IDC_WINSCP_OWNER, std::to_wstring(*initial.owner.id).c_str());
            if (initial.group.id) SetDlgItemTextW(dialog, IDC_WINSCP_GROUP, std::to_wstring(*initial.group.id).c_str());
            if (data->options->namedOwners) {
                SetDlgItemTextW(dialog, IDC_WINSCP_OWNERLABEL, L"Owner &identity:");
                SetDlgItemTextW(dialog, IDC_WINSCP_GROUPLABEL, L"Group &name:");
                SetDlgItemTextW(dialog, IDC_WINSCP_OWNER, Wide(initial.owner.name).c_str());
                SetDlgItemTextW(dialog, IDC_WINSCP_GROUP, Wide(initial.group.name).c_str());
            }
            if (initial.modified) SetDlgItemTextW(dialog, IDC_WINSCP_MODIFIED, UtcTime(*initial.modified).c_str());
            CheckDlgButton(dialog, IDC_WINSCP_DIRECTORYEXECUTE, data->options->directoryExecute ? BST_CHECKED : BST_UNCHECKED);
            return TRUE;
        }
        if (message == WM_COMMAND && LOWORD(wp) == IDOK && data) {
            try {
                RemoteAttributes changes;
                auto checked = [&](int id) { return IsDlgButtonChecked(dialog, id) == BST_CHECKED; };
                if (checked(IDC_WINSCP_CHANGEPERMISSIONS)) changes.permissions = Number(Text(dialog, IDC_WINSCP_PERMISSIONS), 8, 07777);
                if (checked(IDC_WINSCP_CHANGEOWNER)) {
                    if (data->options->namedOwners) { changes.owner.name = Utf8(Text(dialog, IDC_WINSCP_OWNER)); if (changes.owner.name.empty()) throw std::invalid_argument("Enter an owner identity"); }
                    else changes.owner.id = Number(Text(dialog, IDC_WINSCP_OWNER), 10, 0xffffffffu);
                }
                if (checked(IDC_WINSCP_CHANGEGROUP)) {
                    if (data->options->namedOwners) { changes.group.name = Utf8(Text(dialog, IDC_WINSCP_GROUP)); if (changes.group.name.empty()) throw std::invalid_argument("Enter a group identity"); }
                    else changes.group.id = Number(Text(dialog, IDC_WINSCP_GROUP), 10, 0xffffffffu);
                }
                if (checked(IDC_WINSCP_CHANGEMODIFIED)) changes.modified = ParseUtc(Text(dialog, IDC_WINSCP_MODIFIED));
                data->options->changes = std::move(changes);
                data->options->recursive = checked(IDC_WINSCP_RECURSE); data->options->directoryExecute = checked(IDC_WINSCP_DIRECTORYEXECUTE);
                EndDialog(dialog, IDOK); return TRUE;
            } catch (const std::invalid_argument& failure) {
                MessageBoxW(dialog, Wide(failure.what()).c_str(), L"WinSCP - Properties", MB_OK | MB_ICONINFORMATION); return TRUE;
            }
        }
        if (message == WM_COMMAND && LOWORD(wp) == IDCANCEL) { EndDialog(dialog, IDCANCEL); return TRUE; }
    } catch (...) { if (data) data->error = std::current_exception(); EndDialog(dialog, IDCANCEL); }
    return FALSE;
}
}
bool PropertiesDialog(HINSTANCE module, HWND parent, PropertiesDialogOptions& options)
{
    PropertiesData data{&options, {}};
    const auto result = SalDialogBoxParam(module, IDD_WINSCP_PROPERTIES, parent, PropertiesProcedure, reinterpret_cast<LPARAM>(&data));
    if (data.error) std::rethrow_exception(data.error);
    return result == IDOK;
}
namespace {
struct InformationData { const std::wstring& title; const std::wstring& text; };
INT_PTR CALLBACK InformationProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp)
{
    if (WinScpDialogHelp(dialog, message, HelpTopic::Overview)) return TRUE;
    if (message == WM_INITDIALOG) {
        const auto* data = reinterpret_cast<const InformationData*>(lp);
        SetWindowTextW(dialog, data->title.c_str()); SetDlgItemTextW(dialog, IDC_WINSCP_DESCRIPTION, data->text.c_str()); return TRUE;
    }
    if (message == WM_COMMAND && (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)) { EndDialog(dialog, LOWORD(wp)); return TRUE; }
    return FALSE;
}
}
void InformationDialog(HINSTANCE module, HWND parent, const std::wstring& title, const std::wstring& text)
{
    const InformationData data{title, text};
    SalDialogBoxParam(module, IDD_WINSCP_INFORMATION, parent, InformationProcedure, reinterpret_cast<LPARAM>(&data));
}
namespace {
struct KeysData { std::vector<HostKeyRecord>* keys; bool readOnly; std::exception_ptr error; };
void KeyDescription(HWND dialog, const KeysData& data)
{
    const auto index = SendDlgItemMessageW(dialog, IDC_WINSCP_ITEM, CB_GETCURSEL, 0, 0);
    const auto* key = index >= 0 && static_cast<std::size_t>(index) < data.keys->size() ? &data.keys->at(index) : nullptr;
    std::wstring text = data.readOnly ? L"Stored server identities could not be read. The stored records were retained; this view is read-only." : L"No saved server identities";
    if (key) text = Wide(key->host) + L"\r\nPort: " + std::to_wstring(key->port) + L"\r\n" + Wide(key->keyType) + L"\r\n" +
        Wide(key->fingerprint) + (key->revoked ? L"\r\nRevoked" : L"\r\nTrusted") + L"\r\n\r\nPublic key:\r\n" + Wide(key->key);
    SetDlgItemTextW(dialog, IDC_WINSCP_DESCRIPTION, text.c_str());
    EnableWindow(GetDlgItem(dialog, IDC_WINSCP_REVOKEKEY), key && !key->revoked && !data.readOnly);
    EnableWindow(GetDlgItem(dialog, IDC_WINSCP_REMOVEKEY), key && !data.readOnly);
    EnableWindow(GetDlgItem(dialog, IDOK), !data.readOnly);
}
void KeyRows(HWND dialog, const KeysData& data, int selected = 0)
{
    SendDlgItemMessageW(dialog, IDC_WINSCP_ITEM, CB_RESETCONTENT, 0, 0);
    for (const auto& key : *data.keys) {
        const auto label = Wide(key.host) + L" (" + std::to_wstring(key.port) + L") - " + Wide(key.keyType) + (key.revoked ? L" - Revoked" : L" - Trusted");
        SendDlgItemMessageW(dialog, IDC_WINSCP_ITEM, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
    }
    if (selected >= static_cast<int>(data.keys->size())) selected = static_cast<int>(data.keys->size()) - 1;
    SendDlgItemMessageW(dialog, IDC_WINSCP_ITEM, CB_SETCURSEL, selected, 0); KeyDescription(dialog, data);
}
INT_PTR CALLBACK KeysProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp)
{
    if (WinScpDialogHelp(dialog, message, HelpTopic::Trust)) return TRUE;
    auto* data = reinterpret_cast<KeysData*>(GetWindowLongPtrW(dialog, DWLP_USER));
    try {
        if (message == WM_INITDIALOG) {
            data = reinterpret_cast<KeysData*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp); KeyRows(dialog, *data); return TRUE;
        }
        if (message == WM_COMMAND && data) {
            const int id = LOWORD(wp);
            if (id == IDCANCEL || (id == IDOK && !data->readOnly)) { EndDialog(dialog, id); return TRUE; }
            const auto index = SendDlgItemMessageW(dialog, IDC_WINSCP_ITEM, CB_GETCURSEL, 0, 0);
            if (!data->readOnly && index >= 0 && static_cast<std::size_t>(index) < data->keys->size()) {
                if (id == IDC_WINSCP_REVOKEKEY) { data->keys->at(index).revoked = true; KeyRows(dialog, *data, static_cast<int>(index)); return TRUE; }
                if (id == IDC_WINSCP_REMOVEKEY && MessageBoxW(dialog,
                    L"Forget this saved server identity? The next connection will require verification again.", L"WinSCP - Server Identities", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES) {
                    data->keys->erase(data->keys->begin() + index); KeyRows(dialog, *data, static_cast<int>(index)); return TRUE;
                }
            }
            if (id == IDC_WINSCP_ITEM && HIWORD(wp) == CBN_SELCHANGE) { KeyDescription(dialog, *data); return TRUE; }
        }
    } catch (...) { if (data) data->error = std::current_exception(); EndDialog(dialog, IDCANCEL); }
    return FALSE;
}
}
INT_PTR CALLBACK ColumnsProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp)
{
    if (WinScpDialogHelp(dialog, message, HelpTopic::Preferences)) return TRUE;
    auto* values = reinterpret_cast<PreferencesDialogOptions*>(GetWindowLongPtrW(dialog, DWLP_USER));
    if (message == WM_INITDIALOG) {
        values = reinterpret_cast<PreferencesDialogOptions*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp);
        for (unsigned i = 0; i < 4; ++i) CheckDlgButton(dialog, IDC_WINSCP_SHOWRIGHTS + i, values->columns[i] ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(dialog, IDC_WINSCP_CONFIRMDETACH, values->confirmDetach ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(dialog, IDC_WINSCP_CONFIRMUPLOAD, values->confirmUpload ? BST_CHECKED : BST_UNCHECKED);
        return TRUE;
    }
    if (message == WM_COMMAND && (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)) {
        if (LOWORD(wp) == IDOK && values) {
            for (unsigned i = 0; i < 4; ++i) values->columns[i] = IsDlgButtonChecked(dialog, IDC_WINSCP_SHOWRIGHTS + i) == BST_CHECKED;
            values->confirmDetach = IsDlgButtonChecked(dialog, IDC_WINSCP_CONFIRMDETACH) == BST_CHECKED;
            values->confirmUpload = IsDlgButtonChecked(dialog, IDC_WINSCP_CONFIRMUPLOAD) == BST_CHECKED;
        }
        EndDialog(dialog, LOWORD(wp)); return TRUE;
    }
    return FALSE;
}
struct LinkData { std::wstring* name; std::wstring* target; std::exception_ptr error; };
INT_PTR CALLBACK LinkProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp)
{
    if (WinScpDialogHelp(dialog, message, HelpTopic::Properties)) return TRUE;
    auto* value = reinterpret_cast<LinkData*>(GetWindowLongPtrW(dialog, DWLP_USER));
    try {
        if (message == WM_INITDIALOG) {
            value = reinterpret_cast<LinkData*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp);
            SetDlgItemTextW(dialog, IDC_WINSCP_LINKNAME, value->name->c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_LINKTARGET, value->target->c_str()); return TRUE;
        }
        if (message == WM_COMMAND && LOWORD(wp) == IDOK && value) {
            const auto name = Text(dialog, IDC_WINSCP_LINKNAME), target = Text(dialog, IDC_WINSCP_LINKTARGET);
            if (name.empty() || name == L"." || name == L".." || name.find(L'/') != std::wstring::npos || target.empty()) {
                MessageBoxW(dialog, L"Enter a single link name and a nonempty remote target.", L"WinSCP - Create Link", MB_OK | MB_ICONERROR); return TRUE;
            }
            *value->name = name; *value->target = target; EndDialog(dialog, IDOK); return TRUE;
        }
        if (message == WM_COMMAND && LOWORD(wp) == IDCANCEL) { EndDialog(dialog, IDCANCEL); return TRUE; }
    } catch (...) { if (value) value->error = std::current_exception(); EndDialog(dialog, IDCANCEL); }
    return FALSE;
}
bool CreateLinkDialog(HINSTANCE module, HWND parent, std::wstring& name, std::wstring& target)
{
    LinkData value{&name, &target, {}};
    const auto result = SalDialogBoxParam(module, IDD_WINSCP_LINK, parent, LinkProcedure, reinterpret_cast<LPARAM>(&value));
    if (value.error) std::rethrow_exception(value.error);
    return result == IDOK;
}
bool PreferencesDialog(HINSTANCE module, HWND parent, PreferencesDialogOptions& values)
{
    return SalDialogBoxParam(module, IDD_WINSCP_PREFERENCES, parent, ColumnsProcedure, reinterpret_cast<LPARAM>(&values)) == IDOK;
}
bool HostKeysDialog(HINSTANCE module, HWND parent, std::vector<HostKeyRecord>& keys, bool readOnly)
{
    KeysData data{&keys, readOnly, {}};
    const auto result = SalDialogBoxParam(module, IDD_WINSCP_HOSTKEYS, parent, KeysProcedure, reinterpret_cast<LPARAM>(&data));
    if (data.error) std::rethrow_exception(data.error);
    return result == IDOK;
}
}
