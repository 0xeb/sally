// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "../../lang/lang.rh"

namespace sally::tabs
{
    inline constexpr int DestinationChoices[] = {0, 2, 3, 4, 1};
    inline constexpr int DestinationLabels[] = {IDS_DESTINATION_RECENT, IDS_DESTINATION_NEAREST,
                                                IDS_DESTINATION_SUCCESS, IDS_DESTINATION_FIXED, IDS_DESTINATION_ASK};
    inline constexpr int DestinationNotes[] = {IDS_DESTINATION_NOTE_RECENT, IDS_DESTINATION_NOTE_ASK,
                                               IDS_DESTINATION_NOTE_NEAREST, IDS_DESTINATION_NOTE_SUCCESS, IDS_DESTINATION_NOTE_FIXED};
}
