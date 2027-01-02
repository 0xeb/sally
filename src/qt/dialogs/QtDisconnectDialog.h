// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"

#include "common/DisconnectRows.h"
#include "common/ui/IconPixels.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
class QtDialogListView;

class QtDisconnectDialog final : public QtDialogHost
{
public:
    struct FileSystem
    {
        std::uintptr_t fs = 0;
        std::wstring path;
        SalIconPixels icon;
        bool active = false;
        bool own = false;
    };
    struct Services
    {
        std::wstring activeDisk;
        std::function<std::vector<FileSystem>()> fileSystems;
        std::function<bool(std::uintptr_t fs, std::uintptr_t parent)> disconnect;
        std::function<void(std::uint32_t error)> networkError;
    };

    QtDisconnectDialog(const CLanguageCatalog& catalog, Services services, const QtControlPainter& painter, QWidget* owner);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    bool Empty() const { return rows_.empty(); }

protected:
    void Command(std::uint32_t id) override;

private:
    void Refresh();
    void Changed();
    void Disconnect();
    std::wstring Text(std::uint32_t id) const;

    const CLanguageCatalog& catalog_;
    Services services_;
    QtDialogListView* list_ = nullptr;
    std::vector<sally::disconnect::Row> rows_;
    bool changing_ = false;
    bool disconnecting_ = false;
};

}
