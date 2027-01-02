// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <string>
#include <string_view>

namespace winscp {
class TextConverter
{
public:
    TextConverter(std::string sourceEol, std::string destinationEol,
                  bool removeBom = false, bool removeCtrlZ = false);
    std::string Feed(std::string_view);
    std::string Finish();
private:
    std::string Process(bool final);
    std::string source_, destination_, pending_;
    bool removeBom_, removeCtrlZ_, prefixDone_ = false, finished_ = false;
};
}
