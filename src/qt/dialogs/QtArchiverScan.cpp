// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtConfigurationDialog.h"
#include "QtDialogControls.h"
#include "QtDialogListBox.h"
#include "QtMessageBox.h"
#include "common/ArchiverDiscovery.h"
#include "common/ConfigHotPaths.h"
#include "common/PaneColumnText.h"
#include "common/lang/LanguageCatalog.h"
#include "mainwindow/QtMainClient.h"
#include "mainwindow/QtMainFrame.h"
#include "platform/QtPlatformServices.h"
#include "lang/lang.rh"
#include "texts.rh2"

#include <QPointer>
#include <QTimer>
#include <atomic>
#include <mutex>
#include <thread>

namespace sally::qt
{
    namespace
    {
        class ArchiverDialog : public QtDialogHost
        {
        protected:
            ArchiverDialog(const CLanguageCatalog& catalog, unsigned id, QWidget* owner)
                : QtDialogHost(*catalog.FindDialog(id), QtControls(), owner), catalog_(catalog) {}

            std::wstring String(unsigned id) const
            {
                std::wstring value;
                catalog_.FindString(id, value);
                return value;
            }
            const CLanguageCatalog& catalog_;
        };

        class SearchPaths final : public ArchiverDialog
        {
        public:
            SearchPaths(const CLanguageCatalog& catalog, const std::vector<std::wstring>& paths, QWidget* owner)
                : ArchiverDialog(catalog, IDD_ACDRIVES, owner), paths_(paths),
                  list_(ReplaceControl<QtDialogListBox>(IDC_ACDRVLIST)), header_(ReplaceControl<QtDialogToolbarHeader>(IDS_ACDRVHDR))
            {
                setObjectName("archiverSearchPaths");
                std::vector<std::wstring> tips;
                for (unsigned id : {IDS_EDTLB_MODIFY, IDS_EDTLB_NEW, IDS_EDTLB_DELETE, IDS_EDTLB_SORT, IDS_EDTLB_UP, IDS_EDTLB_DOWN})
                    tips.push_back(String(id));
                header_->Align(list_->Rect(), ConfigHeaderModify | ConfigHeaderNew | ConfigHeaderDelete | ConfigHeaderUp | ConfigHeaderDown, tips);
                header_->SetOnButton([this](int button)
                                     { Action(button); });
                list_->SetEditableRows([this](int i)
                                       { return Existing(i) ? paths_[i] : std::wstring(); });
                list_->SetSelChange([this](int row)
                                    { Buttons(row); });
                list_->SetDoubleClick([this]
                                      { Action(1); });
                list_->SetDragList([this](int row)
                                   { from_ = row; return Existing(row); }, [](const QPoint&) {},
                                   [this](const QPoint&)
                                   { Move(from_, std::min(list_->DropRow(), static_cast<int>(paths_.size()) - 1)); });
                list_->SetOnKey([this](int key, Qt::KeyboardModifiers mods, const std::wstring& typed)
                                {
            if (key == Qt::Key_F2 || key == Qt::Key_Insert || key == Qt::Key_Delete)
                Action(key == Qt::Key_F2 ? 1 : key == Qt::Key_Insert ? 2 : 3);
            else if ((mods & Qt::AltModifier) && (key == Qt::Key_Up || key == Qt::Key_Down))
                Action(key == Qt::Key_Up ? 5 : 6);
            else if (!typed.empty() && typed.front() > L' ' && !(mods & (Qt::ControlModifier | Qt::AltModifier)))
                list_->EditRow(typed, static_cast<int>(typed.size()), -1);
            else
                return false;
            return true; });
                list_->SetOnEndEdit([this](int i, const std::wstring* value)
                                    {
            if (!value || i < 0)
                return;
            const auto start = value->find_first_not_of(L" \t");
            const auto path = start == std::wstring::npos ? std::wstring() : value->substr(start, value->find_last_not_of(L" \t") + 1 - start);
            if (Existing(i))
                paths_[i] = path;
            else
                paths_.push_back(path);
            dirty_ = true;
            Select(i); });
                Select(0);
            }

            const auto& Paths() const { return paths_; }

        private:
            bool Existing(int row) const { return row >= 0 && static_cast<size_t>(row) < paths_.size(); }
            void Buttons(int row)
            {
                unsigned mask = ConfigHeaderModify | ConfigHeaderNew;
                if (Existing(row))
                    mask |= ConfigHeaderDelete | (row > 0 ? ConfigHeaderUp : 0) | (Existing(row + 1) ? ConfigHeaderDown : 0);
                header_->EnableButtons(mask);
            }
            void Select(int row)
            {
                list_->ResetContent();
                for (size_t i = 0; i <= paths_.size(); ++i)
                    list_->InsertRow(-1);
                list_->SetCurSel(row);
                Buttons(row);
            }
            void Move(int from, int to)
            {
                if (!Existing(from) || !Existing(to) || from == to)
                    return;
                auto path = std::move(paths_[from]);
                paths_.erase(paths_.begin() + from);
                paths_.insert(paths_.begin() + to, std::move(path));
                dirty_ = true;
                Select(to);
            }
            void Action(int button)
            {
                list_->EndEdit(button != 3);
                SetFocusToId(IDC_ACDRVLIST);
                const int row = list_->Selected();
                if (button == 1)
                    list_->EditRow(Existing(row) ? paths_[row] : std::wstring());
                else if (button == 2)
                {
                    Select(static_cast<int>(paths_.size()));
                    list_->EditRow({});
                }
                else if (button == 3 && Existing(row))
                {
                    paths_.erase(paths_.begin() + row);
                    dirty_ = true;
                    Select(row);
                }
                else if (button == 5 || button == 6)
                    Move(row, row + (button == 5 ? -1 : 1));
            }
            bool Validate() override
            {
                list_->EndEdit(true);
                if (!dirty_)
                    return true;
                for (int i = 0; Existing(i); ++i)
                {
                    if (!paths_[i].empty() && QtPlatformFileSystem().DirectoryExists(paths_[i].c_str()))
                        continue;
                    Select(i);
                    QPointer<SearchPaths> self(this);
                    QtMessageBox::Start(String(IDS_ERRORTITLE), String(IDS_ACBADDRIVE), QtSystemIcon::Exclamation, Painter(), this,
                                        [self, i](int)
                                        {
                                            if (!self || !self->Existing(i))
                                                return;
                                            self->SetFocusToId(IDC_ACDRVLIST);
                                            const auto& path = self->paths_[i];
                                            self->list_->EditRow(path, static_cast<int>(path.size()), -1);
                                        });
                    return false;
                }
                return true;
            }
            std::vector<std::wstring> paths_;
            QtDialogListBox* list_;
            QtDialogToolbarHeader* header_;
            int from_ = -1;
            bool dirty_ = false;
        };

        class ArchiverScan final : public ArchiverDialog
        {
        public:
            ArchiverScan(const CLanguageCatalog& catalog, QWidget* owner)
                : ArchiverDialog(catalog, IDD_AUTOCONF, owner), list_(ReplaceControl<QtDialogListView>(IDC_ACLIST)),
                  custom_(static_cast<QtDialogCheck*>(Control(IDC_ACMODCUSTOM))),
                  formats_(QtPlatformCellFormats({}, String(IDS_INVALID_DATEORTIME)))
            {
                setObjectName("archiverScan");
                MakeResizable();
                setMinimumSize(ClientWidth(), ClientHeight());
                for (const auto& volume : QtPlatformVolumes().EnumerateVolumes())
                    if (volume.kind == VolumeKind::SystemRoot || volume.kind == VolumeKind::Fixed)
                        roots_.push_back(volume.path);
                custom_->SetChecked(true);
                Control(IDB_ACSTOP)->SetText(String(IDS_ACBUTTON_RESCAN));
                Control(1)->SetEnabled(false);
                SalLangControl status;
                status.Name = "status";
                status.Id = IDC_ACSTATUS;
                status.Class = L"msctls_statusbar32";
                bar_ = static_cast<QtDialogStatusBar*>(InsertControl(9, status, 0x50020000, {}, [this](const auto& item)
                                                                     { return std::make_unique<QtDialogStatusBar>(*this, item); }));
                bar_->SetParts({-1});
                bar_->UseSystemPalette();
                for (auto id : {IDS_ACCOLUMN1, IDS_ACCOLUMN2, IDS_ACCOLUMN3, IDS_ACCOLUMN4})
                    list_->InsertColumn(String(id), id != IDS_ACCOLUMN1);
                list_->SetColumnWidth(1, list_->StringWidth(L"000 000") + 20);
                list_->SetColumnWidth(2, list_->StringWidth(L"00.00.0000") + 20);
                list_->SetColumnWidth(3, list_->StringWidth(L"00:00:00") + 20);
                list_->SetCheckBoxes(true);
                list_->SetEnterToOwner(false);
                list_->SetDisplayInfo([this](int i, int col)
                                      { return Cell(i, col); }, {});
                list_->SetCheckVisible([this](int i)
                                       { return rows_.at(i).second >= 0; });
                list_->SetOnChecked([this](int i, bool checked)
                                    {
            const auto [group, match] = rows_.at(i);
            programs_[group].selected = checked ? match : -1;
            Refresh(); });
                margin_ = list_->Rect().left();
                gap_ = Control(9)->Rect().left() - Control(2)->Rect().right() - 1;
                ClientResized();
                Refresh();
                connect(&timer_, &QTimer::timeout, this, [this]
                        { Drain(); });
            }

            ~ArchiverScan() override
            {
                stop_ = true;
                if (worker_.joinable())
                    worker_.join();
            }

            void Apply(QtConfigurationValues& values)
            {
                if (std::none_of(programs_.begin(), programs_.end(), [](const auto& p)
                                 { return !p.matches.empty(); }))
                    return;
                packers::Discovery decisions;
                for (const auto& p : programs_)
                    decisions.push_back(p.Decision());
                const auto text = [this](int id)
                { return String(id); };
                if (custom_->Checked())
                {
                    if (!values.packers)
                        packers::UpgradePackers(values.packers.emplace(), 0, text);
                    if (!values.unpackers)
                        packers::UpgradeUnpackers(values.unpackers.emplace(), 0, text);
                    packers::ConvertOldEntryTypes(*values.packers, true, values.zipPluginIndex, values.tarPluginIndex, values.pakPluginIndex, true);
                    packers::ConvertOldEntryTypes(*values.unpackers, true, values.zipPluginIndex, values.tarPluginIndex, values.pakPluginIndex, true);
                    values.packersDirty = values.unpackersDirty = true;
                }
                const auto original = values.archiveAssociations;
                if (!values.packers)
                    values.packers.emplace();
                if (!values.unpackers)
                    values.unpackers.emplace();
                packers::ApplyDiscovery(decisions, values.executables, values.archiveAssociations,
                                        *values.packers, *values.unpackers, custom_->Checked(), text);
                values.archiveAssociationsDirty = original != values.archiveAssociations;
            }

        private:
            void ClientResized() override
            {
                const auto m = Text().Metrics();
                const int status = std::max(m.height + (m.internalLeading ? m.internalLeading : 2) + 2, CaptionButtonHeight() & ~1) + 2;
                const int bottom = ClientHeight() - status;
                SetControlRect(IDC_ACSTATUS, {0, bottom, ClientWidth(), status});
                const int h = Control(1)->Rect().height();
                int x = ClientWidth() - margin_;
                for (auto id : {9, 2, 1, IDB_ACSTOP, IDB_ACDRIVES})
                {
                    auto rect = Control(id)->Rect();
                    x -= rect.width();
                    rect.moveTopLeft({x, bottom - margin_ - h});
                    SetControlRect(id, rect);
                    x -= gap_;
                }
                auto box = custom_->Rect();
                box.moveTopLeft({margin_, bottom - margin_ - h / 2 - status / 2});
                SetControlRect(IDC_ACMODCUSTOM, box);
                const int y = list_->Rect().top();
                SetControlRect(IDC_ACLIST, {margin_, y, ClientWidth() - 2 * margin_, bottom - y - h - 2 * margin_});
                list_->SetColumnWidth(0, std::max(1, list_->ClientWidth() - ScrollWidth() - list_->ColumnWidth(1) -
                                                         list_->ColumnWidth(2) - list_->ColumnWidth(3)));
            }

            std::wstring Cell(int i, int col) const
            {
                const auto [group, index] = rows_.at(i);
                const auto& p = programs_[group];
                if (index < 0)
                    return col == 0 ? p.Decision().Variable() : L"";
                const auto& match = p.matches[index];
                return col == 0 ? match.path : PaneDetailedDiskCell(col - 1, PaneRowKind::File, match.size, match.modified, 0, formats_);
            }
            void Refresh()
            {
                const int old = list_->FocusedItem();
                const auto focused = old < 0 ? std::pair<size_t, int>{0, -1} : rows_.at(old);
                rows_.clear();
                for (size_t i = 0; i < programs_.size(); ++i)
                    for (int j = -1; j < static_cast<int>(programs_[i].matches.size()); ++j)
                        rows_.emplace_back(i, j);
                list_->SetItemCount(static_cast<int>(rows_.size()));
                list_->SetItemState(-1, false, false);
                for (int i = 0; i < list_->ItemCount(); ++i)
                {
                    const auto [group, index] = rows_[i];
                    list_->SetItemChecked(i, index >= 0 && programs_[group].selected == index);
                    if (rows_[i] == focused)
                        list_->SetItemState(i, true, true);
                }
            }
            void Command(std::uint32_t id) override
            {
                if (worker_.joinable())
                {
                    if (id == 9)
                        QtDialogHost::Command(id);
                    if ((id != IDB_ACSTOP && id != 2) || asking_ || stop_)
                        return;
                    asking_ = true;
                    QPointer<ArchiverScan> self(this);
                    QtMessageBox::Start(String(IDS_QUESTION), String(id == 2 ? IDS_CANCELOPERATION : IDS_WANTTOSTOP), QtSystemIcon::Question, Painter(), this, [self, id](int answer)
                                        {
                if (!self)
                    return;
                self->asking_ = false;
                if (answer == 6)
                {
                    self->cancel_ = id == 2;
                    self->stop_ = true;
                }
                self->Drain(); }, QtMessageBoxButtons::YesNo);
                    return;
                }
                if (id == IDB_ACDRIVES)
                {
                    auto* paths = new SearchPaths(catalog_, roots_, this);
                    paths->Open([this, paths](int result)
                                {
                if (result == 1)
                    roots_ = paths->Paths();
                paths->deleteLater(); });
                }
                else if (id == IDB_ACSTOP)
                    Start();
                else if (id != 1 || Control(1)->Enabled())
                    QtDialogHost::Command(id);
            }
            void Start()
            {
                stop_ = done_ = false;
                failed_ = false;
                auto& fs = QtPlatformFileSystem();
                try
                {
                    worker_ = std::thread([this, &fs]
                                          {
                try
                {
                    packers::ScanArchivers(fs, roots_, [this] { return stop_.load(); },
                        [this](const std::wstring& path) {
                            std::lock_guard lock(mutex_);
                            progress_ = path;
                        },
                        [this](size_t row, packers::ArchiverMatch match) {
                            std::lock_guard lock(mutex_);
                            pending_.emplace_back(row, std::move(match));
                        });
                }
                catch (const std::bad_alloc&)
                {
                    failed_ = true;
                }
                done_ = true; });
                }
                catch (const std::system_error& error)
                {
                    qWarning("Cannot start archiver search: %s", error.what());
                    QtMessageBox::Start(String(IDS_ERRORTITLE), String(IDS_CANTSHOWRESULTS), QtSystemIcon::Exclamation, Painter(), this);
                    return;
                }
                Control(IDB_ACSTOP)->SetText(String(IDS_ACBUTTON_STOP));
                Control(IDB_ACDRIVES)->SetEnabled(false);
                Control(1)->SetEnabled(false);
                SetDefaultButton(IDB_ACSTOP);
                bar_->SetPartText(0, {});
                timer_.start(30);
            }
            void Drain()
            {
                const bool finished = done_ && !asking_;
                decltype(pending_) batch;
                std::wstring path;
                {
                    std::lock_guard lock(mutex_);
                    path.swap(progress_);
                    batch.swap(pending_);
                }
                if (!path.empty())
                    bar_->SetPartText(0, path);
                bool changed = false;
                for (auto& [row, match] : batch)
                    changed |= programs_[row].Add(std::move(match));
                if (changed)
                    Refresh();
                if (!finished)
                    return;
                timer_.stop();
                worker_.join();
                if (cancel_)
                {
                    End(2);
                    return;
                }
                Control(IDB_ACSTOP)->SetText(String(IDS_ACBUTTON_RESCAN));
                Control(IDB_ACDRIVES)->SetEnabled(true);
                Control(1)->SetEnabled(!failed_);
                SetDefaultButton(failed_ ? IDB_ACSTOP : 1);
                bar_->SetPartText(0, String(failed_ ? IDS_PACKERR_NOMEM : IDS_ACSTATUSDONE));
                if (failed_)
                    QtMessageBox::Start(String(IDS_ERRORTITLE), String(IDS_PACKERR_NOMEM), QtSystemIcon::Exclamation, Painter(), this);
            }

            QtDialogListView* list_;
            QtDialogCheck* custom_;
            QtDialogStatusBar* bar_ = nullptr;
            PaneCellFormats formats_;
            int margin_ = 0, gap_ = 0;
            std::vector<std::wstring> roots_;
            std::vector<packers::SearchProgram> programs_ = packers::SearchPrograms();
            std::vector<std::pair<size_t, int>> rows_;
            std::thread worker_;
            std::atomic<bool> stop_{false}, done_{false};
            bool cancel_ = false, failed_ = false, asking_ = false;
            QTimer timer_;
            std::mutex mutex_;
            std::wstring progress_;
            std::vector<std::pair<size_t, packers::ArchiverMatch>> pending_;
        };
    }

    void QtMainFrame::OpenArchiverScan()
    {
        const auto* catalog = spec_.client.catalog;
        if (!mainClient_ || !catalog || !catalog->FindDialog(IDD_AUTOCONF) || !catalog->FindDialog(IDD_ACDRIVES))
            return;
        auto* dialog = new ArchiverScan(*catalog, this);
        mainClient_->StopRefresh(true);
        QPointer<QtMainFrame> self(this);
        dialog->Open([self, dialog](int result)
                     {
        dialog->deleteLater();
        if (!self || !self->mainClient_)
            return;
        if (result == 1)
        {
            QtConfigurationValues values;
            self->ArchiveAssociationsToConfiguration(values);
            auto arch = self->mainClient_->Archivers();
            values.executables = arch.executables;
            dialog->Apply(values);
            arch.executables = std::move(values.executables);
            self->mainClient_->ApplyArchivers(arch);
            self->ArchiveAssociationsFromConfiguration(values);
        }
        self->mainClient_->StopRefresh(false); });
    }
}
