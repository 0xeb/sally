// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtFileDialogParts.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QLineEdit>
#include <QPushButton>

namespace sally::qt
{
QtFileDialogParts::QtFileDialogParts(QFileDialog& dialog)
    : grid(qobject_cast<QGridLayout*>(dialog.layout())),
      name(dialog.findChild<QLineEdit*>(QStringLiteral("fileNameEdit"))),
      type(dialog.findChild<QComboBox*>(QStringLiteral("fileTypeCombo"))),
      typeLabel(dialog.findChild<QWidget*>(QStringLiteral("fileTypeLabel")))
{
    if (const auto* buttons = dialog.findChild<QDialogButtonBox*>(QStringLiteral("buttonBox")))
        cancel = buttons->button(QDialogButtonBox::Cancel);
}
void QtFileDialogParts::LayOut(QFileDialog& dialog) const
{
    dialog.ensurePolished();
    grid->activate();
    dialog.resize(dialog.sizeHint());
    grid->activate();
    cancel->parentWidget()->layout()->activate();
}
std::wstring QtFileDialogParts::NameText() const { return static_cast<const QLineEdit*>(name)->text().toStdWString(); }
int QtFileDialogParts::TypeIndex() const { return static_cast<const QComboBox*>(type)->currentIndex(); }
void QtFileDialogParts::FocusName() const
{
    name->setFocus();
    static_cast<QLineEdit*>(name)->selectAll();
}
void QtFileDialogParts::OnNameChanged(QObject* context, std::function<void()> changed) const
{
    QObject::connect(static_cast<QLineEdit*>(name), &QLineEdit::textChanged, context, [changed = std::move(changed)] { changed(); });
}
void QtFileDialogParts::OnTypeChanged(QObject* context, std::function<void()> changed) const
{
    QObject::connect(static_cast<QComboBox*>(type), &QComboBox::currentIndexChanged, context, [changed = std::move(changed)] { changed(); });
}
}
