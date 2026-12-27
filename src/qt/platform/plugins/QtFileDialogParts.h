// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <functional>
#include <string>

class QFileDialog;
class QGridLayout;
class QObject;
class QWidget;

namespace sally::qt
{
struct QtFileDialogParts
{
    QGridLayout* grid = nullptr;
    QWidget* name = nullptr;
    QWidget* type = nullptr;
    QWidget* typeLabel = nullptr;
    QWidget* cancel = nullptr;

    explicit QtFileDialogParts(QFileDialog& dialog);
    bool Complete() const { return grid != nullptr && name != nullptr && type != nullptr && cancel != nullptr; }
    void LayOut(QFileDialog& dialog) const;
    std::wstring NameText() const;
    int TypeIndex() const;
    void FocusName() const;
    void OnNameChanged(QObject* context, std::function<void()> changed) const;
    void OnTypeChanged(QObject* context, std::function<void()> changed) const;
};
}
