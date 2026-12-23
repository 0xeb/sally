// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "common/ui/IconPixels.h"

#include <QImage>

#include <functional>
#include <string>

namespace sally::qt
{
class QtChangeIconDialog final : public QtDialogHost
{
public:
    using Browse = std::function<void(QWidget* owner, const std::wstring& start, std::function<void(const std::wstring&)> chosen)>;
    QtChangeIconDialog(const CLanguageCatalog& catalog, const std::wstring& file, int index, Browse browse,
                       const QtControlPainter& painter, QWidget* owner);
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    SalAccessibleNode AccessibleSelf() const override;

    const std::wstring& File() const { return file_; }
    int Index() const { return index_; }

protected:
    void Command(std::uint32_t id) override;
    void EditUpdated(std::uint32_t id) override;
    void FocusLeft(std::uint32_t id) override;
    void TransferFromControls() override;

private:
    void LoadIcons();
    void SetFile(const std::wstring& file);

    const CLanguageCatalog& catalog_;
    std::wstring file_;
    int index_ = 0;
    Browse browse_;
    bool dirty_ = false;
    bool setting_ = false;
};

QImage QtIconPicture(const SalIconPixels& icon);
}
