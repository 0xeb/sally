// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "cfgdlg.h"
#include <stdexcept>
#include "plugins.h"
#include "common/security/CredentialJournalRegistry.h"
#include "common/security/ICredentialChangeHost.h"

BOOL SaveCredentialConfiguration(HWND parent, LONG* error);
extern const wchar_t* SALAMANDER_PWDMNGR_REG;

namespace sally::security
{
    namespace
    {
        class ProfileLock
        {
            bool Held;

        public:
            ProfileLock() : Held(LoadSaveToRegistryMutex.TryEnter() != FALSE) {}
            ~ProfileLock()
            {
                if (Held)
                    LoadSaveToRegistryMutex.Leave();
            }
            explicit operator bool() const { return Held; }
        };
        class CredentialChangeHost final : public ICredentialChangeHost
        {
            IRegistry* Registry() const { return gRegistry != nullptr ? gRegistry : GetWin32Registry(); }
            RegistryResult ReadUnlocked(CredentialJournalSnapshot& snapshot)
            {
                return SALAMANDER_ROOT_REG == nullptr ? RegistryResult::Error(ERROR_INVALID_STATE)
                                                      : ReadCredentialJournal(*Registry(), JournalKey(), snapshot);
            }
            static std::wstring JournalKey() { return std::wstring(SALAMANDER_ROOT_REG) + L"\\" + SALAMANDER_PWDMNGR_REG; }

        public:
            RegistryResult Acquire() override
            {
                return LoadSaveToRegistryMutex.TryEnter() ? RegistryResult::Ok() : RegistryResult::Error(GetLastError());
            }
            void Release() override { LoadSaveToRegistryMutex.Leave(); }
            RegistryResult Read(CredentialJournalSnapshot& snapshot) override
            {
                try
                {
                    ProfileLock lock;
                    if (!lock)
                        return RegistryResult::Error(GetLastError());
                    return ReadUnlocked(snapshot);
                }
                catch (const std::bad_alloc&)
                {
                    return RegistryResult::Error(ERROR_NOT_ENOUGH_MEMORY);
                }
                catch (const std::length_error&)
                {
                    return RegistryResult::Error(ERROR_FILE_TOO_LARGE);
                }
            }
            RegistryResult CompareAndWrite(const CredentialJournalSnapshot& expected, const CredentialBytes& replacement) override
            {
                try
                {
                    ProfileLock lock;
                    if (!lock)
                        return RegistryResult::Error(GetLastError());
                    if (SALAMANDER_ROOT_REG == nullptr)
                        return RegistryResult::Error(ERROR_INVALID_STATE);
                    return ReplaceCredentialJournal(*Registry(), JournalKey(), expected, replacement);
                }
                catch (const std::bad_alloc&)
                {
                    return RegistryResult::Error(ERROR_NOT_ENOUGH_MEMORY);
                }
                catch (const std::length_error&)
                {
                    return RegistryResult::Error(ERROR_FILE_TOO_LARGE);
                }
            }
            bool Notify(HWND parent, int event) override { return Plugins.PasswordManagerEvent(parent, event) != FALSE; }
            RegistryResult SaveConfiguration(HWND parent) override
            {
                LONG error = ERROR_SUCCESS;
                return SaveCredentialConfiguration(parent, &error) ? RegistryResult::Ok()
                                                                   : RegistryResult::Error(error != ERROR_SUCCESS ? error : ERROR_WRITE_FAULT);
            }
        };
    }
    ICredentialChangeHost* GetCredentialChangeHost()
    {
        static CredentialChangeHost host;
        return &host;
    }
}
