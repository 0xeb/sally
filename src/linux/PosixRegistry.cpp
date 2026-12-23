// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PosixPath.h"
#include "PosixSettingsServices.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwctype>
#include <fcntl.h>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <sys/stat.h>
#include <sys/file.h>
#include <unistd.h>
#include <vector>

namespace
{
wchar_t Fold(wchar_t c) { return wchar_t(std::towlower(wint_t(c))); }

bool SameName(const std::wstring& a, const std::wstring& b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); i++)
        if (Fold(a[i]) != Fold(b[i]))
            return false;
    return true;
}

bool NameLess(const std::wstring& a, const std::wstring& b)
{
    const size_t n = std::min(a.size(), b.size());
    for (size_t i = 0; i < n; i++)
        if (Fold(a[i]) != Fold(b[i]))
            return Fold(a[i]) < Fold(b[i]);
    return a.size() < b.size();
}

bool IsStringType(DWORD type) { return type == REG_SZ || type == REG_EXPAND_SZ || type == REG_MULTI_SZ; }

struct Value
{
    std::wstring Name;
    DWORD Type = REG_NONE;
    std::vector<uint8_t> Data;
};

struct Node
{
    std::wstring Name;
    Node* Parent = nullptr;
    bool Deleted = false;
    std::vector<std::shared_ptr<Node>> Children;
    std::vector<Value> Values;

    std::shared_ptr<Node> Child(const std::wstring& name) const
    {
        for (const auto& c : Children)
            if (SameName(c->Name, name))
                return c;
        return nullptr;
    }
    std::shared_ptr<Node> AddChild(const std::wstring& name)
    {
        auto node = std::make_shared<Node>();
        node->Name = name;
        node->Parent = this;
        auto at = std::lower_bound(Children.begin(), Children.end(), name,
                                   [](const std::shared_ptr<Node>& c, const std::wstring& n) { return NameLess(c->Name, n); });
        Children.insert(at, node);
        return node;
    }
    Value* FindValue(const std::wstring& name)
    {
        for (Value& v : Values)
            if (SameName(v.Name, name))
                return &v;
        return nullptr;
    }
};

void MarkDeleted(Node& node)
{
    node.Deleted = true;
    for (const auto& c : node.Children)
        MarkDeleted(*c);
}

struct KeyHandle
{
    std::shared_ptr<Node> Target;
    bool Writable = false;
};

struct RootInfo
{
    HKEY Key;
    const wchar_t* Name;
    const wchar_t* ShortName;
};

const RootInfo Roots[] = {
    {HKEY_CLASSES_ROOT, L"HKEY_CLASSES_ROOT", L"HKCR"},
    {HKEY_CURRENT_USER, L"HKEY_CURRENT_USER", L"HKCU"},
    {HKEY_LOCAL_MACHINE, L"HKEY_LOCAL_MACHINE", L"HKLM"},
    {HKEY_USERS, L"HKEY_USERS", L"HKU"},
    {HKEY_CURRENT_CONFIG, L"HKEY_CURRENT_CONFIG", L"HKCC"},
};
const size_t RootCount = sizeof(Roots) / sizeof(Roots[0]);

std::vector<std::wstring> SplitPath(const wchar_t* path)
{
    std::vector<std::wstring> parts;
    std::wstring part;
    for (const wchar_t* p = path; p != nullptr && *p != 0; p++)
    {
        if (*p == L'\\')
        {
            if (!part.empty())
                parts.push_back(part);
            part.clear();
        }
        else
            part += *p;
    }
    if (!part.empty())
        parts.push_back(part);
    return parts;
}

std::vector<uint8_t> Utf16FromNative(const std::vector<uint8_t>& data)
{
    std::vector<uint8_t> out;
    const size_t units = data.size() / sizeof(wchar_t);
    for (size_t i = 0; i < units; i++)
    {
        wchar_t w;
        std::memcpy(&w, data.data() + i * sizeof(wchar_t), sizeof(w));
        unsigned c = unsigned(w);
        auto push = [&out](unsigned u) {
            out.push_back(uint8_t(u & 0xFF));
            out.push_back(uint8_t(u >> 8));
        };
        if (c > 0xFFFF && c <= 0x10FFFF)
        {
            c -= 0x10000;
            push(0xD800 | (c >> 10));
            push(0xDC00 | (c & 0x3FF));
        }
        else
            push(c > 0x10FFFF ? 0xFFFD : c);
    }
    return out;
}

std::vector<uint8_t> NativeFromUtf16(const std::vector<uint8_t>& data)
{
    std::vector<uint8_t> out;
    const size_t units = data.size() / 2;
    for (size_t i = 0; i < units; i++)
    {
        unsigned c = data[2 * i] | (data[2 * i + 1] << 8);
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < units)
        {
            const unsigned low = data[2 * i + 2] | (data[2 * i + 3] << 8);
            if (low >= 0xDC00 && low <= 0xDFFF)
            {
                c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
                i++;
            }
        }
        const wchar_t w = wchar_t(c);
        const uint8_t* b = reinterpret_cast<const uint8_t*>(&w);
        out.insert(out.end(), b, b + sizeof(w));
    }
    return out;
}

std::wstring Quote(const std::wstring& text)
{
    std::wstring out = L"\"";
    for (wchar_t c : text)
    {
        if (c == L'\\' || c == L'"')
            out += L'\\';
        out += c;
    }
    return out + L"\"";
}

bool PlainString(const Value& v, std::wstring& text)
{
    if (v.Type != REG_SZ || v.Data.size() % sizeof(wchar_t) != 0 || v.Data.size() < sizeof(wchar_t))
        return false;
    const size_t units = v.Data.size() / sizeof(wchar_t);
    text.assign(reinterpret_cast<const wchar_t*>(v.Data.data()), units);
    if (text.back() != 0)
        return false;
    text.pop_back();
    for (wchar_t c : text)
        if (c == 0 || c == L'\r' || c == L'\n')
            return false;
    return true;
}

std::wstring HexData(const wchar_t* prefix, const std::vector<uint8_t>& bytes, size_t firstLineUsed)
{
    std::wstring out = prefix;
    size_t column = firstLineUsed + out.size();
    wchar_t cell[4];
    for (size_t i = 0; i < bytes.size(); i++)
    {
        std::swprintf(cell, 4, L"%02x", bytes[i]);
        out += cell;
        column += 2;
        if (i + 1 < bytes.size())
        {
            out += L',';
            column++;
            if (column > 76)
            {
                out += L"\\\r\n  ";
                column = 2;
            }
        }
    }
    return out;
}

std::wstring ValueLine(const Value& v)
{
    std::wstring line = v.Name.empty() ? L"@=" : Quote(v.Name) + L"=";
    std::wstring text;
    if (PlainString(v, text))
        return line + Quote(text);
    if (v.Type == REG_DWORD && v.Data.size() == 4)
    {
        uint32_t d;
        std::memcpy(&d, v.Data.data(), 4);
        wchar_t buffer[16];
        std::swprintf(buffer, 16, L"dword:%08x", d);
        return line + buffer;
    }
    if (v.Type == REG_BINARY)
        return line + HexData(L"hex:", v.Data, line.size());
    wchar_t prefix[16];
    std::swprintf(prefix, 16, L"hex(%x):", unsigned(v.Type));
    const bool text16 = (IsStringType(v.Type) || v.Type == 6  ) && v.Data.size() % sizeof(wchar_t) == 0;
    return line + HexData(prefix, text16 ? Utf16FromNative(v.Data) : v.Data, line.size());
}

void WriteNode(const Node& node, const std::wstring& path, std::wstring& out)
{
    out += L"[" + path + L"]\r\n";
    for (const Value& v : node.Values)
        out += ValueLine(v) + L"\r\n";
    out += L"\r\n";
    for (const auto& c : node.Children)
        WriteNode(*c, path + L"\\" + c->Name, out);
}

std::wstring DecodeFile(const std::string& bytes)
{
    if (bytes.size() >= 2 && uint8_t(bytes[0]) == 0xFF && uint8_t(bytes[1]) == 0xFE)
    {
        std::vector<uint8_t> utf16(bytes.begin() + 2, bytes.end());
        const std::vector<uint8_t> native = NativeFromUtf16(utf16);
        return std::wstring(reinterpret_cast<const wchar_t*>(native.data()), native.size() / sizeof(wchar_t));
    }
    size_t skip = bytes.size() >= 3 && bytes.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    return SalWideFromUtf8(bytes.c_str() + skip);
}

bool ParseQuoted(const std::wstring& text, size_t& pos, std::wstring& out)
{
    out.clear();
    if (pos >= text.size() || text[pos] != L'"')
        return false;
    for (pos++; pos < text.size(); pos++)
    {
        const wchar_t c = text[pos];
        if (c == L'"')
        {
            pos++;
            return true;
        }
        if (c == L'\\' && pos + 1 < text.size() && (text[pos + 1] == L'\\' || text[pos + 1] == L'"'))
            pos++;
        out += text[pos];
    }
    return false;
}

bool ParseHexBytes(const std::wstring& text, std::vector<uint8_t>& bytes)
{
    bytes.clear();
    std::wstring cell;
    for (size_t i = 0; i <= text.size(); i++)
    {
        const wchar_t c = i < text.size() ? text[i] : L',';
        if (c == L' ' || c == L'\t')
            continue;
        if (c == L',')
        {
            if (cell.empty())
            {
                if (i < text.size())
                    return false;
                break;
            }
            wchar_t* end = nullptr;
            const unsigned long b = std::wcstoul(cell.c_str(), &end, 16);
            if (*end != 0 || b > 0xFF)
                return false;
            bytes.push_back(uint8_t(b));
            cell.clear();
            continue;
        }
        cell += c;
    }
    return true;
}

bool ParseData(const std::wstring& text, Value& v)
{
    size_t pos = 0;
    if (!text.empty() && text[0] == L'"')
    {
        std::wstring s;
        if (!ParseQuoted(text, pos, s))
            return false;
        v.Type = REG_SZ;
        s.push_back(0);
        v.Data.assign(reinterpret_cast<const uint8_t*>(s.data()),
                      reinterpret_cast<const uint8_t*>(s.data()) + s.size() * sizeof(wchar_t));
        return true;
    }
    if (text.compare(0, 6, L"dword:") == 0)
    {
        wchar_t* end = nullptr;
        const unsigned long long d = std::wcstoull(text.c_str() + 6, &end, 16);
        if (end == text.c_str() + 6 || d > 0xFFFFFFFFull)
            return false;
        const uint32_t d32 = uint32_t(d);
        v.Type = REG_DWORD;
        v.Data.assign(reinterpret_cast<const uint8_t*>(&d32), reinterpret_cast<const uint8_t*>(&d32) + 4);
        return true;
    }
    if (text.compare(0, 3, L"hex") != 0)
        return false;
    pos = 3;
    DWORD type = REG_BINARY;
    if (pos < text.size() && text[pos] == L'(')
    {
        const size_t close = text.find(L')', pos);
        if (close == std::wstring::npos)
            return false;
        type = DWORD(std::wcstoul(text.substr(pos + 1, close - pos - 1).c_str(), nullptr, 16));
        pos = close + 1;
    }
    if (pos >= text.size() || text[pos] != L':')
        return false;
    std::vector<uint8_t> bytes;
    if (!ParseHexBytes(text.substr(pos + 1), bytes))
        return false;
    v.Type = type;
    const bool text16 = (IsStringType(type) || type == 6) && bytes.size() % 2 == 0;
    v.Data = text16 ? NativeFromUtf16(bytes) : bytes;
    return true;
}

class PosixRegistry : public IRegistry
{
public:
    explicit PosixRegistry(std::string storePath) : StorePath(std::move(storePath))
    {
        for (size_t i = 0; i < RootCount; i++)
        {
            RootNodes[i] = std::make_shared<Node>();
            RootNodes[i]->Name = Roots[i].Name;
        }
    }

    ~PosixRegistry() override
    {
        std::lock_guard<std::mutex> guard(Lock);
        Save();
        for (KeyHandle* h : Handles)
            delete h;
    }

    RegistryResult Flush()
    {
        std::lock_guard<std::mutex> guard(Lock);
        return Save();
    }

    RegistryResult FlushKey(HKEY key) override
    {
        std::lock_guard<std::mutex> guard(Lock);
        Node* node = nullptr;
        const auto error = Resolve(key, false, node);
        return error == ERROR_SUCCESS ? Save() : RegistryResult::Error(error);
    }

    RegistryResult Update(const std::function<RegistryResult(IRegistry&)>& edit)
    {
        std::lock_guard<std::mutex> guard(Lock);
        if (Dirty || !Handles.empty()) return RegistryResult::Error(ERROR_ACCESS_DENIED);
        FileLock writer;
        auto locked=LockStore(writer);
        if(!locked.success) return locked;
        PosixRegistry staged(StorePath);
        staged.DeferWrites = true;
        auto loaded=staged.ReadLatest();
        if(!loaded.success) return loaded;
        auto result = edit(staged);
        if (!result.success) return result;
        staged.Snapshot();
        if (staged.Dirty)
        {
            result = staged.WriteFile();
        }
        if (result.success)
        {
            std::swap(RootNodes, staged.RootNodes);
            std::swap(Baseline,staged.Baseline);
            Loaded = true;
        }
        return result;
    }

    RegistryResult OpenKeyRead(HKEY root, const wchar_t* subKey, HKEY& outKey) override
    {
        return Open(root, subKey, false, false, outKey);
    }

    RegistryResult OpenKeyReadWrite(HKEY root, const wchar_t* subKey, HKEY& outKey) override
    {
        return Open(root, subKey, true, false, outKey);
    }

    RegistryResult CreateKey(HKEY root, const wchar_t* subKey, HKEY& outKey) override
    {
        return Open(root, subKey, true, true, outKey);
    }

    RegistryResult CreateKeyExclusive(HKEY root, const wchar_t* subKey, HKEY& outKey) override
    {
        if (DeferWrites)
            return Open(root, subKey, true, true, outKey, true);
        outKey = nullptr;
        if (RootIndex(root) < 0)
            return RegistryResult::Error(ERROR_INVALID_PARAMETER);
        auto result = Update([&](IRegistry& staged) {
            HKEY created = nullptr;
            auto status = staged.CreateKeyExclusive(root, subKey, created);
            if (created) staged.CloseKey(created);
            return status;
        });
        return result.success ? OpenKeyReadWrite(root, subKey, outKey) : result;
    }

    RegistryResult EditSnapshot(const std::function<RegistryResult(IRegistry&)>& edit)
    {
        PosixRegistry snapshot(StorePath);
        snapshot.DeferWrites = true;
        auto status = snapshot.ReadLatest();
        if (!status.success)
            return status;
        snapshot.Snapshot();
        status = edit(snapshot);
        if (!status.success || !snapshot.Dirty)
            return status;
        return Update([&](IRegistry& destination)
                      {
            auto& latest = static_cast<PosixRegistry&>(destination);
            for (size_t i = 0; i < RootCount; ++i)
                latest.Dirty |= ApplyDelta(&snapshot.Baseline[i], *snapshot.RootNodes[i], *latest.RootNodes[i]);
            return RegistryResult::Ok(); });
    }

    RegistryResult Inspect(const std::function<RegistryResult(IRegistry&)>& read) const
    {
        PosixRegistry snapshot(StorePath);
        snapshot.DeferWrites = true;
        const auto loaded = snapshot.ReadLatest();
        return loaded.success ? read(snapshot) : loaded;
    }

    void CloseKey(HKEY key) override
    {
        std::lock_guard<std::mutex> guard(Lock);
        KeyHandle* h = reinterpret_cast<KeyHandle*>(key);
        if (Handles.erase(h) == 0)
            return;
        delete h;
        if (Handles.empty())
            Save();
    }

    RegistryResult DeleteKey(HKEY root, const wchar_t* subKey) override { return Delete(root, subKey, false); }
    RegistryResult DeleteKeyRecursive(HKEY root, const wchar_t* subKey) override { return Delete(root, subKey, true); }

    RegistryResult GetString(HKEY key, const wchar_t* valueName, std::wstring& value) override
    {
        Value v;
        RegistryResult r = Read(key, valueName, v);
        if (!r.success)
            return r;
        if (v.Type != REG_SZ && v.Type != REG_EXPAND_SZ)
            return RegistryResult::Error(ERROR_INVALID_DATATYPE);
        if (v.Data.size() % sizeof(wchar_t) != 0)
            return RegistryResult::Error(ERROR_INVALID_DATA);
        std::wstring text(reinterpret_cast<const wchar_t*>(v.Data.data()), v.Data.size() / sizeof(wchar_t));
        const size_t terminator = text.find(L'\0');
        if (terminator != std::wstring::npos)
            text.resize(terminator);
        value.swap(text);
        return RegistryResult::Ok();
    }

    RegistryResult GetDWord(HKEY key, const wchar_t* valueName, DWORD& value) override
    {
        Value v;
        RegistryResult r = Read(key, valueName, v);
        if (!r.success)
            return r;
        if (v.Type != REG_DWORD || v.Data.size() != sizeof(DWORD))
            return RegistryResult::Error(ERROR_INVALID_DATATYPE);
        std::memcpy(&value, v.Data.data(), sizeof(DWORD));
        return RegistryResult::Ok();
    }

    RegistryResult GetQWord(HKEY key, const wchar_t* valueName, uint64_t& value) override
    {
        Value v;
        RegistryResult r = Read(key, valueName, v);
        if (!r.success)
            return r;
        if (v.Type != REG_QWORD || v.Data.size() != sizeof(uint64_t))
            return RegistryResult::Error(ERROR_INVALID_DATATYPE);
        std::memcpy(&value, v.Data.data(), sizeof(uint64_t));
        return RegistryResult::Ok();
    }

    RegistryResult GetBinary(HKEY key, const wchar_t* valueName, std::vector<uint8_t>& value) override
    {
        Value v;
        RegistryResult r = Read(key, valueName, v);
        if (r.success)
            value.swap(v.Data);
        return r;
    }

    RegistryResult GetValue(HKEY key, const wchar_t* valueName, RegValueType& type, std::vector<uint8_t>& data) override
    {
        Value v;
        RegistryResult r = Read(key, valueName, v);
        if (r.success)
        {
            type = static_cast<RegValueType>(v.Type);
            data.swap(v.Data);
        }
        return r;
    }

    RegistryResult ReadValue(HKEY key, const wchar_t* valueName, RegValueType& type, void* data, DWORD& dataSize) override
    {
        Value v;
        RegistryResult r = Read(key, valueName, v);
        if (!r.success)
            return r;
        type = static_cast<RegValueType>(v.Type);
        const LONG result = Transfer(v, data, &dataSize);
        return result == ERROR_SUCCESS ? RegistryResult::Ok() : RegistryResult::Error(result);
    }

    RegistryResult SetString(HKEY key, const wchar_t* valueName, const wchar_t* value) override
    {
        if (value == nullptr)
            return RegistryResult::Error(ERROR_INVALID_PARAMETER);
        const size_t bytes = (std::wcslen(value) + 1) * sizeof(wchar_t);
        return Write(key, valueName, REG_SZ, value, bytes);
    }

    RegistryResult SetDWord(HKEY key, const wchar_t* valueName, DWORD value) override
    {
        return Write(key, valueName, REG_DWORD, &value, sizeof(value));
    }

    RegistryResult SetQWord(HKEY key, const wchar_t* valueName, uint64_t value) override
    {
        return Write(key, valueName, REG_QWORD, &value, sizeof(value));
    }

    RegistryResult SetBinary(HKEY key, const wchar_t* valueName, const void* data, size_t size) override
    {
        if (size > 0xFFFFFFFFu)
            return RegistryResult::Error(ERROR_ARITHMETIC_OVERFLOW);
        return Write(key, valueName, REG_BINARY, data, size);
    }

    RegistryResult WriteValue(HKEY key, const wchar_t* valueName, RegValueType type, const void* data,
                              DWORD dataSize) override
    {
        return Write(key, valueName, static_cast<DWORD>(type), data, dataSize);
    }

    RegistryResult DeleteValue(HKEY key, const wchar_t* valueName) override
    {
        std::lock_guard<std::mutex> guard(Lock);
        Node* node = nullptr;
        LONG error = Resolve(key, true, node);
        if (error != ERROR_SUCCESS)
            return RegistryResult::Error(error);
        const std::wstring name = valueName != nullptr ? valueName : L"";
        for (size_t i = 0; i < node->Values.size(); i++)
            if (SameName(node->Values[i].Name, name))
            {
                node->Values.erase(node->Values.begin() + long(i));
                Dirty = true;
                return RegistryResult::Ok();
            }
        return RegistryResult::Error(ERROR_FILE_NOT_FOUND);
    }

    RegistryResult EnumSubKeys(HKEY key, std::vector<std::wstring>& subKeys) override
    {
        subKeys.clear();
        std::lock_guard<std::mutex> guard(Lock);
        Node* node = nullptr;
        LONG error = Resolve(key, false, node);
        if (error != ERROR_SUCCESS)
            return RegistryResult::Error(error);
        for (const auto& c : node->Children)
            subKeys.push_back(c->Name);
        return RegistryResult::Ok();
    }

    RegistryResult EnumValues(HKEY key, std::vector<std::wstring>& valueNames) override
    {
        valueNames.clear();
        std::lock_guard<std::mutex> guard(Lock);
        Node* node = nullptr;
        LONG error = Resolve(key, false, node);
        if (error != ERROR_SUCCESS)
            return RegistryResult::Error(error);
        for (const Value& v : node->Values)
            valueNames.push_back(v.Name);
        return RegistryResult::Ok();
    }

    bool KeyExists(HKEY root, const wchar_t* subKey) override
    {
        std::lock_guard<std::mutex> guard(Lock);
        Node* base = nullptr;
        if (Resolve(root, false, base) != ERROR_SUCCESS)
            return false;
        return Walk(base, subKey) != nullptr;
    }

    bool ValueExists(HKEY key, const wchar_t* valueName) override
    {
        Value v;
        return Read(key, valueName, v).success;
    }

    RegistryResult EnumSubKeyAt(HKEY key, DWORD index, std::wstring& name) override
    {
        std::lock_guard<std::mutex> guard(Lock);
        Node* node = nullptr;
        LONG error = Resolve(key, false, node);
        if (error != ERROR_SUCCESS)
            return RegistryResult::Error(error);
        if (index >= node->Children.size())
            return RegistryResult::Error(ERROR_NO_MORE_ITEMS);
        name = node->Children[index]->Name;
        return RegistryResult::Ok();
    }

    RegistryResult EnumValueAt(HKEY key, DWORD index, std::wstring& name, DWORD* type, void* data,
                               DWORD* dataSize) override
    {
        std::lock_guard<std::mutex> guard(Lock);
        Node* node = nullptr;
        LONG error = Resolve(key, false, node);
        if (error != ERROR_SUCCESS)
            return RegistryResult::Error(error);
        if (index >= node->Values.size())
            return RegistryResult::Error(ERROR_NO_MORE_ITEMS);
        const Value& v = node->Values[index];
        if (type != nullptr)
            *type = v.Type;
        if (data != nullptr && dataSize == nullptr)
            return RegistryResult::Error(ERROR_INVALID_PARAMETER);
        if (dataSize != nullptr)
        {
            const LONG result = Transfer(v, data, dataSize);
            if (result != ERROR_SUCCESS)
                return RegistryResult::Error(result);
        }
        name = v.Name;
        return RegistryResult::Ok();
    }

    RegistryResult CopyTree(HKEY sourceRoot, const wchar_t* sourceSubKey, HKEY target) override
    {
        std::lock_guard<std::mutex> guard(Lock);
        Node* base = nullptr;
        LONG error = Resolve(sourceRoot, false, base);
        if (error != ERROR_SUCCESS)
            return RegistryResult::Error(error);
        Node* source = Walk(base, sourceSubKey);
        if (source == nullptr)
            return RegistryResult::Error(ERROR_FILE_NOT_FOUND);
        Node* destination = nullptr;
        error = Resolve(target, true, destination);
        if (error != ERROR_SUCCESS)
            return RegistryResult::Error(error);
        const Node snapshot = Clone(*source);
        Merge(snapshot, *destination);
        Dirty = true;
        return RegistryResult::Ok();
    }

public:
    size_t Malformed = 0;

    bool FileParses()
    {
        Loaded = true;
        Malformed = 0;
        std::FILE* f = std::fopen(StorePath.c_str(), "rb");
        if (f == nullptr)
            return false;
        std::string bytes;
        char chunk[65536];
        size_t n;
        while ((n = std::fread(chunk, 1, sizeof(chunk), f)) > 0)
            bytes.append(chunk, n);
        const bool complete = !std::ferror(f);
        std::fclose(f);
        Parse(DecodeFile(bytes));
        return complete && Malformed == 0;
    }

private:
    void EnsureLoaded()
    {
        if (Loaded)
            return;
        Loaded = true;
        std::FILE* f = std::fopen(StorePath.c_str(), "rb");
        if (f == nullptr)
            return;
        std::string bytes;
        char chunk[65536];
        size_t n;
        while ((n = std::fread(chunk, 1, sizeof(chunk), f)) > 0)
            bytes.append(chunk, n);
        std::fclose(f);
        Parse(DecodeFile(bytes));
        Snapshot();
    }

    void Snapshot()
    {
        for(size_t i=0;i<RootCount;++i) Baseline[i]=Clone(*RootNodes[i]);
    }

    RegistryResult ReadLatest()
    {
        struct stat info{};
        if (stat(StorePath.c_str(),&info)==0)
            return FileParses()?RegistryResult::Ok():RegistryResult::Error(ERROR_INVALID_DATA);
        if(errno!=ENOENT) return RegistryResult::Error(SalWin32ErrorFromErrno(errno));
        Loaded=true;
        return RegistryResult::Ok();
    }

    struct FileLock
    {
        int fd=-1;
        ~FileLock(){if(fd>=0) close(fd);}
    };
    RegistryResult LockStore(FileLock& lock)
    {
        if(!MakeDirectories(StorePath)) return RegistryResult::Error(SalWin32ErrorFromErrno(errno));
        lock.fd=open((StorePath+".writer.lock").c_str(), O_CREAT|O_RDWR|O_CLOEXEC|O_NOFOLLOW,0600);
        if(lock.fd<0) return RegistryResult::Error(SalWin32ErrorFromErrno(errno));
        while(flock(lock.fd,LOCK_EX)<0)
            if(errno!=EINTR) return RegistryResult::Error(SalWin32ErrorFromErrno(errno));
        return RegistryResult::Ok();
    }

    int RootIndex(HKEY key) const
    {
        for (size_t i = 0; i < RootCount; i++)
            if (Roots[i].Key == key)
                return int(i);
        return -1;
    }

    LONG Resolve(HKEY key, bool write, Node*& node)
    {
        EnsureLoaded();
        node = nullptr;
        const int root = RootIndex(key);
        if (root >= 0)
        {
            if (write && Roots[root].Key != HKEY_CURRENT_USER)
                return ERROR_ACCESS_DENIED;
            node = RootNodes[root].get();
            return ERROR_SUCCESS;
        }
        KeyHandle* h = reinterpret_cast<KeyHandle*>(key);
        if (Handles.count(h) == 0)
            return ERROR_INVALID_HANDLE;
        if (h->Target->Deleted)
            return ERROR_KEY_DELETED;
        if (write && !h->Writable)
            return ERROR_ACCESS_DENIED;
        node = h->Target.get();
        return ERROR_SUCCESS;
    }

    static Node* Walk(Node* base, const wchar_t* subKey)
    {
        for (const std::wstring& part : SplitPath(subKey))
        {
            std::shared_ptr<Node> child = base->Child(part);
            if (child == nullptr)
                return nullptr;
            base = child.get();
        }
        return base;
    }

    static std::shared_ptr<Node> SharedOf(Node* node)
    {
        for (const auto& c : node->Parent->Children)
            if (c.get() == node)
                return c;
        return nullptr;
    }

    RegistryResult Open(HKEY root, const wchar_t* subKey, bool write, bool create, HKEY& outKey, bool exclusive = false)
    {
        outKey = nullptr;
        std::lock_guard<std::mutex> guard(Lock);
        Node* base = nullptr;
        LONG error = Resolve(root, write || create, base);
        if (error != ERROR_SUCCESS)
            return RegistryResult::Error(error);
        if (exclusive && Walk(base, subKey))
            return RegistryResult::Error(ERROR_ALREADY_EXISTS);
        const int rootIndex = RootIndex(root);
        std::shared_ptr<Node> node = rootIndex >= 0 ? RootNodes[rootIndex] : reinterpret_cast<KeyHandle*>(root)->Target;
        for (const std::wstring& part : SplitPath(subKey))
        {
            std::shared_ptr<Node> child = node->Child(part);
            if (child == nullptr)
            {
                if (!create)
                    return RegistryResult::Error(ERROR_FILE_NOT_FOUND);
                child = node->AddChild(part);
                Dirty = true;
            }
            node = child;
        }
        KeyHandle* h = new KeyHandle;
        h->Target = node;
        h->Writable = write || create;
        Handles.insert(h);
        outKey = reinterpret_cast<HKEY>(h);
        return RegistryResult::Ok();
    }

    RegistryResult Delete(HKEY root, const wchar_t* subKey, bool recursive)
    {
        std::lock_guard<std::mutex> guard(Lock);
        Node* base = nullptr;
        LONG error = Resolve(root, true, base);
        if (error != ERROR_SUCCESS)
            return RegistryResult::Error(error);
        if (SplitPath(subKey).empty())
        {
            if (!recursive)
                return RegistryResult::Error(ERROR_INVALID_PARAMETER);
            for (const auto& c : base->Children)
                MarkDeleted(*c);
            base->Children.clear();
            base->Values.clear();
            Dirty = true;
            return RegistryResult::Ok();
        }
        Node* node = Walk(base, subKey);
        if (node == nullptr)
            return RegistryResult::Error(ERROR_FILE_NOT_FOUND);
        if (!recursive && !node->Children.empty())
            return RegistryResult::Error(ERROR_ACCESS_DENIED);
        Node* parent = node->Parent;
        std::shared_ptr<Node> keep = SharedOf(node);
        parent->Children.erase(std::remove(parent->Children.begin(), parent->Children.end(), keep),
                               parent->Children.end());
        MarkDeleted(*node);
        Dirty = true;
        return RegistryResult::Ok();
    }

    RegistryResult Read(HKEY key, const wchar_t* valueName, Value& out)
    {
        std::lock_guard<std::mutex> guard(Lock);
        Node* node = nullptr;
        LONG error = Resolve(key, false, node);
        if (error != ERROR_SUCCESS)
            return RegistryResult::Error(error);
        const Value* v = node->FindValue(valueName != nullptr ? valueName : L"");
        if (v == nullptr)
            return RegistryResult::Error(ERROR_FILE_NOT_FOUND);
        out = *v;
        return RegistryResult::Ok();
    }

    RegistryResult Write(HKEY key, const wchar_t* valueName, DWORD type, const void* data, size_t size)
    {
        if (data == nullptr && size != 0)
            return RegistryResult::Error(ERROR_INVALID_PARAMETER);
        std::lock_guard<std::mutex> guard(Lock);
        Node* node = nullptr;
        LONG error = Resolve(key, true, node);
        if (error != ERROR_SUCCESS)
            return RegistryResult::Error(error);
        const std::wstring name = valueName != nullptr ? valueName : L"";
        Value* v = node->FindValue(name);
        if (v == nullptr)
        {
            node->Values.push_back(Value());
            v = &node->Values.back();
            v->Name = name;
        }
        v->Type = type;
        const uint8_t* bytes = static_cast<const uint8_t*>(data);
        v->Data.assign(bytes, bytes + size);
        Dirty = true;
        return RegistryResult::Ok();
    }

    static LONG Transfer(const Value& v, void* data, DWORD* dataSize)
    {
        const DWORD capacity = data != nullptr ? *dataSize : 0;
        const DWORD stored = DWORD(v.Data.size());
        if (data == nullptr)
        {
            *dataSize = stored;
            return ERROR_SUCCESS;
        }
        DWORD required = stored;
        DWORD missing = 0;
        const DWORD unit = DWORD(sizeof(wchar_t));
        if (IsStringType(v.Type))
        {
            const DWORD terminators = v.Type == REG_MULTI_SZ ? 2 : 1;
            const DWORD units = stored / unit;
            const wchar_t* text = reinterpret_cast<const wchar_t*>(v.Data.data());
            if (units == 0 || text[units - 1] != 0)
                missing = terminators;
            else if (terminators == 2 && (units < 2 || text[units - 2] != 0))
                missing = 1;
            required = (units + missing) * unit;
            if (capacity < required)
            {
                *dataSize = required;
                return ERROR_MORE_DATA;
            }
            std::memcpy(data, v.Data.data(), units * unit);
            std::memset(static_cast<uint8_t*>(data) + units * unit, 0, missing * unit);
            *dataSize = required;
            return ERROR_SUCCESS;
        }
        if (capacity < stored)
        {
            *dataSize = stored;
            return ERROR_MORE_DATA;
        }
        if (stored != 0)
            std::memcpy(data, v.Data.data(), stored);
        *dataSize = stored;
        return ERROR_SUCCESS;
    }

    static Node Clone(const Node& source)
    {
        Node copy;
        copy.Name = source.Name;
        copy.Values = source.Values;
        for (const auto& c : source.Children)
        {
            auto child = std::make_shared<Node>(Clone(*c));
            copy.Children.push_back(child);
        }
        return copy;
    }

    static void Merge(const Node& source, Node& target)
    {
        for (const Value& v : source.Values)
        {
            Value* existing = target.FindValue(v.Name);
            if (existing != nullptr)
                *existing = v;
            else
                target.Values.push_back(v);
        }
        for (const auto& c : source.Children)
        {
            std::shared_ptr<Node> child = target.Child(c->Name);
            if (child == nullptr)
                child = target.AddChild(c->Name);
            Merge(*c, *child);
        }
    }

    Node* NodeForPath(const std::wstring& path, bool create, Node** parentOut = nullptr)
    {
        const size_t slash = path.find(L'\\');
        const std::wstring rootName = path.substr(0, slash);
        int root = -1;
        for (size_t i = 0; i < RootCount; i++)
            if (SameName(rootName, Roots[i].Name) || SameName(rootName, Roots[i].ShortName))
                root = int(i);
        if (root < 0)
            return nullptr;
        Node* node = RootNodes[root].get();
        if (parentOut != nullptr)
            *parentOut = nullptr;
        if (slash == std::wstring::npos)
            return node;
        for (const std::wstring& part : SplitPath(path.c_str() + slash + 1))
        {
            std::shared_ptr<Node> child = node->Child(part);
            if (child == nullptr)
            {
                if (!create)
                    return nullptr;
                child = node->AddChild(part);
            }
            if (parentOut != nullptr)
                *parentOut = node;
            node = child.get();
        }
        return node;
    }

    void Parse(const std::wstring& text)
    {
        std::vector<std::wstring> lines;
        std::wstring current;
        bool continuing = false;
        size_t start = 0;
        while (start <= text.size())
        {
            size_t end = text.find(L'\n', start);
            if (end == std::wstring::npos)
                end = text.size();
            std::wstring line = text.substr(start, end - start);
            start = end + 1;
            if (!line.empty() && line.back() == L'\r')
                line.pop_back();
            if (continuing)
                line.erase(0, line.find_first_not_of(L" \t") == std::wstring::npos ? line.size() : line.find_first_not_of(L" \t"));
            current += line;
            const size_t last = current.find_last_not_of(L" \t");
            if (last != std::wstring::npos && current[last] == L'\\' && current[0] != L'[' &&
                current.find(L"=hex") != std::wstring::npos)
            {
                current.resize(last);
                continuing = true;
                continue;
            }
            lines.push_back(current);
            current.clear();
            continuing = false;
        }
        Node* key = nullptr;
        for (const std::wstring& raw : lines)
        {
            const size_t first = raw.find_first_not_of(L" \t");
            if (first == std::wstring::npos)
                continue;
            const std::wstring line = raw.substr(first);
            if (line[0] == L';' || line == L"Windows Registry Editor Version 5.00" || line == L"REGEDIT4")
                continue;
            if (line[0] == L'[')
            {
                const size_t close = line.rfind(L']');
                if (close == std::wstring::npos)
                {
                    Malformed++;
                    key = nullptr;
                    continue;
                }
                std::wstring path = line.substr(1, close - 1);
                if (!path.empty() && path[0] == L'-')
                {
                    Node* parent = nullptr;
                    Node* doomed = NodeForPath(path.substr(1), false, &parent);
                    if (doomed != nullptr && parent != nullptr)
                    {
                        std::shared_ptr<Node> keep = SharedOf(doomed);
                        parent->Children.erase(std::remove(parent->Children.begin(), parent->Children.end(), keep),
                                               parent->Children.end());
                        MarkDeleted(*doomed);
                    }
                    key = nullptr;
                    continue;
                }
                key = NodeForPath(path, true);
                continue;
            }
            if (key == nullptr)
                continue;
            Value v;
            size_t pos = 0;
            if (line[0] == L'@')
                pos = 1;
            else if (!ParseQuoted(line, pos, v.Name))
            {
                Malformed++;
                continue;
            }
            if (pos >= line.size() || line[pos] != L'=')
            {
                Malformed++;
                continue;
            }
            const std::wstring data = line.substr(pos + 1);
            if (data == L"-")
            {
                for (size_t i = 0; i < key->Values.size(); i++)
                    if (SameName(key->Values[i].Name, v.Name))
                        key->Values.erase(key->Values.begin() + long(i));
                continue;
            }
            if (!ParseData(data, v))
            {
                Malformed++;
                continue;
            }
            Value* existing = key->FindValue(v.Name);
            if (existing != nullptr)
                *existing = v;
            else
                key->Values.push_back(v);
        }
    }

    static bool MakeDirectories(const std::string& path)
    {
        for (size_t slash = path.find('/', 1); slash != std::string::npos; slash = path.find('/', slash + 1))
        {
            const std::string dir = path.substr(0, slash);
            if (mkdir(dir.c_str(), 0700) != 0 && errno != EEXIST)
                return false;
        }
        return true;
    }

    static bool ApplyDelta(const Node* before,const Node& after,Node& target)
    {
        bool changed=before==nullptr;
        auto value=[](const Node& n,const std::wstring& name)->const Value*{
            for(const auto& v:n.Values) if(SameName(v.Name,name)) return &v;
            return nullptr;
        };
        if(before)
        {
            for(const auto& v:before->Values)
                if(!value(after,v.Name))
                {
                    target.Values.erase(std::remove_if(target.Values.begin(),target.Values.end(),[&](const Value& old){return SameName(old.Name,v.Name);}),target.Values.end());
                    changed=true;
                }
            for(const auto& child:before->Children)
                if(!after.Child(child->Name))
                {
                    target.Children.erase(std::remove_if(target.Children.begin(),target.Children.end(),[&](const auto& old){return SameName(old->Name,child->Name);}),target.Children.end());
                    changed=true;
                }
        }
        for(const auto& v:after.Values)
        {
            const Value* old=before?value(*before,v.Name):nullptr;
            if(old && old->Type==v.Type && old->Data==v.Data) continue;
            if(auto* existing=target.FindValue(v.Name)) *existing=v; else target.Values.push_back(v);
            changed=true;
        }
        for(const auto& child:after.Children)
        {
            const auto prior=before?before->Child(child->Name):nullptr;
            auto dest=target.Child(child->Name);
            if(dest) changed=ApplyDelta(prior.get(),*child,*dest) || changed;
            else
            {
                Node delta;
                if(ApplyDelta(prior.get(),*child,delta))
                {Merge(delta,*target.AddChild(child->Name));changed=true;}
            }
        }
        return changed;
    }

    RegistryResult Save()
    {
        if (!Dirty || DeferWrites)
            return RegistryResult::Ok();
        FileLock writer;
        auto result=LockStore(writer);
        if(!result.success) return result;
        PosixRegistry latest(StorePath);
        latest.DeferWrites=true;
        result=latest.ReadLatest();
        if(!result.success) return result;
        for(size_t i=0;i<RootCount;++i)
            ApplyDelta(&Baseline[i],*RootNodes[i],*latest.RootNodes[i]);
        for(size_t i=0;i<RootCount;++i)
            latest.Baseline[i]=Clone(Handles.empty()?*latest.RootNodes[i]:*RootNodes[i]);
        result=latest.WriteFile();
        if(result.success)
        {
            if(Handles.empty()) std::swap(RootNodes,latest.RootNodes);
            std::swap(Baseline,latest.Baseline);
            Dirty=false;
        }
        return result;
    }

    RegistryResult WriteFile()
    {
        std::wstring out = L"Windows Registry Editor Version 5.00\r\n\r\n";
        for (size_t i = 0; i < RootCount; i++)
            for (const auto& c : RootNodes[i]->Children)
                WriteNode(*c, std::wstring(Roots[i].Name) + L"\\" + c->Name, out);
        for (size_t i = 0; i < RootCount; i++)
            if (!RootNodes[i]->Values.empty())
            {
                out += std::wstring(L"[") + Roots[i].Name + L"]\r\n";
                for (const Value& v : RootNodes[i]->Values)
                    out += ValueLine(v) + L"\r\n";
                out += L"\r\n";
            }
        const std::string bytes = SalUtf8FromWide(out);
        if (!MakeDirectories(StorePath))
            return RegistryResult::Error(LONG(SalWin32ErrorFromErrno(errno)));
        std::string temporary = StorePath + ".tmp.XXXXXX";
        const int fd=mkstemp(temporary.data());
        if(fd<0) return RegistryResult::Error(SalWin32ErrorFromErrno(errno));
        std::FILE* f = fdopen(fd, "wb");
        if (f == nullptr)
        {
            const int error=errno;
            close(fd); std::remove(temporary.c_str());
            return RegistryResult::Error(SalWin32ErrorFromErrno(error));
        }
        const bool written = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
        const bool flushed = std::fflush(f) == 0 && fsync(fileno(f)) == 0;
        const int closeResult = std::fclose(f);
        if (!written || !flushed || closeResult != 0 || std::rename(temporary.c_str(), StorePath.c_str()) != 0)
        {
            const int error = errno;
            std::remove(temporary.c_str());
            return RegistryResult::Error(LONG(SalWin32ErrorFromErrno(error != 0 ? error : EIO)));
        }
        Dirty = false;
        return RegistryResult::Ok();
    }

    std::string StorePath;
    std::mutex Lock;
    bool Loaded = false;
    bool Dirty = false;
    bool DeferWrites = false;
    std::shared_ptr<Node> RootNodes[RootCount];
    Node Baseline[RootCount];
    std::set<KeyHandle*> Handles;
};
}

std::string SalDefaultRegistryStorePath()
{
    const char* config = std::getenv("XDG_CONFIG_HOME");
    std::string base;
    if (config != nullptr && config[0] == '/')
        base = config;
    else
    {
        const char* home = std::getenv("HOME");
        base = std::string(home != nullptr ? home : "") + "/.config";
    }
    return base + "/sally/sally.reg";
}

IRegistry* GetPosixRegistry()
{
    static PosixRegistry registry(SalDefaultRegistryStorePath());
    return &registry;
}

bool PosixRegistryFileParses(const std::string& path)
{
    PosixRegistry probe(path);
    return probe.FileParses();
}

std::unique_ptr<IRegistry> CreatePosixRegistry(const std::string& storePath)
{
    return std::unique_ptr<IRegistry>(new PosixRegistry(storePath));
}

RegistryResult FlushPosixRegistry(IRegistry* registry)
{
    PosixRegistry* posix = dynamic_cast<PosixRegistry*>(registry);
    if (posix == nullptr)
        return RegistryResult::Error(ERROR_INVALID_PARAMETER);
    return posix->Flush();
}

RegistryResult UpdatePosixRegistry(IRegistry& registry, const std::function<RegistryResult(IRegistry&)>& edit)
{
    auto* store = dynamic_cast<PosixRegistry*>(&registry);
    return store ? store->Update(edit) : RegistryResult::Error(ERROR_INVALID_PARAMETER);
}

RegistryResult EditPosixRegistrySnapshot(IRegistry& registry, const std::function<RegistryResult(IRegistry&)>& edit)
{
    auto* store = dynamic_cast<PosixRegistry*>(&registry);
    return store ? store->EditSnapshot(edit) : RegistryResult::Error(ERROR_INVALID_PARAMETER);
}

RegistryResult InspectPosixRegistry(IRegistry& registry, const std::function<RegistryResult(IRegistry&)>& read)
{
    auto* store = dynamic_cast<PosixRegistry*>(&registry);
    return store ? store->Inspect(read) : RegistryResult::Error(ERROR_INVALID_PARAMETER);
}
