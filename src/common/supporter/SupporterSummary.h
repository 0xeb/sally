// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SupporterState.h"
#include "Supporter.rh"

namespace Sally::Supporter
{
    inline unsigned StatusTextId(Status state)
    {
        switch (state)
        {
        case Status::Active:
            return IDS_SUP_ACTIVE;
        case Status::NotYetValid:
            return IDS_SUP_FUTURE;
        case Status::Expired:
            return IDS_SUP_EXPIRED;
        case Status::Invalid:
            return IDS_SUP_INVALID;
        default:
            return IDS_SUP_FREE;
        }
    }

    template <class Text, class Wide>
    std::wstring FormatSupporterSummary(const Certificate& certificate, Text text, Wide wide)
    {
        const auto summary = text(StatusTextId(certificate.State));
        if (!certificate.Authentic())
            return summary;
        return wide(certificate.Holder) + L"\r\n" + summary + L"\r\n" +
               text(IDS_SUP_SUPPORT_STARTS) + L": " + SupporterUtcDate(certificate.ValidFrom) + L"\r\n" +
               text(IDS_SUP_END_EXCLUSIVE) + L": " + SupporterUtcDate(certificate.ValidUntil);
    }
}
