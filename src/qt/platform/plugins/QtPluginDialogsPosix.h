// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <functional>
#include <string>
#include <vector>

class QFileDialog;
class QRect;
class QWidget;

struct SalFileDialog;

namespace sally::qt
{
struct QtPluginMenuRow;
void* OpenPluginHostWindow();
void BindPluginHostWidget(void* handle, QWidget* widget);
bool SetPluginButtonFlags(void* window, std::uint32_t btfFlags);
bool SetPluginColorButton(void* window, bool arrow);
bool SetPluginColorSample(void* window, std::uint32_t text, std::uint32_t background);
std::function<void(const std::wstring& path)> AttachFileDialogPanel(QFileDialog& dialog, const SalFileDialog& request);
bool PickPluginFolder(void* owner, const wchar_t* title, const wchar_t* start, std::wstring& chosen);
void SetPluginSubject(void* window, const std::wstring& format, const std::wstring& name, bool doubleAmpersands);
bool SetPluginStaticBold(void* window);
bool SetPluginLink(void* window, bool underline, std::function<void()> action);
void ClosePluginHostWindow(void* window);
void ForgetPluginWindowSubclasses(void* window);
void ReleasePluginWindowMenu(void* window);
const void* PluginWindowBaseProcedure(void* window);
void RemovePluginModuleSubclasses(const void* moduleBase);
bool EndRunningModelessPluginDialogs();
QWidget* PluginDialogOwner(void* owner);
void SetPluginWindowMessageBox(std::function<int(void* owner, const std::wstring& text, const std::wstring& caption, unsigned type)> box);
unsigned TrackPluginMenu(const std::vector<QtPluginMenuRow>& rows, const QRect& below, void* window);
}
