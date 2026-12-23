// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// A panel's list of files or directories (moved from sally.h for the panel model):
// CFileData records owned or shared (shallow copies) by the array.

#include "SalWinTypes.h"
#include "array.h"
#ifdef _WIN32
#include <commctrl.h> // HIMAGELIST in the SDK interfaces
#endif
#include "../plugins/shared/spl_com.h"

#include <cstdlib>

class CFilesArray : public TDirectArray<CFileData>
{
protected:
    BOOL DeleteData; // should destructors of removed elements be called?

public:
    // j.r. is increasing the delta to 800 because when entering larger directories (several thousand files)
    // Enlarge() starts to really eat CPU according to the profiler
    CFilesArray(int base = 200, int delta = 800) : TDirectArray<CFileData>(base, delta) { DeleteData = TRUE; }
    ~CFilesArray() { Destroy(); }

    void SetDeleteData(BOOL deleteData) { DeleteData = deleteData; }

    void DestroyMembers()
    {
        if (DeleteData)
            TDirectArray<CFileData>::DestroyMembers();
        else
            TDirectArray<CFileData>::DetachMembers();
    }

    void Destroy()
    {
        if (!DeleteData)
            DetachMembers();
        TDirectArray<CFileData>::Destroy();
    }

    void Delete(int index)
    {
        if (DeleteData)
            TDirectArray<CFileData>::Delete(index);
        else
            TDirectArray<CFileData>::Detach(index);
    }

    virtual void CallDestructor(CFileData& member)
    {
#ifdef _DEBUG
        if (!DeleteData)
            TRACE_E("Unexpected situation in CFilesArray::CallDestructor()");
#endif // _DEBUG
        // Name is wide now and NameW is gone (P1.3): there is no second
        // wide name to free. The allocator is unchanged - these still come from
        // Salamander's heap via the one-allocator rule CFileData documents.
        free(member.Name);
        if (member.DosName != NULL)
            free(member.DosName);
    }
};
