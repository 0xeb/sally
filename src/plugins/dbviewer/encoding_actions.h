// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "../shared/spl_actions.h"
namespace sally::dbviewer
{
struct EncodingInput
{
    std::wstring Name;
    std::array<char, 256> Table{}; // SDK byte-substitution protocol, not text storage
    unsigned Command = 0;
    bool operator==(const EncodingInput& other) const { return Name == other.Name && Table == other.Table && Command == other.Command; }
};
struct EncodingAction
{
    EncodingInput Input;
    std::wstring Id;
    std::uint64_t Adapter = 0;
};
struct EncodingSnapshot
{
    std::uint64_t Generation = 0;
    std::vector<EncodingAction> Actions;
    std::vector<EncodingAction> Menu; // native aliases may name the same semantic action
    const EncodingAction* ByAdapter(std::uint64_t adapter) const;
    const EncodingAction* ByCommand(unsigned command) const;
    const EncodingAction* ById(const std::wstring& id) const;
};
// The SDK conversion set is read-only after load. Rebuilds still publish an
// immutable replacement; old menu indexes and historical adapters never retarget.
class EncodingCatalog
{
public:
    EncodingCatalog();
    std::shared_ptr<const EncodingSnapshot> Replace(const std::vector<EncodingInput>& input) noexcept;
    std::shared_ptr<const EncodingSnapshot> Read() const;
private:
    mutable std::mutex Mutex;
    std::shared_ptr<const EncodingSnapshot> Current;
    std::map<std::wstring, EncodingAction> Known;
    std::uint64_t NextAdapter = 70000;
};
class EncodingDescriptors
{
public:
    EncodingDescriptors(std::shared_ptr<const EncodingSnapshot> snapshot, const std::wstring& prefix);
    EncodingDescriptors(const EncodingDescriptors&) = delete;
    EncodingDescriptors& operator=(const EncodingDescriptors&) = delete;
    const SallyActionMetadataV1* const* Data() const { return Pointers.data(); }
    std::uint32_t Count() const { return static_cast<std::uint32_t>(Pointers.size()); }
private:
    const std::shared_ptr<const EncodingSnapshot> Snapshot;
    const SallyActionTextV1 Context;
    std::vector<std::wstring> Labels;
    std::vector<SallyActionMetadataV1> Rows;
    std::vector<const SallyActionMetadataV1*> Pointers;
};
EncodingCatalog& ViewerEncodingCatalog();
}
