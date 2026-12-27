// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"

#include <functional>
#include <string>
#include <vector>

namespace Sally::Update
{

extern const wchar_t* const kJournalFileName;
extern const wchar_t* const kLeftoverSuffix;
extern const wchar_t* const kLeftoverListFileName;

enum class PathKind
{
    Missing,
    File,
    Folder,
};

class IUpdateFileOps
{
public:
    virtual ~IUpdateFileOps() = default;
    virtual PathKind Query(const std::wstring& path) = 0;
    virtual bool List(const std::wstring& root, std::vector<std::wstring>& files,
                      std::vector<std::wstring>& folders, DWORD& error) = 0;
    virtual bool Rename(const std::wstring& from, const std::wstring& to, DWORD& error) = 0;
    virtual bool Copy(const std::wstring& from, const std::wstring& to, DWORD& error) = 0;
    virtual bool RemoveFile(const std::wstring& path, DWORD& error) = 0;
    virtual bool CreateFolder(const std::wstring& path, DWORD& error) = 0;
    virtual bool RemoveFolder(const std::wstring& path, DWORD& error) = 0;
    virtual bool AppendLine(const std::wstring& path, const std::string& utf8Line, DWORD& error) = 0;
    virtual bool ReadText(const std::wstring& path, std::string& utf8, DWORD& error) = 0;
};

struct UpdatePlan
{
    std::wstring SourceRoot;
    std::wstring InstallRoot;
    std::vector<std::wstring> Folders;
    std::vector<std::wstring> Files;
    std::vector<std::wstring> Removals;
    std::vector<std::wstring> EmptyFolders;
};

struct UpdateFailure
{
    std::wstring Path;
    DWORD Code = 0;
    std::wstring What;
};

bool BuildUpdatePlan(const std::wstring& sourceRoot, const std::wstring& installRoot, IUpdateFileOps& ops,
                     UpdatePlan& plan, UpdateFailure& failure);

struct ApplyOutcome
{
    bool Ok = false;
    bool RolledBack = false;
    bool RollbackComplete = true;
    UpdateFailure Failure;
    std::vector<std::wstring> Leftovers;
};

ApplyOutcome ApplyUpdate(const UpdatePlan& plan, IUpdateFileOps& ops,
                         const std::function<void(size_t done, size_t total)>& progress = {});

bool RemoveUpdateTree(const std::wstring& folder, IUpdateFileOps& ops, DWORD& error);

bool RecoverInterruptedUpdate(const std::wstring& installRoot, IUpdateFileOps& ops, UpdateFailure& failure);

extern const wchar_t* const kObsoleteManifestName;

struct ObsoleteManifest
{
    std::vector<std::wstring> Files;
    std::vector<std::wstring> Folders;
};

bool IsRetirablePath(const std::wstring& relative);
bool ParseObsoleteManifest(const std::string& utf8, ObsoleteManifest& manifest, std::string& error);
bool ReadObsoleteManifest(const std::wstring& root, IUpdateFileOps& ops, ObsoleteManifest& manifest);

struct ObsoleteSweep
{
    int Removed = 0;
    std::vector<std::wstring> StillInUse;
    std::vector<UpdateFailure> Failures;
};

ObsoleteSweep RemoveObsoleteFiles(const std::wstring& installRoot, const ObsoleteManifest& manifest,
                                  IUpdateFileOps& ops);

std::vector<std::wstring> CleanUpdateLeftovers(const std::wstring& installRoot, IUpdateFileOps& ops);

}
