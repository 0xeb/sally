// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "FileMasks.h"
#include <algorithm>
#include <limits>

namespace winscp {
namespace {
std::string Trim(std::string value)
{
    const auto first = value.find_first_not_of(" \t\r\n"), last = value.find_last_not_of(" \t\r\n");
    return first == std::string::npos ? std::string() : value.substr(first, last - first + 1);
}
std::vector<std::string_view> Characters(std::string_view text)
{
    if (text.size() > 262144) throw std::invalid_argument("Mask input exceeds its length bound");
    std::vector<std::string_view> result;
    for (std::size_t at = 0; at < text.size();) {
        const auto first = static_cast<unsigned char>(text[at]);
        const unsigned count = first < 0x80 ? 1 : (first & 0xe0) == 0xc0 ? 2 : (first & 0xf0) == 0xe0 ? 3 : (first & 0xf8) == 0xf0 ? 4 : 0;
        if (!count || !first || text.size() - at < count) throw std::invalid_argument("Mask input is not valid UTF-8");
        std::uint32_t scalar = first & (count == 1 ? 0x7f : count == 2 ? 0x1f : count == 3 ? 0x0f : 0x07);
        for (unsigned i = 1; i < count; ++i) {
            const auto next = static_cast<unsigned char>(text[at + i]);
            if ((next & 0xc0) != 0x80) throw std::invalid_argument("Mask input is not valid UTF-8");
            scalar = (scalar << 6) | (next & 0x3f);
        }
        if ((count == 2 && scalar < 0x80) || (count == 3 && scalar < 0x800) || (count == 4 && scalar < 0x10000) ||
            scalar > 0x10ffff || (scalar >= 0xd800 && scalar <= 0xdfff)) throw std::invalid_argument("Mask input is not valid UTF-8");
        result.push_back(text.substr(at, count)); at += count;
    }
    return result;
}
int DefaultCompare(std::string_view left, std::string_view right)
{
    auto fold = [](std::string value) { for (auto& c : value) if (c >= 'A' && c <= 'Z') c += 'a' - 'A'; return value; };
    const auto a = fold(std::string(left)), b = fold(std::string(right)); return a < b ? -1 : a > b ? 1 : 0;
}
std::string MaskPart(std::string_view part, std::string_view mask)
{
    const auto source = Characters(part), pattern = Characters(mask);
    std::size_t at = 0; std::string result; bool escaped = false;
    for (const auto value : pattern) {
        if (!escaped && value == "\\") { escaped = true; continue; }
        if (!escaped && value == "*") {
            while (at < source.size()) result += source[at++];
        } else if (!escaped && value == "?") {
            if (at < source.size()) result += source[at++];
        } else {
            result += value; if (at < source.size()) ++at;
        }
        escaped = false;
    }
    if (escaped) throw std::invalid_argument("An operation name mask ends with an incomplete escape");
    return result;
}
struct Token
{
    enum Kind { Literal, Star, Any, Class } kind = Literal;
    std::string text;
    bool negate = false;
    std::vector<std::pair<std::string, std::string>> ranges;
};
struct Pattern
{
    std::vector<Token> tokens;
    bool any = false, noExtension = false;
    Pattern() = default;
    Pattern(const std::string& text, const FileMasks::Compare& compare)
    {
        if (text.empty() || text == "*" || text == "*.*") { any = true; return; }
        noExtension = text == "*.";
        const auto characters = Characters(text);
        for (std::size_t i = 0; i < characters.size(); ++i) {
            const auto value = characters[i]; Token token;
            if (value == "*") token.kind = Token::Star;
            else if (value == "?") token.kind = Token::Any;
            else if (value == "[") {
                token.kind = Token::Class; ++i;
                if (i < characters.size() && (characters[i] == "!" || characters[i] == "^")) { token.negate = true; ++i; }
                while (i < characters.size() && characters[i] != "]") {
                    auto low = characters[i], high = low;
                    if (i + 2 < characters.size() && characters[i + 1] == "-" && characters[i + 2] != "]") { high = characters[i + 2]; i += 2; }
                    if (compare(low, high) > 0) throw std::invalid_argument("A mask character range is reversed");
                    token.ranges.emplace_back(low, high); ++i;
                }
                if (i >= characters.size() || token.ranges.empty()) throw std::invalid_argument("A mask character class is empty or incomplete");
            } else token.text = value;
            tokens.push_back(std::move(token));
        }
    }
    bool Matches(const std::string& text, const FileMasks::Compare& compare) const
    {
        if (any) return true;
        if (noExtension && text.find('.') == std::string::npos) return true;
        const auto characters = Characters(text);
        std::size_t at = 0, token = 0, star = std::string::npos, retry = 0, budget = 1000000;
        while (at < characters.size()) {
            if (!budget--) throw std::invalid_argument("Mask matching exceeds its operation bound");
            if (token < tokens.size() && tokens[token].kind == Token::Star) { star = token++; retry = at; continue; }
            bool matches = false;
            if (token < tokens.size()) {
                const auto& rule = tokens[token];
                if (rule.kind == Token::Any) matches = true;
                else if (rule.kind == Token::Literal) matches = compare(characters[at], rule.text) == 0;
                else if (rule.kind == Token::Class) {
                    for (const auto& range : rule.ranges) if (compare(characters[at], range.first) >= 0 && compare(characters[at], range.second) <= 0) { matches = true; break; }
                    if (rule.negate) matches = !matches;
                }
            }
            if (matches) { ++at; ++token; }
            else if (star != std::string::npos && retry < characters.size()) { token = star + 1; at = ++retry; }
            else return false;
        }
        while (token < tokens.size() && tokens[token].kind == Token::Star) ++token;
        return token == tokens.size();
    }
};
std::uint64_t Size(std::string text)
{
    text.erase(std::remove_if(text.begin(), text.end(), [](char c) { return c == ' ' || c == '\t'; }), text.end());
    for (auto& c : text) if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
    if (!text.empty() && text.back() == 'B') text.pop_back();
    if (!text.empty() && text.back() == 'I') text.pop_back();
    std::uint64_t multiplier = 1;
    if (!text.empty()) {
        const std::string units = "KMGTPE"; const auto unit = units.find(text.back());
        if (unit != std::string::npos) { multiplier <<= (unit + 1) * 10; text.pop_back(); }
    }
    if (text.empty()) throw std::invalid_argument("A mask size bound is empty");
    std::uint64_t whole = 0, fraction = 0, denominator = 1; bool decimal = false, digit = false;
    const auto maximum = (std::numeric_limits<std::uint64_t>::max)();
    for (const auto c : text) {
        if (c == '.' && !decimal) { decimal = true; continue; }
        if (c < '0' || c > '9') throw std::invalid_argument("A mask size bound is not a number");
        digit = true;
        if (!decimal) {
            if (whole > (maximum - (c - '0')) / 10) throw std::invalid_argument("A mask size bound exceeds its range");
            whole = whole * 10 + c - '0';
        } else {
            if (denominator >= 1000000) throw std::invalid_argument("A mask size bound has too many decimal places");
            denominator *= 10; fraction = fraction * 10 + c - '0';
        }
    }
    if (!digit || whole > maximum / multiplier) throw std::invalid_argument("A mask size bound exceeds its range");
    const auto partial = multiplier / denominator * fraction + (multiplier % denominator) * fraction / denominator;
    if (whole * multiplier > maximum - partial) throw std::invalid_argument("A mask size bound exceeds its range");
    return whole * multiplier + partial;
}
struct Bound { std::uint64_t size; bool inclusive; };
std::size_t SizeMarker(const std::string& text, std::size_t from = 0)
{
    bool inClass = false;
    for (std::size_t at = 0; at < text.size(); ++at) {
        if (text[at] == '[') inClass = true; else if (text[at] == ']') inClass = false;
        else if (!inClass && at >= from && (text[at] == '<' || text[at] == '>')) return at;
    }
    return std::string::npos;
}
struct Rule
{
    Pattern name, directory;
    bool directoryOnly = false, absolute = false;
    std::optional<Bound> low, high;
    Rule(std::string text, const FileMasks::Compare& compare)
    {
        auto marker = SizeMarker(text);
        auto path = Trim(text.substr(0, marker)); std::replace(path.begin(), path.end(), '\\', '/');
        directoryOnly = !path.empty() && path.back() == '/';
        if (directoryOnly) path.pop_back();
        const auto slash = path.find_last_of('/');
        absolute = !path.empty() && path.front() == '/';
        directory = Pattern(slash == std::string::npos ? "" : slash == 0 ? "/" : path.substr(0, slash), compare);
        name = Pattern(slash == std::string::npos ? path : path.substr(slash + 1), compare);
        while (marker != std::string::npos) {
            const bool lower = text[marker] == '>'; const auto next = SizeMarker(text, marker + 1);
            auto bound = Trim(text.substr(marker + 1, next == std::string::npos ? next : next - marker - 1));
            const bool inclusive = !bound.empty() && bound.front() == '=';
            if (inclusive) bound = Trim(bound.substr(1));
            auto& field = lower ? low : high;
            if (field) throw std::invalid_argument("A mask repeats a size bound");
            field = Bound{Size(bound), inclusive}; marker = next;
        }
    }
    bool Matches(const TreeEntry& entry, const std::string& relative, const std::string& full, const FileMasks::Compare& compare) const
    {
        const bool dir = entry.type == RemoteFileType::Directory;
        if (directoryOnly && !dir) return false;
        const auto& path = absolute ? full : relative;
        const auto slash = path.find_last_of('/'); const auto parent = slash == std::string::npos ? "" : slash == 0 ? "/" : path.substr(0, slash);
        if (!name.Matches(path.substr(slash == std::string::npos ? 0 : slash + 1), compare) || !directory.Matches(parent, compare)) return false;
        if ((low || high) && dir) return false;
        if (low && (entry.size < low->size || (entry.size == low->size && !low->inclusive))) return false;
        if (high && (entry.size > high->size || (entry.size == high->size && !high->inclusive))) return false;
        return true;
    }
};
}
std::string MaskFileName(std::string_view name, std::string_view mask)
{
    Characters(name); Characters(mask);
    std::string result(name);
    if (!mask.empty() && mask != "*" && mask != "*.*") {
        const auto dot = mask.rfind('.');
        if (dot == std::string_view::npos) result = MaskPart(name, mask);
        else {
            const auto sourceDot = name.rfind('.');
            const bool hasExtension = sourceDot != std::string_view::npos && sourceDot > 0;
            const auto extension = MaskPart(hasExtension ? name.substr(sourceDot + 1) : std::string_view{}, mask.substr(dot + 1));
            result = MaskPart(hasExtension ? name.substr(0, sourceDot) : name, mask.substr(0, dot));
            if (!extension.empty()) result += '.' + extension;
        }
    }
    if (result.empty() || result == "." || result == ".." || result.find_first_of("/\\") != std::string::npos)
        throw std::invalid_argument("An operation name mask produced an invalid destination name");
    return result;
}
struct FileMasks::State
{
    Compare compare;
    std::vector<Rule> include, exclude;
    bool directoryIncludes = false;
    State(const std::string& masks, Compare comparator) : compare(comparator ? std::move(comparator) : Compare(DefaultCompare))
    {
        if (masks.size() > 65536) throw std::invalid_argument("File masks exceed their length bound");
        bool excluding = false, inClass = false; std::size_t start = 0;
        for (std::size_t at = 0; at <= masks.size(); ++at) {
            const char c = at == masks.size() ? '\0' : masks[at];
            if (c == '[') inClass = true; else if (c == ']') inClass = false;
            if (at != masks.size() && (inClass || (c != ';' && c != ',' && c != '|'))) continue;
            const auto text = Trim(masks.substr(start, at - start));
            if (!text.empty()) {
                if (include.size() + exclude.size() >= 1024) throw std::invalid_argument("Too many file masks");
                auto& list = excluding ? exclude : include; list.emplace_back(text, compare);
                if (!excluding && list.back().directoryOnly) directoryIncludes = true;
            }
            if (c == '|') { if (excluding) throw std::invalid_argument("File masks have more than one exclude separator"); excluding = true; }
            start = at + 1;
        }
        if (inClass) throw std::invalid_argument("A file mask has an incomplete character class");
    }
};
FileMasks::FileMasks(std::string masks, Compare compare) : state_(std::make_shared<State>(masks, std::move(compare))) {}
bool FileMasks::Matches(const TreeEntry& entry, std::string_view root) const
{
    auto relative = entry.path; std::replace(relative.begin(), relative.end(), '\\', '/');
    auto base = std::string(root); std::replace(base.begin(), base.end(), '\\', '/');
    while (!base.empty() && base.back() == '/') base.pop_back();
    const auto full = relative.empty() || relative.front() == '/' || base.empty() ? relative : base + '/' + relative;
    const bool dir = entry.type == RemoteFileType::Directory;
    bool included = state_->include.empty() || (dir && !state_->directoryIncludes);
    for (const auto& rule : state_->include) if ((!dir || !state_->directoryIncludes || rule.directoryOnly) && rule.Matches(entry, relative, full, state_->compare)) { included = true; break; }
    if (!included) return false;
    for (const auto& rule : state_->exclude) if (rule.Matches(entry, relative, full, state_->compare)) return false;
    return true;
}
}
