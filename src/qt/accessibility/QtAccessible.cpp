// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtAccessible.h"

#include "common/ui/AccessibleSpec.h"
#include "common/ui/NameDisplayText.h"

#include <QAccessible>
#include <QAccessibleWidget>
#include <QPointer>
#include <QString>
#include <QWidget>

#include <map>

namespace sally::qt
{
namespace
{
QString Text(const std::wstring& text)
{
    return QString::fromStdWString(NameEscapedBytesReplaced(text));
}

QRect Global(const QWidget* widget, const SalAccessibleRect& r)
{
    return QRect(widget->mapToGlobal(QPoint(r.left, r.top)), QSize(r.right - r.left, r.bottom - r.top));
}

QString NodeText(const SalAccessibleNode& node, QAccessible::Text kind)
{
    switch (kind)
    {
    case QAccessible::Name:
        return Text(node.name);
    case QAccessible::Value:
        return Text(node.value);
    case QAccessible::Accelerator:
        return Text(node.keyboardShortcut);
    case QAccessible::Description:
        return Text(node.description);
    default:
        return QString();
    }
}

void AddState(const SalAccessibleNode& node, QAccessible::State& state)
{
    state.hotTracked = node.state.hotTracked;
    state.pressed = node.state.pressed;
    state.focused = node.state.focused;
    state.selected = node.state.selected;
    state.disabled = node.state.unavailable;
    state.checkable = node.state.checked;
    state.checked = node.state.checked;
    state.defaultButton = node.state.defaultButton;
    state.focusable = node.state.focusable;
    state.checkStateMixed = node.state.mixed;
    state.invisible = state.invisible || node.state.invisible;
    state.offscreen = state.offscreen || node.state.offscreen;
    state.expandable = node.state.expandable;
    state.expanded = node.state.expandable && node.state.expanded;
    state.collapsed = node.state.expandable && !node.state.expanded;
}

class QtAccessibleSimpleChild final : public QAccessibleInterface, public QAccessibleActionInterface,
                                      public QAccessibleTextInterface
{
public:
    QtAccessibleSimpleChild(QWidget* widget, int index)
        : widget_(widget), index_(index)
    {
    }

    bool isValid() const override
    {
        return !widget_.isNull() && Provider() != nullptr && index_ < Provider()->AccessibleChildCount();
    }
    QObject* object() const override
    {
        return nullptr;
    }
    QWindow* window() const override
    {
        return widget_ ? widget_->window()->windowHandle() : nullptr;
    }
    QAccessibleInterface* parent() const override
    {
        return widget_ ? QAccessible::queryAccessibleInterface(widget_.data()) : nullptr;
    }
    QAccessibleInterface* child(int) const override
    {
        return nullptr;
    }
    int childCount() const override
    {
        return 0;
    }
    int indexOfChild(const QAccessibleInterface*) const override
    {
        return -1;
    }
    QAccessibleInterface* childAt(int, int) const override
    {
        return nullptr;
    }
    QString text(QAccessible::Text kind) const override
    {
        return isValid() ? NodeText(Node(), kind) : QString();
    }
    void setText(QAccessible::Text, const QString&) override
    {
    }
    QRect rect() const override
    {
        return isValid() ? Global(widget_, Node().rect) : QRect();
    }
    QAccessible::Role role() const override
    {
        return isValid() ? static_cast<QAccessible::Role>(Node().role) : QAccessible::NoRole;
    }
    QAccessible::State state() const override
    {
        QAccessible::State state;
        if (isValid())
            AddState(Node(), state);
        return state;
    }
    void* interface_cast(QAccessible::InterfaceType type) override
    {
        if (type == QAccessible::ActionInterface)
            return static_cast<QAccessibleActionInterface*>(this);
        Caret caret;
        if (type == QAccessible::TextInterface && Read(caret))
            return static_cast<QAccessibleTextInterface*>(this);
        return nullptr;
    }

    void selection(int, int* startOffset, int* endOffset) const override
    {
        *startOffset = *endOffset = 0;
    }
    int selectionCount() const override
    {
        return 0;
    }
    void addSelection(int, int) override
    {
    }
    void removeSelection(int) override
    {
    }
    void setSelection(int, int, int) override
    {
    }
    int cursorPosition() const override
    {
        Caret caret;
        return Read(caret) ? caret.offset : 0;
    }
    void setCursorPosition(int) override
    {
    }
    QString text(int startOffset, int endOffset) const override
    {
        Caret caret;
        if (!Read(caret))
            return QString();
        return caret.text.mid(startOffset, endOffset - startOffset);
    }
    int characterCount() const override
    {
        Caret caret;
        return Read(caret) ? static_cast<int>(caret.text.size()) : 0;
    }
    QRect characterRect(int offset) const override
    {
        Caret caret;
        if (!Read(caret) || offset != caret.offset)
            return QRect();
        return Global(widget_, caret.rect);
    }
    int offsetAtPoint(const QPoint&) const override
    {
        return -1;
    }
    void scrollToSubstring(int, int) override
    {
    }
    QString attributes(int offset, int* startOffset, int* endOffset) const override
    {
        *startOffset = *endOffset = offset;
        return QString();
    }

    QStringList actionNames() const override
    {
        if (!isValid() || Node().defaultAction.empty())
            return QStringList();
        return QStringList{QAccessibleActionInterface::pressAction()};
    }
    QString localizedActionDescription(const QString&) const override
    {
        return isValid() ? Text(Node().defaultAction) : QString();
    }
    void doAction(const QString& action) override
    {
        if (isValid() && action == QAccessibleActionInterface::pressAction())
            Provider()->AccessibleDoDefaultAction(index_);
    }
    QStringList keyBindingsForAction(const QString&) const override
    {
        return isValid() && !Node().keyboardShortcut.empty() ? QStringList{Text(Node().keyboardShortcut)}
                                                             : QStringList();
    }

private:
    SalAccessibleProvider* Provider() const
    {
        return dynamic_cast<SalAccessibleProvider*>(widget_.data());
    }
    SalAccessibleNode Node() const
    {
        return Provider()->AccessibleChild(index_);
    }
    struct Caret
    {
        QString text;
        int offset = 0;
        SalAccessibleRect rect;
    };
    bool Read(Caret& caret) const
    {
        std::wstring text;
        if (!isValid() || !Provider()->AccessibleTextCaret(index_, text, caret.offset, caret.rect))
            return false;
        caret.text = Text(text);
        return true;
    }

    QPointer<QWidget> widget_;
    int index_;
};

class QtAccessibleProviderWidget final : public QAccessibleWidget
{
public:
    QtAccessibleProviderWidget(QWidget* widget, SalAccessibleProvider* provider)
        : QAccessibleWidget(widget, static_cast<QAccessible::Role>(provider->AccessibleSelf().role)),
          provider_(provider)
    {
    }

    ~QtAccessibleProviderWidget() override
    {
        for (const auto& child : children_)
            QAccessible::deleteAccessibleInterface(child.second);
    }

    QString text(QAccessible::Text kind) const override
    {
        const QString own = NodeText(provider_->AccessibleSelf(), kind);
        if (own.isEmpty() && kind == QAccessible::Name && widget()->windowType() == Qt::Popup)
            return own;
        return own.isEmpty() ? QAccessibleWidget::text(kind) : own;
    }
    QRect rect() const override
    {
        return Global(widget(), provider_->AccessibleSelf().rect);
    }
    QAccessible::Role role() const override
    {
        return static_cast<QAccessible::Role>(provider_->AccessibleSelf().role);
    }
    QAccessible::State state() const override
    {
        QAccessible::State state = QAccessibleWidget::state();
        AddState(provider_->AccessibleSelf(), state);
        return state;
    }
    int childCount() const override
    {
        return QAccessibleWidget::childCount() + provider_->AccessibleChildCount();
    }
    QAccessibleInterface* child(int index) const override
    {
        const int widgets = QAccessibleWidget::childCount();
        if (index < widgets)
            return QAccessibleWidget::child(index);
        const int simple = index - widgets;
        if (simple < 0 || simple >= provider_->AccessibleChildCount())
            return nullptr;
        auto found = children_.find(simple);
        if (found == children_.end())
        {
            const QAccessible::Id id = QAccessible::registerAccessibleInterface(
                new QtAccessibleSimpleChild(widget(), simple));
            found = children_.emplace(simple, id).first;
        }
        return QAccessible::accessibleInterface(found->second);
    }
    int indexOfChild(const QAccessibleInterface* child) const override
    {
        for (const auto& entry : children_)
        {
            if (QAccessible::accessibleInterface(entry.second) == child)
                return QAccessibleWidget::childCount() + entry.first;
        }
        return QAccessibleWidget::indexOfChild(child);
    }

private:
    SalAccessibleProvider* provider_;
    mutable std::map<int, QAccessible::Id> children_;
};

QAccessibleInterface* Factory(const QString&, QObject* object)
{
    if (object == nullptr || !object->isWidgetType())
        return nullptr;
    auto* provider = dynamic_cast<SalAccessibleProvider*>(object);
    return provider != nullptr ? new QtAccessibleProviderWidget(static_cast<QWidget*>(object), provider) : nullptr;
}
}

void InstallQtAccessibility()
{
    QAccessible::installFactory(&Factory);
}

void NotifyAccessibleTextCaret(QWidget* provider, int child, int offset)
{
    if (provider == nullptr || !QAccessible::isActive())
        return;
    auto* source = dynamic_cast<SalAccessibleProvider*>(provider);
    QAccessibleInterface* self = QAccessible::queryAccessibleInterface(provider);
    if (source == nullptr || self == nullptr)
        return;
    QAccessibleInterface* row = self->child(self->childCount() - source->AccessibleChildCount() + child);
    if (row == nullptr)
        return;
    QAccessibleTextCursorEvent event(row, offset);
    QAccessible::updateAccessibility(&event);
}
}
