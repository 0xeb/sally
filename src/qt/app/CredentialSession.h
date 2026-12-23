// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/PasswordManagerState.h"
#include "common/security/CredentialRewriteJournal.h"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace sally::security
{
class CredentialSession
{
public:
    using Bytes = std::vector<std::uint8_t>;
    using Fingerprint = std::function<DWORD(const BYTE* data, size_t size, CipherFingerprint& fingerprint)>;
    enum Event
    {
        Created = 1,
        Changed = 2,
        Removed = 3,
    };
    struct Change
    {
        std::function<bool(int event)> notify;
        std::function<RegistryResult()> save;
    };

    CredentialSession(passwords::PasswordManagerState& state, ICredentialRewriteStore& store, Fingerprint fingerprint,
                      passwords::RandomByte random);
    ~CredentialSession();
    CredentialSession(const CredentialSession&) = delete;
    CredentialSession& operator=(const CredentialSession&) = delete;

    RegistryResult Load();
    RegistryResult Check();

    std::optional<Bytes> Encrypt(const std::string& plainUtf8, bool protect);
    std::optional<std::string> Decrypt(const Bytes& stored);
    bool IsEncrypted(const Bytes& stored);

    RegistryResult SetMaster(const std::string& password, const Change& change);

private:
    CredentialAuthority Authority() const;
    std::optional<std::string> DecryptRaw(const Bytes& stored) const;
    const CredentialBytes* Canonical(const Bytes& stored, CipherFingerprint& alias, DWORD& error) const;

    passwords::PasswordManagerState& state_;
    CredentialRewriteJournal journal_;
    Fingerprint fingerprint_;
    passwords::RandomByte random_;
    bool active_ = false;
    bool failed_ = false;
    bool beforeProtected_ = false;
    std::string oldMaster_;
    std::map<std::string, std::vector<CipherFingerprint>> aliases_;
};
}
