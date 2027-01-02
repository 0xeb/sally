// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"

#include <QTimer>

#include <functional>

namespace sally::qt
{
class QtExitingDialog final : public QtDialogHost
{
public:
    struct Callbacks
    {
        std::function<int()> running;
        std::function<void()> cancelAll;
        std::function<void()> focusNext;
    };

    QtExitingDialog(const CLanguageCatalog& catalog, const QtControlPainter& painter, QWidget* owner, Callbacks callbacks);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    void Start();

protected:
    void Command(std::uint32_t id) override;

private:
    void Tick();

    Callbacks callbacks_;
    QTimer timer_;
};
}
