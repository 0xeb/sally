// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtDiagnosticReportDialog.h"
#include "QtDialogHost.h"
#include "QtDialogControls.h"
#include "QtMessageBox.h"
#include "qt/platform/QtPlatformServices.h"
#include "common/diagnostics/DiagnosticReport.h"
#include "lang/lang.rh"
#include "texts.rh2"
#include <QPointer>
#include <QTimer>
#include <QString>
#include <QGuiApplication>
#include <QClipboard>
#include <algorithm>

namespace sally::qt
{
namespace
{
namespace d = sally::diagnostics;
std::wstring Wide(const std::string& value) { return QString::fromUtf8(value.data(), static_cast<int>(value.size())).toStdWString(); }
std::wstring PathWide(const std::filesystem::path& value) { return Wide(value.u8string()); }
std::wstring String(const CLanguageCatalog& catalog, unsigned id)
{
    const auto* value = catalog.FindStringPointer(id); return value ? *value : std::wstring();
}
class ReportDialog final : public QtDialogHost
{
    const CLanguageCatalog& catalog_;
    std::vector<std::filesystem::path> reports_;
    std::size_t selected_ = 0;
    d::Report report_;
    d::Context context_;
    bool saved_ = false, readable_ = false;
    void Message(unsigned id, QtSystemIcon icon = QtSystemIcon::Exclamation)
    {
        QtMessageBox::Start(String(catalog_, IDS_SALMON_TITLE), String(catalog_, id), icon, QtControls(), this);
    }
    void Error(const std::string& message)
    {
        QtMessageBox::Start(String(catalog_, IDS_SALMON_TITLE), Wide(message), QtSystemIcon::Exclamation, QtControls(), this);
    }
    void Load()
    {
        readable_ = false;
        if (!d::ReadReport(reports_[selected_], report_, &context_)) { Message(IDS_REPORT_UNREADABLE); return; }
        readable_ = true;
        if (auto* edit = dynamic_cast<QtDialogMultiEdit*>(Control(IDC_SALMON_ACTION))) edit->SetText(Wide(context_.description));
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(IDC_SALMON_UNKNOWN))) box->SetChecked(context_.unknownAction);
        if (auto* combo = dynamic_cast<QtDialogListCombo*>(Control(IDC_SALMON_REPEAT))) combo->SetSelected(static_cast<int>(context_.repeatability));
        Repaint();
    }
    bool Save(bool requireComplete)
    {
        if (!readable_) return false;
        if (auto* edit = Control(IDC_SALMON_ACTION)) {
            const auto changed=QString::fromStdWString(edit->Text()).toUtf8().toStdString();
            if (changed!=context_.description) context_.disposition=d::Disposition::Pending;
            context_.description=changed;
        }
        if (auto* box = dynamic_cast<QtDialogCheck*>(Control(IDC_SALMON_UNKNOWN))) context_.unknownAction = box->Checked();
        if (auto* combo = dynamic_cast<QtDialogListCombo*>(Control(IDC_SALMON_REPEAT))) {
            const auto index = combo->Selected();
            context_.repeatability = index >= 0 && index <= 3 ? static_cast<d::Repeatability>(index) : d::Repeatability::Unanswered;
        }
        if (requireComplete && !d::ContextComplete(context_)) { Message(IDS_REPORT_REQUIRED); return false; }
        if (requireComplete) context_.disposition = d::Disposition::Prepared;
        std::string error;
        saved_ = d::SaveReport(reports_[selected_], report_, context_, &error);
        if (!saved_) Error(error);
        return saved_;
    }
    void RemoveCurrent()
    {
        reports_.erase(reports_.begin() + static_cast<std::ptrdiff_t>(selected_));
        if (reports_.empty()) { End(2); return; }
        selected_ = std::min(selected_, reports_.size() - 1); FillSelection(); Load();
    }
    void FillSelection()
    {
        if (auto* combo = dynamic_cast<QtDialogListCombo*>(Control(IDC_SALMON_SELECT))) {
            std::vector<std::wstring> names;
            for (const auto& path : reports_) {
                d::Report report;
                names.push_back(d::ReadReport(path,report) ? Wide(report.id + " - " + report.version) : PathWide(path.filename()));
            }
            combo->SetItems(std::move(names)); combo->SetSelected(static_cast<int>(selected_));
        }
    }
public:
    ReportDialog(const CLanguageCatalog& catalog, QWidget* owner, std::vector<std::filesystem::path> reports,
                  std::size_t selected)
        : QtDialogHost(*catalog.FindDialog(IDD_SALMON_MAIN), QtControls(), owner), catalog_(catalog),
          reports_(std::move(reports)), selected_(selected)
    {
        setObjectName(QStringLiteral("bugReporter"));
        if (auto* restart = Control(IDC_SALMON_RESTART)) restart->SetVisible(false);
        if (auto* progress = Control(IDC_SALMON_PROGRESS)) progress->SetVisible(false);
        if (auto* edit = dynamic_cast<QtDialogMultiEdit*>(Control(IDC_SALMON_ACTION))) edit->SetLimit(1024 * 1024);
        if (auto* combo = dynamic_cast<QtDialogListCombo*>(Control(IDC_SALMON_REPEAT)))
            combo->SetItems({String(catalog,IDS_REPORT_REPEAT_PROMPT), String(catalog,IDS_REPORT_REPEAT_YES),
                              String(catalog,IDS_REPORT_REPEAT_NO), String(catalog,IDS_REPORT_REPEAT_UNKNOWN)});
        FillSelection();
        if (auto* combo = dynamic_cast<QtDialogListCombo*>(Control(IDC_SALMON_SELECT)))
            combo->SetSelChange([this](int index) {
                if (index < 0 || static_cast<std::size_t>(index) >= reports_.size() || static_cast<std::size_t>(index) == selected_) return;
                if (readable_ && !Save(false)) { if (auto* current = dynamic_cast<QtDialogListCombo*>(Control(IDC_SALMON_SELECT))) current->SetSelected(static_cast<int>(selected_)); return; }
                selected_ = static_cast<std::size_t>(index); Load();
            });
        Load();
        SetDefaultButton(IDC_SALMON_ACTION);
        SetFocusToId(IDC_SALMON_ACTION);
        KeepOwnFocus();
    }
    void OwnerGoing() override
    {
        if (!reports_.empty() && readable_) { Save(false); context_.deferred = true; d::SaveContext(reports_[selected_], context_); }
        End(2);
    }
    void Command(std::uint32_t id) override
    {
        if (id == 2) {
            if (!reports_.empty() && readable_) {
                if (!Save(false)) return;
                context_.deferred = true;
                std::string error;
                if (!d::SaveContext(reports_[selected_], context_, &error)) { Error(error); return; }
            }
            End(2); return;
        }
        if (id == IDC_SALMON_FOLDER) {
            QtPlatformOpenFolder(static_cast<std::uintptr_t>(winId()), PathWide(reports_[selected_].parent_path()), L""); return;
        }
        if (id == IDC_SALMON_VIEW) {
            if (!Save(false)) return;
            const auto* resource = catalog_.FindDialog(IDD_SALMON_PREVIEW);
            if (!resource) return;
            auto* preview = new QtDialogHost(*resource, QtControls(), this);
            preview->setObjectName(QStringLiteral("publicReportPreview"));
            if (auto* edit = dynamic_cast<QtDialogMultiEdit*>(preview->Control(IDC_SALMON_PREVIEW_TEXT))) {
                edit->SetLimit(8 * 1024 * 1024); edit->SetText(Wide(d::PublicText(report_, context_)));
            }
            preview->Open([preview](int) { preview->deleteLater(); }); return;
        }
        if (id == IDC_SALMON_SUBMITTED) {
            if (!Save(true)) return;
            context_.disposition = d::Disposition::Submitted; std::string error;
            if (!d::SaveReport(reports_[selected_], report_, context_, &error)) { Error(error); return; }
            RemoveCurrent(); return;
        }
        if (id == IDC_SALMON_DISCARD) {
            QPointer<ReportDialog> self(this);
            QtMessageBox::Start(String(catalog_,IDS_SALMON_TITLE),String(catalog_,IDS_REPORT_DISCARD_CONFIRM),QtSystemIcon::Question,
                QtControls(),this,[self](int result) {
                    if (!self || result != 1) return;
                    std::string error;
                    if (!d::DiscardReport(self->reports_[self->selected_],&error)) { self->Error(error); return; }
                    self->RemoveCurrent();
                },QtMessageBoxButtons::OkCancelDefaultCancel);
            return;
        }
        if (id == IDC_SALMON_COPY || id == 1) {
            if (!Save(true)) return;
            std::string error;
            if (!d::CreatePrivateArchive(reports_[selected_],&error)) { Error(error); return; }
            const auto text = Wide(d::PublicText(report_,context_));
            auto* clipboard=QGuiApplication::clipboard();
            const auto complete=QString::fromStdWString(text);
            if (!clipboard) { Message(IDS_REPORT_ERROR); return; }
            clipboard->setText(complete);
            if (clipboard->text()!=complete) { Message(IDS_REPORT_ERROR); return; }
            if (id == IDC_SALMON_COPY) { Message(IDS_REPORT_COPIED,QtSystemIcon::Asterisk); return; }
            const bool opened = QtPlatformOpenWebAddress(static_cast<std::uintptr_t>(winId()),Wide(d::GitHubAddress(report_)));
            if (opened) {
                context_.disposition = d::Disposition::BrowserOpened;
                if (!d::SaveContext(reports_[selected_],context_,&error)) Error(error);
            }
            auto message = String(catalog_,opened ? IDS_SALMON_GITHUB_OPENED : IDS_SALMON_GITHUB_FAILED);
            const auto marker = message.find(L"%s");
            if (marker != std::wstring::npos) message.replace(marker,2,PathWide(reports_[selected_].parent_path()));
            QtMessageBox::Start(String(catalog_,IDS_SALMON_TITLE),message,opened ? QtSystemIcon::Asterisk : QtSystemIcon::Exclamation,QtControls(),this);
            return;
        }
        QtDialogHost::Command(id);
    }
};
}
void QtOpenDiagnosticReports(const CLanguageCatalog& catalog, QWidget* owner,
                             const std::filesystem::path& selected, bool automatic)
{
    if (!catalog.FindDialog(IDD_SALMON_MAIN)) return;
    auto reports = d::PendingReports(QtPlatformDiagnosticDirectory());
    if (automatic && std::none_of(reports.begin(),reports.end(),[](const auto& path) { return !d::ReadContext(path).deferred; })) return;
    if (reports.empty()) {
        if (!automatic) QtMessageBox::Start(String(catalog,IDS_SALMON_TITLE),String(catalog,IDS_REPORT_NO_PENDING),QtSystemIcon::Asterisk,QtControls(),owner);
        return;
    }
    const auto found = std::find(reports.begin(),reports.end(),selected);
    const auto index = found == reports.end() ? 0 : static_cast<std::size_t>(found - reports.begin());
    auto* dialog = new ReportDialog(catalog,owner,std::move(reports),index);
    dialog->Open([dialog](int) { dialog->deleteLater(); });
}
}
