// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "dialogs/QtDialogHost.h"
#include "mainwindow/QtMainClientSpec.h"

namespace sally::qt
{
    class QtDialogListBox;
    class QtDialogToolbarHeader;

    class QtFindSettingsDialog final : public QtDialogHost
    {
    public:
        QtFindSettingsDialog(const CLanguageCatalog& catalog, std::shared_ptr<QtFindKept> kept,
                             find::FindPreset current, QWidget* parent);
        ~QtFindSettingsDialog() override;

    private:
        void Command(std::uint32_t id) override;
        void Clicked(std::uint32_t id) override;
        void Select(int row);
        void Preview();
        void Edit(const std::wstring& typed);
        void Move(int from, int to);
        void ListCommand(int button);
        std::wstring String(unsigned id) const;
        bool Existing(int i) const { return i >= 0 && static_cast<size_t>(i) < draft_.size(); }
        const CLanguageCatalog& catalog_;
        std::shared_ptr<QtFindKept> kept_;
        std::uint64_t revision_;
        find::FindPreset current_;
        std::vector<find::FindPreset> draft_;
        QtDialogListBox* list_;
        QtDialogToolbarHeader* header_;
        QtGdiText bold_;
        int dragFrom_ = -1;
    };
}
