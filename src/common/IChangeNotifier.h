// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"

struct ChangeNotifierResult
{
    bool success;
    DWORD errorCode;

    static ChangeNotifierResult Ok() { return {true, ERROR_SUCCESS}; }
    static ChangeNotifierResult Error(DWORD err) { return {false, err}; }
    bool atCapacity() const { return !success && errorCode == ERROR_NO_MORE_ITEMS; }
};

using ChangeWatchOwner = void*;

class IChangeNotifier
{
public:
    virtual ~IChangeNotifier() = default;

    virtual ChangeNotifierResult AddWatch(ChangeWatchOwner owner,
                                          const wchar_t* path,
                                          bool registerDeviceNotification) = 0;

    virtual ChangeNotifierResult ChangeWatch(ChangeWatchOwner owner,
                                            const wchar_t* path,
                                            bool registerDeviceNotification) = 0;

    virtual ChangeNotifierResult RemoveWatch(ChangeWatchOwner owner) = 0;

    virtual void SuspendNotifications() = 0;
    virtual void ResumeNotifications() = 0;
};

extern IChangeNotifier* gChangeNotifier;

IChangeNotifier* GetWin32ChangeNotifier();
