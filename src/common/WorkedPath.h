// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

class WorkedPathMark
{
public:
    void Mark() { marked_ = true; }
    void Forget() { marked_ = false; }
    bool Marked() const { return marked_; }
    bool Leave(bool newPathIsTheSame = false)
    {
        const bool record = marked_;
        if (!newPathIsTheSame)
            marked_ = false;
        return record;
    }

private:
    bool marked_ = false;
};

class WorkedPathRecording
{
public:
    void Open() { open_ = true; }
    bool IsOpen() const { return open_; }

    class Pause
    {
    public:
        explicit Pause(WorkedPathRecording& recording, bool pause = true) : recording_(recording), was_(recording.open_), paused_(pause)
        {
            if (paused_)
                recording_.open_ = false;
        }
        ~Pause() { End(); }
        void End()
        {
            if (paused_)
                recording_.open_ = was_;
            paused_ = false;
        }
        Pause(const Pause&) = delete;
        Pause& operator=(const Pause&) = delete;

    private:
        WorkedPathRecording& recording_;
        bool was_;
        bool paused_;
    };

private:
    bool open_ = false;
};
