// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtPluginProgressDialog.h"

#include "QtDialogControls.h"
#include "QtMessageBox.h"
#include "lang/lang.rh"
#include "resource.rh2"
#include "texts.rh2"

#include <QCoreApplication>
#include <QEventLoop>
#include <QVariant>

namespace sally::qt
{
namespace
{
std::wstring String(const CLanguageCatalog& catalog, unsigned id)
{
    std::wstring s;
    catalog.FindString(id, s);
    return s;
}
}

const SalLangDialog* QtPluginProgressDialog::Template(const CLanguageCatalog& catalog, bool twoBars)
{
    return catalog.FindDialog(twoBars ? IDD_ZIPUNPACKPROG2 : IDD_ZIPUNPACKPROG);
}

QtPluginProgressDialog::QtPluginProgressDialog(const CLanguageCatalog& catalog, const std::wstring& title, bool twoBars,
                                               bool fileProgress, wchar_t separator, const QtControlPainter& painter,
                                               QWidget* owner)
    : QtDialogHost(*Template(catalog, twoBars), painter, owner), catalog_(catalog), separator_(separator), owner_(owner)
{
    setObjectName("pluginProgress");
    if (!twoBars && fileProgress)
        if (QtDialogControl* label = Control(IDT_PROGTITLE))
            label->SetText(String(catalog, IDS_UNPACKFILEPROGRESS));
    setWindowTitle(QString::fromStdWString(title));
    for (std::uint32_t id = IDS_ZIPLINE1; id < IDS_ZIPLINE1 + 5; ++id)
        if (auto* line = dynamic_cast<QtDialogStatic*>(Control(id)))
            line->SetSallyText(true);
    bars_[0] = ReplaceControl<QtDialogProgressBar>(IDC_ZIPSUMMARY);
    if (twoBars)
        bars_[1] = ReplaceControl<QtDialogProgressBar>(IDC_ZIPSUMMARY2);
    Record("pluginProgressTitle", QString::fromStdWString(title));
    Record("pluginProgressLines", QString());
    Record("pluginProgress", 0);
    Record("pluginProgress2", twoBars ? 0 : -1);
    Record("pluginProgressOpen", true);
    if (owner_ != nullptr)
        owner_->setProperty("pluginProgressOpened", owner_->property("pluginProgressOpened").toInt() + 1);
    Open(nullptr);
    Pump();
}

QtPluginProgressDialog::~QtPluginProgressDialog()
{
    Record("pluginProgressOpen", false);
    if (isVisible())
        End(2);
}

void QtPluginProgressDialog::Record(const char* name, const QVariant& value)
{
    setProperty(name, value);
    if (owner_ != nullptr)
        owner_->setProperty(name, value);
}

void QtPluginProgressDialog::SetLines(const std::vector<std::wstring>& lines)
{
    QString shown;
    for (size_t i = 0; i < lines.size() && i < 5; ++i)
    {
        SetPathText(static_cast<std::uint32_t>(IDS_ZIPLINE1 + i), lines[i], separator_);
        shown += (i == 0 ? QString() : QStringLiteral("\n")) + QString::fromStdWString(lines[i]);
    }
    Record("pluginProgressLines", shown);
    Repaint();
}

void QtPluginProgressDialog::SetProgress(int bar, int permille)
{
    if (bar < 0 || bar > 1 || bars_[bar] == nullptr)
        return;
    bars_[bar]->SetProgress(permille);
    Record(bar == 0 ? "pluginProgress" : "pluginProgress2", permille);
    Repaint();
}

void QtPluginProgressDialog::EnableCancel(bool enable)
{
    QtDialogControl* cancel = Control(2);
    if (cancel == nullptr || cancel->Enabled() == enable)
        return;
    cancel->SetEnabled(enable);
    if (enable)
        SetFocusToId(2);
    Repaint();
}

void QtPluginProgressDialog::Pump()
{
    QCoreApplication::processEvents(QEventLoop::AllEvents);
    while (asking_ && isVisible())
        QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
}

void QtPluginProgressDialog::Command(std::uint32_t id)
{
    if (id != 2 || cancelled_ || asking_)
        return;
    QtDialogControl* cancel = Control(2);
    if (cancel != nullptr && !cancel->Enabled())
        return;
    asking_ = true;
    QtMessageBox::Start(String(catalog_, IDS_QUESTION), String(catalog_, IDS_CANCELOPERATION), QtSystemIcon::Question, Painter(),
                        this,
                        [this](int answer) {
                            asking_ = false;
                            cancelled_ = answer == 6;
                            if (cancelled_)
                                EnableCancel(false);
                        },
                        QtMessageBoxButtons::YesNo);
}

std::uintptr_t QtPluginProgressDialog::NativeHandle() const
{
#ifdef _WIN32
    return static_cast<std::uintptr_t>(winId());
#else
    return 0;
#endif
}
}
