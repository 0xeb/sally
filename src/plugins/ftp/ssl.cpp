// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include <limits>
#include <mutex>

#ifndef CERT_VERIFY_REV_SERVER_OCSP_FLAG
#define CERT_VERIFY_REV_SERVER_OCSP_FLAG 8 // defined in SDK's newer than 2003
#endif

// Every FTPS connection shares one Windows TLS credential: Windows resumes a TLS session (which FTP
// servers expect for data connections) only under the same credential.
static ftp_tls::Credentials TlsCredentials;
static std::mutex TlsCredentialsLock;

// Windows reports protocol and cipher suite names as ASCII.
static BOOL DecodeSSLLibraryText(const char* bytes, std::wstring& text) noexcept
{
    return FtpDecodeLocalText(bytes != NULL ? bytes : "", text);
}

static void LogSSLFormatted(int logUID, BOOL addTime, const wchar_t* format, ...) noexcept
{
    va_list args;
    va_start(args, format);
    try
    {
        std::wstring message = SPLFormatStringOwnedV(format, args);
        if (!message.empty())
            Logs.LogMessage(logUID, message.c_str(), -1, addTime);
    }
    catch (...)
    {
        // Diagnostics are best effort and must never escape a socket callback.
    }
    va_end(args);
}

static void LogSSLResource(int logUID, int resourceID, BOOL addTime, ...) noexcept
{
    va_list args;
    va_start(args, addTime);
    try
    {
        const std::wstring format = LangStr(resourceID);
        std::wstring message = SPLFormatStringOwnedV(format.c_str(), args);
        if (!message.empty())
            Logs.LogMessage(logUID, message.c_str(), -1, addTime);
    }
    catch (...)
    {
        // Diagnostics are best effort and must never escape a socket callback.
    }
    va_end(args);
}

static void LogSSLAlgorithm(int logUID, const char* versionBytes, const char* cipherBytes,
                            int bits) noexcept
{
    std::wstring version;
    std::wstring cipher;
    DecodeSSLLibraryText(versionBytes, version);
    DecodeSSLLibraryText(cipherBytes, cipher);
    LogSSLResource(logUID, IDS_SSL_LOG_ALGO, FALSE, version.c_str(), cipher.c_str(), bits);
}

static void AddNewLine(std::wstring& text)
{
    if (!text.empty() && text.back() != L'\n' && text.back() != L'\r')
        text += L'\n';
} /* AddNewLine */

static void CopyCertificatePolicyError(std::wstring& text, DWORD error)
{
    text = SPLGetErrorTextOwned(SalamanderGeneral, error);
}

static bool CheckCertificate(BYTE* pCert, int certLen, std::wstring& errorText,
                             const wchar_t* host)
{
    CALL_STACK_MESSAGE4("CheckCertificate(0x%p, %d, %ls)", pCert, certLen, host);
    CERT_CHAIN_PARA ChainPara;
    PCCERT_CHAIN_CONTEXT pChainContext = NULL;
    CERT_CHAIN_POLICY_PARA PolicyPara;
    CERT_CHAIN_POLICY_STATUS PolicyStatus;
    HTTPSPolicyCallbackData polHttps;
    PCCERT_CONTEXT pCertContext = CertCreateCertificateContext(X509_ASN_ENCODING | PKCS_7_ASN_ENCODING, pCert, certLen);
    errorText.clear();
    if (!pCertContext)
    {
        CopyCertificatePolicyError(errorText, GetLastError());
        return false;
    }

    bool checkRevocation = true;

CHECK_CERT_AGAIN:

    memset(&ChainPara, 0, sizeof(ChainPara));
    ChainPara.cbSize = sizeof(ChainPara);
    if (!CertGetCertificateChain(NULL,
                                 pCertContext,
                                 NULL,
                                 NULL,
                                 &ChainPara,
                                 (checkRevocation ? CERT_CHAIN_REVOCATION_CHECK_CHAIN : 0) | // Revocation checking is done on all of the certificates in every chain.
                                     CERT_CHAIN_CACHE_END_CERT |                             // When this flag is set, the end certificate is cached, which might speed up the chain-building process. By default, the end certificate is not cached, and it would need to be verified each time a chain is built for it.
                                     CERT_CHAIN_DISABLE_AUTH_ROOT_AUTO_UPDATE,               // Inhibits the auto update of third-party roots from the Windows Update Web Server
                                 NULL,
                                 &pChainContext))
    {
        CopyCertificatePolicyError(errorText, GetLastError());
        CertFreeCertificateContext(pCertContext);
        return false;
    }
    memset(&polHttps, 0, sizeof(HTTPSPolicyCallbackData));
    polHttps.cbStruct = sizeof(HTTPSPolicyCallbackData);
    polHttps.dwAuthType = AUTHTYPE_SERVER;
    polHttps.fdwChecks = 0;
    polHttps.pwszServerName = const_cast<wchar_t*>(host != NULL ? host : L"");

    memset(&PolicyPara, 0, sizeof(PolicyPara));
    PolicyPara.cbSize = sizeof(PolicyPara);
    PolicyPara.pvExtraPolicyPara = &polHttps;

    memset(&PolicyStatus, 0, sizeof(PolicyStatus));
    PolicyStatus.cbSize = sizeof(PolicyStatus);

    if (!CertVerifyCertificateChainPolicy(CERT_CHAIN_POLICY_SSL,
                                          pChainContext, &PolicyPara, &PolicyStatus))
    {
        CopyCertificatePolicyError(errorText, GetLastError());
        CertFreeCertificateChain(pChainContext);
        CertFreeCertificateContext(pCertContext);
        return false;
    }

    bool ok = true;

    if (PolicyStatus.dwError)
    {
        if (checkRevocation && PolicyStatus.dwError == CRYPT_E_NO_REVOCATION_CHECK)
        { // The revocation function was unable to check revocation for the certificate. OK, so try it without checking revocation (MS probably also skips it because they accept the same certificate at the same time on the same machine).
            CertFreeCertificateChain(pChainContext);
            pChainContext = NULL;
            checkRevocation = false;
            goto CHECK_CERT_AGAIN;
        }
        else
        {
            ok = false;
            CopyCertificatePolicyError(errorText, PolicyStatus.dwError);
        }
    }
    int res = CertVerifyTimeValidity(NULL, pCertContext->pCertInfo);
    if (res != 0)
    {
        ok = false;
        AddNewLine(errorText);
        errorText += LangStr((res < 0) ? IDS_SSL_ERR_NOTYETVALID : IDS_SSL_ERR_EXPIRED).c_str();
    }
    // Whatever flag is used, revokation check fails on most servers :-/
    /*int i;
  for (i = 0; i < pChainContext->cChain; i++)
  {
    CERT_REVOCATION_STATUS  revStat;

    revStat.cbSize = sizeof(CERT_REVOCATION_STATUS);
    if (!CertVerifyRevocation(X509_ASN_ENCODING,
                              CERT_CONTEXT_REVOCATION_TYPE,
                              1,
                              (void**)&pChainContext->rgpChain[i]->rgpElement[0]->pCertContext,
                              //CERT_VERIFY_CACHE_ONLY_BASED_REVOCATION/
                              CERT_VERIFY_REV_SERVER_OCSP_FLAG
                              //CERT_VERIFY_REV_CHAIN_FLAG,
                              NULL,
                              &revStat))
    {
      ok = false;
      AddNewLine(buf, maxlen);
      CopyCertificatePolicyError(buf, maxlen, revStat.dwError);
      break;
    }
  }*/

    CertFreeCertificateChain(pChainContext);
    CertFreeCertificateContext(pCertContext);
    return ok;
} /* CheckCertificate */

static bool ViewCertificate(HWND hParent, BYTE* pCertData, int CertDataLen, BYTE* pPKCS7Cert, int PKCS7CertLen, LPCWSTR pTitle)
{
    CALL_STACK_MESSAGE5("ViewCertificate(0x%p, 0x%p, %d, %ls)", hParent, pCertData, CertDataLen, pTitle);
    CRYPTUI_VIEWCERTIFICATE_STRUCTW cvi;
    PCCERT_CONTEXT pCertContext = CertCreateCertificateContext(X509_ASN_ENCODING | PKCS_7_ASN_ENCODING, pCertData, CertDataLen);
    if (!pCertContext)
    {
        const std::wstring errText = SPLGetErrorTextOwned(SalamanderGeneral, GetLastError());
        const wchar_t* errStr = errText.c_str();
        SalamanderGeneral->SalMessageBox(hParent, errStr, SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_FTPPLUGINTITLE).c_str(), MB_OK | MB_ICONSTOP);
        return false;
    }

    // Put all other certificates provided by the server, possibly untrusted, to hCertStore
    CRYPT_INTEGER_BLOB blob = {(DWORD)PKCS7CertLen, pPKCS7Cert};
    HCERTSTORE hCertStore = CertOpenStore(CERT_STORE_PROV_PKCS7, PKCS_7_ASN_ENCODING, NULL, 0, &blob);

    memset(&cvi, 0, sizeof(cvi));
    cvi.dwSize = sizeof(cvi);
    cvi.hwndParent = hParent;
    cvi.dwFlags = CRYPTUI_DISABLE_EDITPROPERTIES;
    cvi.szTitle = pTitle;
    cvi.pCertContext = pCertContext;
    if (hCertStore)
    {
        cvi.cStores = 1;
        cvi.rghStores = &hCertStore;
    }

    if (!CryptUIDlgViewCertificateW(&cvi, NULL))
    {
        DWORD err = GetLastError();
        if (ERROR_CANCELLED != err)
        {
            const std::wstring errText = SPLGetErrorTextOwned(SalamanderGeneral, err);
            const wchar_t* errStr = errText.c_str();
            CertFreeCertificateContext(pCertContext);
            if (hCertStore)
                CertCloseStore(hCertStore, CERT_CLOSE_STORE_FORCE_FLAG);
            SalamanderGeneral->SalMessageBox(hParent, errStr, SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_FTPPLUGINTITLE).c_str(), MB_OK | MB_ICONSTOP);
            return false;
        }
    }
    if (hCertStore)
        CertCloseStore(hCertStore, CERT_CLOSE_STORE_FORCE_FLAG);
    CertFreeCertificateContext(pCertContext);
    return true;
} /* ViewCertificate */

BOOL CSocket::EncryptSocket(int logUID, int* sslErrorOccured, CCertificate** unverifiedCert,
                            int* errorID, std::string* errorText, CSocket* conForReuse)
{
    CALL_STACK_MESSAGE3("CSocket::EncryptSocket(%d, , , , , , 0x%p)", logUID, conForReuse);
    if (errorID != NULL)
        *errorID = -1;
    if (errorText != NULL)
        errorText->clear();
    if (unverifiedCert != NULL)
        *unverifiedCert = NULL;
    if (sslErrorOccured != NULL)
        *sslErrorOccured = SSLConn != NULL ? SSLCONERR_NOERROR : SSLCONERR_DONOTRETRY;
    if (SSLConn != NULL)
        return TRUE; // socket has already been encrypted
    if (!TlsCredentials.Ready())
        return FALSE;

    ftp_tls::Session* session = NULL;
    try
    {
        session = new ftp_tls::Session;
    }
    catch (const std::bad_alloc&)
    {
        session = NULL;
    }
    if (session == NULL)
    {
        Logs.LogMessage(logUID, LangStr(IDS_SSL_ERR_NEW_LOG).c_str(), -1, TRUE);
        if (errorID != NULL)
            *errorID = IDS_SSL_ERR_NEW;
        return FALSE;
    }
    // The handshake runs on a blocking socket (with a timeout); the socket returns to window
    // messages afterwards.
    HWND hWnd = SocketsThread->GetHiddenWindow();
    u_long blocking = 0;
    FTPSelectSocketWindowEvents(Socket, hWnd, 0, 0);
    ioctlsocket(Socket, FIONBIO, &blocking);

    // A data connection belongs to its control connection's server: it uses that host name, for
    // SNI, for reusing the control connection's TLS session (Windows reuses a session for the same
    // credential and name) and for checking the certificate. SNI takes the ASCII (IDNA) form.
    const BOOL testReuseSSLSession = conForReuse != NULL && conForReuse->SSLConn != NULL && conForReuse->ReuseSSLSession != 2 /* no */;
    const CSocket* server = conForReuse != NULL ? conForReuse : this;
    const std::wstring& certificateHost = server->HostAddress;
    std::wstring sniHost(server->HostAddressWire.begin(), server->HostAddressWire.end());
    if (sniHost.empty())
        sniHost = certificateHost;
    SECURITY_STATUS status;
    {
        CALL_STACK_MESSAGE1("CSocket::EncryptSocket::Handshake()");
        status = session->Handshake(Socket, sniHost, TlsCredentials, 60000);
    }
    if (status != SEC_E_OK)
    {
        const std::wstring reason = ftp_tls::StatusText(status);
        LogSSLResource(logUID, IDS_SSL_ERR_CONNECT_LOG, TRUE, static_cast<unsigned int>(status), reason.c_str());
        if (errorID != NULL)
            *errorID = IDS_SSL_ERR_CONNECT;
        if (errorText != NULL)
        {
            std::string reasonBytes;
            if (!FtpEncodeLocalText(reason.c_str(), reasonBytes))
                reasonBytes.clear();
            if (!FTPFormatString(*errorText, LoadStr(IDS_SSL_ERR_CONNECT_ERR), static_cast<unsigned int>(status), reasonBytes.c_str()))
                errorText->clear();
        }
        delete session;
        if (sslErrorOccured != NULL)
            *sslErrorOccured = SSLCONERR_CANRETRY;
        return FALSE;
    }

    if (testReuseSSLSession)
    {
        if (session->Resumed())
        {
            Logs.LogMessage(logUID, L"SSL INFO: SSL session reused for data-connection\r\n", -1);
            if (conForReuse->ReuseSSLSession == 0 /* try */)
                conForReuse->ReuseSSLSession = 1 /* yes */;
        }
        else if (conForReuse->ReuseSSLSession == 0 /* try */) // do not try again for future data-connections
        {
            Logs.LogMessage(logUID, L"SSL INFO: SSL session was NOT reused, will not try for future data-connections...\r\n", -1);
            conForReuse->ReuseSSLSession = 2 /* no */;
        }
        else // reuse worked before: the session expired in the server's cache, reconnect the control connection
        {
            Logs.LogMessage(logUID, L"SSL INFO: SSL session was NOT reused, it has expired in server session cache, reconnect of control connection is needed...\r\n", -1);
            conForReuse->ReuseSSLSessionFailed = TRUE;
        }
    }

    auto certificateFailure = [&](DWORD error) -> BOOL
    {
        if (errorID != NULL)
            *errorID = IDS_SSL_ERR_CONNECT;
        if (errorText != NULL && !FTPGetErrorText(error, *errorText))
            errorText->clear();
        const std::wstring message = SPLGetErrorTextOwned(SalamanderGeneral, error);
        LogSSLFormatted(logUID, TRUE, L"SSL ERROR: %s\r\n", message.c_str());
        session->Shutdown();
        delete session;
        if (sslErrorOccured != NULL)
            *sslErrorOccured = SSLCONERR_DONOTRETRY;
        SetLastError(error);
        return FALSE;
    };
    std::vector<BYTE> leaf, chain;
    if (!session->PeerCertificates(leaf, chain))
        return certificateFailure(ERROR_INVALID_DATA);
    BYTE* DERCert = leaf.data();
    const int DERCertLen = static_cast<int>(leaf.size());
    BYTE* PKCS7Cert = chain.empty() ? NULL : chain.data();
    const int PKCS7CertLen = static_cast<int>(chain.size());
    if (PCCERT_CONTEXT parsed = CertCreateCertificateContext(X509_ASN_ENCODING, DERCert, DERCertLen))
    {
        std::wstring name(CertNameToStrW(X509_ASN_ENCODING, &parsed->pCertInfo->Subject, CERT_X500_NAME_STR, NULL, 0), L'\0');
        name.resize(CertNameToStrW(X509_ASN_ENCODING, &parsed->pCertInfo->Subject, CERT_X500_NAME_STR, name.data(), static_cast<DWORD>(name.size())) - 1);
        LogSSLResource(logUID, IDS_SSL_LOG_SUBJECT, FALSE, name.c_str());
        name.assign(CertNameToStrW(X509_ASN_ENCODING, &parsed->pCertInfo->Issuer, CERT_X500_NAME_STR, NULL, 0), L'\0');
        name.resize(CertNameToStrW(X509_ASN_ENCODING, &parsed->pCertInfo->Issuer, CERT_X500_NAME_STR, name.data(), static_cast<DWORD>(name.size())) - 1);
        LogSSLResource(logUID, IDS_SSL_LOG_ISSUER, FALSE, name.c_str());
        CertFreeCertificateContext(parsed);
    }

    auto makeCertificate = [&](bool verified) -> CCertificate*
    {
        CCertificate* certificate = NULL;
        try
        {
            certificate = new CCertificate(DERCert, DERCertLen, PKCS7Cert, PKCS7CertLen, verified, certificateHost.c_str());
        }
        catch (const std::bad_alloc&)
        {
            return NULL;
        }
        if (certificate != NULL && !certificate->IsGood())
        {
            certificate->Release();
            return NULL;
        }
        return certificate;
    };

    LogSSLAlgorithm(logUID, session->Protocol().c_str(), session->Cipher().c_str(), session->CipherBits());

    BOOL certAcceptedOrVerified = FALSE;
    if (pCertificate)
    {
        if (pCertificate->IsSame(DERCert, DERCertLen, PKCS7Cert, PKCS7CertLen))
        {
            Logs.LogMessage(logUID, LangStr(pCertificate->IsVerified() ? IDS_SSL_LOG_CERTVERIFIED : IDS_SSL_LOG_CERTACCEPTED).c_str(), -1, TRUE);
            certAcceptedOrVerified = TRUE;
        }
        else // the certificate has changed
        {
            Logs.LogMessage(logUID, LangStr(IDS_SSL_LOG_CERTCHANGED).c_str(), -1, TRUE);
            pCertificate->Release();
            pCertificate = NULL;
        }
    }
    if (!certAcceptedOrVerified)
    {
        std::wstring certificateError;
        if (CheckCertificate(DERCert, DERCertLen, certificateError, certificateHost.c_str()))
        {
            Logs.LogMessage(logUID, LangStr(IDS_SSL_LOG_CERTVERIFIED).c_str(), -1, TRUE);
            pCertificate = makeCertificate(true);
            if (pCertificate == NULL)
                return certificateFailure(ERROR_NOT_ENOUGH_MEMORY);
            certAcceptedOrVerified = TRUE;
        }
        else
        {
            if (errorText != NULL && !FtpEncodeLocalText(certificateError.c_str(), *errorText))
                errorText->clear();
            Logs.LogMessage(logUID, LangStr(IDS_SSL_LOG_CERTNOTVERIFIED).c_str(), -1, TRUE);
        }
    }
    if (!certAcceptedOrVerified)
    {
        // Neither verified nor accepted by the user earlier: the user decides before this socket is used.
        if (unverifiedCert != NULL)
        {
            *unverifiedCert = makeCertificate(false);
            if (*unverifiedCert == NULL)
                return certificateFailure(ERROR_NOT_ENOUGH_MEMORY);
        }
        else
        {
            session->Shutdown();
            delete session;
            if (sslErrorOccured != NULL)
                *sslErrorOccured = SSLCONERR_UNVERIFIEDCERT;
            return FALSE;
        }
    }
    FTPSelectSocketWindowEvents(Socket, hWnd, Msg, FD_READ | FD_CLOSE | FD_WRITE);
    SSLConn = session;
    // bytes that came with the end of the handshake are already decrypted: no FD_READ comes for them
    if (session->Pending() > 0)
        PostMessage(hWnd, Msg, (WPARAM)Socket, FD_READ);
    if (sslErrorOccured != NULL)
        *sslErrorOccured = SSLCONERR_NOERROR;
    return TRUE;
}

void FreeSSL()
{
    std::lock_guard<std::mutex> lock(TlsCredentialsLock);
    TlsCredentials.Release();
}

bool InitSSL(int logUID, int* errorID)
{
    if (errorID != NULL)
        *errorID = -1;
    CALL_STACK_MESSAGE2("InitSSL(%d,)", logUID);
    std::lock_guard<std::mutex> lock(TlsCredentialsLock);
    if (TlsCredentials.Ready())
        return true;
    const SECURITY_STATUS status = TlsCredentials.Acquire();
    if (status == SEC_E_OK)
        return true;
    if (errorID != NULL)
        *errorID = IDS_SSL_ERR_OPENSSLNOTFOUND;
    Logs.LogMessage(logUID, LangStr(IDS_SSL_ERR_OPENSSLNOTFOUND).c_str(), -1);
    LogSSLFormatted(logUID, FALSE, L" (0x%08X %s)\r\n", static_cast<unsigned int>(status), ftp_tls::StatusText(status).c_str());
    return false;
} /* InitSSL */

//////////////////////// CCertificateErrDialog ////////////////////////
CCertificateErrDialog::CCertificateErrDialog(HWND hParent, const wchar_t* errorStr)
    : CCenteredDialog(HLanguage, IDD_CERTIFICATE, hParent), ErrorStr(errorStr)
{
}

INT_PTR CCertificateErrDialog::DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CCertificateErrDialog::DialogProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    switch (uMsg)
    {
    case WM_INITDIALOG:
        SetDlgItemTextW(HWindow, IDT_CERTIFICATE_ERROR, ErrorStr);
        break;
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDB_CERTIFICATE_VIEW:
            if (HIWORD(wParam) == BN_CLICKED)
            {
                EndDialog(HWindow, IDB_CERTIFICATE_VIEW);
            }
            break;
        }
    }
    return CCenteredDialog::DialogProc(uMsg, wParam, lParam);
}

//////////////////////// CCertificate ////////////////////////
CCertificate::CCertificate(BYTE* pDERCert, int DERCertLen, BYTE* pPKCS7Cert, int PKCS7CertLen, bool bValid, const wchar_t* host)
{
    CALL_STACK_MESSAGE7("CCertificate::ctor(0x%p, %d, 0x%p, %d, %d, %ls)", pDERCert, DERCertLen, pPKCS7Cert, PKCS7CertLen, bValid, host);
    pDERData = NULL;
    pPKCS7Data = NULL;
    nDERDataLen = 0;
    nPKCS7DataLen = 0;
    nRefCount = 1;
    bVerified = false;
    bDataValid = false;
    if (!FtpValidCertificateBytes(pDERCert, DERCertLen, pPKCS7Cert, PKCS7CertLen) ||
        !FtpStoreWideText(host != NULL ? host : L"", Host))
        return;
    pDERData = (BYTE*)malloc(static_cast<size_t>(DERCertLen));
    if (PKCS7CertLen > 0)
        pPKCS7Data = (BYTE*)malloc(static_cast<size_t>(PKCS7CertLen));
    if (pDERData == NULL || (PKCS7CertLen > 0 && pPKCS7Data == NULL))
    {
        free(pDERData);
        free(pPKCS7Data);
        pDERData = pPKCS7Data = NULL;
        return;
    }
    memcpy(pDERData, pDERCert, static_cast<size_t>(DERCertLen));
    if (PKCS7CertLen > 0)
        memcpy(pPKCS7Data, pPKCS7Cert, static_cast<size_t>(PKCS7CertLen));
    nDERDataLen = DERCertLen;
    nPKCS7DataLen = PKCS7CertLen;
    bDataValid = true;
    bVerified = bValid;
}

CCertificate::~CCertificate()
{
    if (pDERData)
        free(pDERData);
    if (pPKCS7Data)
        free(pPKCS7Data);
}

LONG CCertificate::AddRef()
{
    return InterlockedIncrement(&nRefCount);
}

LONG CCertificate::Release()
{
    LONG ret = InterlockedDecrement(&nRefCount);

    if (!ret)
        delete this;
    return ret;
}

void CCertificate::ShowCertificate(HWND hParent)
{
    ViewCertificate(hParent, pDERData, nDERDataLen, pPKCS7Data, nPKCS7DataLen, Host.c_str());
}

bool CCertificate::CheckCertificate(std::wstring& errorText)
{
    return ::CheckCertificate(pDERData, nDERDataLen, errorText, Host.c_str());
}

bool CCertificate::IsSame(BYTE* pDERCert, int DERCertLen, BYTE* pPKCS7Cert, int PKCS7CertLen)
{
    if (!IsGood() || !FtpValidCertificateBytes(pDERCert, DERCertLen, pPKCS7Cert, PKCS7CertLen) ||
        DERCertLen != nDERDataLen)
        return false;
    // The server's own certificate decides; the chain blob Windows hands back may be encoded
    // differently for a resumed session.
    return memcmp(pDERData, pDERCert, static_cast<size_t>(nDERDataLen)) == 0;
}
