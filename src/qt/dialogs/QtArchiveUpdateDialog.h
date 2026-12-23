// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "common/ArchiveEditStamps.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
class QtDialogListBox;

struct QtArchiveUpdateContext
{
    std::wstring archive;
    wchar_t separator = L'/';
    std::function<void(const std::wstring& start, std::function<void(const std::wstring&)> chosen)> pickFolder;
    std::function<void(const std::vector<sally::archives::EditStamp>& files, const std::wstring& folder)> copyTo;
};

class QtArchiveUpdateDialog final : public QtDialogHost
{
public:
    QtArchiveUpdateDialog(const CLanguageCatalog& catalog, QtArchiveUpdateContext context,
                          std::vector<sally::archives::EditStamp> files, const QtControlPainter& painter, QWidget* owner);
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    const std::vector<sally::archives::EditStamp>& Files() const { return files_; }

protected:
    void Command(std::uint32_t id) override;

private:
    std::wstring String(std::uint32_t id) const;
    void AskYesNo(std::uint32_t textId, std::function<void()> yes);
    void Fill();
    void EnableButtons();
    void DrawRow(QImage& image, const QRect& r, int row, bool selected, bool focused) const;

    const CLanguageCatalog& catalog_;
    QtArchiveUpdateContext context_;
    std::vector<sally::archives::EditStamp> files_;
    QtDialogListBox* list_ = nullptr;
};
}
