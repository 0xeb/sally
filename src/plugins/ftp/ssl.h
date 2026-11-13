// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// FTPS uses Windows' own TLS (SChannel, ftp_tls.h); certificates are checked with CryptoAPI.
#include "ftp_tls.h"
#ifndef __in
#define __in
#define __out_ecount(x)
#endif

//#include <CryptDlg.h>
#include <cryptuiapi.h>

#define SSLCONERR_NOERROR 0        // no error (also when SSL is not used)
#define SSLCONERR_CANRETRY 1       // unable to encrypt connection + retrying can help
#define SSLCONERR_DONOTRETRY 2     // unable to encrypt connection + it has no sense to retry
#define SSLCONERR_UNVERIFIEDCERT 3 // server's certificate was not verified nor previously accepted by user

class CCertificate
{
public:
    CCertificate(BYTE* pDERCert, int DERCertLen, BYTE* pPKCS7Cert, int PKCS7CertLen, bool bValid, const wchar_t* host);
    LONG AddRef();
    LONG Release();
    void ShowCertificate(HWND hParent);
    bool CheckCertificate(std::wstring& errorText);

    // NOTE: the method modifies certificate data, the caller must ensure the data are not used
    //        simultaneously in another thread (ideally call it while this is the only reference to the object)
    void SetVerified(bool verified) { bVerified = verified; };

    bool IsSame(BYTE* pDERCert, int DERCertLen, BYTE* pPKCS7Cert, int PKCS7CertLen);
    bool IsVerified() { return bVerified; };
    bool IsGood() const { return bDataValid; }
    LPCWSTR GetHostName() { return Host.c_str(); };

private:
    ~CCertificate();

    LONG nRefCount;
    BYTE *pDERData, *pPKCS7Data;
    int nDERDataLen, nPKCS7DataLen;
    bool bDataValid; // construction owns a complete leaf and optional chain
    bool bVerified; // false when accepted once, true if verified and valid
    std::wstring Host;
};

class CCertificateErrDialog : public CCenteredDialog
{
protected:
    const wchar_t* ErrorStr;

public:
    CCertificateErrDialog(HWND hParent, const wchar_t* errorStr);

protected:
    virtual INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
};

// Prepares the shared Windows TLS credential (once); false with 'errorID' when Windows cannot.
bool InitSSL(int logUID, int* errorID);
void FreeSSL();
