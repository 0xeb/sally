// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "QtDialogHost.h"
#include "common/commands/CommandSearch.h"
#include "common/commands/KeyBindings.h"
#include "QtConfigurationFont.h"

namespace sally::qt
{
    class QtDialogListView;
    class QtDialogListBox;
    class QtDialogListCombo;
    class QtKeyboardEditor final : public QtDialogHost
    {
    public:
        using Commit = std::function<bool(const commands::BindingSettings&, bool save)>;
        QtKeyboardEditor(const CLanguageCatalog& language, std::shared_ptr<const commands::CommandCatalog> catalog,
                         commands::BindingMap preset, commands::BindingSettings applied, const std::wstring& action,
                         Commit commit, std::function<bool(const commands::Action&)> supported,
                         const configuration::FontSetting& font, QWidget* owner);
        void SetReservedChords(std::vector<commands::Chord> reserved) { reserved_ = std::move(reserved); }
        void SetLabels(std::function<std::wstring(const commands::Action&, std::wstring)> labels);
        void EditUpdated(uint32_t id) override;
        void Clicked(uint32_t id) override;
        void Command(uint32_t id) override;

    protected:
        void ClientResized() override;
        void PlaceOnScreen(const QRect& work, const QRect& owner, const QMargins& frame, bool nativeFrame) override;
        void keyPressEvent(QKeyEvent* event) override;
        void wheelEvent(QWheelEvent* event) override;
        void inputMethodEvent(QInputMethodEvent* event) override;

    private:
        int Scale(int value) const;
        std::wstring String(unsigned id) const;
        std::wstring ContextName(const std::wstring& context) const;
        std::wstring Label(const std::wstring& id) const;
        std::function<std::wstring(const commands::Action&, std::wstring)> labels_;
        void Filter();
        void SelectAction();
        void ShowBindings();
        void SelectBinding();
        void CheckConflicts();
        void Detail(const std::wstring& message);
        void Recording(bool active);
        const CLanguageCatalog& language_;
        std::shared_ptr<const commands::CommandCatalog> catalog_;
        commands::BindingMap preset_;
        commands::BindingDraft draft_;
        Commit commit_;
        std::function<bool(const commands::Action&)> supported_;
        std::wstring contextAction_;
        std::wstring selected_;
        std::vector<commands::SearchRecord> rows_;
        std::vector<commands::SearchHit> hits_;
        std::vector<commands::Binding> aliases_;
        std::vector<std::wstring> contexts_;
        commands::Chord chord_;
        std::vector<commands::Chord> reserved_;
        std::vector<std::pair<std::wstring, size_t>> collisions_;
        QtDialogListView* list_ = nullptr;
        QtDialogListBox* aliasesBox_ = nullptr;
        QtDialogListCombo* contextBox_ = nullptr;
        int scroll_ = 0;
        bool updating_ = false, recording_ = false, composing_ = false;
    };
}
