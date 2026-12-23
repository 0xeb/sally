// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifdef SALLY_WORKER_CORE_STANDALONE
#include "common/WorkerCoreStandalone.h"
#else
#include "precomp.h"
#endif

#include "IHttpClient.h"

#include <wininet.h>

namespace
{
class Win32HttpClient : public IHttpClient
{
public:
    DWORD CheckConnectivity() override { return InternetAttemptConnect(0); }

    HHTTPSESSION OpenSession(const wchar_t* userAgent, DWORD& error) override
    {
        HINTERNET session = InternetOpenW(userAgent, INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
        error = session == NULL ? GetLastError() : ERROR_SUCCESS;
        return session;
    }

    HHTTPREQUEST OpenUrl(HHTTPSESSION session, const wchar_t* url, const wchar_t* headers, DWORD& error) override
    {
        HINTERNET request = InternetOpenUrlW(static_cast<HINTERNET>(session), url, headers, headers != NULL ? (DWORD)-1 : 0,
                                             INTERNET_FLAG_DONT_CACHE | INTERNET_FLAG_RELOAD |
                                                 INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_PRAGMA_NOCACHE |
                                                 INTERNET_FLAG_SECURE,
                                             0);
        error = request == NULL ? GetLastError() : ERROR_SUCCESS;
        return request;
    }

    bool QueryStatusCode(HHTTPREQUEST request, DWORD& statusCode) override
    {
        statusCode = 0;
        DWORD size = sizeof(statusCode);
        return HttpQueryInfoW(static_cast<HINTERNET>(request), HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER,
                              &statusCode, &size, NULL) != FALSE;
    }

    bool Read(HHTTPREQUEST request, void* buffer, DWORD size, DWORD& read, DWORD& error) override
    {
        read = 0;
        if (!InternetReadFile(static_cast<HINTERNET>(request), buffer, size, &read))
        {
            error = GetLastError();
            return false;
        }
        error = ERROR_SUCCESS;
        return true;
    }

    void Close(void* handle) override
    {
        if (handle != NULL)
            InternetCloseHandle(static_cast<HINTERNET>(handle));
    }

    std::wstring DescribeError(DWORD error) override
    {
        wchar_t* allocated = NULL;
        const DWORD count = FormatMessageW(
            FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_HMODULE | FORMAT_MESSAGE_IGNORE_INSERTS,
            GetModuleHandleW(L"wininet.dll"), error, 0, reinterpret_cast<wchar_t*>(&allocated), 0, NULL);
        if (count == 0 || allocated == NULL)
            return L"Unable to get error message";
        std::wstring text;
        try
        {
            text.assign(allocated, count);
        }
        catch (const std::bad_alloc&)
        {
            LocalFree(allocated);
            return L"Unable to allocate error message";
        }
        LocalFree(allocated);
        while (!text.empty() && (text.back() == L'\n' || text.back() == L'\r' || text.back() == L' '))
            text.pop_back();
        return text;
    }
};

Win32HttpClient g_win32HttpClient;
}

IHttpClient* GetWin32HttpClient()
{
    return &g_win32HttpClient;
}
