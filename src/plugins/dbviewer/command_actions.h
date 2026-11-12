// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <cstddef>
#include <cstdint>

namespace sally::dbviewer
{
struct ActionDefinition
{
    const wchar_t* Id;
    std::uint64_t Adapter;
    unsigned Command;
    unsigned Label;
    unsigned Enabler;
    unsigned MenuLabel = 0;
};
const ActionDefinition* ActionForCommand(unsigned command);
const ActionDefinition* ActionForAdapter(std::uint64_t adapter);
const ActionDefinition* ActionDefinitions(std::size_t& count);
const ActionDefinition* DialogActionForCommand(const wchar_t* context, unsigned command);
const ActionDefinition* DialogActionForAdapter(const wchar_t* context, std::uint64_t adapter);
}
