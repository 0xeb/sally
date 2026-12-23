// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SalOleStoragePosix.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <cwctype>
#include <fcntl.h>
#include <memory>
#include <string>
#include <unistd.h>
#include <vector>

#include "linux/PosixPath.h"

namespace
{
constexpr uint32_t EndOfChain = 0xFFFFFFFEu, FreeSector = 0xFFFFFFFFu, NoStream = 0xFFFFFFFFu;
constexpr uint32_t MaxRegularSector = 0xFFFFFFFAu;

uint16_t U16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t U32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24); }
uint64_t U64(const uint8_t* p) { return U32(p) | (static_cast<uint64_t>(U32(p + 4)) << 32); }

struct DirEntry
{
    std::wstring name;
    uint8_t type = 0;
    uint32_t left = NoStream, right = NoStream, child = NoStream;
    uint32_t start = 0;
    uint64_t size = 0;
    FILETIME ctime{}, mtime{};
};

class CompoundFile
{
public:
    ~CompoundFile()
    {
        if (fd_ >= 0)
            close(fd_);
    }

    HRESULT Open(const WCHAR* name)
    {
        fd_ = open(SalUtf8FromWide(name != nullptr ? name : L"").c_str(), O_RDONLY | O_CLOEXEC);
        if (fd_ < 0)
            return STG_E_FILENOTFOUND;
        uint8_t header[512];
        if (pread(fd_, header, sizeof(header), 0) != static_cast<ssize_t>(sizeof(header)))
            return STG_E_INVALIDHEADER;
        static const uint8_t signature[8] = {0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1};
        if (memcmp(header, signature, 8) != 0 || U16(header + 0x1C) != 0xFFFE)
            return STG_E_INVALIDHEADER;
        const uint16_t sectorShift = U16(header + 0x1E), miniShift = U16(header + 0x20);
        if ((sectorShift != 9 && sectorShift != 12) || miniShift != 6)
            return STG_E_INVALIDHEADER;
        sectorSize_ = 1u << sectorShift;
        miniCutoff_ = U32(header + 0x38);
        const uint32_t fatSectors = U32(header + 0x2C), firstDir = U32(header + 0x30);
        const uint32_t firstMiniFat = U32(header + 0x3C), firstDifat = U32(header + 0x44);
        uint32_t difatSectors = U32(header + 0x48);
        std::vector<uint32_t> fatList;
        for (int i = 0; i < 109 && fatList.size() < fatSectors; i++)
            fatList.push_back(U32(header + 0x4C + 4 * i));
        std::vector<uint8_t> sector(sectorSize_);
        for (uint32_t next = firstDifat; difatSectors > 0 && next <= MaxRegularSector && fatList.size() < fatSectors; difatSectors--)
        {
            if (!ReadSector(next, sector.data()))
                return STG_E_DOCFILECORRUPT;
            const uint32_t per = sectorSize_ / 4 - 1;
            for (uint32_t i = 0; i < per && fatList.size() < fatSectors; i++)
                fatList.push_back(U32(&sector[4 * i]));
            next = U32(&sector[4 * per]);
        }
        if (fatList.size() != fatSectors)
            return STG_E_DOCFILECORRUPT;
        for (uint32_t s : fatList)
        {
            if (!ReadSector(s, sector.data()))
                return STG_E_DOCFILECORRUPT;
            for (uint32_t i = 0; i < sectorSize_ / 4; i++)
                fat_.push_back(U32(&sector[4 * i]));
        }
        std::vector<uint8_t> dir;
        if (!ReadChain(fat_, firstDir, sectorSize_, nullptr, dir))
            return STG_E_DOCFILECORRUPT;
        for (size_t at = 0; at + 128 <= dir.size(); at += 128)
        {
            const uint8_t* e = &dir[at];
            DirEntry entry;
            const uint16_t bytes = U16(e + 0x40);
            for (int i = 0; i + 2 < bytes && i < 62; i += 2)
                entry.name.push_back(static_cast<wchar_t>(U16(e + i)));
            entry.type = e[0x42];
            entry.left = U32(e + 0x44);
            entry.right = U32(e + 0x48);
            entry.child = U32(e + 0x4C);
            entry.ctime = {U32(e + 0x64), U32(e + 0x68)};
            entry.mtime = {U32(e + 0x6C), U32(e + 0x70)};
            entry.start = U32(e + 0x74);
            entry.size = sectorSize_ == 512 ? U32(e + 0x78) : U64(e + 0x78);
            entries_.push_back(entry);
        }
        if (entries_.empty() || entries_[0].type != 5)
            return STG_E_DOCFILECORRUPT;
        std::vector<uint8_t> miniFat;
        if (firstMiniFat <= MaxRegularSector && !ReadChain(fat_, firstMiniFat, sectorSize_, nullptr, miniFat))
            return STG_E_DOCFILECORRUPT;
        for (size_t i = 0; i + 4 <= miniFat.size(); i += 4)
            miniFat_.push_back(U32(&miniFat[i]));
        if (entries_[0].size > 0 && !ReadChain(fat_, entries_[0].start, sectorSize_, nullptr, ministream_))
            return STG_E_DOCFILECORRUPT;
        return S_OK;
    }

    const DirEntry& Entry(uint32_t id) const { return entries_[id]; }
    bool Valid(uint32_t id) const { return id < entries_.size(); }

    std::vector<uint32_t> Children(uint32_t storage) const
    {
        std::vector<uint32_t> out, stack;
        uint32_t at = Valid(storage) ? entries_[storage].child : NoStream;
        while ((Valid(at) || !stack.empty()) && out.size() < entries_.size())
        {
            while (Valid(at) && stack.size() < entries_.size())
            {
                stack.push_back(at);
                at = entries_[at].left;
            }
            if (stack.empty())
                break;
            at = stack.back();
            stack.pop_back();
            if (entries_[at].type == 1 || entries_[at].type == 2)
                out.push_back(at);
            at = entries_[at].right;
        }
        return out;
    }

    uint32_t Find(uint32_t storage, const WCHAR* name) const
    {
        for (uint32_t id : Children(storage))
        {
            const std::wstring& n = entries_[id].name;
            if (name != nullptr && n.size() == wcslen(name) &&
                std::equal(n.begin(), n.end(), name, [](wchar_t a, wchar_t b) { return std::towupper(a) == std::towupper(b); }))
                return id;
        }
        return NoStream;
    }

    bool StreamData(uint32_t id, std::vector<uint8_t>& out) const
    {
        const DirEntry& e = entries_[id];
        out.clear();
        if (e.size == 0)
            return true;
        const bool ok = e.size < miniCutoff_ ? ReadChain(miniFat_, e.start, 64, &ministream_, out)
                                             : ReadChain(fat_, e.start, sectorSize_, nullptr, out);
        if (!ok || out.size() < e.size)
            return false;
        out.resize(static_cast<size_t>(e.size));
        return true;
    }

private:
    bool ReadSector(uint32_t sector, uint8_t* out) const
    {
        if (sector > MaxRegularSector)
            return false;
        const off_t at = static_cast<off_t>(sector + 1) * sectorSize_;
        const ssize_t got = pread(fd_, out, sectorSize_, at);
        if (got < 0)
            return false;
        std::fill(out + got, out + sectorSize_, uint8_t(0));
        return got > 0;
    }

    bool ReadChain(const std::vector<uint32_t>& table, uint32_t first, uint32_t size, const std::vector<uint8_t>* from,
                   std::vector<uint8_t>& out) const
    {
        std::vector<uint8_t> sector(size);
        size_t steps = 0;
        for (uint32_t at = first; at != EndOfChain; at = table[at])
        {
            if (at >= table.size() || ++steps > table.size())
                return false;
            if (from != nullptr)
            {
                const size_t offset = static_cast<size_t>(at) * size;
                if (offset + size > from->size())
                    return false;
                out.insert(out.end(), from->begin() + offset, from->begin() + offset + size);
            }
            else
            {
                if (!ReadSector(at, sector.data()))
                    return false;
                out.insert(out.end(), sector.begin(), sector.end());
            }
        }
        return true;
    }

    int fd_ = -1;
    uint32_t sectorSize_ = 512;
    uint32_t miniCutoff_ = 4096;
    std::vector<uint32_t> fat_, miniFat_;
    std::vector<DirEntry> entries_;
    std::vector<uint8_t> ministream_;
};

template <class Interface>
class Counted : public Interface
{
public:
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG left = --references_;
        if (left == 0)
            delete this;
        return left;
    }
    virtual ~Counted() = default;

private:
    ULONG references_ = 1;
};

class Stream final : public Counted<IStream>
{
public:
    explicit Stream(std::vector<uint8_t> data) : data_(std::move(data)) {}
    HRESULT STDMETHODCALLTYPE Read(void* buffer, ULONG size, ULONG* read) override
    {
        const size_t n = std::min<size_t>(size, data_.size() - at_);
        if (n > 0 && buffer != nullptr)
            memcpy(buffer, data_.data() + at_, n);
        at_ += n;
        if (read != nullptr)
            *read = static_cast<ULONG>(n);
        return n < size ? S_FALSE : S_OK;
    }

private:
    std::vector<uint8_t> data_;
    size_t at_ = 0;
};

class Enumeration final : public Counted<IEnumSTATSTG>
{
public:
    Enumeration(std::shared_ptr<const CompoundFile> file, std::vector<uint32_t> ids) : file_(std::move(file)), ids_(std::move(ids)) {}
    HRESULT STDMETHODCALLTYPE Next(ULONG count, STATSTG* elements, ULONG* fetched) override
    {
        ULONG given = 0;
        for (; given < count && next_ < ids_.size(); given++, next_++)
        {
            const DirEntry& e = file_->Entry(ids_[next_]);
            STATSTG& s = elements[given];
            memset(&s, 0, sizeof(s));
            s.pwcsName = static_cast<LPOLESTR>(malloc((e.name.size() + 1) * sizeof(wchar_t)));
            if (s.pwcsName == nullptr)
                return E_OUTOFMEMORY;
            wcscpy(s.pwcsName, e.name.c_str());
            s.type = e.type == 1 ? STGTY_STORAGE : STGTY_STREAM;
            s.cbSize.QuadPart = e.type == 2 ? e.size : 0;
            s.mtime = e.mtime;
            s.ctime = e.ctime;
        }
        for (ULONG i = given; i < count; i++)
            memset(&elements[i], 0, sizeof(STATSTG));
        if (fetched != nullptr)
            *fetched = given;
        return given == count ? S_OK : S_FALSE;
    }

private:
    std::shared_ptr<const CompoundFile> file_;
    std::vector<uint32_t> ids_;
    size_t next_ = 0;
};

class Storage final : public Counted<IStorage>
{
public:
    Storage(std::shared_ptr<const CompoundFile> file, uint32_t id) : file_(std::move(file)), id_(id) {}
    HRESULT STDMETHODCALLTYPE OpenStream(LPCOLESTR name, void*, DWORD, DWORD, IStream** stream) override
    {
        if (stream == nullptr)
            return STG_E_INVALIDPOINTER;
        *stream = nullptr;
        const uint32_t id = file_->Find(id_, name);
        if (id == NoStream || file_->Entry(id).type != 2)
            return STG_E_FILENOTFOUND;
        std::vector<uint8_t> data;
        if (!file_->StreamData(id, data))
            return STG_E_READFAULT;
        *stream = new Stream(std::move(data));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OpenStorage(LPCOLESTR name, IStorage*, DWORD, SNB, DWORD, IStorage** storage) override
    {
        if (storage == nullptr)
            return STG_E_INVALIDPOINTER;
        *storage = nullptr;
        const uint32_t id = file_->Find(id_, name);
        if (id == NoStream || file_->Entry(id).type != 1)
            return STG_E_FILENOTFOUND;
        *storage = new Storage(file_, id);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE EnumElements(DWORD, void*, DWORD, IEnumSTATSTG** elements) override
    {
        if (elements == nullptr)
            return STG_E_INVALIDPOINTER;
        *elements = new Enumeration(file_, file_->Children(id_));
        return S_OK;
    }

private:
    std::shared_ptr<const CompoundFile> file_;
    uint32_t id_;
};

class TaskAllocator final : public IMalloc
{
public:
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    void* STDMETHODCALLTYPE Alloc(size_t size) override { return malloc(size); }
    void STDMETHODCALLTYPE Free(void* memory) override { free(memory); }
};
}

HRESULT StgOpenStorage(const WCHAR* name, IStorage*, DWORD, SNB, DWORD, IStorage** storage)
{
    if (storage == nullptr)
        return STG_E_INVALIDPOINTER;
    *storage = nullptr;
    auto file = std::make_shared<CompoundFile>();
    const HRESULT hr = file->Open(name);
    if (FAILED(hr))
        return hr;
    *storage = new Storage(file, 0);
    return S_OK;
}

HRESULT CoGetMalloc(DWORD, IMalloc** malloc)
{
    static TaskAllocator allocator;
    if (malloc == nullptr)
        return E_INVALIDARG;
    *malloc = &allocator;
    return S_OK;
}
