// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "command_actions.h"
#include <array>
#include <map>
#include <mutex>
#include <set>

namespace sally::filecomp
{
struct EncodingInput
{
    std::wstring Name;
    std::array<char, 256> Table{}; // Frozen SDK substitution-table byte protocol.
    bool operator==(const EncodingInput& other) const { return Name == other.Name && Table == other.Table; }
};
struct EncodingAction
{
    std::wstring Id, Context;
    EncodingInput Input;
    unsigned File = 0, Command = 0;
};
struct EncodingSnapshot
{
    std::uint64_t Generation = 0;
    std::vector<EncodingInput> Inputs;
    std::vector<std::shared_ptr<const EncodingAction>> Actions;
};
class EncodingCatalog
{
public:
    EncodingCatalog();
    std::shared_ptr<const EncodingSnapshot> Replace(const std::vector<EncodingInput>& inputs) noexcept;
    std::shared_ptr<const EncodingSnapshot> Read() const;
    std::shared_ptr<const EncodingAction> Find(const wchar_t* context, unsigned command) const;
private:
    mutable std::mutex Mutex;
    std::shared_ptr<const EncodingSnapshot> Current;
    // Historical command numbers are never reused; copied lookup identities live
    // until module unload, even when a menu replacement retires the action.
    std::map<std::wstring, std::shared_ptr<const EncodingAction>> Known;
    unsigned NextCommand = 40000;
};
EncodingCatalog& DialogEncodingCatalog();
}
