// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtTaskListDialog.h"
#include "../platform/QtDpiImage.h"
#include "QtDialogControls.h"
#include "QtDialogListBox.h"
#include "QtMessageBox.h"
#include "lang/lang.rh"
#include "texts.rh2"

#include <QCoreApplication>
#include <QDateTime>
#include <QLocale>
#include <QPainter>
#include <QPointer>
#include <QRegularExpression>
#include <QTimer>

namespace sally::qt
{
namespace
{
QColor Color(SalRgb c) { return QColor(c.R, c.G, c.B); }

int CurrentPid()
{
    return static_cast<int>(QCoreApplication::applicationPid());
}

std::wstring TimeText(const QLocale& locale, const QTime& time)
{
    QString format = locale.timeFormat(QLocale::LongFormat);
    format.remove(QRegularExpression(QStringLiteral("\\s*t+")));
    return locale.toString(time, format.trimmed()).toStdWString();
}
}

const SalLangDialog* QtTaskListDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_TASKLIST);
}

QtTaskListDialog::QtTaskListDialog(const CLanguageCatalog& catalog, QtTaskListSource& registry,
                                   const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), catalog_(catalog), registry_(registry)
{
    setObjectName(QStringLiteral("taskListDialog"));
    list_ = ReplaceControl<QtDialogListBox>(IDC_SALAMLIST);
    if (list_ != nullptr)
    {
        list_->SetItemHeight(Text().Metrics().height);
        list_->SetBackground(painter.Colors().window);
        list_->SetDrawRow([this](QImage& image, const QRect& r, int row, bool selected, bool focused) {
            DrawRow(image, r, row, selected, focused);
        });
        list_->SetRowName([this](int row) {
            return row >= 0 && static_cast<size_t>(row) < lines_.size() ? lines_[static_cast<size_t>(row)] : std::wstring();
        });
    }
    Refresh();
    timer_ = new QTimer(this);
    connect(timer_, &QTimer::timeout, this, [this] {
        registry_.List();
        if (registry_.Generation() != generation_)
            Refresh();
    });
    timer_->start(200);
}

std::wstring QtTaskListDialog::String(unsigned id) const
{
    const auto* text = catalog_.FindStringPointer(id);
    return text ? *text : std::wstring();
}

void QtTaskListDialog::Refresh()
{
    const std::wstring kept = list_ != nullptr && list_->Selected() >= 0 && static_cast<size_t>(list_->Selected()) < lines_.size()
                                  ? lines_[static_cast<size_t>(list_->Selected())]
                                  : std::wstring();
    const std::vector<sally::tasks::TaskProcess> processes = registry_.List();
    generation_ = registry_.Generation();
    lines_.clear();
    const QLocale locale = QLocale::system();
    for (const sally::tasks::TaskProcess& process : processes)
    {
        const QDateTime started = registry_.StartedAt(process.start);
        lines_.push_back(sally::tasks::TaskLineText(String(IDS_TASKLISTLINE), String(IDS_TASKLISTCURLINE), process.pid,
                                             locale.toString(started.date(), QLocale::ShortFormat).toStdWString(),
                                             TimeText(locale, started.time()),
                                             process.pid == CurrentPid()));
    }
    if (list_ == nullptr)
        return;
    list_->ResetContent();
    int select = 0;
    for (size_t i = 0; i < lines_.size(); i++)
    {
        list_->InsertRow(-1);
        if (lines_[i] == kept)
            select = static_cast<int>(i);
    }
    if (!lines_.empty())
        list_->SetCurSel(select);
    Repaint();
}

void QtTaskListDialog::ListAfterAnswer()
{
    QPointer<QtTaskListDialog> self(this);
    QTimer::singleShot(1000, this, [self] {
        if (self != nullptr)
            self->Refresh();
    });
}

void QtTaskListDialog::DrawRow(QImage& image, const QRect& r, int row, bool selected, bool focused) const
{
    const QtControlColors& c = Painter().Colors();
    QPainter(&image).fillRect(r, Color(selected ? c.highlight : c.window));
    if (row < 0 || static_cast<size_t>(row) >= lines_.size())
        return;
    QImage cell = CopyLogicalRect(image, r);
    Text().Draw(cell, 2, 0, lines_[static_cast<size_t>(row)], Color(selected ? c.highlightText : c.windowText), false);
    QPainter(&image).drawImage(r.topLeft(), cell);
    (void)focused;
}

int QtTaskListDialog::SelectedPid() const
{
    return list_ != nullptr && list_->Selected() >= 0 && static_cast<size_t>(list_->Selected()) < lines_.size()
               ? sally::tasks::TaskLinePid(lines_[static_cast<size_t>(list_->Selected())])
               : 0;
}

void QtTaskListDialog::Ask(unsigned text, sally::tasks::TaskCommand command, int pid)
{
    QPointer<QtTaskListDialog> self(this);
    QtMessageBox::Start(String(IDS_QUESTION), String(text), QtSystemIcon::Question, Painter(), this,
                        [self, command, pid](int result) {
                            if (self == nullptr || result != 6)
                                return;
                            if (pid == CurrentPid())
                                self->registry_.TerminateSelf();
                            self->registry_.Request(pid, command);
                            self->ListAfterAnswer();
                        },
                        QtMessageBoxButtons::YesNoDefaultNo);
}

void QtTaskListDialog::Command(std::uint32_t id)
{
    const int pid = SelectedPid();
    if (id == IDB_REFRESHLIST)
    {
        Refresh();
        return;
    }
    if (id == IDB_SHOWTASK || id == DialogIdOk)
    {
        if (pid != 0 && pid != CurrentPid())
        {
            registry_.Request(pid, sally::tasks::TaskCommand::Highlight);
            ListAfterAnswer();
        }
        return;
    }
    if (id == IDB_BREAKTASK && pid != 0)
    {
        if (pid == CurrentPid())
            QtMessageBox::Start(String(IDS_ERRORTITLE), String(IDS_CURRENTPROCESSBREAK), QtSystemIcon::Exclamation,
                                Painter(), this);
        else
            Ask(IDS_CONFIRM_BREAK, sally::tasks::TaskCommand::Break, pid);
        return;
    }
    if (id == IDB_KILLTASK && pid != 0)
    {
        Ask(pid == CurrentPid() ? IDS_CURRENTPROCESSTERMINATE : IDS_CONFIRM_TERMINATE,
            sally::tasks::TaskCommand::Terminate, pid);
        return;
    }
    QtDialogHost::Command(id);
}
}
