// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtDialogHost.h"

#include "QtDialogControls.h"
#include "QtSystemDialogs.h"
#include <QWindow>
#if defined(Q_OS_LINUX)
#include <QtGui/qguiapplication_platform.h>
#include <dlfcn.h>
#endif
#include <cstdint>
#include <cstdlib>
#include "../controls/QtListPopup.h"
#include "../platform/QtDpiImage.h"
#include "../platform/QtThemeParts.h"
#include "common/ui/CenterWindow.h"
#include "common/ui/StaticTextFit.h"
#include "common/lang/WindowStyleNames.h"

#include <QApplication>
#include <QCloseEvent>
#include <QEventLoop>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QPainter>
#include <QScreen>

#include <algorithm>
#include <cwctype>

namespace sally::qt
{
namespace
{
bool FocusedButInactive(const QWidget* top)
{
    if (top == nullptr || !top->isVisible() || top->isMinimized() || QApplication::activeWindow() != nullptr)
        return false;
#if defined(Q_OS_LINUX) && QT_CONFIG(xcb)
    auto* x11 = qApp != nullptr ? qApp->nativeInterface<QNativeInterface::QX11Application>() : nullptr;
    const QWindow* window = top->windowHandle();
    if (x11 == nullptr || x11->connection() == nullptr || window == nullptr)
        return false;
    struct Cookie { unsigned int sequence; };
    struct Reply { std::uint8_t responseType, revertTo; std::uint16_t sequence; std::uint32_t length, focus; };
    using GetInputFocus = Cookie (*)(void*);
    using GetInputFocusReply = Reply* (*)(void*, Cookie, void**);
    static void* const xcb = dlopen("libxcb.so.1", RTLD_NOW | RTLD_NOLOAD);
    if (xcb == nullptr)
        return false;
    auto get = reinterpret_cast<GetInputFocus>(dlsym(xcb, "xcb_get_input_focus"));
    auto reply = reinterpret_cast<GetInputFocusReply>(dlsym(xcb, "xcb_get_input_focus_reply"));
    if (get == nullptr || reply == nullptr)
        return false;
    void* connection = x11->connection();
    Reply* r = reply(connection, get(connection), nullptr);
    if (r == nullptr)
        return false;
    const bool ours = r->focus == static_cast<std::uint32_t>(window->winId());
    std::free(r);
    return ours;
#else
    return false;
#endif
}

bool ReclaimActivation(QWidget* top)
{
    if (!FocusedButInactive(top))
        return false;
    QT_WARNING_PUSH
    QT_WARNING_DISABLE_DEPRECATED
    QApplication::setActiveWindow(top);
    QT_WARNING_POP
    return top->isActiveWindow();
}
}

namespace
{
QtMenuFontSpec FontOf(const SalLangDialog& d)
{
    return QtDialogFont(d.HasFont ? d.Font.Face : L"MS Shell Dlg", d.HasFont ? d.Font.Size : 8,
                        d.HasFont ? d.Font.Weight : 400, d.HasFont && d.Font.Italic);
}

DialogBaseUnits BaseUnitsOf(const QtGdiText& text)
{
    return DialogBaseUnitsFromFont(text.PlainWidth(L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"),
                                   text.Metrics().height);
}

int ComboHeight(const QtGdiText& text)
{
    return text.Metrics().height + 4 + 2 * 2;
}

wchar_t Upper(wchar_t c)
{
    return static_cast<wchar_t>(std::towupper(c));
}
}

QtDialogHost::QtDialogHost(const SalLangDialog& dialog, const QtControlPainter& painter, QWidget* owner,
                           const std::function<void(DialogLayout&, const QtGdiText&, const DialogBaseUnits&)>& adjust,
                           std::unique_ptr<QtControlPainter> ownedPainter)
    : QWidget(owner, Qt::Dialog | Qt::MSWindowsFixedSizeDialogHint),
      dialog_(dialog),
      ownedPainter_(std::move(ownedPainter)),
      painter_(ownedPainter_ ? *ownedPainter_ : painter),
      owner_(owner),
      text_(FontOf(dialog))
{
#ifdef _WIN32
    std::uint32_t templateStyle = 0;
    if (SalWindowStyleValue(dialog_.Style, templateStyle) && (templateStyle & 0x00C00000u) != 0x00C00000u)
    {
        setWindowFlag(Qt::FramelessWindowHint, true);
        framelessBorder_ = (templateStyle & 0x00800000u) != 0;
    }
#endif
    base_ = BaseUnitsOf(text_);
    helpId_ = dialog_.HelpId != 0 ? dialog_.HelpId : dialog_.Id;
    layout_ = DialogLayoutFromTemplate(dialog_, base_, ComboHeight(text_));
    if (adjust)
        adjust(layout_, text_, base_);
    DialogArrangeHorizontalLines(
        layout_, [this](const std::wstring& t, bool noPrefix) { return noPrefix ? text_.PlainWidth(t) : text_.TextWidth(t); },
        text_.PlainWidth(L" "));
    for (const DialogControlLayout& item : layout_.controls)
        controls_.push_back(MakeControl(item));
    defaultId_ = DialogDefaultId(KeyControls());
    setWindowTitle(QString::fromStdWString(dialog_.Caption));
    setFixedSize(layout_.clientWidth, layout_.clientHeight);
    setWindowModality(Qt::ApplicationModal);
    if (auto* ownerHost = dynamic_cast<QtDialogHost*>(owner != nullptr ? owner->window() : nullptr);
        ownerHost != nullptr && ownerHost->parentWidget() == nullptr)
        setWindowModality(Qt::WindowModal);
    if (owner != nullptr && owner->window()->property(BlocksOnlyOwner).toBool())
    {
        setWindowModality(Qt::WindowModal);
        setProperty(BlocksOnlyOwner, true);
    }
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAttribute(Qt::WA_DeleteOnClose, false);
}

std::unique_ptr<QtDialogControl> QtDialogHost::MakeControl(const DialogControlLayout& item)
{
    {
        std::unique_ptr<QtDialogControl> control;
        const SalLangControl& c = *item.control;
        if (c.Class == L"Static" && (item.style & 0x1F) == 0x3)
            control = std::make_unique<QtDialogIcon>(*this, item);
        else if (c.Class == L"Static")
        {
            if ((item.style & 0x00010000) != 0)
                control = std::make_unique<QtDialogLink>(*this, item);
            else
                control = std::make_unique<QtDialogStatic>(*this, item);
        }
        else if (c.Class == L"Button" && DialogKindOf(c, item.style) == DialogControlKind::PushButton)
            control = std::make_unique<QtDialogPushButton>(*this, item);
        else if (c.Class == L"Button" && DialogKindOf(c, item.style) == DialogControlKind::CheckButton)
            control = std::make_unique<QtDialogCheck>(*this, item);
        else if (c.Class == L"Button" && DialogKindOf(c, item.style) == DialogControlKind::GroupBox)
            control = std::make_unique<QtDialogGroupBox>(*this, item);
        else if (DialogIsComboBox(c) && (item.style & 0x3) == 0x3)
            control = std::make_unique<QtDialogListCombo>(*this, item);
        else if (DialogIsComboBox(c))
            control = std::make_unique<QtDialogCombo>(*this, item);
        else if (c.Class == L"Edit" && (item.style & 0x0004) != 0 && (item.style & 0x0080) != 0)
            control = std::make_unique<QtDialogMultiEdit>(*this, item);
        else if (c.Class == L"Edit")
            control = std::make_unique<QtDialogEdit>(*this, item);
        else if (c.Class == L"msctls_trackbar32")
            control = std::make_unique<QtDialogTrackBar>(*this, item);
        else if (c.Class == L"msctls_hotkey32")
            control = std::make_unique<QtDialogHotKey>(*this, item);
        else if (c.Class == L"SysDateTimePick32")
            control = std::make_unique<QtDialogDateTime>(*this, item);
        else
            control = std::make_unique<QtDialogStatic>(*this, item);
        return control;
    }
}

QtDialogHost::InsertedControls QtDialogHost::InsertTemplate(std::uint32_t afterId, const SalLangDialog& page,
                                                            const QPoint& origin)
{
    size_t at = controls_.size();
    for (size_t i = 0; i < layout_.controls.size(); i++)
        if (layout_.controls[i].control != nullptr && layout_.controls[i].control->Id == afterId)
            at = i + 1;
    return InsertTemplateAt(at, page, origin);
}

QtDialogHost::InsertedControls QtDialogHost::InsertTemplateAt(size_t at, const SalLangDialog& page, const QPoint& origin)
{
    at = std::min(at, controls_.size());
    auto laid = std::make_unique<DialogLayout>(DialogLayoutFromTemplate(page, base_, ComboHeight(text_)));
    DialogArrangeHorizontalLines(
        *laid, [this](const std::wstring& t, bool noPrefix) { return noPrefix ? text_.PlainWidth(t) : text_.TextWidth(t); },
        text_.PlainWidth(L" "));
    InsertedControls inserted{at, laid->controls.size()};
    for (size_t i = 0; i < laid->controls.size(); i++)
    {
        DialogControlLayout item = laid->controls[i];
        item.rect.x += origin.x();
        item.rect.y += origin.y();
        layout_.controls.insert(layout_.controls.begin() + static_cast<std::ptrdiff_t>(at + i), item);
        std::unique_ptr<QtDialogControl> made = MakeControl(layout_.controls[at + i]);
        made->SetNested(true);
        controls_.insert(controls_.begin() + static_cast<std::ptrdiff_t>(at + i), std::move(made));
    }
    for (int* index : {&focus_, &keptDefault_, &captured_, &hover_})
        if (*index >= static_cast<int>(at))
            *index += static_cast<int>(inserted.count);
    pageLayouts_.push_back(std::move(laid));
    update();
    return inserted;
}

void QtDialogHost::RemoveControls(size_t first, size_t count)
{
    if (first >= controls_.size())
        return;
    count = std::min(count, controls_.size() - first);
    const int begin = static_cast<int>(first), end = static_cast<int>(first + count);
    for (int* index : {&focus_, &keptDefault_, &captured_, &hover_})
    {
        if (*index >= begin && *index < end)
            *index = -1;
        else if (*index >= end)
            *index -= static_cast<int>(count);
    }
    controls_.erase(controls_.begin() + begin, controls_.begin() + end);
    layout_.controls.erase(layout_.controls.begin() + begin, layout_.controls.begin() + end);
    update();
}

void QtDialogHost::MakeHeightResizable(int minHeight)
{
    heightResizable_ = true;
    setMinimumSize(layout_.clientWidth, minHeight);
    setMaximumSize(layout_.clientWidth, QWIDGETSIZE_MAX);
}

QtDialogHost::~QtDialogHost()
{
    const QObjectList owned = children();
    for (QObject* child : owned)
        if (auto* popup = dynamic_cast<QtListPopup*>(child))
            delete popup;
}

std::vector<DialogKeyControl> QtDialogHost::KeyControls() const
{
    std::vector<DialogKeyControl> keys = DialogKeyControlsFrom(layout_);
    for (size_t i = 0; i < keys.size() && i < controls_.size(); i++)
    {
        keys[i].style = controls_[i]->Style();
        keys[i].enabled = controls_[i]->Enabled();
        keys[i].visible = controls_[i]->Visible();
        keys[i].text = controls_[i]->Label().c_str();
        controls_[i]->KeyWishes(keys[i]);
    }
    return keys;
}

void QtDialogHost::Place()
{
    QWidget* top = owner_ != nullptr ? owner_->window() : nullptr;
    QScreen* screen = top != nullptr ? top->screen() : QGuiApplication::primaryScreen();
    if (screen == nullptr)
        return;
    const QRect work = screen->availableGeometry();
    QRect by = top != nullptr && top->isVisible() && !centreOnWorkArea_ ? top->frameGeometry() : work;
    QMargins frame;
    if (top != nullptr)
        frame = QMargins(top->geometry().left() - top->frameGeometry().left(),
                         top->geometry().top() - top->frameGeometry().top(),
                         top->frameGeometry().right() - top->geometry().right(),
                         top->frameGeometry().bottom() - top->geometry().bottom());
    std::uint32_t style = 0, exStyle = 0;
    int left = 0, topEdge = 0, right = 0, bottom = 0;
    const bool ownFrame = SalWindowStyleValue(dialog_.Style, style) && SalWindowStyleValue(dialog_.ExStyle, exStyle) &&
                          QtDialogFrameMargins(style, exStyle, left, topEdge, right, bottom);
    if (ownFrame)
    {
        frame = QMargins(left, topEdge, right, bottom);
        std::uint32_t mainStyle = 0, mainExStyle = 0;
        int ml = 0, mt = 0, mr = 0, mb = 0;
        const auto* ownerDialog = dynamic_cast<const QtDialogHost*>(top);
        if (ownerDialog != nullptr && top->isVisible() && !centreOnWorkArea_ && ownerDialog->OwnFrameMargins(ml, mt, mr, mb))
            by = top->geometry().marginsAdded(QMargins(ml, mt, mr, mb));
        else if (top != nullptr && top->isVisible() && !centreOnWorkArea_ &&
            SalWindowStyleValue(std::vector<std::string>{"WS_CAPTION", "WS_SYSMENU", "WS_THICKFRAME", "WS_MINIMIZEBOX",
                                                         "WS_MAXIMIZEBOX"},
                                mainStyle) &&
            SalWindowStyleValue(std::vector<std::string>{"WS_EX_WINDOWEDGE"}, mainExStyle) &&
            QtDialogFrameMargins(mainStyle, mainExStyle, ml, mt, mr, mb))
            by = top->geometry().marginsAdded(QMargins(ml, mt, mr, mb));
    }
    PlaceOnScreen(work, by, frame, ownFrame);
}

void QtDialogHost::PlaceOnScreen(const QRect& work, const QRect& by, const QMargins& frame, bool ownFrame)
{
    const int width = layout_.clientWidth + frame.left() + frame.right();
    const int height = layout_.clientHeight + frame.top() + frame.bottom();
    const CenterRect placed =
        CenterRectInClip(width, height, {work.left(), work.top(), work.right() + 1, work.bottom() + 1},
                         {by.left(), by.top(), by.right() + 1, by.bottom() + 1});
    if (ownFrame)
        setGeometry(placed.left + frame.left(), placed.top + frame.top(), layout_.clientWidth, layout_.clientHeight);
    else
        move(placed.left, placed.top);
}

void QtDialogHost::Open(std::function<void(int)> ended)
{
    ended_ = std::move(ended);
    Place();
    if (!ownFocus_)
    {
        const std::vector<DialogKeyControl> keys = KeyControls();
        int first = DialogFirstTabStop(keys);
        const auto* radio = first >= 0 ? dynamic_cast<const QtDialogCheck*>(controls_[static_cast<size_t>(first)].get()) : nullptr;
        if (radio != nullptr && radio->Radio() && !radio->Checked())
            for (int i = DialogNextGroupItem(keys, first, false); i != first && i >= 0; i = DialogNextGroupItem(keys, i, false))
            {
                const auto* other = dynamic_cast<const QtDialogCheck*>(controls_[static_cast<size_t>(i)].get());
                if (other != nullptr && other->Radio() && other->Checked())
                {
                    first = i;
                    break;
                }
            }
        SetFocusTo(first);
    }
    show();
    raise();
    activateWindow();
    setFocus(Qt::OtherFocusReason);
}

bool QtDialogHost::TabWraps(bool previous) const
{
    const std::vector<DialogKeyControl> keys = KeyControls();
    const int next = DialogNextTabStop(keys, focus_, previous);
    return next < 0 || focus_ < 0 || (previous ? next >= focus_ : next <= focus_);
}

void QtDialogHost::FocusEdge(bool last)
{
    const std::vector<DialogKeyControl> keys = KeyControls();
    SetFocusTo(DialogNextTabStop(keys, -1, last));
}

const QtGdiText& QtDialogControl::TextFont() const
{
    return ownFont_ != nullptr ? *ownFont_ : host_.Text();
}

void QtDialogHost::ReleaseRunningOwned(QWidget* owner)
{
    if (owner == nullptr)
        return;
    const auto systems = QtOpenSystemDialogs(owner);
    for (QWidget* child : owner->findChildren<QWidget*>())
        if (auto* dialog = dynamic_cast<QtDialogHost*>(child); dialog != nullptr && dialog->isWindow() &&
                                                                dialog->loop_ != nullptr)
        {
            dialog->OwnerGoing();
            dialog->setParent(nullptr, dialog->windowFlags());
        }
    QtCancelSystemDialogs(systems, true);
}

int QtDialogHost::Execute()
{
    QEventLoop loop;
    loop_ = &loop;
    Open(nullptr);
    loop.exec(QEventLoop::DialogExec);
    loop_ = nullptr;
    return result_;
}

void QtDialogHost::End(int result)
{
    result_ = result;
    QWidget* top = owner_ != nullptr ? owner_->window() : nullptr;
    const bool wasActive = isActiveWindow();
    const bool given = giveActivation && giveActivation();
    hide();
    if (given)
        ;
    else if (wasActive && top != nullptr && top != this && top->isVisible())
    {
        QWidget* modal = QApplication::activeModalWidget();
        const bool blocks = modal != nullptr && modal != this && modal != top && modal->isVisible() &&
                            (modal->windowModality() == Qt::ApplicationModal ||
                             (modal->parentWidget() != nullptr && modal->parentWidget()->window() == top));
        if (blocks)
            top = modal;
        top->activateWindow();
    }
    else if (!wasActive && top != nullptr && top != this)
    {
        ReclaimActivation(top);
    }
    if (loop_ != nullptr)
        loop_->quit();
    if (ended_)
    {
        auto ended = std::move(ended_);
        ended_ = nullptr;
        ended(result);
    }
}

bool QtDialogHost::OwnFrameMargins(int& left, int& top, int& right, int& bottom) const
{
    std::uint32_t style = 0, exStyle = 0;
    return SalWindowStyleValue(dialog_.Style, style) && SalWindowStyleValue(dialog_.ExStyle, exStyle) &&
           QtDialogFrameMargins(style, exStyle, left, top, right, bottom);
}

void QtDialogHost::SetPathText(std::uint32_t id, const std::wstring& path, wchar_t separator)
{
    QtDialogControl* control = Control(id);
    if (control == nullptr)
        return;
    std::wstring text = path;
    if (!text.empty() && (text.front() <= L' ' || text.back() <= L' '))
        text = L"\"" + text + L"\"";
    const std::vector<int> widths = Text().CumulativeWidths(text);
    const int total = widths.empty() ? 0 : widths.back();
    const StaticTextFit fit = StaticTextPathEllipsis(text, widths, total, control->Rect().width(), Text().PlainWidth(L"..."), separator);
    control->SetText(text);
    if (auto* fitted = dynamic_cast<QtDialogStatic*>(control))
        fitted->SetShownText(fit.text);
}

QtDialogControl* QtDialogHost::Control(std::uint32_t id) const
{
    for (const auto& c : controls_)
        if (c->Id() == id)
            return c.get();
    return nullptr;
}

void QtDialogHost::SetFocusTo(int index, bool byButton)
{
    if (index == focus_ || index < -1 || index >= static_cast<int>(controls_.size()))
        return;
    if (!byButton)
        keptDefault_ = -1;
    else if (keptDefault_ < 0)
        keptDefault_ = DialogShownDefault(KeyControls(), active_ ? focus_ : -1, defaultId_);
    const int old = focus_;
    focus_ = index;
    if (old >= 0)
        controls_[static_cast<size_t>(old)]->FocusChanged(false);
    if (focus_ >= 0)
    {
        RevealControl(static_cast<size_t>(focus_));
        controls_[static_cast<size_t>(focus_)]->FocusChanged(true);
    }
    if (old >= 0 && old < static_cast<int>(controls_.size()))
        FocusLeft(controls_[static_cast<size_t>(old)]->Id());
    update();
}

void QtDialogHost::SetFocusToId(std::uint32_t id, bool byButton)
{
    for (size_t i = 0; i < controls_.size(); i++)
        if (controls_[i]->Id() == id)
            SetFocusTo(static_cast<int>(i), byButton);
}

bool QtDialogHost::IsShownDefault(const QtDialogControl* control) const
{
    const int shown = DialogShownDefault(KeyControls(), active_ ? focus_ : -1, defaultId_);
    if (shown >= 0 && controls_[static_cast<size_t>(shown)].get() == control)
        return true;
    return keptDefault_ >= 0 && controls_[static_cast<size_t>(keptDefault_)].get() == control;
}

namespace
{
std::function<void(std::uint32_t)>& HelpRequest()
{
    static std::function<void(std::uint32_t)> request;
    return request;
}
}

void QtDialogHost::SetHelpRequest(std::function<void(std::uint32_t helpId)> request)
{
    HelpRequest() = std::move(request);
}

void QtDialogHost::RequestHelp(std::uint32_t helpId)
{
    if (helpId != 0 && HelpRequest())
        HelpRequest()(helpId);
}

void QtDialogHost::Command(std::uint32_t id)
{
    if (id == 9)
    {
        RequestHelp(helpId_);
        return;
    }
    if (id == DialogIdOk)
    {
        if (!Validate())
            return;
        TransferFromControls();
        End(static_cast<int>(id));
    }
    else if (id == DialogIdCancel)
        End(static_cast<int>(id));
}

std::uint32_t QtDialogHost::FocusedId() const
{
    return focus_ >= 0 && static_cast<size_t>(focus_) < controls_.size() ? controls_[static_cast<size_t>(focus_)]->Id() : 0;
}

void QtDialogHost::MakeModelessWindow()
{
    modeless_ = true;
    setParent(nullptr, Qt::Window);
    setWindowModality(Qt::NonModal);
    setMinimumSize(layout_.clientWidth, layout_.clientHeight);
    setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
}

bool QtDialogHost::ReflowTo(const SalLangFont& font)
{
    QtGdiText next(QtDialogFont(font.Face,font.Size,font.Weight,font.Italic!=0));
    if(!next.IsValid()) return false;
    dialog_.Font=font;
    dialog_.HasFont=true;
    text_.Swap(next);
    base_=BaseUnitsOf(text_);
    return true;
}

void QtDialogHost::MakeResizable()
{
    resizable_ = true;
    setMinimumSize(1, 1);
    setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
}

void QtDialogHost::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if ((!modeless_ && !heightResizable_ && !resizable_) || (width() == layout_.clientWidth && height() == layout_.clientHeight))
        return;
    layout_.clientWidth = width();
    layout_.clientHeight = height();
    ClientResized();
    update();
}

void QtDialogHost::SetClientHeight(int height)
{
    SetClientSize(layout_.clientWidth, height);
}

void QtDialogHost::SetClientSize(int width, int height)
{
    layout_.clientWidth = width;
    layout_.clientHeight = height;
    setFixedSize(layout_.clientWidth, layout_.clientHeight);
    update();
}

void QtDialogHost::SetControlRect(std::uint32_t id, const QRect& rect)
{
    for (size_t i = 0; i < controls_.size() && i < layout_.controls.size(); i++)
        if (layout_.controls[i].control != nullptr && layout_.controls[i].control->Id == id)
        {
            SetControlRectAt(i,rect);
        }
    update();
}

void QtDialogHost::SetControlRectAt(size_t index,const QRect& r)
{
    layout_.controls.at(index).rect={r.x(),r.y(),r.width(),r.height()};
    controls_.at(index)->SetRect(r);
}

QtDialogControl* QtDialogHost::InsertControl(std::uint32_t afterId, SalLangControl control, std::uint32_t style, const QRect& rect,
                                             const std::function<std::unique_ptr<QtDialogControl>(const DialogControlLayout&)>& make)
{
    size_t at = controls_.size();
    for (size_t i = 0; i < layout_.controls.size(); i++)
        if (layout_.controls[i].control != nullptr && layout_.controls[i].control->Id == afterId)
            at = i + 1;
    created_.push_back(std::make_unique<SalLangControl>(std::move(control)));
    DialogControlLayout item;
    item.control = created_.back().get();
    item.style = style;
    item.rect = {rect.x(), rect.y(), rect.width(), rect.height()};
    layout_.controls.insert(layout_.controls.begin() + static_cast<std::ptrdiff_t>(at), item);
    std::unique_ptr<QtDialogControl> made = make(layout_.controls[at]);
    QtDialogControl* raw = made.get();
    controls_.insert(controls_.begin() + static_cast<std::ptrdiff_t>(at), std::move(made));
    if (focus_ >= static_cast<int>(at))
        focus_++;
    return raw;
}

void QtDialogHost::OffsetControl(std::uint32_t id, int dy)
{
    for (size_t i = 0; i < controls_.size() && i < layout_.controls.size(); i++)
        if (layout_.controls[i].control != nullptr && layout_.controls[i].control->Id == id)
        {
            layout_.controls[i].rect.y += dy;
            controls_[i]->MoveBy(dy);
        }
    update();
}

void QtDialogHost::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (framelessBorder_)
        QtApplyFramelessBorder(static_cast<std::uintptr_t>(winId()));
}

void QtDialogHost::paintEvent(QPaintEvent*)
{
    QImage client = MakePaintImage(size(), devicePixelRatioF());
    if (client.isNull())
        return;
    PaintBackground(client);
    for (size_t i = 0; i < controls_.size();)
    {
        const auto clip=ControlClip(i);
        QImage layer;
        if(clip) layer=client.copy();
        QImage& target=clip?layer:client;
        do {
            if(controls_[i]->Visible() && !PaintsControl(i,target))
                controls_[i]->Draw(target,active_ && static_cast<int>(i)==focus_);
            ++i;
        } while(i<controls_.size() && ControlClip(i)==clip);
        if(clip && !clip->isEmpty())
        {
            QPainter p(&client);
            BlitLogicalImage(p,*clip,layer,*clip);
        }
    }
    QPainter(this).drawImage(0, 0, client);
}

bool QtDialogHost::ClipsChildren() const
{
    return std::find(dialog_.Style.begin(), dialog_.Style.end(), "WS_CLIPCHILDREN") != dialog_.Style.end();
}

void QtDialogHost::PaintBackground(QImage& client) const
{
    client.fill(QColor(painter_.Colors().face.R, painter_.Colors().face.G, painter_.Colors().face.B));
}

void QtDialogHost::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_F1 && (event->modifiers() & Qt::AltModifier) == 0)
    {
        if ((event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) == 0)
            RequestHelp(helpId_);
        return;
    }
    if (focus_ >= 0 && ForwardedKey(controls_[static_cast<size_t>(focus_)]->Id(), event->key(), event->modifiers()))
        return;
    if (focus_ >= 0 && controls_[static_cast<size_t>(focus_)]->FirstKey(*event))
        return;
    const std::vector<DialogKeyControl> keys = KeyControls();
    bool shift = (event->modifiers() & Qt::ShiftModifier) != 0;
    const bool alt = (event->modifiers() & Qt::AltModifier) != 0;
    const bool ctrl = (event->modifiers() & Qt::ControlModifier) != 0;
    DialogKey key;
    bool known = true;
    switch (event->key())
    {
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
        key = DialogKey::Tab;
        shift |= event->key() == Qt::Key_Backtab;
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        key = DialogKey::Enter;
        break;
    case Qt::Key_Escape:
        key = DialogKey::Escape;
        break;
    case Qt::Key_Left:
        key = DialogKey::Left;
        break;
    case Qt::Key_Up:
        key = DialogKey::Up;
        break;
    case Qt::Key_Right:
        key = DialogKey::Right;
        break;
    case Qt::Key_Down:
        key = DialogKey::Down;
        break;
    default:
        known = false;
        key = DialogKey::Character;
        break;
    }
    const std::wstring typed = event->text().toStdWString();
    wchar_t character = 0;
    if (!known)
    {
        if (alt && event->key() >= Qt::Key_A && event->key() <= Qt::Key_Z)
            character = static_cast<wchar_t>(L'A' + (event->key() - Qt::Key_A));
        else if (alt && event->key() >= Qt::Key_0 && event->key() <= Qt::Key_9)
            character = static_cast<wchar_t>(L'0' + (event->key() - Qt::Key_0));
        else if (!typed.empty() && !ctrl && typed[0] >= 32)
            character = typed[0];
    }
    if (alt)
        cues_ = true;
    QtDialogControl* focused = focus_ >= 0 ? controls_[static_cast<size_t>(focus_)].get() : nullptr;
    if (!known && character == 0)
    {
        if (focused == nullptr || !focused->KeyPress(event->key(), event->modifiers(), typed))
            QWidget::keyPressEvent(event);
        return;
    }
    const DialogKeyAction action = DialogKeyDown(keys, focus_, defaultId_, key, shift, alt, character, Upper);
    switch (action.kind)
    {
    case DialogKeyAction::Focus:
        SetFocusTo(action.control, action.alsoClick);
        if (action.alsoClick)
            controls_[static_cast<size_t>(action.control)]->Click();
        return;
    case DialogKeyAction::Click:
        controls_[static_cast<size_t>(action.control)]->Click();
        return;
    case DialogKeyAction::Command:
        Command(action.command);
        return;
    case DialogKeyAction::None:
        break;
    }
    if (focused != nullptr && focused->KeyPress(event->key(), event->modifiers(), typed))
        return;
    QWidget::keyPressEvent(event);
}

void QtDialogHost::CheckRadio(const QtDialogControl* control)
{
    int at = -1;
    for (size_t i = 0; i < controls_.size(); i++)
        if (controls_[i].get() == control)
            at = static_cast<int>(i);
    if (at < 0)
        return;
    int first = at;
    while (first > 0 && (controls_[static_cast<size_t>(first)]->Style() & DialogStyleGroup) == 0)
        --first;
    int end = at + 1;
    while (end < static_cast<int>(controls_.size()) && (controls_[static_cast<size_t>(end)]->Style() & DialogStyleGroup) == 0)
        ++end;
    for (int i = first; i < end; i++)
        if (auto* radio = dynamic_cast<QtDialogCheck*>(controls_[static_cast<size_t>(i)].get()))
            if (radio->Radio() && radio->Automatic())
                radio->SetChecked(radio == control);
    update();
}

void QtDialogHost::keyReleaseEvent(QKeyEvent* event)
{
    if (focus_ >= 0)
    {
        if (auto* button = dynamic_cast<QtDialogPushButton*>(controls_[static_cast<size_t>(focus_)].get()))
            button->KeyRelease(event->key());
        else if (auto* check = dynamic_cast<QtDialogCheck*>(controls_[static_cast<size_t>(focus_)].get()))
            check->KeyRelease(event->key());
        else
            controls_[static_cast<size_t>(focus_)]->KeyUp(*event);
    }
    QWidget::keyReleaseEvent(event);
}

void QtDialogHost::mousePressEvent(QMouseEvent* event)
{
    const QPoint p = event->position().toPoint();
    QtDialogControl* control = ControlAt(p);
    if (control == nullptr)
        return;
    for (size_t i = 0; i < controls_.size(); i++)
        if (controls_[i].get() == control)
            captured_ = static_cast<int>(i);
    control->MousePress(p, event->button());
}

bool QtDialogHost::WheelToControl(QWheelEvent* event)
{
    const QPoint p = event->position().toPoint();
    QtDialogControl* control = ControlAt(p);
    if (control == nullptr || !control->Wheel(p, event->angleDelta()))
        return false;
    event->accept();
    return true;
}

void QtDialogHost::wheelEvent(QWheelEvent* event)
{
    if (!WheelToControl(event))
        QWidget::wheelEvent(event);
}

void QtDialogHost::mouseDoubleClickEvent(QMouseEvent* event)
{
    const QPoint p = event->position().toPoint();
    QtDialogControl* control = ControlAt(p);
    if (control == nullptr)
        return;
    for (size_t i = 0; i < controls_.size(); i++)
        if (controls_[i].get() == control)
            captured_ = static_cast<int>(i);
    control->MouseDoubleClick(p, event->button());
}

void QtDialogHost::mouseMoveEvent(QMouseEvent* event)
{
    const QPoint p = event->position().toPoint();
    if (captured_ >= 0)
    {
        controls_[static_cast<size_t>(captured_)]->MouseMove(p, event->buttons());
        return;
    }
    QtDialogControl* control = ControlAt(p);
    int index = -1;
    for (size_t i = 0; i < controls_.size(); i++)
        if (controls_[i].get() == control)
            index = static_cast<int>(i);
    if (index != hover_ && hover_ >= 0)
        controls_[static_cast<size_t>(hover_)]->MouseLeave();
    hover_ = index;
    if (control != nullptr)
        control->MouseMove(p, event->buttons());
    Qt::CursorShape shape = Qt::ArrowCursor;
    if (dynamic_cast<QtDialogLink*>(control) != nullptr)
        shape = Qt::PointingHandCursor;
    else if (auto* combo = dynamic_cast<QtDialogCombo*>(control))
        if (painter_.ComboEditRect(combo->Rect(), ScrollWidth()).contains(p))
            shape = Qt::IBeamCursor;
    if (cursor().shape() != shape)
        setCursor(shape);
}

void QtDialogHost::mouseReleaseEvent(QMouseEvent* event)
{
    const QPoint p = event->position().toPoint();
    if (captured_ >= 0)
    {
        const int index = captured_;
        captured_ = -1;
        controls_[static_cast<size_t>(index)]->MouseRelease(p, event->button());
    }
}

void QtDialogHost::leaveEvent(QEvent*)
{
    if (hover_ >= 0)
        controls_[static_cast<size_t>(hover_)]->MouseLeave();
    hover_ = -1;
}

void QtDialogHost::closeEvent(QCloseEvent* event)
{
    event->ignore();
    Command(DialogIdCancel);
}

void QtDialogHost::focusInEvent(QFocusEvent*)
{
    active_ = true;
    update();
}

void QtDialogHost::focusOutEvent(QFocusEvent*)
{
    active_ = false;
    update();
}

bool QtDialogHost::focusNextPrevChild(bool)
{
    return false;
}

QtDialogControl* QtDialogHost::ControlAt(const QPoint& p) const
{
    for(size_t i=controls_.size();i-->0;)
        if(controls_[i]->Visible() && controls_[i]->HitTest(p))
        {
            const auto clip=ControlClip(i);
            if(!clip || clip->contains(p)) return controls_[i].get();
        }
    return nullptr;
}

SalAccessibleNode QtDialogHost::AccessibleSelf() const
{
    SalAccessibleNode node;
    node.role = SalAccessibleRole::Dialog;
    node.name = windowTitle().toStdWString();
    node.rect = {0, 0, width(), height()};
    return node;
}

int QtDialogHost::AccessibleChildCount() const
{
    int count = 0;
    for (const auto& control : controls_)
        count += 1 + control->AccessibleItemCount();
    return count;
}

static bool AccessibleAt(const std::vector<std::unique_ptr<QtDialogControl>>& controls, int index, int& control, int& item)
{
    for (size_t i = 0; i < controls.size() && index >= 0; i++)
    {
        const int items = controls[i]->AccessibleItemCount();
        if (index <= items)
        {
            control = static_cast<int>(i);
            item = index - 1;
            return true;
        }
        index -= 1 + items;
    }
    return false;
}

SalAccessibleNode QtDialogHost::AccessibleChild(int flat) const
{
    int index = -1, item = -1;
    if (!AccessibleAt(controls_, flat, index, item))
        return SalAccessibleNode();
    const auto& control=controls_[static_cast<size_t>(index)];
    SalAccessibleNode node = item>=0 ? control->AccessibleItem(item) : control->Accessible(index==focus_ && (active_ || isWindow()));
    node.state.invisible |= !control->Visible();
    if(const auto clip=ControlClip(static_cast<size_t>(index)))
    {
        const auto& r=node.rect;
        const auto visible=QRect(r.left,r.top,r.right-r.left,r.bottom-r.top).intersected(*clip);
        node.state.offscreen |= visible.isEmpty();
        node.rect={visible.x(),visible.y(),visible.x()+visible.width(),visible.y()+visible.height()};
    }
    if(item>=0) return node;
    const bool picker = dynamic_cast<const QtDialogDateTime*>(controls_[static_cast<size_t>(index)].get()) != nullptr;
    if ((node.role == SalAccessibleRole::ComboBox || node.role == SalAccessibleRole::Text || picker) && index > 0)
    {
        int label = index - 1;
        while (label > 0 && dynamic_cast<const QtDialogDateTime*>(controls_[static_cast<size_t>(label)].get()) != nullptr &&
               dynamic_cast<const QtDialogDateTime*>(controls_[static_cast<size_t>(index)].get()) != nullptr)
            label--;
        node.name = controls_[static_cast<size_t>(label)]->Accessible(false).name;
    }
    if (node.role == SalAccessibleRole::HotKeyField && node.name.empty())
    {
        const QRect& field = control->Rect();
        const QtDialogControl* before = nullptr;
        for (const auto& other : controls_)
            if (const QRect& r = other->Rect(); other != control && other->Visible() && r.left() < field.left() && r.top() <= field.center().y() &&
                                                r.bottom() >= field.center().y() && r.height() <= 2 * field.height() &&
                                                (before == nullptr || r.left() > before->Rect().left()))
                before = other.get();
        if (before != nullptr)
            node.name = before->Accessible(false).name;
    }
    return node;
}

bool QtDialogHost::AccessibleDoDefaultAction(int flat)
{
    int index = -1, item = -1;
    if (!AccessibleAt(controls_, flat, index, item))
        return false;
    if(!controls_[index]->Visible() || !controls_[index]->Enabled()) return false;
    if (item >= 0)
    {
        auto* header = dynamic_cast<QtDialogToolbarHeader*>(controls_[index].get());
        if (!header)
            return false;
        RevealControl(static_cast<size_t>(index));
        return header->InvokeAccessibleItem(item);
    }
    RevealControl(static_cast<size_t>(index));
    controls_[static_cast<size_t>(index)]->Click();
    return true;
}
}
