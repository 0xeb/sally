// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ui/MainFramePalette.h"

#include <algorithm>
#include <cstdint>
#include <functional>

constexpr int ToolTipPaddingX = 3;
constexpr int ToolTipPaddingY = 2;
constexpr int ToolTipTextX = 2;
constexpr int ToolTipTextY = 1;

struct ToolTipRect
{
    int left = 0, top = 0, right = 0, bottom = 0;
};

inline void ToolTipWindowSize(int textWidth, int textHeight, int& width, int& height)
{
    width = textWidth + 2 * ToolTipPaddingX;
    height = textHeight + 2 * ToolTipPaddingY;
}

inline void ToolTipPlace(int pointerX, int pointerY, int cursorHeight, int width, int height, const ToolTipRect& screen,
                         int& x, int& y)
{
    x = pointerX;
    y = pointerY + cursorHeight;
    if (x + width > screen.right)
        x = screen.right - width;
    if (y + height > screen.bottom)
        y = pointerY - height;
    if (x < screen.left)
        x = 0;
    if (y < screen.top)
        y = 0;
}

constexpr SalRgb ToolTipDarkBackground = {43, 43, 43};
constexpr SalRgb ToolTipDarkText = {245, 245, 245};

constexpr int ToolTipShowDelay(int doubleClickTime)
{
    return doubleClickTime;
}
constexpr int ToolTipReshowDelay(int doubleClickTime)
{
    return doubleClickTime * 10 / 100;
}
constexpr int ToolTipKillDelay = 300;

class ToolTipModel
{
public:
    struct Host
    {
        std::function<void(int& x, int& y)> cursor;
        std::function<bool(std::uintptr_t owner)> ownerUnderCursor;
        std::function<bool(std::uintptr_t owner)> ownerActive;
        std::function<bool(std::uintptr_t owner, unsigned id, int x, int y, int& textLength)> show;
        std::function<void()> hide;
        std::function<bool()> shown;
        std::function<void(int ms)> setTimer;
        std::function<void()> killTimer;
        std::function<int()> doubleClickTime;
    };

    explicit ToolTipModel(Host host) : host_(std::move(host)) {}

    bool Open() const { return waiting_ == Waiting::Close; }
    std::uintptr_t Owner() const { return owner_; }
    unsigned Id() const { return id_; }
    void Reset()
    {
        owner_ = 0;
        id_ = 0;
    }
    void Cancel() { waiting_ = Waiting::None; }
    void SuppressAt(int x, int y)
    {
        lastX_ = x;
        lastY_ = y;
    }
    int LastX() const { return lastX_; }
    int LastY() const { return lastY_; }

    void SetCurrent(std::uintptr_t owner, unsigned id, int messageX, int messageY, int showDelay = 0)
    {
        int cx = 0, cy = 0;
        host_.cursor(cx, cy);
        const bool sameCursor = cx == lastX_ && cy == lastY_;
        lastX_ = cx;
        lastY_ = cy;
        if (owner != 0 && showDelay >= 0 && sameCursor)
            return;
        const std::uintptr_t oldOwner = owner_;
        owner_ = owner;
        const unsigned oldId = id_;
        id_ = id;
        if (owner_ == 0)
        {
            if (waiting_ != Waiting::None)
            {
                waiting_ = Waiting::None;
                host_.killTimer();
                HideWindow();
            }
            return;
        }
        if (oldOwner != owner_ && waiting_ != Waiting::None)
        {
            waiting_ = Waiting::None;
            host_.killTimer();
            HideWindow();
        }
        if (host_.shown() || waiting_ == Waiting::Kill)
        {
            if (owner_ == oldOwner && id_ == oldId)
                return;
            if (ShowWindow(messageX, messageY))
                StartClose();
            else if (waiting_ != Waiting::Kill)
            {
                waiting_ = Waiting::Kill;
                host_.setTimer(ToolTipKillDelay);
            }
            return;
        }
        if (owner_ == oldOwner && id_ == oldId && waiting_ == Waiting::None)
            return;
        if (showDelay >= 0)
        {
            waiting_ = Waiting::Open;
            host_.setTimer(showDelay == 0 ? ToolTipShowDelay(host_.doubleClickTime()) : showDelay);
        }
    }

    void OnTimer()
    {
        if (waiting_ != Waiting::Close)
            host_.killTimer();
        switch (waiting_)
        {
        case Waiting::None:
            break;
        case Waiting::Open:
        {
            waiting_ = Waiting::None;
            if (host_.ownerUnderCursor(owner_))
            {
                if (host_.ownerActive(owner_))
                {
                    int x = 0, y = 0;
                    host_.cursor(x, y);
                    if (ShowWindow(x, y))
                        StartClose();
                    else
                    {
                        waiting_ = Waiting::Kill;
                        host_.setTimer(ToolTipKillDelay);
                    }
                }
            }
            else
            {
                owner_ = 0;
                id_ = 0;
            }
            break;
        }
        case Waiting::Close:
        {
            if (hideCount_ == 0)
                hideCountMax_ = (std::max)(100, textLength_ * 10 / 4);
            const bool away = !host_.ownerUnderCursor(owner_);
            if (away || hideCount_ == hideCountMax_)
            {
                HideWindow();
                if (away)
                {
                    waiting_ = Waiting::None;
                    host_.killTimer();
                    if (!host_.ownerUnderCursor(owner_))
                    {
                        owner_ = 0;
                        id_ = 0;
                    }
                }
            }
            else
                hideCount_++;
            break;
        }
        case Waiting::Kill:
            waiting_ = Waiting::None;
            break;
        }
    }

private:
    enum class Waiting
    {
        None,
        Open,
        Close,
        Kill,
    };

    bool ShowWindow(int x, int y)
    {
        int length = 0;
        if (!host_.show(owner_, id_, x, y, length))
            return false;
        textLength_ = length;
        return true;
    }
    void HideWindow()
    {
        host_.hide();
    }
    void StartClose()
    {
        waiting_ = Waiting::Close;
        host_.setTimer(ToolTipReshowDelay(host_.doubleClickTime()));
        hideCount_ = 0;
    }

    Host host_;
    std::uintptr_t owner_ = 0;
    unsigned id_ = 0xFFFFFFFF;
    int lastX_ = -1, lastY_ = -1;
    Waiting waiting_ = Waiting::None;
    int textLength_ = 0;
    int hideCount_ = 0, hideCountMax_ = 0;
};
