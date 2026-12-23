// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifdef SALLY_WORKER_CORE_STANDALONE
#include "common/WorkerCoreStandalone.h"
#else
#include "precomp.h"
#endif

#include "INetworkResources.h"

#include <lm.h>

namespace
{
class Win32NetworkResources : public INetworkResources
{
public:
    DWORD EnumDiskConnections(NetworkConnectionScope scope, bool connectableOnly, NetworkConnectionVisitor visit,
                              void* context, void* scratch, DWORD scratchSize) override
    {
        HANDLE enumHandle = NULL;
        DWORD err = WNetOpenEnumW(scope == NetworkConnectionScope::Connected ? RESOURCE_CONNECTED : RESOURCE_REMEMBERED,
                                  RESOURCETYPE_DISK, connectableOnly ? RESOURCEUSAGE_CONNECTABLE : 0, NULL,
                                  &enumHandle);
        if (err != NO_ERROR)
            return err;
        std::vector<BYTE> owned;
        if (scratch == nullptr || scratchSize < sizeof(NETRESOURCEW))
        {
            owned.resize(16384);
            scratch = owned.data();
            scratchSize = (DWORD)owned.size();
        }
        NETRESOURCEW* records = static_cast<NETRESOURCEW*>(scratch);
        bool more = true;
        while (more)
        {
            DWORD count = 0xFFFFFFFF;
            DWORD size = scratchSize;
            err = WNetEnumResourceW(enumHandle, &count, records, &size);
            if (err != NO_ERROR || count == 0)
                break;
            for (DWORD i = 0; i < count && more; i++)
                more = visit(context, {records[i].lpLocalName, records[i].lpRemoteName, records[i].lpProvider});
        }
        WNetCloseEnum(enumHandle);
        return err == ERROR_NO_MORE_ITEMS || !more ? NO_ERROR : err;
    }

    DWORD GetConnection(const wchar_t* localName, std::wstring& remoteName) override
    {
        std::vector<wchar_t> buffer(64, L'\0');
        for (;;)
        {
            DWORD length = (DWORD)buffer.size();
            const DWORD result = WNetGetConnectionW(localName, buffer.data(), &length);
            if (result == ERROR_MORE_DATA && length > buffer.size())
            {
                buffer.assign(length, L'\0');
                continue;
            }
            if (result == NO_ERROR)
                remoteName.assign(buffer.data());
            else
                remoteName.clear();
            return result;
        }
    }

    DWORD GetConnectionUser(const wchar_t* localName, std::wstring& userName) override
    {
        std::vector<wchar_t> buffer(256, L'\0');
        for (;;)
        {
            DWORD length = (DWORD)buffer.size();
            const DWORD result = WNetGetUserW(localName, buffer.data(), &length);
            if (result == ERROR_MORE_DATA && length > buffer.size())
            {
                buffer.assign(length, L'\0');
                continue;
            }
            if (result == NO_ERROR)
                userName.assign(buffer.data());
            else
                userName.clear();
            return result;
        }
    }

    DWORD GetProviderNetworkType(const wchar_t* provider, WORD& networkType) override
    {
        NETINFOSTRUCT info;
        memset(&info, 0, sizeof(info));
        info.cbStructure = sizeof(info);
        const DWORD result = WNetGetNetworkInformationW(provider, &info);
        networkType = result == NO_ERROR ? info.wNetType : 0;
        return result;
    }

    DWORD AddConnection(HWND owner, NETRESOURCEW& resource, const wchar_t* password, const wchar_t* userName,
                        DWORD flags) override
    {
        return WNetAddConnection3W(owner, &resource, password, userName, flags);
    }

    bool GetLastProviderError(DWORD& providerCode, std::wstring& text, std::wstring& provider) override
    {
        std::vector<wchar_t> errorBuffer(256, L'\0');
        std::vector<wchar_t> providerBuffer(256, L'\0');
        for (;;)
        {
            const DWORD result = WNetGetLastErrorW(&providerCode, errorBuffer.data(), (DWORD)errorBuffer.size(),
                                                   providerBuffer.data(), (DWORD)providerBuffer.size());
            if (result == NO_ERROR)
            {
                text.assign(errorBuffer.data());
                provider.assign(providerBuffer.data());
                return true;
            }
            if (result != ERROR_MORE_DATA)
            {
                providerCode = 0;
                text.clear();
                provider.clear();
                return false;
            }
            errorBuffer.resize(errorBuffer.size() * 2, L'\0');
            providerBuffer.resize(providerBuffer.size() * 2, L'\0');
        }
    }

    bool ShowConnectDialog(HWND owner, const wchar_t* uncRoot, bool readOnlyPath) override
    {
        if (uncRoot == nullptr)
            return WNetConnectionDialog(owner, RESOURCETYPE_DISK) == NO_ERROR;
        NETRESOURCEW resource;
        memset(&resource, 0, sizeof(resource));
        resource.lpRemoteName = const_cast<wchar_t*>(uncRoot);
        resource.dwType = RESOURCETYPE_DISK;
        CONNECTDLGSTRUCTW dialog;
        memset(&dialog, 0, sizeof(dialog));
        dialog.cbStructure = sizeof(dialog);
        dialog.hwndOwner = owner;
        dialog.lpConnRes = &resource;
        dialog.dwFlags = readOnlyPath ? CONNDLG_RO_PATH : CONNDLG_USE_MRU;
        return WNetConnectionDialog1W(&dialog) == WN_SUCCESS;
    }

    DWORD ShowDisconnectDialog(HWND owner, const wchar_t* localName, const wchar_t* remoteName, DWORD flags) override
    {
        DISCDLGSTRUCTW dialog;
        memset(&dialog, 0, sizeof(dialog));
        dialog.cbStructure = sizeof(dialog);
        dialog.hwndOwner = owner;
        dialog.lpLocalName = const_cast<wchar_t*>(localName);
        dialog.lpRemoteName = const_cast<wchar_t*>(remoteName);
        dialog.dwFlags = flags;
        return WNetDisconnectDialog1W(&dialog);
    }

    DWORD EnumShares(std::vector<NetworkShareEntry>& shares) override
    {
        shares.clear();
        DWORD resume = 0;
        NET_API_STATUS result;
        do
        {
            SHARE_INFO_502* buffer = NULL;
            DWORD read = 0, total = 0;
            result = NetShareEnum(NULL, 502, (LPBYTE*)&buffer, MAX_PREFERRED_LENGTH, &read, &total, &resume);
            if (result != NERR_Success && result != ERROR_MORE_DATA)
                return result;
            try
            {
                for (DWORD i = 0; i < read; i++)
                {
                    const SHARE_INFO_502& share = buffer[i];
                    shares.push_back({share.shi502_netname != NULL ? share.shi502_netname : L"",
                                      share.shi502_path != NULL ? share.shi502_path : L"",
                                      share.shi502_remark != NULL ? share.shi502_remark : L"", share.shi502_type});
                }
            }
            catch (...)
            {
                NetApiBufferFree(buffer);
                throw;
            }
            NetApiBufferFree(buffer);
        } while (result == ERROR_MORE_DATA);
        return NO_ERROR;
    }

    DWORD DeleteShare(const wchar_t* name) override
    {
        return NetShareDel(NULL, const_cast<LPWSTR>(name), 0);
    }
};

Win32NetworkResources g_win32NetworkResources;
}

INetworkResources* gNetworkResources = &g_win32NetworkResources;

INetworkResources* GetWin32NetworkResources()
{
    return &g_win32NetworkResources;
}
