// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "common/ui/ProgressDialogText.h"

#include <QTimer>

#include <functional>
#include <string>

namespace sally::qt
{
class QtDialogProgressBar;

class QtProgressDialog final : public QtDialogHost
{
public:
    struct Callbacks
    {
        std::function<ProgressStatusInput()> status;
        std::function<void(bool paused)> paused;
        std::function<void()> cancelled;
        std::function<std::wstring(std::uint64_t)> size;
        std::function<void(const QRect& global, bool keyboard, bool paused, std::function<void(unsigned)> chosen)> menu;
        std::function<void(std::function<void()> done)> speedLimit;
        std::function<void()> autoPause;
        std::function<void(bool paused)> queuePaused;
        std::function<void(bool minimized)> minimized;
    };

    QtProgressDialog(const CLanguageCatalog& catalog, const std::wstring& caption, wchar_t separator,
                     const QtControlPainter& painter, QWidget* centreOn, Callbacks callbacks, bool showStatus = true);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);

    void SetOperation(const std::wstring& operation, const std::wstring& source, const std::wstring& preposition,
                      const std::wstring& target);
    void SetProgress(int file, int total);
    void SetAsking(bool asking);
    bool Paused() const { return paused_; }
    void SetPaused(bool paused);
    void SetAutoPaused();
    void StartAutoPaused(const std::wstring& from, const std::wstring& to);
    void SetQueueSubject(const std::wstring& subject) { queueSubject_ = subject; }
    void Show();
    void Finish();
    ~QtProgressDialog() override;

protected:
    void Command(std::uint32_t id) override;
    void changeEvent(QEvent* event) override;

private:
    void DropMenu(const QRect& button, bool keyboard);
    void UpdateTitle();
    void UpdateTaskbar();
    void UpdateStatus();

    const CLanguageCatalog& catalog_;
    std::wstring caption_;
    wchar_t separator_;
    QWidget* centreOn_;
    Callbacks callbacks_;
    QtDialogProgressBar* file_ = nullptr;
    QtDialogProgressBar* total_ = nullptr;
    QTimer statusTimer_;
    ProgressTimeLeftPacing pacing_;
    int summary_ = 0;
    bool paused_ = false;
    bool autoPaused_ = false;
    std::wstring queueSubject_;
    bool asking_ = false;
    bool urgent_ = false;
    bool askingCancel_ = false;
    bool menuOpen_ = false;
    bool showStatus_ = true;
    bool minimized_ = false;
};
}
