// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "dialogs/QtDialogHost.h"
#include "common/find/FindIgnore.h"

#include <functional>
#include <vector>

namespace sally::qt
{
class QtDialogListBox;
class QtDialogToolbarHeader;

class QtFindIgnoreDialog final : public QtDialogHost
{
public:
    QtFindIgnoreDialog(const CLanguageCatalog& catalog, std::vector<sally::find::FindIgnoreEntry> list, wchar_t separator,
                       const QtControlPainter& painter, QWidget* owner);
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    const std::vector<sally::find::FindIgnoreEntry>& List() const { return list_; }
    void SetUnchanged(std::function<bool()> unchanged) { unchanged_ = std::move(unchanged); }

protected:
    void Command(std::uint32_t id) override;

private:
    std::wstring String(std::uint32_t id) const;
    void Fill(int select);
    void Toggle(int row);
    void Edit(const std::wstring& typed);
    void Remove();
    void Move(bool up);
    void MoveTo(int from, int to);
    void EnableHeader();
    void DrawRow(QImage& image, const QRect& r, int row, bool selected, bool focused) const;

    const CLanguageCatalog& catalog_;
    std::vector<sally::find::FindIgnoreEntry> list_;
    wchar_t separator_;
    std::function<bool()> unchanged_;
    int dragFrom_ = -1;
    QtDialogListBox* box_ = nullptr;
    QtDialogToolbarHeader* header_ = nullptr;
};
}
