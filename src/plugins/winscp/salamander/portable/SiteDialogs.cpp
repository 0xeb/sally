// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Frontend.h"
#include "Dialogs.h"
#include "common/SalLanguageUi.h"
#include "SiteManagement.h"
#include <algorithm>

namespace winscp::sdk {
namespace {
std::wstring Text(HWND dialog, int id) {
    const HWND control = GetDlgItem(dialog, id); const int length = GetWindowTextLengthW(control);
    if (length < 0 || length > 65536) throw std::runtime_error("Session editor input exceeds its bound");
    std::wstring result(static_cast<std::size_t>(length) + 1, L'\0');
    result.resize(static_cast<std::size_t>(GetWindowTextW(control, result.data(), length + 1))); return result;
}
void Notice(HWND dialog, const std::exception& error) { MessageBoxW(dialog, Wide(error.what()).c_str(), L"WinSCP", MB_OK | MB_ICONINFORMATION); }
struct EditData { HINSTANCE module; SiteEditResult* result; std::exception_ptr error; bool loading = true; };
INT_PTR CALLBACK EditProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp) {
    if (WinScpDialogHelp(dialog, message, HelpTopic::Sites)) return TRUE;
    auto* data = reinterpret_cast<EditData*>(GetWindowLongPtrW(dialog, DWLP_USER));
    try {
        if (message == WM_INITDIALOG) {
            data = reinterpret_cast<EditData*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp);
            const auto& site = data->result->site;
            const bool defaults = site.kind == SiteKind::Defaults;
            SetWindowTextW(dialog, defaults ? L"WinSCP - Default Settings" : L"WinSCP - Edit Session");
            SetDlgItemTextW(dialog, IDC_WINSCP_SITE, Wide(site.name).c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_HOST, Wide(site.connection.host).c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_PORT, std::to_wstring(site.connection.port).c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_USER, Wide(site.connection.user).c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_KEYFILE, Wide(site.connection.privateKeyFile).c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_REMOTE, Wide(site.remoteDirectory).c_str());
            SetDlgItemTextW(dialog, IDC_WINSCP_LOCAL, Wide(site.localDirectory).c_str());
            CheckDlgButton(dialog, IDC_WINSCP_AGENT, site.connection.useAgent ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(dialog, IDC_WINSCP_UPDATEDIRECTORIES, site.updateDirectories ? BST_CHECKED : BST_UNCHECKED);
            const bool stored = !site.passwordEnvelope.empty();
            CheckDlgButton(dialog, IDC_WINSCP_KEEPSECRET, stored ? BST_CHECKED : BST_UNCHECKED);
            EnableWindow(GetDlgItem(dialog, IDC_WINSCP_SITE), !defaults);
            EnableWindow(GetDlgItem(dialog, IDC_WINSCP_KEEPSECRET), stored && !defaults);
            EnableWindow(GetDlgItem(dialog, IDC_WINSCP_PASSWORD), !stored && !defaults);
            data->loading = false; return TRUE;
        }
        if (message != WM_COMMAND || !data) return FALSE;
        const auto id = LOWORD(wp), notification = HIWORD(wp);
        if (!data->loading && notification == EN_CHANGE && (id == IDC_WINSCP_HOST || id == IDC_WINSCP_PORT || id == IDC_WINSCP_USER)) {
            CheckDlgButton(dialog, IDC_WINSCP_KEEPSECRET, BST_UNCHECKED);
            EnableWindow(GetDlgItem(dialog, IDC_WINSCP_PASSWORD), data->result->site.kind != SiteKind::Defaults);
        }
        if (id == IDC_WINSCP_KEEPSECRET) {
            EnableWindow(GetDlgItem(dialog, IDC_WINSCP_PASSWORD), IsDlgButtonChecked(dialog, id) != BST_CHECKED); return TRUE;
        }
        if (id == IDC_WINSCP_ADVANCED) { AdvancedConnectionDialog(data->module, dialog, data->result->site.connection); return TRUE; }
        if (id == IDC_WINSCP_ROUTE) {
            const bool defaults = data->result->site.kind == SiteKind::Defaults;
            ProxyConnectionDialog(data->module, dialog, data->result->site.connection.proxy,
                defaults ? nullptr : &data->result->proxyPassword, &data->result->keepProxyPassword, !data->result->site.proxyPasswordEnvelope.empty(),
                &data->result->site.connection.upstreamProxy, defaults ? nullptr : &data->result->upstreamPassword,
                &data->result->keepUpstreamPassword, !data->result->site.upstreamPasswordEnvelope.empty());
            return TRUE;
        }
        if (id == IDCANCEL) { EndDialog(dialog, IDCANCEL); return TRUE; }
        if (id == IDOK) {
            auto site = data->result->site;
            if (site.kind != SiteKind::Defaults) site.name = Utf8(Text(dialog, IDC_WINSCP_SITE));
            site.connection.host = Utf8(Text(dialog, IDC_WINSCP_HOST)); site.connection.user = Utf8(Text(dialog, IDC_WINSCP_USER));
            BOOL valid = FALSE; site.connection.port = GetDlgItemInt(dialog, IDC_WINSCP_PORT, &valid, FALSE);
            if (!valid || !site.connection.port || site.connection.port > 65535) {
                MessageBoxW(dialog, L"Enter a port from 1 to 65535.", L"WinSCP", MB_OK | MB_ICONINFORMATION); return TRUE;
            }
            site.connection.privateKeyFile = Utf8(Text(dialog, IDC_WINSCP_KEYFILE));
            site.remoteDirectory = Utf8(Text(dialog, IDC_WINSCP_REMOTE)); site.localDirectory = Utf8(Text(dialog, IDC_WINSCP_LOCAL));
            site.connection.useAgent = IsDlgButtonChecked(dialog, IDC_WINSCP_AGENT) == BST_CHECKED;
            site.updateDirectories = IsDlgButtonChecked(dialog, IDC_WINSCP_UPDATEDIRECTORIES) == BST_CHECKED;
            data->result->keepPassword = IsDlgButtonChecked(dialog, IDC_WINSCP_KEEPSECRET) == BST_CHECKED;
            if (!data->result->keepPassword && site.kind != SiteKind::Defaults) {
                auto password = Text(dialog, IDC_WINSCP_PASSWORD);
                struct Wipe { std::wstring& value; ~Wipe() { volatile wchar_t* p = value.empty() ? nullptr : &value[0]; for (std::size_t i = 0; i < value.size(); ++i) p[i] = 0; } } wipe{password};
                auto bytes = Utf8(password);
                data->result->password = Secret(bytes);
                volatile char* p = bytes.empty() ? nullptr : &bytes[0]; for (std::size_t i = 0; i < bytes.size(); ++i) p[i] = 0;
            }
            if (!SameSession(site.connection, data->result->site.connection)) site.connection.fingerprint.clear();
            if (site.kind == SiteKind::Site) NewSavedSite({}, site.name);
            EncodeSites({site}); data->result->site = std::move(site); EndDialog(dialog, IDOK); return TRUE;
        }
    } catch (const std::invalid_argument& error) { Notice(dialog, error); return TRUE; }
    catch (...) { if (data) data->error = std::current_exception(); EndDialog(dialog, IDCANCEL); }
    return FALSE;
}
struct ImportData { const SessionManagerActions* actions; std::vector<SavedSite> sites; std::exception_ptr error; };
INT_PTR CALLBACK ImportProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp) {
    if (WinScpDialogHelp(dialog, message, HelpTopic::Sites)) return TRUE;
    auto* data = reinterpret_cast<ImportData*>(GetWindowLongPtrW(dialog, DWLP_USER));
    try {
        if (message == WM_INITDIALOG) {
            data = reinterpret_cast<ImportData*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp);
            EnableWindow(GetDlgItem(dialog, IDC_WINSCP_IMPORTREGISTRY), bool(data->actions->importRegistry)); return TRUE;
        }
        if (message != WM_COMMAND || !data) return FALSE;
        if (LOWORD(wp) == IDC_WINSCP_BROWSE) {
            auto path = Text(dialog, IDC_WINSCP_TARGET);
            if (data->actions->browse && data->actions->browse(dialog, path)) SetDlgItemTextW(dialog, IDC_WINSCP_TARGET, path.c_str());
            return TRUE;
        }
        if (LOWORD(wp) == IDCANCEL) { EndDialog(dialog, IDCANCEL); return TRUE; }
        if (LOWORD(wp) == IDOK || LOWORD(wp) == IDC_WINSCP_IMPORTREGISTRY) {
            try {
                auto sites = LOWORD(wp) == IDC_WINSCP_IMPORTREGISTRY ? data->actions->importRegistry(dialog) : data->actions->importFile(dialog, Text(dialog, IDC_WINSCP_TARGET));
                if (sites.empty()) throw std::invalid_argument("The selected file contains no WinSCP sessions");
                data->sites = std::move(sites); EndDialog(dialog, IDOK);
            } catch (const OperationCancelled&) {}
            catch (const std::exception& error) { Notice(dialog, error); }
            return TRUE;
        }
    } catch (...) { if (data) data->error = std::current_exception(); EndDialog(dialog, IDCANCEL); }
    return FALSE;
}
struct ManagerData {
    HINSTANCE module; std::vector<SavedSite> sites; const SessionManagerActions* actions; std::exception_ptr error;
    std::vector<std::pair<std::string, std::string>> renames;
};
void RecordRenames(ManagerData& data, const std::vector<SavedSite>& staged) {
    for (std::size_t i = 0; i < (std::min)(data.sites.size(), staged.size()); ++i)
        if (data.sites[i].name != staged[i].name) data.renames.emplace_back(data.sites[i].name, staged[i].name);
}
int Chosen(HWND dialog, const ManagerData& data) {
    const auto index = SendDlgItemMessageW(dialog, IDC_WINSCP_ITEM, CB_GETCURSEL, 0, 0);
    return index >= 0 && static_cast<std::size_t>(index) < data.sites.size() ? static_cast<int>(index) : -1;
}
void Refresh(HWND dialog, ManagerData& data, std::size_t selected = 0) {
    SendDlgItemMessageW(dialog, IDC_WINSCP_ITEM, CB_RESETCONTENT, 0, 0);
    std::wstring summary;
    for (const auto& site : data.sites) {
        auto label = site.kind == SiteKind::Defaults ? std::wstring(L"Default Settings") : Wide(site.name);
        if (site.kind == SiteKind::Folder) label += L" (folder)";
        else if (!SftpAvailable(site.protocol)) label += L" (unavailable protocol)";
        SendDlgItemMessageW(dialog, IDC_WINSCP_ITEM, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
        summary += label + L"\r\n";
    }
    if (!data.sites.empty()) {
        selected = (std::min)(selected, data.sites.size() - 1);
        SendDlgItemMessageW(dialog, IDC_WINSCP_ITEM, CB_SETCURSEL, selected, 0);
        SetDlgItemTextW(dialog, IDC_WINSCP_TARGET, Wide(data.sites[selected].name).c_str());
    } else SetDlgItemTextW(dialog, IDC_WINSCP_TARGET, L"");
    SetDlgItemTextW(dialog, IDC_WINSCP_SUMMARY, summary.empty() ? L"No saved sessions." : summary.c_str());
}
INT_PTR CALLBACK ManagerProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp) {
    if (WinScpDialogHelp(dialog, message, HelpTopic::Sites)) return TRUE;
    auto* data = reinterpret_cast<ManagerData*>(GetWindowLongPtrW(dialog, DWLP_USER));
    try {
        if (message == WM_INITDIALOG) { data = reinterpret_cast<ManagerData*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp); Refresh(dialog, *data); return TRUE; }
        if (message != WM_COMMAND || !data) return FALSE;
        const auto id = LOWORD(wp), notification = HIWORD(wp); const int selected = Chosen(dialog, *data);
        if (id == IDCANCEL) { EndDialog(dialog, IDCANCEL); return TRUE; }
        if (id == IDOK) { EncodeSites(data->sites); EndDialog(dialog, IDOK); return TRUE; }
        if (id == IDC_WINSCP_ITEM && notification == CBN_SELCHANGE) {
            if (selected >= 0) SetDlgItemTextW(dialog, IDC_WINSCP_TARGET, Wide(data->sites[static_cast<std::size_t>(selected)].name).c_str());
            return TRUE;
        }
        if (id == IDC_WINSCP_NEW || id == IDC_WINSCP_EDIT || id == IDC_WINSCP_DEFAULTS) {
            auto site = id == IDC_WINSCP_DEFAULTS ? DefaultSavedSite(data->sites) : id == IDC_WINSCP_NEW ? NewSavedSite(data->sites, "New Session") :
                selected >= 0 ? data->sites[static_cast<std::size_t>(selected)] : SavedSite{};
            if (id == IDC_WINSCP_EDIT && selected < 0) return TRUE;
            if (site.kind == SiteKind::Folder) { MessageBoxW(dialog, L"Use Name and Rename to edit a folder.", L"WinSCP", MB_OK); return TRUE; }
            const auto original = site.name;
            if (data->actions->edit(dialog, site)) {
                auto staged = data->sites;
                if (id == IDC_WINSCP_DEFAULTS) {
                    const auto existing = std::find_if(staged.begin(), staged.end(), [](const SavedSite& current) { return current.kind == SiteKind::Defaults; });
                    if (existing == staged.end()) staged.push_back(std::move(site)); else *existing = std::move(site);
                } else if (id == IDC_WINSCP_NEW) {
                    if (std::any_of(staged.begin(), staged.end(), [&](const SavedSite& current) { return data->actions->nameEqual(current.name, site.name); })) throw std::invalid_argument("A saved session already has that name");
                    staged.push_back(std::move(site));
                } else {
                    RenameSavedSite(staged, original, site.name, data->actions->nameEqual); staged[static_cast<std::size_t>(selected)] = std::move(site);
                }
                EncodeSites(staged); RecordRenames(*data, staged); data->sites.swap(staged); Refresh(dialog, *data, id == IDC_WINSCP_NEW ? data->sites.size() - 1 : static_cast<std::size_t>((std::max)(selected, 0)));
            }
            return TRUE;
        }
        if (id == IDC_WINSCP_RENAME && selected >= 0) {
            auto staged = data->sites;
            RenameSavedSite(staged, data->sites[static_cast<std::size_t>(selected)].name, Utf8(Text(dialog, IDC_WINSCP_TARGET)), data->actions->nameEqual);
            RecordRenames(*data, staged); data->sites.swap(staged);
            Refresh(dialog, *data, static_cast<std::size_t>(selected)); return TRUE;
        }
        if (id == IDC_WINSCP_NEWFOLDER) {
            auto site = NewSavedSite({}, Utf8(Text(dialog, IDC_WINSCP_TARGET))); site.kind = SiteKind::Folder;
            if (std::any_of(data->sites.begin(), data->sites.end(), [&](const SavedSite& current) { return data->actions->nameEqual(current.name, site.name); })) throw std::invalid_argument("A saved session or folder already has that name");
            data->sites.push_back(std::move(site)); Refresh(dialog, *data, data->sites.size() - 1); return TRUE;
        }
        if (id == IDC_WINSCP_DUPLICATE && selected >= 0) {
            const auto original = data->sites[static_cast<std::size_t>(selected)]; auto to = Utf8(Text(dialog, IDC_WINSCP_TARGET));
            if (to == original.name) to += " (copy)";
            std::vector<SavedSite> copies;
            for (auto site : data->sites) if (site.name == original.name || (original.kind == SiteKind::Folder && site.name.rfind(original.name + '/', 0) == 0)) copies.push_back(std::move(site));
            if (original.kind == SiteKind::Defaults) { copies[0].name = "Default Settings copy"; copies[0].kind = SiteKind::Site; }
            else RenameSavedSite(copies, original.name, to, data->actions->nameEqual);
            for (const auto& copy : copies) if (std::any_of(data->sites.begin(), data->sites.end(), [&](const SavedSite& current) { return data->actions->nameEqual(current.name, copy.name); }))
                throw std::invalid_argument("A duplicate would replace an existing saved session");
            auto staged = data->sites; staged.insert(staged.end(), copies.begin(), copies.end()); EncodeSites(staged);
            data->sites.swap(staged); Refresh(dialog, *data, data->sites.size() - copies.size()); return TRUE;
        }
        if (id == IDC_WINSCP_DELETESITE && selected >= 0) {
            const auto site = data->sites[static_cast<std::size_t>(selected)];
            if (MessageBoxW(dialog, site.kind == SiteKind::Folder ? L"Delete this folder and all its saved sessions?" : L"Delete this saved session?", L"WinSCP", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return TRUE;
            data->sites.erase(std::remove_if(data->sites.begin(), data->sites.end(), [&](const SavedSite& current) {
                return current.name == site.name || (site.kind == SiteKind::Folder && current.name.rfind(site.name + '/', 0) == 0);
            }), data->sites.end()); Refresh(dialog, *data); return TRUE;
        }
        if (id == IDC_WINSCP_IMPORT) {
            ImportData imported{data->actions, {}, {}};
            const auto result = SalDialogBoxParam(data->module, IDD_WINSCP_IMPORT, dialog, ImportProcedure, reinterpret_cast<LPARAM>(&imported));
            if (imported.error) std::rethrow_exception(imported.error);
            if (result == IDOK) { auto staged = MergeImportedSites(data->sites, imported.sites, data->actions->nameEqual); data->sites.swap(staged); Refresh(dialog, *data, data->sites.size() - imported.sites.size()); }
            return TRUE;
        }
    } catch (const OperationCancelled&) { return TRUE; }
    catch (const std::exception& error) { Notice(dialog, error); return TRUE; }
    return FALSE;
}
}
bool EditSavedSiteDialog(HINSTANCE module, HWND parent, SiteEditResult& result) {
    EditData data{module, &result, {}};
    const auto answer = SalDialogBoxParam(module, IDD_WINSCP_SITEEDIT, parent, EditProcedure, reinterpret_cast<LPARAM>(&data));
    if (data.error) std::rethrow_exception(data.error); return answer == IDOK;
}
bool SavedSessionsDialog(HINSTANCE module, HWND parent, std::vector<SavedSite>& sites, const SessionManagerActions& actions) {
    ManagerData data{module, sites, &actions, {}, {}};
    const auto answer = SalDialogBoxParam(module, IDD_WINSCP_SESSIONS, parent, ManagerProcedure, reinterpret_cast<LPARAM>(&data));
    if (data.error) std::rethrow_exception(data.error);
    if (answer == IDOK) {
        sites.swap(data.sites);
        if (actions.renamed) for (const auto& rename : data.renames) actions.renamed(rename.first, rename.second);
        return true;
    }
    return false;
}
}
