// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "QtDialogHost.h"
#include "common/StoredSelection.h"

namespace sally::qt
{
// CSaveSelectionDialog (IDD_SAVESELECTION): the selected names to the selection memory or the
// clipboard
class QtSaveSelectionDialog final : public QtDialogHost
{
public:
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    QtSaveSelectionDialog(const CLanguageCatalog& catalog, const QtControlPainter& painter, QWidget* owner);
    bool ToClipboard() const { return clipboard_; }

protected:
    void TransferFromControls() override;

private:
    bool clipboard_ = false;
};

// CLoadSelectionDialog (IDD_LOADSELECTION): the names from the selection memory or the clipboard
// (a source with nothing in it disabled), and what they do to the selection
class QtLoadSelectionDialog final : public QtDialogHost
{
public:
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    QtLoadSelectionDialog(const CLanguageCatalog& catalog, bool clipboardValid, bool memoryValid,
                          const QtControlPainter& painter, QWidget* owner);
    bool FromClipboard() const { return clipboard_; }
    StoredSelectionOperation Operation() const { return operation_; }

protected:
    void TransferFromControls() override;

private:
    bool clipboard_ = false;
    StoredSelectionOperation operation_ = StoredSelectionOperation::Replace;
};
}
