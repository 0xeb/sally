// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "source_navigation.h"

namespace pictview
{

class SourceSelectionState
{
public:
    void Refresh(const ViewerSourceNavigation& source);

    bool Toggle(const ViewerSourceNavigation& source, bool& sourceBusy);

    void Clear() { m_selected = false; }

    bool Selected() const { return m_selected; }

private:
    bool m_selected = false;
};

}
