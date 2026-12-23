// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "QtDialogHost.h"
#include "common/commands/CommandSearch.h"

namespace sally::qt
{
    class QtDialogListView;
    class QtCommandPalette final : public QtDialogHost
    {
    public:
        QtCommandPalette(const CLanguageCatalog& catalog, std::vector<commands::SearchRecord> rows,
                         std::vector<std::wstring> shortcuts, std::vector<std::wstring> recents, QWidget* owner);
        const std::wstring& Chosen() const { return chosen_; }
        void Command(uint32_t id) override;
        void Clicked(uint32_t id) override;
        void EditUpdated(uint32_t id) override;
        bool ForwardedKey(uint32_t id, int key, Qt::KeyboardModifiers modifiers) override;

    protected:
        void PlaceOnScreen(const QRect& work, const QRect& owner, const QMargins& frame, bool nativeFrame) override;
        void ClientResized() override;

    private:
        int Scale(int value) const;
        void Filter(bool preserve);
        void UpdateStatus();
        const commands::SearchRecord* Selected() const;
        const CLanguageCatalog& catalog_;
        std::vector<commands::SearchRecord> rows_;
        std::vector<commands::SearchHit> hits_;
        std::vector<std::wstring> shortcuts_, recents_;
        std::wstring chosen_;
        QtDialogListView* list_ = nullptr;
        int providerWidth_ = 0;
        bool initialLayout_ = true;
        bool updating_ = false;
    };
}
