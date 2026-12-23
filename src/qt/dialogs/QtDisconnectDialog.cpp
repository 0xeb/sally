// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtDisconnectDialog.h"
#include "QtDialogControls.h"
#include "../platform/QtNetworkServices.h"

#include "common/PathModel.h"
#include "lang/lang.rh"
#include "texts.rh2"

#include <QFile>
#include <QPointer>
#include <QTimer>

namespace sally::qt
{
namespace
{
using sally::disconnect::Row;
using sally::disconnect::RowKind;

// CreateImageList's: CONNECTION_ICON_NETWORK, _PLUGIN, _ACCESSIBLE, _INACCESSIBLE; the plugins' own follow
enum ConnectionIcon
{
    NetworkIcon,
    PluginIcon,
    AccessibleIcon,
    InaccessibleIcon
};

SalIconPixels Stock(const char* name)
{
    SalIconPixels icon;
    QFile file(QStringLiteral(":/sally/stock/") + QString::fromLatin1(name));
    if (file.open(QIODevice::ReadOnly))
    {
        const QByteArray data = file.readAll();
        ReadIcoFrame(reinterpret_cast<const unsigned char*>(data.constData()), static_cast<size_t>(data.size()), 16, icon);
    }
    return icon;
}
} // namespace

const SalLangDialog* QtDisconnectDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_DISCONNECT);
}

std::wstring QtDisconnectDialog::Text(std::uint32_t id) const
{
    std::wstring s;
    catalog_.FindString(id, s);
    return s;
}

QtDisconnectDialog::QtDisconnectDialog(const CLanguageCatalog& catalog, Services services, const QtControlPainter& painter,
                                       QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), catalog_(catalog), services_(std::move(services))
{
    list_ = ReplaceControl<QtDialogListView>(IDC_DISCONNECT_LIST); // the host makes no list view by itself
    if (list_ != nullptr)
    {
        list_->InsertColumn(Text(IDS_DISCONNECT_NAME), false);
        list_->InsertColumn(Text(IDS_DISCONNECT_PATH), false);
        list_->SetFullRowSelect(true);
        list_->SetDisplayInfo(
            [this](int item, int column) {
                if (item < 0 || static_cast<size_t>(item) >= rows_.size())
                    return std::wstring();
                const Row& row = rows_[static_cast<size_t>(item)];
                return column == 0 ? row.name : row.path;
            },
            [this](int item) { return item >= 0 && static_cast<size_t>(item) < rows_.size() ? rows_[static_cast<size_t>(item)].icon : -1; });
        list_->SetItemIndent([this](int item) {
            return item >= 0 && static_cast<size_t>(item) < rows_.size() && rows_[static_cast<size_t>(item)].kind != RowKind::Group ? 1 : 0;
        });
        list_->SetOnChanged([this] { Changed(); });
        list_->SetOnDoubleClick([this](int) {
            if (QtDialogControl* ok = Control(1); ok != nullptr && ok->Enabled())
                Command(1);
        });
    }
    Refresh();
}

void QtDisconnectDialog::Refresh()
{
    const PathFlavor flavor = NativePathFlavor();
    const auto activeIs = [&](const std::wstring& root) {
        return !services_.activeDisk.empty() && !root.empty() &&
               PathsHaveTheSameRoot(flavor, services_.activeDisk.c_str(), root.c_str());
    };
    std::vector<SalIconPixels> icons = {Stock("drive-network"), Stock("compressed-folder"), Stock("drive-network"), Stock("drive-network-disconnected")};
    rows_.clear();
    for (const bool remembered : {false, true})
    {
        std::vector<QtNetworkConnection> connections;
        const std::uint32_t error = QtPlatformNetworkConnections(remembered, connections);
        if (error != 0)
        {
            if (services_.networkError)
                services_.networkError(error);
            continue;
        }
        for (const QtNetworkConnection& connection : connections)
        {
            Row row;
            row.deviceless = connection.local.empty();
            if (remembered && row.deviceless)
                continue;
            row.icon = remembered && !QtPlatformDriveLetterPresent(connection.local) ? InaccessibleIcon : AccessibleIcon;
            row.name = row.deviceless ? Text(IDS_NETWORK_NONE) : connection.local;
            row.path = connection.remote;
            row.active = activeIs(row.deviceless ? connection.remote : connection.local);
            sally::disconnect::InsertNetworkRow(rows_, std::move(row), remembered);
        }
    }
    const auto heading = [this](size_t at, int icon, std::uint32_t text) {
        Row group;
        group.kind = RowKind::Group;
        group.icon = icon;
        group.name = Text(text);
        rows_.insert(rows_.begin() + static_cast<std::ptrdiff_t>(at), std::move(group));
    };
    if (!rows_.empty())
        heading(0, NetworkIcon, IDS_NETWORK_NETWORK);

    const size_t plugins = rows_.size();
    const std::vector<FileSystem> open = services_.fileSystems ? services_.fileSystems() : std::vector<FileSystem>();
    for (const bool own : {false, true})
    {
        for (const FileSystem& fs : open)
        {
            if (fs.own != own)
                continue;
            Row row;
            row.kind = RowKind::Plugin;
            row.icon = PluginIcon;
            if (fs.icon.IsValid())
            {
                row.icon = static_cast<int>(icons.size());
                icons.push_back(fs.icon);
            }
            row.path = fs.path;
            row.active = fs.active;
            row.fs = fs.fs;
            rows_.push_back(std::move(row));
        }
        if (!own)
            sally::disconnect::NumberEqualPaths(rows_, plugins);
    }
    if (rows_.size() > plugins)
        heading(plugins, PluginIcon, IDS_NETWORK_PLUGINS);

    if (list_ == nullptr)
        return;
    changing_ = true;
    list_->SetItemCount(0); // no selection left of the rows before
    list_->SetSmallImages(std::move(icons));
    list_->SetItemCount(static_cast<int>(rows_.size()));
    if (const int first = sally::disconnect::FirstSelected(rows_); first >= 0)
        list_->SetItemState(first, true, true);
    list_->SetColumnWidth(0, -2); // LVSCW_AUTOSIZE_USEHEADER
    list_->SetColumnWidth(1, -2);
    changing_ = false;
    Changed();
}

void QtDisconnectDialog::Changed()
{
    if (list_ == nullptr || changing_)
        return;
    changing_ = true;
    for (size_t i = 0; i < rows_.size(); i++) // a heading is never selected
        if (rows_[i].kind == RowKind::Group && list_->Selected(static_cast<int>(i)))
            list_->SetItemState(static_cast<int>(i), list_->FocusedItem() == static_cast<int>(i), false);
    changing_ = false;
    if (QtDialogControl* ok = Control(1))
        ok->SetEnabled(list_->SelectedCount() > 0);
}

void QtDisconnectDialog::Disconnect()
{
    const QPointer<QtDisconnectDialog> self(this);
    const std::uintptr_t window = static_cast<std::uintptr_t>(winId());
    std::vector<Row> chosen;
    for (size_t i = 0; list_ != nullptr && i < rows_.size(); i++)
        if (list_->Selected(static_cast<int>(i)) && rows_[i].kind != RowKind::Group)
            chosen.push_back(rows_[i]);
    for (const Row& row : chosen)
    {
        const bool gone = row.kind == RowKind::Plugin
                              ? !services_.disconnect || services_.disconnect(row.fs, window)
                              : QtPlatformDisconnectNetworkDrive(window, row.deviceless ? row.path : row.name,
                                                                 row.deviceless ? std::wstring() : row.path);
        if (self == nullptr)
            return; // Sally closed meanwhile
        if (!gone)
        {
            disconnecting_ = false;
            Refresh(); // those already disconnected are no longer listed
            return;
        }
    }
    disconnecting_ = false;
    End(1);
}

void QtDisconnectDialog::Command(std::uint32_t id)
{
    if (disconnecting_)
        return;
    if (id == 1) // IDOK
    {
        // once the key or click is answered: the system or a plugin may ask the user
        disconnecting_ = true;
        QTimer::singleShot(0, this, [this] { Disconnect(); });
        return;
    }
    QtDialogHost::Command(id);
}

} // namespace sally::qt
