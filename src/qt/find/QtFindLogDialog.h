// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "dialogs/QtDialogHost.h"
#include "common/find/FindLog.h"

#include <functional>
#include <string>

namespace sally::qt
{
struct QtFindLogContext
{
    std::function<void(const std::wstring& path)> focus;
    std::function<bool()> focusCurrent;
    std::function<void(const std::wstring& path)> ignore;
};

class QtFindLogDialog final : public QtDialogHost
{
public:
    QtFindLogDialog(const CLanguageCatalog& catalog, sally::find::FindLog log, QtFindLogContext context,
                    const QtControlPainter& painter, QWidget* owner);
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    bool FocusCurrent() const { return !context_.focusCurrent || context_.focusCurrent(); }

protected:
    void Command(std::uint32_t id) override;

private:
    std::wstring String(std::uint32_t id) const;
    const sally::find::FindLogItem* Current() const;
    void EnableButtons();

    const CLanguageCatalog& catalog_;
    sally::find::FindLog log_;
    QtFindLogContext context_;
};
}
