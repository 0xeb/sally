// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "QtDialogHost.h"
#include "common/PaneCopyOptions.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
struct QtCopyMoveOptionsContext
{
    PaneCopyOptions options;
    bool havePermissions = false;
    bool supportsADS = false;
    DWORD lastUsedSpeedLimit = 1024 * 1024;
    MaskFolds folds{};
    std::function<void(const std::vector<std::wstring>& rows, const QRect& button, bool keyboard, std::function<void(unsigned)> chosen)>
        openMenu;
    std::function<void(const PaneCopyOptions* defaults)> setDefaults;
    std::function<void(const std::wstring& title, const std::wstring& text)> showError;
    std::function<void(const QPoint& screenAt, const std::wstring& text)> showHint;
    std::function<std::wstring(const SYSTEMTIME&)> formatDate, formatTime;
    std::function<void(const QRect& button, bool keyboard, std::function<void(unsigned)> chosen)> openDirectoryMenu;
    std::function<bool(unsigned command, const std::wstring& text, std::wstring& path)> directoryCommand;
    std::function<void(const std::wstring& text, std::function<void(const std::wstring& path)> chosen)> browse;
};

class QtCopyMoveDialog final : public QtDialogHost
{
public:
    QtCopyMoveDialog(const CLanguageCatalog& catalog, const std::wstring& title, const std::wstring& subject,
                     const std::wstring& name, const std::wstring& target, std::vector<std::wstring>& history,
                     QtCopyMoveOptionsContext context, const QtControlPainter& painter, QWidget* owner);
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    SalAccessibleNode AccessibleSelf() const override;
    const std::wstring& Value() const { return value_; }
    const PaneCopyOptions& Options() const { return context_.options; }
    DWORD LastUsedSpeedLimit() const { return context_.lastUsedSpeedLimit; }
    bool Expanded() const { return expanded_; }
    void CaretAtStart();

protected:
    void Command(std::uint32_t id) override;
    void Clicked(std::uint32_t id) override;
    bool ForwardedKey(std::uint32_t id, int key, Qt::KeyboardModifiers modifiers) override;
    bool Validate() override;
    bool ValidateCriteria();
    void TransferFromControls() override;

private:
    void DisplayMore(bool more, bool fast);
    void SetOptionsButtonState(bool more);
    void EnableControls();
    void TransferCriteriaToWindow();
    void CriteriaFromWindow();
    void UpdateAdvancedText();
    void DropMenu(const QRect& button, bool keyboard);
    void DirectoryMenu(bool keyboard);
    void DirectoryCommand(unsigned command);
    bool Checked(std::uint32_t id) const;
    void SetChecked(std::uint32_t id, bool checked);
    std::wstring String(std::uint32_t id) const;

    const CLanguageCatalog& catalog_;
    std::wstring value_;
    std::vector<std::wstring>& history_;
    QtCopyMoveOptionsContext context_;
    int spacerHeight_ = 0;
    bool expanded_ = true;
};
}
