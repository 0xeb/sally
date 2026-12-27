// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../actions/DialogActionWindow.h"

namespace sally::plugin_actions
{
bool DialogActionWindow::Initialize(std::shared_ptr<const ActionConnection> connection, HWND endpoint,
                                    const wchar_t* context, const wchar_t* paletteLabel, unsigned paletteCommand,
                                    CommandLookup byCommand, AdapterLookup byAdapter, Snapshot snapshot,
                                    Availability available, Execution execute, bool fileDialog, ExtraKey extraKey,
                                    bool keyboardHooks, bool  )
{
    Close();
    Window = endpoint;
    Context = context ? context : L"";
    PaletteLabel = paletteLabel ? paletteLabel : L"";
    PaletteAction = paletteCommand;
    LookupCommand = std::move(byCommand);
    LookupAdapter = std::move(byAdapter);
    Read = std::move(snapshot);
    CanRun = std::move(available);
    Run = std::move(execute);
    FileDialog = fileDialog;
    EligibleKey = std::move(extraKey);
    KeyboardHooks = keyboardHooks;
    (void)connection;
    return true;
}

void DialogActionWindow::Close() noexcept
{
    Window = nullptr;
    Root = nullptr;
    Composition = nullptr;
    Popup = false;
    SystemPopup = false;
    MenuCaptured = false;
    InvocationOriginValid = false;
}

bool DialogActionWindow::SetContext(const wchar_t* context)
{
    Context = context ? context : L"";
    return true;
}

void DialogActionWindow::Observe() noexcept {}
void DialogActionWindow::Invalidate() noexcept {}

bool DialogActionWindow::Route(unsigned command, const SallyActionOriginV1*  )
{
    if (!LookupCommand || !LookupCommand(Context.c_str(), command))
        return false;
    if (command != PaletteAction && Run && (!CanRun || CanRun(command)))
        Run(command);
    return true;
}

bool DialogActionWindow::CaptureMenu(SallyActionOriginV1& origin)
{
    origin = {};
    origin.Size = sizeof(origin);
    origin.Version = SALLY_ACTIONS_ABI_V1;
    origin.Source = SALLY_ACTION_SOURCE_MENU;
    Popup = true;
    return true;
}

std::optional<std::uint64_t> DialogActionWindow::BeginModal()
{
    return std::uint64_t{1};
}

bool DialogActionWindow::EndModal(std::uint64_t  ) noexcept
{
    return true;
}

void DialogActionWindow::SuspendChildInputs() noexcept {}
void DialogActionWindow::RefreshInputs() noexcept {}

bool DialogActionWindow::HandleMessage(const MSG&  ) noexcept
{
    return false;
}

bool DialogActionWindow::CopyInvocationOrigin(SallyActionOriginV1& origin) const noexcept
{
    if (!InvocationOriginValid)
        return false;
    origin = InvocationOrigin;
    return true;
}

std::wstring DialogActionWindow::MenuLabel(unsigned  , const wchar_t* label, const wchar_t*  ) const
{
    return label ? label : L"";
}

bool DialogActionWindow::OnThisThread(HWND window) noexcept { return window != nullptr; }

ActionState::Fields DialogActionWindow::Controls(HWND  , std::initializer_list<unsigned>  )
{
    return {};
}
}
