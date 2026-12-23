// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "qt/app/CredentialSession.h"

#include <utility>

namespace sally::security
{
namespace
{
void Wipe(std::string& text)
{
    passwords::detail::Wipe(text.data(), text.size());
    text.clear();
}

CredentialBytes Secret(const std::vector<std::uint8_t>& bytes)
{
    return CredentialBytes(bytes.begin(), bytes.end());
}

std::vector<std::uint8_t> Plain(const CredentialBytes& bytes)
{
    return std::vector<std::uint8_t>(bytes.begin(), bytes.end());
}
}

CredentialSession::CredentialSession(passwords::PasswordManagerState& state, ICredentialRewriteStore& store, Fingerprint fingerprint,
                                     passwords::RandomByte random)
    : state_(state), journal_(store), fingerprint_(std::move(fingerprint)), random_(std::move(random))
{
}

CredentialSession::~CredentialSession()
{
    Wipe(oldMaster_);
}

CredentialAuthority CredentialSession::Authority() const
{
    CredentialAuthority authority;
    authority.Protected = state_.IsUsingMasterPassword();
    authority.Verifier = Secret(state_.Verifier());
    return authority;
}

RegistryResult CredentialSession::Load()
{
    if (state_.Damaged())
        return RegistryResult::Error(ERROR_INVALID_DATA);
    const RegistryResult loaded = journal_.Load(Authority());
    if (!loaded.success)
    {
        state_.SetDamaged();
        return loaded;
    }
    const CredentialAuthority& authority = journal_.Authority();
    if (authority == Authority())
        return RegistryResult::Ok();
    using passwords::StoredValue;
    if (!passwords::LoadStored(state_, StoredValue::Read, authority.Protected ? 1 : 0,
                               authority.Protected ? StoredValue::Read : StoredValue::Absent, Plain(authority.Verifier)))
        return RegistryResult::Error(ERROR_INVALID_DATA);
    return RegistryResult::Ok();
}

RegistryResult CredentialSession::Check()
{
    if (state_.Damaged())
        return RegistryResult::Error(ERROR_INVALID_STATE);
    if (!journal_.IsLoaded())
        if (const RegistryResult loaded = journal_.Load(Authority()); !loaded.success)
            return loaded;
    if (!(journal_.Authority() == Authority()))
        return RegistryResult::Error(ERROR_REVISION_MISMATCH);
    return journal_.CheckRevision();
}

const CredentialBytes* CredentialSession::Canonical(const Bytes& stored, CipherFingerprint& alias, DWORD& error) const
{
    error = fingerprint_(stored.data(), stored.size(), alias);
    return error == ERROR_SUCCESS ? journal_.Resolve(alias) : nullptr;
}

std::optional<std::string> CredentialSession::DecryptRaw(const Bytes& stored) const
{
    if (active_ && !oldMaster_.empty())
        if (auto plain = passwords::DecryptPassword(stored, oldMaster_))
            return plain;
    return passwords::DecryptPassword(stored, state_.MasterKey());
}

std::optional<CredentialSession::Bytes> CredentialSession::Encrypt(const std::string& plainUtf8, bool protect)
{
    const auto fail = [this]() -> std::optional<Bytes> {
        failed_ = failed_ || active_;
        return std::nullopt;
    };
    if (!Check().success)
        return fail();
    auto result = passwords::EncryptPassword(plainUtf8, state_.MasterKey(), protect, random_);
    if (!result)
        return fail();
    if (!active_)
        return result;
    const auto before = passwords::EncryptPassword(plainUtf8, oldMaster_, beforeProtected_, random_);
    const auto after = passwords::EncryptPassword(plainUtf8, state_.MasterKey(), state_.IsUsingMasterPassword(), random_);
    CipherFingerprint alias;
    if (!before || !after || fingerprint_(result->data(), result->size(), alias) != ERROR_SUCCESS)
        return fail();
    auto& known = aliases_[plainUtf8];
    auto all = known;
    all.push_back(alias);
    if (!journal_.Record(all, Secret(*before), Secret(*after)).success)
        return fail();
    known.push_back(alias);
    return result;
}

std::optional<std::string> CredentialSession::Decrypt(const Bytes& stored)
{
    const auto fail = [this]() -> std::optional<std::string> {
        failed_ = failed_ || active_;
        return std::nullopt;
    };
    if (stored.size() <= 1 || !Check().success)
        return fail();
    CipherFingerprint alias;
    DWORD error = ERROR_SUCCESS;
    const CredentialBytes* canonical = Canonical(stored, alias, error);
    if (error != ERROR_SUCCESS)
        return fail();
    auto plain = DecryptRaw(canonical != nullptr ? Plain(*canonical) : stored);
    if (!plain)
        return fail();
    if (active_)
        aliases_[*plain].push_back(alias);
    return plain;
}

bool CredentialSession::IsEncrypted(const Bytes& stored)
{
    if (stored.empty())
        return false;
    if (!Check().success)
        return true;
    CipherFingerprint alias;
    DWORD error = ERROR_SUCCESS;
    const CredentialBytes* canonical = Canonical(stored, alias, error);
    return error != ERROR_SUCCESS || passwords::IsEncrypted(canonical != nullptr ? Plain(*canonical) : stored);
}

RegistryResult CredentialSession::SetMaster(const std::string& password, const Change& change)
{
    if (const RegistryResult current = Check(); !current.success)
        return current;
    if (active_ || (state_.IsUsingMasterPassword() && !state_.IsMasterPasswordSet()))
        return RegistryResult::Error(ERROR_INVALID_STATE);
    const passwords::PasswordManagerState before = state_;
    passwords::PasswordManagerState next = state_;
    if (!next.SetMaster(password, random_))
        return RegistryResult::Error(ERROR_INVALID_DATA);

    CredentialAuthority target;
    target.Protected = next.IsUsingMasterPassword();
    target.Verifier = Secret(next.Verifier());
    std::vector<CredentialRewrite> prepared;
    for (const CredentialRewrite& record : journal_.Records())
    {
        CredentialRewrite rewrite;
        rewrite.Aliases = record.Aliases;
        rewrite.Before = journal_.ReadableCipher(record);
        auto plain = DecryptRaw(Plain(rewrite.Before));
        if (!plain)
            return RegistryResult::Error(ERROR_INVALID_DATA);
        const auto after = passwords::EncryptPassword(*plain, next.MasterKey(), target.Protected, random_);
        Wipe(*plain);
        if (!after)
            return RegistryResult::Error(ERROR_INVALID_DATA);
        rewrite.After = Secret(*after);
        prepared.push_back(std::move(rewrite));
    }
    if (const RegistryResult begun = journal_.Begin(target, std::move(prepared)); !begun.success)
        return begun;

    beforeProtected_ = before.IsUsingMasterPassword();
    oldMaster_ = before.MasterKey();
    failed_ = false;
    active_ = true;
    state_ = next;
    const int event = !state_.IsUsingMasterPassword() ? Removed : beforeProtected_ ? Changed : Created;
    RegistryResult result = !change.notify || change.notify(event) ? RegistryResult::Ok() : RegistryResult::Error(ERROR_WRITE_FAULT);
    if (result.success && failed_)
        result = RegistryResult::Error(ERROR_WRITE_FAULT);
    if (result.success && change.save)
        result = change.save();
    if (result.success && failed_)
        result = RegistryResult::Error(ERROR_WRITE_FAULT);
    if (result.success)
        result = journal_.Commit(target);
    if (!result.success)
    {
        journal_.Abort();
        state_ = before;
    }
    active_ = false;
    Wipe(oldMaster_);
    aliases_.clear();
    return result;
}
}
