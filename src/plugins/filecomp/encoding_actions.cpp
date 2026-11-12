// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "encoding_actions.h"
#include "../shared/actions/StableActionId.h"
#include <algorithm>
#include <cwchar>

namespace sally::filecomp
{
EncodingCatalog::EncodingCatalog() : Current(std::make_shared<EncodingSnapshot>()) {}
std::shared_ptr<const EncodingSnapshot> EncodingCatalog::Read() const
{
    std::lock_guard<std::mutex> guard(Mutex);
    return Current;
}
std::shared_ptr<const EncodingSnapshot> EncodingCatalog::Replace(const std::vector<EncodingInput>& inputs) noexcept
{
    try
    {
        std::lock_guard<std::mutex> guard(Mutex);
        if (Current->Inputs == inputs) return Current;
        if (Current->Generation == UINT64_MAX) return {};
        auto next = std::make_shared<EncodingSnapshot>();
        next->Inputs = inputs; next->Generation = Current->Generation + 1;
        for (const auto& input : inputs)
            if (input.Name.empty() || input.Name.find(L'\0') != std::wstring::npos) return {};
        auto known = Known; auto command = NextCommand;
        std::set<std::wstring> identities;
        for (const auto& input : inputs)
        {
            // The historical reader resolves names through the SDK. A name
            // with multiple byte maps cannot identify an executable choice.
            if (std::any_of(inputs.begin(), inputs.end(), [&](const auto& other) {
                return !_wcsicmp(input.Name.c_str(), other.Name.c_str()) && input.Table != other.Table;
            })) continue;
            std::wstring key = std::to_wstring(input.Name.size()) + L":" + input.Name;
            constexpr wchar_t hex[] = L"0123456789abcdef";
            for (unsigned char byte : input.Table) { key += hex[byte >> 4]; key += hex[byte & 15]; }
            std::wstring hash;
            if (!plugin_actions::HashUtf16ActionIdentity(key, hash)) return {};
            for (const auto context : {L"advanced", L"configuration.defaults"})
                for (unsigned file = 0; file < 2; ++file)
                {
                    const auto id = std::wstring(context) + L".encoding." + std::to_wstring(file) + L".table." + hash;
                    if (!identities.insert(id).second) continue;
                    auto found = known.find(id);
                    if (found == known.end())
                    {
                        if (command >= 60000) return {};
                        auto entry = std::make_shared<EncodingAction>();
                        entry->Id = id; entry->Context = context; entry->File = file;
                        entry->Command = command++; entry->Input = input;
                        found = known.emplace(id, std::move(entry)).first;
                    }
                    next->Actions.push_back(found->second);
                }
        }
        Known.swap(known); NextCommand = command; Current = next;
        return Current;
    }
    catch (...) { return {}; }
}
std::shared_ptr<const EncodingAction> EncodingCatalog::Find(const wchar_t* context, unsigned command) const
{
    if (!context || command < 40000 || command >= 60000) return {};
    std::lock_guard<std::mutex> guard(Mutex);
    for (const auto& entry : Current->Actions)
        if (entry->Command == command && entry->Context == context) return entry;
    return {};
}
EncodingCatalog& DialogEncodingCatalog()
{
    static EncodingCatalog catalog;
    return catalog;
}
}
