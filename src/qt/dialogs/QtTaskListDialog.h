// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "QtTaskListSource.h"

#include <string>
#include <vector>

class QTimer;

namespace sally::qt
{
class QtDialogListBox;

class QtTaskListDialog final : public QtDialogHost
{
public:
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    QtTaskListDialog(const CLanguageCatalog& catalog, QtTaskListSource& registry, const QtControlPainter& painter,
                     QWidget* owner);

    void Command(std::uint32_t id) override;

private:
    std::wstring String(unsigned id) const;
    void Refresh();
    void DrawRow(QImage& image, const QRect& r, int row, bool selected, bool focused) const;
    int SelectedPid() const;
    void Ask(unsigned text, sally::tasks::TaskCommand command, int pid);
    void ListAfterAnswer();

    const CLanguageCatalog& catalog_;
    QtTaskListSource& registry_;
    QtDialogListBox* list_ = nullptr;
    QTimer* timer_ = nullptr;
    std::vector<std::wstring> lines_;
    std::uint64_t generation_ = 0;
};
}
