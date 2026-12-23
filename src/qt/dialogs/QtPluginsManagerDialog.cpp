// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtPluginsManagerDialog.h"

#include "QtDialogControls.h"
#include "QtMessageBox.h"
#include "QtWaitWindow.h"
#include "../mainwindow/QtMenuBar.h"
#include "../controls/QtFileDialogColumns.h"
#include "common/PluginHostCore.h"
#include "common/SalHotKeys.h"
#include "../platform/QtPluginHost.h"
#include "../platform/QtShellIcons.h"
#include "../platform/QtPlatformServices.h"
#include "common/ConfigHotPaths.h"
#include "common/PluginMenuModel.h"
#include "common/lang/LanguageCatalog.h"
#include "lang/lang.rh"
#include "texts.rh2"

#include <QEventLoop>
#include <QFile>
#include <QPainter>
#include <QPointer>
#include <QTimer>
#include <QUrl>

namespace sally::qt
{
namespace
{
constexpr std::uint32_t FunctionPanelView = 0x0001, FunctionPanelEdit = 0x0002, FunctionCustomPack = 0x0004,
                        FunctionCustomUnpack = 0x0008, FunctionConfiguration = 0x0010, FunctionLoadSave = 0x0020,
                        FunctionViewer = 0x0040, FunctionDynamicMenu = 0x0100;

std::wstring& LastSelected()
{
    static std::wstring dll;
    return dll;
}

std::wstring FormatOne(std::wstring format, const std::wstring& value)
{
    const size_t at = format.find(L"%s");
    if (at != std::wstring::npos)
        format.replace(at, 2, value);
    return format;
}

std::wstring FormatCounts(std::wstring format, size_t total, size_t loaded)
{
    for (size_t value : {total, loaded})
    {
        const size_t at = format.find(L"%d");
        if (at != std::wstring::npos)
            format.replace(at, 2, std::to_wstring(value));
    }
    return format;
}
}

const SalLangDialog* QtPluginsManagerDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_PLUGINS);
}

QtPluginsManagerDialog::QtPluginsManagerDialog(const CLanguageCatalog& catalog, QtPluginHost& host, const QtControlPainter& painter,
                                               const QtMenuFontSpec& envFont, QtMenuBar* menus, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), catalog_(catalog), host_(host), envFont_(envFont), menus_(menus)
{
    setObjectName(QStringLiteral("pluginsManager"));
    if (QtDialogControl* header = Control(IDC_PLUGINHEADER))
        headerFormat_ = header->Text();
    if (QtDialogControl* bar = Control(IDC_PLUGINSHOWINBAR))
        showInBarFormat_ = bar->Text();
    if (QtDialogControl* drive = Control(IDC_PLUGINSHOWINCHDRV))
        showInDriveFormat_ = drive->Text();
    list_ = ReplaceControl<QtDialogListView>(IDL_PLUGINS);
    if (list_ == nullptr)
        return;
    header_ = ReplaceControl<QtDialogToolbarHeader>(IDC_PLUGINHEADER);
    std::vector<std::wstring> tips;
    for (auto id : {IDS_EDTLB_MODIFY, IDS_EDTLB_NEW, IDS_EDTLB_DELETE, IDS_EDTLB_SORT, IDS_EDTLB_UP, IDS_EDTLB_DOWN})
        tips.push_back(String(id));
    header_->Align(list_->Rect(), ConfigHeaderSort | ConfigHeaderUp | ConfigHeaderDown, std::move(tips));
    header_->SetOnButton([this](int button)
                         {
        if (busy_ || host_.InPlugin())
            return;
        SetFocusToId(IDL_PLUGINS);
        if (button == 5 || button == 6)
            MovePlugin(button == 5);
        else if (button == 4 && !host_.KeepSorted())
        {
            const int row = list_->FocusedItem();
            const auto selected = row >= 0 ? host_.Plugins()[row].instance : nullptr;
            host_.SortByName();
            changed_ = true;
            const auto& records = host_.Plugins();
            const auto it = std::find_if(records.begin(), records.end(), [&](const auto& p) { return p.instance == selected; });
            Refresh(it == records.end() ? 0 : static_cast<int>(it - records.begin()));
        } });
    list_->SetFullRowSelect(true);
    for (std::uint32_t id : {IDS_PLUGINS_NAME, IDS_PLUGINS_LOADED, IDS_PLUGINS_VERSION, IDS_PLUGINS_LOCATION})
        list_->InsertColumn(String(id), false);
    list_->SetDisplayInfo(
        [this](int item, int column) -> std::wstring
        {
            const auto& plugins = host_.Plugins();
            if (item < 0 || static_cast<size_t>(item) >= plugins.size())
                return {};
            const QtPluginRecord& p = plugins[static_cast<size_t>(item)];
            switch (column)
            {
            case 0:
                return p.name;
            case 1:
                return String(p.loaded ? IDS_PLUGINS_LOADED_YES : IDS_PLUGINS_LOADED_NO);
            case 2:
                return p.version;
            default:
                return p.dll;
            }
        },
        [](int item)
        { return item; });
    list_->SetOnChanged([this] { SelectionChanged(); });
    list_->SetOnDoubleClick([this](int item) {
        if (item >= 0 && list_->Selected(item))
            Command(IDB_PLUGINCONFIG);
    });
    list_->SetOnContextMenu([this](const QPoint& position)
                            { ContextMenu(position); });
    list_->SetOnKeyDown([this](int key, Qt::KeyboardModifiers modifiers)
                        {
        if (key == Qt::Key_Menu || (key == Qt::Key_F10 && modifiers == Qt::ShiftModifier))
        {
            if (Selected() >= 0)
            {
                const auto label = list_->LabelRect(Selected());
                ContextMenu({std::max(list_->Rect().left(), label.left()), label.bottom() + 1});
            }
            return true;
        }
        if (modifiers == Qt::AltModifier && (key == Qt::Key_Up || key == Qt::Key_Down))
        {
            MovePlugin(key == Qt::Key_Up);
            return true;
        }
        if (modifiers == Qt::NoModifier && (key == Qt::Key_Insert || key == Qt::Key_Delete))
        {
            Command(key == Qt::Key_Insert ? IDB_PLUGINADD : IDB_PLUGINREMOVE);
            return true;
        }
        return false; });
    int select = 0;
    const auto& plugins = host_.Plugins();
    for (size_t i = 0; i < plugins.size(); i++)
        if (plugins[i].dll == LastSelected())
            select = static_cast<int>(i);
    Refresh(select);
    list_->SetColumnWidth(1, -2);
    list_->SetColumnWidth(2, -2);
    list_->SetColumnWidth(3, -1);
    const int others = list_->ColumnWidth(1) + list_->ColumnWidth(2) + list_->ColumnWidth(3) + ScrollWidth();
    list_->SetColumnWidth(0, -2);
    const int width = list_->ClientWidth();
    if (list_->ColumnWidth(0) + others < width + 20)
    {
        list_->SetColumnWidth(1, list_->ColumnWidth(1) + 10);
        list_->SetColumnWidth(2, list_->ColumnWidth(2) + 10);
    }
    const int rest = width - (list_->ColumnWidth(1) + list_->ColumnWidth(2) + list_->ColumnWidth(3) + ScrollWidth());
    if (list_->ColumnWidth(0) < rest)
        list_->SetColumnWidth(0, rest);
}

std::wstring QtPluginsManagerDialog::String(std::uint32_t id) const
{
    const std::wstring* text = catalog_.FindStringPointer(id);
    return text != nullptr ? *text : std::wstring();
}

int QtPluginsManagerDialog::Selected() const
{
    if (list_ == nullptr)
        return -1;
    const int focused = list_->FocusedItem();
    return focused >= 0 && static_cast<size_t>(focused) < host_.Plugins().size() ? focused : -1;
}

void QtPluginsManagerDialog::Refresh(int select)
{
    const auto& plugins = host_.Plugins();
    header_->CheckButtons(host_.KeepSorted() ? ConfigHeaderSort : 0);
    std::vector<SalIconPixels> icons(plugins.size());
    SalIconPixels fallback;
    for (size_t i = 0; i < plugins.size(); ++i)
    {
        auto& icon = icons[i];
        if (host_.PluginIcon(i, plugins[i].pluginIconIndex, icon.argb))
        {
            icon.size = 16;
            for (const auto pixel : icon.argb)
                icon.mask.push_back((pixel >> 24) == 0);
        }
        else
        {
            if (!fallback.IsValid())
            {
                QFile file(QStringLiteral(":/sally/plugin-default"));
                const auto bytes = file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
                QtLoadIcon(reinterpret_cast<const unsigned char*>(bytes.constData()), static_cast<size_t>(bytes.size()), 16, fallback);
            }
            icon = fallback;
        }
    }
    list_->SetSmallImages(std::move(icons));
    size_t loaded = 0;
    for (const QtPluginRecord& p : plugins)
        loaded += p.loaded ? 1 : 0;
    if (QtDialogControl* header = Control(IDC_PLUGINHEADER))
        header->SetText(FormatCounts(headerFormat_, plugins.size(), loaded));
    if (list_ != nullptr)
    {
        list_->SetItemCount(static_cast<int>(plugins.size()));
        list_->SetItemState(-1, false, false);
        if (!plugins.empty())
        {
            select = std::max(0, std::min(select, static_cast<int>(plugins.size()) - 1));
            std::vector<bool> selection(plugins.size(), false);
            selection[select] = true;
            list_->SetItemStates(selection, select);
        }
    }
    SelectionChanged();
}

void QtPluginsManagerDialog::SelectionChanged()
{
    const int index = Selected();
    const QtPluginRecord* p = index >= 0 ? &host_.Plugins()[static_cast<size_t>(index)] : nullptr;
    unsigned mask = ConfigHeaderSort;
    if (index > 0)
        mask |= ConfigHeaderUp;
    if (p && static_cast<size_t>(index + 1) < host_.Plugins().size())
        mask |= ConfigHeaderDown;
    header_->EnableButtons(mask);
    if (auto* web = dynamic_cast<QtDialogLink*>(Control(IDC_PLUGINWWW)))
    {
        const auto address = p ? p->homePage : std::wstring();
        web->SetAction([this, address]
                       {
            if (address.empty())
                return;
            const QUrl url(QString::fromStdWString(address), QUrl::StrictMode);
            if (!url.isValid() || url.host().isEmpty() || (url.scheme() != "http" && url.scheme() != "https") ||
                !QtPlatformOpenWebAddress(static_cast<std::uintptr_t>(winId()), address))
                QtMessageBox::Start(String(IDS_HELPERROR), String(IDS_FAILED_TO_LAUNCH_HELP) + L"\n\n" + address,
                                    QtSystemIcon::Exclamation, Painter(), this); });
    }
    auto set = [this](std::uint32_t id, const std::wstring& text) {
        if (QtDialogControl* c = Control(id))
            c->SetText(text);
    };
    if (p != nullptr)
    {
        LastSelected() = p->dll;
        set(IDC_PLUGINDESCRIPTION, p->description);
        set(IDC_PLUGINCOPYRIGHT, p->copyright);
        set(IDC_PLUGINWWW, p->homePage.empty() ? String(IDS_PLUGINURLNONE) : p->homePage);
        set(IDC_PLUGINEXTENSIONS, p->extensions.empty() ? String(IDS_PLUGINEXTNONE) : p->extensions);
        std::wstring fs;
        for (const std::wstring& name : p->fsNames)
            fs += (fs.empty() ? L"" : L";") + name;
        set(IDC_PLUGINFSNAME, fs.empty() ? String(IDS_PLUGINFSNONE) : fs);
        std::wstring functions;
        auto append = [&functions](const std::wstring& text, bool sameLine) {
            if (!functions.empty())
                functions += sameLine ? L", " : L",\n";
            functions += text;
        };
        const bool menu = !p->menu.empty() || (p->functions & FunctionDynamicMenu) != 0;
        const bool viewer = (p->functions & FunctionViewer) != 0, fsys = (p->functions & plugins::FunctionFileSystem) != 0;
        if (p->functions & FunctionPanelView)
            append(String(IDS_PLUGINFUNCVIEW), false);
        if (p->functions & FunctionPanelEdit)
            append(String(IDS_PLUGINFUNCEDIT), false);
        if (p->functions & FunctionCustomPack)
            append(String(IDS_PLUGINFUNCCUSTPACK), false);
        if (p->functions & FunctionCustomUnpack)
            append(String(IDS_PLUGINFUNCCUSTUNPACK), (p->functions & FunctionCustomPack) != 0);
        if (viewer)
            append(String(IDS_PLUGINFUNCFILEVIEWER), false);
        if (menu)
            append(String(IDS_PLUGINFUNCMENUEXTENSION), viewer);
        if (fsys)
            append(String(IDS_PLUGINFUNCFILESYSTEM), viewer || menu);
        if (!p->thumbnailMasks.empty())
        {
            append(String(IDS_PLUGINFUNCTHUMBLOADER), viewer || menu || fsys);
            set(IDC_PLUGINTHUMBNAILS, p->thumbnailMasks);
        }
        else
            set(IDC_PLUGINTHUMBNAILS, String(IDS_PLUGINTHUMBNONE));
        set(IDC_PLUGINFUNCTIONS, functions);
        std::wstring name = p->name;
        for (size_t at = 0; (at = name.find(L'&', at)) != std::wstring::npos; at += 2)
            name.insert(at, 1, L'&');
        set(IDC_PLUGINSHOWINBAR, FormatOne(showInBarFormat_, name));
        const auto item = p->changeDriveTitle.empty() ? L"FS" : plugins::DriveCommandLabel(p->changeDriveTitle);
        set(IDC_PLUGINSHOWINCHDRV, FormatOne(showInDriveFormat_, item));
        if (auto* bar = dynamic_cast<QtDialogCheck*>(Control(IDC_PLUGINSHOWINBAR)))
        {
            bar->SetChecked(menu && p->showInBar);
            bar->SetEnabled(menu);
        }
        if (auto* drive = dynamic_cast<QtDialogCheck*>(Control(IDC_PLUGINSHOWINCHDRV)))
        {
            drive->SetChecked(!p->changeDriveTitle.empty() && p->showInDrive);
            drive->SetEnabled(!p->changeDriveTitle.empty());
        }
    }
    else
        for (std::uint32_t id : {IDC_PLUGINDESCRIPTION, IDC_PLUGINCOPYRIGHT, IDC_PLUGINWWW, IDC_PLUGINEXTENSIONS, IDC_PLUGINFSNAME,
                                 IDC_PLUGINTHUMBNAILS, IDC_PLUGINFUNCTIONS})
            set(id, L"");
    for (std::uint32_t id : {IDC_PLUGINSHOWINBAR, IDC_PLUGINSHOWINCHDRV})
        if (QtDialogControl* c = Control(id))
            c->SetVisible(p != nullptr);
    auto enable = [this](std::uint32_t id, bool on) {
        if (QtDialogControl* c = Control(id))
            c->SetEnabled(on);
    };
    for (std::uint32_t id : {IDB_PLUGINREMOVE, IDB_PLUGINTEST, IDB_PLUGINABOUT, IDB_PLUGINFOCUS})
        enable(id, p != nullptr);
    enable(IDB_PLUGINTESTALL, !host_.Plugins().empty());
    enable(IDB_PLUGINUNLOAD, p != nullptr && p->loaded);
    enable(IDB_PLUGINCONFIG, p != nullptr && (p->functions & FunctionConfiguration) != 0);
    enable(IDB_PLUGINKEYS, p != nullptr && (!p->menu.empty() || (p->functions & FunctionDynamicMenu) != 0));
    Repaint();
}

void QtPluginsManagerDialog::Clicked(std::uint32_t id)
{
    if (id != IDC_PLUGINSHOWINBAR && id != IDC_PLUGINSHOWINCHDRV)
        return;
    const int index = Selected();
    const auto* box = dynamic_cast<QtDialogCheck*>(Control(id));
    if (index < 0 || !box || !box->Enabled())
        return;
    if (id == IDC_PLUGINSHOWINBAR)
        host_.ShowInBar(index, box->Checked());
    else
        host_.ShowInDrive(index, box->Checked());
    changed_ = true;
}

void QtPluginsManagerDialog::ContextMenu(const QPoint& position)
{
    const int row = Selected();
    if (busy_ || !menus_ || row < 0 || !list_->Selected(row))
        return;
    std::vector<QtMenuPopupRow> rows;
    for (auto command : {IDB_PLUGINCONFIG, IDB_PLUGINKEYS, IDB_PLUGINABOUT, IDB_PLUGINTEST, IDB_PLUGINUNLOAD,
                         IDB_PLUGINFOCUS, IDB_PLUGINREMOVE})
    {
        const auto* button = Control(command);
        QtMenuPopupRow item;
        item.id = command;
        item.text = button->Text();
        item.unavailable = !button->Enabled();
        item.isDefault = command == IDB_PLUGINCONFIG;
        rows.push_back(std::move(item));
    }
    QPointer<QtPluginsManagerDialog> self(this);
    const auto owner = host_.Plugins()[row].instance;
    menus_->OpenDropDown(rows, QRect(mapToGlobal(position), QSize(0, 0)), L"pluginContext", {}, false, -1, [self, owner](unsigned id)
                         {
        if (!self || !self->isVisible())
            return;
        const int current = self->Selected();
        const auto* button = self->Control(id);
        if (current >= 0 && self->host_.Plugins()[current].instance == owner && button && button->Enabled())
            self->Command(id); }, 0, true);
}

void QtPluginsManagerDialog::MovePlugin(bool up)
{
    if (busy_ || host_.InPlugin())
        return;
    const int index = Selected();
    const int to = up ? index - 1 : index + 1;
    if (index < 0 || to < 0 || static_cast<size_t>(to) >= host_.Plugins().size())
        return;
    host_.Move(static_cast<size_t>(index), static_cast<size_t>(to));
    changed_ = true;
    Refresh(to);
}

bool QtPluginsManagerDialog::AskYesNo(const std::wstring& text)
{
    int answer = 0;
    QEventLoop loop;
    QtMessageBox::Start(String(IDS_QUESTION), text, QtSystemIcon::Question, Painter(), this,
                        [&answer, &loop](int result) {
                            answer = result;
                            loop.quit();
                        },
                        QtMessageBoxButtons::YesNo);
    loop.exec();
    return answer == 6;
}

void QtPluginsManagerDialog::Info(const std::wstring& text)
{
    QtMessageBox::Start(String(IDS_INFOTITLE), text, QtSystemIcon::Asterisk, Painter(), this);
}

void QtPluginsManagerDialog::AddPlugins()
{
    auto* picker = new QFileDialog(this);
    picker->setAttribute(Qt::WA_DeleteOnClose);
    picker->setObjectName(QStringLiteral("addPlugins"));
    picker->setWindowTitle(QString::fromStdWString(String(IDS_PLUGINADDTITLE)));
    picker->setDirectory(QString::fromStdWString(host_.PluginsDirectory()));
    picker->setFileMode(QFileDialog::ExistingFiles);
    const auto filters = QString::fromStdWString(String(IDS_PLUGINFILTER)).split('|');
    QStringList names;
    for (int i = 0; i + 1 < filters.size(); i += 2)
    {
        auto mask = filters[i + 1];
#ifdef _WIN32
        mask.replace(';', ' ');
#else
        mask = i == 0 ? QStringLiteral("*.so *.dylib") : QStringLiteral("*");
#endif
        names << filters[i].section('(', 0, 0).trimmed() + " (" + mask + ")";
    }
    picker->setNameFilters(names);
#ifdef _WIN32
    picker->setDefaultSuffix(QStringLiteral("spl"));
#endif
    QtFitFileDialogColumns(picker);
    connect(picker, &QFileDialog::finished, this, [this, picker](int result)
            {
        if (result != QFileDialog::Accepted)
        {
            busy_ = false;
            return;
        }
        std::vector<std::wstring> paths;
        for (const auto& file : picker->selectedFiles())
            paths.push_back(QDir::toNativeSeparators(QDir::cleanPath(file)).toStdWString());
        QTimer::singleShot(0, this, [this, paths = std::move(paths)] {
            QPointer<QtPluginsManagerDialog> self(this);
            const auto index = host_.AddPlugins(paths);
            if (!self)
                return;
            busy_ = false;
            if (index >= 0)
            {
                changed_ = true;
                Refresh(index);
            }
        }); });
    picker->open();
}

void QtPluginsManagerDialog::TestAll()
{
    const auto& records = host_.Plugins();
    std::vector<std::shared_ptr<const int>> owners;
    for (const auto& record : records)
        owners.push_back(record.instance);
    const int maximum = static_cast<int>(std::count_if(records.begin(), records.end(), [](const auto& p)
                                                       { return !p.loaded; }));
    const auto& c = Painter().Colors();
    QPointer<QtPluginsManagerDialog> self(this);
    QPointer<QtWaitWindow> wait = new QtWaitWindow(String(IDS_LOADINGPLUGINS), envFont_, QColor(c.face.R, c.face.G, c.face.B),
                                                   QColor(c.text.R, c.text.G, c.text.B), this, {}, maximum);
    wait->show();
    const int selected = Selected();
    int completed = 0;
    std::wstring file;
    const auto resolve = [&](const auto& owner)
    {
        if (!self || !wait)
            return -1;
        for (size_t i = 0; i < records.size(); ++i)
            if (records[i].instance == owner)
                return static_cast<int>(i);
        return -1;
    };
    const auto result = plugins::TestInstalledPlugins(owners, resolve, [&](int i)
                                                      { return records[i].loaded; }, [&](int i)
                                                      { return host_.Test(i); }, [&](int i)
                                                      { file = records[i].dll; wait->SetProgress(file, completed); }, [&](int n)
                                                      { completed = n; wait->SetProgress(file, n); });
    if (!self || !wait)
        return;
    const int current = selected < 0 ? -1 : resolve(owners[selected]);
    delete wait.data();
    if (result.loaded)
    {
        changed_ = true;
        Refresh(current);
    }
    if (!result.failed)
        Info(String(IDS_PLUGINTESTALLOK));
}

void QtPluginsManagerDialog::Command(std::uint32_t id)
{
    if (busy_)
        return;
    if (id == IDB_PLUGINADD)
    {
        busy_ = true;
        AddPlugins();
        return;
    }
    if (id == IDB_PLUGINFOCUS)
    {
        const int row = Selected();
        if (row >= 0)
        {
            focusModule_ = host_.ModulePath(row);
            End(1);
        }
        return;
    }
    switch (id)
    {
    case IDB_PLUGINREMOVE:
    case IDB_PLUGINTEST:
    case IDB_PLUGINTESTALL:
    case IDB_PLUGINUNLOAD:
    case IDB_PLUGINCONFIG:
    case IDB_PLUGINABOUT:
    case IDB_PLUGINKEYS:
        {
            const auto row = Selected();
            const auto owner = row < 0 ? nullptr : host_.Plugins()[row].instance;
            busy_ = true;
            QPointer<QtPluginsManagerDialog> self(this);
            QTimer::singleShot(0, this, [self, id, owner]
                               {
                if (self)
                {
                    const auto current = self->Selected();
                    if (self->isVisible() && (id == IDB_PLUGINTESTALL || (current >= 0 && self->host_.Plugins()[current].instance == owner)))
                        self->Run(id);
                    if (self)
                        self->busy_ = false;
                } });
        }
        return;
    default:
        QtDialogHost::Command(id);
    }
}

void QtPluginsManagerDialog::Run(std::uint32_t id)
{
    const int index = Selected();
    auto askForce = [this](const std::wstring& name) { return AskYesNo(FormatOne(String(IDS_PLUGINFORCEUNLOAD), name)); };
    switch (id)
    {
    case IDB_PLUGINTESTALL:
        TestAll();
        return;
    case IDB_PLUGINREMOVE:
        if (index >= 0 && AskYesNo(FormatOne(String(IDS_PLUGINREMOVEOK), host_.Plugins()[static_cast<size_t>(index)].name)))
        {
            changed_ = true;
            host_.Remove(static_cast<size_t>(index), askForce);
            Refresh(index);
        }
        return;
    case IDB_PLUGINTEST:
        if (index >= 0)
        {
            changed_ = true;
            const std::wstring name = host_.Plugins()[static_cast<size_t>(index)].name;
            if (host_.Test(static_cast<size_t>(index)))
                Info(FormatOne(String(IDS_PLUGINTESTOK), host_.Plugins()[static_cast<size_t>(index)].name));
            Refresh(index);
        }
        return;
    case IDB_PLUGINUNLOAD:
        if (index >= 0)
        {
            changed_ = true;
            const QtPluginRecord& p = host_.Plugins()[static_cast<size_t>(index)];
            if (autoSave && (p.functions & FunctionLoadSave) && AskYesNo(FormatOne(String(IDS_PLUGINSAVECONFIG), p.name)))
            {
                const auto saved = host_.SaveConfigurations(static_cast<size_t>(index));
                if (!saved.success)
                {
                    QtMessageBox::Start(String(IDS_ERRORSAVECONFIG), String(IDS_CFG_SAVE_FAILED) + L"\n\n" + QtPlatformErrorText(saved.errorCode),
                                        QtSystemIcon::Exclamation, Painter(), this);
                    return;
                }
            }
            host_.UnloadOne(static_cast<size_t>(index), askForce);
            Refresh(index);
        }
        return;
    case IDB_PLUGINCONFIG:
        if (index >= 0 && host_.HasConfiguration(static_cast<size_t>(index)))
        {
            changed_ = true;
            host_.Configure(static_cast<size_t>(index));
            Refresh(index);
        }
        return;
    case IDB_PLUGINABOUT:
        if (index >= 0)
        {
            changed_ = true;
            host_.About(static_cast<size_t>(index));
            Refresh(index);
        }
        return;
    case IDB_PLUGINKEYS:
        if (index >= 0)
        {
            const SalLangDialog* tmpl = catalog_.FindDialog(IDD_PLUGINKEYS);
            if (tmpl == nullptr)
                return;
            class HotKeyBox final : public QtDialogControl
            {
            public:
                using QtDialogControl::QtDialogControl;
                std::uint32_t Key() const { return key_; }
                void SetKey(std::uint32_t key)
                {
                    key_ = key & plugins::HotKeyMask;
                    host_.Repaint();
                }
                void SetOnChanged(std::function<void()> cb) { onChanged_ = std::move(cb); }
                void Paint(QImage& client, bool focused) const override
                {
                    const auto& colors = host_.Painter().Colors();
                    auto toQ = [](const SalRgb& c) { return QColor(c.R, c.G, c.B); };
                    QPainter p(&client);
                    p.fillRect(rect_, toQ(Enabled() ? colors.window : colors.face));
                    p.setPen(toQ(focused ? colors.highlight : colors.windowFrame));
                    p.drawRect(rect_.adjusted(0, 0, -1, -1));
                    const std::wstring shown = key_ != 0 ? QtPluginHost::HotKeyText(key_) : L"None";
                    const QRect inner = rect_.adjusted(3, 1, -3, -1);
                    TextFont().Draw(client, inner.x(), inner.y() + std::max(0, (inner.height() - TextFont().Metrics().height) / 2),
                                    shown, toQ(Enabled() ? colors.windowText : colors.grayText), false);
                }
                void KeyWishes(DialogKeyControl& k) const override
                {
                    k.wantsChars = true;
                    k.wantsArrows = false;
                }
                bool KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring&) override
                {
                    if (key == Qt::Key_Tab || key == Qt::Key_Backtab || key == Qt::Key_Return || key == Qt::Key_Enter ||
                        key == Qt::Key_Escape)
                        return false;
                    if (key == Qt::Key_Backspace || key == Qt::Key_Delete)
                    {
                        key_ = 0;
                        if (onChanged_)
                            onChanged_();
                        host_.Repaint();
                        return true;
                    }
                    std::uint32_t vk = 0;
                    if (key >= Qt::Key_A && key <= Qt::Key_Z)
                        vk = static_cast<std::uint32_t>('A' + (key - Qt::Key_A));
                    else if (key >= Qt::Key_0 && key <= Qt::Key_9)
                        vk = static_cast<std::uint32_t>('0' + (key - Qt::Key_0));
                    else if (key >= Qt::Key_F1 && key <= Qt::Key_F12)
                        vk = static_cast<std::uint32_t>(0x70 + (key - Qt::Key_F1));
                    if (vk == 0)
                        return true;
                    const std::uint32_t mods = (modifiers & Qt::ShiftModifier ? 1u : 0u) |
                                               (modifiers & Qt::ControlModifier ? 2u : 0u) |
                                               (modifiers & Qt::AltModifier ? 4u : 0u);
                    key_ = vk | (mods << 8);
                    if (onChanged_)
                        onChanged_();
                    host_.Repaint();
                    return true;
                }
                void MousePress(const QPoint&, Qt::MouseButton) override { host_.SetFocusToId(id_); }
                SalAccessibleNode Accessible(bool focused) const override
                {
                    SalAccessibleNode node = QtDialogControl::Accessible(focused);
                    node.role = SalAccessibleRole::Text;
                    node.value = key_ != 0 ? QtPluginHost::HotKeyText(key_) : std::wstring();
                    return node;
                }

            private:
                std::uint32_t key_ = 0;
                std::function<void()> onChanged_;
            };

            class PluginKeysDialog final : public QtDialogHost
            {
            public:
                PluginKeysDialog(const CLanguageCatalog& catalog, QtPluginHost& host, size_t pluginIndex,
                                 const QtControlPainter& painter, QtPluginsManagerDialog* owner)
                    : QtDialogHost(*catalog.FindDialog(IDD_PLUGINKEYS), painter, owner), catalog_(catalog), host_(host),
                      pluginIndex_(pluginIndex), manager_(*owner)
                {
                    setObjectName(QStringLiteral("pluginKeys"));
                    const QtPluginRecord& p = host_.Plugins()[pluginIndex_];
                    instance_ = p.instance;
                    connection_ = p.connection;
                    const std::wstring cap = FormatOne(windowTitle().toStdWString(), p.name);
                    setWindowTitle(QString::fromStdWString(cap));
                    hotKeys_.reserve(p.menu.size());
                    for (size_t i = 0; i < p.menu.size(); i++)
                    {
                        const auto& item = p.menu[i];
                        const auto key = manager_.pluginKey ? manager_.pluginKey(p.dll, item.id) : item.hotKey;
                        hotKeys_.push_back((item.hotKey & ~plugins::HotKeyMask) | (key & plugins::HotKeyMask));
                        if (item.type == plugins::PluginMenuItemType::ItemOrSeparator && !item.name.empty())
                            rows_.push_back(i);
                    }
                    original_ = hotKeys_;
                    commands_ = ReplaceControl<QtDialogListView>(IDL_COMMANDS);
                    keyBox_ = ReplaceControl<HotKeyBox>(IDC_PLUGINKEY);
                    if (commands_ != nullptr)
                    {
                        commands_->SetFullRowSelect(true);
                        commands_->InsertColumn(Str(IDS_PLUGIN_COMMAND), false);
                        commands_->InsertColumn(Str(IDS_PLUGIN_KEY), false);
                        commands_->SetDisplayInfo(
                            [this](int row, int col) -> std::wstring {
                                if (row < 0 || static_cast<size_t>(row) >= rows_.size())
                                    return {};
                                const size_t idx = rows_[static_cast<size_t>(row)];
                                const auto& item = host_.Plugins()[pluginIndex_].menu[idx];
                                if (col == 0)
                                {
                                    std::wstring label;
                                    for (size_t j = 0; j < item.name.size(); j++)
                                    {
                                        if (item.name[j] == L'\t' && (item.hotKey & plugins::HotKeyHint) != 0)
                                            break;
                                        if (item.name[j] == L'&')
                                        {
                                            if (j + 1 < item.name.size() && item.name[j + 1] == L'&')
                                            {
                                                label.push_back(L'&');
                                                j++;
                                            }
                                            continue;
                                        }
                                        label.push_back(item.name[j]);
                                    }
                                    return label;
                                }
                                return QtPluginHost::HotKeyText(hotKeys_[idx] & plugins::HotKeyMask);
                            },
                            nullptr);
                        commands_->SetOnChanged([this] { SyncSelection(); });
                        commands_->SetItemCount(static_cast<int>(rows_.size()));
                        if (!rows_.empty())
                            commands_->SetItemState(0, true, true);
                        const int w = commands_->ClientWidth();
                        commands_->SetColumnWidth(0, static_cast<int>(w * 0.68));
                        commands_->SetColumnWidth(1, std::max(40, w - static_cast<int>(w * 0.68) - ScrollWidth()));
                    }
                    if (keyBox_ != nullptr)
                        keyBox_->SetOnChanged([this] { UpdateButtons(); });
                    SyncSelection();
                }

                bool Accepted() const { return accepted_; }

            protected:
                void Command(std::uint32_t id) override
                {
                    const int row = SelectedRow();
                    if (id == IDC_ASSIGN && row >= 0 && keyBox_ != nullptr && keyBox_->Key() != 0 &&
                        !Reserved(static_cast<std::uint16_t>(keyBox_->Key() & plugins::HotKeyMask)))
                    {
                        const size_t idx = rows_[static_cast<size_t>(row)];
                        const std::uint32_t key = keyBox_->Key() & plugins::HotKeyMask;
                        for (std::uint32_t& existing : hotKeys_)
                            if ((existing & plugins::HotKeyMask) == key)
                                existing = (existing & ~plugins::HotKeyMask) | plugins::HotKeyDirty;
                        hotKeys_[idx] = (hotKeys_[idx] & ~plugins::HotKeyMask) | plugins::HotKeyDirty | key;
                        UpdateButtons();
                        Repaint();
                        return;
                    }
                    if (id == IDC_REMOVE && row >= 0)
                    {
                        const size_t idx = rows_[static_cast<size_t>(row)];
                        hotKeys_[idx] = (hotKeys_[idx] & ~plugins::HotKeyMask) | plugins::HotKeyDirty;
                        if (keyBox_ != nullptr)
                            keyBox_->SetKey(0);
                        UpdateButtons();
                        Repaint();
                        return;
                    }
                    if (id == IDC_RESET || id == 1)
                    {
                        if (pluginIndex_ >= host_.Plugins().size() || host_.Plugins()[pluginIndex_].instance != instance_ ||
                            host_.Plugins()[pluginIndex_].connection != connection_ || host_.Plugins()[pluginIndex_].menu.size() != hotKeys_.size())
                        {
                            QtMessageBox::Start(Str(IDS_ERRORTITLE), Str(IDS_ACTION_STALE), QtSystemIcon::Exclamation, Painter(), this);
                            return;
                        }
                    }
                    if (id == IDC_RESET)
                    {
                        const auto& menu = host_.Plugins()[pluginIndex_].menu;
                        for (const auto i : rows_)
                            if (!menu[i].defaultsKnown)
                            {
                                QtMessageBox::Start(Str(IDS_ERRORTITLE), Str(IDS_ACTION_UNAVAILABLE), QtSystemIcon::Exclamation, Painter(), this);
                                return;
                            }
                        for (const auto i : rows_)
                            hotKeys_[i] = (menu[i].hotKey & plugins::HotKeyHint) | menu[i].declaredHotKey;
                        original_ = hotKeys_;
                        reset_ = true;
                        SyncSelection();
                        Repaint();
                        return;
                    }
                    if (id == 1)
                    {
                        const auto& plugin = host_.Plugins()[pluginIndex_];
                        std::vector<std::pair<int, uint16_t>> changes;
                        for (const auto i : rows_)
                            if (hotKeys_[i] != original_[i])
                                changes.emplace_back(plugin.menu[i].id, static_cast<uint16_t>(hotKeys_[i]));
                        if ((reset_ || !changes.empty()) && (!manager_.editPluginKeys ||
                                                             !manager_.editPluginKeys(plugin.dll, changes, reset_)))
                        {
                            QtMessageBox::Start(Str(IDS_ERRORTITLE), Str(IDS_ACTION_UNAVAILABLE), QtSystemIcon::Exclamation, Painter(), this);
                            return;
                        }
                        accepted_ = true;
                        End(1);
                        return;
                    }
                    QtDialogHost::Command(id);
                }

            private:
                std::wstring Str(std::uint32_t id) const
                {
                    const std::wstring* s = catalog_.FindStringPointer(id);
                    return s != nullptr ? *s : std::wstring();
                }
                int SelectedRow() const
                {
                    if (commands_ == nullptr)
                        return -1;
                    const int f = commands_->FocusedItem();
                    return f >= 0 && commands_->Selected(f) && static_cast<size_t>(f) < rows_.size() ? f : -1;
                }
                void SyncSelection()
                {
                    const int row = SelectedRow();
                    if (keyBox_ != nullptr)
                        keyBox_->SetKey(row >= 0 ? (hotKeys_[rows_[static_cast<size_t>(row)]] & plugins::HotKeyMask) : 0);
                    UpdateButtons();
                }
                void UpdateButtons()
                {
                    const int row = SelectedRow();
                    const bool valid = row >= 0;
                    const bool hasAssigned = valid && (hotKeys_[rows_[static_cast<size_t>(row)]] & plugins::HotKeyMask) != 0;
                    const std::uint16_t key =
                        keyBox_ != nullptr ? static_cast<std::uint16_t>(keyBox_->Key() & plugins::HotKeyMask) : 0;
                    const bool salConflict = key != 0 && Reserved(key);
                    if (QtDialogControl* c = Control(IDC_PLUGINKEY))
                        c->SetEnabled(valid);
                    if (QtDialogControl* c = Control(IDC_ASSIGN))
                        c->SetEnabled(valid && key != 0 && !salConflict);
                    if (QtDialogControl* c = Control(IDC_REMOVE))
                        c->SetEnabled(hasAssigned);
                    UpdateConflictWarning(key, salConflict);
                }
                void UpdateConflictWarning(std::uint16_t key, bool salConflict)
                {
                    QtDialogControl* warning = Control(IDC_CONFLICT_WARNING);
                    if (warning == nullptr)
                        return;
                    std::wstring text;
                    if (key != 0)
                    {
                        if (salConflict)
                        {
                            text = Str(IDS_HOTKEY_SAL_CONFLICT);
                        }
                        else
                        {
                            std::wstring owner;
                            for (std::uint32_t hk : hotKeys_)
                                if ((hk & plugins::HotKeyMask) == key)
                                {
                                    owner = host_.Plugins()[pluginIndex_].name;
                                    break;
                                }
                            if (owner.empty())
                            {
                                const auto& all = host_.Plugins();
                                for (size_t i = 0; i < all.size() && owner.empty(); i++)
                                {
                                    if (i == pluginIndex_)
                                        continue;
                                    for (const auto& item : all[i].menu)
                                        if ((manager_.pluginKey ? manager_.pluginKey(all[i].dll, item.id) : (item.hotKey & plugins::HotKeyMask)) == key)
                                        {
                                            owner = all[i].name;
                                            break;
                                        }
                                }
                            }
                            if (!owner.empty())
                            {
                                text = Str(IDS_HOTKEY_PLUGIN_CONFLICT);
                                const size_t at = text.find(L"%s");
                                if (at != std::wstring::npos)
                                    text.replace(at, 2, owner);
                            }
                        }
                    }
                    warning->SetText(text);
                }

                bool Reserved(uint16_t key) const
                {
                    return IsSallyHotKey(key) || (extraReserved && extraReserved(key));
                }
            public:
                std::function<bool(uint16_t)> extraReserved;
            private:
                const CLanguageCatalog& catalog_;
                QtPluginHost& host_;
                size_t pluginIndex_ = 0;
                QtPluginsManagerDialog& manager_;
                std::shared_ptr<const int> instance_, connection_;
                std::vector<std::uint32_t> original_;
                bool reset_ = false;
                std::vector<size_t> rows_;
                std::vector<std::uint32_t> hotKeys_;
                QtDialogListView* commands_ = nullptr;
                HotKeyBox* keyBox_ = nullptr;
                bool accepted_ = false;
            };

            auto* keysDlg = new PluginKeysDialog(catalog_, host_, static_cast<size_t>(index), Painter(), this);
            keysDlg->extraReserved=namedKeyReserved;
            QEventLoop loop;
            keysDlg->Open([&](int) { loop.quit(); });
            loop.exec();
            if (keysDlg->Accepted())
                changed_ = true;
            keysDlg->deleteLater();
            Refresh(index);
        }
        return;
    default:
        break;
    }
}
}
