// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

// TLS for FTPS through Windows' own TLS (SChannel), with nothing to ship. A Session wraps one
// connected socket: a blocking client handshake, then non-blocking reads and writes with the
// contract the FTP sockets already follow:
//  - Write returns the number of bytes taken, or -1 with LastError(); WSAEWOULDBLOCK means "call
//    again with the same data after FD_WRITE" (an encrypted record is half sent).
//  - Read returns decrypted bytes, 0 once the server closed the connection, or -1 with
//    LastError() (WSAEWOULDBLOCK: wait for FD_READ).
//  - Pending() counts decrypted bytes already waiting: no FD_READ comes for them.
// The server certificate is not checked here: the caller checks it with Windows (CheckCertificate)
// and asks the user, as before.

#pragma once

#ifndef SECURITY_WIN32
#define SECURITY_WIN32
#endif
#ifndef SCHANNEL_USE_BLACKLISTS
#define SCHANNEL_USE_BLACKLISTS // declares SCH_CREDENTIALS (TLS 1.3 capable credentials)
#endif
#include <winsock2.h>
#include <windows.h>
#include <subauth.h> // UNICODE_STRING, used by SCH_CREDENTIALS
#include <security.h>
#include <schannel.h>

#include <string>
#include <vector>

namespace ftp_tls
{

// The client credential every session shares. Windows resumes a TLS session (as FTP servers expect
// for data connections) only for the same credential and the same server name.
class Credentials
{
public:
    Credentials() { SecInvalidateHandle(&Handle); }
    // Released by Release() (the plugin's unload); a static instance must not call into SSPI from
    // DLL detach, so the destructor leaves a still-held credential to process exit.
    ~Credentials() = default;
    Credentials(const Credentials&) = delete;
    Credentials& operator=(const Credentials&) = delete;

    // Acquires the credential once; SEC_E_OK when it is ready.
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

    // The client handshake on a connected socket that is blocking for the call. 'host' is sent
    // as the server name (SNI) and keys session reuse. Returns SEC_E_OK or the failure; a
    // network failure is reported as the Winsock error.
    SECURITY_STATUS Handshake(SOCKET socket, const std::wstring& host, Credentials& credentials, DWORD timeoutMs);

    int Read(void* buffer, int size);
    int Write(const void* data, int size);
    int Pending() const { return static_cast<int>(Plain.size() - PlainOffset); }
    int LastError() const { return Error; }
    bool PeerClosed() const { return Closed; }
    // Sends close_notify when it can and frees the connection's TLS state. The socket stays open.
    void Shutdown();

    bool Resumed() const;
    // The server's certificate (DER) and the certificates it sent, as a PKCS #7 blob.
    bool PeerCertificates(std::vector<BYTE>& leaf, std::vector<BYTE>& chain) const;
    std::string Protocol() const; // "TLSv1.2", "TLSv1.3"
    std::string Cipher() const;   // the cipher suite name, when Windows reports it
    int CipherBits() const;

private:
    SOCKET Socket = INVALID_SOCKET;
    std::wstring Host;
    CredHandle* Credential = nullptr;
    CtxtHandle Context;
    SecPkgContext_StreamSizes Sizes{};
    std::vector<BYTE> Incoming;  // received, not yet decrypted
    std::vector<BYTE> Plain;     // decrypted, not yet read
    size_t PlainOffset = 0;
    std::vector<BYTE> Outgoing;  // an encrypted record not fully sent yet
    int OutgoingPlain = 0;       // the plaintext bytes that record carries
    int Error = 0;
    int Failure = 0;              // a TLS failure: every later read and write reports it
    bool Closed = false;
    bool InPostHandshake = false; // a post-handshake message continues in the next records

    bool SendAll(const BYTE* data, size_t size, bool blocking);
    bool Flush();
    bool DecryptAvailable();
    bool PostHandshake(); // TLS 1.3 tickets and key updates arriving after the handshake
    bool SendControl(const BYTE* data, size_t size); // TLS messages of our own after the handshake
    void Free();
};

// The text Windows gives for a TLS or Winsock failure ("" when it has none).
std::wstring StatusText(long status);

} // namespace ftp_tls

// A remembered server certificate needs its DER bytes; the chain blob is optional.
inline bool FtpValidCertificateBytes(const BYTE* leaf, int leafSize, const BYTE* chain, int chainSize)
{
    return leaf != nullptr && leafSize > 0 && chainSize >= 0 && (chainSize == 0 || chain != nullptr);
}
