// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "dialogs.h"
#include "output.h"
#include "renderer.h"
#include "mmviewer.h"

#include "mmviewer.rh"
#include "mmviewer.rh2"
#include "lang\lang.rh"

//****************************************************************************
//
// CCommonDialog
//

CCommonDialog::CCommonDialog(HINSTANCE hInstance, int resID, HWND hParent, CObjectOrigin origin)
    : CDialog(hInstance, resID, hParent, origin)
{
}

INT_PTR
CCommonDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        // horizontal and vertical centering of the dialog to the parent
        if (Parent != NULL)
            SalGeneral->MultiMonCenterWindow(HWindow, Parent, TRUE);
        break; // want focus from DefDlgProc
    }
    }
    return CDialog::DialogProc(uMsg, wParam, lParam);
}

void CCommonDialog::NotifDlgJustCreated()
{
    SalamanderGUI->ArrangeHorizontalLines(HWindow);
}

//****************************************************************************
//
// CAboutDialog
//

CAboutDialog::CAboutDialog(HWND hParent)
    : CCommonDialog(HLanguage, IDD_ABOUT, hParent)
{
}

INT_PTR
CAboutDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CAboutDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    if (uMsg == WM_COMMAND && NamedActions.Route(LOWORD(wParam))) return TRUE;
    switch (uMsg)
    {
    case WM_INITDIALOG:
    {
        // insert the current version
        const std::wstring titleFormat = SPLGetDlgItemTextOwned(HWindow, IDC_ABOUT_TITLE);
        const std::wstring title = SPLFormatStringOwned(titleFormat.c_str(),
                                                        _CRT_WIDE(VERSINFO_VERSION));
        SetDlgItemTextW(HWindow, IDC_ABOUT_TITLE, title.c_str());
        SetDlgItemTextW(HWindow, IDC_ABOUT_COPYRIGHT, _CRT_WIDE(VERSINFO_COPYRIGHT));
        // the plugin name and version will be bold
        SalamanderGUI->AttachStaticText(HWindow, IDC_ABOUT_TITLE, STF_BOLD);
        SalamanderGUI->AttachStaticText(HWindow, IDC_ABOUT_DEPRO, STF_BOLD);

        SendDlgItemMessage(HWindow, IDC_MAIN_ICON, STM_SETIMAGE, IMAGE_ICON,
                           (LPARAM)LoadIcon(DLLInstance, MAKEINTRESOURCE(IDI_MAIN)));
        SendDlgItemMessage(HWindow, IDC_DISKEXPLORER_ICON, STM_SETIMAGE, IMAGE_ICON,
                           (LPARAM)LoadIcon(DLLInstance, MAKEINTRESOURCE(IDI_DISKEXPLORER)));

        CGUIHyperLinkAbstract* hl;
        hl = SalamanderGUI->AttachHyperLink(HWindow, IDC_ABOUT_EMAIL, STF_UNDERLINE | STF_HYPERLINK_COLOR);
        if (hl != NULL)
        {
            if (sally::plugin_actions::GetConnection()) hl->SetActionPostCommand(IDC_ABOUT_EMAIL);
            else hl->SetActionOpen(L"mailto:tomas@tjelinek.com");
        }

        hl = SalamanderGUI->AttachHyperLink(HWindow, IDC_ABOUT_WWW, STF_UNDERLINE | STF_HYPERLINK_COLOR);
        if (hl != NULL)
        {
            if (sally::plugin_actions::GetConnection()) hl->SetActionPostCommand(IDC_ABOUT_WWW);
            else hl->SetActionOpen(L"https://www.tjelinek.com/");
        }

        const auto result = CCommonDialog::DialogProc(uMsg, wParam, lParam);
        if (sally::plugin_actions::GetConnection())
        {
            const auto label = LangStr(IDS_COMMAND_PALETTE);
            const bool ready = NamedActions.Initialize(sally::plugin_actions::GetConnection(), HWindow,
                L"about", label.c_str(), sally::mmviewer::PaletteCommand,
                sally::mmviewer::ContextCommand, sally::mmviewer::ContextAdapter,
                [this] { return sally::plugin_actions::DialogActionWindow::Controls(HWindow, {IDC_ABOUT_EMAIL, IDC_ABOUT_WWW}); },
                [](unsigned command) { return command == IDC_ABOUT_EMAIL || command == IDC_ABOUT_WWW; },
                [](unsigned command) {
                    ExecuteFile(command == IDC_ABOUT_EMAIL ? L"mailto:tomas@tjelinek.com" : L"https://www.tjelinek.com/");
                    return SALLY_ACTION_OK;
                });
            if (!ready) EndDialog(HWindow, IDCANCEL);
        }
        return result;
    }
    }
    return CCommonDialog::DialogProc(uMsg, wParam, lParam);
}
