// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "CommandCatalog.h"
#include <memory>
#include <mutex>
#include <functional>
#include <set>

namespace sally::commands
{
struct BindingConflict
{
    std::wstring First;
    std::wstring Second;
    Binding FirstBinding;
    Binding SecondBinding;
};

enum class ResolutionKind { Unhandled, Suppressed, Resolved };
struct Resolution
{
    ResolutionKind Kind = ResolutionKind::Unhandled;
    std::wstring ActionId;
};

// Missing entry inherits; present empty entry explicitly unbinds. Unknown action
// entries remain in Overrides so disabling a plugin cannot destroy its settings.
struct BindingSettings
{
    std::wstring Preset;
    bool LegacyTabPresetImported = false;
    BindingMap Overrides;
    // One-time migration receipts retain the exact legacy DWORD, including an
    // explicit removal and unsupported flag bits. Resetting a binding must not
    // cause an older compatibility record to be imported again on the next start.
    std::map<std::wstring, std::uint32_t> LegacyPluginBindings;
    // Unknown TLV records are carried byte-for-byte through configuration edits.
    std::vector<std::vector<std::uint8_t>> UnknownRecords;
    bool operator==(const BindingSettings& other) const;
};

class BindingSnapshot
{
public:
    BindingMap Effective;
    BindingMap Retired;
    std::uint64_t Generation = 0;
    Resolution Resolve(const ContextGraph& graph, const std::wstring& context, Chord key,
                       bool protectedInteraction = false) const;

private:
    friend class BindingService;
    void BuildIndex();
    bool Indexed = false;
    std::map<std::wstring, std::map<Chord, std::wstring>> EffectiveIndex;
    std::map<std::wstring, std::set<Chord>> RetiredIndex;
};

bool EquivalentContextBindings(const CommandCatalog& beforeCatalog, const BindingSnapshot& before,
    const CommandCatalog& afterCatalog, const BindingSnapshot& after, const std::wstring& context);

BindingMap ResolveLayers(const CommandCatalog& catalog, const BindingMap& preset, const BindingSettings& settings);
std::vector<BindingConflict> FindConflicts(const CommandCatalog& catalog, const BindingMap& effective);
bool ValidateBindings(const CommandCatalog& catalog, const BindingMap& effective);
void MigrateLegacyTabPreset(const CommandCatalog& catalog, bool enabled, BindingSettings& settings);

class BindingDraft
{
public:
    BindingDraft(const CommandCatalog& catalog, BindingMap preset, BindingSettings settings);
    const BindingSettings& Settings() const { return Current; }
    BindingMap Effective() const;
    bool Add(const std::wstring& id, Binding binding);
    bool Replace(const std::wstring& id, std::size_t index, Binding binding);
    bool Remove(const std::wstring& id, std::size_t index);
    bool Unbind(const std::wstring& id);
    bool Reset(const std::wstring& id);
    bool ResetAll();
    // Swap exactly two selected aliases, preserving every other alias. The
    // candidate graph is validated before either action is changed.
    bool Swap(const std::wstring& first, std::size_t firstIndex,
              const std::wstring& second, std::size_t secondIndex);

private:
    bool Commit(BindingSettings candidate);
    const CommandCatalog& Catalog;
    BindingMap Preset;
    BindingSettings Current;
};

// A reader keeps an immutable generation without holding the publication mutex.
class BindingService
{
public:
    std::shared_ptr<const BindingSnapshot> Read() const;
    bool Publish(const CommandCatalog& catalog, const BindingMap& preset, const BindingSettings& settings,
                 const BindingMap& additionalRetired = {});

private:
    friend class BindingSession;
    friend class ActionDispatcher;
    static std::shared_ptr<BindingSnapshot> Prepare(const CommandCatalog& catalog, const BindingMap& preset,
                                                    const BindingSettings& settings, const BindingMap& additionalRetired = {});
    void Install(std::shared_ptr<BindingSnapshot> snapshot);
    mutable std::mutex Mutex;
    std::shared_ptr<const BindingSnapshot> Current;
    std::uint64_t NextGeneration = 1;
};

// One owner-thread editor session. It owns a draft separately from the last
// applied settings. Save stages all allocations/validation before calling the
// profile writer, so failed saves neither publish nor discard the draft.
class BindingSession
{
public:
    BindingSession(const CommandCatalog& catalog, BindingMap preset, BindingSettings applied, BindingService& service);
    BindingDraft& Edit() { return *Draft; }
    const BindingSettings& AppliedSettings() const { return Applied; }
    bool Apply();
    bool Save(const std::function<bool(const BindingSettings&)>& writer);
    void Cancel();

private:
    const CommandCatalog& Catalog;
    BindingMap Preset;
    BindingSettings Applied;
    BindingService& Service;
    std::unique_ptr<BindingDraft> Draft;
};
}
