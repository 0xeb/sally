// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../common/IChangeNotifier.h"
#include "../common/IClipboard.h"
#include "../common/IHttpClient.h"
#include "../common/INetworkResources.h"
#include "../common/IProcess.h"
#include "../common/IShell.h"

#include "PosixHandle.h"

#include <memory>

IProcess* GetPosixProcess();

typedef void (*SalChangeCallback)(void* context, ChangeWatchOwner owner);
std::unique_ptr<IChangeNotifier> CreatePosixChangeNotifier(SalChangeCallback onChange, void* context);
IChangeNotifier* GetPosixChangeNotifier();
void SalSetPosixChangeCallback(SalChangeCallback onChange, void* context);

#ifdef __APPLE__
std::unique_ptr<IShell> CreatePosixShell(const wchar_t* opener = L"/usr/bin/open");
#else
std::unique_ptr<IShell> CreatePosixShell(const wchar_t* opener = L"xdg-open");
#endif
IShell* GetPosixShell();

IClipboard* GetPosixClipboard();
IHttpClient* GetPosixHttpClient();
INetworkResources* GetPosixNetworkResources();
