// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "common/supporter/SupporterState.h"

#include <functional>
#include <string>

namespace sally::qt
{
    class QtSupportHub final : public QtDialogHost
    {
    public:
        QtSupportHub(const CLanguageCatalog& catalog, QWidget* owner);
        void Refresh(const Sally::Supporter::Preferences& state);
        void Command(std::uint32_t id) override;
        std::function<void()> online, key;

    private:
        const CLanguageCatalog& catalog_;
        QtGdiText heading_;
    };

class QtSupporterWindow final : public QtDialogHost
{
public:
    using Read = std::function<Sally::Supporter::Preferences()>;
    using Write = std::function<bool(const Sally::Supporter::Preferences&, unsigned fields)>;
    QtSupporterWindow(const CLanguageCatalog& catalog, Read read, Write write, bool enterKey,
                      const QtControlPainter& painter, QWidget* owner);

    bool Changed() const { return changed_; }
    using OpenMenu = std::function<void(const std::vector<std::pair<unsigned, std::wstring>>& rows, const QRect& button,
                                        std::function<void(unsigned)> chosen)>;
    void SetOpenMenu(OpenMenu open) { openMenu_ = std::move(open); }

    void Command(std::uint32_t id) override;
    void Clicked(std::uint32_t id) override;
    void EditUpdated(std::uint32_t id) override;

protected:
    void ClientResized() override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    std::wstring T(unsigned id) const;
    void ShowCandidate(Sally::Supporter::Certificate candidate);
    void ValidateInput();
    void ImportFile();
    void Layout();
    bool Persist(const Sally::Supporter::Preferences& next, unsigned fields);
    void ShowKeyMenu();
    void ReplaceKey();
    void ExportKey();
    void RemoveKey();

    const CLanguageCatalog& catalog_;
    Read read_;
    Write write_;
    bool entry_ = false;
    bool changed_ = false;
    Sally::Supporter::Certificate candidate_;
    OpenMenu openMenu_;
};
}
