// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtPluginWindowsPosix.h"
#include "QtPluginBars.h"

#include "../QtGdiText.h"
#include "../../controls/QtScrollBar.h"
#include "../../controls/QtEditLine.h"
#include "common/PaneViewport.h"
#include "../../mainwindow/QtMainFrameSpec.h"
#include "../../mainwindow/QtRebarRow.h"
#include "../../mainwindow/QtToolTip.h"
#include "../../dialogs/QtActionKeys.h"
#include "../../dialogs/QtDialogHost.h"
#include "../../dialogs/QtSystemDialogs.h"
#include "../../dialogs/QtDialogControls.h"
#include "SalWin32Posix.h"
#include "SalWindowServices.h"
#include "QtPluginDialogsPosix.h"
#include "../QtShellIcons.h"
#include "common/ui/AccessibleSpec.h"

#include <QApplication>
#include <QCursor>
#include <QFile>
#include <QFileInfo>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFocusEvent>
#include <QMimeData>
#include <QUrl>
#include <QWindowStateChangeEvent>
#include <QPixmap>
#include <QGuiApplication>
#include <QImage>
#include <QKeyEvent>
#include <QMetaObject>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QShortcut>
#include <QThread>
#include <QTimer>
#include <QWindow>
#include <QWheelEvent>
#include <QWidget>

#include <algorithm>
#include <dlfcn.h>
#include <cstdio>
#include <map>
#include <memory>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace sally::qt::pluginwindows
{
namespace
{
QColor ColorOf(uint32_t colorref) { return QColor(colorref & 0xFF, (colorref >> 8) & 0xFF, (colorref >> 16) & 0xFF); }

struct Surface
{
    QImage image;
};
std::mutex& SurfaceLock()
{
    static std::mutex lock;
    return lock;
}
std::set<Surface*>& LiveSurfaces()
{
    static std::set<Surface*> surfaces;
    return surfaces;
}
Surface* SurfaceOf(void* handle)
{
    auto* s = static_cast<Surface*>(handle);
    std::lock_guard<std::mutex> lock(SurfaceLock());
    return LiveSurfaces().count(s) != 0 ? s : nullptr;
}
QRect ClipRect(const Surface& s, const int32_t clip[4])
{
    const QRect all(0, 0, s.image.width(), s.image.height());
    if (clip == nullptr)
        return all;
    const int left = std::max(clip[0], 0), top = std::max(clip[1], 0);
    const int right = std::min(clip[2], all.width()), bottom = std::min(clip[3], all.height());
    return right > left && bottom > top ? QRect(left, top, right - left, bottom - top) : QRect();
}

class Frame;
std::set<Frame*>& LiveFrames()
{
    static std::set<Frame*> frames;
    return frames;
}
Frame* FrameOf(void* window);
intptr_t ControlProc(void* window, uint32_t message, uintptr_t wParam, intptr_t lParam);
const QtGdiText& TextOf(const SalFontSpec* font);

int VirtualKey(const QKeyEvent& e)
{
    const int key = e.key();
    if ((e.modifiers() & Qt::KeypadModifier) != 0)
    {
        if (key >= Qt::Key_0 && key <= Qt::Key_9)
            return VK_NUMPAD0 + (key - Qt::Key_0);
        switch (key)
        {
        case Qt::Key_Asterisk: return VK_MULTIPLY;
        case Qt::Key_Plus: return VK_ADD;
        case Qt::Key_Minus: return VK_SUBTRACT;
        case Qt::Key_Period:
        case Qt::Key_Comma: return 0x6E;
        case Qt::Key_Slash: return VK_DIVIDE;
        default: break;
        }
    }
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        return 'A' + (key - Qt::Key_A);
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
        return '0' + (key - Qt::Key_0);
    if (key >= Qt::Key_F1 && key <= Qt::Key_F12)
        return VK_F1 + (key - Qt::Key_F1);
    switch (key)
    {
    case Qt::Key_Backspace: return VK_BACK;
    case Qt::Key_Tab:
    case Qt::Key_Backtab: return VK_TAB;
    case Qt::Key_Return:
    case Qt::Key_Enter: return VK_RETURN;
    case Qt::Key_Shift: return VK_SHIFT;
    case Qt::Key_Control: return VK_CONTROL;
    case Qt::Key_Alt: return VK_MENU;
    case Qt::Key_Escape: return VK_ESCAPE;
    case Qt::Key_Space: return VK_SPACE;
    case Qt::Key_PageUp: return VK_PRIOR;
    case Qt::Key_PageDown: return VK_NEXT;
    case Qt::Key_End: return VK_END;
    case Qt::Key_Home: return VK_HOME;
    case Qt::Key_Left: return VK_LEFT;
    case Qt::Key_Up: return VK_UP;
    case Qt::Key_Right: return VK_RIGHT;
    case Qt::Key_Down: return VK_DOWN;
    case Qt::Key_Insert: return VK_INSERT;
    case Qt::Key_Delete: return VK_DELETE;
    case Qt::Key_Menu: return VK_APPS;
    default: return static_cast<int>(QtSignKey(key));
    }
}
WPARAM MouseKeys(Qt::MouseButtons buttons, Qt::KeyboardModifiers modifiers)
{
    WPARAM k = 0;
    if ((buttons & Qt::LeftButton) != 0)
        k |= MK_LBUTTON;
    if ((buttons & Qt::RightButton) != 0)
        k |= MK_RBUTTON;
    if ((buttons & Qt::MiddleButton) != 0)
        k |= 0x0010;
    if ((modifiers & Qt::ShiftModifier) != 0)
        k |= MK_SHIFT;
    if ((modifiers & Qt::ControlModifier) != 0)
        k |= MK_CONTROL;
    return k;
}
LPARAM PointParam(int x, int y) { return static_cast<LPARAM>(static_cast<uint32_t>(static_cast<uint16_t>(x)) | (static_cast<uint32_t>(static_cast<uint16_t>(y)) << 16)); }

class Client final : public QWidget
{
public:
    explicit Client(Frame* frame, QWidget* parent);
    Frame* frame;
    Surface surface;
    bool caretCreated = false, caretShown = false, caretOn = false;
    QRect caret;
    QTimer caretBlink;
    void EnsureSurface();

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void leaveEvent(QEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    void keyReleaseEvent(QKeyEvent* e) override;
    void focusInEvent(QFocusEvent*) override;
    void focusOutEvent(QFocusEvent*) override;
    bool focusNextPrevChild(bool) override { return false; }
    void timerEvent(QTimerEvent* e) override;
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dropEvent(QDropEvent* e) override;
};

struct Bar
{
    int min = 0, max = 100, page = 0, pos = 0, track = 0;
    bool shown = false;
};

class Frame final : public QWidget, public SalAccessibleProvider
{
public:
    Frame(QWidget* parent, int kind, uint32_t style, uint32_t exStyle, SalWindowProc proc, intptr_t id, const std::wstring& text,
          bool messageOnly = false);
    ~Frame() override;
    int kind;
    uint32_t style, exStyle;
    SalWindowProc proc;
    intptr_t id;
    std::wstring text;
    std::map<int, intptr_t> longs;
    std::map<uintptr_t, int> timers;
    Client* client = nullptr;
    QtScrollBar* bars[2] = {nullptr, nullptr};
    Bar bar[2];
    bool painting = false, dirty = false;
    int cursor = 32512;
    struct Button
    {
        int command = 0, image = 0;
        bool separator = false, check = false, checked = false, enabled = true;
        QRect rect;
    };
    std::vector<Button> buttons;
    int buttonSize = 16, pressed = -1;
    const SalImageList* images = nullptr;
    int notifiedHeight = 0;
    QWidget* menuBar = nullptr;
    int menuHeight = 0;
    const std::vector<OwnAccelerator>* accelerators = nullptr;
    struct Band
    {
        QPointer<QWidget> child;
        int id = 0, minHeight = 0, minWidth = 0, width = 0;
        uint32_t style = 0;
        bool breakLine = false;
    };
    std::vector<Band> bands;
    std::vector<std::wstring> items;
    int current = -1;
    Frame* edit = nullptr;
    std::unique_ptr<QtEditLine> editLine;
    QWidget* embedded = nullptr;
    bool never = false;
    bool sized = false;
    bool trackLeave = false;
    QtDialogHost* listHost = nullptr;
    QtDialogListView* list = nullptr;
    void MakeList();
    intptr_t ListMessage(uint32_t message, uintptr_t wParam, intptr_t lParam);
    int dropHeight = 0;
    bool hitTested = false;
    QPointer<QWidget> dropped;
    void ShowDropDown(bool show);
    SalAccessibleNode AccessibleSelf() const override;
    int AccessibleChildCount() const override;
    SalAccessibleNode AccessibleChild(int index) const override;
    bool AccessibleDoDefaultAction(int index) override;
    const Button* AccessibleButton(int index) const;
    std::wstring Tooltip(int command) const;

    intptr_t Call(uint32_t message, uintptr_t wParam, intptr_t lParam);
    int Border() const { return (exStyle & WS_EX_CLIENTEDGE) != 0 ? 2 : (exStyle & WS_EX_STATICEDGE) != 0 || (style & WS_CAPTION) == WS_BORDER ? 1 : 0; }
    QWidget* ClientParent() { return client != nullptr ? static_cast<QWidget*>(client) : this; }
    void Layout();
    intptr_t Notify(uint32_t message, uintptr_t wParam, intptr_t lParam);
    void Command(int code, int command);
    intptr_t ControlMessage(uint32_t message, uintptr_t wParam, intptr_t lParam);
    void LayoutToolbar();
    void LayoutRebar();
    int RebarHeight() const;
    void RebarChanged();
    bool ClassicRebar() const;
    int SizeState() const;

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void closeEvent(QCloseEvent* e) override;
    void changeEvent(QEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void leaveEvent(QEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    bool focusNextPrevChild(bool next) override;

public:
    bool Accelerate(QKeyEvent* e);
    void PostKeys(std::vector<std::tuple<uint32_t, uintptr_t, intptr_t>> messages, Qt::KeyboardModifiers modifiers);
};

Frame* FrameOf(void* window)
{
    auto* f = static_cast<Frame*>(window);
    return f != nullptr && LiveFrames().count(f) != 0 ? f : nullptr;
}
void* Handle(Frame* f) { return static_cast<void*>(f); }

class ListHost final : public QtDialogHost
{
public:
    explicit ListHost(Frame* frame)
        : QtDialogHost(Template(frame->style), QtControls(), frame),
          frame_(frame)
    {
        setParent(frame, Qt::Widget);
        setWindowModality(Qt::NonModal);
        setMinimumSize(0, 0);
        setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        list = ReplaceControl<QtDialogListView>(1);
    }
    void Fit()
    {
        setGeometry(frame_->rect());
        SetControlRect(1, QRect(QPoint(0, 0), frame_->size()));
        Repaint();
    }
    QtDialogListView* list = nullptr;

protected:
    void keyPressEvent(QKeyEvent* e) override
    {
        NMLVKEYDOWN nm{};
        nm.hdr.hwndFrom = static_cast<HWND>(Handle(frame_));
        nm.hdr.idFrom = static_cast<UINT_PTR>(frame_->id);
        nm.hdr.code = LVN_KEYDOWN;
        nm.wVKey = static_cast<WORD>(VirtualKey(*e));
        QPointer<ListHost> alive(this);
        if (nm.wVKey != 0)
            frame_->Notify(WM_NOTIFY, static_cast<uintptr_t>(frame_->id), reinterpret_cast<intptr_t>(&nm));
        if (alive.isNull())
            return;
        switch (e->key())
        {
        case Qt::Key_Escape:
        case Qt::Key_Return:
        case Qt::Key_Enter:
        case Qt::Key_Tab:
        case Qt::Key_Backtab:
            e->accept();
            return;
        default:
            QtDialogHost::keyPressEvent(e);
        }
    }

private:
    static SalLangDialog Template(uint32_t style)
    {
        SalLangDialog d;
        d.Name = "PluginListView";
        d.Style = {"WS_CHILD", "DS_SETFONT"};
        d.Font = SalLangFont{L"MS Shell Dlg", 8, 400, false, 0};
        d.HasFont = true;
        d.Rect = {0, 0, 100, 100};
        SalLangControl c;
        c.Id = 1;
        c.Class = L"SysListView32";
        c.Style = {"WS_CHILD", "WS_VISIBLE", "WS_TABSTOP", "LVS_REPORT"};
        if (style & LVS_SINGLESEL)
            c.Style.push_back("LVS_SINGLESEL");
        if (style & LVS_SHOWSELALWAYS)
            c.Style.push_back("LVS_SHOWSELALWAYS");
        if (style & LVS_OWNERDATA)
            c.Style.push_back("LVS_OWNERDATA");
        if (style & LVS_NOSORTHEADER)
            c.Style.push_back("LVS_NOSORTHEADER");
        if (style & LVS_NOCOLUMNHEADER)
            c.Style.push_back("LVS_NOCOLUMNHEADER");
        c.Rect = {0, 0, 100, 100};
        d.Controls.push_back(std::move(c));
        return d;
    }
    Frame* frame_;
};

void Frame::MakeList()
{
    auto* host = new ListHost(this);
    listHost = host;
    list = host->list;
    setFocusProxy(host);
    if (list != nullptr)
    {
        list->SetShowSelectionAlways((style & LVS_SHOWSELALWAYS) != 0);
        list->SetNoColumnHeader((style & LVS_NOCOLUMNHEADER) != 0);
        QPointer<Frame> self(this);
        auto ask = [self](int item, int column, UINT mask, wchar_t* buffer, int size) {
            NMLVDISPINFOW nm{};
            if (self.isNull())
                return nm;
            nm.hdr.hwndFrom = static_cast<HWND>(Handle(self.data()));
            nm.hdr.idFrom = static_cast<UINT_PTR>(self->id);
            nm.hdr.code = LVN_GETDISPINFOW;
            nm.item.mask = mask;
            nm.item.iItem = item;
            nm.item.iSubItem = column;
            nm.item.pszText = buffer;
            nm.item.cchTextMax = size;
            nm.item.iImage = -1;
            self->Notify(WM_NOTIFY, static_cast<uintptr_t>(self->id), reinterpret_cast<intptr_t>(&nm));
            return nm;
        };
        list->SetDisplayInfo(
            [ask](int item, int column) {
                wchar_t buffer[1024] = {};
                const NMLVDISPINFOW nm = ask(item, column, LVIF_TEXT, buffer, 1024);
                return std::wstring(nm.item.pszText != nullptr ? nm.item.pszText : L"");
            },
            [ask](int item) {
                wchar_t buffer[1] = {};
                return ask(item, 0, LVIF_IMAGE, buffer, 1).item.iImage;
            });
    }
    host->Fit();
    host->show();
}
}
int OwnSetCursor(void* window, int shape);
namespace
{

Client::Client(Frame* f, QWidget* parent) : QWidget(parent), frame(f)
{
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAttribute(Qt::WA_OpaquePaintEvent);
    caretBlink.setInterval(530);
    QObject::connect(&caretBlink, &QTimer::timeout, this, [this] {
        caretOn = !caretOn;
        update(caret);
    });
}
void Client::EnsureSurface()
{
    const QSize size(std::max(width(), 1), std::max(height(), 1));
    if (surface.image.size() == size)
        return;
    QImage next(size, QImage::Format_RGB32);
    next.fill(Qt::white);
    if (!surface.image.isNull())
    {
        QPainter p(&next);
        p.drawImage(0, 0, surface.image);
    }
    surface.image = next;
}
void Client::paintEvent(QPaintEvent*)
{
    EnsureSurface();
    if (frame->kind == 0 && !frame->painting)
    {
        frame->painting = true;
        frame->Call(WM_PAINT, 0, 0);
        frame->painting = false;
    }
    QPainter p(this);
    p.drawImage(0, 0, surface.image);
    if (caretCreated && caretShown && caretOn && hasFocus())
        p.fillRect(caret, QColor(0, 0, 0));
}
void Client::resizeEvent(QResizeEvent*)
{
    EnsureSurface();
    if (frame->kind == 0)
        frame->Call(WM_SIZE, frame->SizeState(), PointParam(width(), height()));
}
void Client::mousePressEvent(QMouseEvent* e)
{
    const QPoint p = e->position().toPoint();
    const WPARAM keys = MouseKeys(e->buttons(), e->modifiers());
    if (e->button() == Qt::LeftButton)
        frame->Call(WM_LBUTTONDOWN, keys, PointParam(p.x(), p.y()));
    else if (e->button() == Qt::RightButton)
        frame->Call(WM_RBUTTONDOWN, keys, PointParam(p.x(), p.y()));
    else if (e->button() == Qt::MiddleButton)
        frame->Call(WM_MBUTTONDOWN, keys, PointParam(p.x(), p.y()));
}
void Client::mouseReleaseEvent(QMouseEvent* e)
{
    const QPoint p = e->position().toPoint();
    const WPARAM keys = MouseKeys(e->buttons(), e->modifiers());
    if (e->button() == Qt::LeftButton)
        frame->Call(WM_LBUTTONUP, keys, PointParam(p.x(), p.y()));
    else if (e->button() == Qt::MiddleButton)
        frame->Call(WM_MBUTTONUP, keys, PointParam(p.x(), p.y()));
    else if (e->button() == Qt::RightButton)
    {
        const QPoint g = e->globalPosition().toPoint();
        QPointer<Client> self(this);
        QTimer::singleShot(0, this, [self, keys, p, g]() {
            if (!self || FrameOf(self->frame) == nullptr)
                return;
            Frame* f = self->frame;
            f->Call(WM_RBUTTONUP, keys, PointParam(p.x(), p.y()));
            if (FrameOf(f) != nullptr)
                f->Call(WM_CONTEXTMENU, reinterpret_cast<uintptr_t>(Handle(f)), PointParam(g.x(), g.y()));
        });
    }
}
void Client::mouseDoubleClickEvent(QMouseEvent* e)
{
    const QPoint p = e->position().toPoint();
    if (e->button() == Qt::LeftButton)
        frame->Call(WM_LBUTTONDBLCLK, MouseKeys(e->buttons(), e->modifiers()), PointParam(p.x(), p.y()));
    else
        mousePressEvent(e);
}
void Client::dragEnterEvent(QDragEnterEvent* e)
{
    const QList<QUrl> urls = e->mimeData()->urls();
    if (std::any_of(urls.begin(), urls.end(), [](const QUrl& url) { return url.isLocalFile(); }))
        e->acceptProposedAction();
}
void Client::dropEvent(QDropEvent* e)
{
    std::vector<std::wstring> paths;
    for (const QUrl& url : e->mimeData()->urls())
        if (url.isLocalFile())
            paths.push_back(url.toLocalFile().toStdWString());
    if (paths.empty())
        return;
    e->setDropAction(Qt::CopyAction);
    e->accept();
    const QPoint at = e->position().toPoint();
    QPointer<Client> self(this);
    QTimer::singleShot(0, this, [self, paths, at] {
        if (!self || FrameOf(self->frame) == nullptr)
            return;
        std::vector<const wchar_t*> names;
        for (const std::wstring& path : paths)
            names.push_back(path.c_str());
        const SalDroppedFiles files{names.data(), static_cast<int>(names.size()), at.x(), at.y()};
        self->frame->Call(WM_DROPFILES, reinterpret_cast<uintptr_t>(&files), 0);
    });
}
QPointer<Frame>& PointerWindow()
{
    static QPointer<Frame> window;
    return window;
}
void Client::leaveEvent(QEvent* e)
{
    if (frame != nullptr && frame->trackLeave)
    {
        frame->trackLeave = false;
        frame->Call(WM_MOUSELEAVE, 0, 0);
    }
    QWidget::leaveEvent(e);
}
void Client::mouseMoveEvent(QMouseEvent* e)
{
    const QPoint p = e->position().toPoint();
    PointerWindow() = frame;
    if (frame->kind == 0)
    {
        if (frame->Call(WM_SETCURSOR, reinterpret_cast<uintptr_t>(Handle(frame)), MAKELPARAM(1  , WM_MOUSEMOVE)) == 0)
            OwnSetCursor(Handle(frame), frame->cursor);
    }
    frame->Call(WM_MOUSEMOVE, MouseKeys(e->buttons(), e->modifiers()), PointParam(p.x(), p.y()));
}
void Client::wheelEvent(QWheelEvent* e)
{
    const QPoint g = e->globalPosition().toPoint();
    const WPARAM keys = MouseKeys(e->buttons(), e->modifiers());
    const auto turned = [&](int delta) { return keys | (static_cast<WPARAM>(static_cast<uint16_t>(delta)) << 16); };
    const QPoint delta = e->angleDelta();
    QPointer<Client> alive(this);
    if (delta.y() != 0)
        frame->Call(WM_MOUSEWHEEL, turned(delta.y()), PointParam(g.x(), g.y()));
    if (delta.x() != 0 && alive)
        frame->Call(WM_MOUSEHWHEEL, turned(-delta.x()), PointParam(g.x(), g.y()));
}
void Client::keyPressEvent(QKeyEvent* e)
{
    const int vk = VirtualKey(*e);
    const bool alt = (e->modifiers() & Qt::AltModifier) != 0;
    if (frame->Accelerate(e))
        return;
    std::vector<std::tuple<uint32_t, uintptr_t, intptr_t>> messages;
    if (vk != 0)
        messages.emplace_back(alt ? WM_SYSKEYDOWN : WM_KEYDOWN, static_cast<uintptr_t>(vk), 1);
    const QString chars = e->text();
    for (const QChar c : chars)
        if (c.unicode() >= 0x20 || c.unicode() == 0x08 || c.unicode() == 0x09 || c.unicode() == 0x0D || c.unicode() == 0x1B)
            messages.emplace_back(alt ? WM_SYSCHAR : WM_CHAR, c.unicode(), 1);
    if (vk == VK_APPS || (vk == VK_F1 + 9 && (e->modifiers() & Qt::ShiftModifier) != 0))
        messages.emplace_back(WM_CONTEXTMENU, reinterpret_cast<uintptr_t>(Handle(frame)), PointParam(-1, -1));
    frame->PostKeys(std::move(messages), e->modifiers());
}
void Client::keyReleaseEvent(QKeyEvent* e)
{
    const int vk = VirtualKey(*e);
    if (vk != 0)
        frame->PostKeys({{(e->modifiers() & Qt::AltModifier) != 0 ? WM_SYSKEYUP : WM_KEYUP, static_cast<uintptr_t>(vk), 0xC0000001}}, e->modifiers());
}
void Client::focusInEvent(QFocusEvent*)
{
    if (caretCreated)
        caretBlink.start();
    frame->Call(WM_SETFOCUS, 0, 0);
}
void Client::focusOutEvent(QFocusEvent*)
{
    caretBlink.stop();
    caretOn = false;
    update(caret);
    frame->Call(WM_KILLFOCUS, 0, 0);
}
void Client::timerEvent(QTimerEvent* e)
{
    for (const auto& t : frame->timers)
        if (t.second == e->timerId())
        {
            frame->Call(WM_TIMER, t.first, 0);
            return;
        }
}

Frame::Frame(QWidget* parent, int k, uint32_t st, uint32_t ex, SalWindowProc p, intptr_t i, const std::wstring& t, bool messageOnly)
    : QWidget(parent, parent == nullptr ? Qt::Window : Qt::Widget), kind(k), style(st), exStyle(ex), proc(p), id(i), text(t)
{
    if (kind != 0)
        proc = &ControlProc;
    if (kind == 4)
    {
        editLine = std::make_unique<QtEditLine>();
        editLine->SetText(t);
        editLine->SetPasswordMask((style & ES_PASSWORD) != 0 ? L'*' : 0);
        setFocusPolicy(Qt::StrongFocus);
    }
    if (kind == 0 || kind == 1)
        setMouseTracking(true);
    if (kind == 5)
        MakeList();
    LiveFrames().insert(this);
    setAttribute(Qt::WA_DeleteOnClose, false);
    if (parent == nullptr)
    {
        setWindowTitle(QString::fromStdWString(text));
        setProperty(QtDialogHost::BlocksOnlyOwner, true);
        Qt::WindowFlags flags = (exStyle & WS_EX_TOOLWINDOW) != 0 ? Qt::Tool : Qt::Window;
        if ((exStyle & WS_EX_TOOLWINDOW) != 0)
            setAttribute(Qt::WA_MacAlwaysShowToolWindow);
        if ((style & WS_POPUP) != 0 && (style & WS_CAPTION) != WS_CAPTION)
            flags |= Qt::FramelessWindowHint;
        if ((exStyle & WS_EX_TOPMOST) != 0)
            flags |= Qt::WindowStaysOnTopHint;
        if ((exStyle & WS_EX_NOACTIVATE) != 0)
        {
            flags |= Qt::WindowDoesNotAcceptFocus;
            setAttribute(Qt::WA_ShowWithoutActivating);
        }
        setWindowFlags(flags);
        never = messageOnly;
        if (!never)
            create();
    }
    setObjectName(parent == nullptr ? QStringLiteral("pluginWindow") : QStringLiteral("pluginChildWindow"));
    setAccessibleName(QString::fromStdWString(text));
    if (kind == 0)
        client = new Client(this, this);
    if (parent == nullptr && client != nullptr)
    {
        setProperty("fidelityWindow", true);
        client->setProperty("fidelityClient", true);
#ifdef Q_OS_MACOS
        auto* trash = new QShortcut(QKeySequence(Qt::META | Qt::Key_Backspace), client);
        trash->setContext(Qt::WidgetShortcut);
        trash->setAutoRepeat(false);
        connect(trash, &QShortcut::activated, this, [this] {
            PostKeys({{SAL_WM_MOVETOTRASH, 0, 0}}, Qt::MetaModifier);
        });
#endif
    }
    for (int b = 0; b < 2 && kind == 0; ++b)
    {
        bars[b] = new QtScrollBar(b == SB_VERT, this);
        bars[b]->hide();
        const uint32_t message = b == SB_HORZ ? WM_HSCROLL : WM_VSCROLL;
        bars[b]->SetScrolled([this, b, message](PaneScroll code, int pos) {
            uintptr_t w = SB_ENDSCROLL;
            switch (code)
            {
            case PaneScroll::LineUp: w = SB_LINEUP; break;
            case PaneScroll::LineDown: w = SB_LINEDOWN; break;
            case PaneScroll::PageUp: w = SB_PAGEUP; break;
            case PaneScroll::PageDown: w = SB_PAGEDOWN; break;
            case PaneScroll::Position:
                bar[b].track = pos;
                w = SB_THUMBTRACK | (static_cast<uintptr_t>(static_cast<uint16_t>(pos)) << 16);
                break;
            case PaneScroll::None:
                Call(message, SB_THUMBPOSITION | (static_cast<uintptr_t>(static_cast<uint16_t>(bar[b].track)) << 16), 0);
                w = SB_ENDSCROLL;
                break;
            }
            Call(message, w, 0);
        });
    }
}
Frame::~Frame()
{
    ReleasePluginWindowMenu(Handle(this));
    ForgetPluginWindowSubclasses(Handle(this));
    LiveFrames().erase(this);
    if (!dropped.isNull())
    {
        dropped->setProperty("ownerGone", true);
        delete dropped.data();
    }
}
intptr_t ControlProc(void* window, uint32_t message, uintptr_t wParam, intptr_t lParam)
{
    Frame* f = FrameOf(window);
    return f != nullptr ? f->ControlMessage(message, wParam, lParam) : 0;
}

intptr_t Frame::Call(uint32_t message, uintptr_t wParam, intptr_t lParam)
{
    static const bool messages = qEnvironmentVariableIntValue("SALLY_PLUGIN_WINDOW_TRACE") >= 2;
    if (messages && message != WM_PAINT && message != WM_MOUSEMOVE && message != WM_SETCURSOR && message != WM_TIMER)
        fprintf(stderr, "plugin window %p (%s): message 0x%04X %lX %lX\n", static_cast<void*>(this), kind == 0 ? "window" : "control",
                message, static_cast<unsigned long>(wParam), static_cast<unsigned long>(lParam));
    if (proc == nullptr)
        return 0;
    if (proc == &ControlProc)
        return ControlMessage(message, wParam, lParam);
    QPointer<Frame> alive(this);
    return proc(Handle(this), message, wParam, lParam);
}
void Frame::Layout()
{
    const int b = Border();
    const bool h = bar[SB_HORZ].shown, v = bar[SB_VERT].shown;
    const int thick = 17;
    if (menuBar != nullptr)
        menuBar->setGeometry(0, 0, width(), menuHeight);
    const QRect inside = rect().adjusted(b, b + (menuBar != nullptr ? menuHeight : 0), -b, -b);
    if (client != nullptr)
        client->setGeometry(inside.adjusted(0, 0, v ? -thick : 0, h ? -thick : 0));
    if (bars[SB_VERT] != nullptr)
    {
        bars[SB_VERT]->setVisible(v);
        if (v)
            bars[SB_VERT]->setGeometry(inside.right() + 1 - thick, inside.top(), thick, inside.height() - (h ? thick : 0));
    }
    if (bars[SB_HORZ] != nullptr)
    {
        bars[SB_HORZ]->setVisible(h);
        if (h)
            bars[SB_HORZ]->setGeometry(inside.left(), inside.bottom() + 1 - thick, inside.width() - (v ? thick : 0), thick);
    }
    if (edit != nullptr)
        edit->setGeometry(rect().adjusted(2, 2, -2 - 17, -2));
    if (editLine)
        editLine->SetLayout(&TextOf(nullptr), 3, 1, width());
    if (embedded != nullptr)
        embedded->setGeometry(rect());
    if (kind == 1)
        LayoutToolbar();
    if (kind == 2)
        LayoutRebar();
}
int Frame::SizeState() const
{
    if (parentWidget() != nullptr)
        return SIZE_RESTORED;
    return isMinimized() ? SIZE_MINIMIZED : isMaximized() && !isFullScreen() ? SIZE_MAXIMIZED : SIZE_RESTORED;
}
void Frame::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    const QColor face(240, 240, 240);
    if (kind == 1)
    {
        p.fillRect(rect(), face);
        for (size_t i = 0; i < buttons.size(); ++i)
        {
            const Button& btn = buttons[i];
            if (btn.separator)
            {
                p.setPen(QColor(160, 160, 160));
                p.drawLine(btn.rect.center().x(), btn.rect.top() + 2, btn.rect.center().x(), btn.rect.bottom() - 2);
                continue;
            }
            if (btn.checked || static_cast<int>(i) == pressed)
            {
                p.fillRect(btn.rect.adjusted(1, 1, -1, -1), QColor(204, 228, 247));
                p.setPen(QColor(0, 120, 215));
                p.drawRect(btn.rect.adjusted(0, 0, -1, -1));
            }
            Surface* strip = images != nullptr ? SurfaceOf(images->surface) : nullptr;
            if (strip != nullptr && btn.image >= 0 && btn.image < images->count)
            {
                QImage icon = strip->image.copy(btn.image * images->cx, 0, images->cx, images->cy).convertToFormat(QImage::Format_ARGB32);
                const QRgb mask = ColorOf(images->mask).rgb() & 0x00FFFFFF;
                for (int y = 0; y < icon.height(); ++y)
                {
                    auto* line = reinterpret_cast<QRgb*>(icon.scanLine(y));
                    for (int x = 0; x < icon.width(); ++x)
                    {
                        if (images->alpha == 0 && images->hasMask != 0 && (line[x] & 0x00FFFFFF) == mask)
                            line[x] = 0;
                        else if (!btn.enabled)
                        {
                            const int g = 128 + qGray(line[x]) / 2;
                            line[x] = qRgba(g, g, g, images->alpha != 0 ? qAlpha(line[x]) : 255);
                        }
                    }
                }
                p.drawImage(btn.rect.left() + (btn.rect.width() - icon.width()) / 2,
                            btn.rect.top() + (btn.rect.height() - icon.height()) / 2, icon);
            }
        }
        return;
    }
    if (kind == 2)
    {
        p.fillRect(rect(), face);
        if (ClassicRebar())
        {
            int bottom = 0;
            for (size_t i = 0; i < bands.size(); ++i)
            {
                if (i > 0 && bands[i].breakLine)
                {
                    p.fillRect(0, bottom, width(), 1, QColor(166, 166, 166));
                    p.fillRect(0, bottom + 1, width(), 1, QColor(255, 255, 255));
                    bottom += RebarBandSeparator;
                }
                int row = bands[i].minHeight;
                while (i + 1 < bands.size() && !bands[i + 1].breakLine)
                    row = std::max(row, bands[++i].minHeight);
                bottom += row;
            }
        }
        return;
    }
    if (kind == 3 || kind == 4)
    {
        p.fillRect(rect(), QColor(255, 255, 255));
        p.setPen(QColor(122, 122, 122));
        p.drawRect(rect().adjusted(0, 0, -1, -1));
        QImage cell(size(), QImage::Format_RGB32);
        cell.fill(Qt::white);
        const QtGdiText& gdi = TextOf(nullptr);
        const std::wstring shown = kind == 3 && current >= 0 && current < static_cast<int>(items.size()) ? items[static_cast<size_t>(current)] : text;
        if (editLine)
            editLine->Paint(cell, rect(), (height() - gdi.Metrics().height) / 2,
                            {Qt::black, Qt::gray, palette().highlight().color(), palette().highlightedText().color()},
                            hasFocus(), isEnabled());
        else
            gdi.DrawPlain(cell, 3, (height() - gdi.Metrics().height) / 2, shown, QColor(0, 0, 0));
        p.drawImage(QRect(1, 1, width() - 2, height() - 2), cell, QRect(1, 1, width() - 2, height() - 2));
        if (kind == 3)
        {
            const QRect button(width() - 2 - 17, 2, 17, height() - 4);
            p.fillRect(button, dropped.isNull() ? QColor(240, 240, 240) : QColor(204, 228, 247));
            p.setPen(QColor(173, 173, 173));
            p.drawRect(button.adjusted(0, 0, -1, -1));
            p.setPen(Qt::NoPen);
            p.setBrush(isEnabled() ? QColor(0, 0, 0) : QColor(160, 160, 160));
            const QPoint c = button.center();
            const QPoint arrow[3] = {QPoint(c.x() - 3, c.y() - 1), QPoint(c.x() + 4, c.y() - 1), QPoint(c.x(), c.y() + 3)};
            p.drawPolygon(arrow, 3);
        }
        return;
    }
    const int b = Border();
    if (b > 0)
    {
        p.setPen(QColor(160, 160, 160));
        p.drawRect(rect().adjusted(0, 0, -1, -1));
        if (b > 1)
        {
            p.setPen(QColor(105, 105, 105));
            p.drawRect(rect().adjusted(1, 1, -2, -2));
        }
    }
    if (bar[SB_HORZ].shown && bar[SB_VERT].shown)
        p.fillRect(QRect(width() - b - 17, height() - b - 17, 17, 17), face);
}
void Frame::resizeEvent(QResizeEvent*)
{
    Layout();
    if (auto* host = dynamic_cast<ListHost*>(listHost))
        host->Fit();
}
void Frame::closeEvent(QCloseEvent* e)
{
    if (kind == 0 && parentWidget() == nullptr)
    {
        e->ignore();
        Call(WM_CLOSE, 0, 0);
    }
}
void Frame::changeEvent(QEvent* e)
{
    if (e->type() == QEvent::ActivationChange && kind == 0 && parentWidget() == nullptr)
        Call(WM_ACTIVATE, isActiveWindow() ? 1   : WA_INACTIVE, 0);
    if (e->type() == QEvent::WindowStateChange && kind == 0 && parentWidget() == nullptr &&
        isMinimized() != ((static_cast<QWindowStateChangeEvent*>(e)->oldState() & Qt::WindowMinimized) != 0))
        Call(WM_SIZE, SizeState(), isMinimized() ? 0 : PointParam(client->width(), client->height()));
    QWidget::changeEvent(e);
}
intptr_t Frame::Notify(uint32_t message, uintptr_t wParam, intptr_t lParam)
{
    QWidget* p = parentWidget();
    while (p != nullptr && FrameOf(p) == nullptr)
        p = p->parentWidget();
    if (Frame* parent = FrameOf(p))
        return parent->Call(message, wParam, lParam);
    return 0;
}
void Frame::Command(int code, int command)
{
    Notify(WM_COMMAND, static_cast<uintptr_t>(static_cast<uint16_t>(command != 0 ? command : static_cast<int>(id))) |
                           (static_cast<uintptr_t>(static_cast<uint16_t>(code)) << 16),
           reinterpret_cast<intptr_t>(Handle(this)));
}
bool Frame::Accelerate(QKeyEvent* e)
{
    Frame* top = this;
    for (QWidget* w = this; w != nullptr; w = w->parentWidget())
        if (Frame* f = FrameOf(w))
            top = f;
    const int vk = VirtualKey(*e);
    if (vk == 0 || top->accelerators == nullptr)
        return false;
    const int mods = ((e->modifiers() & Qt::ShiftModifier) != 0 ? 4 : 0) | ((e->modifiers() & Qt::ControlModifier) != 0 ? 8 : 0) |
                     ((e->modifiers() & Qt::AltModifier) != 0 ? 16 : 0);
    for (const OwnAccelerator& a : *top->accelerators)
        if (a.virtualKey == vk && a.modifiers == mods)
        {
            top->PostKeys({{WM_COMMAND, static_cast<uintptr_t>(a.command & 0xFFFF) | (uintptr_t(1) << 16), 0}}, e->modifiers());
            return true;
        }
    return false;
}
const Qt::KeyboardModifiers*& PostedModifiers()
{
    static const Qt::KeyboardModifiers* modifiers = nullptr;
    return modifiers;
}
void Frame::PostKeys(std::vector<std::tuple<uint32_t, uintptr_t, intptr_t>> messages, Qt::KeyboardModifiers modifiers)
{
    void* window = Handle(this);
    for (const auto& [message, wParam, lParam] : messages)
        QTimer::singleShot(0, this, [window, message = message, wParam = wParam, lParam = lParam, modifiers]() {
            Frame* f = FrameOf(window);
            if (f == nullptr)
                return;
            const Qt::KeyboardModifiers* before = PostedModifiers();
            PostedModifiers() = &modifiers;
            struct Restore
            {
                const Qt::KeyboardModifiers* before;
                ~Restore() { PostedModifiers() = before; }
            } restore{before};
            f->Call(message, wParam, lParam);
        });
}
void Frame::keyPressEvent(QKeyEvent* e)
{
    if (editLine)
    {
        const auto mods = e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier);
        if (mods == Qt::ControlModifier && (e->key() == Qt::Key_C || e->key() == Qt::Key_Insert))
        {
            Call(WM_COPY, 0, 0);
            return;
        }
        const bool navigation = e->key() == Qt::Key_Left || e->key() == Qt::Key_Right ||
                                e->key() == Qt::Key_Home || e->key() == Qt::Key_End ||
                                (mods == Qt::ControlModifier && e->key() == Qt::Key_A);
        if (!(mods & Qt::AltModifier) && (navigation || (style & 0x0800  ) == 0))
        {
            bool changed = false;
            if (editLine->KeyPress(e->key(), mods, e->text().toStdWString(), changed))
            {
                if (changed)
                    text = editLine->Text();
                update();
                const int vk = VirtualKey(*e);
                if (vk)
                    Call(WM_KEYDOWN, vk, 1);
                return;
            }
        }
    }
    if (Accelerate(e) || kind != 0)
        return;
    const int vk = VirtualKey(*e);
    if (vk != 0)
        PostKeys({{(e->modifiers() & Qt::AltModifier) != 0 ? WM_SYSKEYDOWN : WM_KEYDOWN, static_cast<uintptr_t>(vk), 1}}, e->modifiers());
}
bool Frame::focusNextPrevChild(bool) { return kind != 0 ? QWidget::focusNextPrevChild(true) : false; }

void Frame::mouseMoveEvent(QMouseEvent* e)
{
    if (editLine && editLine->Selecting())
    {
        editLine->Move(e->position().toPoint().x());
        update();
        Call(WM_MOUSEMOVE, MouseKeys(e->buttons(), e->modifiers()), MAKELPARAM(e->position().toPoint().x(), e->position().toPoint().y()));
        return;
    }
    if (kind == 1)
    {
        QtToolTip* tip = PluginToolTip();
        if (tip != nullptr)
        {
            int command = 0;
            for (const Button& b : buttons)
                if (!b.separator && b.rect.contains(e->position().toPoint()))
                    command = b.command;
            if (command == 0)
                tip->SetCurrent(nullptr, 0, {});
            else
            {
                QPointer<Frame> self(this);
                tip->SetCurrent(this, static_cast<unsigned>(command), [self](unsigned id) {
                    return self != nullptr ? self->Tooltip(static_cast<int>(id)) : std::wstring();
                });
            }
        }
    }
    if (kind == 0)
    {
        PointerWindow() = this;
        if (Call(WM_SETCURSOR, reinterpret_cast<uintptr_t>(Handle(this)), MAKELPARAM(1  , WM_MOUSEMOVE)) == 0)
            OwnSetCursor(Handle(this), cursor);
    }
    QWidget::mouseMoveEvent(e);
}

void Frame::leaveEvent(QEvent* e)
{
    if (kind == 1)
        if (QtToolTip* tip = PluginToolTip())
            tip->SetCurrent(nullptr, 0, {});
    QWidget::leaveEvent(e);
}

void Frame::mousePressEvent(QMouseEvent* e)
{
    if (editLine && e->button() == Qt::LeftButton)
    {
        setFocus(Qt::MouseFocusReason);
        editLine->Press(e->position().toPoint().x());
        update();
        return;
    }
    if (kind == 3)
    {
        ShowDropDown(dropped.isNull());
        return;
    }
    if (kind != 1)
        return;
    for (size_t i = 0; i < buttons.size(); ++i)
        if (!buttons[i].separator && buttons[i].enabled && buttons[i].rect.contains(e->position().toPoint()))
        {
            pressed = static_cast<int>(i);
            update();
        }
}
void Frame::mouseReleaseEvent(QMouseEvent* e)
{
    if (editLine && e->button() == Qt::LeftButton)
    {
        editLine->Release();
        Call(WM_LBUTTONUP, 0, MAKELPARAM(e->position().toPoint().x(), e->position().toPoint().y()));
        return;
    }
    if (kind != 1 || pressed < 0)
        return;
    const Button btn = buttons[static_cast<size_t>(pressed)];
    pressed = -1;
    update();
    if (btn.rect.contains(e->position().toPoint()))
        Command(0, btn.command);
}
void Frame::LayoutToolbar()
{
    int x = 0;
    const int size = buttonSize + 7;
    for (Button& b : buttons)
    {
        const int w = b.separator ? 8 : size;
        b.rect = QRect(x, 0, w, size);
        x += w;
    }
}
bool Frame::ClassicRebar() const
{
    return !bands.empty() && std::all_of(bands.begin(), bands.end(), [](const Band& b) { return (b.style & RBBS_NOGRIPPER) != 0; });
}
void Frame::RebarChanged()
{
    LayoutRebar();
    const int height = RebarHeight();
    if (height == notifiedHeight)
        return;
    notifiedHeight = height;
    if (ClassicRebar())
        resize(width(), height);
    for (const UINT code : {RBN_HEIGHTCHANGE, RBN_AUTOSIZE})
    {
        NMHDR header{};
        header.hwndFrom = static_cast<HWND>(Handle(this));
        header.idFrom = static_cast<UINT_PTR>(id);
        header.code = code;
        Notify(WM_NOTIFY, static_cast<uintptr_t>(id), reinterpret_cast<intptr_t>(&header));
    }
}
int Frame::RebarHeight() const
{
    int h = 0;
    if (ClassicRebar())
    {
        int row = 0;
        for (size_t i = 0; i < bands.size(); ++i)
        {
            if (i > 0 && bands[i].breakLine)
                h += row + RebarBandSeparator, row = 0;
            row = std::max(row, bands[i].minHeight);
        }
        return h + row;
    }
    for (const Band& b : bands)
        h = std::max(h, b.minHeight);
    return h + 4;
}
void Frame::LayoutRebar()
{
    if (ClassicRebar())
    {
        int top = 0;
        for (size_t i = 0; i < bands.size();)
        {
            std::vector<QtRebarRowBand> fit;
            int height = 0;
            const size_t first = i;
            do
            {
                fit.push_back({bands[i].width, bands[i].minWidth + RebarPostChild});
                height = std::max(height, bands[i].minHeight);
            } while (++i < bands.size() && !bands[i].breakLine);
            const std::vector<int> widths = LayoutRebarRow(width(), fit);
            int left = 0;
            for (size_t b = 0; b < widths.size(); ++b)
            {
                if (QWidget* child = bands[first + b].child)
                {
                    child->setGeometry(left, top, std::max(0, widths[b] - RebarPostChild), height);
                    child->show();
                }
                left += widths[b] + RebarBandSeparator;
            }
            top += height + RebarBandSeparator;
        }
        update();
        return;
    }
    int x = 2;
    for (size_t i = 0; i < bands.size(); ++i)
    {
        Band& b = bands[i];
        if (b.child == nullptr)
            continue;
        const int room = std::max(0, width() - x - 2);
        bool last = true;
        for (size_t j = i + 1; j < bands.size(); ++j)
            if (bands[j].child != nullptr)
            {
                last = bands[j].breakLine;
                break;
            }
        const int own = b.width > 0 ? b.width : (b.minWidth > 0 ? b.minWidth : b.child->width());
        const int w = last ? room : std::min(room, own);
        b.child->setGeometry(x, 2, w, b.minHeight > 0 ? b.minHeight : b.child->height());
        b.child->show();
        x += w + 4;
    }
}
intptr_t Frame::ListMessage(uint32_t message, uintptr_t wParam, intptr_t lParam)
{
    switch (message)
    {
    case LVM_INSERTCOLUMNW:
    {
        const auto* column = reinterpret_cast<const LVCOLUMNW*>(lParam);
        if (column == nullptr)
            return -1;
        list->InsertColumn((column->mask & LVCF_TEXT) != 0 && column->pszText != nullptr ? column->pszText : L"",
                           (column->mask & LVCF_FMT) != 0 && (column->fmt & LVCFMT_RIGHT) != 0);
        const int index = list->ColumnCount() - 1;
        if ((column->mask & LVCF_WIDTH) != 0)
            list->SetColumnWidth(static_cast<size_t>(index), column->cx);
        listHost->Repaint();
        return index;
    }
    case LVM_SETCOLUMNWIDTH:
        list->SetColumnWidth(static_cast<size_t>(wParam), static_cast<int>(lParam));
        listHost->Repaint();
        return TRUE;
    case LVM_SETITEMCOUNT:
        list->SetItemCount(static_cast<int>(wParam));
        listHost->Repaint();
        return TRUE;
    case LVM_GETITEMCOUNT:
        return list->AccessibleItemCount();
    case LVM_DELETEALLITEMS:
        list->SetItemCount(0);
        listHost->Repaint();
        return TRUE;
    case LVM_SETEXTENDEDLISTVIEWSTYLE:
        list->SetFullRowSelect((static_cast<uint32_t>(lParam) & LVS_EX_FULLROWSELECT) != 0);
        return 0;
    case LVM_SETIMAGELIST:
    {
        const auto* images = reinterpret_cast<const SalImageList*>(lParam);
        if (wParam != LVSIL_SMALL || images == nullptr)
            return 0;
        Surface* strip = SurfaceOf(images->surface);
        std::vector<SalIconPixels> icons;
        for (int i = 0; strip != nullptr && i < images->count; ++i)
        {
            const QImage cell = strip->image.copy(i * images->cx, 0, images->cx, images->cy).convertToFormat(QImage::Format_ARGB32);
            SalIconPixels icon;
            icon.size = std::min(images->cx, images->cy);
            icon.argb.resize(static_cast<size_t>(icon.size) * icon.size);
            const QRgb mask = ColorOf(images->mask).rgb() & 0x00FFFFFF;
            for (int y = 0; y < icon.size; ++y)
                for (int x = 0; x < icon.size; ++x)
                {
                    QRgb px = cell.pixel(x, y);
                    if (images->alpha == 0)
                        px = images->hasMask != 0 && (px & 0x00FFFFFF) == mask ? 0u : (px | 0xFF000000u);
                    icon.argb[static_cast<size_t>(y) * icon.size + x] = px;
                }
            icons.push_back(std::move(icon));
        }
        list->SetSmallImages(std::move(icons));
        listHost->Repaint();
        return 0;
    }
    case LVM_ENSUREVISIBLE:
        return TRUE;
    default:
        return 0;
    }
}
intptr_t Frame::ControlMessage(uint32_t message, uintptr_t wParam, intptr_t lParam)
{
    if (kind == 5 && list != nullptr && message >= LVM_FIRST && message < LVM_FIRST + 0x100)
        return ListMessage(message, wParam, lParam);
    if (kind == 2 && message == RB_DELETEBAND)
    {
        if (wParam >= bands.size())
            return FALSE;
        if (bands[wParam].child != nullptr)
            bands[wParam].child->hide();
        bands.erase(bands.begin() + static_cast<std::ptrdiff_t>(wParam));
        RebarChanged();
        return TRUE;
    }
    switch (message)
    {
    case TB_BUTTONSTRUCTSIZE:
        return 0;
    case TB_SETIMAGELIST:
        images = reinterpret_cast<const SalImageList*>(lParam);
        update();
        return 0;
    case TB_SETBITMAPSIZE:
        buttonSize = LOWORD(static_cast<uint32_t>(lParam));
        LayoutToolbar();
        return TRUE;
    case TB_ADDBUTTONS:
    {
        const auto* add = reinterpret_cast<const TBBUTTON*>(lParam);
        for (uintptr_t i = 0; add != nullptr && i < wParam; ++i)
        {
            Button b;
            b.command = add[i].idCommand;
            b.image = add[i].iBitmap;
            b.separator = (add[i].fsStyle & TBSTYLE_SEP) != 0;
            b.check = (add[i].fsStyle & TBSTYLE_CHECK) != 0;
            b.enabled = (add[i].fsState & TBSTATE_ENABLED) != 0;
            b.checked = (add[i].fsState & TBSTATE_CHECKED) != 0;
            buttons.push_back(b);
        }
        LayoutToolbar();
        update();
        return TRUE;
    }
    case TB_AUTOSIZE:
        LayoutToolbar();
        return 0;
    case TB_GETBUTTONSIZE:
        return MAKELONG(buttonSize + 7, buttonSize + 7);
    case TB_GETMAXSIZE:
    {
        auto* size = reinterpret_cast<SIZE*>(lParam);
        if (size != nullptr)
        {
            LayoutToolbar();
            size->cx = buttons.empty() ? 0 : buttons.back().rect.right() + 1;
            size->cy = buttonSize + 7;
        }
        return TRUE;
    }
    case TB_ENABLEBUTTON:
    case TB_CHECKBUTTON:
    case TB_ISBUTTONENABLED:
        if (kind == 2)
    {
        auto* r = reinterpret_cast<RECT*>(lParam);
        if (r == nullptr || wParam >= bands.size() || bands[wParam].child == nullptr)
            return FALSE;
        const QRect g = bands[wParam].child->geometry();
        *r = RECT{g.left(), g.top(), g.right() + 1, g.bottom() + 1};
        return TRUE;
    }
        for (Button& b : buttons)
            if (b.command == static_cast<int>(wParam))
            {
                if (message == TB_ISBUTTONENABLED)
                    return b.enabled ? TRUE : FALSE;
                (message == TB_ENABLEBUTTON ? b.enabled : b.checked) = LOWORD(static_cast<uint32_t>(lParam)) != 0;
                update();
                return TRUE;
            }
        return FALSE;
    case WM_COMMAND:
    case WM_NOTIFY:
        return kind == 2 ? Notify(message, wParam, lParam) : 0;
    case RB_SETBARINFO:
        return TRUE;
    case RB_INSERTBANDW:
    case RB_SETBANDINFOW:
    {
        const auto* info = reinterpret_cast<const REBARBANDINFOW*>(lParam);
        if (info == nullptr)
            return FALSE;
        Band band;
        if (message == RB_SETBANDINFOW && wParam < bands.size())
            band = bands[wParam];
        if ((info->fMask & RBBIM_CHILD) != 0)
        {
            Frame* child = FrameOf(info->hwndChild);
            band.child = child;
            if (child != nullptr)
                child->setParent(this), child->show();
        }
        if ((info->fMask & RBBIM_CHILDSIZE) != 0)
            band.minWidth = static_cast<int>(info->cxMinChild), band.minHeight = static_cast<int>(info->cyMinChild);
        if ((info->fMask & RBBIM_SIZE) != 0)
            band.width = static_cast<int>(info->cx);
        if ((info->fMask & RBBIM_ID) != 0)
            band.id = static_cast<int>(info->wID);
        if ((info->fMask & RBBIM_STYLE) != 0)
            band.style = info->fStyle, band.breakLine = (info->fStyle & RBBS_BREAK) != 0;
        if (message == RB_SETBANDINFOW && wParam < bands.size())
            bands[wParam] = band;
        else
            bands.insert(message == RB_INSERTBANDW && wParam < bands.size() ? bands.begin() + static_cast<std::ptrdiff_t>(wParam) : bands.end(),
                         band);
        RebarChanged();
        return TRUE;
    }
    case RB_GETBARHEIGHT:
        return RebarHeight();
    case RB_GETBANDCOUNT:
        return static_cast<intptr_t>(bands.size());
    case RB_IDTOINDEX:
        for (size_t i = 0; i < bands.size(); ++i)
            if (bands[i].id == static_cast<int>(wParam))
                return static_cast<intptr_t>(i);
        return -1;
    case RB_GETBANDINFOW:
    {
        auto* info = reinterpret_cast<REBARBANDINFOW*>(lParam);
        if (info == nullptr || wParam >= bands.size())
            return FALSE;
        const Band& band = bands[wParam];
        if ((info->fMask & RBBIM_STYLE) != 0)
            info->fStyle = band.style;
        if ((info->fMask & RBBIM_CHILD) != 0)
            info->hwndChild = band.child != nullptr ? static_cast<HWND>(Handle(dynamic_cast<Frame*>(band.child.data()))) : nullptr;
        if ((info->fMask & RBBIM_CHILDSIZE) != 0)
            info->cxMinChild = static_cast<UINT>(band.minWidth), info->cyMinChild = static_cast<UINT>(band.minHeight);
        if ((info->fMask & RBBIM_SIZE) != 0)
            info->cx = static_cast<UINT>(band.width > 0 ? band.width : (band.child != nullptr ? band.child->width() : 0));
        if ((info->fMask & RBBIM_ID) != 0)
            info->wID = static_cast<UINT>(band.id);
        return TRUE;
    }
    case RB_MOVEBAND:
    {
        if (wParam >= bands.size() || static_cast<size_t>(lParam) >= bands.size())
            return FALSE;
        Band moved = bands[wParam];
        bands.erase(bands.begin() + static_cast<std::ptrdiff_t>(wParam));
        bands.insert(bands.begin() + lParam, moved);
        LayoutRebar();
        return TRUE;
    }
    case RB_GETBANDBORDERS:
    {
        auto* r = reinterpret_cast<RECT*>(lParam);
        if (r != nullptr)
            *r = RECT{2, 0, 2, 0};
        return TRUE;
    }
    case EM_SETPASSWORDCHAR:
        if (editLine)
        {
            style = wParam ? style | ES_PASSWORD : style & ~static_cast<uint32_t>(ES_PASSWORD);
            editLine->SetPasswordMask(static_cast<wchar_t>(wParam));
            update();
        }
        return 0;
    case EM_SETREADONLY:
        if (!editLine)
            return FALSE;
        style = wParam ? style | 0x0800u : style & ~0x0800u;
        return TRUE;
    case CB_SETEDITSEL:
        if (!edit)
            return -1;
        edit->Call(EM_SETSEL, static_cast<int16_t>(LOWORD(lParam)), static_cast<int16_t>(HIWORD(lParam)));
        return 0;
    case EM_SETSEL:
        if (editLine)
        {
            editLine->SetSelection(static_cast<int>(wParam), static_cast<int>(lParam));
            update();
        }
        return 0;
    case EM_GETSEL:
        if (editLine)
        {
            const int first = editLine->SelectionStart(), last = editLine->SelectionEnd();
            if (wParam)
                *reinterpret_cast<DWORD*>(wParam) = first;
            if (lParam)
                *reinterpret_cast<DWORD*>(lParam) = last;
            return last > 0xffff ? -1 : MAKELONG(first, last);
        }
        return 0;
    case WM_COPY:
        if (editLine)
        {
            bool changed = false;
            editLine->KeyPress(Qt::Key_C, Qt::ControlModifier, {}, changed);
        }
        return 0;
    case WM_SETTEXT:
    {
        const auto* t = reinterpret_cast<const wchar_t*>(lParam);
        text = t != nullptr ? t : L"";
        if (editLine)
            editLine->SetText(text);
        current = -1;
        if (edit != nullptr)
            edit->ControlMessage(WM_SETTEXT, 0, lParam);
        update();
        return TRUE;
    }
    case WM_GETTEXTLENGTH:
    case WM_GETTEXT:
    {
        const std::wstring now = edit != nullptr                                                                  ? edit->text
                                 : kind == 3 && current >= 0 && current < static_cast<int>(items.size()) ? items[static_cast<size_t>(current)]
                                                                                                        : text;
        if (message == WM_GETTEXTLENGTH)
            return static_cast<intptr_t>(now.size());
        auto* out = reinterpret_cast<wchar_t*>(lParam);
        if (out == nullptr || wParam == 0)
            return 0;
        const size_t n = std::min(now.size(), static_cast<size_t>(wParam) - 1);
        std::copy(now.begin(), now.begin() + static_cast<std::ptrdiff_t>(n), out);
        out[n] = 0;
        return static_cast<intptr_t>(n);
    }
    case 0x0143:
        if (kind != 3)
            return -1;
        items.emplace_back(lParam != 0 ? reinterpret_cast<const wchar_t*>(lParam) : L"");
        return static_cast<intptr_t>(items.size()) - 1;
    case 0x014B:
        items.clear(), current = -1;
        update();
        return 0;
    case 0x014F:
        if (kind != 3)
            return 0;
        ShowDropDown(wParam != 0);
        return TRUE;
    case 0x0157:
        return kind == 3 && !dropped.isNull() ? TRUE : FALSE;
    case 0x0146:
        return static_cast<intptr_t>(items.size());
    case 0x0147:
        return current;
    case 0x014E:
        current = static_cast<int>(wParam) < static_cast<int>(items.size()) ? static_cast<int>(wParam) : -1;
        if (edit != nullptr && current >= 0)
            edit->ControlMessage(WM_SETTEXT, 0, reinterpret_cast<intptr_t>(items[static_cast<size_t>(current)].c_str()));
        update();
        return current;
    default:
        return 0;
    }
}

class ComboList final : public QWidget, public SalAccessibleProvider
{
public:
    explicit ComboList(Frame* owner) : QWidget(nullptr, Qt::Popup), owner_(owner)
    {
        setObjectName(QStringLiteral("pluginComboList"));
        setAttribute(Qt::WA_DeleteOnClose);
        setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
        hot_ = std::max(owner->current, 0);
    }
    static int RowHeight() { return TextOf(nullptr).Metrics().height + 2; }
    SalAccessibleNode AccessibleSelf() const override
    {
        SalAccessibleNode n;
        n.role = SalAccessibleRole::List;
        n.rect = SalAccessibleRect{0, 0, width(), height()};
        return n;
    }
    int AccessibleChildCount() const override { return owner_ != nullptr ? static_cast<int>(owner_->items.size()) : 0; }
    SalAccessibleNode AccessibleChild(int index) const override
    {
        SalAccessibleNode n;
        n.role = SalAccessibleRole::ListItem;
        if (owner_ != nullptr && index >= 0 && index < static_cast<int>(owner_->items.size()))
            n.name = owner_->items[static_cast<size_t>(index)];
        n.rect = SalAccessibleRect{1, 1 + index * RowHeight(), width() - 1, 1 + (index + 1) * RowHeight()};
        n.state.selected = index == hot_;
        return n;
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor(255, 255, 255));
        p.setPen(QColor(100, 100, 100));
        p.drawRect(rect().adjusted(0, 0, -1, -1));
        if (owner_ == nullptr)
            return;
        const QtGdiText& gdi = TextOf(nullptr);
        for (int i = 0; i < static_cast<int>(owner_->items.size()); ++i)
        {
            const QRect row(1, 1 + i * RowHeight(), width() - 2, RowHeight());
            if (row.top() >= height())
                break;
            const bool hot = i == hot_;
            QImage cell(row.size(), QImage::Format_RGB32);
            cell.fill(hot ? QColor(0, 120, 215) : QColor(255, 255, 255));
            gdi.DrawPlain(cell, 2, 1, owner_->items[static_cast<size_t>(i)], hot ? QColor(255, 255, 255) : QColor(0, 0, 0));
            p.drawImage(row.topLeft(), cell);
        }
    }
    void mouseMoveEvent(QMouseEvent* e) override
    {
        const int row = RowAt(e->position().toPoint());
        if (row >= 0 && row != hot_)
            hot_ = row, update();
    }
    void mouseReleaseEvent(QMouseEvent* e) override
    {
        const int row = RowAt(e->position().toPoint());
        if (row >= 0)
            Pick(row);
    }
    void keyPressEvent(QKeyEvent* e) override
    {
        const int count = owner_ != nullptr ? static_cast<int>(owner_->items.size()) : 0;
        switch (e->key())
        {
        case Qt::Key_Down: hot_ = std::min(hot_ + 1, count - 1), update(); return;
        case Qt::Key_Up: hot_ = std::max(hot_ - 1, 0), update(); return;
        case Qt::Key_Home: hot_ = 0, update(); return;
        case Qt::Key_End: hot_ = count - 1, update(); return;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            if (hot_ >= 0 && hot_ < count)
                Pick(hot_);
            return;
        case Qt::Key_Escape:
        case Qt::Key_F4:
            Cancel();
            return;
        default: QWidget::keyPressEvent(e);
        }
    }
    void hideEvent(QHideEvent* e) override
    {
        QWidget::hideEvent(e);
        if (owner_ != nullptr && !closedUp_ && !property("ownerGone").toBool())
        {
            closedUp_ = true;
            QPointer<Frame> owner = owner_;
            owner->dropped = nullptr;
            owner->update();
            owner->Command(8, 0);
            if (picked_ >= 0 && owner != nullptr)
                owner->Command(1, 0);
        }
    }

private:
    int RowAt(QPoint at) const
    {
        const int count = owner_ != nullptr ? static_cast<int>(owner_->items.size()) : 0;
        if (!rect().adjusted(1, 1, -1, -1).contains(at))
            return -1;
        const int row = (at.y() - 1) / RowHeight();
        return row < count ? row : -1;
    }
    void Pick(int row)
    {
        if (owner_ == nullptr)
            return;
        owner_->current = row;
        if (owner_->edit != nullptr)
            owner_->edit->ControlMessage(WM_SETTEXT, 0, reinterpret_cast<intptr_t>(owner_->items[static_cast<size_t>(row)].c_str()));
        picked_ = row;
        owner_->Command(9, 0);
        close();
    }
    void Cancel()
    {
        if (owner_ != nullptr)
            owner_->Command(10, 0);
        close();
    }
    QPointer<Frame> owner_;
    int hot_ = 0, picked_ = -1;
    bool closedUp_ = false;
};

void Frame::ShowDropDown(bool show)
{
    if (!show)
    {
        if (!dropped.isNull())
            dropped->close();
        return;
    }
    if (!dropped.isNull() || !isEnabled())
        return;
    Command(7, 0);
    auto* list = new ComboList(this);
    const int rows = std::max(1, std::min(static_cast<int>(items.size()),
                                          std::max(1, (dropHeight - height()) / ComboList::RowHeight())));
    list->resize(width(), rows * ComboList::RowHeight() + 2);
    list->move(mapToGlobal(QPoint(0, height())));
    dropped = list;
    list->show();
    list->setFocus();
    update();
}

SalAccessibleNode Frame::AccessibleSelf() const
{
    SalAccessibleNode n;
    n.rect = SalAccessibleRect{0, 0, width(), height()};
    n.name = text;
    switch (kind)
    {
    case 1: n.role = SalAccessibleRole::ToolBar; break;
    case 2: n.role = SalAccessibleRole::Grouping; break;
    case 3:
        n.role = SalAccessibleRole::ComboBox;
        n.name.clear();
        n.value = edit != nullptr ? edit->text
                  : current >= 0 && current < static_cast<int>(items.size()) ? items[static_cast<size_t>(current)]
                                                                           : text;
        n.state.pressed = !dropped.isNull();
        break;
    case 4:
        n.role = SalAccessibleRole::Text;
        n.name.clear();
        n.value = text;
        break;
    default: n.role = SalAccessibleRole::Client; break;
    }
    n.state.unavailable = !isEnabled();
    n.state.focused = hasFocus();
    n.state.focusable = focusPolicy() != Qt::NoFocus;
    n.state.invisible = !isVisible();
    return n;
}

const Frame::Button* Frame::AccessibleButton(int index) const
{
    if (kind != 1)
        return nullptr;
    for (const Button& b : buttons)
        if (!b.separator && index-- == 0)
            return &b;
    return nullptr;
}
int Frame::AccessibleChildCount() const
{
    if (kind != 1)
        return 0;
    return static_cast<int>(std::count_if(buttons.begin(), buttons.end(), [](const Button& b) { return !b.separator; }));
}
std::wstring Frame::Tooltip(int command) const
{
    NMTTDISPINFOW info{};
    info.hdr.hwndFrom = static_cast<HWND>(Handle(const_cast<Frame*>(this)));
    info.hdr.idFrom = static_cast<UINT_PTR>(command);
    info.hdr.code = TTN_GETDISPINFOW;
    const_cast<Frame*>(this)->Notify(WM_NOTIFY, static_cast<uintptr_t>(command), reinterpret_cast<intptr_t>(&info));
    const auto pointer = reinterpret_cast<uintptr_t>(info.lpszText);
    if (info.lpszText != nullptr && pointer > 0xFFFF)
        return info.lpszText;
    return info.szText;
}
SalAccessibleNode Frame::AccessibleChild(int index) const
{
    SalAccessibleNode n;
    const Button* b = AccessibleButton(index);
    if (b == nullptr)
        return n;
    n.role = SalAccessibleRole::PushButton;
    n.name = Tooltip(b->command);
    n.rect = SalAccessibleRect{b->rect.left(), b->rect.top(), b->rect.right() + 1, b->rect.bottom() + 1};
    n.state.unavailable = !b->enabled;
    n.state.checked = b->checked;
    n.defaultAction = L"Press";
    return n;
}
bool Frame::AccessibleDoDefaultAction(int index)
{
    const Button* b = AccessibleButton(index);
    if (b == nullptr || !b->enabled)
        return false;
    const int command = b->command;
    QTimer::singleShot(0, this, [this, command]() { Command(0, command); });
    return true;
}

std::map<int, QCursor>& PluginCursors()
{
    static std::map<int, QCursor> cursors;
    return cursors;
}

bool OnUi() { return QCoreApplication::instance() != nullptr && QThread::currentThread() == QCoreApplication::instance()->thread(); }

const QtGdiText& TextOf(const SalFontSpec* font)
{
    static std::map<std::wstring, std::unique_ptr<QtGdiText>> fonts;
    static std::mutex lock;
    QtMenuFontSpec spec;
    if (font != nullptr)
    {
        spec.face = font->face != nullptr && font->face[0] != 0 ? font->face : L"Tahoma";
        spec.pixelSize = font->height < 0 ? -font->height : font->height > 0 ? std::max(1, font->height * 4 / 5) : 11;
        spec.weight = font->weight > 0 ? font->weight : 400;
        spec.italic = font->italic != 0;
        spec.fixedPitch = (font->pitchAndFamily & 3) == FIXED_PITCH;
    }
    const std::wstring key = spec.face + L"|" + std::to_wstring(spec.pixelSize) + L"|" + std::to_wstring(spec.weight) +
                             (spec.italic ? L"|i" : L"") + (spec.fixedPitch ? L"|f" : L"");
    std::lock_guard<std::mutex> guard(lock);
    auto& slot = fonts[key];
    if (!slot)
        slot = std::make_unique<QtGdiText>(spec);
    return *slot;
}

void PlotLine(QImage& image, const QRect& clip, int x1, int y1, int x2, int y2, QRgb color, int width, int style)
{
    const int dx = std::abs(x2 - x1), dy = -std::abs(y2 - y1);
    const int sx = x1 < x2 ? 1 : -1, sy = y1 < y2 ? 1 : -1;
    int err = dx + dy, x = x1, y = y1, n = 0;
    while (!(x == x2 && y == y2))
    {
        const bool on = style == PS_DOT ? (n % 2) == 0 : style == PS_DASH ? (n % 24) < 18 : true;
        if (on)
            for (int w = 0; w < width; ++w)
            {
                const int px = dx >= -dy ? x : x + w, py = dx >= -dy ? y + w : y;
                if (clip.contains(px, py))
                    reinterpret_cast<QRgb*>(image.scanLine(py))[px] = color;
            }
        ++n;
        const int e2 = 2 * err;
        if (e2 >= dy)
            err += dy, x += sx;
        if (e2 <= dx)
            err += dx, y += sy;
    }
}
}

bool OwnIsOwn(void* window) { return FrameOf(window) != nullptr; }

intptr_t OwnSend(void* window, uint32_t message, uintptr_t wParam, intptr_t lParam)
{
    Frame* f = FrameOf(window);
    return f != nullptr ? f->Call(message, wParam, lParam) : 0;
}
void* OwnParent(void* window)
{
    Frame* f = FrameOf(window);
    if (f == nullptr)
        return nullptr;
    for (QWidget* p = f->parentWidget(); p != nullptr; p = p->parentWidget())
        if (Frame* parent = FrameOf(p))
            return Handle(parent);
    return nullptr;
}
int OwnCtrlId(void* window)
{
    Frame* f = FrameOf(window);
    return f != nullptr ? static_cast<int>(f->id) : 0;
}
int OwnEnable(void* window, int enable)
{
    Frame* f = FrameOf(window);
    if (f == nullptr)
        return FALSE;
    const bool wasDisabled = !f->isEnabled();
    f->setEnabled(enable != 0);
    return wasDisabled ? TRUE : FALSE;
}
int OwnIsEnabled(void* window)
{
    Frame* f = FrameOf(window);
    return f != nullptr && f->isEnabled() ? TRUE : FALSE;
}
int OwnShow(void* window, int command)
{
    Frame* f = FrameOf(window);
    if (f == nullptr || f->never)
        return FALSE;
    const bool was = f->isVisible();
    const bool activates = command != SW_HIDE && command != SW_SHOWNOACTIVATE && command != SW_SHOWNA &&
                           command != SW_SHOWMINNOACTIVE && (f->exStyle & WS_EX_NOACTIVATE) == 0;
    if (f->parentWidget() == nullptr && command != SW_HIDE)
    {
        f->setAttribute(Qt::WA_ShowWithoutActivating, !activates);
        if (!f->hitTested && f->windowHandle() != nullptr)
        {
            f->hitTested = true;
            const QPoint centre = f->geometry().center();
            if (f->Call(WM_NCHITTEST, 0, MAKELPARAM(centre.x(), centre.y())) == HTTRANSPARENT)
                f->windowHandle()->setFlag(Qt::WindowTransparentForInput, true);
        }
    }
    switch (command)
    {
    case SW_HIDE: f->hide(); break;
    case SW_SHOWMAXIMIZED: f->showMaximized(); break;
    case SW_MINIMIZE:
    case SW_SHOWMINNOACTIVE: f->showMinimized(); break;
    case SW_RESTORE:
        if (f->isMinimized())
        {
            f->setWindowState(f->windowState() & ~Qt::WindowMinimized);
            f->show();
        }
        else
            f->showNormal();
        break;
    default: f->show(); break;
    }
    if (f->parentWidget() == nullptr && command != SW_HIDE && command != SW_MINIMIZE && command != SW_SHOWMINNOACTIVE)
    {
        f->raise();
        if (activates)
            f->activateWindow();
        if (!f->sized && f->client != nullptr)
        {
            f->sized = true;
            f->Call(WM_SIZE, static_cast<uintptr_t>(f->SizeState()), PointParam(f->client->width(), f->client->height()));
        }
    }
    return was ? TRUE : FALSE;
}
int OwnIsVisible(void* window)
{
    Frame* f = FrameOf(window);
    return f != nullptr && f->isVisible() ? TRUE : FALSE;
}
void* OwnFocus()
{
    QWidget* focus = QApplication::focusWidget();
    for (QWidget* w = focus; w != nullptr; w = w->parentWidget())
        if (Frame* f = FrameOf(w))
            return Handle(f);
    return nullptr;
}
void* OwnSetFocus(void* window)
{
    void* before = OwnFocus();
    if (Frame* f = FrameOf(window))
    {
        if (f->client != nullptr)
            f->client->setFocus();
        else
            f->setFocus();
    }
    return before;
}
intptr_t OwnWindowLong(void* window, int index)
{
    Frame* f = FrameOf(window);
    if (f == nullptr)
        return 0;
    switch (index)
    {
    case GWLP_WNDPROC: return reinterpret_cast<intptr_t>(f->proc);
    case GWL_STYLE: return static_cast<intptr_t>(f->style | (f->isVisible() ? WS_VISIBLE : 0));
    case GWL_EXSTYLE: return static_cast<intptr_t>(f->exStyle);
    case GWLP_ID: return f->id;
    default:
    {
        auto it = f->longs.find(index);
        return it != f->longs.end() ? it->second : 0;
    }
    }
}
intptr_t OwnSetWindowLong(void* window, int index, intptr_t value)
{
    Frame* f = FrameOf(window);
    if (f == nullptr)
        return 0;
    const intptr_t before = OwnWindowLong(window, index);
    switch (index)
    {
    case GWLP_WNDPROC: f->proc = reinterpret_cast<SalWindowProc>(value); break;
    case GWL_STYLE: f->style = static_cast<uint32_t>(value); break;
    case GWL_EXSTYLE: f->exStyle = static_cast<uint32_t>(value), f->Layout(), f->update(); break;
    case GWLP_ID: f->id = value; break;
    default: f->longs[index] = value; break;
    }
    return before;
}
int OwnRect(void* window, int client, int32_t rect[4])
{
    Frame* f = FrameOf(window);
    if (f == nullptr)
        return FALSE;
    QRect r;
    QWidget* inner = f->client != nullptr ? static_cast<QWidget*>(f->client) : f;
    if (client == 1)
        r = QRect(0, 0, inner->width(), inner->height());
    else if (client == 2)
        r = QRect(inner->mapToGlobal(QPoint(0, 0)), inner->size());
    else
        r = f->parentWidget() == nullptr ? f->frameGeometry() : QRect(f->mapToGlobal(QPoint(0, 0)), f->size());
    rect[0] = r.left(), rect[1] = r.top(), rect[2] = r.left() + r.width(), rect[3] = r.top() + r.height();
    return TRUE;
}
int OwnSetPos(void* window, int x, int y, int cx, int cy, uint32_t flags)
{
    Frame* f = FrameOf(window);
    if (f == nullptr)
        return FALSE;
    if (f->parentWidget() == nullptr && (flags & SWP_FRAMECHANGED) != 0 && (f->style & WS_CAPTION) == 0 && !f->isFullScreen() &&
        (flags & (SWP_NOMOVE | SWP_NOSIZE)) == 0)
    {
        int32_t whole[4];
        for (int i = 0; i < OwnScreens(i, whole, nullptr); ++i)
            if (whole[0] == x && whole[1] == y && whole[2] - whole[0] == cx && whole[3] - whole[1] == cy)
            {
                f->setWindowState(f->windowState() | Qt::WindowFullScreen);
                if (OwnWindowless())
                    f->setGeometry(x, y, cx, cy);
                return TRUE;
            }
    }
    if (f->isFullScreen())
    {
        if ((f->style & WS_CAPTION) == WS_CAPTION)
            f->setWindowState(f->windowState() & ~Qt::WindowFullScreen);
        if (!OwnWindowless() || f->isFullScreen())
            return TRUE;
    }
    QRect r = f->geometry();
    if (f->parentWidget() == nullptr)
    {
        const QRect frame = f->frameGeometry();
        x += r.left() - frame.left(), y += r.top() - frame.top();
        cx -= frame.width() - r.width(), cy -= frame.height() - r.height();
    }
    if ((flags & SWP_NOMOVE) == 0)
        r.moveTo(x, y);
    if ((flags & SWP_NOSIZE) == 0)
        r.setSize(QSize(std::max(cx, 0), std::max(cy, 0)));
    f->setGeometry(r);
    if ((flags & SWP_SHOWWINDOW) != 0 && !f->never)
        f->show();
    if ((flags & SWP_HIDEWINDOW) != 0)
        f->hide();
    return TRUE;
}
int OwnEnumChildren(void* parent, SalWindowEnumProc proc, intptr_t param)
{
    Frame* f = FrameOf(parent);
    if (f == nullptr)
        return FALSE;
    for (QObject* o : f->ClientParent()->children())
        if (Frame* child = FrameOf(o))
            if (!proc(Handle(child), param))
                break;
    if (f->kind == 2)
        for (const Frame::Band& b : f->bands)
            if (Frame* child = FrameOf(b.child.data()))
                if (!proc(Handle(child), param))
                    break;
    return TRUE;
}
int OwnClassName(void* window, wchar_t* name, int size)
{
    Frame* f = FrameOf(window);
    if (f == nullptr || name == nullptr || size <= 0)
        return 0;
    static const wchar_t* names[] = {L"SallyPluginWindow", L"ToolbarWindow32", L"ReBarWindow32", L"ComboBox", L"Edit"};
    const std::wstring cls = f->kind >= 0 && f->kind <= 4 ? names[f->kind] : L"";
    const size_t n = std::min(cls.size(), static_cast<size_t>(size) - 1);
    std::copy(cls.begin(), cls.begin() + static_cast<std::ptrdiff_t>(n), name);
    name[n] = 0;
    return static_cast<int>(n);
}

void* OwnCreateWindow(void* parent, int kind, uint32_t style, uint32_t exStyle, const int32_t rect[4], const wchar_t* text,
                   SalWindowProc proc, intptr_t id)
{
    if (!OnUi())
        return nullptr;
    const bool messageOnly = parent == HWND_MESSAGE;
    Frame* p = messageOnly ? nullptr : FrameOf(parent);
    QWidget* parentWidget = (style & WS_CHILD) != 0 && p != nullptr ? p->ClientParent() : nullptr;
    if (qEnvironmentVariableIntValue("SALLY_PLUGIN_WINDOW_TRACE") >= 2 && rect != nullptr)
        fprintf(stderr, "plugin window: create kind %d style %08X at %d,%d %dx%d\n", kind, static_cast<unsigned>(style), rect[0],
                rect[1], rect[2], rect[3]);
    auto* f = new Frame(parentWidget, kind, style, exStyle, proc, id, text != nullptr ? text : L"", messageOnly);
    const bool place = rect != nullptr && rect[0] != CW_USEDEFAULT;
    const bool size = rect != nullptr && rect[2] != CW_USEDEFAULT;
    const int height = kind == 3 ? 21 : (size ? std::max(rect[3], 0) : 0);
    if (kind == 3)
        f->dropHeight = size ? rect[3] : 0;
    if (parentWidget != nullptr)
        f->setGeometry(place ? rect[0] : 0, place ? rect[1] : 0, size ? std::max(rect[2], 0) : 0, height);
    else
    {
        QWidget* main = QApplication::activeWindow();
        const QRect over = main != nullptr && main->isVisible() ? main->geometry() : QRect(100, 100, 800, 600);
        f->setGeometry(place ? rect[0] : over.left(), place ? rect[1] : over.top(), size ? std::max(rect[2], 100) : over.width(),
                       size ? std::max(rect[3], 100) : over.height());
        if (p != nullptr && f->windowHandle() != nullptr && p->window()->windowHandle() != nullptr)
            f->windowHandle()->setTransientParent(p->window()->windowHandle());
    }
    if (kind == 3 && (style & 3) == CBS_DROPDOWN)
    {
        f->edit = new Frame(f, 4, WS_CHILD | WS_VISIBLE, 0, nullptr, 1001, f->text);
        f->edit->show();
    }
    f->Layout();
    if ((style & WS_VISIBLE) != 0 && parentWidget != nullptr)
        f->show();
    return Handle(f);
}
void OwnDestroyModuleWindows(const void* moduleBase)
{
    if (moduleBase == nullptr)
        return;
    RemovePluginModuleSubclasses(moduleBase);
    std::vector<Frame*> mine;
    for (Frame* f : LiveFrames())
    {
        Dl_info info{};
        const void* base = PluginWindowBaseProcedure(Handle(f));
        if ((f->proc != nullptr && f->proc != &ControlProc && dladdr(reinterpret_cast<void*>(f->proc), &info) &&
             info.dli_fbase == moduleBase) ||
            (base && dladdr(base, &info) && info.dli_fbase == moduleBase))
            mine.push_back(f);
    }
    auto inside = [&mine](Frame* f) {
        for (QObject* up = f->parent(); up != nullptr; up = up->parent())
            if (std::find(mine.begin(), mine.end(), up) != mine.end())
                return true;
        return false;
    };
    std::vector<Frame*> outer;
    for (Frame* f : mine)
        if (!inside(f))
            outer.push_back(f);
    for (Frame* f : outer)
    {
        for (auto it = LiveFrames().begin(); it != LiveFrames().end();)
        {
            bool under = false;
            for (QObject* up = *it; up != nullptr; up = up->parent())
                if (up == f)
                    under = true;
            it = under ? LiveFrames().erase(it) : std::next(it);
        }
        QtDialogHost::ReleaseRunningOwned(f);
        delete f;
    }
}

const QtGdiText& FontText(const SalFontSpec* font)
{
    return TextOf(font);
}

bool EndRunningDialogs()
{
    std::vector<QtDialogHost*> running;
    auto own = QtOpenSystemDialogs(nullptr);
    for (Frame* f : LiveFrames())
    {
        for (QWidget* child : f->findChildren<QWidget*>(Qt::FindDirectChildrenOnly))
            if (auto* dialog = dynamic_cast<QtDialogHost*>(child); dialog != nullptr && dialog->isWindow() && dialog->Running())
                running.push_back(dialog);
        for (const auto& dialog : QtOpenSystemDialogs(f))
            own.push_back(dialog);
    }
    for (QtDialogHost* dialog : running)
        dialog->OwnerGoing();
    QtCancelSystemDialogs(own, false);
    return !running.empty() || !own.empty();
}

int OwnDestroyWindow(void* window)
{
    Frame* f = FrameOf(window);
    if (f == nullptr)
        return FALSE;
    LiveFrames().erase(f);
    for (auto it = LiveFrames().begin(); it != LiveFrames().end();)
    {
        if (f->isAncestorOf(*it))
            it = LiveFrames().erase(it);
        else
            ++it;
    }
    f->hide();
    QtDialogHost::ReleaseRunningOwned(f);
    f->deleteLater();
    return TRUE;
}
int OwnSetText(void* window, const wchar_t* text)
{
    Frame* f = FrameOf(window);
    if (f == nullptr)
        return FALSE;
    if (f->kind == 3 || f->kind == 4)
        return f->Call(WM_SETTEXT, 0, reinterpret_cast<intptr_t>(text));
    f->text = text != nullptr ? text : L"";
    if (f->parentWidget() == nullptr)
        f->setWindowTitle(QString::fromStdWString(f->text));
    f->setAccessibleName(QString::fromStdWString(f->text));
    return TRUE;
}
int OwnGetText(void* window, wchar_t* text, int size)
{
    Frame* f = FrameOf(window);
    if (f == nullptr)
        return 0;
    if (text == nullptr || size <= 0)
        return static_cast<int>(f->text.size());
    const size_t n = std::min(f->text.size(), static_cast<size_t>(size) - 1);
    std::copy(f->text.begin(), f->text.begin() + static_cast<std::ptrdiff_t>(n), text);
    text[n] = 0;
    return static_cast<int>(n);
}
int OwnInvalidate(void* window, const int32_t rect[4])
{
    Frame* f = FrameOf(window);
    if (f == nullptr)
        return FALSE;
    QWidget* w = f->client != nullptr ? static_cast<QWidget*>(f->client) : f;
    if (rect == nullptr)
        w->update();
    else
        w->update(QRect(QPoint(rect[0], rect[1]), QPoint(rect[2] - 1, rect[3] - 1)));
    return TRUE;
}
int OwnUpdate(void* window)
{
    Frame* f = FrameOf(window);
    if (f == nullptr)
        return FALSE;
    if (f->client != nullptr)
    {
        if (f->painting)
            f->client->update();
        else
            f->client->repaint();
    }
    return TRUE;
}
int OwnSetTimer(void* window, uintptr_t id, uint32_t milliseconds)
{
    Frame* f = FrameOf(window);
    if (f == nullptr || f->client == nullptr)
        return FALSE;
    auto it = f->timers.find(id);
    if (it != f->timers.end())
        f->client->killTimer(it->second);
    f->timers[id] = f->client->startTimer(static_cast<int>(std::max<uint32_t>(milliseconds, 1)));
    return TRUE;
}
int OwnKillTimer(void* window, uintptr_t id)
{
    Frame* f = FrameOf(window);
    if (f == nullptr || f->client == nullptr)
        return FALSE;
    auto it = f->timers.find(id);
    if (it == f->timers.end())
        return FALSE;
    f->client->killTimer(it->second);
    f->timers.erase(it);
    return TRUE;
}
namespace
{
QPointer<Frame>& Captured()
{
    static QPointer<Frame> window;
    return window;
}
}
QImage SurfaceCopy(void* surface)
{
    const Surface* s = SurfaceOf(surface);
    return s != nullptr ? s->image.copy() : QImage();
}
QImage* SurfacePicture(void* surface)
{
    Surface* s = SurfaceOf(surface);
    return s != nullptr ? &s->image : nullptr;
}
void* OwnGetCapture()
{
    Frame* window = Captured().data();
    return window != nullptr ? Handle(window) : nullptr;
}
void* OwnSetCapture(void* window)
{
    QPointer<Frame>& captured = Captured();
    Frame* before = captured.data();
    if (before != nullptr && before->client != nullptr)
        before->client->releaseMouse();
    captured = FrameOf(window);
    if (captured != nullptr && captured->client != nullptr)
        captured->client->grabMouse();
    if (before != nullptr && before != captured.data())
        before->Call(WM_CAPTURECHANGED, 0, reinterpret_cast<intptr_t>(captured.data()));
    return before != nullptr ? Handle(before) : nullptr;
}
int OwnPostMessage(void* window, uint32_t message, uintptr_t wParam, intptr_t lParam)
{
    if (FrameOf(window) == nullptr && OnUi())
        return 0;
    QCoreApplication* app = QCoreApplication::instance();
    if (app == nullptr)
        return 0;
    {
        static std::mutex lock;
        std::lock_guard<std::mutex> guard(lock);
        if (FrameOf(window) == nullptr)
            return 0;
    }
    QMetaObject::invokeMethod(app, [window, message, wParam, lParam] {
        if (Frame* f = FrameOf(window))
            f->Call(message, wParam, lParam);
    }, Qt::QueuedConnection);
    return 1;
}
int OwnScrollBar(void* window, int which, int set, uint32_t mask, int32_t info[5], int show)
{
    Frame* f = FrameOf(window);
    if (f == nullptr || which < 0 || which > 1 || f->bars[which] == nullptr)
        return 0;
    Bar& b = f->bar[which];
    if (set != 0 && info != nullptr)
    {
        if ((mask & SIF_RANGE) != 0)
            b.min = info[0], b.max = info[1];
        if ((mask & SIF_PAGE) != 0)
            b.page = info[2];
        if ((mask & SIF_POS) != 0)
            b.pos = info[3];
        const int top = std::max(b.min, b.max - std::max(b.page - 1, 0));
        b.pos = std::clamp(b.pos, b.min, top);
        const bool needed = b.max - b.min + 1 > b.page && b.max > b.min;
        const bool keep = (mask & SIF_DISABLENOSCROLL) != 0;
        if ((mask & (SIF_RANGE | SIF_PAGE)) != 0 && b.shown != (needed || keep))
        {
            b.shown = needed || keep;
            f->Layout();
        }
        PaneScrollInfo shown;
        shown.min = b.min, shown.max = b.max, shown.page = b.page, shown.pos = b.pos;
        f->bars[which]->SetInfo(shown);
    }
    if (show >= 0 && b.shown != (show != 0))
    {
        b.shown = show != 0;
        f->Layout();
    }
    if (info != nullptr && set == 0)
        info[0] = b.min, info[1] = b.max, info[2] = b.page, info[3] = b.pos, info[4] = b.track;
    return b.pos;
}
int OwnCaret(void* window, int op, int x, int y, int cx, int cy)
{
    Frame* f = FrameOf(window);
    if (f == nullptr || f->client == nullptr)
        return FALSE;
    Client* c = f->client;
    const QRect before = c->caret;
    switch (op)
    {
    case 0:
        c->caretCreated = true, c->caretShown = false;
        c->caret.setSize(QSize(std::max(cx, 1), std::max(cy, 1)));
        if (c->hasFocus())
            c->caretBlink.start();
        break;
    case 1:
        c->caretCreated = false, c->caretShown = false;
        c->caretBlink.stop();
        break;
    case 2: c->caret.moveTo(x, y); break;
    case 3: c->caretShown = true, c->caretOn = true; break;
    case 4: c->caretShown = false; break;
    default: return FALSE;
    }
    c->update(before);
    c->update(c->caret);
    return TRUE;
}
int OwnCursorPos(int set, int32_t point[2])
{
    if (point == nullptr)
        return FALSE;
    if (set != 0)
        QCursor::setPos(point[0], point[1]);
    else
    {
        const QPoint p = QCursor::pos();
        point[0] = p.x(), point[1] = p.y();
    }
    return TRUE;
}
int OwnAsyncKeyState(int virtualKey)
{
    const Qt::KeyboardModifiers m = PostedModifiers() != nullptr && OnUi() ? *PostedModifiers() : QGuiApplication::queryKeyboardModifiers();
    const Qt::MouseButtons b = QGuiApplication::mouseButtons();
    bool down = false;
    switch (virtualKey)
    {
    case VK_SHIFT: down = (m & Qt::ShiftModifier) != 0; break;
    case VK_CONTROL: down = (m & Qt::ControlModifier) != 0; break;
    case VK_MENU: down = (m & Qt::AltModifier) != 0; break;
    case 0x01: down = (b & Qt::LeftButton) != 0; break;
    case 0x02: down = (b & Qt::RightButton) != 0; break;
    default: break;
    }
    return down ? static_cast<int>(static_cast<int16_t>(0x8000)) : 0;
}
int OwnSetCursor(void* window, int shape)
{
    if (window == nullptr)
    {
        if (Frame* current = PointerWindow().data(); current != nullptr && FrameOf(current) != nullptr)
            window = Handle(current);
        else
            for (QWidget* w = QApplication::widgetAt(QCursor::pos()); w != nullptr; w = w->parentWidget())
                if (Frame* frame = FrameOf(w))
                {
                    window = Handle(frame);
                    break;
                }
    }
    Frame* f = FrameOf(window);
    if (f == nullptr)
        return FALSE;
    QCursor shown(Qt::ArrowCursor);
    if (shape < 0)
    {
        const auto it = PluginCursors().find(shape);
        if (it != PluginCursors().end())
            shown = it->second;
    }
    else
        switch (shape)
        {
        case 32513: shown = QCursor(Qt::IBeamCursor); break;
        case 32644: shown = QCursor(Qt::SizeHorCursor); break;
        case 32645: shown = QCursor(Qt::SizeVerCursor); break;
        case 32514: shown = QCursor(Qt::WaitCursor); break;
        case 0: shown = QCursor(Qt::BlankCursor); break;
        case 32515: shown = QCursor(Qt::CrossCursor); break;
        case 32642: shown = QCursor(Qt::SizeFDiagCursor); break;
        case 32643: shown = QCursor(Qt::SizeBDiagCursor); break;
        case 32646: shown = QCursor(Qt::SizeAllCursor); break;
        case 32649: shown = QCursor(Qt::PointingHandCursor); break;
        default: break;
        }
    f->setCursor(shown);
    if (f->client != nullptr)
        f->client->setCursor(shown);
    return TRUE;
}
int OwnWindowState(void* window, int query)
{
    Frame* f = FrameOf(window);
    if (f == nullptr)
        return FALSE;
    QWidget* top = f->window();
    if (query == 0)
        return top->isMaximized() ? TRUE : FALSE;
    if (query == 1)
        return top->isMinimized() ? TRUE : FALSE;
    if (query <= -100)
    {
        top->raise();
        top->activateWindow();
        return TRUE;
    }
    return FALSE;
}
int OwnScrollWindow(void* window, int dx, int dy, const int32_t rect[4])
{
    Frame* f = FrameOf(window);
    if (f == nullptr || f->client == nullptr)
        return FALSE;
    Client* c = f->client;
    c->EnsureSurface();
    QImage& image = c->surface.image;
    const QRect area = rect != nullptr ? QRect(QPoint(rect[0], rect[1]), QPoint(rect[2] - 1, rect[3] - 1)) & image.rect() : image.rect();
    const QImage copy = image.copy(area);
    {
        QPainter p(&image);
        p.setClipRect(area);
        p.drawImage(area.topLeft() + QPoint(dx, dy), copy);
    }
    QRect uncovered;
    if (dy > 0)
        uncovered = QRect(area.left(), area.top(), area.width(), dy);
    else if (dy < 0)
        uncovered = QRect(area.left(), area.bottom() + 1 + dy, area.width(), -dy);
    if (dx > 0)
        uncovered |= QRect(area.left(), area.top(), dx, area.height());
    else if (dx < 0)
        uncovered |= QRect(area.right() + 1 + dx, area.top(), -dx, area.height());
    c->update(uncovered.isEmpty() ? area : area);
    return TRUE;
}

void* OwnWindowSurface(void* window, int32_t rect[4])
{
    Frame* f = FrameOf(window);
    if (f == nullptr || f->client == nullptr)
        return nullptr;
    f->client->EnsureSurface();
    Surface* s = &f->client->surface;
    {
        std::lock_guard<std::mutex> lock(SurfaceLock());
        LiveSurfaces().insert(s);
    }
    if (rect != nullptr)
        rect[0] = rect[1] = 0, rect[2] = s->image.width(), rect[3] = s->image.height();
    if (!f->painting)
        f->client->update();
    return s;
}
void* OwnCreateSurface(int cx, int cy)
{
    auto* s = new Surface;
    s->image = QImage(std::max(cx, 1), std::max(cy, 1), QImage::Format_RGB32);
    s->image.fill(Qt::black);
    std::lock_guard<std::mutex> lock(SurfaceLock());
    LiveSurfaces().insert(s);
    return s;
}
void OwnDestroySurface(void* surface)
{
    Surface* s = SurfaceOf(surface);
    if (s == nullptr)
        return;
    std::lock_guard<std::mutex> lock(SurfaceLock());
    LiveSurfaces().erase(s);
    delete s;
}
int OwnFill(void* surface, const int32_t clip[4], const int32_t rect[4], uint32_t color, int rop)
{
    Surface* s = SurfaceOf(surface);
    if (s == nullptr || rect == nullptr)
        return 0;
    const QRect area = QRect(QPoint(rect[0], rect[1]), QPoint(rect[2] - 1, rect[3] - 1)) & ClipRect(*s, clip);
    if (area.isEmpty())
        return 1;
    if (rop == 1)
    {
        for (int y = area.top(); y <= area.bottom(); ++y)
        {
            auto* line = reinterpret_cast<QRgb*>(s->image.scanLine(y));
            for (int x = area.left(); x <= area.right(); ++x)
                line[x] = (line[x] ^ 0x00FFFFFF) | 0xFF000000;
        }
        return 1;
    }
    QPainter(&s->image).fillRect(area, ColorOf(color));
    return 1;
}
int OwnLine(void* surface, const int32_t clip[4], int x1, int y1, int x2, int y2, uint32_t color, int width, int style)
{
    Surface* s = SurfaceOf(surface);
    if (s == nullptr)
        return 0;
    PlotLine(s->image, ClipRect(*s, clip), x1, y1, x2, y2, ColorOf(color).rgb(), std::max(width, 1), style);
    return 1;
}
int OwnText(void* surface, const int32_t clip[4], const SalFontSpec* font, int x, int y, const wchar_t* chars, int length,
         const int32_t* dx, uint32_t color, int opaque, uint32_t background, const int32_t opaqueRect[4])
{
    Surface* s = SurfaceOf(surface);
    if (s == nullptr || chars == nullptr || length < 0)
        return 0;
    const QRect area = ClipRect(*s, clip);
    if (area.isEmpty())
        return 1;
    const QtGdiText& gdi = TextOf(font);
    const std::wstring text(chars, static_cast<size_t>(length));
    const int height = gdi.Metrics().height;
    const std::vector<int> widths = gdi.CumulativeWidths(text);
    int total = widths.empty() ? 0 : widths.back();
    if (dx != nullptr)
    {
        total = 0;
        for (int i = 0; i < length; ++i)
            total += dx[i];
    }
    QPainter painter(&s->image);
    painter.setClipRect(area);
    if (opaqueRect != nullptr)
        painter.fillRect(QRect(QPoint(opaqueRect[0], opaqueRect[1]), QPoint(opaqueRect[2] - 1, opaqueRect[3] - 1)), ColorOf(background));
    else if (opaque != 0)
        painter.fillRect(QRect(x, y, total, height), ColorOf(background));
    painter.end();
    QImage cell = s->image.copy(area);
    if (dx == nullptr)
        gdi.DrawPlain(cell, x - area.left(), y - area.top(), text, ColorOf(color));
    else
    {
        int at = x;
        for (int i = 0; i < length; ++i)
        {
            gdi.DrawPlain(cell, at - area.left(), y - area.top(), std::wstring(1, chars[i]), ColorOf(color));
            at += dx[i];
        }
    }
    QPainter(&s->image).drawImage(area.topLeft(), cell);
    if (font != nullptr && font->underline != 0)
    {
        const int line = y + gdi.Metrics().ascent + 1;
        PlotLine(s->image, area, x, line, x + total, line, ColorOf(color).rgb(), 1, PS_SOLID);
    }
    return 1;
}
int OwnMeasure(const SalFontSpec* font, const wchar_t* chars, int length, int32_t* cumulative, int32_t metrics[6])
{
    const QtGdiText& gdi = TextOf(font);
    if (cumulative != nullptr && chars != nullptr && length > 0)
    {
        const std::vector<int> widths = gdi.CumulativeWidths(std::wstring(chars, static_cast<size_t>(length)));
        for (int i = 0; i < length; ++i)
            cumulative[i] = static_cast<size_t>(i) < widths.size() ? widths[static_cast<size_t>(i)] : (widths.empty() ? 0 : widths.back());
    }
    if (metrics != nullptr)
    {
        const QtGdiTextMetrics m = gdi.Metrics();
        metrics[0] = m.height, metrics[1] = m.ascent, metrics[2] = m.descent;
        metrics[3] = m.aveCharWidth;
        metrics[4] = std::max(m.aveCharWidth, gdi.PlainWidth(L"W"));
        metrics[5] = m.internalLeading;
    }
    return 1;
}
int OwnBlit(void* target, const int32_t clip[4], int x, int y, int cx, int cy, void* source, int sx, int sy, int scx, int scy)
{
    Surface* to = SurfaceOf(target);
    Surface* from = SurfaceOf(source);
    if (to == nullptr || from == nullptr)
        return 0;
    const QImage part = from->image.copy(sx, sy, scx, scy);
    QPainter p(&to->image);
    p.setClipRect(ClipRect(*to, clip));
    p.drawImage(QRect(x, y, cx, cy), part);
    return 1;
}
int OwnFillPattern(void* surface, const int32_t clip[4], const int32_t rect[4], const uint8_t rows[8], int originX, int originY,
                   uint32_t color, uint32_t background, int rop)
{
    Surface* s = SurfaceOf(surface);
    if (s == nullptr || rect == nullptr || rows == nullptr)
        return 0;
    const QRect area = QRect(QPoint(rect[0], rect[1]), QPoint(rect[2] - 1, rect[3] - 1)) & ClipRect(*s, clip);
    const QRgb ink = ColorOf(color).rgb(), paper = ColorOf(background).rgb();
    for (int y = area.top(); y <= area.bottom(); ++y)
    {
        auto* line = reinterpret_cast<QRgb*>(s->image.scanLine(y));
        const uint8_t row = rows[(y - originY) & 7];
        for (int x = area.left(); x <= area.right(); ++x)
        {
            const bool set = ((row >> (7 - ((x - originX) & 7))) & 1) != 0;
            if (rop == 1)
                line[x] = set ? (line[x] ^ 0x00FFFFFF) | 0xFF000000u : line[x];
            else
                line[x] = set ? paper : ink;
        }
    }
    return 1;
}
int OwnDrawPixels(void* surface, const int32_t clip[4], const int32_t target[4], const void* pixels, int stride, int cx, int cy,
                  const int32_t source[4], int smooth)
{
    Surface* s = SurfaceOf(surface);
    if (s == nullptr || target == nullptr || source == nullptr || pixels == nullptr || cx <= 0 || cy <= 0)
        return 0;
    const QRect to(target[0], target[1], target[2], target[3]), from(source[0], source[1], source[2], source[3]);
    const QRect shown = to & ClipRect(*s, clip);
    if (from.isEmpty())
        return 0;
    if (shown.isEmpty() || !QRect(0, 0, cx, cy).contains(from))
        return shown.isEmpty() ? 1 : 0;
    const auto rowOf = [&](int y) {
        return reinterpret_cast<const QRgb*>(static_cast<const uchar*>(pixels) + static_cast<std::ptrdiff_t>(y) * stride);
    };
    const auto at = [](int offset, int length, int extent) {
        return static_cast<int64_t>(offset) * (static_cast<int64_t>(extent) << 16) / length;
    };
    const bool shrinks = to.width() < from.width() || to.height() < from.height();
    if (smooth == 0 || to.size() == from.size())
    {
        std::vector<int> columns(static_cast<size_t>(shown.width()));
        for (int x = 0; x < shown.width(); ++x)
            columns[static_cast<size_t>(x)] = from.left() + static_cast<int>(at(shown.left() - to.left() + x, to.width(), from.width()) >> 16);
        for (int y = shown.top(); y <= shown.bottom(); ++y)
        {
            const QRgb* line = rowOf(from.top() + static_cast<int>(at(y - to.top(), to.height(), from.height()) >> 16));
            auto* out = reinterpret_cast<QRgb*>(s->image.scanLine(y)) + shown.left();
            for (int x = 0; x < shown.width(); ++x)
                out[x] = line[columns[static_cast<size_t>(x)]] | 0xFF000000u;
        }
        return 1;
    }
    if (!shrinks)
    {
        struct Between
        {
            int first, second;
            float part;
        };
        const auto steps = [](int skipped, int count, int length, int extent, int start) {
            std::vector<Between> all;
            all.reserve(static_cast<size_t>(count));
            const float step = static_cast<float>(extent) / static_cast<float>(length);
            constexpr int Run = 256;
            float place = 0;
            for (int i = skipped / Run * Run; i < skipped + count; ++i, place += step)
            {
                if (i % Run == 0)
                    place = static_cast<float>(static_cast<double>(i) * extent / length);
                if (i < skipped)
                    continue;
                const int first = std::min(static_cast<int>(place), extent - 1);
                all.push_back({start + first, start + std::min(first + 1, extent - 1), std::min(place - static_cast<float>(first), 1.0f)});
            }
            return all;
        };
        const std::vector<Between> columns = steps(shown.left() - to.left(), shown.width(), to.width(), from.width(), from.left());
        const std::vector<Between> lines = steps(shown.top() - to.top(), shown.height(), to.height(), from.height(), from.top());
        for (int y = 0; y < shown.height(); ++y)
        {
            const Between& l = lines[static_cast<size_t>(y)];
            const QRgb *above = rowOf(l.first), *below = rowOf(l.second);
            auto* out = reinterpret_cast<QRgb*>(s->image.scanLine(shown.top() + y)) + shown.left();
            for (int x = 0; x < shown.width(); ++x)
            {
                const Between& c = columns[static_cast<size_t>(x)];
                const QRgb a = above[c.first], b = above[c.second], d = below[c.first], e = below[c.second];
                if (((a ^ b) | (a ^ d) | (a ^ e)) << 8 == 0)
                {
                    out[x] = a | 0xFF000000u;
                    continue;
                }
                const auto mix = [&](int shift) {
                    const auto of = [shift](QRgb pixel) { return static_cast<float>((pixel >> shift) & 0xFF); };
                    const float up = of(a) + (of(b) - of(a)) * c.part, down = of(d) + (of(e) - of(d)) * c.part;
                    return std::clamp(static_cast<int>(up + (down - up) * l.part + 0.5f), 0, 255);
                };
                out[x] = qRgb(mix(16), mix(8), mix(0));
            }
        }
        return 1;
    }
    struct Span
    {
        int first, last;
    };
    const auto span = [&at](int offset, int length, int extent, int start) {
        const int first = static_cast<int>(at(offset, length, extent) >> 16);
        const int next = static_cast<int>(at(offset + 1, length, extent) >> 16);
        return Span{start + first, start + std::max(first, next - 1)};
    };
    std::vector<Span> columns;
    for (int x = shown.left(); x <= shown.right(); ++x)
        columns.push_back(span(x - to.left(), to.width(), from.width(), from.left()));
    std::vector<uint64_t> sums(columns.size() * 3);
    for (int y = shown.top(); y <= shown.bottom(); ++y)
    {
        const Span lines = span(y - to.top(), to.height(), from.height(), from.top());
        std::fill(sums.begin(), sums.end(), 0);
        for (int l = lines.first; l <= lines.last; ++l)
        {
            const QRgb* line = rowOf(l);
            for (size_t c = 0; c < columns.size(); ++c)
                for (int x = columns[c].first; x <= columns[c].last; ++x)
                    sums[c * 3] += (line[x] >> 16) & 0xFF, sums[c * 3 + 1] += (line[x] >> 8) & 0xFF, sums[c * 3 + 2] += line[x] & 0xFF;
        }
        auto* out = reinterpret_cast<QRgb*>(s->image.scanLine(y)) + shown.left();
        for (size_t c = 0; c < columns.size(); ++c)
        {
            const uint64_t n = static_cast<uint64_t>(columns[c].last - columns[c].first + 1) * static_cast<uint64_t>(lines.last - lines.first + 1);
            out[c] = qRgb(static_cast<int>(sums[c * 3] / n), static_cast<int>(sums[c * 3 + 1] / n), static_cast<int>(sums[c * 3 + 2] / n));
        }
    }
    return 1;
}
uint32_t OwnStatusBar(void* pixels, int stride, int cx, int cy, const int32_t* panes, int count, int grip)
{
    const QtControlPainter& light = QtLightControls();
    const SalRgb ink = light.Colors().systemText;
    if (pixels != nullptr && cx > 0 && cy > 0)
    {
        QImage image(static_cast<uchar*>(pixels), cx, cy, stride, QImage::Format_RGB32);
        std::vector<QRect> parts;
        for (int i = 0; i < count; ++i)
        {
            const int32_t* r = panes + static_cast<ptrdiff_t>(i) * 4;
            parts.emplace_back(r[0], r[1], r[2] - r[0], r[3] - r[1]);
        }
        light.StatusBar(image, image.rect(), parts, grip != 0);
    }
    return static_cast<uint32_t>(ink.R | (ink.G << 8) | (ink.B << 16));
}
int OwnReadSurface(void* surface, void* pixels, int stride, int cx, int cy)
{
    Surface* s = SurfaceOf(surface);
    if (s == nullptr || pixels == nullptr || cx <= 0 || cy <= 0 || stride < cx * 4 || cx > s->image.width() || cy > s->image.height())
        return 0;
    const QImage image = s->image.format() == QImage::Format_ARGB32_Premultiplied ? s->image.convertToFormat(QImage::Format_ARGB32) : s->image;
    for (int y = 0; y < cy; ++y)
        std::copy_n(image.constScanLine(y), static_cast<size_t>(cx) * 4, static_cast<uchar*>(pixels) + static_cast<size_t>(y) * static_cast<size_t>(stride));
    return 1;
}
int OwnWriteAlpha(void* surface, int x, int y, const void* pixels, int stride, int cx, int cy)
{
    Surface* s = SurfaceOf(surface);
    if (s == nullptr || pixels == nullptr || cx <= 0 || cy <= 0 || stride < cx * 4)
        return 0;
    QPainter p(&s->image);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.drawImage(x, y, QImage(static_cast<const uchar*>(pixels), cx, cy, stride, QImage::Format_ARGB32));
    return 1;
}
int OwnAcceptDrops(void* window, int on)
{
    Frame* f = FrameOf(window);
    if (f == nullptr || f->client == nullptr)
        return FALSE;
    f->client->setAcceptDrops(on != 0);
    return TRUE;
}
void* OwnEmbed(void* parent, QWidget* widget)
{
    Frame* p = FrameOf(parent);
    if (p == nullptr || widget == nullptr)
        return nullptr;
    auto* f = new Frame(p->ClientParent(), 6, WS_CHILD | WS_VISIBLE, 0, nullptr, 0, L"");
    f->embedded = widget;
    widget->setParent(f);
    widget->show();
    f->Layout();
    f->show();
    return Handle(f);
}
QWidget* OwnEmbedded(void* window)
{
    Frame* f = FrameOf(window);
    return f != nullptr ? f->embedded : nullptr;
}
int OwnVirtualKey(const QKeyEvent& e) { return VirtualKey(e); }
QWidget* OwnTopWidget(void* window)
{
    Frame* f = FrameOf(window);
    return f != nullptr ? f->window() : nullptr;
}
QImage OwnListImage(const SalImageList* list, int index)
{
    Surface* strip = list != nullptr ? SurfaceOf(list->surface) : nullptr;
    if (strip == nullptr || index < 0 || index >= list->count)
        return {};
    QImage image = strip->image.copy(index * list->cx, 0, list->cx, list->cy).convertToFormat(QImage::Format_ARGB32);
    if (list->alpha == 0 && list->hasMask != 0)
    {
        const QRgb hole = ColorOf(list->mask).rgb();
        for (int y = 0; y < image.height(); ++y)
        {
            auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x)
                if ((line[x] | 0xFF000000u) == hole)
                    line[x] = 0;
        }
    }
    return image;
}
bool OwnSetMenuBar(void* window, QWidget* bar, int height)
{
    Frame* f = FrameOf(window);
    if (f == nullptr || f->parentWidget() != nullptr)
        return false;
    delete f->menuBar;
    f->menuBar = bar;
    f->menuHeight = bar != nullptr ? height : 0;
    if (bar != nullptr)
    {
        bar->setParent(f);
        bar->show();
    }
    f->Layout();
    return true;
}
bool OwnSetAccelerators(void* window, const std::vector<OwnAccelerator>* table)
{
    Frame* f = FrameOf(window);
    if (f == nullptr)
        return false;
    f->accelerators = table;
    return true;
}
int OwnLoadCursor(const wchar_t* path)
{
    if (path == nullptr)
        return 0;
    QFile file(QString::fromWCharArray(path));
    if (!file.open(QIODevice::ReadOnly))
        return 0;
    const QByteArray data = file.readAll();
    QImage image;
    if (!image.loadFromData(data, "CUR") && !image.loadFromData(data, "ICO"))
    {
        if (qEnvironmentVariableIntValue("SALLY_PLUGIN_WINDOW_TRACE") >= 1)
            fprintf(stderr, "plugin window: cursor %s not read\n", QString::fromWCharArray(path).toUtf8().constData());
        return 0;
    }
    int hx = 0, hy = 0;
    if (data.size() >= 14)
    {
        hx = static_cast<uint8_t>(data[10]) | (static_cast<uint8_t>(data[11]) << 8);
        hy = static_cast<uint8_t>(data[12]) | (static_cast<uint8_t>(data[13]) << 8);
    }
    const int shape = -1 - static_cast<int>(PluginCursors().size());
    PluginCursors()[shape] = QCursor(QPixmap::fromImage(image), hx, hy);
    if (qEnvironmentVariableIntValue("SALLY_PLUGIN_WINDOW_TRACE") >= 1)
        fprintf(stderr, "plugin window: cursor %s as %d (%dx%d, hot spot %d,%d)\n", QString::fromWCharArray(path).toUtf8().constData(),
                shape, image.width(), image.height(), hx, hy);
    return shape;
}
void* OwnLoadImage(const wchar_t* path, int32_t size[2])
{
    if (path == nullptr)
        return nullptr;
    QImage image(QString::fromWCharArray(path));
    if (image.isNull())
        return nullptr;
    auto* s = new Surface;
    s->image = image.convertToFormat(QImage::Format_RGB32);
    if (size != nullptr)
        size[0] = s->image.width(), size[1] = s->image.height();
    std::lock_guard<std::mutex> lock(SurfaceLock());
    LiveSurfaces().insert(s);
    return s;
}
namespace
{
void* IconSurface(const SalIconPixels& icon, int32_t outSize[2])
{
    if (!icon.IsValid())
        return nullptr;
    const bool alpha = icon.HasAlpha();
    QImage image(icon.size, icon.size, QImage::Format_ARGB32);
    for (int y = 0; y < icon.size; ++y)
        for (int x = 0; x < icon.size; ++x)
        {
            const size_t i = static_cast<size_t>(y) * icon.size + x;
            std::uint32_t argb = icon.argb[i];
            if (!alpha)
                argb = (i < icon.mask.size() && icon.mask[i] != 0) ? 0u : (argb | 0xFF000000u);
            image.setPixel(x, y, argb);
        }
    auto* s = new Surface;
    s->image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (outSize != nullptr)
        outSize[0] = outSize[1] = icon.size;
    std::lock_guard<std::mutex> lock(SurfaceLock());
    LiveSurfaces().insert(s);
    return s;
}
void* IconBytes(const QByteArray& bytes, int size, int32_t outSize[2])
{
    if (bytes.isEmpty())
        return nullptr;
    const auto* data = reinterpret_cast<const unsigned char*>(bytes.constData());
    SalIconPixels icon;
    for (const int tried : {size, 32, 16, 48, 24, 64, 256})
        if (QtLoadIcon(data, static_cast<size_t>(bytes.size()), tried, icon))
            return IconSurface(icon, outSize);
    return nullptr;
}
}
void* OwnSystemIcon(int id, int size, int32_t outSize[2])
{
    const char* file = id == 32513 ? ":/theme/light/oic_hand.ico"
                       : id == 32514 ? ":/theme/light/oic_ques.ico"
                       : id == 32515 ? ":/theme/light/oic_bang.ico"
                       : id == 32516 ? ":/theme/light/oic_note.ico"
                                     : nullptr;
    if (file == nullptr)
        return nullptr;
    QFile f(QString::fromLatin1(file));
    return f.open(QIODevice::ReadOnly) ? IconBytes(f.readAll(), size, outSize) : nullptr;
}
void* OwnIconFile(const wchar_t* path, int size, int32_t outSize[2])
{
    if (path == nullptr)
        return nullptr;
    QFile f(QString::fromWCharArray(path));
    return f.open(QIODevice::ReadOnly) ? IconBytes(f.readAll(), size, outSize) : nullptr;
}
void* OwnFileIcon(const wchar_t* path, int directoryHint, int size, int32_t outSize[2])
{
    if (path == nullptr || *path == L'\0')
        return nullptr;
    std::wstring full(path);
    while (full.size() > 1 && full.back() == L'/')
        full.pop_back();
    const size_t slash = full.find_last_of(L'/');
    const std::wstring folder = slash == std::wstring::npos ? std::wstring() : (slash == 0 ? std::wstring(L"/") : full.substr(0, slash));
    const std::wstring name = slash == std::wstring::npos ? full : full.substr(slash + 1);
    const bool directory = directoryHint >= 0 ? directoryHint != 0 : QFileInfo(QString::fromStdWString(full)).isDir();
    std::wstring typeKey;
    const QtPaneIconSource source = QtPaneIconSourceOf(name, directory, typeKey);
    SalIconPixels icon;
    if (QtReadPaneIcon(folder, name, directory, source, typeKey, size, icon) ||
        (directory ? QtShellFolderIcon(icon, size) : QtPaneIconFallback(name, size, icon)))
        return IconSurface(icon, outSize);
    QFile stock(directory ? QStringLiteral(":/sally/stock/folder") : QStringLiteral(":/sally/stock/file"));
    return stock.open(QIODevice::ReadOnly) ? IconBytes(stock.readAll(), size, outSize) : nullptr;
}
int OwnWriteSurface(void* surface, const void* pixels, int stride, int cx, int cy, int bottomUp)
{
    Surface* s = SurfaceOf(surface);
    if (s == nullptr || pixels == nullptr || cx <= 0 || cy <= 0)
        return 0;
    const int w = std::min(cx, s->image.width()), h = std::min(cy, s->image.height());
    const auto* bytes = static_cast<const unsigned char*>(pixels);
    for (int y = 0; y < h; ++y)
    {
        const auto* from = reinterpret_cast<const std::uint32_t*>(bytes + static_cast<size_t>(bottomUp ? cy - 1 - y : y) * stride);
        auto* to = reinterpret_cast<QRgb*>(s->image.scanLine(y));
        for (int x = 0; x < w; ++x)
            to[x] = from[x] | 0xFF000000u;
    }
    return 1;
}
void* OwnDibSurface(void* pixels, int cx, int cy, int stride)
{
    if (pixels == nullptr || cx <= 0 || cy <= 0 || stride < cx * 4)
        return nullptr;
    auto* s = new Surface;
    s->image = QImage(static_cast<uchar*>(pixels), cx, cy, stride, QImage::Format_RGB32);
    std::lock_guard<std::mutex> lock(SurfaceLock());
    LiveSurfaces().insert(s);
    return s;
}
int OwnTrackLeave(void* window)
{
    Frame* f = FrameOf(window);
    if (f == nullptr)
        return 0;
    f->trackLeave = true;
    return 1;
}
void* OwnAlphaSurface(int cx, int cy)
{
    auto* s = new Surface;
    s->image = QImage(std::max(cx, 1), std::max(cy, 1), QImage::Format_ARGB32_Premultiplied);
    s->image.fill(Qt::transparent);
    std::lock_guard<std::mutex> lock(SurfaceLock());
    LiveSurfaces().insert(s);
    return s;
}
namespace
{
struct UiCall
{
    void (*fn)(void*);
    void* arg;
    bool done = false;
};
std::mutex& UiCallLock()
{
    static std::mutex lock;
    return lock;
}
std::condition_variable& UiCallDone()
{
    static std::condition_variable done;
    return done;
}
std::deque<UiCall*>& UiCalls()
{
    static std::deque<UiCall*> calls;
    return calls;
}
void DrainUiCalls()
{
    for (;;)
    {
        UiCall* call = nullptr;
        {
            std::lock_guard<std::mutex> lock(UiCallLock());
            if (UiCalls().empty())
                return;
            call = UiCalls().front();
            UiCalls().pop_front();
        }
        call->fn(call->arg);
        {
            std::lock_guard<std::mutex> lock(UiCallLock());
            call->done = true;
        }
        UiCallDone().notify_all();
    }
}
}
void OwnRunOnUiThread(void (*fn)(void*), void* arg)
{
    if (fn == nullptr)
        return;
    QCoreApplication* app = QCoreApplication::instance();
    if (app == nullptr || OnUi())
    {
        fn(arg);
        return;
    }
    UiCall call{fn, arg};
    {
        std::lock_guard<std::mutex> lock(UiCallLock());
        UiCalls().push_back(&call);
    }
    QMetaObject::invokeMethod(app, [] { DrainUiCalls(); }, Qt::QueuedConnection);
    std::unique_lock<std::mutex> lock(UiCallLock());
    UiCallDone().wait(lock, [&call] { return call.done; });
}
int OwnDrainUiCalls()
{
    if (!OnUi())
        return 0;
    DrainUiCalls();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
    return 1;
}
}
