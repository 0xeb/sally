// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "../platform/QtThemeParts.h"

#include <functional>
#include <string>

namespace sally::qt
{
enum class QtMessageBoxButtons
{
    Ok,
    YesNoCancel,
    RetryCancel,
    OkCancel,
    YesNo,
    OkCancelDefaultCancel,
    YesNoDefaultNo,
};

class QtMessageBox final : public QtDialogHost
{
public:
    QtMessageBox(const std::wstring& title, const std::wstring& text, QtSystemIcon icon, const QtControlPainter& painter,
                 QWidget* owner, QtMessageBoxButtons buttons = QtMessageBoxButtons::Ok,
                 const std::vector<std::pair<int, std::wstring>>& aliasNames = {});

    static int Show(const std::wstring& title, const std::wstring& text, QtSystemIcon icon,
                    const QtControlPainter& painter, QWidget* owner);
    static int ShellDecision(const std::wstring& title, const std::wstring& text, QtSystemIcon icon,
                             const QtControlPainter& painter, QWidget* owner, QtMessageBoxButtons buttons);
    static void Start(const std::wstring& title, const std::wstring& text, QtSystemIcon icon,
                     const QtControlPainter& painter, QWidget* owner, std::function<void(int)> ended = {},
                     QtMessageBoxButtons buttons = QtMessageBoxButtons::Ok);

    void Command(std::uint32_t id) override;

private:
    void keyPressEvent(QKeyEvent* event) override;
    bool freshInput_ = false;
    QtMessageBoxButtons buttons_ = QtMessageBoxButtons::Ok;
};
}
