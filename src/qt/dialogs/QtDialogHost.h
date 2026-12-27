// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/lang/LanguageCatalog.h"
#include "common/ui/AccessibleSpec.h"
#include "common/ui/DialogKeys.h"
#include "common/ui/DialogLayout.h"
#include "../controls/QtControlPainter.h"
#include "../platform/QtGdiText.h"

#include <QImage>
#include <QWidget>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class QEventLoop;

namespace sally::qt
{
class QtDialogHost;

class QtDialogControl
{
public:
    QtDialogControl(QtDialogHost& host, const DialogControlLayout& item);
    virtual ~QtDialogControl() = default;

    std::uint32_t Id() const { return id_; }
    std::uint32_t Style() const { return style_; }
    const QRect& Rect() const { return rect_; }
    bool Visible() const { return (style_ & 0x10000000) != 0; }
    bool Enabled() const { return (style_ & 0x08000000) == 0; }
    void SetEnabled(bool enabled);
    void SetVisible(bool visible);
    void MoveBy(int dy) { rect_.translate(0, dy); }
    void SetRect(const QRect& rect) { rect_ = rect; }
    void SetStyle(std::uint32_t style) { style_ = style; }
    bool Nested() const { return nested_; }
    void SetNested(bool nested) { nested_ = nested; }
    void SetDirectAncestor(uint32_t id) { nested_=true; directAncestor_=id; }
    std::optional<uint32_t> DirectAncestor() const { return directAncestor_; }
    void SetSkin(std::function<void(QImage& client, bool focused)> skin) { skin_ = std::move(skin); }
    void Draw(QImage& client, bool focused) const
    {
        if (skin_)
            skin_(client, focused);
        else
            Paint(client, focused);
    }

    virtual std::wstring Text() const { return text_; }
    const std::wstring& Label() const { return text_; }
    virtual void SetText(const std::wstring& text);

    virtual void Paint(QImage& client, bool focused) const = 0;
    virtual void KeyWishes(DialogKeyControl& key) const { (void)key; }
    virtual bool KeyPress(int key, Qt::KeyboardModifiers modifiers, const std::wstring& text)
    {
        (void)key;
        (void)modifiers;
        (void)text;
        return false;
    }
    virtual bool FirstKey(const QKeyEvent& event) { (void)event; return false; }
    virtual void KeyUp(const QKeyEvent& event) { (void)event; }
    virtual void MousePress(const QPoint& p, Qt::MouseButton button) { (void)p, (void)button; }
    virtual void MouseDoubleClick(const QPoint& p, Qt::MouseButton button) { MousePress(p, button); }
    virtual void MouseMove(const QPoint& p, Qt::MouseButtons buttons) { (void)p, (void)buttons; }
    virtual void MouseRelease(const QPoint& p, Qt::MouseButton button) { (void)p, (void)button; }
    virtual void MouseLeave() {}
    virtual bool Wheel(const QPoint& p, const QPoint& angleDelta) { (void)p, (void)angleDelta; return false; }
    virtual void FocusChanged(bool focused) { (void)focused; }
    virtual void Click() {}
    virtual bool HitTest(const QPoint& p) const { return rect_.contains(p); }
    virtual SalAccessibleNode Accessible(bool focused) const;
    virtual int AccessibleItemCount() const { return 0; }
    virtual SalAccessibleNode AccessibleItem(int index) const
    {
        (void)index;
        return SalAccessibleNode();
    }

    virtual void SetOwnFont(const QtGdiText* text) { ownFont_ = text; }

protected:
    const QtGdiText& TextFont() const;
    void PaintPushButton(QImage& client, bool focused, QtButtonLook look) const;
    const QtGdiText* ownFont_ = nullptr;
    QtDialogHost& host_;
    const SalLangControl& control_;
    std::uint32_t id_ = 0;
    std::uint32_t style_ = 0;
    QRect rect_;
    std::function<void(QImage&, bool)> skin_;
    std::wstring text_;
    bool nested_ = false;
    std::optional<uint32_t> directAncestor_;
};

class QtDialogHost : public QWidget, public SalAccessibleProvider
{
public:
    static constexpr const char* BlocksOnlyOwner = "salBlocksOnlyOwner";
    QtDialogHost(const SalLangDialog& dialog, const QtControlPainter& painter, QWidget* owner,
                 const std::function<void(DialogLayout&, const QtGdiText&, const DialogBaseUnits&)>& adjust = {},
                 std::unique_ptr<QtControlPainter> ownedPainter = {});
    ~QtDialogHost() override;

    int Execute();
    std::function<bool()> giveActivation;
    void Open(std::function<void(int)> ended);
    static void SetHelpRequest(std::function<void(std::uint32_t helpId)> request);
    static void RequestHelp(std::uint32_t helpId);
    void SetHelpId(std::uint32_t id) { helpId_ = id; }
    void End(int result);
    static void ReleaseRunningOwned(QWidget* owner);
    bool Running() const { return loop_ != nullptr; }
    virtual void OwnerGoing() { End(2  ); }

    QtDialogControl* Control(std::uint32_t id) const;
    QtDialogControl* ControlAtIndex(size_t index) const { return index < controls_.size() ? controls_[index].get() : nullptr; }
    size_t ControlCount() const { return controls_.size(); }
    int FocusIndex() const { return focus_; }
    bool TabWraps(bool previous) const;
    void FocusEdge(bool last);
    std::uint32_t FocusedId() const;
    bool HasKeyboard() const { return active_; }
    void StartWithoutKeyboard() { active_ = false; }
    const DialogLayout& Layout() const { return layout_; }
    void SetFocusTo(int index, bool byButton = false);
    void SetFocusToId(std::uint32_t id, bool byButton = false);
    void KeepOwnFocus() { ownFocus_ = true; }
    void CheckRadio(const QtDialogControl* control);
    bool IsShownDefault(const QtDialogControl* control) const;

    const QtControlPainter& Painter() const { return painter_; }
    const QtGdiText& Text() const { return text_; }
    const DialogBaseUnits& BaseUnits() const { return base_; }
    int ScrollWidth() const { return 17; }
    bool ClipsChildren() const;
    int CaptionButtonHeight() const { return 25; }
    bool KeyboardCues() const { return cues_; }
    void Repaint() { update(); }

    virtual void Command(std::uint32_t id);
    virtual void Clicked(std::uint32_t id) { (void)id; }
    virtual void EditUpdated(std::uint32_t id) { (void)id; }
    virtual void FocusLeft(std::uint32_t id) { (void)id; }
    virtual bool ForwardedKey(std::uint32_t id, int key, Qt::KeyboardModifiers modifiers)
    {
        (void)id, (void)key, (void)modifiers;
        return false;
    }

    virtual void PaintBackground(QImage& client) const;
    virtual bool PaintsControl(size_t index, QImage& client)
    {
        (void)index, (void)client;
        return false;
    }
    virtual bool DarkGroupBoxes() const { return false; }

    virtual bool ThemedTabPage() const { return false; }
    virtual bool ButtonBrush(SalRgb& color) const
    {
        (void)color;
        return false;
    }
    virtual bool StaticOnWindow(std::uint32_t id) const
    {
        (void)id;
        return false;
    }
    virtual bool StaticTextColor(std::uint32_t id, SalRgb& color) const
    {
        (void)id, (void)color;
        return false;
    }

    SalAccessibleNode AccessibleSelf() const override;
    int AccessibleChildCount() const override;
    SalAccessibleNode AccessibleChild(int index) const override;
    bool AccessibleDoDefaultAction(int index) override;

protected:
    void SetPathText(std::uint32_t id, const std::wstring& path, wchar_t separator);
    void MakeModelessWindow();
    void MakeResizable();
    void SetDefaultButton(std::uint32_t id)
    {
        defaultId_ = id;
        keptDefault_ = -1;
        Repaint();
    }
    bool ReflowTo(const SalLangFont& font);
    virtual void PlaceOnScreen(const QRect& work, const QRect& owner, const QMargins& frame, bool nativeFrame);
    virtual void ClientResized() {}
    virtual std::optional<QRect> ControlClip(size_t) const { return {}; }
    virtual void RevealControl(size_t) {}
    int ClientWidth() const { return layout_.clientWidth; }
    int ClientHeight() const { return layout_.clientHeight; }
    void SetClientHeight(int height);
    void SetClientSize(int width, int height);
    void OffsetControl(std::uint32_t id, int dy);
    void SetControlRect(std::uint32_t id, const QRect& rect);
    void SetControlRectAt(size_t index, const QRect& rect);
    QtDialogControl* InsertControl(std::uint32_t afterId, SalLangControl control, std::uint32_t style, const QRect& rect,
                                   const std::function<std::unique_ptr<QtDialogControl>(const DialogControlLayout&)>& make);
    struct InsertedControls
    {
        size_t first = 0, count = 0;
    };
    InsertedControls InsertTemplate(std::uint32_t afterId, const SalLangDialog& page, const QPoint& origin);
    InsertedControls InsertTemplateAt(size_t at, const SalLangDialog& page, const QPoint& origin);
    void RemoveControls(size_t first, size_t count);
    void MakeHeightResizable(int minHeight);
    template <class T> T* ReplaceControl(std::uint32_t id)
    {
        for (size_t i = 0; i < controls_.size() && i < layout_.controls.size(); i++)
            if (controls_[i]->Id() == id)
            {
                controls_[i] = std::make_unique<T>(*this, layout_.controls[i]);
                return static_cast<T*>(controls_[i].get());
            }
        return nullptr;
    }
    QtDialogControl* ReplaceControl(std::uint32_t id,
                                    const std::function<std::unique_ptr<QtDialogControl>(const DialogControlLayout&)>& make)
    {
        for (size_t i = 0; i < controls_.size() && i < layout_.controls.size(); i++)
            if (controls_[i]->Id() == id)
            {
                controls_[i] = make(layout_.controls[i]);
                return controls_[i].get();
            }
        return nullptr;
    }
    bool OwnFrameMargins(int& left, int& top, int& right, int& bottom) const;

    virtual bool Validate() { return true; }
    virtual void TransferFromControls() {}

    bool centreOnWorkArea_ = false;

    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    bool WheelToControl(QWheelEvent* event);
    void leaveEvent(QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    bool focusNextPrevChild(bool next) override;

private:
    std::vector<DialogKeyControl> KeyControls() const;
    std::unique_ptr<QtDialogControl> MakeControl(const DialogControlLayout& item);
    void Place();
    QtDialogControl* ControlAt(const QPoint& p) const;

    SalLangDialog dialog_;
    std::uint32_t helpId_ = 0;
    std::unique_ptr<QtControlPainter> ownedPainter_;
    const QtControlPainter& painter_;
    QWidget* owner_ = nullptr;
    QtGdiText text_;
    DialogBaseUnits base_;
    DialogLayout layout_;
    std::vector<std::unique_ptr<QtDialogControl>> controls_;
    std::vector<std::unique_ptr<SalLangControl>> created_;
    std::uint32_t defaultId_ = 0;
    bool modeless_ = false;
    bool heightResizable_ = false;
    bool resizable_ = false;
    bool framelessBorder_ = false;
    std::vector<std::unique_ptr<DialogLayout>> pageLayouts_;
    int focus_ = -1;
    int keptDefault_ = -1;
    bool ownFocus_ = false;
    int captured_ = -1;
    int hover_ = -1;
    bool cues_ = true;
    bool active_ = true;
    int result_ = 0;
    QEventLoop* loop_ = nullptr;
    std::function<void(int)> ended_;
};
}
