// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

namespace Sally::Update
{
class ReleaseNotesChoice
{
    bool LatestAvailable = false;
    bool Installed = true;

public:
    void BeginCheck()
    {
        LatestAvailable = false;
        Installed = true;
    }
    void CompleteCheck(bool newer)
    {
        LatestAvailable = newer;
        Installed = !newer;
    }
    void SelectInstalled(bool installed) { Installed = installed || !LatestAvailable; }
    bool IsInstalled() const { return Installed; }
    bool CanSelectLatest() const { return LatestAvailable; }
};
}
