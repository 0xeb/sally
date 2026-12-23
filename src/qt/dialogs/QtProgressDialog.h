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

// CProgressDialog (IDD_PROGRESSDLG) of a copy or a move, a window of its own (no owner, centred on
// the main window, which stays usable): the operation ("Copying"), the source and the target cut in
// their middles, the file's and the total's bars (CProgressBar), the status line every half second
// (common/ui/ProgressDialogText.h), Minimize, Pause/Resume (a drop-down button with the status line),
// Cancel asking first; the title "(42 %) Copy". The operation ends it (Finish).
class QtProgressDialog final : public QtDialogHost
{
public:
    struct Callbacks
    {
        std::function<ProgressStatusInput()> status; // COperations::GetStatus, read every half second
        std::function<void(bool paused)> paused;     // the worker suspended or resumed
        std::function<void()> cancelled;             // the user said yes to cancelling
        std::function<std::wstring(std::uint64_t)> size; // PrintDiskSize(size, 4): "2.00 MB"
        // Pause's drop-down (WM_USER_BUTTONDROPDOWN): the menu below the button ('global'), the first
        // row selected from the keyboard, Pause or Resume as 'paused' says; 'chosen' with the row's
        // id (1 Pause/Resume, 2 Set Speed Limit, 3 wait for the other operations; 0 none)
        std::function<void(const QRect& global, bool keyboard, bool paused, std::function<void(unsigned)> chosen)> menu;
        // Set Speed Limit... (CSetSpeedLimDialog over the window): 'done' when it closed
        std::function<void(std::function<void()> done)> speedLimit;
        // Wait Until All Other Copy/Move Operations are Finished (AutoPauseOperation)
        std::function<void()> autoPause;
        // Pause or Resume done (by the user, or the queue's resume): the queue told (SetPaused)
        std::function<void(bool paused)> queuePaused;
        // minimized (IDB_MINIMIZE, the window's own minimize) or restored: the worker's priority lowered
        // (THREAD_PRIORITY_BELOW_NORMAL) or back to normal
        std::function<void(bool minimized)> minimized;
    };

    // 'showStatus' (COperations::ShowStatus): a copy, or a move to another volume; without it the
    // status line is gone, the window shorter by it, Pause a plain button
    QtProgressDialog(const CLanguageCatalog& catalog, const std::wstring& caption, wchar_t separator,
                     const QtControlPainter& painter, QWidget* centreOn, Callbacks callbacks, bool showStatus = true);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);

    // SetOperationInfo: the operation, its source, the preposition and the target (empty: none)
    void SetOperation(const std::wstring& operation, const std::wstring& source, const std::wstring& preposition,
                      const std::wstring& target);
    // SetProgress: the file's and the total's thousandths
    void SetProgress(int file, int total);
    // the questions asked meanwhile (an error's, an overwrite's): no speed nor time left in the status
    void SetAsking(bool asking);
    bool Paused() const { return paused_; }
    // the worker paused or resumed from outside (the queue's AutoPaused, then its turn): the button,
    // the title and the status as Pause and Resume leave them
    void SetPaused(bool paused);
    // AutoPaused: Resume shown, the worker held, waiting for the queue's turn (minimized)
    void SetAutoPaused();
    // started waiting in the operations' queue (AddOperation's startPaused, Start on idle): Resume on
    // the button, the worker held, "Copying from" the source "to" the target
    void StartAutoPaused(const std::wstring& from, const std::wstring& to);
    // COperations::WaitInQueueSubject ("Copy file "a.txt"", "Move 3 files"): the title while it waits in
    // the queue ("(waiting) ..."); empty: the caption
    void SetQueueSubject(const std::wstring& subject) { queueSubject_ = subject; }
    void Show();
    void Finish(); // the worker done: the window closed
    ~QtProgressDialog() override; // the taskbar's progress taken away (the window's button goes)

protected:
    void Command(std::uint32_t id) override;
    void changeEvent(QEvent* event) override;

private:
    void DropMenu(const QRect& button, bool keyboard);
    void UpdateTitle();
    // TaskBarList3.SetProgressValue(SummaryProgressCache, 1000) and SetProgressState(ShowPause ? TBPF_NORMAL :
    // TBPF_PAUSED): the window's taskbar button (QtPlatformTaskbarProgress); what was told kept for the automation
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
    bool autoPaused_ = false;  // AutoPaused: waiting in the queue, not paused by the user
    std::wstring queueSubject_;
    bool asking_ = false;
    bool urgent_ = false; // the urgency hint set by a question (SetAsking)
    bool askingCancel_ = false;
    bool menuOpen_ = false; // Pause's menu or its speed limit open: the worker held, no speed nor time
    bool showStatus_ = true;
    bool minimized_ = false; // as last told to callbacks_.minimized
};
}
