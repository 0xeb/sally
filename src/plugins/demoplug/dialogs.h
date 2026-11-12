// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

//****************************************************************************
//
// Copyright (c) 2023 Open Salamander Authors
//
// This is a part of the Open Salamander SDK library.
//
//****************************************************************************

#pragma once
#include "command_actions.h"
#include "configuration_state.h"

//****************************************************************************
//
// CCommonDialog
//
// Dialog centered relative to the parent
//

class CCommonDialog : public CDialog
{
protected:
    sally::plugin_actions::ActionCallGate::Lease Admission{sally::demo_actions::Calls()};
public:
    INT_PTR Execute() { return Admission ? CDialog::Execute() : -1; }
    HWND Create() { return Admission ? CDialog::Create() : nullptr; }
    CCommonDialog(HINSTANCE hInstance, int resID, HWND hParent, CObjectOrigin origin = ooStandard);
    CCommonDialog(HINSTANCE hInstance, int resID, int helpID, HWND hParent, CObjectOrigin origin = ooStandard);

protected:
    INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);

    virtual void NotifDlgJustCreated();
};

//
// ****************************************************************************
// CCommonPropSheetPage
//

class CCommonPropSheetPage : public CPropSheetPage
{
    sally::plugin_actions::ActionCallGate::Lease Admission{sally::demo_actions::Calls()};
public:
    CCommonPropSheetPage(const wchar_t* title, HINSTANCE modul, int resID,
                         DWORD flags /* = PSP_USETITLE*/, HICON icon,
                         CObjectOrigin origin = ooStatic)
        : CPropSheetPage(title, modul, resID, flags, icon, origin) {}
    CCommonPropSheetPage(const wchar_t* title, HINSTANCE modul, int resID, UINT helpID,
                         DWORD flags /* = PSP_USETITLE*/, HICON icon,
                         CObjectOrigin origin = ooStatic)
        : CPropSheetPage(title, modul, resID, helpID, flags, icon, origin) {}

protected:
    virtual void NotifDlgJustCreated();
};

//
// ****************************************************************************
// CConfigPageFirst
//

class CConfigPageFirst : public CCommonPropSheetPage
{
    sally::demo_actions::ConfigurationValues& Values;
public:
    explicit CConfigPageFirst(sally::demo_actions::ConfigurationValues& values);

    virtual void Validate(CTransferInfo& ti); // prevent any portion of the data transfer when an error occurs
    virtual void Transfer(CTransferInfo& ti);
};

//
// ****************************************************************************
// CConfigPageSecond
//

class CConfigPageSecond : public CCommonPropSheetPage
{
    sally::demo_actions::ConfigurationValues& Values;
public:
    explicit CConfigPageSecond(sally::demo_actions::ConfigurationValues& values);

    virtual void Transfer(CTransferInfo& ti);
};

//
// ****************************************************************************
// CConfigPageViewer
//

class CConfigPageViewer : public CCommonPropSheetPage
{
    sally::demo_actions::ConfigurationValues& Values;
public:
    explicit CConfigPageViewer(sally::demo_actions::ConfigurationValues& values);

    virtual void Transfer(CTransferInfo& ti);
};

//
// ****************************************************************************
// CConfigDialog
//

class CConfigDialog : public CPropertyDialog
{
protected:
    sally::plugin_actions::ActionCallGate::Lease Admission{sally::demo_actions::Calls()};
    CConfigPageFirst PageFirst;
    CConfigPageSecond PageSecond;
    CConfigPageViewer PageViewer;

public:
    CConfigDialog(HWND parent, sally::demo_actions::ConfigurationValues& values);
    INT_PTR Execute() { return Admission ? CPropertyDialog::Execute() : -1; }
};

//
// ****************************************************************************
// CPathDialog
//

class CPathDialog : public CCommonDialog
{
public:
    std::wstring* Path;
    BOOL* FilePath; // pointer to an external BOOL value (in/out) - TRUE/FALSE - path to a file/directory

public:
    CPathDialog(HWND parent, std::wstring& path, BOOL* filePath);

    virtual void Transfer(CTransferInfo& ti);

protected:
    virtual INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
};

//****************************************************************************
//
// CCtrlExampleDialog
//

class CCtrlExampleDialog : public CCommonDialog
{
public:
    CCtrlExampleDialog(HWND hParent);

    //    virtual void Transfer(CTransferInfo &ti);

protected:
    virtual INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
    BOOL CreateChilds();
    sally::plugin_actions::DialogActionWindow Commands;
    unsigned ForwardedAction = 0;
    SallyActionOriginV1 ActionInputOrigin{};
    bool ActionInputCaptured = false;
    void InitializeActions();

protected:
    BOOL TimerStarted;
    std::wstring StringTemplate;
    CGUIStaticTextAbstract* Text;
    CGUIStaticTextAbstract* CachedText;
    CGUIProgressBarAbstract* Progress;
    CGUIProgressBarAbstract* Progress2;
    DWORD ProgressNumber;
    DWORD LastTickCount;
};
