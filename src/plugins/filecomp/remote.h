// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// ****************************************************************************
//
// CRemoteComparator
//

namespace sally::filecomp { struct RemoteInstance; }

class CRemoteComparator : public CThread, public CMessageListener
{
public:
    explicit CRemoteComparator(std::shared_ptr<sally::filecomp::RemoteInstance> instance);
    ~CRemoteComparator();
    static void CreateRemoteComparator();
    static BOOL Terminate(BOOL force);
    static bool IsCreated();
    static void Quiesce();
    static bool RegisterWindow(const std::shared_ptr<sally::filecomp::RemoteInstance>& instance, HWND window);

protected:
    std::unique_ptr<CMessageCenter> MessageCenter;
    std::shared_ptr<sally::filecomp::RemoteInstance> Instance;
    bool Registered = false;
    static void StartLocked();
    bool AcceptingRequests() const;
    virtual unsigned Body();
    virtual void RecieveMessage(const CMessage* message);
};
