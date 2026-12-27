// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "Synchronize.h"
#include <filesystem>
#include <istream>
#include <memory>
#include <ostream>

namespace winscp {
class LocalOutput
{
public:
    virtual ~LocalOutput() = default;
    virtual std::ostream& Stream() = 0;
    virtual void SetModified(RemoteTime) = 0;
    virtual void SetReadOnly(bool) = 0;
    virtual void Commit(bool replace, bool ignorePermissionErrors = false) = 0;
    virtual void KeepPartial() = 0;
};
class LocalFiles
{
public:
    class DirectoryReader {
    public:
        bool Done() const noexcept { return iterator_ == std::filesystem::directory_iterator{}; }
        std::optional<TreeEntry> Next(const OperationContext& = {});
    private:
        friend class LocalFiles;
        DirectoryReader(const LocalFiles& files, std::string directory, const std::filesystem::path& path)
            : files_(files), directory_(std::move(directory)), iterator_(path) {}
        const LocalFiles& files_;
        std::string directory_;
        std::filesystem::directory_iterator iterator_;
    };
    explicit LocalFiles(std::filesystem::path root);
    std::optional<TreeEntry> ReadFile(const std::string&, bool followFileLink = false) const;
    std::vector<TreeEntry> ReadDirectory(const std::string& = {}, const OperationContext& = {}) const;
    std::unique_ptr<DirectoryReader> OpenDirectory(const std::string& = {}, const OperationContext& = {}) const;
    std::vector<TreeEntry> ReadTree(const OperationContext& = {}) const;
    std::unique_ptr<std::istream> OpenRead(const std::string&, bool followFileLink = false) const;
    std::string FileLinkTarget(const std::string&) const;
    std::unique_ptr<LocalOutput> BeginWrite(const std::string&) const;
    std::unique_ptr<LocalOutput> BeginDurableWrite(const std::string& destination, const std::string& partial, bool resume) const;
    std::string Identity() const { return root_.u8string(); }
    void CreateDirectory(const std::string&) const;
    void Remove(const std::string&) const;
    void SetModified(const std::string&, RemoteTime) const;
    void SetReadOnly(const std::string&, bool) const;
    void ClearArchive(const std::string&, bool followFileLink = false) const;
private:
    std::filesystem::path Resolve(const std::string&) const;
    std::filesystem::path root_;
};
bool TemporaryTransferFile(const std::string&);
}
