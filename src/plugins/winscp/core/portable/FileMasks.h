// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "Synchronize.h"
#include <memory>
#include <string_view>

namespace winscp {
// MaskFileName/MaskFilePart from the inherited core, operating on UTF-8 scalars.
std::string MaskFileName(std::string_view name, std::string_view mask);
// TFileMasks' include/exclude, path, directory and size policy. The adapter
// supplies the host's invariant character comparison; protocol code stays UI-free.
class FileMasks
{
public:
    using Compare = std::function<int(std::string_view, std::string_view)>;
    explicit FileMasks(std::string masks = "*", Compare = {});
    bool Matches(const TreeEntry&, std::string_view root = {}) const;
private:
    struct State;
    std::shared_ptr<const State> state_;
};
}
