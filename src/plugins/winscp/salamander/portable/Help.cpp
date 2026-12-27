// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Frontend.h"
#include "Dialogs.h"
#include "common/SalLanguageUi.h"
#ifdef _WIN32
#include "plugindarkmode.h"
#endif
namespace winscp::sdk {
namespace {
HINSTANCE helpModule = nullptr;
CSalamanderGeneralAbstract* helpGeneral = nullptr;
#ifdef _WIN32
BOOL HostUsesDarkColors() {
    CSalamanderThemeInfo info{}; info.Size = sizeof(info);
    return helpGeneral && helpGeneral->GetThemeInfo(&info) && info.UseDarkColors;
}
#endif
void InitializePalette(HWND dialog, UINT message) {
#ifdef _WIN32
    if (message == WM_INITDIALOG) PluginDarkMode_ApplyDialogTheme(dialog);
#else
    (void)dialog; (void)message;
#endif
}
std::wstring Resource(unsigned id) {
    std::wstring text;
    if (!SPLLoadStrOwned(helpGeneral, helpModule, static_cast<int>(id), text) || text.empty())
        throw ConnectionError("Local WinSCP help is unavailable");
    return text;
}
struct HelpData { HelpTopic topic; std::exception_ptr error; };
void Page(HWND dialog) {
    const auto selected = SendDlgItemMessageW(dialog, IDC_WINSCP_HELPTOPIC, CB_GETCURSEL, 0, 0);
    if (selected >= 0 && selected < 10) SetDlgItemTextW(dialog, IDC_WINSCP_SUMMARY, Resource(IDS_WINSCP_HELP_BODY_BASE + static_cast<unsigned>(selected)).c_str());
}
INT_PTR CALLBACK HelpProcedure(HWND dialog, UINT message, WPARAM wp, LPARAM lp) {
    InitializePalette(dialog, message);
    auto* data = reinterpret_cast<HelpData*>(GetWindowLongPtrW(dialog, DWLP_USER));
    try {
        if (message == WM_HELP) return TRUE;
        if (message == WM_INITDIALOG) {
            data = reinterpret_cast<HelpData*>(lp); SetWindowLongPtrW(dialog, DWLP_USER, lp);
            for (unsigned i = 0; i < 10; ++i) SendDlgItemMessageW(dialog, IDC_WINSCP_HELPTOPIC, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Resource(IDS_WINSCP_HELP_TITLE_BASE + i).c_str()));
            SendDlgItemMessageW(dialog, IDC_WINSCP_HELPTOPIC, CB_SETCURSEL, static_cast<unsigned>(data->topic), 0); Page(dialog); return TRUE;
        }
        if (message == WM_COMMAND) {
            if (LOWORD(wp) == IDC_WINSCP_HELPTOPIC && HIWORD(wp) == CBN_SELCHANGE) { Page(dialog); return TRUE; }
            if (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL) { EndDialog(dialog, LOWORD(wp)); return TRUE; }
        }
    } catch (...) { if (data) data->error = std::current_exception(); EndDialog(dialog, IDCANCEL); }
    return FALSE;
}
}
void InitializeWinScpDialogs(HINSTANCE module, CSalamanderGeneralAbstract* general) {
    helpModule = module; helpGeneral = general;
#ifdef _WIN32
    PluginDarkMode_SetColorProvider(HostUsesDarkColors);
#endif
}
void ShowWinScpHelp(HWND parent, HelpTopic topic) {
    if (!helpModule || static_cast<unsigned>(topic) > 9) throw ConnectionError("Local WinSCP help is unavailable");
    HelpData data{topic, {}};
    const auto result = SalDialogBoxParam(helpModule, IDD_WINSCP_HELP, parent, HelpProcedure, reinterpret_cast<LPARAM>(&data));
    if (data.error) std::rethrow_exception(data.error);
    if (result == -1) throw ConnectionError("Local WinSCP help could not be opened");
}
bool WinScpDialogHelp(HWND dialog, UINT message, HelpTopic topic) noexcept {
    InitializePalette(dialog, message);
    if (message != WM_HELP) return false;
    try { ShowWinScpHelp(dialog, topic); }
    catch (...) { MessageBoxW(dialog, L"Local WinSCP help could not be opened.", L"WinSCP - Help", MB_OK | MB_ICONEXCLAMATION); }
    return true;
}
}
