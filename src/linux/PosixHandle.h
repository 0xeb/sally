// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../common/SalWinTypes.h"

#include <string>
#include <time.h>

#ifdef __APPLE__
constexpr long UTIME_OMIT_VALUE = -2l;
#else
constexpr long UTIME_OMIT_VALUE = ((1l << 30) - 2l);
#endif

struct CSalPosixFdHandle
{
    int Fd = -1;
    std::string Path;
    bool DeleteOnClose = false;
    bool TimesSet = false;
    timespec Times[2] = {{0, UTIME_OMIT_VALUE}, {0, UTIME_OMIT_VALUE}};
};

HANDLE SalPosixWrapFd(int fd, const std::string& path = std::string(), bool deleteOnClose = false);
int SalPosixFdOf(HANDLE handle);
CSalPosixFdHandle* SalPosixFdHandleOf(HANDLE handle);
bool SalPosixCloseFdHandle(HANDLE handle);
