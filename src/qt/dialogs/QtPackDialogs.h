// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "common/UnpackDestination.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
struct QtPackEntry
{
    std::wstring title;
    std::wstring ext;
    bool supportsDelete = true;
};

void QtPackSubject(QtDialogHost& dialog, const std::wstring& subject, const std::wstring& name);

class QtPackDialog final : public QtDialogHost
{
public:
    QtPackDialog(const CLanguageCatalog& catalog, const std::wstring& subject, const std::wstring& name, const std::wstring& path, const std::wstring& pathAlt,
                 std::vector<QtPackEntry> packers, int preferred, bool move, const QtControlPainter& painter, QWidget* owner);
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    void SelectPath(int end);

    const std::wstring& Path() const { return path_; }
    int Packer() const { return preferred_; }
    bool Move() const { return move_; }

protected:
    void TransferFromControls() override;

private:
    void PackerChanged(int index);

    std::wstring path_, pathAlt_;
    std::vector<QtPackEntry> packers_;
    int preferred_ = -1;
    bool move_ = false;
};

class QtUnpackDialog final : public QtDialogHost
{
public:
    QtUnpackDialog(const CLanguageCatalog& catalog, const std::wstring& subject, const std::wstring& name,
                   const archives::UnpackDestination& destination, const std::wstring& mask, std::vector<QtPackEntry> unpackers, int preferred, bool deleteArchive,
                   std::function<void(const QPoint&, const std::wstring&)> showHint, const QtControlPainter& painter, QWidget* owner);
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);

    const archives::UnpackDestination& Destination() const { return destination_; }
    const std::wstring& Mask() const { return mask_; }
    int Unpacker() const { return preferred_; }
    bool DeleteArchive() const { return deleteArchive_; }

protected:
    bool Validate() override;
    void TransferFromControls() override;
    void Clicked(std::uint32_t id) override;

private:
    void EnableDeleteArchive();
    archives::UnpackDestination Draft() const;
    void ShowTarget();

    const CLanguageCatalog& catalog_;
    archives::UnpackDestination destination_;
    std::wstring mask_;
    std::vector<QtPackEntry> unpackers_;
    int preferred_ = -1;
    bool deleteArchive_ = false;
};
}
