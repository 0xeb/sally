// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "common/PaneCompareDirs.h"

#include <functional>
#include <string>

namespace sally::qt
{
using QtCompareDirsOptions = PaneCompareDirsOptions;

struct QtCompareDirsEnabled
{
    bool byTime = true, bySize = true, byAttrs = true, byContent = true, subdirs = true, subdirsAttr = true;
};

struct QtCompareDirsContext
{
    std::function<void(const std::wstring& title, const std::wstring& text)> showError;
    std::function<void(const QPoint& screenAt, const std::wstring& text)> showHint;
};

class QtCompareDirsDialog final : public QtDialogHost
{
public:
    QtCompareDirsDialog(const CLanguageCatalog& catalog, const QtCompareDirsOptions& options, const QtCompareDirsEnabled& enabled,
                        QtCompareDirsContext context, const QtControlPainter& painter, QWidget* owner);
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    const QtCompareDirsOptions& Options() const { return options_; }
    bool Expanded() const { return expanded_; }

protected:
    void Command(std::uint32_t id) override;
    void Clicked(std::uint32_t id) override;
    bool Validate() override;
    void TransferFromControls() override;

private:
    void DisplayMore(bool more);
    void EnableControls();
    bool Checked(std::uint32_t id) const;
    void SetChecked(std::uint32_t id, bool checked);
    std::wstring String(std::uint32_t id) const;
    bool ValidateMask(std::uint32_t box, std::uint32_t edit);

    const CLanguageCatalog& catalog_;
    QtCompareDirsOptions options_;
    QtCompareDirsEnabled enabled_;
    QtCompareDirsContext context_;
    bool expanded_ = true;
    int spacerHeight_ = 0;
};
}
