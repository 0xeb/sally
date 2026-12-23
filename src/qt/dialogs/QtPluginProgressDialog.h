// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "../platform/QtPluginHost.h"

namespace sally::qt
{
class QtDialogProgressBar;

// CZIPUnpackProgress (IDD_ZIPUNPACKPROG, two bars IDD_ZIPUNPACKPROG2): the progress window Sally lends to a plugin's
// operation, modeless with its owner (the main window) disabled: the plugin's caption, its last five lines cut in
// their middles, "Total:" (or "File:") and the second bar, Cancel asking first (Yes flags it; the plugin stops at its
// next size update). What it shows is kept on the owner for the automation (pluginProgress* properties).
class QtPluginProgressDialog final : public QtDialogHost, public QtPluginProgressWindow
{
public:
    QtPluginProgressDialog(const CLanguageCatalog& catalog, const std::wstring& title, bool twoBars, bool fileProgress,
                           wchar_t separator, const QtControlPainter& painter, QWidget* owner);
    ~QtPluginProgressDialog() override;
    static const SalLangDialog* Template(const CLanguageCatalog& catalog, bool twoBars);

    void SetLines(const std::vector<std::wstring>& lines) override;
    void SetProgress(int bar, int permille) override;
    void EnableCancel(bool enable) override;
    bool Cancelled() const override { return cancelled_; }
    void Pump() override;
    std::uintptr_t NativeHandle() const override;

protected:
    void Command(std::uint32_t id) override;

private:
    void Record(const char* name, const QVariant& value);

    const CLanguageCatalog& catalog_;
    wchar_t separator_;
    QWidget* owner_;
    QtDialogProgressBar* bars_[2] = {nullptr, nullptr};
    bool cancelled_ = false;
    bool asking_ = false;
};
}
