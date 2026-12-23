// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "ConfigArchiveAssociations.h"
#include "HotPathState.h"
#include "IFileSystem.h"
#include "PackerConfig.h"
#include "PathModel.h"

#include <algorithm>
#include <cstdint>
#include <cwctype>

namespace sally::packers
{
    enum class ProgramKind
    {
        Either,
        Pack,
        Unpack
    };
    enum class BinaryKind
    {
        Invalid,
        Legacy,
        Pe
    };

    struct ArchiverFormat
    {
        const wchar_t* extensions;
        int alternateRow; // the DOS ZIP pair occupies two rows, not two archiver IDs
        BinaryKind binary;
    };

    inline constexpr ArchiverFormat ArchiverFormats[] = {
        {L"j", 5, BinaryKind::Pe}, {L"rar;r##", 6, BinaryKind::Pe}, {L"arj;a##", 10, BinaryKind::Legacy}, {L"lzh", -1, BinaryKind::Legacy}, {L"uc2", -1, BinaryKind::Legacy}, {L"j", 0, BinaryKind::Legacy}, {L"rar;r##", 1, BinaryKind::Legacy}, {L"zip;pk3;jar", 8, BinaryKind::Pe}, {L"zip;pk3;jar", 7, BinaryKind::Legacy}, {L"arj;a##", 2, BinaryKind::Pe}, {L"ace;c##", 12, BinaryKind::Pe}, {L"ace;c##", 11, BinaryKind::Legacy}};
    static_assert(std::size(ArchiverFormats) == std::size(PredefinedArchivers));

    // DirectorySearch only needs PE versus the older DOS, NE and OS/2 executable families.
    inline BinaryKind ArchiverBinary(IFileSystem& fs, const std::wstring& path)
    {
        const HANDLE file = fs.OpenRegularFileForRead(path.c_str());
        if (file == INVALID_HANDLE_VALUE)
            return BinaryKind::Invalid;
        const auto read = [&](std::int64_t offset, unsigned char* bytes, DWORD length)
        {
            DWORD count = 0;
            return fs.SeekHandle(file, offset, FILE_BEGIN, nullptr).success &&
                   fs.ReadFromHandle(file, bytes, length, &count).success && count == length;
        };
        unsigned char header[64]{};
        BinaryKind kind = BinaryKind::Invalid;
        if (read(0, header, sizeof(header)) && header[0] == 'M' && header[1] == 'Z')
        {
            kind = BinaryKind::Legacy;
            const auto word = [&](int pos)
            { return unsigned(header[pos]) | (unsigned(header[pos + 1]) << 8); };
            const auto offset = word(60) | (word(62) << 16);
            unsigned char signature[4]{};
            if (word(8) >= 4 && (!word(6) || word(24) >= 64) && offset >= 64 && offset <= 0x7fffffff &&
                read(offset, signature, sizeof(signature)))
            {
                if (signature[0] == 'P' && signature[1] == 'E' && !signature[2] && !signature[3])
                    kind = BinaryKind::Pe;
                else if (signature[0] == 'N' && signature[1] == 'E' && !read(offset, header, sizeof(header)))
                    kind = BinaryKind::Invalid;
            }
        }
        fs.CloseFileHandle(file);
        return kind;
    }

    inline bool ArchiverNameMatches(const wchar_t* program, const wchar_t* file)
    {
        while (*program && std::towlower(*program) == std::towlower(*file))
        {
            ++program;
            ++file;
        }
        return !*program && file[0] == L'.' && std::towlower(file[1]) == L'e' && std::towlower(file[2]) == L'x' &&
               std::towlower(file[3]) == L'e' && !file[4];
    }

    struct ArchiverMatch
    {
        std::wstring path;
        std::uint64_t size, modified;
    };

    struct ProgramDecision
    {
        int index;
        ProgramKind kind;
        std::wstring chosen;
        bool discovered;

        const wchar_t* Variable() const
        {
            const auto& spec = PredefinedArchivers[index];
            return kind == ProgramKind::Unpack ? spec.unpackVar : spec.packVar;
        }
    };

    using Discovery = std::vector<ProgramDecision>;

    struct SearchProgram
    {
        int index;
        ProgramKind kind;
        std::vector<ArchiverMatch> matches;
        int selected = -1;

        ProgramDecision Decision() const
        {
            return {index, kind, selected >= 0 ? matches[selected].path : std::wstring(), !matches.empty()};
        }

        bool Add(ArchiverMatch match)
        {
            for (const auto& item : matches)
                if (item.path == match.path)
                    return false;
            // Keep an explicit deselection and prefer the first copy on equal timestamps.
            if (matches.empty() || (selected >= 0 && matches[selected].modified < match.modified))
                selected = static_cast<int>(matches.size());
            matches.push_back(std::move(match));
            return true;
        }
    };

    inline std::vector<SearchProgram> SearchPrograms()
    {
        std::vector<SearchProgram> result;
        for (int i = 0; i < archives::ExternalArchiverCount; ++i)
        {
            const bool pair = PredefinedArchivers[i].unpackVar != nullptr;
            result.push_back({i, pair ? ProgramKind::Pack : ProgramKind::Either, {}});
            if (pair)
                result.push_back({i, ProgramKind::Unpack, {}});
        }
        return result;
    }

    template <class Stop, class Progress, class Found>
    void ScanArchivers(IFileSystem& fs, const std::vector<std::wstring>& roots, Stop stop, Progress progress, Found found)
    {
        const auto programs = SearchPrograms();
        constexpr auto flavor = NativePathFlavor();
        std::vector<std::wstring> pending(roots.rbegin(), roots.rend());
        while (!pending.empty() && !stop())
        {
            const auto path = std::move(pending.back());
            pending.pop_back();
            progress(path);
            WIN32_FIND_DATAW data{};
            const auto handle = fs.FindFirstFile(PathJoin(flavor, path, L"*").c_str(), &data);
            if (handle == INVALID_HANDLE_VALUE)
                continue;
            struct Enumeration
            {
                IFileSystem& fs;
                HANDLE handle;
                ~Enumeration() { fs.CloseFind(handle); }
            } enumeration{fs, handle};
            const size_t base = pending.size();
            do
            {
                if (stop())
                    return;
                const auto* name = data.cFileName;
                if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
                    continue;
                if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                {
                    if (std::wcscmp(name, L".") && std::wcscmp(name, L".."))
                        pending.push_back(PathJoin(flavor, path, name));
                    continue;
                }
                for (size_t row = 0; row < programs.size(); ++row)
                {
                    const auto& program = programs[row];
                    const auto& spec = PredefinedArchivers[program.index];
                    if (!ArchiverNameMatches(program.kind == ProgramKind::Unpack ? spec.defaultUnpackExe : spec.defaultPackExe, name))
                        continue;
                    const auto full = PathJoin(flavor, path, name);
                    if (ArchiverBinary(fs, full) != ArchiverFormats[program.index].binary)
                        continue;
                    const auto time = data.ftLastWriteTime;
                    found(row, ArchiverMatch{full, (std::uint64_t(data.nFileSizeHigh) << 32) | data.nFileSizeLow,
                                             (std::uint64_t(time.dwHighDateTime) << 32) | time.dwLowDateTime});
                    break;
                }
            } while (fs.FindNextFile(handle, &data));
            std::reverse(pending.begin() + base, pending.end());
        }
    }

    inline void UpdateCustomPrograms(const ProgramDecision& program, PackerList& packers, UnpackerList& unpackers,
                                     const std::function<std::wstring(int)>& text)
    {
        const auto& spec = PredefinedArchivers[program.index];
        const std::wstring pack = std::wstring(L"$(") + spec.packVar + L")";
        const std::wstring unpack = spec.unpackVar ? std::wstring(L"$(") + spec.unpackVar + L")" : pack;
        if (program.chosen.empty())
        {
            for (int i = program.kind == ProgramKind::Unpack ? -1 : packers.Count() - 1; i >= 0; --i)
            {
                auto& p = packers.items[i];
                if (!p.IsExternal())
                    continue;
                if (p.cmdExecCopy == pack)
                    packers.Delete(i);
                else if (p.cmdExecMove == pack)
                    p.supportMove = false;
            }
            for (int i = program.kind == ProgramKind::Pack ? -1 : unpackers.Count() - 1; i >= 0; --i)
                if (unpackers.items[i].IsExternal() && unpackers.items[i].cmdExecExtract == unpack)
                    unpackers.Delete(i);
            return;
        }
        const auto& p = DefaultPackers[program.index];
        if (program.kind != ProgramKind::Unpack)
            for (int v = 0; v < 2 && p.CopyArgs[v]; ++v)
            {
                const auto exists = [&](const PackerEntry& e)
                {
                    return e.IsExternal() && e.cmdExecCopy == pack && e.cmdArgsCopy == p.CopyArgs[v];
                };
                if (std::none_of(packers.items.begin(), packers.items.end(), exists))
                    packer_detail::SetFields(packers, packers.Add(false), PackerTypeExternal, text(p.Title[v]), p.Ext, false,
                                             p.SupLN != 0, true, pack, p.CopyArgs[v], pack, p.MoveArgs[v], p.Ansi != 0);
            }
        const auto& u = DefaultUnpackers[program.index];
        const auto exists = [&](const UnpackerEntry& e)
        {
            return e.IsExternal() && e.cmdExecExtract == unpack && e.cmdArgsExtract == u.Args;
        };
        if (program.kind != ProgramKind::Pack && std::none_of(unpackers.items.begin(), unpackers.items.end(), exists))
            packer_detail::SetUnpackerFields(unpackers, unpackers.Add(false), PackerTypeExternal, text(u.Title), u.Ext, false,
                                             u.SupLN != 0, unpack, u.Args, u.Ansi != 0);
    }

    inline void ApplyDiscovery(const Discovery& programs, ArchiverExecutables& paths,
                               std::vector<archives::ArchiveAssociationLine>& lines, PackerList& packers,
                               UnpackerList& unpackers, bool custom, const std::function<std::wstring(int)>& text)
    {
        // A partial or stopped search says nothing about undiscovered programs.
        for (const auto& program : programs)
        {
            if (!program.discovered)
                continue;
            if (!program.chosen.empty())
            {
                SetArchiverExecutable(paths, program.Variable(), HotPathLiteralExpression(program.chosen));
                continue;
            }
            const int alternate = ArchiverFormats[program.index].alternateRow;
            for (size_t i = lines.size(); i-- > 0;)
            {
                auto& line = lines[i];
                const bool view = program.kind != ProgramKind::Pack && line.unpackerIndex == program.index;
                if (!view && (program.kind == ProgramKind::Unpack || !line.usePacker || line.packerIndex != program.index))
                    continue;
                int row = alternate;
                if (view && row >= 0 && static_cast<size_t>(row) < programs.size() && programs[row].kind == ProgramKind::Pack)
                    ++row;
                if (row >= 0 && static_cast<size_t>(row) < programs.size() && !programs[row].chosen.empty())
                    (view ? line.unpackerIndex : line.packerIndex) = programs[row].index;
                else if (view)
                    lines.erase(lines.begin() + i);
                else
                    line.usePacker = false;
            }
            if (custom)
                UpdateCustomPrograms(program, packers, unpackers, text);
        }
        for (const auto& program : programs)
        {
            if (program.chosen.empty())
                continue;
            const int index = program.index;
            const auto& format = ArchiverFormats[index];
            const auto replace = [&](int previous, ProgramKind role)
            {
                if (previous < 0 || previous == index)
                    return false; // a plugin keeps its assignment
                for (const auto& other : programs)
                    if (other.index == previous && (other.kind == role || other.kind == ProgramKind::Either))
                        return other.chosen.empty() || format.binary == BinaryKind::Pe;
                return true;
            };
            std::wstring missing;
            for (const auto& ext : archives::ArchiveExtensionList(format.extensions))
            {
                auto sample = L"." + ext;
                std::replace(sample.begin(), sample.end(), L'#', L'1');
                const int found = archives::FindArchiveAssociation(lines, sample);
                if (found < 0)
                {
                    if (!missing.empty())
                        missing += L';';
                    missing += ext;
                    continue;
                }
                auto& line = lines[found];
                if (program.kind != ProgramKind::Unpack && (!line.usePacker || replace(line.packerIndex, ProgramKind::Pack)))
                {
                    line.usePacker = true;
                    line.packerIndex = index;
                }
                if (program.kind != ProgramKind::Pack && replace(line.unpackerIndex, ProgramKind::Unpack))
                    line.unpackerIndex = index;
            }
            const bool hasUnpack = std::any_of(programs.begin(), programs.end(), [index](const auto& item)
                                               { return item.index == index && item.kind != ProgramKind::Pack && !item.chosen.empty(); });
            if (!missing.empty() && hasUnpack)
                lines.push_back({missing, program.kind != ProgramKind::Unpack, index, index});
            if (custom)
                UpdateCustomPrograms(program, packers, unpackers, text);
        }
    }
} // namespace sally::packers
