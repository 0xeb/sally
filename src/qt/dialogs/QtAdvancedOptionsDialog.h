// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "QtDialogHost.h"
#include "common/FilterCriteria.h"

#include <functional>
#include <string>

namespace sally::qt
{
// CFilterCriteriaDialog (IDD_FINDADVANCED, "Advanced Options"): Find's and the Copy/Move dialog's
// criteria - the attributes (three-state: the indeterminate state does not care), the size at least
// and at most with their units, the time ignored, "modified during" a span or "modified from - to";
// the numbers with their up-downs, the units' names following the numbers; Reset to the defaults;
// on OK the values checked (their limits, minimum against maximum, from against to) and handed back.
class QtAdvancedOptionsDialog final : public QtDialogHost
{
public:
    // 'enableDirectory': Find's (the Copy dialog's keeps the Directory box disabled); 'showError':
    // gPrompter->ShowError
    // 'date', 'time': the pickers' formats (the short date, the time) of a local time
    QtAdvancedOptionsDialog(const CLanguageCatalog& catalog, const SalFilterCriteria& criteria, bool enableDirectory,
                            std::function<void(const std::wstring& title, const std::wstring& text)> showError,
                            std::function<std::wstring(const SYSTEMTIME&)> date, std::function<std::wstring(const SYSTEMTIME&)> time,
                            const QtControlPainter& painter, QWidget* owner);
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    const SalFilterCriteria& Criteria() const { return data_; }

protected:
    void Command(std::uint32_t id) override;
    void Clicked(std::uint32_t id) override;
    void EditUpdated(std::uint32_t id) override;
    bool Validate() override;
    void TransferFromControls() override;
    void PaintBackground(QImage& client) const override;

private:
    void TransferToControls();
    void ReadControls(SalFilterCriteria& data) const;
    void FillUnits(std::uint32_t editId, std::uint32_t comboId, bool sizes);
    void EnableControls();
    void ApplyDarkSkin(); // ApplyFilterCriteriaDialogTheme in Sally's dark mode
    std::wstring String(std::uint32_t id) const;

    const CLanguageCatalog& catalog_;
    SalFilterCriteria data_;
    bool enableDirectory_;
    std::function<void(const std::wstring&, const std::wstring&)> showError_;
};
}
