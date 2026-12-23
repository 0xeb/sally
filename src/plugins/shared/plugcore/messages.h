// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// to make structures independent of the configured alignment
#pragma pack(push, 4)

struct CMessage
{
    int Size;
    int SenderID; // filled by message center when sending
};

#pragma pack(pop)

class CMessageListener
{
public:
    virtual void RecieveMessage(const CMessage* message) = 0;
};

class CMessageCenter
{
public:
    CMessageCenter(const char* name, BOOL sender);
    ~CMessageCenter();

    BOOL IsGood() { return Good; }

    BOOL SendMessage(CMessage* message, BOOL bufferTimeout);
    BOOL RecieveMessages(CMessageListener* listener);
    BOOL WaitForMessage(BOOL& windowMessage);
    BOOL WaitForMessage(BOOL& success, DWORD timeout);
    BOOL WaitForMessage(BOOL& success, DWORD timeout, HANDLE cancel,
                        BOOL& canceled);
    const char* GetName() { return Name; }
    int GetSenderID() { return SenderID; }
    DWORD GetRecieverPid() { return RecieverPid; }
    BOOL Init();
    void Release();
#ifndef _WIN32
    // POSIX (messages_posix.cpp): a sender's wait - the name sent with its next message; then, until the receiver
    // releases that name (or goes)
    void SetWaitName(const char* name);
    BOOL WaitReleased();
    // the receiver's side: the sender waiting under 'name' released (its connection answered and closed)
    static void ReleaseWaiting(const char* name);
#endif

private:
    struct CBuffer
    {
        DWORD Pid;
        int UniqueCounter;
        int WritePos;
    };

public:
    enum
    {
        BufferSize = 256 * 1024
    };
    enum
    {
        MaxMessage = BufferSize - sizeof(CBuffer)
    };

private:
    static const char* Version;
    BOOL Good;
    char* Name;
    char* ObjectName;
    BOOL Sender;
    HANDLE StartupMutex;
    HANDLE DataMutex;
    HANDLE BufferFree;
    HANDLE HaveMessage;
    HANDLE FileMapping;
    CBuffer* Buffer;
    HANDLE Reciever;   // for sender only, handle of the target process
    DWORD RecieverPid; // for sender only, ID of the target process
    int SenderID;      // unique sender identifier
#ifndef _WIN32
    int Socket = -1;     // the receiver's listening socket, the sender's connection
    char WaitName[64] = {}; // a sender's wait (SetWaitName)
    struct CPending;     // a message received and its sender's connection
    CPending* Pending = nullptr;
#endif
};
