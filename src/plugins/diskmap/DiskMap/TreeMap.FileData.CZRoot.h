// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Utils.Array.h"
#include "System.RWLock.h"
#include "System.WorkerThread.h"
#include "TreeMap.FileData.CZFile.h"
#include "TreeMap.FileData.CZDirectory.h"
#include "System.CLogger.h"
#include "Utils.CZString.h"

#define ARRAY_BLOCKSIZE_CFILELIST 64
#define MAXREPORTEDFILES 256

class CZFile;
class CZDirectory;
class CZRoot;

//enum EPopulateState { psNULL, psPopulating, psPopulated, psAbort, psAborted };

class CZRoot : public CZDirectory
{
protected:
    friend class CZDirectory;

    int _sortorder;

    volatile int _allfilecount;
    volatile int _alldircount;
    volatile INT64 _allsize;

    CRWLock* _lock;
    CLogger* _logger;

    int _clustersize;
    int _minimalfilesize; //determine whether NTFS, because then it equals 512

    CRWLock* GetRWLock() { return this->_lock; }

    static DWORD_PTR WINAPI PopulateThreadProc(CWorkerThread* mythread, LPVOID lpParam)
    {
        CZRoot* self = (CZRoot*)lpParam;
        self->PopulateDir(mythread, std::wstring());
        return mythread->Aborting() ? FALSE : TRUE;
    }
    void Log(int level, const wchar_t* text, CZFile* file /*CString *path*/)
    {
        CLogItemBase* lgi;
        lgi = CLogger::CreateLogItem(level, text, new CZString(file));
        this->_logger->Log(lgi);
    }
    void LogLastError(CZFile* file)
    {
        this->LogError(file, GetLastError());
    }
    void LogError(CZFile* file, DWORD dwError)
    {
        wchar_t szBuf[120];
        FormatMessageW(
            FORMAT_MESSAGE_FROM_SYSTEM,
            NULL,
            dwError,
            MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
            szBuf, ARRAYSIZE(szBuf),
            NULL);

        CZString* ers = new CZString(szBuf);
        CLogItemBase* lgi = CLogger::CreateLogItem(LOG_ERROR, ers, new CZString(file));
        this->_logger->Log(lgi);
    }
    void IncStats(int fileinc, int dirinc, INT64 sizeinc)
    {
        this->_lock->EnterWrite();
        this->_allfilecount += fileinc;
        this->_alldircount += dirinc;
        this->_allsize += sizeinc;
        this->_lock->LeaveWrite();
    }

public:
    CZRoot(wchar_t const* name, CLogger* logger, int sortorder = FILESIZE_DISK) : CZDirectory(NULL, name, NULL, NULL)
    {
        this->_clustersize = 0;
        this->_minimalfilesize = 0; //TODO: pro NTFS = 512

        this->_allfilecount = 0;
        this->_alldircount = 0;
        this->_allsize = 0;

        this->_sortorder = sortorder;

        this->_lock = new CRWLock();

        this->_logger = logger;

        this->_root = this;
    }
    virtual ~CZRoot()
    {
        delete this->_lock;
    }
    int GetSortOrder() { return this->_sortorder; }

//FIXME: this is a hack :(
    void SetClusterSize(int clustersize)
    {
        this->_clustersize = clustersize;
    }
    INT64 GetDiskSize(INT64 filesize)
    {
        if (filesize <= this->_minimalfilesize)
            return 0;
        if (!this->_clustersize)
        {
            std::wstring path;
            this->GetFullName(path);
            if (path.empty() || path.back() != L'\\')
                path.push_back(L'\\');
            DWORD SectorsPerCluster = 0;
            DWORD BytesPerSector = 0;
            DWORD NumberOfFreeClusters = 0;
            DWORD TotalNumberOfClusters = 0;
            if (!GetDiskFreeSpaceW(path.c_str(), &SectorsPerCluster, &BytesPerSector, &NumberOfFreeClusters, &TotalNumberOfClusters))
            {
                this->_logger->Log(new CBasicLogItem(LOG_ERROR, L"Problem with GetDiskFreeSpace() API.", NULL));
            }
            else
            {
                this->_clustersize = BytesPerSector * SectorsPerCluster;
            }
        }
        if (!this->_clustersize)
        {
            this->_clustersize = 512;
        }
        return ((filesize - 1) / this->_clustersize + 1) * this->_clustersize;
    }

    void GetStats(int& filecount, int& dircount, INT64& size)
    {
        this->_lock->EnterRead();
        filecount = this->_allfilecount;
        dircount = this->_alldircount;
        size = this->_allsize;
        this->_lock->LeaveRead();
    }

    INT64 SyncPopulate()
    {
        return this->PopulateDir(NULL, std::wstring());
    }

    CWorkerThread* BeginAsyncPopulate(HWND owner, UINT msg, UINT_PTR token)
    {
        CWorkerThread* mythread = new CWorkerThread(
            NULL,
            CZRoot::PopulateThreadProc,
            this,
            owner,
            msg,
            reinterpret_cast<LPVOID>(token),
            FALSE);
        if (!mythread->Started()) { delete mythread; return nullptr; }
        return mythread;
    }
};
