// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <windows.h>
#include <functional>
#include <string>

namespace pictview
{
using CopyToPathResolver = std::function<bool(std::wstring&, int&, const std::wstring&)>;
// Initialize/release on the plugin's main UI thread. Requests own all parameters;
// cancellation/timeout never leaves a borrowed viewer or caller buffer queued.
bool InitializeCopyToPathResolver(HINSTANCE module, CopyToPathResolver resolver);
void ReleaseCopyToPathResolver();
bool ResolveCopyToDirectory(std::wstring& path, int& error, const std::wstring& sourceDirectory, DWORD timeout = 5000);
}
