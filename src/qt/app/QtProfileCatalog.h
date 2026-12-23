// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ConfigProfileStore.h"
#include <functional>
#include <memory>
#include <optional>

namespace sally::qt
{
    class QtProfileCatalog
    {
    public:
        QtProfileCatalog(IRegistry& registry, std::wstring storeFile);
        ~QtProfileCatalog();
        QtProfileCatalog(const QtProfileCatalog&) = delete;
        QtProfileCatalog& operator=(const QtProfileCatalog&) = delete;

        RegistryResult Start(const std::wstring& requested, bool specified);
        const std::wstring& Active() const { return active_; }
        RegistryResult List(std::vector<std::wstring>& names, std::wstring& startup);
        RegistryResult ApplyChoice(const std::wstring& choice);
        RegistryResult SaveChoice();
        RegistryResult Create(const std::wstring& name);
        RegistryResult CanRemove(const std::wstring& name, const std::wstring& draft, bool& removable);
        RegistryResult ConfirmRemoval(const std::wstring& name, const std::wstring& draft, std::function<RegistryResult()>& confirm);
        std::function<bool()> unknownPeer;

    private:
        using Operation = std::function<RegistryResult(profile::Store&)>;
        RegistryResult Access(bool write, const Operation& operation);
        struct Usage;
        RegistryResult AcquireUsage(const std::wstring& name, std::shared_ptr<Usage>& lease);
        RegistryResult CheckRemove(profile::Store& store, const std::wstring& name, const std::wstring& draft);
        IRegistry& registry_;
        std::wstring storeFile_, active_, prefix_;
        std::optional<std::wstring> pending_;
        std::shared_ptr<Usage> usage_;
    };
}
