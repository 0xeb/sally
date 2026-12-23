// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
struct QtChangeDirDialogContext
{
    std::vector<std::wstring>* history = nullptr;
    std::function<bool(const std::wstring&, const std::wstring&)> equalNoCase;
    std::function<void(const QPoint&, const std::wstring&)> showHint;
    bool pluginPanel = false;
    std::function<void(const QRect& button, bool keyboard, std::function<void(unsigned)> chosen)> openDirectoryMenu;
    std::function<bool(unsigned command, const std::wstring& text, std::wstring& path)> directoryCommand;
    std::function<void(const std::wstring& text, std::function<void(const std::wstring& path)> chosen)> browse;
};

class QtChangeDirDialog final : public QtDialogHost
{
public:
    QtChangeDirDialog(const CLanguageCatalog& catalog, const std::wstring& path, QtChangeDirDialogContext context,
                      const QtControlPainter& painter, QWidget* owner);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    const std::wstring& Path() const { return path_; }
    bool SendDirectlyToPlugin() const { return sendToPlugin_; }

protected:
    void Command(std::uint32_t id) override;
    bool ForwardedKey(std::uint32_t id, int key, Qt::KeyboardModifiers modifiers) override;
    void TransferFromControls() override;

private:
    void DirectoryMenu(bool keyboard);
    void DirectoryCommand(unsigned command);

    const CLanguageCatalog& catalog_;
    QtChangeDirDialogContext context_;
    std::wstring path_;
    bool sendToPlugin_ = false;
};
}
