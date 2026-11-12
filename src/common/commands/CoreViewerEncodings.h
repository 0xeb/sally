// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "CommandCatalog.h"
namespace sally::commands
{
struct ViewerEncodingInput
{
    unsigned Ordinal = 0;
    std::wstring Name;
    std::array<unsigned char, 256> Table{};
    bool operator==(const ViewerEncodingInput& other) const;
};
struct ViewerEncodingAction
{
    std::wstring Id, Label;
    ViewerEncodingInput Input;
};
struct ViewerEncodingSnapshot
{
    std::vector<ViewerEncodingInput> Inputs;
    std::vector<ViewerEncodingAction> Actions;
    const ViewerEncodingAction* Find(unsigned ordinal) const;
};
// CCodeTables is immutable after its first successful Init until process exit.
// Copy names/maps on main before creating viewer threads. Identities encode the
// exact semantic name/map, never their runtime menu ordinal or borrowed pointer.
std::shared_ptr<const ViewerEncodingSnapshot> MakeViewerEncodingSnapshot(const std::vector<ViewerEncodingInput>& inputs);
std::shared_ptr<CommandCatalog> AddViewerEncodingActions(const CommandCatalog& base, const ViewerEncodingSnapshot& snapshot,
    unsigned firstCommand, unsigned category);
}
