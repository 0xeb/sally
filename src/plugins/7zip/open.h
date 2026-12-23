// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "7za/CPP/Common/MyCom.h"
#include "7za/CPP/Common/MyString.h"

#include "7za/CPP/7zip/IPassword.h"
#include "7za/CPP/7zip/Archive/IArchive.h"

class CArchiveOpenCallbackImp : public IArchiveOpenCallback,
                                public IArchiveOpenVolumeCallback,
                                public ICryptoGetTextPassword,
                                public CMyUnknownImp
{
public:
    Z7_COM_UNKNOWN_IMP_1(ICryptoGetTextPassword)
public:

    // IArchiveOpenCallback
    STDMETHOD(SetTotal)
    (const UInt64* files, const UInt64* bytes) Z7_COM7F_E;
    STDMETHOD(SetCompleted)
    (const UInt64* files, const UInt64* bytes) Z7_COM7F_E;

    // ICryptoGetTextPassword
    STDMETHOD(CryptoGetTextPassword)
    (BSTR* password) Z7_COM7F_E;

    // IArchiveOpenVolumeCallback
    STDMETHOD(GetProperty)
    (PROPID propID, PROPVARIANT* value) Z7_COM7F_E;
    STDMETHOD(GetStream)
    (const wchar_t* name, IInStream** inStream) Z7_COM7F_E;

private:
    UString& Password;
    bool PasswordRequested = false;
    bool PasswordDefined;

public:
    // If entered, the password gets propagated towards password
    CArchiveOpenCallbackImp(UString& password);
    ~CArchiveOpenCallbackImp();
    bool WasPasswordRequested() const { return PasswordRequested; }
};
