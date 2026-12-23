// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "../platform/QtThemeParts.h"
#include "common/ui/SallyMessageBoxLayout.h"

#include <functional>
#include <memory>
#include <string>

namespace sally::qt
{
struct QtSallyMessageBoxSpec
{
    std::wstring title;
    std::wstring text;
    int type = SallyBoxOk;
    bool help = false;
    bool hasIcon = true;
    QtSystemIcon icon = QtSystemIcon::Exclamation;
    int defaultButton = 0;
    bool escapeEnabled = false;
    std::wstring checkText;
    bool hint = false;
    bool checked = false;
    std::wstring aliases;
    std::wstring url;
    std::wstring urlText;
    std::function<void()> onHelp;
};

class QtSallyMessageBox final : public QtDialogHost
{
public:
    QtSallyMessageBox(const CLanguageCatalog& catalog, const QtSallyMessageBoxSpec& spec, const QtControlPainter& painter,
                      QWidget* owner, std::function<void(const QPoint&, const std::wstring&)> showHint = {});

    static void Start(const CLanguageCatalog& catalog, const QtSallyMessageBoxSpec& spec, const QtControlPainter& painter,
                      QWidget* owner, std::function<void(int result, bool checked)> ended,
                      std::function<void(const QPoint&, const std::wstring&)> showHint = {});

    bool Checked() const;
    void Command(std::uint32_t id) override;
    bool ForwardedKey(std::uint32_t id, int key, Qt::KeyboardModifiers modifiers) override;
    void keyPressEvent(QKeyEvent* event) override;
    SalAccessibleNode AccessibleSelf() const override;

protected:
    void PaintBackground(QImage& client) const override;
    bool StaticOnWindow(std::uint32_t id) const override;

private:
    struct Laid
    {
        int separator = 0;
        std::wstring message;
    };
    QtSallyMessageBox(const CLanguageCatalog& catalog, const QtSallyMessageBoxSpec& spec, const QtControlPainter& painter,
                      QWidget* owner, std::function<void(const QPoint&, const std::wstring&)> showHint,
                      std::shared_ptr<Laid> laid);

    QtSallyMessageBoxSpec spec_;
    int separator_ = 0;
    std::wstring message_;
};
}
