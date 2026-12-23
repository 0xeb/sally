// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <vector>

enum class DialogControlKind
{
    Static,
    PushButton,
    CheckButton,
    GroupBox,
    Input,
    Other,
};

struct DialogKeyControl
{
    uint32_t id = 0;
    uint32_t style = 0;
    DialogControlKind kind = DialogControlKind::Other;
    const wchar_t* text = nullptr;
    bool visible = true;
    bool enabled = true;
    bool wantsArrows = false;
    bool wantsChars = false;
    bool wantsTab = false;
    bool wantsAllKeys = false;
    bool wantsEnter = false;
    bool ownerDraw = false;
};

constexpr uint32_t DialogStyleTabStop = 0x00010000;
constexpr uint32_t DialogStyleGroup = 0x00020000;
constexpr uint32_t DialogStaticNoPrefix = 0x80;
constexpr uint32_t DialogIdOk = 1;
constexpr uint32_t DialogIdCancel = 2;

inline bool DialogCanFocus(const DialogKeyControl& c)
{
    return c.visible && c.enabled;
}

inline int DialogNextTabStop(const std::vector<DialogKeyControl>& controls, int current, bool previous)
{
    const int count = static_cast<int>(controls.size());
    if (count == 0)
        return -1;
    int i = current;
    for (int step = 0; step < count; step++)
    {
        if (i < 0)
            i = previous ? count - 1 : 0;
        else
            i = previous ? (i + count - 1) % count : (i + 1) % count;
        const DialogKeyControl& c = controls[static_cast<size_t>(i)];
        if ((c.style & DialogStyleTabStop) != 0 && DialogCanFocus(c))
            return i;
    }
    return -1;
}

inline int DialogFirstTabStop(const std::vector<DialogKeyControl>& controls)
{
    return DialogNextTabStop(controls, -1, false);
}

inline int DialogNextGroupItem(const std::vector<DialogKeyControl>& controls, int current, bool previous)
{
    const int count = static_cast<int>(controls.size());
    if (current < 0 || current >= count)
        return current;
    int first = current;
    while (first > 0 && (controls[static_cast<size_t>(first)].style & DialogStyleGroup) == 0)
        first--;
    int end = current + 1;
    while (end < count && (controls[static_cast<size_t>(end)].style & DialogStyleGroup) == 0)
        end++;
    const int size = end - first;
    for (int step = 1; step < size; step++)
    {
        const int offset = previous ? (current - first - step + size * 2) % size : (current - first + step) % size;
        const int i = first + offset;
        if (DialogCanFocus(controls[static_cast<size_t>(i)]))
            return i;
    }
    return current;
}

template <class Upper>
wchar_t DialogMnemonicOf(const wchar_t* text, Upper upper)
{
    if (text == nullptr)
        return 0;
    for (const wchar_t* p = text; *p != 0; p++)
    {
        if (*p != L'&')
            continue;
        if (*(p + 1) == L'&')
        {
            p++;
            continue;
        }
        return *(p + 1) == 0 ? 0 : upper(*(p + 1));
    }
    return 0;
}

enum class DialogKey
{
    Tab,
    Enter,
    Escape,
    Left,
    Up,
    Right,
    Down,
    Character,
};

struct DialogKeyAction
{
    enum Kind
    {
        None,
        Focus,
        Click,
        Command,
    };
    Kind kind = None;
    int control = -1;
    uint32_t command = 0;
    bool alsoClick = false;
};

inline uint32_t DialogDefaultId(const std::vector<DialogKeyControl>& controls)
{
    for (const DialogKeyControl& c : controls)
        if (c.kind == DialogControlKind::PushButton && (c.style & 0xF) == 1)
            return c.id;
    return 0;
}

inline int DialogShownDefault(const std::vector<DialogKeyControl>& controls, int focus, uint32_t defaultId)
{
    if (focus >= 0 && focus < static_cast<int>(controls.size()) &&
        controls[static_cast<size_t>(focus)].kind == DialogControlKind::PushButton && !controls[static_cast<size_t>(focus)].ownerDraw)
        return focus;
    for (size_t i = 0; i < controls.size(); i++)
        if (controls[i].kind == DialogControlKind::PushButton && controls[i].id == defaultId)
            return static_cast<int>(i);
    return -1;
}

template <class Upper>
DialogKeyAction DialogKeyDown(const std::vector<DialogKeyControl>& controls, int focus, uint32_t defaultId,
                              DialogKey key, bool shift, bool alt, wchar_t character, Upper upper)
{
    DialogKeyAction action;
    const int count = static_cast<int>(controls.size());
    const DialogKeyControl* focused = focus >= 0 && focus < count ? &controls[static_cast<size_t>(focus)] : nullptr;
    if (focused != nullptr && (focused->wantsAllKeys || (focused->wantsEnter && key == DialogKey::Enter)))
        return action;
    switch (key)
    {
    case DialogKey::Tab:
        if (focused != nullptr && focused->wantsTab)
            return action;
        action.control = DialogNextTabStop(controls, focus, shift);
        if (action.control >= 0)
            action.kind = DialogKeyAction::Focus;
        return action;
    case DialogKey::Enter:
        action.kind = DialogKeyAction::Command;
        if (focused != nullptr && focused->kind == DialogControlKind::PushButton)
        {
            action.command = focused->id;
            action.control = focus;
            return action;
        }
        if (defaultId != 0)
        {
            for (int i = 0; i < count; i++)
            {
                if (controls[static_cast<size_t>(i)].id != defaultId)
                    continue;
                if (!controls[static_cast<size_t>(i)].enabled)
                    return DialogKeyAction{};
                action.control = i;
                break;
            }
            action.command = defaultId;
            return action;
        }
        action.command = DialogIdOk;
        return action;
    case DialogKey::Escape:
        action.kind = DialogKeyAction::Command;
        action.command = DialogIdCancel;
        return action;
    case DialogKey::Left:
    case DialogKey::Up:
    case DialogKey::Right:
    case DialogKey::Down:
    {
        if (focused == nullptr || focused->wantsArrows)
            return action;
        const int next = DialogNextGroupItem(controls, focus, key == DialogKey::Left || key == DialogKey::Up);
        if (next != focus)
        {
            action.kind = DialogKeyAction::Focus;
            action.control = next;
            const DialogKeyControl& reached = controls[static_cast<size_t>(next)];
            action.alsoClick = reached.kind == DialogControlKind::CheckButton && (reached.style & 0xF) == 0x9;
        }
        return action;
    }
    case DialogKey::Character:
    {
        if (!alt && focused != nullptr && focused->wantsChars)
            return action;
        const wchar_t wanted = upper(character);
        if (wanted == 0 || count == 0)
            return action;
        for (int step = 1; step <= count; step++)
        {
            const int i = ((focus < 0 ? -1 : focus) + step) % count;
            const DialogKeyControl& c = controls[static_cast<size_t>(i)];
            if (!DialogCanFocus(c))
                continue;
            const bool isStatic = c.kind == DialogControlKind::Static || c.kind == DialogControlKind::GroupBox;
            if (!isStatic && c.kind != DialogControlKind::PushButton && c.kind != DialogControlKind::CheckButton)
                continue;
            if (c.kind == DialogControlKind::Static && (c.style & DialogStaticNoPrefix) != 0)
                continue;
            if (DialogMnemonicOf(c.text, upper) != wanted)
                continue;
            if (isStatic)
            {
                action.control = DialogNextTabStop(controls, i, false);
                if (action.control >= 0)
                    action.kind = DialogKeyAction::Focus;
            }
            else
            {
                action.kind = DialogKeyAction::Focus;
                action.control = i;
                action.alsoClick = true;
            }
            return action;
        }
        return action;
    }
    }
    return action;
}
