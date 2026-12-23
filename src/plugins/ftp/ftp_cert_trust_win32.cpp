// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Windows certificate-trust backend of the FTP plugin: verifies an FTPS server
// certificate with the Windows chain engine (SSL policy, validity period,
// revocation) and shows it in the system certificate viewer. Another platform
// provides the same two functions over its own trust store (qt-linux).

#include "precomp.h"
#include "ftp_cert_trust.h"

#include <cryptuiapi.h>

static void AddNewLine(std::wstring& text)
{
    if (!text.empty() && text.back() != L'\n' && text.back() != L'\r')
        text += L'\n';
} /* AddNewLine */

static void CopyCertificatePolicyError(std::wstring& text, DWORD error)
{
    text = SPLGetErrorTextOwned(SalamanderGeneral, error);
}

bool FTPVerifyServerCertificate(BYTE* pCert, int certLen, std::wstring& errorText, const wchar_t* host)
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

bool FTPShowServerCertificate(HWND hParent, BYTE* pCertData, int CertDataLen, BYTE* pPKCS7Cert, int PKCS7CertLen, LPCWSTR pTitle)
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
