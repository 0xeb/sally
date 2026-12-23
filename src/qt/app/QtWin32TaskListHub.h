// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtInstanceHandover.h"
#include "common/Win32TaskListCore.h"

#include <QPointer>
#include <QWidget>

namespace sally::qt
{
class QtWin32TaskListHub
{
public:
    static QtWin32TaskListHub& Instance();

    bool EnsureInit();
    void Shutdown();

    Win32TaskListCore& Core() { return core_; }

    void SetHighlightTarget(QWidget* frame);
    void SetActivationListener(QtInstanceHandover::Take take);
    void ClearActivationListener();
    void MarkRunning(QWidget* frame);
    void SetSalmonPid(DWORD salmonPid);

    void DrainActivation();

private:
    QtWin32TaskListHub() = default;
    static DWORD GetSalmonPidThunk(void* ctx);
    static void OnHighlightThunk(void* ctx);
    static void OnBreakThunk(void* ctx);
    static void OnActivationPendingThunk(void* ctx);

    Win32TaskListCore core_;
    QPointer<QWidget> highlightTarget_;
    QtInstanceHandover::Take take_;
    DWORD lastRequestUID_ = 0;
    DWORD salmonPid_ = 0;
    bool retryScheduled_ = false;
};
}
