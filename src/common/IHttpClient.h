// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include "SalWinTypes.h"

typedef void* HHTTPSESSION;
typedef void* HHTTPREQUEST;

class IHttpClient
{
public:
    virtual ~IHttpClient() = default;

    virtual DWORD CheckConnectivity() = 0;

    virtual HHTTPSESSION OpenSession(const wchar_t* userAgent, DWORD& error) = 0;

    virtual HHTTPREQUEST OpenUrl(HHTTPSESSION session, const wchar_t* url, const wchar_t* headers,
                                 DWORD& error) = 0;

    virtual bool QueryStatusCode(HHTTPREQUEST request, DWORD& statusCode) = 0;

    virtual bool Read(HHTTPREQUEST request, void* buffer, DWORD size, DWORD& read, DWORD& error) = 0;

    virtual void Close(void* handle) = 0;

    virtual std::wstring DescribeError(DWORD error) = 0;
};

IHttpClient* GetWin32HttpClient();
