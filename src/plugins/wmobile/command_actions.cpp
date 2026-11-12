// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "precomp.h"
#include "command_actions.h"
#include <cwchar>
namespace sally::wmobile_actions
{
plugin_actions::ActionCallGate& Calls()
{
    static plugin_actions::ActionCallGate gate;
    return gate;
}
std::optional<plugin_actions::DialogActionIdentity> Lookup(const wchar_t* context, unsigned command)
{
    if (!context || std::wcscmp(context, L"attributes")) return {};
    if (command == SetCurrent) return plugin_actions::DialogActionIdentity{L"attributes.current-time", SetCurrent, SetCurrent};
    if (command == Palette) return plugin_actions::DialogActionIdentity{L"attributes.palette", SALLY_ACTION_ADAPTER_PALETTE, Palette};
    return {};
}
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t* context, std::uint64_t adapter)
{
    return Lookup(context, adapter == SALLY_ACTION_ADAPTER_PALETTE ? Palette : adapter <= UINT_MAX ? static_cast<unsigned>(adapter) : 0);
}
namespace
{
bool CurrentTimeAvailable(HWND owner)
{
    if (!IsWindowEnabled(GetDlgItem(owner, IDC_ATTR_CURRENT))) return false;
    for (const auto id : {IDC_ATTR_MODIFIED_DATE, IDC_ATTR_CREATED_DATE, IDC_ATTR_ACCESSED_DATE})
    {
        SYSTEMTIME value{};
        const auto date = GetDlgItem(owner, id), time = GetDlgItem(owner, id + 1);
        if (IsWindow(date) && IsWindow(time) && DateTime_GetSystemtime(date, &value) == GDT_VALID) return true;
    }
    return false;
}

SallyActionStatusV1 SetCurrentTime(HWND owner)
{
    if (!CurrentTimeAvailable(owner)) return SALLY_ACTION_UNAVAILABLE;
    SYSTEMTIME current{}; GetLocalTime(&current);
    for (const auto pair : {std::make_pair(GetDlgItem(owner, IDC_ATTR_MODIFIED_DATE), GetDlgItem(owner, IDC_ATTR_MODIFIED_TIME)), std::make_pair(GetDlgItem(owner, IDC_ATTR_CREATED_DATE), GetDlgItem(owner, IDC_ATTR_CREATED_TIME)),
        std::make_pair(GetDlgItem(owner, IDC_ATTR_ACCESSED_DATE), GetDlgItem(owner, IDC_ATTR_ACCESSED_TIME))})
    {
        SYSTEMTIME value{};
        if (IsWindow(pair.first) && IsWindow(pair.second) && DateTime_GetSystemtime(pair.first, &value) == GDT_VALID)
        {
            DateTime_SetSystemtime(pair.first, GDT_VALID, &current);
            DateTime_SetSystemtime(pair.second, GDT_VALID, &current);
        }
    }
    return SALLY_ACTION_OK;
}

sally::plugin_actions::ActionState::Fields ActionSnapshot(HWND owner)
{
    auto fields = sally::plugin_actions::DialogActionWindow::Controls(owner,
        {IDC_ARCHIVE, IDC_READONLY, IDC_HIDDEN, IDC_SYSTEM, IDC_RECURSESUBDIRS, IDC_ATTR_CURRENT});
    for (const auto id : {IDC_ATTR_MODIFIED_DATE, IDC_ATTR_MODIFIED_TIME, IDC_ATTR_CREATED_DATE, IDC_ATTR_CREATED_TIME,
        IDC_ATTR_ACCESSED_DATE, IDC_ATTR_ACCESSED_TIME})
    {
        SYSTEMTIME value{};
        const auto control = GetDlgItem(owner, id);
        const auto status = IsWindow(control) ? DateTime_GetSystemtime(control, &value) : GDT_ERROR;
        std::wstring text;
        if (status == GDT_VALID)
            for (const auto part : {value.wYear, value.wMonth, value.wDayOfWeek, value.wDay, value.wHour, value.wMinute, value.wSecond, value.wMilliseconds})
                text += std::to_wstring(part) + L":";
        fields.push_back({static_cast<unsigned>(id), static_cast<std::uint64_t>(status), std::move(text)});
    }
    return fields;
}
}
bool AttributeCommands::Initialize(HWND owner, const wchar_t* paletteLabel)
{
    Window.TrackDateTimeWrites();
    return Window.Initialize(plugin_actions::GetConnection(), owner, L"attributes", paletteLabel, Palette,
        Lookup, Adapter, [owner] { return ActionSnapshot(owner); },
        [owner](unsigned command) { return command == SetCurrent && CurrentTimeAvailable(owner); },
        [owner](unsigned command) { return command == SetCurrent ? SetCurrentTime(owner) : SALLY_ACTION_MISSING; });
}

}
#if defined(_M_IX86)
#pragma comment(linker, "/EXPORT:SallyPluginConnectActionsV1=_SallyPluginConnectActionsV1@16")
#endif
extern "C" SallyActionStatusV1 SALLY_ACTION_CALL SallyPluginConnectActionsV1(const SallyActionHostV1* host, std::uint64_t connection, SallyActionPluginV1* plugin)
{
    return sally::plugin_actions::Connect(host, connection, plugin);
}
