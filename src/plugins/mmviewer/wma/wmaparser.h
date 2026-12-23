// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/IModuleLoader.h"

#ifdef _WMA_SUPPORT_

#include "..\parser.h"

#include "wmsdk\\wmsdk.h"

//****************************************************************************
//
// CParserWMA
//

class CParserWMA : public CParserInterface
{
private:
    IWMMetadataEditor* pEditor;
    IWMHeaderInfo* pHeaderInfo;

    HMODULE module;

protected:
    HRESULT GetHeaderAttribute(IWMHeaderInfo* pHdrInfo, LPCWSTR pwszName,
                               BOOL* pbIsPresent, std::wstring& output);

public:
    CParserWMA();
    ~CParserWMA()
    {
        CloseFile();
        if (module)
            gModuleLoader->Free(module);
    }

    virtual CParserResultEnum OpenFile(const wchar_t* fileName);
    virtual CParserResultEnum CloseFile();
    virtual CParserResultEnum GetFileInfo(COutputInterface* output);
};

#endif
