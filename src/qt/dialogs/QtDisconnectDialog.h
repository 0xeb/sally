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

// CDisconnectDialog (IDD_DISCONNECT): the network connections and the open plugin file systems; OK disconnects the
// selected ones, and stays open with the list read again when one refuses.
class QtDisconnectDialog final : public QtDialogHost
{
public:
    struct FileSystem
    {
        std::uintptr_t fs = 0;
        std::wstring path;
        SalIconPixels icon; // invalid: the general one
        bool active = false;
        bool own = false; // it gives no row of its own: listed last, by its name and root
    };
    struct Services
    {
        std::wstring activeDisk;                             // the active panel's path on a disk, else empty
        std::function<std::vector<FileSystem>()> fileSystems; // in the order they were opened
        std::function<bool(std::uintptr_t fs, std::uintptr_t parent)> disconnect;
        std::function<void(std::uint32_t error)> networkError;
    };

    QtDisconnectDialog(const CLanguageCatalog& catalog, Services services, const QtControlPainter& painter, QWidget* owner);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    bool Empty() const { return rows_.empty(); } // nothing to disconnect: not to be opened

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

} // namespace sally::qt
