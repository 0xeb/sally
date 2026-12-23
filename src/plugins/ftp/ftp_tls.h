// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#ifndef SECURITY_WIN32
#define SECURITY_WIN32
#endif
#ifndef SCHANNEL_USE_BLACKLISTS
#define SCHANNEL_USE_BLACKLISTS
#endif
#include <winsock2.h>
#include <windows.h>
#include <subauth.h>
#include <security.h>
#include <schannel.h>

#include <string>
#include <vector>

namespace ftp_tls
{

class Credentials
{
public:
    Credentials() { SecInvalidateHandle(&Handle); }
    ~Credentials() = default;
    Credentials(const Credentials&) = delete;
    Credentials& operator=(const Credentials&) = delete;

    SECURITY_STATUS Acquire();
    void Release();
    bool Ready() const { return SecIsValidHandle(&Handle) != 0; }
    CredHandle* Get() { return Ready() ? &Handle : nullptr; }

private:
    CredHandle Handle;
};

class Session
{
public:
    Session() { SecInvalidateHandle(&Context); }
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    SECURITY_STATUS Handshake(SOCKET socket, const std::wstring& host, Credentials& credentials, DWORD timeoutMs);

    int Read(void* buffer, int size);
    int Write(const void* data, int size);
    int Pending() const { return static_cast<int>(Plain.size() - PlainOffset); }
    int LastError() const { return Error; }
    bool PeerClosed() const { return Closed; }
    void Shutdown();

    bool Resumed() const;
    bool PeerCertificates(std::vector<BYTE>& leaf, std::vector<BYTE>& chain) const;
    std::string Protocol() const;
    std::string Cipher() const;
    int CipherBits() const;

private:
    SOCKET Socket = INVALID_SOCKET;
    std::wstring Host;
    CredHandle* Credential = nullptr;
    CtxtHandle Context;
    SecPkgContext_StreamSizes Sizes{};
    std::vector<BYTE> Incoming;
    std::vector<BYTE> Plain;
    size_t PlainOffset = 0;
    std::vector<BYTE> Outgoing;
    int OutgoingPlain = 0;
    int Error = 0;
    int Failure = 0;
    bool Closed = false;
    bool InPostHandshake = false;

    bool SendAll(const BYTE* data, size_t size, bool blocking);
    bool Flush();
    bool DecryptAvailable();
    bool PostHandshake();
    bool SendControl(const BYTE* data, size_t size);
    void Free();
};

std::wstring StatusText(long status);

}

inline bool FtpValidCertificateBytes(const BYTE* leaf, int leafSize, const BYTE* chain, int chainSize)
{
    return leaf != nullptr && leafSize > 0 && chainSize >= 0 && (chainSize == 0 || chain != nullptr);
}
