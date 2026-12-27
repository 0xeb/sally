// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QDialog>
#include <QPointer>

#include <vector>

inline std::vector<QPointer<QDialog>> QtOpenSystemDialogs(const QWidget* owner)
{
    std::vector<QPointer<QDialog>> open;
    if (owner == nullptr)
        return open;
    for (QDialog* dialog : owner->findChildren<QDialog*>())
        if (dialog->isWindow() && dialog->isModal() && dialog->isVisible())
            open.push_back(dialog);
    return open;
}
inline void QtCancelSystemDialogs(const std::vector<QPointer<QDialog>>& dialogs, bool detach)
{
    for (const QPointer<QDialog>& dialog : dialogs)
    {
        if (dialog)
            dialog->reject();
        if (dialog && detach)
            dialog->setParent(nullptr, dialog->windowFlags());
    }
}
