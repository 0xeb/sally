// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <functional>
#include <string>
#include <vector>

class QWidget;

namespace sally::qt
{
class QtMenuBar;
struct QtMenuPopupRow;
void* OpenPluginHostWindow();
bool SetPluginButtonFlags(void* window, std::uint32_t btfFlags);
void ClosePluginHostWindow(void* window);
void ForgetPluginWindowSubclasses(void* window);
void ReleasePluginWindowMenu(void* window);
const void* PluginWindowBaseProcedure(void* window);
void RemovePluginModuleSubclasses(const void* moduleBase);
QWidget* PluginDialogOwner(void* owner);
void SetPluginWindowMessageBox(std::function<int(void* owner, const std::wstring& text, const std::wstring& caption, unsigned type)> box);
void SetPluginWindowMenuBar(std::function<QtMenuBar*(const std::vector<std::wstring>& labels,
                                                      const std::vector<std::vector<QtMenuPopupRow>>& rows, QWidget* parent)>
                                maker);
}
