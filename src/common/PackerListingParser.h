// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// What an external archiver's "list" command printed, read by its table (SPackBrowseTable): the header up to the start
// line, one item per one or more lines, the footer from the stop line on. The output is a byte protocol: fields are
// found in bytes, and only an item's finished name and path are decoded, by the caller's 'decode'.

#include "PackerListingOutput.h"
#include "../pack_listing_date.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <type_traits>

namespace sally::pack
{
    struct ListedItem
    {
        std::wstring path; // the folders above it, '\\' between them; empty at the archive's top
        std::wstring name;
        bool directory = false;
        PackListingDate date = {1980, 1, 1};
        unsigned short hour = 0, minute = 0, second = 0;
        std::uint64_t size = 0;
        bool readOnly = false, archive = false, system = false, hidden = false;
    };

    enum class ListingResult
    {
        Done,
        Configuration, // an item has no readable name: the table does not fit the output
        Incomplete,    // the output ends before its footer
        Stopped,       // 'accept' refused an item
    };

    // The item's field number 'index' (from 1; 0: the archiver prints none). Fields are parted by blanks, line ends, ACE's
    // arrows and the table's own separator; the name ends only with its line
    inline const char* ListingField(const char* text, int index, int nameIndex, char separator)
    {
        if (index == 0)
            return nullptr;
        const auto parts = [separator](char c) { return c == ' ' || c == '\t' || c == 0x10 || c == 0x11 || c == separator; };
        while (*text != '\0' && parts(*text))
            text++;
        for (int i = 1; i != index; i++)
        {
            if (i == nameIndex)
                while (*text != '\0' && *text != '\n')
                    text++;
            else
                while (*text != '\0' && *text != '\n' && !parts(*text))
                    text++;
            while (*text != '\0' && (*text == '\n' || parts(*text)))
                text++;
        }
        return text;
    }

    template <class Table, class Decode>
    ListingResult ParseListingItem(const char* text, const Table& table, bool withoutSystem, Decode&& decode, ListedItem& item)
    {
        item = ListedItem();
        // 'withoutSystem' (ARJ): the column before these is missing, each is one to the left
        const auto field = [&](int index) {
            return ListingField(text, withoutSystem && index > 1 ? index - 1 : index, table.NameIdx, static_cast<char>(table.Separator));
        };
        const auto ends = [](char c) { return c == '\0' || c == '\n' || c == '\t' || c == ' '; };
        const auto number = [](const char*& at, auto& value) {
            while (*at >= '0' && *at <= '9')
                value = static_cast<std::remove_reference_t<decltype(value)>>(value * 10 + (*at++ - '0'));
        };

        const char* at = ListingField(text, table.NameIdx, table.NameIdx, static_cast<char>(table.Separator));
        if (at == nullptr)
            return ListingResult::Configuration;
        if (*at == '\\' || *at == '/')
            at++;
        std::string name;
        for (; *at != '\0' && *at != '\n'; at++)
            name.push_back(*at == '/' ? '\\' : *at);
        while (!name.empty() && (name.back() == ' ' || name.back() == '\t' || name.back() == static_cast<char>(table.Separator)))
            name.pop_back();
        if (name.empty())
            return ListingResult::Configuration;

        const char* const attributes = field(table.AttrIdx);
        // a folder: a separator at its end, or a D among its attributes
        item.directory = name.back() == '\\';
        if (item.directory)
            name.pop_back();
        else if (attributes != nullptr)
            for (at = attributes; !ends(*at); at++)
                item.directory |= *at == 'D' || *at == 'd';
        if (name.empty())
            return ListingResult::Configuration;
        const std::size_t separator = name.rfind('\\');
        const std::size_t begin = separator == std::string::npos ? 0 : separator + 1;
        if (!decode(name.data() + begin, name.size() - begin, item.name) || item.name.empty() || item.name.size() > 511 ||
            (separator != std::string::npos && !decode(name.data(), separator, item.path)))
            return ListingResult::Configuration;

        if ((at = field(std::abs(table.DateIdx))) != nullptr)
            item.date = ParsePackListingDate(at, table.DateYIdx, table.DateMIdx);
        if ((at = field(table.TimeIdx)) != nullptr)
        {
            const auto half = [&] {
                if (*at != 'a' && *at != 'p' && *at != 'A' && *at != 'P')
                    return;
                if (*at == 'p' || *at == 'P')
                    item.hour = static_cast<unsigned short>(item.hour + 12);
                at++;
                if (*at == 'm' || *at == 'M')
                    at++;
            };
            number(at, item.hour);
            if (*at != '\0')
                at++;
            number(at, item.minute);
            half();
            if (!ends(*at))
            {
                at++;
                number(at, item.second);
            }
            half();
        }
        if ((at = field(table.SizeIdx)) != nullptr)
            number(at, item.size);
        if (attributes != nullptr)
            for (at = attributes; !ends(*at); at++)
            {
                item.readOnly |= *at == 'R' || *at == 'r';
                item.archive |= *at == 'A' || *at == 'a';
                item.system |= *at == 'S' || *at == 's';
                item.hidden |= *at == 'H' || *at == 'h';
            }
        return ListingResult::Done;
    }

    // An item's line of RAR 5 and later with all eight columns filled: an encrypted file has a '*' before its attributes, a
    // folder no checksum (RAR 7: the column is left blank, so the name follows the time after 12 blanks, not after 2)
    inline std::string FillModernRarLine(std::string text)
    {
        std::size_t at = text.find_first_not_of(" \t");
        if (at != std::string::npos && text[at] == '*')
            text[at] = ' ';
        for (int column = 0; column < 6; column++) // to the end of the time
        {
            at = text.find_first_not_of(" \t", column == 0 ? 0 : at);
            at = at == std::string::npos ? at : text.find_first_of(" \t\r\n", at);
            if (at == std::string::npos)
                return text;
        }
        const std::size_t next = text.find_first_not_of(' ', at);
        if (next != std::string::npos && next - at >= 10)
            text.insert(at, "  00000000");
        return text;
    }

    // Every item of the listing given to 'accept' (false stops). 'line(i)': the line i of 'count', ended by its '\n'
    template <class Table, class Line, class Decode, class Accept>
    ListingResult ParseListing(int count, Line&& line, const Table& archiver, Decode&& decode, Accept&& accept)
    {
        Table table = archiver; // a modern RAR's banner selects its own layout
        bool modernRar = false;
        const auto begins = [](const char* text, const char* start) { return std::strncmp(text, start, std::strlen(start)) == 0; };
        const auto at = [&line](int i, std::size_t column) {
            const char* const text = line(i);
            return std::strlen(text) > column ? text[column] : '\0';
        };
        enum { Header, Items, Footer } part = Header;
        int toSkip = archiver.LinesToSkip, alwaysSkip = archiver.AlwaysSkip;
        for (int i = 0; i < count; i++)
        {
            if (part == Header)
            {
                if (begins(line(i), archiver.StartString))
                    part = Items;
                if (i == 1)
                    modernRar = ApplyRarListingBanner(line(i), table);
                continue;
            }
            if (alwaysSkip > 0)
            {
                alwaysSkip--;
                continue;
            }
            if (begins(line(i), archiver.StopString))
            {
                part = Footer;
                break;
            }
            if (toSkip > 0)
            {
                toSkip--;
                continue;
            }
            // ARJ32 prints two or four lines for an item, and an ARJ may leave out the system's column
            int lines = table.LinesPerFile;
            if (lines == 0)
                lines = i + 3 < count && at(i + 2, 3) == ' ' ? 4 : 2;
            if (i + lines - 1 >= count)
                return ListingResult::Incomplete;
            const bool withoutSystem = archiver.DateIdx < 0 && i + 1 < count && at(i + 1, 5) == ' ';
            std::string text;
            for (int j = 0; j < lines; j++)
            {
                // the footer inside an item: what was read of it is dropped
                if (j > 0 && begins(line(i + j), archiver.StopString))
                    return ListingResult::Done;
                text += line(i + j);
            }
            if (modernRar)
                text = FillModernRarLine(std::move(text));
            ListedItem item;
            const ListingResult read = ParseListingItem(text.c_str(), table, withoutSystem, decode, item);
            if (read != ListingResult::Done)
                return read;
            if (!accept(item))
                return ListingResult::Stopped;
            i += lines - 1;
        }
        return part == Footer ? ListingResult::Done : ListingResult::Incomplete;
    }
} // namespace sally::pack
