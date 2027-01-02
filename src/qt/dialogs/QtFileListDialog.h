// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "common/PaneFileList.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
struct QtMenuPopupRow;

struct QtFileListContext
{
    std::function<void(const std::wstring& title, const std::wstring& text)> showError;
    std::function<void(const std::wstring& title, const std::wstring& text, std::function<void(bool yes)> answered)> askYesNo;
    std::function<void(const QPoint& screenAt, const std::wstring& text)> showHint;
    std::function<void(const std::vector<QtMenuPopupRow>& rows, const QRect& button, std::function<void(unsigned)> chosen)> openMenu;
    std::function<bool(std::wstring& name, std::uint32_t& errorTextId)> fullName;
    std::function<DWORD(const std::wstring& path)> attributes;
    std::function<void(const std::wstring& name, std::function<void(const std::wstring&)> chosen)> browse;
};

class QtFileListDialog final : public QtDialogHost
{
public:
    QtFileListDialog(const CLanguageCatalog& catalog, const PaneFileListKept& kept, QtFileListContext context,
                     const QtControlPainter& painter, QWidget* owner);
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    const PaneFileListKept& Kept() const { return kept_; }

protected:
    void Command(std::uint32_t id) override;
    void Clicked(std::uint32_t id) override;
    bool Validate() override;
    void TransferFromControls() override;

private:
    void EnableControls();
    bool Checked(std::uint32_t id) const;
    std::wstring String(std::uint32_t id) const;
    void VariablesMenu();

    const CLanguageCatalog& catalog_;
    PaneFileListKept kept_;
    QtFileListContext context_;
    bool replaceAsked_ = false;
};
}
