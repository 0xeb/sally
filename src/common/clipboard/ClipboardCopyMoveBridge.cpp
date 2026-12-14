// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "ClipboardCopyMoveBridge.h"
#include "ClipboardPasteService.h"
#include "shellib.h"
#include "common/IFileSystem.h"
#include "common/fsutil.h"

namespace sally
{
    namespace clipboard
    {
        MovePreparation PrepareMoveForTarget(const ClipboardFileTransfer& transfer,
                                             const std::wstring& target, IFileSystem& files,
                                             ClipboardFileTransfer& prepared)
        {
            try
            {
                if (transfer.Effect != ClipboardFileEffect::Move)
                    return MovePreparation::Unchanged;
                if (transfer.SourcePaths.empty())
                    return MovePreparation::Invalid;
                for (const auto& source : transfer.SourcePaths)
                    if (source.empty() || source.find(L'\0') != std::wstring::npos)
                        return MovePreparation::Invalid;
                bool mayContainInPlace = false;
                for (const auto& source : transfer.SourcePaths)
                    mayContainInPlace |= IsTheSamePath(GetParentPathW(source.c_str()).c_str(), target.c_str()) != FALSE;
                if (!mayContainInPlace)
                    return MovePreparation::Unchanged;
                FileInfo info{};
                if (!files.GetFileInfo(target.c_str(), info).success || !info.isDirectory)
                    return MovePreparation::Unchanged;
                // Validate the entire selection before accepting any no-op. Failures
                // retain the ordinary builder's reporting and clipboard ownership.
                for (const auto& source : transfer.SourcePaths)
                    if (!files.GetFileInfo(source.c_str(), info).success)
                        return MovePreparation::Unchanged;
                std::wstring targetKey;
                if (!files.ResolvePathForComparison(target.c_str(), targetKey).success)
                    return MovePreparation::Unchanged;
                ClipboardFileTransfer result = transfer;
                result.SourcePaths.clear();
                for (const auto& source : transfer.SourcePaths)
                {
                    const auto parent = GetParentPathW(source.c_str());
                    std::wstring parentKey;
                    if (!IsTheSamePath(parent.c_str(), target.c_str()) ||
                        !files.ResolvePathForComparison(parent.c_str(), parentKey).success ||
                        parentKey != targetKey)
                        result.SourcePaths.push_back(source);
                }
                prepared = std::move(result);
                return MovePreparation::Prepared;
            }
            catch (const std::bad_alloc&)
            {
                return MovePreparation::Unchanged;
            }
        }

        bool CreateCopyMoveData(const ClipboardFileTransfer& transfer,
                                CCopyMoveData** data) noexcept
        {
            if (data == nullptr)
                return false;
            *data = nullptr;
            if (transfer.SourcePaths.empty())
                return false;

            CCopyMoveData* records = nullptr;
            try
            {
                records = new CCopyMoveData(100, 50);
            }
            catch (const std::bad_alloc&)
            {
                return false;
            }
            if (records == nullptr)
                return false;
            records->MakeCopyOfName = transfer.MakeCopyOfName ? TRUE : FALSE;

            for (const std::wstring& path : transfer.SourcePaths)
            {
                if (path.empty())
                {
                    records->ResetState();
                    break;
                }
                CCopyMoveRecord* record = nullptr;
                try
                {
                    record = new CCopyMoveRecord(path.c_str(), nullptr);
                }
                catch (const std::bad_alloc&)
                {
                    records->ResetState();
                    break;
                }
                if (record == nullptr || !record->IsValid())
                {
                    delete record;
                    records->ResetState();
                    break;
                }
                records->Add(record);
                if (!records->IsGood())
                {
                    records->ResetState();
                    break;
                }
            }

            if (!records->IsGood() || records->Count == 0)
            {
                DestroyCopyMoveData(records);
                return false;
            }

            *data = records;
            return true;
        }
    } // namespace clipboard
} // namespace sally
