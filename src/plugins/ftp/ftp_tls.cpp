// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ftp_tls.h"

#include <algorithm>
#include <cstring>

#pragma comment(lib, "secur32.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "ws2_32.lib")

namespace ftp_tls
{
namespace
{

constexpr DWORD kRequest = ISC_REQ_SEQUENCE_DETECT | ISC_REQ_REPLAY_DETECT | ISC_REQ_CONFIDENTIALITY |
                           ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_STREAM | ISC_REQ_EXTENDED_ERROR |
                           ISC_REQ_MANUAL_CRED_VALIDATION;
constexpr int kReadChunk = 16 * 1024 + 512;

// Sets both socket timeouts; 0 restores "wait forever".
void SetTimeouts(SOCKET socket, DWORD ms)
{
    setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
    setsockopt(socket, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
}

// Waits up to 'ms' for the socket to become writable.
bool WaitWritable(SOCKET socket, DWORD ms)
{
    fd_set set;
    FD_ZERO(&set);
    FD_SET(socket, &set);
    timeval tv{static_cast<long>(ms / 1000), static_cast<long>((ms % 1000) * 1000)};
    return select(0, nullptr, &set, nullptr, &tv) == 1;
}

} // namespace

SECURITY_STATUS Credentials::Acquire()
{
    if (Ready())
        return SEC_E_OK;
    TimeStamp expiry{};
    // Windows 10 1809 and later: SCH_CREDENTIALS, which also enables TLS 1.3 where the system has it.
    SCH_CREDENTIALS modern{};
    modern.dwVersion = SCH_CREDENTIALS_VERSION;
    modern.dwFlags = SCH_CRED_MANUAL_CRED_VALIDATION | SCH_CRED_NO_DEFAULT_CREDS | SCH_USE_STRONG_CRYPTO;
    SECURITY_STATUS status = AcquireCredentialsHandleW(nullptr, const_cast<LPWSTR>(UNISP_NAME_W), SECPKG_CRED_OUTBOUND,
                                                       nullptr, &modern, nullptr, nullptr, &Handle, &expiry);
    if (status == SEC_E_OK)
        return status;
    // Older Windows: the classic structure, with the protocols the system enables.
    SCHANNEL_CRED classic{};
    classic.dwVersion = SCHANNEL_CRED_VERSION;
    classic.dwFlags = SCH_CRED_MANUAL_CRED_VALIDATION | SCH_CRED_NO_DEFAULT_CREDS | SCH_USE_STRONG_CRYPTO;
    status = AcquireCredentialsHandleW(nullptr, const_cast<LPWSTR>(UNISP_NAME_W), SECPKG_CRED_OUTBOUND, nullptr,
                                       &classic, nullptr, nullptr, &Handle, &expiry);
    if (status != SEC_E_OK)
        SecInvalidateHandle(&Handle);
    return status;
}

void Credentials::Release()
{
    if (Ready())
    {
        FreeCredentialsHandle(&Handle);
        SecInvalidateHandle(&Handle);
    }
}

Session::~Session()
{
    Free();
}

void Session::Free()
{
    if (SecIsValidHandle(&Context))
    {
        DeleteSecurityContext(&Context);
        SecInvalidateHandle(&Context);
    }
}

bool Session::SendAll(const BYTE* data, size_t size, bool blocking)
{
    size_t sent = 0;
    while (sent < size)
    {
        const int chunk = static_cast<int>((std::min)(size - sent, static_cast<size_t>(INT_MAX)));
        const int n = send(Socket, reinterpret_cast<const char*>(data + sent), chunk, 0);
        if (n > 0)
        {
            sent += static_cast<size_t>(n);
            continue;
        }
        const int error = WSAGetLastError();
        // a short TLS message (a ticket reply, close_notify) on a non-blocking socket waits briefly
        if (!blocking && error == WSAEWOULDBLOCK && WaitWritable(Socket, 5000))
            continue;
        Error = error;
        return false;
    }
    return true;
}

SECURITY_STATUS Session::Handshake(SOCKET socket, const std::wstring& host, Credentials& credentials, DWORD timeoutMs)
{
    Free();
    Socket = socket;
    Host = host;
    Credential = credentials.Get();
    Incoming.clear();
    Plain.clear();
    PlainOffset = 0;
    Outgoing.clear();
    OutgoingPlain = 0;
    Error = 0;
    Failure = 0;
    Closed = false;
    InPostHandshake = false;
    if (Credential == nullptr)
        return Error = SEC_E_NO_CREDENTIALS;
    SetTimeouts(socket, timeoutMs);
    struct RestoreTimeouts
    {
        SOCKET S;
        ~RestoreTimeouts() { SetTimeouts(S, 0); }
    } restore{socket};

    SECURITY_STATUS status = SEC_I_CONTINUE_NEEDED;
    bool first = true;
    bool needData = false;
    DWORD request = kRequest;
    int credentialRetries = 0;
    LPWSTR target = Host.empty() ? nullptr : const_cast<LPWSTR>(Host.c_str());
    while (status == SEC_I_CONTINUE_NEEDED || status == SEC_E_INCOMPLETE_MESSAGE || status == SEC_I_INCOMPLETE_CREDENTIALS)
    {
        // A request for a client certificate (FTP servers rarely ask): we have none, so answer once
        // without one, on the same input.
        const bool retryWithoutData = status == SEC_I_INCOMPLETE_CREDENTIALS;
        if (retryWithoutData)
        {
            if (++credentialRetries > 1)
                break;
            request |= ISC_REQ_USE_SUPPLIED_CREDS;
        }
        if (!first && !retryWithoutData && (needData || Incoming.empty()))
        {
            BYTE chunk[kReadChunk];
            const int n = recv(Socket, reinterpret_cast<char*>(chunk), sizeof(chunk), 0);
            if (n <= 0)
            {
                Error = n == 0 ? WSAECONNRESET : WSAGetLastError();
                Free();
                return Error;
            }
            Incoming.insert(Incoming.end(), chunk, chunk + n);
        }
        SecBuffer in[2] = {{static_cast<unsigned long>(Incoming.size()), SECBUFFER_TOKEN, Incoming.data()},
                           {0, SECBUFFER_EMPTY, nullptr}};
        SecBufferDesc inDesc{SECBUFFER_VERSION, 2, in};
        SecBuffer out[1] = {{0, SECBUFFER_TOKEN, nullptr}};
        SecBufferDesc outDesc{SECBUFFER_VERSION, 1, out};
        DWORD attributes = 0;
        status = InitializeSecurityContextW(Credential, first ? nullptr : &Context, target, request, 0, 0,
                                            first ? nullptr : &inDesc, 0, first ? &Context : nullptr, &outDesc, &attributes, nullptr);
        first = false;
        if (out[0].cbBuffer != 0 && out[0].pvBuffer != nullptr)
        {
            const bool sent = SendAll(static_cast<const BYTE*>(out[0].pvBuffer), out[0].cbBuffer, true);
            FreeContextBuffer(out[0].pvBuffer);
            if (!sent)
            {
                Free();
                return Error;
            }
        }
        if (status == SEC_E_INCOMPLETE_MESSAGE)
        {
            needData = true;
            continue;
        }
        needData = false;
        if (status == SEC_I_INCOMPLETE_CREDENTIALS)
            continue; // the retry uses the same input
        if (in[1].BufferType == SECBUFFER_EXTRA && in[1].cbBuffer != 0)
            Incoming.erase(Incoming.begin(), Incoming.end() - in[1].cbBuffer);
        else
            Incoming.clear();
        if (FAILED(status))
        {
            Error = status;
            Free();
            return status;
        }
    }
    if (status != SEC_E_OK)
    {
        Error = status;
        Free();
        return status;
    }
    status = QueryContextAttributesW(&Context, SECPKG_ATTR_STREAM_SIZES, &Sizes);
    if (status != SEC_E_OK)
    {
        Error = status;
        Free();
        return status;
    }
    // Bytes after the handshake (application data or TLS 1.3 tickets) stay in Incoming for Read.
    if (!Incoming.empty() && !DecryptAvailable())
    {
        status = Error;
        Free();
        return status;
    }
    return SEC_E_OK;
}

bool Session::SendControl(const BYTE* data, size_t size)
{
    if (!Outgoing.empty())
    {
        // never inside a half-sent record: queue it behind; the caller's repeated write flushes both
        Outgoing.insert(Outgoing.end(), data, data + size);
        return true;
    }
    if (SendAll(data, size, false))
        return true;
    if (Error == WSAEWOULDBLOCK)
        Error = WSAETIMEDOUT; // a lost TLS message is a failure, not "try again"
    return false;
}

bool Session::PostHandshake()
{
    SecBuffer in[2] = {{static_cast<unsigned long>(Incoming.size()), SECBUFFER_TOKEN, Incoming.data()},
                       {0, SECBUFFER_EMPTY, nullptr}};
    SecBufferDesc inDesc{SECBUFFER_VERSION, 2, in};
    SecBuffer out[1] = {{0, SECBUFFER_TOKEN, nullptr}};
    SecBufferDesc outDesc{SECBUFFER_VERSION, 1, out};
    DWORD attributes = 0;
    const SECURITY_STATUS status = InitializeSecurityContextW(Credential, &Context, Host.empty() ? nullptr : const_cast<LPWSTR>(Host.c_str()),
                                                              kRequest, 0, 0, &inDesc, 0, nullptr, &outDesc, &attributes, nullptr);
    if (out[0].cbBuffer != 0 && out[0].pvBuffer != nullptr)
    {
        const bool sent = SendControl(static_cast<const BYTE*>(out[0].pvBuffer), out[0].cbBuffer);
        FreeContextBuffer(out[0].pvBuffer);
        if (!sent)
            return false;
    }
    if (status == SEC_E_INCOMPLETE_MESSAGE)
    {
        InPostHandshake = true; // the rest of the message comes with the next read
        return true;
    }
    if (in[1].BufferType == SECBUFFER_EXTRA && in[1].cbBuffer != 0)
        Incoming.erase(Incoming.begin(), Incoming.end() - in[1].cbBuffer);
    else
        Incoming.clear();
    if (FAILED(status))
    {
        Error = status;
        return false;
    }
    // CONTINUE_NEEDED: a renegotiation goes on with the server's next handshake records
    InPostHandshake = status == SEC_I_CONTINUE_NEEDED;
    return true;
}

// Decrypts every complete record in Incoming into Plain. False on a TLS failure (Error).
bool Session::DecryptAvailable()
{
    while (!Incoming.empty() && !Closed)
    {
        if (InPostHandshake)
        {
            const size_t before = Incoming.size();
            if (!PostHandshake())
                return false;
            if (InPostHandshake && Incoming.size() == before)
                return true; // wait for more of the handshake message
            continue;
        }
        SecBuffer buffers[4] = {{static_cast<unsigned long>(Incoming.size()), SECBUFFER_DATA, Incoming.data()},
                                {0, SECBUFFER_EMPTY, nullptr},
                                {0, SECBUFFER_EMPTY, nullptr},
                                {0, SECBUFFER_EMPTY, nullptr}};
        SecBufferDesc desc{SECBUFFER_VERSION, 4, buffers};
        const SECURITY_STATUS status = DecryptMessage(&Context, &desc, 0, nullptr);
        if (status == SEC_E_INCOMPLETE_MESSAGE)
            return true; // wait for the rest of the record
        if (status != SEC_E_OK && status != SEC_I_RENEGOTIATE && status != SEC_I_CONTEXT_EXPIRED)
        {
            Error = status;
            return false;
        }
        // Decrypted in place: take the plaintext, then keep only the bytes after this record. A
        // close_notify carries no data (Windows leaves the alert bytes in the data buffer).
        size_t extra = 0;
        for (const SecBuffer& buffer : buffers)
        {
            if (buffer.BufferType == SECBUFFER_DATA && buffer.cbBuffer != 0 && status != SEC_I_CONTEXT_EXPIRED)
            {
                if (PlainOffset != 0 && PlainOffset == Plain.size())
                {
                    Plain.clear();
                    PlainOffset = 0;
                }
                const BYTE* data = static_cast<const BYTE*>(buffer.pvBuffer);
                Plain.insert(Plain.end(), data, data + buffer.cbBuffer);
            }
            else if (buffer.BufferType == SECBUFFER_EXTRA)
                extra = buffer.cbBuffer;
        }
        Incoming.erase(Incoming.begin(), Incoming.end() - extra);
        if (status == SEC_I_CONTEXT_EXPIRED)
        {
            Closed = true; // close_notify
            return true;
        }
        if (status == SEC_I_RENEGOTIATE)
        {
            if (extra == 0)
                continue; // nothing for the handshake to read
            const size_t before = Incoming.size();
            if (!PostHandshake())
                return false;
            if (Incoming.size() == before)
                return true; // nothing consumed: wait for more data instead of spinning
        }
    }
    return true;
}

int Session::Read(void* buffer, int size)
{
    Error = Failure;
    if (Failure != 0)
        return -1;
    if (!SecIsValidHandle(&Context))
    {
        Error = WSAENOTCONN;
        return -1;
    }
    for (;;)
    {
        if (Pending() > 0)
        {
            const int n = (std::min)(size, Pending());
            std::memcpy(buffer, Plain.data() + PlainOffset, static_cast<size_t>(n));
            PlainOffset += static_cast<size_t>(n);
            if (PlainOffset == Plain.size())
            {
                Plain.clear();
                PlainOffset = 0;
            }
            // decrypt what already arrived, so Pending() tells the caller about it; a failure
            // there is reported by the next call
            if (Pending() == 0 && !Incoming.empty() && !DecryptAvailable())
                Failure = Error;
            Error = 0;
            return n;
        }
        if (Closed)
            return 0;
        BYTE chunk[kReadChunk];
        const int n = recv(Socket, reinterpret_cast<char*>(chunk), sizeof(chunk), 0);
        if (n == 0)
            return 0; // the connection closed without close_notify
        if (n < 0)
        {
            Error = WSAGetLastError();
            return -1;
        }
        Incoming.insert(Incoming.end(), chunk, chunk + n);
        if (!DecryptAvailable())
        {
            Failure = Error;
            return -1;
        }
    }
}

bool Session::Flush()
{
    while (!Outgoing.empty())
    {
        const int n = send(Socket, reinterpret_cast<const char*>(Outgoing.data()), static_cast<int>(Outgoing.size()), 0);
        if (n > 0)
        {
            Outgoing.erase(Outgoing.begin(), Outgoing.begin() + n);
            continue;
        }
        Error = WSAGetLastError();
        return false;
    }
    return true;
}

int Session::Write(const void* data, int size)
{
    Error = Failure;
    if (Failure != 0)
        return -1;
    if (!SecIsValidHandle(&Context))
    {
        Error = WSAENOTCONN;
        return -1;
    }
    if (!Outgoing.empty())
    {
        // the caller repeats the write that was half sent: finish that record first
        if (!Flush())
            return -1;
        const int done = OutgoingPlain;
        OutgoingPlain = 0;
        if (done > 0)
            return done;
        // only TLS messages of our own were queued: go on with the caller's data
    }
    if (size <= 0)
        return 0;
    const int take = (std::min)(size, static_cast<int>(Sizes.cbMaximumMessage));
    Outgoing.resize(Sizes.cbHeader + static_cast<size_t>(take) + Sizes.cbTrailer);
    std::memcpy(Outgoing.data() + Sizes.cbHeader, data, static_cast<size_t>(take));
    SecBuffer buffers[4] = {{Sizes.cbHeader, SECBUFFER_STREAM_HEADER, Outgoing.data()},
                            {static_cast<unsigned long>(take), SECBUFFER_DATA, Outgoing.data() + Sizes.cbHeader},
                            {Sizes.cbTrailer, SECBUFFER_STREAM_TRAILER, Outgoing.data() + Sizes.cbHeader + take},
                            {0, SECBUFFER_EMPTY, nullptr}};
    SecBufferDesc desc{SECBUFFER_VERSION, 4, buffers};
    const SECURITY_STATUS status = EncryptMessage(&Context, 0, &desc, 0);
    if (status != SEC_E_OK)
    {
        Outgoing.clear();
        Error = status;
        return -1;
    }
    Outgoing.resize(buffers[0].cbBuffer + buffers[1].cbBuffer + buffers[2].cbBuffer);
    if (Flush())
        return take;
    if (Error == WSAEWOULDBLOCK)
    {
        OutgoingPlain = take; // returned when the caller repeats this write
        return -1;
    }
    Outgoing.clear();
    return -1;
}

void Session::Shutdown()
{
    if (SecIsValidHandle(&Context) && Socket != INVALID_SOCKET)
    {
        DWORD type = SCHANNEL_SHUTDOWN;
        SecBuffer token{sizeof(type), SECBUFFER_TOKEN, &type};
        SecBufferDesc tokenDesc{SECBUFFER_VERSION, 1, &token};
        if (ApplyControlToken(&Context, &tokenDesc) == SEC_E_OK)
        {
            SecBuffer out[1] = {{0, SECBUFFER_TOKEN, nullptr}};
            SecBufferDesc outDesc{SECBUFFER_VERSION, 1, out};
            DWORD attributes = 0;
            const SECURITY_STATUS status = InitializeSecurityContextW(Credential, &Context, Host.empty() ? nullptr : const_cast<LPWSTR>(Host.c_str()),
                                                                      kRequest, 0, 0, nullptr, 0, nullptr, &outDesc, &attributes, nullptr);
            if (SUCCEEDED(status) && out[0].cbBuffer != 0 && out[0].pvBuffer != nullptr)
            {
                SetTimeouts(Socket, 2000); // best effort, never a hang on a blocking socket
                send(Socket, static_cast<const char*>(out[0].pvBuffer), static_cast<int>(out[0].cbBuffer), 0);
                SetTimeouts(Socket, 0);
            }
            if (out[0].pvBuffer != nullptr)
                FreeContextBuffer(out[0].pvBuffer);
        }
    }
    Free();
}

bool Session::Resumed() const
{
    SecPkgContext_SessionInfo info{};
    return SecIsValidHandle(&Context) &&
           QueryContextAttributesW(const_cast<CtxtHandle*>(&Context), SECPKG_ATTR_SESSION_INFO, &info) == SEC_E_OK &&
           (info.dwFlags & SSL_SESSION_RECONNECT) != 0;
}

bool Session::PeerCertificates(std::vector<BYTE>& leaf, std::vector<BYTE>& chain) const
{
    leaf.clear();
    chain.clear();
    PCCERT_CONTEXT certificate = nullptr;
    if (!SecIsValidHandle(&Context) ||
        QueryContextAttributesW(const_cast<CtxtHandle*>(&Context), SECPKG_ATTR_REMOTE_CERT_CONTEXT, &certificate) != SEC_E_OK ||
        certificate == nullptr)
        return false;
    leaf.assign(certificate->pbCertEncoded, certificate->pbCertEncoded + certificate->cbCertEncoded);
    if (certificate->hCertStore != nullptr)
    {
        CRYPT_DATA_BLOB blob{};
        if (CertSaveStore(certificate->hCertStore, X509_ASN_ENCODING | PKCS_7_ASN_ENCODING, CERT_STORE_SAVE_AS_PKCS7,
                          CERT_STORE_SAVE_TO_MEMORY, &blob, 0) &&
            blob.cbData != 0)
        {
            chain.resize(blob.cbData);
            blob.pbData = chain.data();
            if (!CertSaveStore(certificate->hCertStore, X509_ASN_ENCODING | PKCS_7_ASN_ENCODING, CERT_STORE_SAVE_AS_PKCS7,
                               CERT_STORE_SAVE_TO_MEMORY, &blob, 0))
                chain.clear();
            else
                chain.resize(blob.cbData);
        }
    }
    CertFreeCertificateContext(certificate);
    return !leaf.empty();
}

std::string Session::Protocol() const
{
    SecPkgContext_ConnectionInfo info{};
    if (!SecIsValidHandle(&Context) ||
        QueryContextAttributesW(const_cast<CtxtHandle*>(&Context), SECPKG_ATTR_CONNECTION_INFO, &info) != SEC_E_OK)
        return "TLS";
    if (info.dwProtocol & SP_PROT_TLS1_3_CLIENT)
        return "TLSv1.3";
    if (info.dwProtocol & SP_PROT_TLS1_2_CLIENT)
        return "TLSv1.2";
    if (info.dwProtocol & SP_PROT_TLS1_1_CLIENT)
        return "TLSv1.1";
    if (info.dwProtocol & SP_PROT_TLS1_0_CLIENT)
        return "TLSv1.0";
    return "TLS";
}

std::string Session::Cipher() const
{
    SecPkgContext_CipherInfo info{};
    info.dwVersion = SECPKGCONTEXT_CIPHERINFO_V1;
    if (!SecIsValidHandle(&Context) ||
        QueryContextAttributesW(const_cast<CtxtHandle*>(&Context), SECPKG_ATTR_CIPHER_INFO, &info) != SEC_E_OK)
        return std::string();
    std::string name;
    for (const wchar_t* c = info.szCipherSuite; *c != 0 && c < info.szCipherSuite + SZ_ALG_MAX_SIZE; ++c)
        name += static_cast<char>(*c < 0x80 ? *c : '?'); // cipher suite names are ASCII
    return name;
}

int Session::CipherBits() const
{
    SecPkgContext_ConnectionInfo info{};
    if (!SecIsValidHandle(&Context) ||
        QueryContextAttributesW(const_cast<CtxtHandle*>(&Context), SECPKG_ATTR_CONNECTION_INFO, &info) != SEC_E_OK)
        return 0;
    return static_cast<int>(info.dwCipherStrength);
}

std::wstring StatusText(long status)
{
    wchar_t* text = nullptr;
    const DWORD length = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                                        nullptr, static_cast<DWORD>(status), 0, reinterpret_cast<wchar_t*>(&text), 0, nullptr);
    std::wstring result;
    if (length != 0 && text != nullptr)
    {
        result.assign(text, length);
        while (!result.empty() && (result.back() == L'\r' || result.back() == L'\n' || result.back() == L' '))
            result.pop_back();
    }
    if (text != nullptr)
        LocalFree(text);
    return result;
}

} // namespace ftp_tls
