// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "TextConverter.h"
#include <algorithm>
#include <stdexcept>

namespace winscp {
TextConverter::TextConverter(std::string sourceEol, std::string destinationEol, bool removeBom, bool removeCtrlZ)
    : source_(std::move(sourceEol)), destination_(std::move(destinationEol)), removeBom_(removeBom), removeCtrlZ_(removeCtrlZ)
{
    for (const auto* eol : {&source_, &destination_})
        if (*eol != "\n" && *eol != "\r\n" && *eol != "\r") throw std::invalid_argument("Unsupported text line ending");
}
std::string TextConverter::Feed(std::string_view data)
{
    if (finished_) throw std::logic_error("Text stream is already finished");
    pending_.append(data.data(), data.size()); return Process(false);
}
std::string TextConverter::Finish()
{
    if (finished_) throw std::logic_error("Text stream is already finished");
    finished_ = true; return Process(true);
}
std::string TextConverter::Process(bool final)
{
    if (!prefixDone_) {
        if (removeBom_ && pending_.size() < 3 && !final) return {};
        if (removeBom_ && pending_.compare(0, 3, "\xef\xbb\xbf") == 0) pending_.erase(0, 3);
        prefixDone_ = true;
    }
    if (final && removeCtrlZ_ && !pending_.empty() && pending_.back() == '\x1a') pending_.pop_back();
    const auto needed = (std::max)(source_.size(), destination_.size()) + (removeCtrlZ_ ? 1 : 0);
    std::string output;
    std::size_t position = 0;
    while (position < pending_.size() && (final || pending_.size() - position >= needed)) {
        if (pending_.compare(position, destination_.size(), destination_) == 0) {
            output += destination_; position += destination_.size();
        } else if (pending_.compare(position, source_.size(), source_) == 0) {
            output += destination_; position += source_.size();
        } else output += pending_[position++];
    }
    pending_.erase(0, position); return output;
}
}
