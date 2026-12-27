// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../../dialogs/QtDialogHost.h"
#include "../../dialogs/QtDialogControls.h"
#include "../../dialogs/QtSystemDialogs.h"
#include "../../controls/QtControlPainter.h"
#include "../QtThemeParts.h"
#include "../../mainwindow/QtMainFrameSpec.h"
#include "../../mainwindow/QtMenuBar.h"
#include "../../mainwindow/QtPluginToolBar.h"
#include "../QtPluginHost.h"
#include "common/lang/LanguageCatalog.h"
#include "common/lang/LanguageServices.h"
#include "common/ui/StaticTextFit.h"
#include "../QtGdiText.h"
#include "QtFileDialogParts.h"
#include "QtPluginDialogsPosix.h"
#include "QtPluginBars.h"
#include "QtPluginWindowsPosix.h"
#include "../QtPlatformServices.h"
#include "../QtChooseColor.h"

#include <QApplication>
#include <QGuiApplication>
#include <QFileDialog>
#include <QFontDatabase>
#include <QFontDialog>
#include <QEventLoop>
#include <QGridLayout>
#include <QKeyEvent>
#include <QShowEvent>
#include <QPainter>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <QWidget>

#include <algorithm>
#include <cwctype>
#include <dlfcn.h>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <unordered_set>
#include <utility>
#include <vector>

#include "SalWin32Posix.h"
#include "SalWindowServices.h"
#include "SalSubclassChain.h"
#include "SalPopupMenu.h"
#include "SalWin32PosixGdi.h"
#include "SalWin32PosixDesktop.h"
#include "common/ui/AccessibleSpec.h"

extern "C" __attribute__((visibility("default"))) const SalWindowServices* SalGetWindowServices();

namespace sally::qt
{
namespace
{
class QtPluginDialog;

std::function<int(void*, const std::wstring&, const std::wstring&, unsigned)>& MessageBoxService()
{
    static std::function<int(void*, const std::wstring&, const std::wstring&, unsigned)> service;
    return service;
}

using PluginMenu = posix::PopupMenu;
posix::PopupMenus& Menus()
{
    static posix::PopupMenus menus;
    return menus;
}
PluginMenu* BuildMenu(const std::vector<SalLangMenuItem>& items, PluginMenu* parent = nullptr)
{
    auto* menu = Menus().Create();
    menu->parent = parent;
    for (const auto& item : items)
    {
        auto& row = menu->items.emplace_back();
        row.text = item.Text;
        row.id = item.Id;
        row.separator = item.Type == SalLangMenuItem::Kind::Separator;
        if (std::find(item.Flags.begin(), item.Flags.end(), "GRAYED") != item.Flags.end())
            row.state |= MFS_DISABLED;
        if (std::find(item.Flags.begin(), item.Flags.end(), "CHECKED") != item.Flags.end())
            row.state |= MFS_CHECKED;
        if (item.Type == SalLangMenuItem::Kind::Popup)
            row.submenu = BuildMenu(item.Items, menu);
    }
    return menu;
}
PluginMenu* MenuOf(const CLanguageCatalog* catalog, const SalLangDialog& dialog)
{
    const auto* source = catalog && !dialog.Menu.empty() ? catalog->FindMenu(dialog.Menu) : nullptr;
    return source ? BuildMenu(source->Items) : nullptr;
}
std::vector<QtMenuPopupRow> PopupRows(const PluginMenu* menu)
{
    std::vector<QtMenuPopupRow> rows;
    if (menu)
        for (const auto& item : menu->items)
        {
            auto& row = rows.emplace_back();
            row.text = item.text;
            row.id = item.id;
            row.unavailable = (item.state & MFS_DISABLED) != 0;
            row.checked = (item.state & MFS_CHECKED) != 0;
            row.separator = item.separator;
            row.submenu = item.submenu != nullptr;
            if (row.submenu)
                row.children = PopupRows(item.submenu);
        }
    return rows;
}
QtMenuBar* MakeBar(const PluginMenu* menu, QWidget* parent)
{
    if (!menu || !PluginWindowMenuBar())
        return nullptr;
    std::vector<std::wstring> labels;
    std::vector<std::vector<QtMenuPopupRow>> rows;
    for (const auto& item : menu->items)
    {
        labels.push_back(item.text);
        rows.push_back(PopupRows(item.submenu));
    }
    return PluginWindowMenuBar()(labels, rows, parent);
}
int MenuHeight(const PluginMenu* menu)
{
    std::unique_ptr<QtMenuBar> bar(MakeBar(menu, nullptr));
    return bar ? bar->NeededHeight() : 0;
}
intptr_t Send(void* window, uint32_t message, uintptr_t wParam, intptr_t lParam);
void BindMenuBar(QtMenuBar& bar, PluginMenu* menu, void* window)
{
    auto looping = std::make_shared<bool>(false);
    bar.SetPopupSource([menu, window, looping](int position) {
        auto* item = menu->Find(static_cast<uint32_t>(position), true);
        if (!item || !item->submenu)
            return std::vector<QtMenuPopupRow>{};
        auto* popup = item->submenu;
        if (!*looping)
        {
            *looping = true;
            Send(window, WM_ENTERMENULOOP, FALSE, 0);
            Send(window, WM_INITMENU, reinterpret_cast<uintptr_t>(menu), 0);
        }
        Send(window, WM_INITMENUPOPUP, reinterpret_cast<uintptr_t>(popup), position);
        return PopupRows(Menus().Get(popup));
    });
    bar.SetPopupListener([window, looping](bool open) {
        if (!open && *looping)
        {
            *looping = false;
            Send(window, WM_EXITMENULOOP, FALSE, 0);
        }
    });
}

struct PluginWindow
{
    QtPluginDialog* dialog = nullptr;
    size_t index = 0;
    bool isDialog = false;
    WNDPROC subclass = nullptr;
    std::map<int, LONG_PTR> longs;
    std::vector<std::wstring> items;
    std::vector<LONG_PTR> itemData;
    int current = -1;
    bool modified = false;
    struct ListItem
    {
        std::vector<std::wstring> cells;
        LPARAM param = 0;
    };
    std::vector<ListItem> rows;
    int listFocus = -1;
    uint32_t listStyle = 0;
    std::map<uintptr_t, QPointer<QTimer>> timers;
};

std::unordered_set<const PluginWindow*>& LiveWindows()
{
    static std::unordered_set<const PluginWindow*> windows;
    return windows;
}

PluginWindow* Known(void* window)
{
    auto* w = static_cast<PluginWindow*>(window);
    return w != nullptr && LiveWindows().count(w) != 0 ? w : nullptr;
}

HWND Handle(PluginWindow* window) { return reinterpret_cast<HWND>(window); }

std::wstring TextOf(intptr_t lParam)
{
    const auto* text = reinterpret_cast<const wchar_t*>(lParam);
    return text != nullptr ? std::wstring(text) : std::wstring();
}

intptr_t CopyOut(const std::wstring& text, uintptr_t size, intptr_t lParam)
{
    auto* out = reinterpret_cast<wchar_t*>(lParam);
    if (out == nullptr || size == 0)
        return 0;
    const size_t n = std::min(text.size(), static_cast<size_t>(size) - 1);
    wmemcpy(out, text.c_str(), n);
    out[n] = 0;
    return static_cast<intptr_t>(n);
}

bool StartsWithNoCase(const std::wstring& text, const std::wstring& prefix)
{
    if (prefix.size() > text.size())
        return false;
    for (size_t i = 0; i < prefix.size(); i++)
        if (std::towlower(text[i]) != std::towlower(prefix[i]))
            return false;
    return true;
}

bool EqualNoCase(const std::wstring& a, const std::wstring& b) { return a.size() == b.size() && StartsWithNoCase(a, b); }

LRESULT CALLBACK DefaultControlProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

struct PaintSurface
{
    PluginWindow* window = nullptr;
    QtPluginDialog* dialog = nullptr;
    const QImage* under = nullptr;
    QRect place;
    void* handle = nullptr;
    QImage* client = nullptr;
    QRect rect;
};
PaintSurface& CurrentSurface()
{
    static PaintSurface surface;
    return surface;
}

class QtPluginDialog final : public QtDialogHost
{
public:
    bool PaintsControl(size_t index, QImage& client) override
    {
        PluginWindow* w = ItemAt(index);
        QtDialogControl* control = ControlAtIndex(index);
        if (w == nullptr || w->subclass == nullptr || control == nullptr || CurrentSurface().window != nullptr)
            return false;
        CurrentSurface() = PaintSurface{w, this, &client, control->Rect(), nullptr, nullptr, QRect()};
        const LRESULT answer = w->subclass(Handle(w), WM_PAINT, 0, 0);
        const PaintSurface drawn = std::exchange(CurrentSurface(), PaintSurface());
        const bool painted = drawn.handle != nullptr && answer == 0;
        if (painted)
            QPainter(&client).drawImage(drawn.place.topLeft(), *drawn.client);
        if (drawn.handle != nullptr)
            pluginwindows::OwnDestroySurface(drawn.handle);
        return painted;
    }
    QtPluginDialog(const SalLangDialog& dialog, QWidget* owner, SalWindowProc proc, intptr_t param, PluginMenu* menu = nullptr,
                   int menuHeight = 0, std::function<void(DialogLayout&, const DialogBaseUnits&)> place = {})
        : QtDialogHost(dialog, QtControls(), owner,
                       [menuHeight, place](DialogLayout& layout, const QtGdiText&, const DialogBaseUnits& base) {
                           for (DialogControlLayout& item : layout.controls)
                               item.rect.y += menuHeight;
                           layout.clientHeight += menuHeight;
                           if (place)
                               place(layout, base);
                       }),
          proc_(proc), param_(param), menuTop_(menuHeight)
    {
        setObjectName(QStringLiteral("pluginDialog"));
        if (menu && !SetDialogMenu(menu))
            Menus().Destroy(menu);
        if ((StyleOf(dialog) & WS_THICKFRAME) != 0)
        {
            MakeResizable();
            Qt::WindowFlags flags = windowFlags() & ~Qt::MSWindowsFixedSizeDialogHint;
            if ((StyleOf(dialog) & WS_MINIMIZEBOX) != 0)
                flags |= Qt::WindowMinimizeButtonHint;
            if ((StyleOf(dialog) & WS_MAXIMIZEBOX) != 0)
                flags |= Qt::WindowMaximizeButtonHint;
            setWindowFlags(flags);
        }
        self_.dialog = this;
        self_.isDialog = true;
        LiveWindows().insert(&self_);
        for (size_t i = 0; i < ControlCount(); i++)
        {
            auto control = std::make_unique<PluginWindow>();
            control->dialog = this;
            control->index = i;
            LiveWindows().insert(control.get());
            controls_.push_back(std::move(control));
        }
        for (size_t i = 0; i < ControlCount(); i++)
        {
            const std::wstring cls = ClassOf(*controls_[i]);
            const std::uint32_t id = ControlAtIndex(i)->Id();
            if (cls == L"SysListView32")
                MakeList(id, i);
            else if (cls == L"Edit" && (ControlAtIndex(i)->Style() & 0x0004) != 0 && dynamic_cast<QtDialogMultiEdit*>(ControlAtIndex(i)) == nullptr)
                ReplaceControl<QtDialogMultiEdit>(id);
            QtDialogControl* c = ControlAtIndex(i);
            if (auto* combo = dynamic_cast<QtDialogCombo*>(c))
                combo->SetChanged([this, i, id]() {
                    PluginWindow& w = *controls_[i];
                    const auto* cb = static_cast<QtDialogCombo*>(ControlAtIndex(i));
                    w.current = -1;
                    for (size_t row = 0; row < w.items.size(); row++)
                        if (w.items[row] == cb->Text())
                            w.current = static_cast<int>(row);
                    Notify(id, CBN_EDITUPDATE, i);
                    Notify(id, CBN_EDITCHANGE, i);
                    if (w.current >= 0)
                        Notify(id, CBN_SELCHANGE, i);
                });
            else if (auto* list = dynamic_cast<QtDialogListCombo*>(c))
                list->SetSelChange([this, i, id](int) {
                    Notify(id, CBN_SELCHANGE, i);
                    Notify(id, CBN_SELENDOK, i);
                });
        }
    }

    ~QtPluginDialog() override
    {
        if (menu_)
        {
            menu_->window = nullptr;
            Menus().Destroy(menu_);
        }
        ForgetPluginWindowSubclasses(&self_);
        LiveWindows().erase(&self_);
        for (auto& control : controls_)
        {
            ForgetPluginWindowSubclasses(control.get());
            LiveWindows().erase(control.get());
        }
    }

    PluginWindow& Self() { return self_; }
    PluginWindow* Item(std::uint32_t id)
    {
        for (size_t i = 0; i < ControlCount(); i++)
            if (ControlAtIndex(i)->Id() == id)
                return controls_[i].get();
        return nullptr;
    }
    PluginWindow* ItemAt(size_t index) { return index < controls_.size() ? controls_[index].get() : nullptr; }
    QtDialogControl* ControlOf(const PluginWindow& w) const { return w.isDialog ? nullptr : ControlAtIndex(w.index); }
    std::wstring ClassOf(const PluginWindow& w) const
    {
        if (w.isDialog)
            return L"#32770";
        const auto& items = Layout().controls;
        return w.index < items.size() && items[w.index].control != nullptr ? items[w.index].control->Class : std::wstring();
    }

    intptr_t Run()
    {
        PluginWindow* first = nullptr;
        for (size_t i = 0; i < ControlCount() && first == nullptr; i++)
            if ((ControlAtIndex(i)->Style() & WS_TABSTOP) != 0 && ControlAtIndex(i)->Visible() && ControlAtIndex(i)->Enabled())
                first = controls_[i].get();
        initializing_ = true;
        const intptr_t focusDefault = Call(WM_INITDIALOG, reinterpret_cast<uintptr_t>(first), param_);
        initializing_ = false;
        if (!ended_)
        {
            if (focusDefault == 0 || ownFocusSet_)
                KeepOwnFocus();
            if ((windowFlags() & Qt::MSWindowsFixedSizeDialogHint) == 0)
            {
                MINMAXINFO limits{};
                Call(WM_GETMINMAXINFO, 0, reinterpret_cast<intptr_t>(&limits));
                setMinimumSize(std::max(1, static_cast<int>(limits.ptMinTrackSize.x)), std::max(1, static_cast<int>(limits.ptMinTrackSize.y)));
            }
            Execute();
        }
        if (!destroyed_)
        {
            destroyed_ = true;
            Destroyed();
        }
        return result_;
    }
    void Destroyed()
    {
        auto stopTimers = [](PluginWindow& window) {
            for (auto& entry : window.timers)
                if (entry.second) { entry.second->stop(); entry.second->deleteLater(); }
            window.timers.clear();
        };
        stopTimers(self_);
        for (auto& control : controls_) stopTimers(*control);
        if (self_.subclass != nullptr)
            self_.subclass(Handle(&self_), WM_DESTROY, 0, 0);
        else
            Call(WM_DESTROY, 0, 0);
        for (auto& control : controls_)
            if (control->subclass != nullptr)
                control->subclass(Handle(control.get()), WM_DESTROY, 0, 0);
        for (auto& control : controls_)
            if (control->subclass != nullptr)
                control->subclass(Handle(control.get()), WM_NCDESTROY, 0, 0);
        if (self_.subclass != nullptr)
            self_.subclass(Handle(&self_), WM_NCDESTROY, 0, 0);
    }

    intptr_t Call(UINT message, uintptr_t wParam, intptr_t lParam)
    {
        return proc_ != nullptr ? proc_(Handle(&self_), message, wParam, lParam) : 0;
    }

    void SetModeless() { modeless_ = true; }
    bool Ended() const { return ended_; }
    void RunAsPage(QtPluginDialog* sheet, QPoint at)
    {
        sheet_ = sheet;
        setParent(sheet, Qt::Widget);
        setWindowModality(Qt::NonModal);
        PluginWindow* first = nullptr;
        for (size_t i = 0; i < ControlCount() && first == nullptr; i++)
            if ((ControlAtIndex(i)->Style() & WS_TABSTOP) != 0 && ControlAtIndex(i)->Visible() && ControlAtIndex(i)->Enabled())
                first = controls_[i].get();
        initializing_ = true;
        const intptr_t focusDefault = Call(WM_INITDIALOG, reinterpret_cast<uintptr_t>(first), param_);
        initializing_ = false;
        if (focusDefault == 0 || ownFocusSet_)
            KeepOwnFocus();
        Open(nullptr);
        move(at);
    }
    QtPluginDialog* Sheet() const { return sheet_; }
    void RunAsPanel(QWidget* parent, void* common)
    {
        fileDialog_ = common;
        setParent(parent, Qt::Widget);
        setWindowModality(Qt::NonModal);
        initializing_ = true;
        Call(WM_INITDIALOG, 0, param_);
        initializing_ = false;
        Open(nullptr);
        move(0, 0);
    }
    void* FileDialog() const { return fileDialog_; }
    void MarkSheet() { isSheet_ = true; }
    void PaintBackground(QImage& client) const override
    {
        if (sheet_ == nullptr || Painter().Colors().dark)
            return QtDialogHost::PaintBackground(client);
        const auto& w = Painter().Colors().window;
        client.fill(QColor(w.R, w.G, w.B));
    }
    bool StaticOnWindow(std::uint32_t id) const override { return sheet_ != nullptr ? true : QtDialogHost::StaticOnWindow(id); }
    bool ThemedTabPage() const override { return sheet_ != nullptr; }
    static constexpr UINT SheetStep = WM_APP + 0x3F00;
    static inline QtPluginDialog* (*CurrentPage)(QtPluginDialog* sheet) = nullptr;
    static inline QWidget* (*SheetTabs)(QtPluginDialog* sheet) = nullptr;
    void EndBy(intptr_t result)
    {
        result_ = result;
        ended_ = true;
        if (modeless_ && !destroyed_)
        {
            destroyed_ = true;
            Destroyed();
            LiveWindows().erase(&self_);
            for (auto& control : controls_)
                LiveWindows().erase(control.get());
        }
        if (!initializing_)
            End(static_cast<int>(result));
    }
    void OwnerGoing() override { EndBy(IDCANCEL); }
    void FocusSetByProcedure()
    {
        if (initializing_)
            ownFocusSet_ = true;
    }

    intptr_t DialogMessage(UINT message, uintptr_t wParam, intptr_t lParam)
    {
        switch (message)
        {
        case WM_SETTEXT:
            setWindowTitle(QString::fromStdWString(TextOf(lParam)));
            return TRUE;
        case WM_GETTEXT:
            return CopyOut(windowTitle().toStdWString(), wParam, lParam);
        case WM_GETTEXTLENGTH:
            return static_cast<intptr_t>(windowTitle().toStdWString().size());
        case DM_SETDEFID:
            return TRUE;
        case WM_NEXTDLGCTL:
            if (lParam != 0)
            {
                if (PluginWindow* w = Known(reinterpret_cast<void*>(wParam)); w != nullptr && !w->isDialog)
                    SetFocusTo(static_cast<int>(w->index));
            }
            return 0;
        case WM_CLOSE:
            if (Call(message, wParam, lParam) == 0 && !ended_)
                Call(WM_COMMAND, MAKEWPARAM(IDCANCEL, BN_CLICKED), 0);
            return 0;
        default:
            return Call(message, wParam, lParam);
        }
    }

    intptr_t ControlMessage(PluginWindow& w, UINT message, uintptr_t wParam, intptr_t lParam)
    {
        QtDialogControl* c = ControlOf(w);
        if (c == nullptr)
            return 0;
        auto* check = dynamic_cast<QtDialogCheck*>(c);
        auto* edit = dynamic_cast<QtDialogEdit*>(c);
        auto* multi = dynamic_cast<QtDialogMultiEdit*>(c);
        auto* combo = dynamic_cast<QtDialogCombo*>(c);
        auto* list = dynamic_cast<QtDialogListCombo*>(c);
        if (message >= LVM_FIRST && message < LVM_FIRST + 0x100)
            if (auto* view = dynamic_cast<QtDialogListView*>(c))
                return ListMessage(w, *view, message, wParam, lParam);
        switch (message)
        {
        case WM_SETTEXT:
            c->SetText(TextOf(lParam));
            if (combo != nullptr)
                w.current = -1;
            w.modified = false;
            Repaint();
            return TRUE;
        case WM_GETTEXT:
            return CopyOut(c->Text(), wParam, lParam);
        case WM_GETTEXTLENGTH:
            return static_cast<intptr_t>(c->Text().size());
        case EM_LIMITTEXT:
            if (multi != nullptr)
                multi->SetLimit(static_cast<size_t>(wParam));
            else if (auto* single = dynamic_cast<QtDialogEdit*>(c))
                single->SetLimit(static_cast<size_t>(wParam));
            return TRUE;
        case SAL_WM_SETFONTSPEC:
            c->SetOwnFont(lParam != 0 ? &pluginwindows::FontText(reinterpret_cast<const SalFontSpec*>(lParam)) : nullptr);
            if (LOWORD(wParam) != 0)
                Repaint();
            return 0;
        case HKM_SETHOTKEY:
            if (auto* hotKey = dynamic_cast<QtDialogHotKey*>(c))
                hotKey->SetHotKey(LOWORD(wParam));
            return 0;
        case HKM_GETHOTKEY:
            if (const auto* hotKey = dynamic_cast<QtDialogHotKey*>(c))
                return hotKey->HotKey();
            return 0;
        case SAL_WM_SETICONSURFACE:
            if (auto* icon = dynamic_cast<QtDialogIcon*>(c))
                icon->SetImage(pluginwindows::SurfaceCopy(reinterpret_cast<void*>(lParam)));
            return 0;
        case WM_SETFONT:
        case WM_SETREDRAW:
        case CB_LIMITTEXT:
        case EM_SCROLLCARET:
        case EM_SETMARGINS:
            return TRUE;
        case WM_GETFONT:
            return 0;
        case BM_GETCHECK:
            return check != nullptr ? check->CheckState() : BST_UNCHECKED;
        case BM_SETCHECK:
            if (check != nullptr)
            {
                check->SetCheckState(static_cast<int>(wParam));
                Repaint();
            }
            return 0;
        case BM_CLICK:
            c->Click();
            return 0;
        case BM_SETSTYLE:
            return 0;
        case EM_SETSEL:
            if (multi != nullptr)
                multi->SetEditSelection(static_cast<int>(wParam), static_cast<int>(lParam));
            if (combo != nullptr)
                combo->SetEditSelection(static_cast<int>(wParam), static_cast<int>(lParam));
            if (edit != nullptr)
            {
                const int length = static_cast<int>(edit->Text().size());
                const int start = static_cast<int>(wParam) < 0 ? 0 : static_cast<int>(wParam);
                const int end = static_cast<int>(lParam) < 0 ? length : static_cast<int>(lParam);
                edit->SetEditSelection(start, end);
                Repaint();
            }
            return 0;
        case EM_REPLACESEL:
            if (multi != nullptr)
                multi->ReplaceSelection(TextOf(lParam));
            if (edit != nullptr)
            {
                edit->ReplaceSelection(TextOf(lParam));
                Repaint();
            }
            return 0;
        case EM_GETMODIFY:
            return w.modified ? TRUE : FALSE;
        case EM_SETMODIFY:
            w.modified = wParam != 0;
            return 0;
        case EM_GETLINECOUNT:
            return multi != nullptr ? multi->LineCount() : 1;
        case EM_GETFIRSTVISIBLELINE:
            return multi != nullptr ? multi->FirstVisible() : 0;
        case EM_GETSEL:
            if (multi || edit || combo)
            {
                const int start = multi ? multi->SelectionStart() : edit ? edit->SelectionStart() : combo->SelectionStart();
                const int end = multi ? multi->SelectionEnd() : edit ? edit->SelectionEnd() : combo->SelectionEnd();
                if (wParam != 0)
                    *reinterpret_cast<DWORD*>(wParam) = static_cast<DWORD>(start);
                if (lParam != 0)
                    *reinterpret_cast<DWORD*>(lParam) = static_cast<DWORD>(end);
                return end > 0xffff ? -1 : MAKELONG(start, end);
            }
            return 0;
        case WM_COPY:
            if ((multi || edit || combo) && !(c->Style() & ES_PASSWORD))
                c->KeyPress(Qt::Key_C, Qt::ControlModifier, {});
            return 0;
        case EM_GETMARGINS:
            return 0;
        case EM_SETREADONLY:
            c->SetStyle(wParam != 0 ? (c->Style() | 0x0800) : (c->Style() & ~0x0800u));
            Repaint();
            return TRUE;
        case CB_GETEDITSEL:
            if (combo == nullptr)
                return 0;
            if (wParam != 0)
                *reinterpret_cast<DWORD*>(wParam) = static_cast<DWORD>(combo->SelectionStart());
            if (lParam != 0)
                *reinterpret_cast<DWORD*>(lParam) = static_cast<DWORD>(combo->SelectionEnd());
            return static_cast<LRESULT>((combo->SelectionStart() & 0xFFFF) | ((combo->SelectionEnd() & 0xFFFF) << 16));
        case EM_SETPASSWORDCHAR:
            if (edit != nullptr)
            {
                c->SetStyle(wParam != 0 ? (c->Style() | ES_PASSWORD) : (c->Style() & ~static_cast<uint32_t>(ES_PASSWORD)));
                edit->SetPasswordMask(static_cast<wchar_t>(wParam));
                Repaint();
            }
            return 0;
        case CB_SETEDITSEL:
            if (combo != nullptr)
                combo->SetEditSelection(static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)));
            return TRUE;
        default:
            break;
        }
        if (combo == nullptr && list == nullptr)
            return 0;
        auto push = [&]() {
            if (combo != nullptr)
                combo->SetItems(w.items);
            else
            {
                const int selected = list->Selected();
                list->SetItems(w.items);
                list->SetSelected(selected < static_cast<int>(w.items.size()) ? selected : -1);
            }
            Repaint();
        };
        auto selected = [&]() { return combo != nullptr ? w.current : list->Selected(); };
        auto select = [&](int row) {
            if (combo != nullptr)
            {
                if (row >= 0 && row < static_cast<int>(w.items.size()))
                    combo->SetCurrent(row);
                w.current = row >= 0 && row < static_cast<int>(w.items.size()) ? row : -1;
            }
            else
                list->SetSelected(row);
            Repaint();
        };
        const int count = static_cast<int>(w.items.size());
        switch (message)
        {
        case CB_ADDSTRING:
            w.items.push_back(TextOf(lParam));
            w.itemData.push_back(0);
            push();
            return count;
        case CB_INSERTSTRING:
        {
            const int at = static_cast<int>(wParam) < 0 || static_cast<int>(wParam) > count ? count : static_cast<int>(wParam);
            w.items.insert(w.items.begin() + at, TextOf(lParam));
            w.itemData.insert(w.itemData.begin() + at, 0);
            push();
            return at;
        }
        case CB_DELETESTRING:
            if (static_cast<int>(wParam) < 0 || static_cast<int>(wParam) >= count)
                return CB_ERR;
            w.items.erase(w.items.begin() + static_cast<long>(wParam));
            w.itemData.erase(w.itemData.begin() + static_cast<long>(wParam));
            push();
            return count - 1;
        case CB_RESETCONTENT:
            w.items.clear();
            w.itemData.clear();
            w.current = -1;
            push();
            return 0;
        case CB_GETCOUNT:
            return count;
        case CB_GETCURSEL:
            return selected();
        case CB_SETCURSEL:
            if (static_cast<int>(wParam) < 0 || static_cast<int>(wParam) >= count)
            {
                select(-1);
                return CB_ERR;
            }
            select(static_cast<int>(wParam));
            return static_cast<intptr_t>(wParam);
        case CB_GETLBTEXT:
            if (static_cast<int>(wParam) < 0 || static_cast<int>(wParam) >= count)
                return CB_ERR;
            return CopyOut(w.items[wParam], w.items[wParam].size() + 1, lParam);
        case CB_GETLBTEXTLEN:
            if (static_cast<int>(wParam) < 0 || static_cast<int>(wParam) >= count)
                return CB_ERR;
            return static_cast<intptr_t>(w.items[wParam].size());
        case CB_GETITEMDATA:
            if (static_cast<int>(wParam) < 0 || static_cast<int>(wParam) >= count)
                return CB_ERR;
            return w.itemData[wParam];
        case CB_SETITEMDATA:
            if (static_cast<int>(wParam) < 0 || static_cast<int>(wParam) >= count)
                return CB_ERR;
            w.itemData[wParam] = lParam;
            return TRUE;
        case CB_FINDSTRING:
        case CB_FINDSTRINGEXACT:
        case CB_SELECTSTRING:
        {
            const std::wstring text = TextOf(lParam);
            const int start = static_cast<int>(wParam) < 0 || static_cast<int>(wParam) >= count ? 0 : static_cast<int>(wParam) + 1;
            for (int n = 0; n < count; n++)
            {
                const int row = (start + n) % count;
                const bool match = message == CB_FINDSTRINGEXACT ? EqualNoCase(w.items[row], text) : StartsWithNoCase(w.items[row], text);
                if (match)
                {
                    if (message == CB_SELECTSTRING)
                        select(row);
                    return row;
                }
            }
            return CB_ERR;
        }
        case CB_GETDROPPEDSTATE:
            return combo != nullptr ? combo->Dropped() : list->Dropped();
        case CB_SHOWDROPDOWN:
            return TRUE;
        default:
            return 0;
        }
    }

    intptr_t ListNotify(size_t index, NMHDR& header, UINT code)
    {
        header.hwndFrom = Handle(controls_[index].get());
        header.idFrom = ControlAtIndex(index)->Id();
        header.code = code;
        self_.longs[DWLP_MSGRESULT] = 0;
        const auto lParam = reinterpret_cast<intptr_t>(&header);
        const intptr_t taken = self_.subclass != nullptr ? self_.subclass(Handle(&self_), WM_NOTIFY, header.idFrom, lParam)
                                                         : Call(WM_NOTIFY, header.idFrom, lParam);
        return taken != 0 ? self_.longs[DWLP_MSGRESULT] : 0;
    }
    void ListItemChanged(size_t index, int item, UINT oldState, UINT newState)
    {
        const PluginWindow& w = *controls_[index];
        NMLISTVIEW nm{};
        nm.iItem = item;
        nm.uOldState = oldState;
        nm.uNewState = newState;
        nm.uChanged = LVIF_STATE;
        nm.lParam = item >= 0 && item < static_cast<int>(w.rows.size()) ? w.rows[static_cast<size_t>(item)].param : 0;
        ListNotify(index, nm.hdr, LVN_ITEMCHANGED);
    }
    void MakeList(std::uint32_t id, size_t index)
    {
        auto* list = ReplaceControl<QtDialogListView>(id);
        if (list == nullptr)
            return;
        PluginWindow* w = controls_[index].get();
        list->SetShowSelectionAlways((list->Style() & LVS_SHOWSELALWAYS) != 0);
        list->SetNoColumnHeader((list->Style() & LVS_NOCOLUMNHEADER) != 0);
        list->SetEnterToOwner(false);
        list->SetDisplayInfo(
            [w](int item, int column) {
                if (item < 0 || item >= static_cast<int>(w->rows.size()))
                    return std::wstring();
                const auto& cells = w->rows[static_cast<size_t>(item)].cells;
                return column >= 0 && column < static_cast<int>(cells.size()) ? cells[static_cast<size_t>(column)] : std::wstring();
            },
            [](int) { return -1; });
        list->SetOnChanged([this, w, list, index]() {
            const int before = w->listFocus, now = list->FocusedItem();
            if (before == now)
                return;
            w->listFocus = now;
            if (before >= 0)
                ListItemChanged(index, before, LVIS_FOCUSED | LVIS_SELECTED, 0);
            if (now >= 0)
                ListItemChanged(index, now, 0, LVIS_FOCUSED | (list->Selected(now) ? LVIS_SELECTED : 0u));
        });
        list->SetOnKeyDown([this, index](int key, Qt::KeyboardModifiers modifiers) {
            NMLVKEYDOWN nm{};
            nm.wVKey = static_cast<WORD>(pluginwindows::OwnVirtualKey(QKeyEvent(QEvent::KeyPress, key, modifiers)));
            ListNotify(index, nm.hdr, LVN_KEYDOWN);
            return key == Qt::Key_Menu || (key == Qt::Key_F10 && (modifiers & Qt::ShiftModifier) != 0);
        });
        list->SetOnDoubleClick([this, index](int item) {
            QTimer::singleShot(0, this, [this, index, item]() {
                NMLISTVIEW nm{};
                nm.iItem = item;
                if (!ended_)
                    ListNotify(index, nm.hdr, NM_DBLCLK);
            });
        });
        list->SetOnContextMenu([this, index](const QPoint&) {
            QTimer::singleShot(0, this, [this, index]() {
                NMLISTVIEW nm{};
                nm.iItem = static_cast<QtDialogListView*>(ControlAtIndex(index))->FocusedItem();
                if (!ended_)
                    ListNotify(index, nm.hdr, NM_RCLICK);
            });
        });
        list->SetItemColors([this, w, index](int item, SalRgb& background, SalRgb& text) {
            NMLVCUSTOMDRAW nm{};
            nm.nmcd.dwDrawStage = CDDS_PREPAINT;
            if ((ListNotify(index, nm.nmcd.hdr, NM_CUSTOMDRAW) & CDRF_NOTIFYITEMDRAW) == 0)
                return false;
            nm.nmcd.dwDrawStage = CDDS_ITEMPREPAINT;
            nm.nmcd.dwItemSpec = static_cast<DWORD_PTR>(item);
            nm.nmcd.lItemlParam = item < static_cast<int>(w->rows.size()) ? w->rows[static_cast<size_t>(item)].param : 0;
            nm.clrText = RGB(text.R, text.G, text.B);
            nm.clrTextBk = RGB(background.R, background.G, background.B);
            if ((ListNotify(index, nm.nmcd.hdr, NM_CUSTOMDRAW) & CDRF_NEWFONT) == 0)
                return false;
            text = {GetRValue(nm.clrText), GetGValue(nm.clrText), GetBValue(nm.clrText)};
            background = {GetRValue(nm.clrTextBk), GetGValue(nm.clrTextBk), GetBValue(nm.clrTextBk)};
            return true;
        });
    }
    intptr_t ListMessage(PluginWindow& w, QtDialogListView& list, UINT message, uintptr_t wParam, intptr_t lParam)
    {
        const int item = static_cast<int>(wParam), count = static_cast<int>(w.rows.size());
        const bool known = item >= 0 && item < count;
        switch (message)
        {
        case LVM_INSERTCOLUMNW:
        {
            const auto* column = reinterpret_cast<const LVCOLUMNW*>(lParam);
            if (column == nullptr)
                return -1;
            list.InsertColumn((column->mask & LVCF_TEXT) != 0 && column->pszText != nullptr ? column->pszText : L"",
                              (column->mask & LVCF_FMT) != 0 && (column->fmt & LVCFMT_RIGHT) != 0);
            const int index = list.ColumnCount() - 1;
            if ((column->mask & LVCF_WIDTH) != 0)
                list.SetColumnWidth(static_cast<size_t>(index), column->cx);
            return index;
        }
        case LVM_SETCOLUMNWIDTH:
            list.SetColumnWidth(static_cast<size_t>(wParam), static_cast<int>(lParam));
            return TRUE;
        case LVM_GETITEMCOUNT:
            return count;
        case LVM_DELETEALLITEMS:
            w.rows.clear();
            w.listFocus = -1;
            list.SetItemCount(0);
            return TRUE;
        case LVM_INSERTITEMW:
        {
            const auto* value = reinterpret_cast<const LVITEMW*>(lParam);
            if (value == nullptr || value->iItem < 0)
                return -1;
            const int at = std::min(value->iItem, count);
            PluginWindow::ListItem row;
            row.cells.emplace_back((value->mask & LVIF_TEXT) != 0 && value->pszText != nullptr ? value->pszText : L"");
            row.param = (value->mask & LVIF_PARAM) != 0 ? value->lParam : 0;
            w.rows.insert(w.rows.begin() + at, std::move(row));
            if (w.listFocus >= at)
                ++w.listFocus;
            list.InsertItem(at);
            return at;
        }
        case LVM_SETITEMTEXTW:
        {
            const auto* value = reinterpret_cast<const LVITEMW*>(lParam);
            if (!known || value == nullptr || value->iSubItem < 0)
                return FALSE;
            auto& cells = w.rows[wParam].cells;
            if (cells.size() <= static_cast<size_t>(value->iSubItem))
                cells.resize(static_cast<size_t>(value->iSubItem) + 1);
            cells[static_cast<size_t>(value->iSubItem)] = value->pszText != nullptr ? value->pszText : L"";
            list.SetItemText();
            return TRUE;
        }
        case LVM_GETITEMW:
        {
            auto* value = reinterpret_cast<LVITEMW*>(lParam);
            if (value == nullptr || value->iItem < 0 || value->iItem >= count)
                return FALSE;
            const auto& row = w.rows[static_cast<size_t>(value->iItem)];
            if ((value->mask & LVIF_PARAM) != 0)
                value->lParam = row.param;
            if ((value->mask & LVIF_STATE) != 0)
                value->state = ListState(list, value->iItem) & value->stateMask;
            if ((value->mask & LVIF_TEXT) != 0 && value->pszText != nullptr && value->cchTextMax > 0)
                CopyOut(value->iSubItem >= 0 && static_cast<size_t>(value->iSubItem) < row.cells.size()
                            ? row.cells[static_cast<size_t>(value->iSubItem)]
                            : std::wstring(),
                        static_cast<uintptr_t>(value->cchTextMax), reinterpret_cast<intptr_t>(value->pszText));
            return TRUE;
        }
        case LVM_SETITEMSTATE:
        {
            const auto* value = reinterpret_cast<const LVITEMW*>(lParam);
            if (value == nullptr || (item != -1 && !known))
                return FALSE;
            if (item == -1)
            {
                list.SetItemState(-1, (value->stateMask & LVIS_FOCUSED) == 0, (value->state & value->stateMask & LVIS_SELECTED) != 0);
                return TRUE;
            }
            const UINT state = (ListState(list, item) & ~value->stateMask) | (value->state & value->stateMask);
            if ((state & LVIS_SELECTED) != 0 && (list.Style() & LVS_SINGLESEL) != 0)
                for (int other = 0; other < count; ++other)
                    if (other != item && list.Selected(other))
                        list.SetItemState(other, list.FocusedItem() == other && (state & LVIS_FOCUSED) == 0, false);
            list.SetItemState(item, (state & LVIS_FOCUSED) != 0, (state & LVIS_SELECTED) != 0);
            return TRUE;
        }
        case LVM_GETITEMSTATE:
            return known ? static_cast<intptr_t>(ListState(list, item) & static_cast<UINT>(lParam)) : 0;
        case LVM_GETNEXTITEM:
            for (int next = item + 1; next < count; ++next)
                if (((lParam & LVNI_FOCUSED) == 0 || list.FocusedItem() == next) && ((lParam & LVNI_SELECTED) == 0 || list.Selected(next)))
                    return next;
            return -1;
        case LVM_GETITEMRECT:
        {
            auto* rect = reinterpret_cast<RECT*>(lParam);
            if (!known || rect == nullptr)
                return FALSE;
            const QRect label = list.LabelRect(item).translated(-list.Rect().topLeft());
            *rect = {rect->left == LVIR_LABEL ? label.left() : 0, label.top(),
                     rect->left == LVIR_LABEL ? label.left() + label.width() : list.RowsWidth(), label.top() + label.height()};
            return TRUE;
        }
        case LVM_ENSUREVISIBLE:
            list.ShowItem(item);
            return known ? TRUE : FALSE;
        case LVM_GETEXTENDEDLISTVIEWSTYLE:
            return static_cast<intptr_t>(w.listStyle);
        case LVM_SETEXTENDEDLISTVIEWSTYLE:
        {
            const uint32_t before = w.listStyle;
            const uint32_t mask = wParam != 0 ? static_cast<uint32_t>(wParam) : ~0u;
            w.listStyle = (before & ~mask) | (static_cast<uint32_t>(lParam) & mask);
            list.SetFullRowSelect((w.listStyle & LVS_EX_FULLROWSELECT) != 0);
            return static_cast<intptr_t>(before);
        }
        default:
            return 0;
        }
    }
    static UINT ListState(const QtDialogListView& list, int item)
    {
        return (list.FocusedItem() == item ? LVIS_FOCUSED : 0u) | (list.Selected(item) ? LVIS_SELECTED : 0u);
    }

    void Command(std::uint32_t id) override
    {
        QTimer::singleShot(0, this, [this, id]() {
            if (ended_)
                return;
            PluginWindow* w = Item(id);
            Call(WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), reinterpret_cast<intptr_t>(w));
        });
    }
    void Clicked(std::uint32_t id) override { Command(id); }
    void EditUpdated(std::uint32_t id) override
    {
        PluginWindow* w = Item(id);
        if (w != nullptr)
            w->modified = true;
        Call(WM_COMMAND, MAKEWPARAM(id, EN_UPDATE), reinterpret_cast<intptr_t>(w));
        Call(WM_COMMAND, MAKEWPARAM(id, EN_CHANGE), reinterpret_cast<intptr_t>(w));
    }
    void FocusLeft(std::uint32_t id) override
    {
        PluginWindow* w = Item(id);
        if (w == nullptr || ended_)
            return;
        const std::wstring cls = ClassOf(*w);
        if (EqualNoCase(cls, L"Edit"))
            Call(WM_COMMAND, MAKEWPARAM(id, EN_KILLFOCUS), reinterpret_cast<intptr_t>(w));
        else if (EqualNoCase(cls, L"ComboBox"))
            Call(WM_COMMAND, MAKEWPARAM(id, CBN_KILLFOCUS), reinterpret_cast<intptr_t>(w));
    }

    PluginMenu* Menu() { return menu_; }
    bool SetDialogMenu(PluginMenu* menu)
    {
        if (menu == menu_)
            return true;
        auto* bar = MakeBar(menu, this);
        if (menu && !bar)
            return false;
        if (menu_)
            menu_->window = nullptr;
        delete bar_;
        bar_ = bar;
        menu_ = menu;
        const int height = bar ? bar->NeededHeight() : 0;
        const int delta = height - menuTop_;
        menuTop_ = height;
        if (delta)
            for (size_t i = 0; i < ControlCount(); ++i)
            {
                auto* c = ControlAtIndex(i);
                c->SetRect(c->Rect().translated(0, delta));
            }
        if (bar)
        {
            menu->window = &self_;
            bar->setObjectName(QStringLiteral("pluginDialogMenuBar"));
            bar->setGeometry(0, 0, ClientWidth(), height);
            BindMenuBar(*bar, menu, &self_);
            bar->SetChosen([this](unsigned id) {
                QTimer::singleShot(0, this, [this, id]() {
                    if (!ended_)
                        Send(&self_, WM_COMMAND, MAKEWPARAM(id, 0), 0);
                });
            });
            bar->show();
        }
        if (delta && minimumHeight() == maximumHeight())
            SetClientHeight(ClientHeight() + delta);
        return true;
    }
    int MenuTop() const { return menuTop_; }
    void Place(int x, int y, int cx, int cy, uint32_t flags)
    {
        placed_ = true;
        if ((flags & SWP_NOMOVE) == 0)
            placeAt_ = QPoint(x, y);
        if ((flags & SWP_NOSIZE) == 0)
            placeSize_ = QSize(cx, cy);
        if (isVisible())
            ApplyPlace();
        else if (placeSize_)
        {
            const QSize before = size();
            resize(std::max(1, placeSize_->width()), std::max(1, placeSize_->height()));
            QResizeEvent resized(size(), before);
            resizeEvent(&resized);
        }
    }

protected:
    void showEvent(QShowEvent* event) override
    {
        QtDialogHost::showEvent(event);
        if (shown_)
            return;
        shown_ = true;
        Call(WM_SHOWWINDOW, TRUE, 0);
        if (placed_)
            QTimer::singleShot(0, this, [this]() { ApplyPlace(); });
    }
    void ClientResized() override
    {
        if (bar_ != nullptr)
            bar_->setGeometry(0, 0, ClientWidth(), menuTop_);
        Call(WM_SIZE, isMaximized() ? SIZE_MAXIMIZED : SIZE_RESTORED,
             MAKELPARAM(ClientWidth(), std::max(0, ClientHeight() - menuTop_)));
    }
    bool focusNextPrevChild(bool next) override
    {
        QtPluginDialog* sheet = sheet_ != nullptr ? sheet_ : (isSheet_ ? this : nullptr);
        QWidget* tabs = sheet != nullptr && SheetTabs != nullptr ? SheetTabs(sheet) : nullptr;
        if (tabs != nullptr && tabs->hasFocus())
        {
            QtPluginDialog* to = next ? (CurrentPage ? CurrentPage(sheet) : nullptr) : sheet;
            if (to != nullptr)
            {
                to->setFocus(Qt::TabFocusReason);
                to->FocusEdge(!next);
            }
            return true;
        }
        if (tabs != nullptr && TabWraps(!next) && (sheet_ != nullptr ? !next : next))
        {
            tabs->setFocus(Qt::TabFocusReason);
            return true;
        }
        if ((sheet_ != nullptr || isSheet_) && TabWraps(!next))
        {
            QtPluginDialog* to = sheet_ != nullptr ? sheet_ : (CurrentPage ? CurrentPage(this) : nullptr);
            if (to != nullptr)
            {
                to->setFocus(Qt::TabFocusReason);
                to->FocusEdge(!next);
                return true;
            }
        }
        if (fileDialog_ != nullptr && TabWraps(!next))
            return QWidget::focusNextPrevChild(next);
        return QtDialogHost::focusNextPrevChild(next);
    }
    void keyPressEvent(QKeyEvent* event) override
    {
        const int key = event->key();
        if (key == Qt::Key_F1 && event->modifiers() == Qt::NoModifier)
        {
            QTimer::singleShot(0, this, [this] {
                if (ended_) return;
                HELPINFO info{}; info.cbSize = sizeof(info); info.iContextType = 1;
                info.hItemHandle = Handle(&self_);
                Call(WM_HELP, 0, reinterpret_cast<intptr_t>(&info));
            });
            event->accept(); return;
        }
        if ((event->modifiers() & Qt::ControlModifier) != 0 && (sheet_ != nullptr || isSheet_) &&
            (key == Qt::Key_Tab || key == Qt::Key_Backtab || key == Qt::Key_PageDown || key == Qt::Key_PageUp))
        {
            const bool back = key == Qt::Key_Backtab || key == Qt::Key_PageUp ||
                              (key == Qt::Key_Tab && (event->modifiers() & Qt::ShiftModifier) != 0);
            QtPluginDialog* sheet = sheet_ != nullptr ? sheet_ : this;
            QTimer::singleShot(0, sheet, [sheet, back]() { sheet->Call(SheetStep, back ? static_cast<uintptr_t>(-1) : 1u, 0); });
            return;
        }
        if (fileDialog_ != nullptr && (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Escape))
        {
            event->ignore();
            return;
        }
        if (sheet_ != nullptr && (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) == 0 &&
            (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Escape))
        {
            sheet_->Command(key == Qt::Key_Escape ? IDCANCEL : IDOK);
            return;
        }
        if (bar_ != nullptr && (event->modifiers() & Qt::AltModifier) != 0 &&
            ((key >= Qt::Key_A && key <= Qt::Key_Z) || (key >= Qt::Key_0 && key <= Qt::Key_9)))
        {
            const wchar_t letter = static_cast<wchar_t>(std::towlower(static_cast<wint_t>(key)));
            for (size_t i = 0; i < menu_->items.size(); i++)
            {
                const std::wstring& label = menu_->items[i].text;
                const size_t amp = label.find(L'&');
                if (amp != std::wstring::npos && amp + 1 < label.size() && std::towlower(label[amp + 1]) == letter &&
                    !HasMnemonic(letter))
                {
                    bar_->OpenPopup(static_cast<int>(i), true);
                    return;
                }
            }
        }
        QtDialogHost::keyPressEvent(event);
    }

private:
    static std::uint32_t StyleOf(const SalLangDialog& dialog)
    {
        std::uint32_t style = 0;
        for (const std::string& name : dialog.Style)
        {
            if (name == "WS_THICKFRAME")
                style |= WS_THICKFRAME;
            else if (name == "WS_MINIMIZEBOX")
                style |= WS_MINIMIZEBOX;
            else if (name == "WS_MAXIMIZEBOX")
                style |= WS_MAXIMIZEBOX;
        }
        return style;
    }
    bool HasMnemonic(wchar_t letter) const
    {
        for (size_t i = 0; i < ControlCount(); i++)
        {
            const std::wstring text = ControlAtIndex(i)->Text();
            const size_t amp = text.find(L'&');
            if (amp != std::wstring::npos && amp + 1 < text.size() && std::towlower(text[amp + 1]) == letter)
                return true;
        }
        return false;
    }
    void ApplyPlace()
    {
        if (placeAt_)
            move(*placeAt_);
        if (placeSize_)
            resize(std::max(1, placeSize_->width()), std::max(1, placeSize_->height()));
    }
    void Notify(std::uint32_t id, WORD code, size_t index)
    {
        Call(WM_COMMAND, MAKEWPARAM(id, code), reinterpret_cast<intptr_t>(controls_[index].get()));
    }

    SalWindowProc proc_;
    intptr_t param_;
    PluginWindow self_;
    std::vector<std::unique_ptr<PluginWindow>> controls_;
    intptr_t result_ = IDCANCEL;
    bool ended_ = false;
    bool modeless_ = false;
    bool destroyed_ = false;
    bool initializing_ = false;
    bool ownFocusSet_ = false;
    PluginMenu* menu_ = nullptr;
    int menuTop_ = 0;
    QtMenuBar* bar_ = nullptr;
    void* fileDialog_ = nullptr;
    QtPluginDialog* sheet_ = nullptr;
    bool isSheet_ = false;
    bool shown_ = false;
    bool placed_ = false;
    std::optional<QPoint> placeAt_;
    std::optional<QSize> placeSize_;
};

LRESULT CALLBACK DialogWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    PluginWindow* w = Known(window);
    return w != nullptr && w->isDialog ? w->dialog->DialogMessage(message, wParam, lParam) : 0;
}

LRESULT CALLBACK DefaultControlProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    PluginWindow* w = Known(window);
    return w != nullptr && !w->isDialog ? w->dialog->ControlMessage(*w, message, wParam, lParam) : 0;
}

struct HostWindow
{
    WNDPROC subclass = nullptr;
    std::map<int, LONG_PTR> longs;
    std::function<intptr_t(uint32_t message, uintptr_t wParam, intptr_t lParam)> answer;
    QPointer<QWidget> widget;
    std::map<int, HostWindow*> items;
};
std::unordered_set<const HostWindow*>& LiveHostWindows()
{
    static std::unordered_set<const HostWindow*> windows;
    return windows;
}
HostWindow* KnownHost(void* window)
{
    auto* w = static_cast<HostWindow*>(window);
    return w != nullptr && LiveHostWindows().count(w) != 0 ? w : nullptr;
}
LRESULT CALLBACK HostWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    HostWindow* w = KnownHost(window);
    return w != nullptr && w->answer ? w->answer(message, wParam, lParam) : 0;
}

QWidget* Shown(QWidget* window)
{
    if (window != nullptr && window->isVisible())
        return window;
    for (QWidget* top : QApplication::topLevelWidgets())
        if (top->isVisible() && top->parentWidget() == nullptr && top->windowType() != Qt::Dialog)
            return top;
    return nullptr;
}

std::map<void*, QPointer<QWidget>>& HostWidgets()
{
    static std::map<void*, QPointer<QWidget>> widgets; return widgets;
}
QWidget* HostWidget(void* handle)
{
    if (!handle) return nullptr;
    const auto found = HostWidgets().find(handle);
    if (found != HostWidgets().end()) {
        if (found->second) return found->second;
        HostWidgets().erase(found);
    }
    return QWidget::find(static_cast<WId>(reinterpret_cast<uintptr_t>(handle)));
}
QWidget* OwnerOf(void* parent)
{
    if (PluginWindow* w = Known(parent))
        return w->dialog;
    if (QWidget* own = pluginwindows::OwnTopWidget(parent))
        return Shown(own);
    if (parent != nullptr)
        if (QWidget* widget = HostWidget(parent))
            return Shown(widget->window());
    return Shown(QApplication::activeWindow());
}

intptr_t RunPluginDialog(void* module, int resId, void* parent, SalWindowProc proc, intptr_t param)
{
    const std::shared_ptr<const CLanguageCatalog> catalog = SalFindAttachedLanguageCatalog(module);
    const SalLangDialog* dialog = catalog != nullptr ? catalog->FindDialog(static_cast<uint32_t>(resId)) : nullptr;
    if (dialog == nullptr)
        return -1;
    auto* menu = MenuOf(catalog.get(), *dialog);
    const int menuHeight = MenuHeight(menu);
    QtPluginDialog host(*dialog, OwnerOf(parent), proc, param, menu, menuHeight);
    return host.Run();
}

std::vector<QtPluginDialog*>& RunningModeless()
{
    static std::vector<QtPluginDialog*> running;
    return running;
}

void* CreatePluginDialog(void* module, int resId, void* parent, SalWindowProc proc, intptr_t param)
{
    const std::shared_ptr<const CLanguageCatalog> catalog = SalFindAttachedLanguageCatalog(module);
    const SalLangDialog* dialog = catalog != nullptr ? catalog->FindDialog(static_cast<uint32_t>(resId)) : nullptr;
    if (dialog == nullptr)
        return nullptr;
    auto* menu = MenuOf(catalog.get(), *dialog);
    const int menuHeight = MenuHeight(menu);
    auto* host = new QtPluginDialog(*dialog, OwnerOf(parent), proc, param, menu, menuHeight);
    host->SetModeless();
    QTimer::singleShot(0, host, [host]() {
        RunningModeless().push_back(host);
        host->Run();
        auto& running = RunningModeless();
        running.erase(std::find(running.begin(), running.end(), host));
        LiveWindows().erase(&host->Self());
        host->hide();
        host->deleteLater();
    });
    return &host->Self();
}

class QtSheetTabs final : public QWidget, public SalAccessibleProvider
{
public:
    QtSheetTabs(QWidget* parent, std::vector<std::wstring> titles, const QtGdiText& text, std::function<void(int)> chosen)
        : QWidget(parent), titles_(std::move(titles)), text_(text), chosen_(std::move(chosen))
    {
        setObjectName(QStringLiteral("pluginSheetTabs"));
        setFocusPolicy(Qt::ClickFocus);
        int x = 2;
        for (const std::wstring& title : titles_)
        {
            const int w = std::max(text_.PlainWidth(title), 6 * text_.Metrics().aveCharWidth) + 12;
            rects_.push_back(QRect(x, 2, w, text_.Metrics().height + 6));
            x += w;
        }
    }
    int TabHeight() const { return text_.Metrics().height + 8; }
    void SetCurrent(int index)
    {
        current_ = index;
        update();
    }
    SalAccessibleNode AccessibleSelf() const override
    {
        SalAccessibleNode n;
        n.role = SalAccessibleRole::PageTabList;
        n.rect = SalAccessibleRect{0, 0, width(), height()};
        return n;
    }
    int AccessibleChildCount() const override { return static_cast<int>(titles_.size()); }
    SalAccessibleNode AccessibleChild(int index) const override
    {
        SalAccessibleNode n;
        if (index < 0 || index >= static_cast<int>(titles_.size()))
            return n;
        n.role = SalAccessibleRole::PageTab;
        n.name = AccessibleLabelText(titles_[static_cast<size_t>(index)]);
        const QRect r = rects_[static_cast<size_t>(index)];
        n.rect = SalAccessibleRect{r.left(), r.top(), r.right() + 1, r.bottom() + 1};
        n.state.selected = index == current_;
        n.state.focused = index == current_ && hasFocus();
        n.defaultAction = L"Switch";
        return n;
    }
    bool AccessibleDoDefaultAction(int index) override
    {
        QTimer::singleShot(0, this, [this, index]() { chosen_(index); });
        return true;
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        const QtControlColors& c = QtControls().Colors();
        QImage image(size(), QImage::Format_RGB32);
        image.fill(QColor(c.face.R, c.face.G, c.face.B));
        const int itemBottom = rects_.empty() ? TabHeight() : rects_.front().bottom() + 1;
        const int count = static_cast<int>(rects_.size());
        auto edges = [this](int i) {
            return (i == 0 ? 1 : 0) | (rects_[static_cast<size_t>(i)].right() + 1 + 2 == width() ? 2 : 0);
        };
        auto label = [this, &image](size_t i, const QRect& item) {
            const std::wstring shown = AccessibleLabelText(titles_[i]);
            const int width = text_.PlainWidth(shown), left = item.left() + (item.width() - width) / 2;
            const QRect area(left, item.top(), std::max(0, item.right() - left), item.height());
            QImage cell = image.copy(area);
            text_.DrawPlain(cell, 0, static_cast<int>(i) == current_ ? 1 : 2, shown, QColor(0, 0, 0));
            QPainter(&image).drawImage(area.topLeft(), cell);
        };
        for (int i = 0; i < count; ++i)
            if (i != current_)
            {
                QtDrawThemePart(image, rects_[static_cast<size_t>(i)].adjusted(0, 0, 0, 2), QtTheme::TabItem(1 + edges(i), 1));
                label(static_cast<size_t>(i), rects_[static_cast<size_t>(i)]);
            }
        QtDrawThemePart(image, QRect(0, itemBottom - 1, width(), height() - (itemBottom - 1)), QtTheme::TabPane());
        if (current_ >= 0 && current_ < count)
        {
            const QRect item = rects_[static_cast<size_t>(current_)];
            const QRect r = item.adjusted(-2, -2, 2, 1);
            QtDrawThemePart(image, r, QtTheme::TabItem(5 + edges(current_), 3));
            label(static_cast<size_t>(current_), item);
            if (hasFocus())
            {
                QPainter p(&image);
                p.setPen(QColor(0, 0, 0));
                const QRect f = r.adjusted(3, 3, -3, -2);
                for (int x = f.left(); x <= f.right(); x += 2)
                    p.drawPoint(x, f.top()), p.drawPoint(x, f.bottom());
                for (int y = f.top(); y <= f.bottom(); y += 2)
                    p.drawPoint(f.left(), y), p.drawPoint(f.right(), y);
            }
        }
        QPainter(this).drawImage(0, 0, image);
    }
    void focusInEvent(QFocusEvent*) override { update(); }
    void focusOutEvent(QFocusEvent*) override { update(); }
    void keyPressEvent(QKeyEvent* event) override
    {
        const int count = static_cast<int>(titles_.size());
        int to = -1;
        switch (event->key())
        {
        case Qt::Key_Left:
        case Qt::Key_Up: to = current_ - 1; break;
        case Qt::Key_Right:
        case Qt::Key_Down: to = current_ + 1; break;
        case Qt::Key_Home: to = 0; break;
        case Qt::Key_End: to = count - 1; break;
        default: QWidget::keyPressEvent(event); return;
        }
        if (to >= 0 && to < count && to != current_)
            chosen_(to);
    }
    void mousePressEvent(QMouseEvent* event) override
    {
        for (size_t i = 0; i < rects_.size(); ++i)
            if (rects_[i].contains(event->position().toPoint()))
            {
                chosen_(static_cast<int>(i));
                return;
            }
    }

private:
    std::vector<std::wstring> titles_;
    std::vector<QRect> rects_;
    const QtGdiText& text_;
    std::function<void(int)> chosen_;
    int current_ = -1;
};

struct SheetPage
{
    SalSheetPage source;
    const SalLangDialog* dialog = nullptr;
    std::shared_ptr<const CLanguageCatalog> catalog;
    QtPluginDialog* made = nullptr;
};
struct PluginSheet
{
    QtPluginDialog* host = nullptr;
    std::vector<SheetPage> pages;
    int start = 0, current = -1;
    uint32_t flags = 0;
    int (*callback)(void*, uint32_t, intptr_t) = nullptr;
    QtSheetTabs* tabs = nullptr;
    QRect area;
};
std::map<const void*, PluginSheet*>& Sheets()
{
    static std::map<const void*, PluginSheet*> sheets;
    return sheets;
}
constexpr std::uint32_t SheetTabsId = 12320, SheetPageId = 0, SheetApplyId = 12321;

intptr_t NotifyPage(PluginSheet& sheet, int index, UINT code)
{
    QtPluginDialog* page = index >= 0 && index < static_cast<int>(sheet.pages.size()) ? sheet.pages[static_cast<size_t>(index)].made : nullptr;
    if (page == nullptr)
        return 0;
    page->Self().longs[DWLP_MSGRESULT] = 0;
    struct
    {
        NMHDR hdr;
        LPARAM lParam;
    } notify{};
    notify.hdr.hwndFrom = Handle(&sheet.host->Self());
    notify.hdr.code = code;
    page->Call(WM_NOTIFY, 0, reinterpret_cast<intptr_t>(&notify));
    return page->Self().longs[DWLP_MSGRESULT];
}
void SelectPage(PluginSheet& sheet, int index)
{
    if (index < 0 || index >= static_cast<int>(sheet.pages.size()) || index == sheet.current)
        return;
    if (sheet.current >= 0 && sheet.pages[static_cast<size_t>(sheet.current)].made != nullptr)
        sheet.pages[static_cast<size_t>(sheet.current)].made->hide();
    SheetPage& page = sheet.pages[static_cast<size_t>(index)];
    sheet.current = index;
    const bool stripFocused = sheet.tabs != nullptr && sheet.tabs->hasFocus();
    if (sheet.tabs != nullptr)
        sheet.tabs->SetCurrent(index);
    if (PluginWindow* w = sheet.host->Item(SheetPageId))
        if (QtDialogControl* frame = sheet.host->ControlOf(*w))
            frame->SetText(page.source.title != nullptr ? std::wstring(page.source.title) : page.dialog->Caption);
    if (page.made == nullptr)
    {
        page.made = new QtPluginDialog(*page.dialog, sheet.host, page.source.proc, page.source.param);
        page.made->RunAsPage(sheet.host, sheet.area.topLeft());
    }
    page.made->show();
    page.made->raise();
    NotifyPage(sheet, index, PSN_SETACTIVE);
    if (stripFocused)
    {
        QPointer<QWidget> strip(sheet.tabs);
        strip->setFocus(Qt::OtherFocusReason);
        QTimer::singleShot(0, strip, [strip]() {
            if (strip != nullptr)
                strip->setFocus(Qt::OtherFocusReason);
        });
        return;
    }
    QPointer<QtPluginDialog> shown(page.made);
    QTimer::singleShot(0, shown, [shown]() {
        if (shown != nullptr)
            shown->setFocus(Qt::OtherFocusReason);
    });
}
void ChoosePage(PluginSheet& sheet, int index)
{
    if (index == sheet.current)
        return;
    if (NotifyPage(sheet, sheet.current, PSN_KILLACTIVE) != 0)
        return;
    SelectPage(sheet, index);
}
void EndSheet(PluginSheet& sheet, intptr_t result)
{
    for (SheetPage& page : sheet.pages)
        if (page.made != nullptr)
            page.made->Destroyed();
    sheet.host->EndBy(result);
}
intptr_t SheetProc(void* window, uint32_t message, uintptr_t wParam, intptr_t lParam)
{
    const auto found = Sheets().find(window);
    if (found == Sheets().end())
        return 0;
    PluginSheet& sheet = *found->second;
    switch (message)
    {
    case WM_INITDIALOG:
    {
        QtPluginDialog& host = *sheet.host;
        auto rectOf = [&host](std::uint32_t id) {
            PluginWindow* w = host.Item(id);
            QtDialogControl* c = w != nullptr ? host.ControlOf(*w) : nullptr;
            return c != nullptr ? c->Rect() : QRect();
        };
        std::vector<std::wstring> titles;
        for (const SheetPage& page : sheet.pages)
            titles.push_back(page.source.title != nullptr ? std::wstring(page.source.title) : page.dialog->Caption);
        sheet.tabs = new QtSheetTabs(&host, titles, host.Text(), [&sheet](int index) { ChoosePage(sheet, index); });
        sheet.tabs->setGeometry(rectOf(SheetTabsId));
        sheet.tabs->show();
        sheet.area = rectOf(SheetPageId);
        if (sheet.callback != nullptr)
            sheet.callback(window, PSCB_INITIALIZED, 0);
        SelectPage(sheet, sheet.start >= 0 && sheet.start < static_cast<int>(sheet.pages.size()) ? sheet.start : 0);
        return FALSE;
    }
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDOK:
        {
            if (NotifyPage(sheet, sheet.current, PSN_KILLACTIVE) != 0)
                return 0;
            for (size_t i = 0; i < sheet.pages.size(); ++i)
            {
                const intptr_t answer = NotifyPage(sheet, static_cast<int>(i), PSN_APPLY);
                if (answer == PSNRET_INVALID || answer == PSNRET_INVALID_NOCHANGEPAGE)
                {
                    SelectPage(sheet, static_cast<int>(i));
                    return 0;
                }
            }
            EndSheet(sheet, 1);
            return 0;
        }
        case IDCANCEL:
            for (size_t i = 0; i < sheet.pages.size(); ++i)
                NotifyPage(sheet, static_cast<int>(i), PSN_RESET);
            EndSheet(sheet, 0);
            return 0;
        case IDHELP:
            NotifyPage(sheet, sheet.current, PSN_HELP);
            return 0;
        default:
            return 0;
        }
    case PSM_SETCURSEL:
    {
        int index = static_cast<int>(wParam);
        for (size_t i = 0; i < sheet.pages.size(); ++i)
            if (lParam != 0 && sheet.pages[i].made != nullptr && reinterpret_cast<intptr_t>(&sheet.pages[i].made->Self()) == lParam)
                index = static_cast<int>(i);
        SelectPage(sheet, index);
        return TRUE;
    }
    case QtPluginDialog::SheetStep:
    {
        const int count = static_cast<int>(sheet.pages.size());
        const int step = static_cast<intptr_t>(wParam) < 0 ? -1 : 1;
        ChoosePage(sheet, ((sheet.current < 0 ? 0 : sheet.current) + step + count) % count);
        return 0;
    }
    case PSM_GETCURRENTPAGEHWND:
        return sheet.current >= 0 && sheet.pages[static_cast<size_t>(sheet.current)].made != nullptr
                   ? reinterpret_cast<intptr_t>(&sheet.pages[static_cast<size_t>(sheet.current)].made->Self())
                   : 0;
    case PSM_GETTABCONTROL:
        return reinterpret_cast<intptr_t>(window);
    case TCM_GETCURSEL:
        return sheet.current;
    default:
        return 0;
    }
}

SalLangDialog SheetTemplate(const std::wstring& caption, const std::vector<SheetPage>& pages, uint32_t flags)
{
    int cx = 0, cy = 0;
    for (const SheetPage& page : pages)
        cx = std::max(cx, page.dialog->Rect.Cx), cy = std::max(cy, page.dialog->Rect.Cy);
    const int tabs = 13, margin = 7, inset = 4, button = 50, gap = 4, buttonHeight = 14;
    SalLangDialog d;
    d.Name = "PROPSHEET";
    d.Caption = caption;
    d.Style = {"WS_POPUP", "WS_CAPTION", "WS_SYSMENU", "DS_MODALFRAME", "DS_SETFONT"};
    d.HasFont = pages.front().dialog->HasFont;
    d.Font = pages.front().dialog->Font;
    const int width = margin + inset + cx + inset + margin;
    const int buttonsTop = margin + tabs + inset + cy + inset + margin;
    d.Rect = SalLangRect{0, 0, width, buttonsTop + buttonHeight + margin};
    auto control = [&d](std::uint32_t id, const wchar_t* cls, const std::wstring& text, SalLangRect rect,
                        std::vector<std::string> style) {
        SalLangControl c;
        c.Id = id;
        c.Class = cls;
        c.Text = text;
        c.Rect = rect;
        c.Style = std::move(style);
        d.Controls.push_back(std::move(c));
    };
    control(SheetPageId, L"#32770", pages.front().source.title != nullptr ? std::wstring(pages.front().source.title)
                                                                         : pages.front().dialog->Caption,
            SalLangRect{margin + inset, margin + tabs + inset, cx, cy}, {"WS_CHILD", "WS_VISIBLE"});
    std::vector<std::pair<std::uint32_t, std::wstring>> buttons = {{IDOK, L"OK"}, {IDCANCEL, L"Cancel"}, {SheetApplyId, L"&Apply"}};
    if ((flags & PSH_HASHELP) != 0)
        buttons.push_back({IDHELP, L"Help"});
    int x = width - margin - static_cast<int>(buttons.size()) * button - (static_cast<int>(buttons.size()) - 1) * gap;
    for (const auto& [id, text] : buttons)
    {
        std::vector<std::string> style = {"WS_CHILD", "WS_TABSTOP", id == IDOK ? "BS_DEFPUSHBUTTON" : "BS_PUSHBUTTON"};
        if (id != SheetApplyId || (flags & PSH_NOAPPLYNOW) == 0)
            style.push_back("WS_VISIBLE");
        control(id, L"Button", text, SalLangRect{x, buttonsTop, button, buttonHeight}, style);
        x += button + gap;
    }
    control(SheetTabsId, L"SysTabControl32", L"", SalLangRect{margin, margin, width - 2 * margin, tabs + inset + cy + inset},
            {"WS_CHILD", "WS_VISIBLE"});
    return d;
}

QtPluginDialog* CurrentPageOf(QtPluginDialog* host)
{
    const auto found = Sheets().find(&host->Self());
    if (found == Sheets().end() || found->second->current < 0)
        return nullptr;
    return found->second->pages[static_cast<size_t>(found->second->current)].made;
}

QWidget* SheetTabsOf(QtPluginDialog* host)
{
    const auto found = Sheets().find(&host->Self());
    return found != Sheets().end() ? found->second->tabs : nullptr;
}

intptr_t RunPluginSheet(void* parent, const wchar_t* caption, const SalSheetPage* pages, int count, int start, uint32_t flags,
                        int (*callback)(void* sheet, uint32_t message, intptr_t lParam))
{
    PluginSheet sheet;
    for (int i = 0; i < count; ++i)
    {
        SheetPage page;
        page.source = pages[i];
        page.catalog = SalFindAttachedLanguageCatalog(pages[i].module);
        page.dialog = page.catalog != nullptr ? page.catalog->FindDialog(static_cast<uint32_t>(pages[i].resId)) : nullptr;
        if (page.dialog == nullptr)
            return -1;
        sheet.pages.push_back(std::move(page));
    }
    if (sheet.pages.empty())
        return -1;
    sheet.start = start;
    sheet.flags = flags;
    sheet.callback = callback;
    const SalLangDialog layout = SheetTemplate(caption != nullptr ? caption : L"", sheet.pages, flags);
    int pageCx = 0, pageCy = 0;
    for (const SheetPage& page : sheet.pages)
        pageCx = std::max(pageCx, page.dialog->Rect.Cx), pageCy = std::max(pageCy, page.dialog->Rect.Cy);
    auto place = [pageCx, pageCy](DialogLayout& d, const DialogBaseUnits& base) {
        const int mx = DialogMulDiv(4, base.x, 4), my = DialogMulDiv(4, base.y, 8);
        const int pageW = DialogMulDiv(pageCx, base.x, 4), pageH = DialogMulDiv(pageCy, base.y, 8);
        const int row = base.y + 9, inset = 4;
        const int bw = DialogMulDiv(50, base.x, 4), bh = DialogMulDiv(14, base.y, 8), gap = DialogMulDiv(4, base.x, 4);
        const DialogPixelRect tabs{mx, my, pageW + 2 * inset, row + pageH + inset};
        const int buttonsTop = tabs.y + tabs.cy + my;
        d.clientWidth = mx + tabs.cx + mx;
        d.clientHeight = buttonsTop + bh + my;
        constexpr std::uint32_t visible = 0x10000000;
        int buttons = 0;
        for (const DialogControlLayout& item : d.controls)
            if (item.control != nullptr && item.control->Class == L"Button" && (item.style & visible) != 0)
                ++buttons;
        int x = d.clientWidth - mx - buttons * bw - (buttons - 1) * gap;
        DialogPixelRect previous{x, buttonsTop, bw, bh};
        for (DialogControlLayout& item : d.controls)
        {
            if (item.control == nullptr)
                continue;
            if (item.control->Id == SheetTabsId)
                item.rect = tabs;
            else if (item.control->Id == SheetPageId)
                item.rect = {tabs.x + inset, tabs.y + row, pageW, pageH};
            else if (item.control->Class == L"Button" && (item.style & visible) == 0)
                item.rect = previous;
            else if (item.control->Class == L"Button")
            {
                item.rect = previous = {x, buttonsTop, bw, bh};
                x += bw + gap;
            }
        }
    };
    QtPluginDialog host(layout, OwnerOf(parent), &SheetProc, 0, {}, 0, place);
    host.setObjectName(QStringLiteral("pluginPropertySheet"));
    host.MarkSheet();
    QtPluginDialog::CurrentPage = &CurrentPageOf;
    QtPluginDialog::SheetTabs = &SheetTabsOf;
    sheet.host = &host;
    Sheets()[&host.Self()] = &sheet;
    const intptr_t result = host.Run();
    Sheets().erase(&host.Self());
    return result;
}

bool WindowlessPlatform()
{
    const QString name = QGuiApplication::platformName();
    return name == QLatin1String("minimal") || name == QLatin1String("offscreen");
}
int ChooseFontOf(void* owner, wchar_t face[32], int32_t* height, int32_t* weight, int32_t* italic, int fixedPitch,
                 int32_t* pointSize10)
{
    if (WindowlessPlatform())
        return FALSE;
    QFont initial(QString::fromWCharArray(face));
    if (*height != 0)
        initial.setPixelSize(std::max(1, *height < 0 ? -*height : *height));
    initial.setBold(*weight >= 700);
    initial.setItalic(*italic != 0);
    QFontDialog dialog(OwnerOf(owner));
    if (fixedPitch != 0)
        dialog.setOption(QFontDialog::MonospacedFonts);
    dialog.setCurrentFont(initial);
    if (dialog.exec() == 0)
        return FALSE;
    const QFont picked = dialog.selectedFont();
    const std::wstring family = picked.family().left(31).toStdWString();
    std::fill(face, face + 32, L'\0');
    std::copy(family.begin(), family.end(), face);
    const int points = picked.pointSize() > 0 ? picked.pointSize() : (picked.pixelSize() * 72 + 48) / 96;
    *height = picked.pixelSize() > 0 ? -picked.pixelSize() : -((points * 96 + 36) / 72);
    *weight = picked.bold() ? 700 : 400;
    *italic = picked.italic() ? 1 : 0;
    *pointSize10 = points * 10;
    return TRUE;
}
int ChooseColorOf(void* owner, uint32_t* color)
{
    static DWORD custom[16] = {};
    SalRgb chosen{static_cast<uint8_t>(*color & 0xFF), static_cast<uint8_t>((*color >> 8) & 0xFF), static_cast<uint8_t>((*color >> 16) & 0xFF)};
    if (!QtChooseColor(OwnerOf(owner), chosen, custom))
        return FALSE;
    *color = RGB(chosen.R, chosen.G, chosen.B);
    return TRUE;
}

intptr_t Send(void* window, uint32_t message, uintptr_t wParam, intptr_t lParam)
{
    if (pluginwindows::OwnIsOwn(window))
        return pluginwindows::OwnSend(window, message, wParam, lParam);
    if (HostWindow* h = KnownHost(window); h != nullptr)
        return (h->subclass != nullptr ? h->subclass : &HostWindowProc)(static_cast<HWND>(window), message, wParam, lParam);
    PluginWindow* w = Known(window);
    if (w == nullptr)
        return 0;
    if (w->isDialog)
        return w->subclass != nullptr ? w->subclass(Handle(w), message, wParam, lParam)
                                      : w->dialog->DialogMessage(message, wParam, lParam);
    if (w->subclass != nullptr)
        return w->subclass(Handle(w), message, wParam, lParam);
    return w->dialog->ControlMessage(*w, message, wParam, lParam);
}

void* DlgItem(void* dialog, int id)
{
    if (HostWindow* h = KnownHost(dialog); h != nullptr)
    {
        const auto found = h->items.find(id);
        return found != h->items.end() ? found->second : nullptr;
    }
    PluginWindow* w = Known(dialog);
    return w != nullptr && w->isDialog ? w->dialog->Item(static_cast<std::uint32_t>(id)) : nullptr;
}

int EndDialogOf(void* dialog, intptr_t result)
{
    PluginWindow* w = Known(dialog);
    if (w == nullptr || !w->isDialog)
        return FALSE;
    w->dialog->EndBy(result);
    return TRUE;
}

int IsWindowOf(void* window)
{
    return Known(window) != nullptr || KnownHost(window) != nullptr || pluginwindows::OwnIsOwn(window) ||
        HostWidget(window) ? TRUE : FALSE;
}
void* ParentOf(void* window)
{
    if (pluginwindows::OwnIsOwn(window))
        return pluginwindows::OwnParent(window);
    PluginWindow* w = Known(window);
    if (w != nullptr && w->isDialog && w->dialog->Sheet() != nullptr)
        return &w->dialog->Sheet()->Self();
    if (w != nullptr && w->isDialog && w->dialog->FileDialog() != nullptr)
        return w->dialog->FileDialog();
    return w != nullptr && !w->isDialog ? &w->dialog->Self() : nullptr;
}
int CtrlId(void* window)
{
    if (pluginwindows::OwnIsOwn(window))
        return pluginwindows::OwnCtrlId(window);
    PluginWindow* w = Known(window);
    QtDialogControl* c = w != nullptr ? w->dialog->ControlOf(*w) : nullptr;
    return c != nullptr ? static_cast<int>(c->Id()) : 0;
}
int Enable(void* window, int enable)
{
    if (pluginwindows::OwnIsOwn(window))
        return pluginwindows::OwnEnable(window, enable);
    PluginWindow* w = Known(window);
    QtDialogControl* c = w != nullptr ? w->dialog->ControlOf(*w) : nullptr;
    if (c == nullptr) {
        auto* widget = w ? w->dialog : HostWidget(window);
        if (!widget) return FALSE;
        const bool disabled = !widget->isEnabled(); widget->setEnabled(enable != 0); return disabled ? TRUE : FALSE;
    }
    const bool wasDisabled = !c->Enabled();
    c->SetEnabled(enable != 0);
    w->dialog->Repaint();
    return wasDisabled ? TRUE : FALSE;
}
int IsEnabled(void* window)
{
    if (pluginwindows::OwnIsOwn(window))
        return pluginwindows::OwnIsEnabled(window);
    PluginWindow* w = Known(window);
    if (w == nullptr) {
        auto* widget = HostWidget(window);
        return widget && widget->isEnabled() ? TRUE : FALSE;
    }
    QtDialogControl* c = w->dialog->ControlOf(*w);
    return c != nullptr ? (c->Enabled() ? TRUE : FALSE) : (w->dialog->isEnabled() ? TRUE : FALSE);
}
int Show(void* window, int command)
{
    if (pluginwindows::OwnIsOwn(window))
        return pluginwindows::OwnShow(window, command);
    PluginWindow* w = Known(window);
    QtDialogControl* c = w != nullptr ? w->dialog->ControlOf(*w) : nullptr;
    if (c == nullptr)
        return FALSE;
    const bool was = c->Visible();
    c->SetVisible(command != SW_HIDE);
    w->dialog->Repaint();
    return was ? TRUE : FALSE;
}
int IsVisible(void* window)
{
    if (pluginwindows::OwnIsOwn(window))
        return pluginwindows::OwnIsVisible(window);
    PluginWindow* w = Known(window);
    if (w == nullptr)
        return FALSE;
    QtDialogControl* c = w->dialog->ControlOf(*w);
    return c != nullptr ? (c->Visible() ? TRUE : FALSE) : (w->dialog->isVisible() ? TRUE : FALSE);
}
void* Focus()
{
    if (void* own = pluginwindows::OwnFocus())
        return own;
    for (QWidget* top : QApplication::topLevelWidgets())
        if (auto* dialog = dynamic_cast<QtPluginDialog*>(top); dialog != nullptr && dialog->isVisible() && dialog->isActiveWindow())
        {
            const int index = dialog->FocusIndex();
            return index >= 0 ? static_cast<void*>(dialog->ItemAt(static_cast<size_t>(index))) : &dialog->Self();
        }
    return nullptr;
}
void* SetFocusOf(void* window)
{
    if (pluginwindows::OwnIsOwn(window))
        return pluginwindows::OwnSetFocus(window);
    void* before = Focus();
    PluginWindow* w = Known(window);
    if (w != nullptr && !w->isDialog)
    {
        w->dialog->SetFocusTo(static_cast<int>(w->index));
        w->dialog->FocusSetByProcedure();
        w->dialog->Repaint();
    }
    return before;
}
void* ActiveWindow()
{
    for (QWidget* top : QApplication::topLevelWidgets())
        if (auto* dialog = dynamic_cast<QtPluginDialog*>(top); dialog != nullptr && dialog->isActiveWindow())
            return &dialog->Self();
    QWidget* active = QApplication::activeWindow();
    return active != nullptr ? reinterpret_cast<void*>(static_cast<uintptr_t>(active->winId())) : nullptr;
}
intptr_t WindowLong(void* window, int index)
{
    if (pluginwindows::OwnIsOwn(window))
        return pluginwindows::OwnWindowLong(window, index);
    if (HostWindow* h = KnownHost(window); h != nullptr)
    {
        if (index == GWLP_WNDPROC)
            return reinterpret_cast<intptr_t>(h->subclass != nullptr ? h->subclass : &HostWindowProc);
        auto it = h->longs.find(index);
        return it != h->longs.end() ? it->second : 0;
    }
    PluginWindow* w = Known(window);
    if (w == nullptr)
        return 0;
    QtDialogControl* c = w->dialog->ControlOf(*w);
    switch (index)
    {
    case GWLP_WNDPROC:
        if (w->subclass != nullptr)
            return reinterpret_cast<intptr_t>(w->subclass);
        return w->isDialog ? reinterpret_cast<intptr_t>(&DialogWindowProc) : reinterpret_cast<intptr_t>(&DefaultControlProc);
    case GWL_STYLE:
        return c != nullptr ? static_cast<intptr_t>(c->Style()) : 0;
    case GWLP_ID:
        return c != nullptr ? static_cast<intptr_t>(c->Id()) : 0;
    default:
    {
        auto it = w->longs.find(index);
        return it != w->longs.end() ? it->second : 0;
    }
    }
}
intptr_t SetWindowLongOf(void* window, int index, intptr_t value)
{
    if (pluginwindows::OwnIsOwn(window))
        return pluginwindows::OwnSetWindowLong(window, index, value);
    if (HostWindow* h = KnownHost(window); h != nullptr)
    {
        const intptr_t before = WindowLong(window, index);
        if (index == GWLP_WNDPROC)
        {
            auto proc = reinterpret_cast<WNDPROC>(value);
            h->subclass = proc == &HostWindowProc ? nullptr : proc;
        }
        else
            h->longs[index] = value;
        return before;
    }
    PluginWindow* w = Known(window);
    if (w == nullptr)
        return 0;
    const intptr_t before = WindowLong(window, index);
    QtDialogControl* c = w->dialog->ControlOf(*w);
    switch (index)
    {
    case GWLP_WNDPROC:
    {
        auto proc = reinterpret_cast<WNDPROC>(value);
        w->subclass = proc == (w->isDialog ? &DialogWindowProc : &DefaultControlProc) ? nullptr : proc;
        break;
    }
    case GWL_STYLE:
        if (c != nullptr)
        {
            c->SetStyle(static_cast<std::uint32_t>(value));
            w->dialog->Repaint();
        }
        break;
    default:
        w->longs[index] = value;
        break;
    }
    return before;
}
int RectOf(void* window, int client, int32_t rect[4])
{
    if (pluginwindows::OwnIsOwn(window))
        return pluginwindows::OwnRect(window, client, rect);
    if (HostWindow* h = KnownHost(window); h != nullptr && h->widget != nullptr)
    {
        const QRect r(client == 1 ? QPoint(0, 0) : h->widget->mapToGlobal(QPoint(0, 0)), h->widget->size());
        rect[0] = r.left(), rect[1] = r.top(), rect[2] = r.left() + r.width(), rect[3] = r.top() + r.height();
        return TRUE;
    }
    PluginWindow* w = Known(window);
    if (w == nullptr)
    {
        QWidget* widget = nullptr;
        const WId id = static_cast<WId>(reinterpret_cast<uintptr_t>(window));
        for (QWidget* top : QApplication::topLevelWidgets())
            if (window != nullptr && top->isVisible() && top->internalWinId() == id)
                widget = top;
        if (widget == nullptr)
            return FALSE;
        const QRect r = client == 1 ? QRect(QPoint(0, 0), widget->size())
                        : client == 2 ? QRect(widget->mapToGlobal(QPoint(0, 0)), widget->size())
                                      : widget->frameGeometry();
        rect[0] = r.left(), rect[1] = r.top(), rect[2] = r.left() + r.width(), rect[3] = r.top() + r.height();
        return TRUE;
    }
    QtDialogControl* c = w->dialog->ControlOf(*w);
    QRect r;
    if (c != nullptr)
        r = client == 1 ? QRect(0, 0, c->Rect().width(), c->Rect().height()) : c->Rect().translated(w->dialog->mapToGlobal(QPoint(0, 0)));
    else if (client != 0)
        r = QRect(client == 1 ? QPoint(0, 0) : w->dialog->mapToGlobal(QPoint(0, w->dialog->MenuTop())),
                  QSize(w->dialog->width(), std::max(0, w->dialog->height() - w->dialog->MenuTop())));
    else if (!w->dialog->isWindow())
        r = QRect(w->dialog->mapToGlobal(QPoint(0, 0)), w->dialog->size());
    else
        r = QRect(w->dialog->frameGeometry().topLeft(), w->dialog->size());
    rect[0] = r.left(), rect[1] = r.top(), rect[2] = r.left() + r.width(), rect[3] = r.top() + r.height();
    return TRUE;
}
int SetPos(void* window, int x, int y, int cx, int cy, uint32_t flags)
{
    if (pluginwindows::OwnIsOwn(window))
        return pluginwindows::OwnSetPos(window, x, y, cx, cy, flags);
    PluginWindow* w = Known(window);
    if (w == nullptr)
        return FALSE;
    QtDialogControl* c = w->dialog->ControlOf(*w);
    if (c == nullptr)
    {
        if (w->dialog->FileDialog() != nullptr)
        {
            if ((flags & SWP_NOSIZE) == 0)
                w->dialog->setFixedHeight(std::max(1, cy));
            return TRUE;
        }
        if ((w->dialog->windowFlags() & Qt::MSWindowsFixedSizeDialogHint) == 0)
            w->dialog->Place(x, y, cx, cy, flags);
        return TRUE;
    }
    QRect r = c->Rect();
    if ((flags & SWP_NOMOVE) == 0)
        r.moveTo(x, y + w->dialog->MenuTop());
    if ((flags & SWP_NOSIZE) == 0)
        r.setSize(QSize(cx, cy));
    c->SetRect(r);
    if ((flags & SWP_SHOWWINDOW) != 0)
        c->SetVisible(true);
    if ((flags & SWP_HIDEWINDOW) != 0)
        c->SetVisible(false);
    w->dialog->Repaint();
    return TRUE;
}
int EnumChildren(void* parent, SalWindowEnumProc proc, intptr_t param)
{
    if (pluginwindows::OwnIsOwn(parent))
        return pluginwindows::OwnEnumChildren(parent, proc, param);
    PluginWindow* w = Known(parent);
    if (w == nullptr || !w->isDialog)
        return FALSE;
    for (size_t i = 0;; i++)
    {
        PluginWindow* child = w->dialog->ItemAt(i);
        if (child == nullptr)
            break;
        if (!proc(child, param))
            break;
    }
    return TRUE;
}
int ClassName(void* window, wchar_t* name, int size)
{
    if (pluginwindows::OwnIsOwn(window))
        return pluginwindows::OwnClassName(window, name, size);
    PluginWindow* w = Known(window);
    const std::wstring cls = w != nullptr ? w->dialog->ClassOf(*w) : std::wstring();
    return static_cast<int>(CopyOut(cls, static_cast<uintptr_t>(size < 0 ? 0 : size), reinterpret_cast<intptr_t>(name)));
}
int MessageBoxOf(void* owner, const wchar_t* text, const wchar_t* caption, uint32_t type)
{
    const auto& service = MessageBoxService();
    return service ? service(owner, text, caption, type) : IDCANCEL;
}

PaintSurface* SurfaceOf(void* surface)
{
    return surface != nullptr && surface == CurrentSurface().handle ? &CurrentSurface() : nullptr;
}
QRect AreaOf(const PaintSurface& s, const int32_t r[4])
{
    return QRect(QPoint(r[0], r[1]), QPoint(r[2] - 1, r[3] - 1)).translated(s.rect.topLeft());
}
QColor ColorOf(uint32_t colorref) { return QColor(colorref & 0xFF, (colorref >> 8) & 0xFF, (colorref >> 16) & 0xFF); }
void* BeginPaintOf(void* window, int32_t rect[4])
{
    PaintSurface& s = CurrentSurface();
    if (s.window == nullptr || s.window != Known(window))
        return nullptr;
    if (s.handle == nullptr)
    {
        s.handle = pluginwindows::OwnCreateSurface(s.place.width(), s.place.height());
        s.client = pluginwindows::SurfacePicture(s.handle);
        s.rect = s.client->rect();
        QPainter(s.client).drawImage(QPoint(0, 0), *s.under, s.place);
    }
    rect[0] = rect[1] = 0;
    rect[2] = s.rect.width();
    rect[3] = s.rect.height();
    return s.handle;
}
int FillRectOf(void* surface, const int32_t r[4], uint32_t color)
{
    PaintSurface* s = SurfaceOf(surface);
    if (s == nullptr)
        return 0;
    QPainter(s->client).fillRect(AreaOf(*s, r) & s->rect, ColorOf(color));
    return 1;
}
int DrawTextOf(void* surface, const wchar_t* chars, int length, const int32_t r[4], uint32_t format, uint32_t color,
               int transparent, uint32_t background)
{
    PaintSurface* s = SurfaceOf(surface);
    if (s == nullptr || chars == nullptr || length < 0)
        return 0;
    const QtGdiText& gdi = s->dialog->Text();
    std::wstring text(chars, static_cast<size_t>(length));
    const QRect area = AreaOf(*s, r);
    const QRect clip = area & s->rect;
    if ((format & DT_PATH_ELLIPSIS) != 0)
    {
        const size_t last = text.find_last_of(L"\\/");
        const wchar_t separator = last != std::wstring::npos ? text[last] : L'\\';
        const std::vector<int> widths = gdi.CumulativeWidths(text);
        const int total = widths.empty() ? 0 : widths.back();
        text = StaticTextPathEllipsis(text, widths, total, area.width(), gdi.PlainWidth(L"..."), separator).text;
    }
    const int width = gdi.PlainWidth(text);
    const int height = gdi.Metrics().height;
    const int x = (format & DT_RIGHT) != 0 ? area.right() + 1 - width : (format & DT_CENTER) != 0 ? area.left() + (area.width() - width) / 2
                                                                                                 : area.left();
    const bool single = (format & DT_SINGLELINE) != 0;
    const int y = single && (format & DT_BOTTOM) != 0    ? area.bottom() + 1 - height
                  : single && (format & DT_VCENTER) != 0 ? area.top() + area.height() / 2 - height / 2
                                                         : area.top();
    if (clip.isEmpty())
        return height;
    if (!transparent)
        QPainter(s->client).fillRect(QRect(x, y, width, height) & clip, ColorOf(background));
    QImage cell = s->client->copy(clip);
    gdi.DrawPlain(cell, x - clip.left(), y - clip.top(), text, ColorOf(color));
    QPainter(s->client).drawImage(clip.topLeft(), cell);
    return height;
}
uint32_t SysColorOf(int index)
{
    const QtControlColors& c = QtControls().Colors();
    auto ref = [](const SalRgb& rgb) { return static_cast<uint32_t>(rgb.R | (rgb.G << 8) | (rgb.B << 16)); };
    switch (index)
    {
    case 5: return ref(c.window);
    case 8: return ref(c.windowText);
    case 13: return ref(c.highlight);
    case 14: return ref(c.highlightText);
    case 15: return ref(c.face);
    case 17: return ref(c.grayText);
    case 18: return ref(c.text);
    case 20: return ref(c.systemHighlight);
    case 6: return ref(c.windowFrame);
    case 0: return ref(SalRgb{200, 200, 200});
    case 2: return ref(SalRgb{153, 180, 209});
    case 3: return ref(SalRgb{191, 205, 219});
    case 9: return ref(SalRgb{0, 0, 0});
    case 10: return ref(SalRgb{180, 180, 180});
    case 16: return ref(SalRgb{166, 166, 166});
    case 19: return ref(SalRgb{0, 0, 0});
    case 21: return ref(SalRgb{106, 106, 106});
    case 22: return ref(SalRgb{227, 227, 227});
    case 23: return ref(SalRgb{0, 0, 0});
    case 24: return ref(SalRgb{255, 255, 225});
    default: return 0;
    }
}

std::map<void*, PluginMenu*>& WindowMenus()
{
    static std::map<void*, PluginMenu*> menus;
    return menus;
}
void* MenuOfWindow(void* window)
{
    if (pluginwindows::OwnIsOwn(window))
    {
        auto it = WindowMenus().find(window);
        return it != WindowMenus().end() ? it->second : nullptr;
    }
    PluginWindow* w = Known(window);
    return w != nullptr && w->isDialog ? static_cast<void*>(w->dialog->Menu()) : nullptr;
}
int MenuStateOf(void* handle, uint32_t item, int byPosition, int set, uint32_t state)
{
    auto* menu = Menus().Get(handle);
    auto* row = menu ? menu->Find(item, byPosition) : nullptr;
    if (!row)
        return -1;
    const int before = static_cast<int>(row->state);
    if (set != 0)
        row->state = state;
    return before;
}

int SetTimerOf(void* window, uintptr_t id, uint32_t milliseconds)
{
    if (pluginwindows::OwnIsOwn(window))
        return pluginwindows::OwnSetTimer(window, id, milliseconds);
    auto* control = Known(window);
    if (!control) return FALSE;
    auto& timer = control->timers[id];
    if (timer) { timer->stop(); timer->deleteLater(); }
    timer = new QTimer(control->dialog);
    QObject::connect(timer, &QTimer::timeout, control->dialog, [window, id] {
        if (Known(window)) Send(window, WM_TIMER, id, 0);
    });
    timer->start(static_cast<int>(std::clamp<uint32_t>(milliseconds, 10, 0x7fffffff)));
    return TRUE;
}
int KillTimerOf(void* window, uintptr_t id)
{
    if (pluginwindows::OwnIsOwn(window))
        return pluginwindows::OwnKillTimer(window, id);
    auto* control = Known(window);
    if (!control) return FALSE;
    const auto found = control->timers.find(id);
    if (found == control->timers.end()) return FALSE;
    if (found->second) { found->second->stop(); found->second->deleteLater(); }
    control->timers.erase(found); return TRUE;
}

int PostToWindow(void* window, uint32_t message, uintptr_t wParam, intptr_t lParam)
{
    if (pluginwindows::OwnIsOwn(window))
        return pluginwindows::OwnPostMessage(window, message, wParam, lParam);
    if (Known(window) == nullptr && KnownHost(window) == nullptr)
        return 0;
    QMetaObject::invokeMethod(QCoreApplication::instance(), [window, message, wParam, lParam] {
        if (Known(window) != nullptr || KnownHost(window) != nullptr)
            Send(window, message, wParam, lParam);
    }, Qt::QueuedConnection);
    return 1;
}

void* LoadMenuOf(void* module, int resId)
{
    const std::shared_ptr<const CLanguageCatalog> catalog = SalFindAttachedLanguageCatalog(module);
    const SalLangMenu* source = catalog != nullptr ? catalog->FindMenu(static_cast<uint32_t>(resId)) : nullptr;
    return source ? BuildMenu(source->Items) : nullptr;
}
void* SubMenuOf(void* handle, int position)
{
    auto* menu = Menus().Get(handle);
    const auto* row = menu ? menu->Find(position, true) : nullptr;
    return row ? row->submenu : nullptr;
}
void* CreateMenuOf() { return Menus().Create(); }
int DestroyMenuOf(void* handle) { return Menus().Destroy(handle); }
int MenuCountOf(void* handle)
{
    const auto* menu = Menus().Get(handle);
    return menu ? static_cast<int>(menu->items.size()) : -1;
}
uint32_t MenuIdOf(void* handle, int position)
{
    auto* menu = Menus().Get(handle);
    const auto* row = menu ? menu->Find(position, true) : nullptr;
    return row && !row->submenu ? row->id : UINT32_MAX;
}
int MenuTextOf(void* handle, uint32_t key, int byPosition, wchar_t* text, int size)
{
    auto* menu = Menus().Get(handle);
    const auto* row = menu ? menu->Find(key, byPosition) : nullptr;
    if (!text || size <= 0)
        return row ? static_cast<int>(row->text.size()) : 0;
    const auto count = row ? std::min(row->text.size(), static_cast<size_t>(size - 1)) : 0;
    if (count)
        std::copy_n(row->text.data(), count, text);
    text[count] = 0;
    return static_cast<int>(count);
}
int WriteMenuOf(void* handle, uint32_t key, int byPosition, int insert, const SalMenuItem* value)
{
    auto* menu = Menus().Get(handle);
    if (!menu || !value || (value->mask & ~(MIIM_STATE | MIIM_ID | MIIM_SUBMENU | MIIM_STRING | MIIM_FTYPE | MIIM_TYPE)))
        return FALSE;
    PluginMenu* owner = menu;
    auto* row = menu->Find(key, byPosition, &owner);
    if (!row && (!insert || !byPosition))
        return FALSE;
    PluginMenu* child = nullptr;
    if (value->mask & MIIM_SUBMENU)
    {
        child = Menus().Get(value->submenu);
        if ((value->submenu && !child) || ((!row || insert || row->submenu != child) && !owner->CanAttach(child)))
            return FALSE;
    }
    if (insert)
    {
        const auto at = row ? owner->items.begin() + (row - owner->items.data()) : owner->items.end();
        row = &*owner->items.emplace(at);
    }
    if (value->mask & (MIIM_FTYPE | MIIM_TYPE))
        row->separator = (value->type & MFT_SEPARATOR) != 0;
    if (value->mask & (MIIM_STRING | MIIM_TYPE))
        row->text = value->text ? value->text : L"";
    if (value->mask & MIIM_ID)
        row->id = value->id;
    if (value->mask & MIIM_STATE)
        row->state = value->state;
    if (value->mask & MIIM_SUBMENU)
    {
        if (row->submenu)
            row->submenu->parent = nullptr;
        row->submenu = child;
        if (child)
            child->parent = owner;
    }
    return TRUE;
}
int SetMenuOf(void* window, void* handle)
{
    auto* menu = Menus().Get(handle);
    if ((handle && !menu) || (menu && (menu->parent || (menu->window && menu->window != window))))
        return FALSE;
    if (auto* w = Known(window); w && w->isDialog)
        return w->dialog->SetDialogMenu(menu);
    if (!pluginwindows::OwnIsOwn(window))
        return FALSE;
    std::unique_ptr<QtMenuBar> bar(MakeBar(menu, nullptr));
    if (menu && !bar)
        return FALSE;
    if (bar)
    {
        bar->setObjectName(QStringLiteral("pluginWindowMenuBar"));
        BindMenuBar(*bar, menu, window);
        bar->SetChosen([window](unsigned id) {
            QTimer::singleShot(0, [window, id]() {
                if (pluginwindows::OwnIsOwn(window))
                    Send(window, WM_COMMAND, MAKEWPARAM(id, 0), 0);
            });
        });
    }
    if (!pluginwindows::OwnSetMenuBar(window, bar.get(), bar ? bar->NeededHeight() : 0))
        return FALSE;
    bar.release();
    if (auto it = WindowMenus().find(window); it != WindowMenus().end())
    {
        it->second->window = nullptr;
        WindowMenus().erase(it);
    }
    if (menu)
    {
        menu->window = window;
        WindowMenus()[window] = menu;
    }
    return TRUE;
}
int TrackPopupOf(void* handle, int x, int y, void* window, int returnCommand)
{
    auto* menu = Menus().Get(handle);
    if (!menu || !PluginWindowMenuBar())
        return 0;
    std::unique_ptr<QtMenuBar> bar(PluginWindowMenuBar()({}, {}, OwnerOf(window)));
    if (bar == nullptr)
        return 0;
    Send(window, WM_ENTERMENULOOP, TRUE, 0);
    Send(window, WM_INITMENU, reinterpret_cast<uintptr_t>(menu), 0);
    Send(window, WM_INITMENUPOPUP, reinterpret_cast<uintptr_t>(menu), 0);
    const auto rows = PopupRows(Menus().Get(handle));
    unsigned chosen = 0;
    QEventLoop loop;
    bar->OpenDropDown(rows, QRect(QPoint(x, y), QSize(1, 1)), L"", [&loop]() { loop.quit(); }, false, -1,
                      [&chosen](unsigned id) { chosen = id; });
    loop.exec();
    Send(window, WM_EXITMENULOOP, TRUE, 0);
    if (chosen != 0 && returnCommand == 0 && window != nullptr)
        Send(window, WM_COMMAND, MAKEWPARAM(chosen, 0), 0);
    return returnCommand != 0 ? static_cast<int>(chosen) : (chosen != 0 ? TRUE : FALSE);
}
std::vector<std::unique_ptr<std::vector<pluginwindows::OwnAccelerator>>>& LoadedKeys()
{
    static std::vector<std::unique_ptr<std::vector<pluginwindows::OwnAccelerator>>> tables;
    return tables;
}
void* LoadAcceleratorsOf(void* module, int resId)
{
    const std::shared_ptr<const CLanguageCatalog> catalog = SalFindAttachedLanguageCatalog(module);
    const SalLangAcceleratorTable* source = catalog != nullptr ? catalog->FindAccelerators(static_cast<uint32_t>(resId)) : nullptr;
    if (source == nullptr)
        return nullptr;
    auto table = std::make_unique<std::vector<pluginwindows::OwnAccelerator>>();
    for (const SalLangAccelerator& a : source->Entries)
    {
        auto has = [&a](const char* flag) { return std::find(a.Flags.begin(), a.Flags.end(), flag) != a.Flags.end(); };
        pluginwindows::OwnAccelerator key;
        key.virtualKey = has("VIRTKEY") ? static_cast<int>(a.KeyCode) : static_cast<int>(std::towupper(static_cast<wint_t>(a.KeyCode)));
        key.modifiers = (has("SHIFT") ? 4 : 0) | (has("CONTROL") ? 8 : 0) | (has("ALT") ? 16 : 0);
        key.command = a.Id;
        table->push_back(key);
    }
    LoadedKeys().push_back(std::move(table));
    return LoadedKeys().back().get();
}
void* MakeAcceleratorsOf(const int32_t* keys, int count)
{
    if (keys == nullptr || count <= 0)
        return nullptr;
    auto table = std::make_unique<std::vector<pluginwindows::OwnAccelerator>>();
    for (int i = 0; i < count; ++i)
    {
        pluginwindows::OwnAccelerator key;
        key.virtualKey = keys[i * 3], key.modifiers = keys[i * 3 + 1], key.command = static_cast<unsigned>(keys[i * 3 + 2]);
        table->push_back(key);
    }
    LoadedKeys().push_back(std::move(table));
    return LoadedKeys().back().get();
}
int SetAcceleratorsOf(void* window, void* table)
{
    return pluginwindows::OwnSetAccelerators(window, static_cast<const std::vector<pluginwindows::OwnAccelerator>*>(table)) ? TRUE : FALSE;
}

int IsUiThread() { return QCoreApplication::instance() != nullptr && QThread::currentThread() == QCoreApplication::instance()->thread() ? TRUE : FALSE; }
void PumpEvents(uint32_t milliseconds) { QCoreApplication::processEvents(QEventLoop::AllEvents, static_cast<int>(milliseconds)); }

using posix::SubclassChain;
std::map<void*, std::shared_ptr<SubclassChain>>& Subclasses()
{
    static std::map<void*, std::shared_ptr<SubclassChain>> chains;
    return chains;
}
LRESULT CALLBACK DispatchSubclass(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    const auto it = Subclasses().find(window);
    if (it == Subclasses().end())
        return 0;
    const auto chain = it->second;
    return chain->Dispatch(window, message, wParam, lParam);
}
int GetSubclass(void* window, SalSubclassProc proc, uintptr_t id, uintptr_t* data)
{
    const auto it = Subclasses().find(window);
    return it != Subclasses().end() && IsWindowOf(window) && it->second->Get(proc, id, data);
}
int SetSubclass(void* window, SalSubclassProc proc, uintptr_t id, uintptr_t data)
{
    if (!proc || !IsWindowOf(window))
        return FALSE;
    auto it = Subclasses().find(window);
    if (it == Subclasses().end())
    {
        const auto base = reinterpret_cast<WNDPROC>(WindowLong(window, GWLP_WNDPROC));
        if (!base)
            return FALSE;
        it = Subclasses().emplace(window, std::make_shared<SubclassChain>(base)).first;
        SetWindowLongOf(window, GWLP_WNDPROC, reinterpret_cast<intptr_t>(&DispatchSubclass));
    }
    it->second->Set(proc, id, data);
    return TRUE;
}
int RemoveSubclass(void* window, SalSubclassProc proc, uintptr_t id)
{
    const auto it = Subclasses().find(window);
    return it != Subclasses().end() && it->second->Remove(proc, id);
}

uint32_t RevealItemOf(void* owner, const wchar_t* path)
{
    if (path == nullptr || *path == L'\0')
        return ERROR_INVALID_PARAMETER;
    std::wstring full(path);
    while (full.size() > 1 && full.back() == L'/')
        full.pop_back();
    const size_t slash = full.find_last_of(L'/');
    const std::wstring folder = slash == std::wstring::npos ? full : (slash == 0 ? std::wstring(L"/") : full.substr(0, slash));
    const std::wstring item = slash == std::wstring::npos ? std::wstring() : full.substr(slash + 1);
    return QtPlatformOpenFolder(reinterpret_cast<std::uintptr_t>(owner), folder, item);
}

template <auto Function> struct UiMenuService;
template <class Result, class... Args, Result (*Function)(Args...)>
struct UiMenuService<Function>
{
    static Result Call(Args... args)
    {
        Result result{};
        auto run = [&] { result = Function(args...); };
        pluginwindows::OwnRunOnUiThread([](void* context) { (*static_cast<decltype(run)*>(context))(); }, &run);
        return result;
    }
};

const SalWindowServices services = {
    SAL_WINDOW_SERVICES_VERSION,
    &RunPluginDialog,
    &UiMenuService<Send>::Call,
    &UiMenuService<DlgItem>::Call,
    &UiMenuService<EndDialogOf>::Call,
    &IsWindowOf,
    &UiMenuService<ParentOf>::Call,
    &UiMenuService<CtrlId>::Call,
    &UiMenuService<Enable>::Call,
    &UiMenuService<IsEnabled>::Call,
    &UiMenuService<Show>::Call,
    &UiMenuService<IsVisible>::Call,
    &UiMenuService<SetFocusOf>::Call,
    &UiMenuService<Focus>::Call,
    &UiMenuService<ActiveWindow>::Call,
    &UiMenuService<WindowLong>::Call,
    &UiMenuService<SetWindowLongOf>::Call,
    &RectOf,
    &UiMenuService<SetPos>::Call,
    &UiMenuService<EnumChildren>::Call,
    &UiMenuService<ClassName>::Call,
    &UiMenuService<MessageBoxOf>::Call,
    &BeginPaintOf,
    &FillRectOf,
    &DrawTextOf,
    &SysColorOf,
    &UiMenuService<MenuOfWindow>::Call,
    &UiMenuService<MenuStateOf>::Call,
    &IsUiThread,
    &PumpEvents,
    &UiMenuService<pluginwindows::OwnCreateWindow>::Call,
    &UiMenuService<pluginwindows::OwnDestroyWindow>::Call,
    &UiMenuService<pluginwindows::OwnSetText>::Call,
    &UiMenuService<pluginwindows::OwnGetText>::Call,
    &UiMenuService<pluginwindows::OwnInvalidate>::Call,
    &UiMenuService<pluginwindows::OwnUpdate>::Call,
    &UiMenuService<SetTimerOf>::Call,
    &UiMenuService<KillTimerOf>::Call,
    &UiMenuService<pluginwindows::OwnSetCapture>::Call,
    &PostToWindow,
    &UiMenuService<pluginwindows::OwnScrollBar>::Call,
    &UiMenuService<pluginwindows::OwnCaret>::Call,
    &UiMenuService<pluginwindows::OwnCursorPos>::Call,
    &pluginwindows::OwnAsyncKeyState,
    &UiMenuService<pluginwindows::OwnSetCursor>::Call,
    &UiMenuService<pluginwindows::OwnWindowState>::Call,
    &UiMenuService<pluginwindows::OwnScrollWindow>::Call,
    &UiMenuService<pluginwindows::OwnWindowSurface>::Call,
    &pluginwindows::OwnCreateSurface,
    &pluginwindows::OwnDestroySurface,
    &pluginwindows::OwnFill,
    &pluginwindows::OwnLine,
    &pluginwindows::OwnText,
    &pluginwindows::OwnMeasure,
    &pluginwindows::OwnBlit,
    &pluginwindows::OwnRunOnUiThread,
    &CreatePluginDialog,
    &pluginwindows::OwnLoadImage,
    &UiMenuService<LoadMenuOf>::Call,
    &UiMenuService<SetMenuOf>::Call,
    &UiMenuService<SubMenuOf>::Call,
    &UiMenuService<TrackPopupOf>::Call,
    &LoadAcceleratorsOf,
    &UiMenuService<SetAcceleratorsOf>::Call,
    &MakeAcceleratorsOf,
    &pluginwindows::OwnLoadCursor,
    &RunPluginSheet,
    &ChooseFontOf,
    &ChooseColorOf,
    &UiMenuService<SetSubclass>::Call,
    &UiMenuService<GetSubclass>::Call,
    &UiMenuService<RemoveSubclass>::Call,
    &SubclassChain::Forward,
    &UiMenuService<CreateMenuOf>::Call,
    &UiMenuService<DestroyMenuOf>::Call,
    &UiMenuService<MenuCountOf>::Call,
    &UiMenuService<MenuIdOf>::Call,
    &UiMenuService<MenuTextOf>::Call,
    &UiMenuService<WriteMenuOf>::Call,
    &UiMenuService<RevealItemOf>::Call,
    &pluginwindows::OwnSystemIcon,
    &pluginwindows::OwnIconFile,
    &UiMenuService<pluginwindows::OwnFileIcon>::Call,
    &pluginwindows::OwnAlphaSurface,
    &pluginwindows::OwnWriteSurface,
    &UiMenuService<pluginwindows::OwnTrackLeave>::Call,
    &pluginwindows::OwnDibSurface,
    &pluginwindows::OwnDrainUiCalls,
    &UiMenuService<pluginwindows::OwnScreens>::Call,
    &pluginwindows::OwnFillPattern,
    &pluginwindows::OwnDrawPixels,
    &pluginwindows::OwnReadSurface,
    &pluginwindows::OwnWriteAlpha,
    &UiMenuService<pluginwindows::OwnAcceptDrops>::Call,
    &UiMenuService<pluginwindows::OwnClipboardSequence>::Call,
    &UiMenuService<pluginwindows::OwnClipboardListener>::Call,
    &UiMenuService<pluginwindows::OwnClipboardPicture>::Call,
    &UiMenuService<pluginwindows::OwnSetClipboardPicture>::Call,
    &UiMenuService<pluginwindows::OwnHotKey>::Call,
    &UiMenuService<pluginwindows::OwnFileDialog>::Call,
    &UiMenuService<pluginwindows::OwnMoveToTrash>::Call,
    &UiMenuService<pluginwindows::OwnOpenExternal>::Call,
    &UiMenuService<pluginwindows::OwnDateTimeText>::Call,
    &UiMenuService<pluginwindows::OwnGetCapture>::Call,
    &UiMenuService<pluginwindows::OwnCaptureScreen>::Call,
    &UiMenuService<pluginwindows::OwnWallpaper>::Call,
    &UiMenuService<pluginwindows::OwnWallpaperFolder>::Call,
    &UiMenuService<pluginwindows::OwnChoosePrinter>::Call,
    &UiMenuService<pluginwindows::OwnPrinterCaps>::Call,
    &UiMenuService<pluginwindows::OwnPrintJob>::Call,
    &UiMenuService<pluginwindows::OwnPrintPixels>::Call,
    &UiMenuService<pluginwindows::OwnStatusBar>::Call,
};
}

unsigned TrackPluginMenu(const std::vector<QtPluginMenuRow>& rows, const QRect& below, void* window)
{
    QWidget* owner = OwnerOf(window);
    if (owner == nullptr || !PluginWindowMenuBar())
        return 0;
    QPointer<QtMenuBar> bar(PluginWindowMenuBar()({}, {}, owner));
    if (!bar)
        return 0;
    unsigned chosen = 0;
    QEventLoop loop;
    bar->OpenDropDown(PluginMenuRows(rows), below, L"", [&loop] { loop.quit(); }, false, -1, [&chosen](unsigned id) { chosen = id; });
    loop.exec();
    delete bar.data();
    return chosen;
}

void ReleasePluginWindowMenu(void* window)
{
    const auto it = WindowMenus().find(window);
    if (it == WindowMenus().end())
        return;
    it->second->window = nullptr;
    Menus().Destroy(it->second);
    WindowMenus().erase(it);
}

void ForgetPluginWindowSubclasses(void* window)
{
    const auto it = Subclasses().find(window);
    if (it == Subclasses().end())
        return;
    it->second->Invalidate();
    Subclasses().erase(it);
}
const void* PluginWindowBaseProcedure(void* window)
{
    const auto it = Subclasses().find(window);
    return it != Subclasses().end() ? reinterpret_cast<const void*>(it->second->Base()) : nullptr;
}
void RemovePluginModuleSubclasses(const void* moduleBase)
{
    for (auto& entry : Subclasses())
        entry.second->RemoveIf([moduleBase](SalSubclassProc proc) {
            Dl_info info{};
            return dladdr(reinterpret_cast<const void*>(proc), &info) && info.dli_fbase == moduleBase;
        });
}

bool SetPluginButtonFlags(void* window, std::uint32_t btfFlags)
{
    const auto* w = static_cast<const PluginWindow*>(window);
    if (w == nullptr || LiveWindows().count(w) == 0 || w->isDialog || w->dialog == nullptr)
        return false;
    auto* button = dynamic_cast<QtDialogPushButton*>(w->dialog->ControlOf(*w));
    if (button == nullptr)
        return false;
    std::uint32_t flags = 0;
    if ((btfFlags & 0x00000008  ) != 0)
        flags |= QtDialogPushButton::SallyRightArrow;
    if ((btfFlags & 0x00000010  ) != 0)
        flags |= QtDialogPushButton::SallyMore;
    if ((btfFlags & 0x00000001  ) != 0)
        flags |= QtDialogPushButton::SallyCheckBox;
    if ((btfFlags & 0x00000002  ) != 0)
        flags |= QtDialogPushButton::SallyDropDown;
    button->SetSallyButton(flags);
    w->dialog->update();
    return true;
}

namespace
{
class FileDialogPanel final : public QObject
{
public:
    FileDialogPanel(QFileDialog& dialog, const SalFileDialog& request, const SalLangDialog& layout, std::shared_ptr<const CLanguageCatalog> catalog)
        : QObject(&dialog), dialog_(dialog), parts_(dialog), request_(request), catalog_(std::move(catalog))
    {
        if (!parts_.Complete())
            return;
        common_.widget = &dialog;
        common_.answer = [this](uint32_t message, uintptr_t wParam, intptr_t lParam) -> intptr_t {
            if (message != CDM_GETSPEC)
                return 0;
            const std::wstring name = parts_.NameText();
            if (lParam != 0 && wParam > name.size())
                wmemcpy(reinterpret_cast<wchar_t*>(lParam), name.c_str(), name.size() + 1);
            return static_cast<intptr_t>(name.size() + 1);
        };
        Add(TypeLabelId, parts_.typeLabel);
        Add(TypeId, parts_.type).answer = [this](uint32_t message, uintptr_t, intptr_t) -> intptr_t {
            return message == CB_GETCURSEL ? parts_.TypeIndex() : 0;
        };
        Add(NameId, parts_.name).answer = [this](uint32_t message, uintptr_t wParam, intptr_t lParam) -> intptr_t {
            const std::wstring name = parts_.NameText();
            return message == WM_GETTEXT         ? CopyOut(name, wParam, lParam)
                   : message == WM_GETTEXTLENGTH ? static_cast<intptr_t>(name.size())
                                                 : 0;
        };
        Add(IDCANCEL, parts_.cancel);
        LiveHostWindows().insert(&common_);

        holder_ = new QWidget(&dialog);
        panel_ = new QtPluginDialog(layout, holder_, request.panelProc, request.panelParam);
        const QSize size = panel_->size();
        holder_->setMinimumWidth(size.width());
        holder_->setFixedHeight(size.height());
        parts_.grid->addWidget(holder_, parts_.grid->rowCount(), 0, 1, parts_.grid->columnCount());
        parts_.LayOut(dialog);
        dialog.setSizeGripEnabled(false);
        panel_->RunAsPanel(holder_, &common_);
        panel_->StartWithoutKeyboard();
        panel_->setFixedSize(holder_->width(), panel_->height());
        holder_->setFixedHeight(panel_->height());
        dialog.setFixedSize(dialog.width(), dialog.sizeHint().height());
        panel_->installEventFilter(this);
        parts_.OnNameChanged(this, [this] { Command(NameId, EN_CHANGE); });
        parts_.OnTypeChanged(this, [this] {
            Command(TypeId, CBN_SELCHANGE);
            Notify(CDN_TYPECHANGE, {});
        });
        QTimer::singleShot(0, this, [this] { parts_.FocusName(); });
        Notify(CDN_INITDONE, {});
    }
    ~FileDialogPanel() override
    {
        if (panel_ != nullptr)
        {
            panel_->Destroyed();
            LiveWindows().erase(&panel_->Self());
            delete panel_;
        }
        LiveHostWindows().erase(&common_);
        for (auto& item : items_)
            LiveHostWindows().erase(item.get());
        ForgetPluginWindowSubclasses(&common_);
    }
    void Accepted(const std::wstring& path) { Notify(CDN_FILEOK, path); }

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (watched == panel_ && event->type() == QEvent::Resize && holder_->height() != panel_->height())
        {
            const int more = panel_->height() - holder_->height();
            holder_->setFixedHeight(panel_->height());
            dialog_.setFixedHeight(dialog_.height() + more);
        }
        return false;
    }

private:
    static constexpr int TypeLabelId = 0x441, TypeId = 0x470, NameId = 0x480;
    HostWindow& Add(int id, QWidget* widget)
    {
        items_.push_back(std::make_unique<HostWindow>());
        HostWindow& item = *items_.back();
        item.widget = widget;
        LiveHostWindows().insert(&item);
        common_.items[id] = &item;
        return item;
    }
    void Command(int id, int code) { Send(&common_, WM_COMMAND, MAKEWPARAM(id, code), reinterpret_cast<intptr_t>(common_.items[id])); }
    void Notify(UINT code, const std::wstring& path)
    {
        OPENFILENAMEW ofn = *reinterpret_cast<const OPENFILENAMEW*>(request_.panelParam);
        std::vector<wchar_t> file(path.begin(), path.end());
        file.push_back(L'\0');
        ofn.nFilterIndex = static_cast<DWORD>(parts_.TypeIndex() + 1);
        ofn.lpstrFile = file.data();
        ofn.nMaxFile = static_cast<DWORD>(file.size());
        OFNOTIFYW notify{};
        notify.hdr.hwndFrom = reinterpret_cast<HWND>(&common_);
        notify.hdr.code = code;
        notify.lpOFN = &ofn;
        panel_->Call(WM_NOTIFY, 0, reinterpret_cast<intptr_t>(&notify));
    }

    QFileDialog& dialog_;
    QtFileDialogParts parts_;
    const SalFileDialog& request_;
    std::shared_ptr<const CLanguageCatalog> catalog_;
    QWidget* holder_ = nullptr;
    QtPluginDialog* panel_ = nullptr;
    HostWindow common_;
    std::vector<std::unique_ptr<HostWindow>> items_;
};
}
std::function<void(const std::wstring& path)> AttachFileDialogPanel(QFileDialog& dialog, const SalFileDialog& request)
{
    const std::shared_ptr<const CLanguageCatalog> catalog = SalFindAttachedLanguageCatalog(request.panelModule);
    const SalLangDialog* layout = catalog != nullptr && request.panelProc != nullptr ? catalog->FindDialog(static_cast<uint32_t>(request.panelId)) : nullptr;
    if (layout == nullptr)
        return {};
    auto panel = std::make_shared<FileDialogPanel>(dialog, request, *layout, catalog);
    panel->setParent(nullptr);
    return [panel](const std::wstring& path) { panel->Accepted(path); };
}

namespace
{
PluginWindow* DialogControl(void* window)
{
    auto* w = static_cast<PluginWindow*>(window);
    return w != nullptr && LiveWindows().count(w) != 0 && !w->isDialog && w->dialog != nullptr ? w : nullptr;
}
}
void SetPluginSubject(void* window, const std::wstring& format, const std::wstring& name, bool doubleAmpersands)
{
    PluginWindow* w = DialogControl(window);
    if (w == nullptr)
        return;
    std::wstring text = format;
    if (const size_t at = format.find(L"%s"); at != std::wstring::npos)
    {
        text.replace(at, 2, name);
        const SalFontSpec shell{L"MS Shell Dlg", -11, FW_NORMAL, 0, 0, 0};
        const QtGdiText& font = pluginwindows::FontText(&shell);
        const std::vector<int> widths = font.CumulativeWidths(text);
        text = StaticTextInsertionEllipsis(text, static_cast<int>(at), static_cast<int>(name.size()), widths.data(), font.PlainWidth(text),
                                           w->dialog->ControlOf(*w)->Rect().width(), font.PlainWidth(L"..."));
    }
    if (doubleAmpersands)
        for (size_t i = text.find(L'&'); i != std::wstring::npos; i = text.find(L'&', i + 2))
            text.insert(i, 1, L'&');
    SetWindowTextW(static_cast<HWND>(window), text.c_str());
}
bool SetPluginStaticBold(void* window)
{
    PluginWindow* w = DialogControl(window);
    if (w == nullptr)
        return false;
    const SalFontSpec bold{L"MS Shell Dlg", -11, FW_BOLD, 0, 0, 0};
    w->dialog->ControlOf(*w)->SetOwnFont(&pluginwindows::FontText(&bold));
    w->dialog->update();
    return true;
}
namespace
{
QtDialogPushButton* PushButtonOf(void* window)
{
    PluginWindow* w = DialogControl(window);
    return w != nullptr ? dynamic_cast<QtDialogPushButton*>(w->dialog->ControlOf(*w)) : nullptr;
}
}
bool SetPluginColorButton(void* window, bool arrow)
{
    QtDialogPushButton* button = PushButtonOf(window);
    if (button == nullptr)
        return false;
    button->SetSallyButton(QtDialogPushButton::SallyColor | (arrow ? QtDialogPushButton::SallyColorArrow : 0));
    return true;
}
bool SetPluginColorSample(void* window, std::uint32_t text, std::uint32_t background)
{
    QtDialogPushButton* button = PushButtonOf(window);
    if (button == nullptr)
        return false;
    auto rgb = [](std::uint32_t c) {
        return SalRgb{static_cast<std::uint8_t>(c), static_cast<std::uint8_t>(c >> 8), static_cast<std::uint8_t>(c >> 16)};
    };
    button->SetColorSample(rgb(text), rgb(background));
    return true;
}
bool SetPluginLink(void* window, bool underline, std::function<void()> action)
{
    PluginWindow* w = DialogControl(window);
    if (w == nullptr)
        return false;
    auto* link = dynamic_cast<QtDialogLink*>(w->dialog->ControlOf(*w));
    if (link == nullptr)
        return false;
    link->SetAction(std::move(action), underline);
    w->dialog->update();
    return true;
}

void BindPluginHostWidget(void* handle, QWidget* widget)
{
    for (auto at = HostWidgets().begin(); at != HostWidgets().end();)
        if (!at->second) at = HostWidgets().erase(at); else ++at;
    if (handle && widget) HostWidgets()[handle] = widget;
}
void* OpenPluginHostWindow()
{
    auto* window = new HostWindow;
    LiveHostWindows().insert(window);
    return window;
}
void ClosePluginHostWindow(void* window)
{
    HostWindow* w = KnownHost(window);
    if (w == nullptr)
        return;
    if (w->subclass)
        w->subclass(static_cast<HWND>(window), WM_NCDESTROY, 0, 0);
    ForgetPluginWindowSubclasses(window);
    LiveHostWindows().erase(w);
    delete w;
}

QWidget* PluginDialogOwner(void* owner)
{
    return OwnerOf(owner);
}

bool EndRunningModelessPluginDialogs()
{
    if (RunningModeless().empty())
        return false;
    QtPluginDialog* dialog = RunningModeless().back();
    const auto systems = QtOpenSystemDialogs(dialog);
    bool over = !systems.empty();
    for (QWidget* child : dialog->findChildren<QWidget*>())
        if (auto* owned = dynamic_cast<QtDialogHost*>(child); owned != nullptr && owned->isWindow() && owned->Running())
        {
            owned->OwnerGoing();
            over = true;
        }
    QtCancelSystemDialogs(systems, false);
    if (!over && !dialog->Ended())
        dialog->OwnerGoing();
    return true;
}

void SetPluginWindowMessageBox(std::function<int(void* owner, const std::wstring& text, const std::wstring& caption, unsigned type)> box)
{
    MessageBoxService() = std::move(box);
}
}

const SalWindowServices* SalGetWindowServices() { return &sally::qt::services; }
