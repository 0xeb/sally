// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PathModel.h"

#include <cwctype>
#include <map>
#include <string>
#include <utility>
#include <vector>

class VolumeFolderMemory
{
public:
    explicit VolumeFolderMemory(PathFlavor flavor = NativePathFlavor()) : flavor_(flavor) {}

    void SetVolumes(std::vector<std::wstring> roots) { roots_ = std::move(roots); }

    std::wstring HolderOf(const std::wstring& path) const
    {
        std::wstring best;
        for (const std::wstring& root : roots_)
            if (Holds(root, path) && Trimmed(root).size() >= Trimmed(best).size())
                best = root;
        return best;
    }

    void Remember(const std::wstring& path)
    {
        const std::wstring root = HolderOf(path);
        if (!root.empty())
            folders_[Key(root)] = path;
    }

    void Clear() { folders_.clear(); }

    std::wstring FolderFor(const std::wstring& root) const
    {
        const auto found = folders_.find(Key(root));
        return found != folders_.end() ? found->second : root;
    }

    std::vector<std::pair<std::wstring, std::wstring>> Stored() const
    {
        std::vector<std::pair<std::wstring, std::wstring>> values;
        for (const auto& [key, path] : folders_)
        {
            if (Key(path) == key)
                continue;
            std::wstring name = key;
            if (flavor_ == PathFlavor::Windows)
            {
                if (key.size() != 3 || key[1] != L':')
                    continue;
                name = std::wstring(1, static_cast<wchar_t>(std::towupper(key[0])));
            }
            values.emplace_back(std::move(name), path);
        }
        return values;
    }

    bool Restore(const std::wstring& name, const std::wstring& path)
    {
        std::wstring root = name;
        if (flavor_ == PathFlavor::Windows)
        {
            const wchar_t letter = name.size() == 1 ? static_cast<wchar_t>(std::towlower(name[0])) : 0;
            if (letter < L'a' || letter > L'z' || path.size() < 3 ||
                static_cast<wchar_t>(std::towlower(path[0])) != letter || path[1] != L':' || path[2] != L'\\')
                return false;
            root = std::wstring(1, letter) + L":\\";
        }
        else if (name.empty() || name[0] != L'/' || !Holds(name, path))
            return false;
        folders_[Key(root)] = path;
        return true;
    }

private:
    std::wstring Trimmed(const std::wstring& root) const
    {
        std::wstring t = PathTrimTrailingSeparators(flavor_, root);
        return t.empty() ? root : t;
    }
    std::wstring Key(const std::wstring& root) const
    {
        std::wstring k = Trimmed(root);
        if (DefaultPathCase(flavor_) == PathCase::Insensitive)
            for (wchar_t& c : k)
                c = static_cast<wchar_t>(std::towlower(c));
        return k;
    }
    bool Holds(const std::wstring& root, const std::wstring& path) const
    {
        const std::wstring r = Key(root), p = Key(path);
        if (r.empty() || p.size() < r.size() || p.compare(0, r.size(), r) != 0)
            return false;
        return p.size() == r.size() || IsPathSeparator(flavor_, r.back()) || IsPathSeparator(flavor_, p[r.size()]);
    }

    PathFlavor flavor_;
    std::vector<std::wstring> roots_;
    std::map<std::wstring, std::wstring> folders_;
};
