// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "Terminal.h"
#include "TextConverter.h"
#include <array>
#include <limits>

namespace winscp {
namespace {
class TransferHandle
{
public:
    TransferHandle(SftpFileSystem& fs, std::string handle) : fs_(fs), handle_(std::move(handle)) {}
    ~TransferHandle() { if (live_ && fs_.Connected()) { try { fs_.CloseHandle(handle_); } catch (...) { fs_.Disconnect(); } } }
    const std::string& Get() const { return handle_; }
    void Close(const OperationContext& context) { fs_.CloseHandle(handle_, context); live_ = false; }
private:
    SftpFileSystem& fs_; std::string handle_; bool live_ = true;
};
void Advance(std::uint64_t& offset, std::size_t count, const OperationContext& operation)
{
    if (count > (std::numeric_limits<std::uint64_t>::max)() - offset) throw std::overflow_error("Transfer offset overflow");
    offset += count;
    if (operation.progress) operation.progress(offset);
}
void Seek(std::ios& stream, std::uint64_t offset)
{
    if (offset > std::uint64_t((std::numeric_limits<std::streamoff>::max)()))
        throw std::overflow_error("Local stream offset is out of range");
    if (!stream) throw std::runtime_error("Local transfer stream is not ready");
}
}
std::uint64_t Terminal::Download(const std::string& path, std::ostream& output,
    const CopyParam& params, const OperationContext& context)
{
    if (params.textMode && params.resumeOffset) throw std::invalid_argument("Cannot resume a converted text transfer by byte offset");
    Seek(output, params.resumeOffset);
    if (params.resumeOffset) {
        const auto remote = fs_.ReadFile(path, true, context);
        if (!remote.size || *remote.size < params.resumeOffset) throw std::runtime_error("Remote download source is shorter than the resume offset");
        output.seekp(0, std::ios::end);
        if (!output || output.tellp() < static_cast<std::streamoff>(params.resumeOffset)) throw std::runtime_error("Local output is shorter than the resume offset");
        output.seekp(static_cast<std::streamoff>(params.resumeOffset)); if (!output) throw std::runtime_error("Cannot resume local output stream");
    }
    TransferHandle handle(fs_, fs_.OpenFile(path, 1, context));
    auto offset = params.resumeOffset;
    std::optional<TextConverter> converter;
    if (params.textMode) converter.emplace(params.remoteEol, params.localEol, params.removeBom, params.removeCtrlZ);
    while (auto data = fs_.Read(handle.Get(), offset, 32768, context)) {
        const auto converted = converter ? converter->Feed(*data) : *data;
        output.write(converted.data(), static_cast<std::streamsize>(converted.size()));
        if (!output) throw std::runtime_error("Writing local transfer stream failed");
        Advance(offset, data->size(), context);
    }
    if (converter) { const auto tail = converter->Finish(); output.write(tail.data(), static_cast<std::streamsize>(tail.size())); }
    output.flush();
    if (!output) throw std::runtime_error("Flushing local transfer stream failed");
    handle.Close(context); return offset;
}
std::uint64_t Terminal::Upload(std::istream& input, const std::string& path,
    const CopyParam& params, const OperationContext& context)
{
    if (params.textMode && params.resumeOffset) throw std::invalid_argument("Cannot resume a converted text transfer by byte offset");
    Seek(input, params.resumeOffset);
    if (params.resumeOffset) { input.seekg(static_cast<std::streamoff>(params.resumeOffset)); if (!input) throw std::runtime_error("Cannot resume local input stream"); }
    if (params.resumeOffset) {
        const auto remote = fs_.ReadFile(path, true, context);
        if (remote.size != params.resumeOffset) throw std::runtime_error("Remote upload destination differs from the resume offset");
    }
    // SSH_FXF_WRITE | CREAT, with EXCL for an unconfirmed destination, or TRUNC
    // for a confirmed overwrite. Resume opens an existing file without truncation.
    const auto flags = params.resumeOffset ? 2u : (2u | 8u | (params.overwrite ? 16u : 32u));
    return UploadToHandle(input, fs_.OpenFile(path, flags, context), params, context);
}
std::uint64_t Terminal::UploadToHandle(std::istream& input, std::string remoteHandle,
    const CopyParam& params, const OperationContext& context)
{
    TransferHandle handle(fs_, std::move(remoteHandle));
    if (params.textMode && params.resumeOffset) throw std::invalid_argument("Cannot resume a converted text transfer by byte offset");
    Seek(input, params.resumeOffset);
    if (params.resumeOffset) { input.seekg(static_cast<std::streamoff>(params.resumeOffset)); if (!input) throw std::runtime_error("Cannot resume local input stream"); }
    auto offset = params.resumeOffset;
    std::array<char, 32768> block;
    std::optional<TextConverter> converter;
    if (params.textMode) converter.emplace(params.localEol, params.remoteEol, params.removeBom, params.removeCtrlZ);
    auto write = [&](std::string_view data) {
        while (!data.empty()) {
            const auto count = (std::min)(data.size(), std::size_t(32768));
            fs_.Write(handle.Get(), offset, data.substr(0, count), context);
            Advance(offset, count, context); data.remove_prefix(count);
        }
    };
    for (;;) {
        input.read(block.data(), block.size());
        const auto count = input.gcount();
        if (input.bad() || (input.fail() && !input.eof())) throw std::runtime_error("Reading local transfer stream failed");
        if (count) {
            const auto data = std::string_view(block.data(), static_cast<std::size_t>(count));
            if (converter) write(converter->Feed(data)); else write(data);
        }
        if (input.eof()) break;
    }
    if (converter) write(converter->Finish());
    handle.Close(context); return offset;
}
}
