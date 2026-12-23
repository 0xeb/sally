// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PasswordManagerCore.h"

#include <string>
#include <vector>

namespace sally::passwords
{
class PasswordManagerState
{
public:
    bool IsUsingMasterPassword() const { return use_; }
    bool IsMasterPasswordSet() const { return !plain_.empty(); }

    bool Verify(const std::string& password) const
    {
        if (!use_)
            return false;
        if (!plain_.empty())
            return plain_ == password;
        return VerifyMasterPassword(verifier_, password);
    }
    bool Enter(const std::string& password)
    {
        if (!Verify(password))
            return false;
        plain_ = password;
        return true;
    }
    bool Damaged() const { return damaged_; }
    void SetDamaged()
    {
        Load(false, {});
        damaged_ = true;
    }
    bool SetMaster(const std::string& password, const RandomByte& random)
    {
        if (damaged_)
            return false;
        if (password.empty())
        {
            use_ = false;
            verifier_.clear();
            detail::Wipe(plain_.data(), plain_.size());
            plain_.clear();
            return true;
        }
        auto verifier = CreateVerifier(password, random);
        if (!verifier)
            return false;
        verifier_ = std::move(*verifier);
        use_ = true;
        plain_ = password;
        return true;
    }
    const std::string& MasterKey() const { return plain_; }

    const std::vector<std::uint8_t>& Verifier() const { return verifier_; }
    void Load(bool use, std::vector<std::uint8_t> verifier)
    {
        use_ = use && !verifier.empty();
        verifier_ = std::move(verifier);
        plain_.clear();
        damaged_ = false;
    }

private:
    bool use_ = false;
    bool damaged_ = false;
    std::vector<std::uint8_t> verifier_;
    std::string plain_;
};

inline bool ChangeOkEnabled(bool usingMaster, const std::wstring& newPassword, const std::wstring& retyped)
{
    return newPassword == retyped && (usingMaster || !newPassword.empty());
}

struct PasswordManagerStored
{
    bool keep = false;
    bool use = false;
    std::vector<std::uint8_t> verifier;
};
inline PasswordManagerStored StoredValues(const PasswordManagerState& state)
{
    PasswordManagerStored out;
    out.keep = state.Damaged();
    out.use = state.IsUsingMasterPassword() && !state.Verifier().empty();
    if (out.use)
        out.verifier = state.Verifier();
    return out;
}
inline constexpr size_t LegacyVerifierSize = 42;
enum class StoredValue
{
    Absent,
    Read,
    Unreadable,
};
inline bool LoadStored(PasswordManagerState& state, StoredValue flag, std::uint32_t use, StoredValue stored,
                       std::vector<std::uint8_t> verifier)
{
    bool good = flag != StoredValue::Unreadable;
    if (flag == StoredValue::Absent)
        good = stored == StoredValue::Absent;
    const bool used = flag == StoredValue::Read && use != 0;
    if (used)
    {
        const auto number = [&verifier](size_t at) {
            return static_cast<std::uint32_t>(verifier[at]) | (static_cast<std::uint32_t>(verifier[at + 1]) << 8) |
                   (static_cast<std::uint32_t>(verifier[at + 2]) << 16) | (static_cast<std::uint32_t>(verifier[at + 3]) << 24);
        };
        good = stored == StoredValue::Read &&
               (verifier.size() == LegacyVerifierSize ||
                (verifier.size() == VerifierSize && number(0) == VerifierMagic && number(4) == VerifierVersion));
    }
    if (!good)
    {
        state.SetDamaged();
        return false;
    }
    state.Load(used, used ? std::move(verifier) : std::vector<std::uint8_t>());
    return true;
}

enum class ChangeCheck
{
    Ok,
    WrongCurrent,
    AskWeak,
    TooLong,
};

inline ChangeCheck CheckChange(const PasswordManagerState& state, const std::string& current, const std::wstring& newPassword,
                               const std::string& newUtf8, bool weakAccepted)
{
    if (state.IsUsingMasterPassword() && !state.Verify(current))
        return ChangeCheck::WrongCurrent;
    if (!newPassword.empty() && !IsPasswordSecure(newPassword) && !weakAccepted)
        return ChangeCheck::AskWeak;
    if (!newPassword.empty() && newUtf8.size() > MaxKeyBytes)
        return ChangeCheck::TooLong;
    return ChangeCheck::Ok;
}
}
