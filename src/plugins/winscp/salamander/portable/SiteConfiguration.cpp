// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "SiteConfiguration.h"

namespace winscp::sdk {
namespace {
struct SecretBuffer
{
    CSalamanderStringBufferOwner value;
    ~SecretBuffer()
    {
        auto* buffer = value.Buffer();
        if (buffer && buffer->Data) {
            volatile wchar_t* bytes = buffer->Data;
            for (std::size_t i = 0; i < buffer->Capacity; ++i) bytes[i] = 0;
        }
    }
};
CSalamanderPasswordManagerAbstract* Manager(CSalamanderGeneralAbstract* general)
{
    auto* manager = general ? general->GetSalamanderPasswordManager() : nullptr;
    if (!manager) throw ConnectionError("Sally's password manager is unavailable");
    return manager;
}
void Unlock(CSalamanderPasswordManagerAbstract* manager, HWND parent)
{
    if (!manager->IsMasterPasswordSet() && !manager->AskForMasterPassword(parent)) throw OperationCancelled();
}
void Decrypt(CSalamanderPasswordManagerAbstract* manager, HWND parent, const std::vector<std::uint8_t>& envelope, SecretBuffer& output)
{
    if (envelope.empty() || envelope.size() > static_cast<std::size_t>((std::numeric_limits<int>::max)()))
        throw ConnectionError("Saved password envelope is invalid");
    if (manager->IsPasswordEncrypted(envelope.data(), static_cast<int>(envelope.size()))) Unlock(manager, parent);
    if (!output.value.IsValid() || !manager->DecryptPassword(envelope.data(), static_cast<int>(envelope.size()), output.value.Buffer()))
        throw ConnectionError("Saved password could not be decrypted; its stored envelope was retained");
}
std::vector<std::uint8_t> Encrypt(CSalamanderGeneralAbstract* general, CSalamanderPasswordManagerAbstract* manager, HWND parent, const wchar_t* plain)
{
    const auto useMaster = manager->IsUsingMasterPassword();
    if (useMaster) Unlock(manager, parent);
    struct HostBlob { CSalamanderGeneralAbstract* general; BYTE* bytes = nullptr; ~HostBlob() { if (bytes) general->Free(bytes); } } blob{general};
    int size = 0;
    if (!manager->EncryptPassword(plain, &blob.bytes, &size, useMaster) || !blob.bytes || size <= 0)
        throw ConnectionError("Sally's password manager could not protect the password");
    return {blob.bytes, blob.bytes + size};
}
}
Secret DecryptSitePassword(CSalamanderGeneralAbstract* general, HWND parent, const std::vector<std::uint8_t>& envelope)
{
    SecretBuffer plain; Decrypt(Manager(general), parent, envelope, plain);
    auto text = Utf8(plain.value.Buffer()->Data);
    struct Wipe { std::string& text; ~Wipe() { volatile char* bytes = text.empty() ? nullptr : &text[0]; for (std::size_t i = 0; i < text.size(); ++i) bytes[i] = 0; } } wipe{text};
    return Secret(text);
}
std::vector<std::uint8_t> EncryptSitePassword(CSalamanderGeneralAbstract* general, HWND parent, const Secret& password)
{
    auto plain = Wide(password.View());
    struct Wipe { std::wstring& text; ~Wipe() { volatile wchar_t* bytes = text.empty() ? nullptr : &text[0]; for (std::size_t i = 0; i < text.size(); ++i) bytes[i] = 0; } } wipe{plain};
    return Encrypt(general, Manager(general), parent, plain.c_str());
}
void ReencryptSitePasswords(CSalamanderGeneralAbstract* general, HWND parent, std::vector<SavedSite>& sites)
{
    auto* manager = Manager(general);
    RewriteSitePasswords(sites, [&](const std::vector<std::uint8_t>& envelope) {
        SecretBuffer plain; Decrypt(manager, parent, envelope, plain);
        return Encrypt(general, manager, parent, plain.value.Buffer()->Data);
    });
}
}
