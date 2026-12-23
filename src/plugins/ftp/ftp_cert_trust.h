// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

bool FTPVerifyServerCertificate(BYTE* pCert, int certLen, std::wstring& errorText, const wchar_t* host);

bool FTPShowServerCertificate(HWND hParent, BYTE* pCertData, int CertDataLen, BYTE* pPKCS7Cert, int PKCS7CertLen,
                              const wchar_t* pTitle);
