// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <filesystem>
#include <windows.h>
#include <commctrl.h>
#undef CreateDirectory
#undef DeleteFile
#undef RemoveDirectory
#include "spl_com.h"
#include "spl_base.h"
#include "spl_gen.h"
#include "spl_fs.h"
#include "spl_menu.h"
#include "spl_vers.h"
#include "SdkDefaults.h"
#include "SecureShell.h"
#include "SessionData.h"
#include "Synchronize.h"
#include "Queue.h"
#include "HostKeys.h"
#include "Transfers.h"
#include "SiteStore.h"
#include "SessionLog.h"
#include <limits>
#include <array>
#ifndef _WIN32
#include <codecvt>
#include <locale>
#endif

namespace winscp::sdk {
struct LoginSelection
{
    std::string name, storedSite, remoteDirectory, localDirectory;
    bool save = false, savePassword = false, useStoredPassword = false;
};
bool ConnectDialog(HINSTANCE, HWND, ConnectionOptions&, Secret&, LoginSelection* = nullptr, std::vector<SavedSite>* = nullptr);
AuthenticationAnswer AuthenticateDialog(HINSTANCE, HWND, const AuthenticationPrompt&);
enum class HostKeyDecision { Reject, Once, Save };
HostKeyDecision HostKeyDialog(HINSTANCE, HWND, const HostKeyQuestion&, HostKeyState = HostKeyState::Unknown, const std::string& previous = {}, bool allowSave = true);
int DetachDialog(HINSTANCE, HWND);
struct TransferDialogOptions
{
    std::wstring target;
    bool textMode = false, preserveTime = true, move = false, upload = false;
    bool background = false, initiallyPaused = false;
    bool rememberDefaults = false;
    std::wstring masks = L"*", textMasks = L"*.txt;*.html;*.htm;*.csv;*.xml;*.json;*.cpp;*.h";
    bool automaticText = false, removeBom = false, removeCtrlZ = false;
    std::string localEol, remoteEol = "\n";
    unsigned speedKiB = 0;
    std::wstring nameMask = L"*";
    unsigned conflictPolicy = 0;
    ResumeSupport resumeSupport = ResumeSupport::Smart;
    unsigned resumeThresholdKiB = 100;
    CopyParam attributes;
#ifdef _WIN32
    CopyNameOptions names{CopyNameCase::NoChange, InvalidNamePolicy::Tokens, true};
#else
    CopyNameOptions names;
#endif
};
bool FileNameSettingsDialog(HINSTANCE, HWND, CopyNameOptions&);
bool TransferAttributesDialog(HINSTANCE, HWND, CopyParam&);
bool TransferDialog(HINSTANCE, HWND, TransferDialogOptions&);
std::vector<std::uint8_t> EncodeTransferSettings(const TransferDialogOptions&);
TransferDialogOptions DecodeTransferSettings(const std::vector<std::uint8_t>&);
struct TransferSettingsSnapshot { TransferDialogOptions options; unsigned slot = 0; bool recovered = false; };
TransferSettingsSnapshot LoadTransferSettings(SiteStorage&);
unsigned SaveTransferSettings(SiteStorage&, const TransferDialogOptions&, unsigned previousSlot);
struct DiagnosticSettingsSnapshot { LogOptions options; unsigned slot = 0; bool recovered = false; };
std::vector<std::uint8_t> EncodeDiagnosticSettings(const LogOptions&);
LogOptions DecodeDiagnosticSettings(const std::vector<std::uint8_t>&);
DiagnosticSettingsSnapshot LoadDiagnosticSettings(SiteStorage&);
unsigned SaveDiagnosticSettings(SiteStorage&, const LogOptions&, unsigned previousSlot);
void SessionLogDialog(HINSTANCE, HWND, SessionLog&, const std::function<void(const LogOptions&)>& apply);
enum class HelpTopic { Overview, Connection, Transfers, Synchronization, Queue, Trust, Sites, Diagnostics, Properties, Preferences };
void InitializeWinScpDialogs(HINSTANCE, CSalamanderGeneralAbstract*);
void ShowWinScpHelp(HWND, HelpTopic = HelpTopic::Overview);
bool WinScpDialogHelp(HWND, UINT message, HelpTopic) noexcept;
struct SynchronizeDialogOptions
{
    std::wstring localDirectory, remoteDirectory;
    SynchronizeOptions comparison;
    bool monitor = false, initialSynchronize = true;
    std::wstring masks = L"*";
};
bool SynchronizeDialog(HINSTANCE, HWND, SynchronizeDialogOptions&);
bool SynchronizePreviewDialog(HINSTANCE, HWND, std::vector<SynchronizeItem>&);
void SynchronizeResultDialog(HINSTANCE, HWND, const std::vector<SynchronizeItem>&, const SynchronizeReport&);
void MonitorDialog(HINSTANCE, HWND, const std::function<std::wstring()>&);
enum class QueueAction { Pause, Resume, Cancel, Retry, Remove, First };
void QueueDialog(HINSTANCE, HWND, TransferQueue&);
struct PropertiesDialogOptions
{
    std::wstring summary;
    RemoteAttributes initial, changes;
    bool recursive = false, directoryExecute = true;
    bool namedOwners = false;
};
bool PropertiesDialog(HINSTANCE, HWND, PropertiesDialogOptions&);
void InformationDialog(HINSTANCE, HWND, const std::wstring& title, const std::wstring& text);
bool HostKeysDialog(HINSTANCE, HWND, std::vector<HostKeyRecord>&, bool readOnly = false);
struct PreferencesDialogOptions { std::array<bool, 4> columns{true, true, true, false}; bool confirmDetach = true, confirmUpload = true; };
bool PreferencesDialog(HINSTANCE, HWND, PreferencesDialogOptions&);
bool CreateLinkDialog(HINSTANCE, HWND, std::wstring& name, std::wstring& target);
bool AdvancedConnectionDialog(HINSTANCE, HWND, ConnectionOptions&);
bool ProxyConnectionDialog(HINSTANCE, HWND, ProxyOptions&, Secret* = nullptr, bool* = nullptr, bool stored = false,
    ProxyOptions* upstream = nullptr, Secret* upstreamPassword = nullptr, bool* keepUpstream = nullptr, bool upstreamStored = false);
struct SiteEditResult { SavedSite site; Secret password, proxyPassword, upstreamPassword; bool keepPassword = true, keepProxyPassword = true, keepUpstreamPassword = true; };
bool EditSavedSiteDialog(HINSTANCE, HWND, SiteEditResult&);
struct SessionManagerActions {
    SessionNameEqual nameEqual;
    std::function<void(const std::string&, const std::string&)> renamed;
    std::function<bool(HWND, SavedSite&)> edit;
    std::function<std::vector<SavedSite>(HWND, const std::wstring&)> importFile;
    std::function<std::vector<SavedSite>(HWND)> importRegistry;
    std::function<bool(HWND, std::wstring&)> browse;
};
bool SavedSessionsDialog(HINSTANCE, HWND, std::vector<SavedSite>&, const SessionManagerActions&);
inline std::wstring Wide(std::string_view input)
{
    if (input.empty()) return {};
    if (input.size() > std::size_t((std::numeric_limits<int>::max)())) throw std::length_error("Plugin text exceeds its bound");
#ifndef _WIN32
    // POSIX wchar_t holds Unicode scalars. The SDK's compatibility conversion
    // deliberately substitutes invalid text; connection paths must reject it.
    std::wstring_convert<std::codecvt_utf8<wchar_t>> converter;
    auto text = converter.from_bytes(input.data(), input.data() + input.size());
    if (converter.converted() != input.size()) throw std::runtime_error("Remote text is not valid UTF-8");
    for (const auto value : text)
        if (value < 0 || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) throw std::runtime_error("Remote text contains an invalid Unicode scalar");
    return text;
#else
    const auto count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, input.data(), static_cast<int>(input.size()), nullptr, 0);
    if (!count) throw std::runtime_error("Remote text is not valid UTF-8");
    std::wstring text(static_cast<std::size_t>(count), L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, input.data(), static_cast<int>(input.size()), text.data(), count))
        throw std::runtime_error("Converting plugin text failed");
    return text;
#endif
}
inline std::string Utf8(std::wstring_view input)
{
    if (input.empty()) return {};
    if (input.size() > std::size_t((std::numeric_limits<int>::max)())) throw std::length_error("Plugin text exceeds its bound");
#ifndef _WIN32
    for (const auto value : input)
        if (value < 0 || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) throw std::runtime_error("Plugin text contains an invalid Unicode scalar");
    std::wstring_convert<std::codecvt_utf8<wchar_t>> converter;
    return converter.to_bytes(input.data(), input.data() + input.size());
#else
    const auto count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, input.data(), static_cast<int>(input.size()), nullptr, 0, nullptr, nullptr);
    if (!count) throw std::runtime_error("Plugin text contains invalid Unicode");
    std::string text(static_cast<std::size_t>(count), '\0');
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, input.data(), static_cast<int>(input.size()), text.data(), count, nullptr, nullptr))
        throw std::runtime_error("Converting plugin text failed");
    return text;
#endif
}
}
