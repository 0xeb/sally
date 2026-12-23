// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"

#include <cstdint>
#include <string>

namespace sally::qt
{
class QtDialogListView;
class QtDialogToolbarHeader;
class QtPluginHost;
class QtMenuBar;
struct QtMenuFontSpec;

class QtPluginsManagerDialog final : public QtDialogHost
{
public:
    QtPluginsManagerDialog(const CLanguageCatalog& catalog, QtPluginHost& host, const QtControlPainter& painter,
                           const QtMenuFontSpec& envFont, QtMenuBar* menus, QWidget* owner);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    bool Changed() const { return changed_; }
    bool autoSave = true;
    const std::wstring& FocusModule() const { return focusModule_; }
    std::function<bool(uint16_t)> namedKeyReserved;
    std::function<uint16_t(const std::wstring&, int)> pluginKey;
    std::function<bool(const std::wstring&, const std::vector<std::pair<int, uint16_t>>&, bool)> editPluginKeys;

protected:
    void Command(std::uint32_t id) override;
    void Clicked(std::uint32_t id) override;

private:
    std::wstring String(std::uint32_t id) const;
    void Refresh(int select);
    void SelectionChanged();
    void Run(std::uint32_t id);
    void MovePlugin(bool up);
    void AddPlugins();
    void TestAll();
    void ContextMenu(const QPoint& position);
    bool AskYesNo(const std::wstring& text);
    void Info(const std::wstring& text);
    int Selected() const;

    const CLanguageCatalog& catalog_;
    QtPluginHost& host_;
    const QtMenuFontSpec& envFont_;
    QtMenuBar* menus_;
    std::wstring focusModule_;
    QtDialogListView* list_ = nullptr;
    QtDialogToolbarHeader* header_ = nullptr;
    std::wstring headerFormat_, showInBarFormat_, showInDriveFormat_;
    bool changed_ = false;
    bool busy_ = false;
};
}
