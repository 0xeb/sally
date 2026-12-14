// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <string>

class CCopyMoveData;
class IFileSystem;

namespace sally
{
    namespace clipboard
    {
        struct ClipboardFileTransfer;
        enum class MovePreparation
        {
            Unchanged,
            Prepared,
            Invalid
        };
        MovePreparation PrepareMoveForTarget(const ClipboardFileTransfer& transfer,
                                             const std::wstring& target, IFileSystem& files,
                                             ClipboardFileTransfer& prepared);

        bool CreateCopyMoveData(const ClipboardFileTransfer& transfer,
                                CCopyMoveData** data) noexcept;
    } // namespace clipboard
} // namespace sally
