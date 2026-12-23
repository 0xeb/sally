// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Win32SpawnResultChannel.h"

Win32SpawnResultChannel::~Win32SpawnResultChannel()
{
    if (View)
        UnmapViewOfFile(View);
    if (Mapping)
        CloseHandle(Mapping);
}
bool Win32SpawnResultChannel::Create()
{
    if (Mapping || View)
    {
        SetLastError(ERROR_ALREADY_INITIALIZED);
        return false;
    }
    SECURITY_ATTRIBUTES attributes{sizeof(attributes), nullptr, TRUE};
    Mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, &attributes, PAGE_READWRITE, 0, sizeof(SpawnResultRecord), nullptr);
    if (!Mapping)
        return false;
    View = static_cast<SpawnResultRecord*>(MapViewOfFile(Mapping, FILE_MAP_WRITE | FILE_MAP_READ, 0, 0, sizeof(SpawnResultRecord)));
    if (!View)
    {
        const auto error = GetLastError();
        FinishLaunch();
        SetLastError(error);
        return false;
    }
    *View = {0x31525053, 1, sizeof(SpawnResultRecord), 0, SpawnOutcome::Pending, 0, 0};
    return true;
}
std::wstring Win32SpawnResultChannel::Argument() const
{
    return L"-r" + std::to_wstring(reinterpret_cast<UINT_PTR>(Mapping));
}
void Win32SpawnResultChannel::FinishLaunch()
{
    if (Mapping)
        CloseHandle(Mapping);
    Mapping = nullptr;
}
bool Win32SpawnResultChannel::Read(SpawnResultRecord& result) const
{
    if (!View || InterlockedCompareExchange(&View->Completed, 1, 1) != 1)
        return false;
    const auto copy = *View;
    if (!IsSpawnResultRecord(copy) || copy.Outcome <= SpawnOutcome::Pending || copy.Outcome > SpawnOutcome::ExitQueryFailed ||
        (copy.Outcome == SpawnOutcome::ChildExited ? copy.Error != 0 : copy.ChildExit != 0))
        return false;
    result = copy;
    return true;
}
