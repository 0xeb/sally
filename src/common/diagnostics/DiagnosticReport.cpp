// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DiagnosticReport.h"
#include "common/dep/yyjson/yyjson.h"
#include <algorithm>
#include <chrono>
#include <cctype>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <random>
#include <sstream>

namespace sally::diagnostics
{
namespace
{
std::string Quote(const std::string& value)
{
    std::string out = "\"";
    const char hex[] = "0123456789abcdef";
    for (unsigned char c : value)
    {
        if (c == '"' || c == '\\') { out += '\\'; out += static_cast<char>(c); }
        else if (c < 32) { out += "\\u00"; out += hex[c >> 4]; out += hex[c & 15]; }
        else out += static_cast<char>(c);
    }
    return out + '"';
}
std::string Value(yyjson_val* object, const char* key)
{
    auto* value = yyjson_obj_get(object, key);
    return yyjson_is_str(value) ? std::string(yyjson_get_str(value), yyjson_get_len(value)) : std::string();
}
std::string Load(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) return {};
    file.seekg(0, std::ios::end);
    const auto length = file.tellg();
    if (length < 0 || length > 8 * 1024 * 1024) return {};
    file.seekg(0);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
bool AtomicWrite(const std::filesystem::path& path, const std::string& bytes, std::string* error)
{
    const auto temporary = WithSuffix(path, (".tmp-" + NewReportId()).c_str());
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (!ec)
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        std::filesystem::permissions(temporary,std::filesystem::perms::owner_read|std::filesystem::perms::owner_write,
                                     std::filesystem::perm_options::replace,ec);
        if (ec) { if (error) *error=ec.message(); file.close(); std::filesystem::remove(temporary,ec); return false; }
        file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        file.flush();
        const bool written = file.good();
        file.close();
        if (written && !file.fail())
        {
            std::filesystem::permissions(temporary, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
                                         std::filesystem::perm_options::replace, ec);
            if (!ec) std::filesystem::rename(temporary, path, ec);
            if (!ec) return true;
        }
    }
    if (error) *error = ec ? ec.message() : "The diagnostic file could not be written";
    std::filesystem::remove(temporary, ec);
    return false;
}
const char* StateName(Disposition value)
{
    switch (value) {
    case Disposition::Prepared: return "prepared";
    case Disposition::BrowserOpened: return "browser-opened";
    case Disposition::Submitted: return "submitted";
    default: return "pending";
    }
}
void ContextFrom(yyjson_val* root, Context& context)
{
    context.description = Value(root, "description");
    context.unknownAction = yyjson_get_bool(yyjson_obj_get(root, "unknown_action"));
    context.deferred = yyjson_get_bool(yyjson_obj_get(root, "deferred"));
    const auto repeat = Value(root, "repeatability");
    context.repeatability = repeat == "yes" ? Repeatability::Yes : repeat == "no" ? Repeatability::No :
                            repeat == "unknown" ? Repeatability::Unknown : Repeatability::Unanswered;
    const auto state = Value(root, "disposition");
    context.disposition = state == "submitted" ? Disposition::Submitted : state == "browser-opened" ?
                           Disposition::BrowserOpened : state == "prepared" ? Disposition::Prepared : Disposition::Pending;
}
std::string ContextJson(const Context& context)
{
    return "{\"description\":" + Quote(context.description) + ",\"unknown_action\":" +
           (context.unknownAction ? "true" : "false") + ",\"repeatability\":" + Quote(RepeatabilityName(context.repeatability)) +
           ",\"disposition\":" + Quote(StateName(context.disposition)) + ",\"deferred\":" + (context.deferred ? "true" : "false") + "}";
}
bool HexOffset(const std::string& value)
{
    return value.size() >= 3 && value.size() <= 18 && value.substr(0, 2) == "0x" &&
        std::all_of(value.begin() + 2, value.end(), [](unsigned char c) { return std::isxdigit(c) != 0; });
}
std::string Offset(const std::string& value) { return HexOffset(value) ? value : "unavailable"; }
std::string Encode(const std::string& value)
{
    std::ostringstream out;
    for (unsigned char c : value)
        if (std::isalnum(c) || c == '-' || c == '.' || c == '_') out << c;
        else out << '%' << std::uppercase << std::hex << std::setw(2) << std::setfill('0') << static_cast<unsigned>(c);
    return out.str();
}
}

std::filesystem::path WithSuffix(const std::filesystem::path& base, const char* suffix)
{
    auto result = base; result += suffix; return result;
}
std::string SafeToken(std::string text, std::size_t limit)
{
    if (text.size() > limit) text.resize(limit);
    for (char& c : text)
        if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9') &&
            std::string(" ._+-()[]:").find(c) == std::string::npos) c = '?';
    return text.empty() ? "unavailable" : text;
}
std::string ModuleBasename(std::string text)
{
    const auto slash = text.find_last_of("/\\");
    if (slash != std::string::npos) text.erase(0, slash + 1);
    return SafeToken(text);
}
std::string NewReportId()
{
    std::random_device random;
    std::ostringstream out;
    for (int i = 0; i < 4; ++i) out << std::hex << std::setw(8) << std::setfill('0') << random();
    return out.str();
}
std::string UtcNow()
{
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm time{};
#ifdef _WIN32
    gmtime_s(&time, &now);
#else
    gmtime_r(&now, &time);
#endif
    std::ostringstream out; out << std::put_time(&time, "%Y-%m-%dT%H:%M:%SZ"); return out.str();
}
std::string BuildIdentity()
{
#ifdef SALLY_DIAGNOSTIC_BUILD
    return SALLY_DIAGNOSTIC_BUILD;
#else
    return "unavailable (build identity not supplied)";
#endif
}
std::vector<std::string> RecentActions(const ActivityHistory& history)
{
    std::vector<std::uint64_t> events;
    for (const auto& slot : history.entries)
        if (auto event = slot.load(std::memory_order_acquire)) events.push_back(event);
    std::sort(events.begin(), events.end());
    std::vector<std::string> out;
    const char* kinds[] = {"unknown", "command", "viewer-open", "viewer-close", "plugin-load", "plugin-ready", "transfer-start", "transfer-end"};
    for (const auto event : events)
    {
        const auto kind = static_cast<unsigned>((event >> 16) & 0xffff);
        if (kind > 0 && kind < std::size(kinds))
            out.push_back(std::string(kinds[kind]) + "/" + std::to_string(event & 0xffff));
    }
    return out;
}
bool ContextComplete(const Context& context)
{
    const auto begin=context.description.find_first_not_of(" \r\n\t");
    const auto end=context.description.find_last_not_of(" \r\n\t");
    const auto description=begin==std::string::npos ? std::string() : context.description.substr(begin,end-begin+1);
    return (context.unknownAction || (!description.empty() && description!="(please describe it here)" && description!="_No response_")) &&
           context.repeatability != Repeatability::Unanswered;
}
std::string RepeatabilityName(Repeatability value)
{
    switch (value) { case Repeatability::Yes: return "yes"; case Repeatability::No: return "no";
    case Repeatability::Unknown: return "unknown"; default: return "unanswered"; }
}
std::string PublicJson(const Report& report, const Context& context)
{
    std::string out = "{\"schema_version\":1,\"report_id\":" + Quote(SafeToken(report.id)) + ",\"created\":" + Quote(SafeToken(report.created));
    auto field = [&](const char* key, const std::string& value) { out += "," + Quote(key) + ":" + Quote(SafeToken(value)); };
    field("version", report.version); field("build", report.build); field("frontend", report.frontend);
    field("os", report.os); field("architecture", report.architecture); field("kind", report.kind);
    field("exception", report.exception); field("access", report.access); field("fault_address", Offset(report.faultAddress));
    field("fault_module", ModuleBasename(report.faultModule)); field("fault_offset", Offset(report.faultOffset));
    field("stack_status", report.stackStatus); field("stack_reason", report.stackReason);
    field("dump_status", report.dumpStatus); field("dump_reason", report.dumpReason);
    out += ",\"frames\":[";
    for (std::size_t i = 0; i < report.frames.size() && i < 64; ++i) {
        if (i) out += ',';
        const auto& frame = report.frames[i];
        out += "{\"module\":" + Quote(ModuleBasename(frame.module)) + ",\"offset\":" + Quote(Offset(frame.offset)) +
               ",\"symbol_id\":" + Quote(SafeToken(frame.symbolId)) + "}";
    }
    out += "],\"modules\":[";
    for (std::size_t i = 0; i < report.modules.size() && i < 256; ++i) {
        if (i) out += ',';
        out += "{\"name\":" + Quote(ModuleBasename(report.modules[i].name)) + ",\"symbol_id\":" + Quote(SafeToken(report.modules[i].symbolId)) + "}";
    }
    out += "],\"recent_actions\":[";
    for (std::size_t i = 0; i < report.actions.size() && i < ActionCapacity; ++i) {
        if (i) out += ',';
        const auto& action = report.actions[i];
        const auto slash = action.find('/');
        const auto name = action.substr(0, slash);
        const bool valid = slash != std::string::npos && slash + 1 < action.size() &&
            std::all_of(action.begin() + slash + 1, action.end(), [](unsigned char c) { return c >= '0' && c <= '9'; }) &&
            (name == "command" || name == "viewer-open" || name == "viewer-close" || name == "plugin-load" ||
             name == "plugin-ready" || name == "transfer-start" || name == "transfer-end");
        out += Quote(valid ? action : "unavailable");
    }
    out += "],\"application_trace\":[";
    for (std::size_t i=0;i<report.applicationTrace.size() && i<64;++i) {
        if (i) out += ',';
        const auto& name=report.applicationTrace[i];
        const bool valid=!name.empty() && name.size()<=100 && std::all_of(name.begin(),name.end(),[](unsigned char c) {
            return (c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9') || std::string("_:~<>-").find(c)!=std::string::npos;
        });
        out += Quote(valid ? name : "unavailable");
    }
    auto publicContext=context;
    if (publicContext.unknownAction) publicContext.description.clear();
    return out + "],\"context\":" + ContextJson(publicContext) + "}\n";
}
bool ParsePublicJson(const std::string& json, Report& report, Context* context)
{
    auto* doc = yyjson_read(json.data(), json.size(), 0);
    if (!doc) return false;
    auto* root = yyjson_doc_get_root(doc);
    const bool valid = yyjson_is_obj(root) && yyjson_get_uint(yyjson_obj_get(root, "schema_version")) == ReportSchema &&
                       !Value(root, "report_id").empty();
    if (valid) {
        Report result;
        result.id = Value(root, "report_id"); result.created = Value(root, "created");
        result.version = Value(root, "version"); result.build = Value(root, "build"); result.frontend = Value(root, "frontend");
        result.os = Value(root, "os"); result.architecture = Value(root, "architecture"); result.kind = Value(root, "kind");
        result.exception = Value(root, "exception"); result.access = Value(root, "access"); result.faultAddress = Value(root, "fault_address");
        result.faultModule = Value(root, "fault_module"); result.faultOffset = Value(root, "fault_offset");
        result.stackStatus = Value(root, "stack_status"); result.stackReason = Value(root, "stack_reason");
        result.dumpStatus = Value(root, "dump_status"); result.dumpReason = Value(root, "dump_reason");
        std::size_t index, count; yyjson_val* value;
        yyjson_arr_foreach(yyjson_obj_get(root, "frames"), index, count, value) {
            if (result.frames.size() < 64) result.frames.push_back({Value(value, "module"), Value(value, "offset"), Value(value, "symbol_id")});
        }
        yyjson_arr_foreach(yyjson_obj_get(root, "modules"), index, count, value) {
            if (result.modules.size() < 256) result.modules.push_back({Value(value, "name"), Value(value, "symbol_id")});
        }
        yyjson_arr_foreach(yyjson_obj_get(root, "recent_actions"), index, count, value) {
            if (result.actions.size() < ActionCapacity && yyjson_is_str(value)) result.actions.emplace_back(yyjson_get_str(value));
        }
        yyjson_arr_foreach(yyjson_obj_get(root, "application_trace"), index, count, value) {
            if (result.applicationTrace.size()<64 && yyjson_is_str(value)) result.applicationTrace.emplace_back(yyjson_get_str(value));
        }
        if (context) ContextFrom(yyjson_obj_get(root, "context"), *context);
        report = std::move(result);
    }
    yyjson_doc_free(doc); return valid;
}
std::string PublicText(const Report& report, const Context& context)
{
    Report safe; ParsePublicJson(PublicJson(report), safe);
    std::ostringstream out;
    out << "## Sally diagnostic report\n\nReport ID: " << safe.id << "\nSchema: " << ReportSchema << "\n\n"
        << "### What happened?\n\n" << (context.unknownAction ? "Last action explicitly unknown." :
            context.description.empty() ? "Context has not been provided yet." : context.description)
        << "\n\nRepeatability: " << RepeatabilityName(context.repeatability) << "\n\n### Diagnostic facts\n\n"
        << "- Created: " << safe.created << "\n- Sally: " << safe.version << "\n- Build: " << safe.build
        << "\n- Frontend: " << safe.frontend << "\n- OS: " << safe.os << "\n- Architecture: " << safe.architecture
        << "\n- Kind: " << safe.kind << "\n- Exception: " << safe.exception << "\n- Access: " << safe.access
        << "\n- Fault address: " << safe.faultAddress
        << "\n- Fault: " << safe.faultModule << "+" << safe.faultOffset
        << "\n- Fault stack: " << safe.stackStatus << " (" << safe.stackReason << ")"
        << "\n- Private dump: " << safe.dumpStatus << " (" << safe.dumpReason << ")\n\n### Fault-context frames\n\n";
    for (const auto& frame : safe.frames) out << "    " << frame.module << "+" << frame.offset << " [" << frame.symbolId << "]\n";
    out << "\n### Module symbol identities\n\n";
    for (const auto& module : safe.modules) out << "    " << module.name << " [" << module.symbolId << "]\n";
    out << "\n### Recent application actions\n\n";
    for (const auto& action : safe.actions) out << "    " << action << '\n';
    if (!safe.applicationTrace.empty()) {
        out << "\n### Application call trace (function names only)\n\n";
        for (const auto& function : safe.applicationTrace) out << "    " << function << '\n';
    }
    out << "\nThe private diagnostic archive stays on this computer. It may contain sensitive data; share it privately only when requested.\n";
    return out.str();
}
bool SaveContext(const std::filesystem::path& base, const Context& context, std::string* error)
{
    if (context.disposition==Disposition::Submitted && !ContextComplete(context)) {
        if (error) *error="A submitted report requires explicit context and repeatability";
        return false;
    }
    return AtomicWrite(WithSuffix(base, ".STATE.json"), ContextJson(context) + "\n", error);
}
Context ReadContext(const std::filesystem::path& base)
{
    Context context;
    const auto json = Load(WithSuffix(base, ".STATE.json"));
    if (auto* doc = yyjson_read(json.data(), json.size(), 0)) {
        ContextFrom(yyjson_doc_get_root(doc), context); yyjson_doc_free(doc);
    }
    return context;
}
bool SaveReport(const std::filesystem::path& base, const Report& report, const Context& context, std::string* error)
{
    auto publicContext=context;
    if (context.disposition==Disposition::Pending) publicContext.description.clear();
    return AtomicWrite(WithSuffix(base, ".PUBLIC.json"), PublicJson(report, publicContext), error) &&
           AtomicWrite(WithSuffix(base, ".PUBLIC.md"), PublicText(report, publicContext), error) &&
           AtomicWrite(WithSuffix(base, ".INF"), "PRIVATE report context\nReport ID: "+report.id+"\nBuild: "+report.build+
                       "\nRepeatability: "+RepeatabilityName(context.repeatability)+"\nDescription: "+context.description+"\n",error) &&
           SaveContext(base, context, error);
}
bool ReadReport(const std::filesystem::path& base, Report& report, Context* context)
{
    if (!ParsePublicJson(Load(WithSuffix(base, ".PUBLIC.json")), report)) return false;
    if (context) *context = ReadContext(base);
    return true;
}
std::vector<std::filesystem::path> PendingReports(const std::filesystem::path& folder)
{
    std::vector<std::filesystem::path> out; std::error_code ec;
    for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        const auto name = it->path().filename().u8string();
        constexpr auto suffix = ".PUBLIC.json";
        if (name.size() > std::char_traits<char>::length(suffix) && name.substr(name.size() - std::char_traits<char>::length(suffix)) == suffix) {
            auto base = it->path().parent_path() / std::filesystem::u8path(name.substr(0, name.size() - std::char_traits<char>::length(suffix)));
            if (ReadContext(base).disposition != Disposition::Submitted) out.push_back(std::move(base));
        }
    }
    std::sort(out.begin(), out.end(), std::greater<std::filesystem::path>()); return out;
}
bool DiscardReport(const std::filesystem::path& base, std::string* error)
{
    for (const char* suffix : {".PRIVATE.zip", ".zip", ".TXT", ".DMP", ".INF", ".PRIVATE.txt", ".PUBLIC.md", ".STATE.json", ".PUBLIC.json"}) {
        std::error_code ec; std::filesystem::remove(WithSuffix(base, suffix), ec);
        if (ec) { if (error) *error = ec.message(); return false; }
    }
    return true;
}
bool CreatePrivateArchive(const std::filesystem::path& base, std::string* error)
{
    struct Entry { std::filesystem::path path; std::string name; std::uint32_t size, crc, offset; };
    static const auto table = [] {
        std::array<std::uint32_t, 256> result{};
        for (std::uint32_t index = 0; index < 256; ++index) {
            auto crc = index;
            for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
            result[index] = crc;
        }
        return result;
    }();
    std::vector<Entry> entries;
    std::error_code ec;
    const auto destination = WithSuffix(base, ".PRIVATE.zip");
    const bool primaryRaw=std::filesystem::exists(WithSuffix(base,".TXT"),ec) ||
        std::filesystem::exists(WithSuffix(base,".DMP"),ec) || std::filesystem::exists(WithSuffix(base,".PRIVATE.txt"),ec);
    const bool legacyArchive=std::filesystem::exists(WithSuffix(base,".zip"),ec);
    if (std::filesystem::is_regular_file(destination,ec)) return true;
    if (!primaryRaw && !legacyArchive) { if (error) *error="Private raw diagnostics are unavailable; public evidence was retained"; return false; }
    for (const char* suffix : {".TXT", ".DMP", ".INF", ".PRIVATE.txt", ".zip"}) {
        auto path = WithSuffix(base, suffix);
        if (!std::filesystem::exists(path, ec)) continue;
        const auto size = std::filesystem::file_size(path, ec);
        if (ec || size > 0x7fffffffu) { if (error) *error = "Private diagnostic file is unreadable or exceeds the archive limit"; return false; }
        std::ifstream file(path, std::ios::binary); std::array<char, 65536> buffer{}; std::uint32_t crc = 0xffffffffu;
        std::uint64_t read = 0;
        while (file) {
            file.read(buffer.data(), buffer.size()); const auto count = file.gcount(); read += count;
            for (std::streamsize i = 0; i < count; ++i) crc = table[(crc ^ static_cast<unsigned char>(buffer[static_cast<std::size_t>(i)])) & 255u] ^ (crc >> 8);
        }
        if (!file.eof() || read != size) { if (error) *error = "Private diagnostic file could not be read completely"; return false; }
        entries.push_back({path, path.filename().u8string(), static_cast<std::uint32_t>(size), crc ^ 0xffffffffu, 0});
    }
    if (entries.empty()) {
        if (std::filesystem::exists(destination, ec) || std::filesystem::exists(WithSuffix(base, ".zip"), ec)) return true;
        if (error) *error = "Private raw diagnostics are unavailable; existing public evidence was retained";
        return false;
    }
    const auto temporary = WithSuffix(destination, (".tmp-" + NewReportId()).c_str());
    std::ofstream zip(temporary, std::ios::binary);
    std::filesystem::permissions(temporary,std::filesystem::perms::owner_read|std::filesystem::perms::owner_write,
                                 std::filesystem::perm_options::replace,ec);
    if (ec) { zip.close(); if (error) *error=ec.message(); std::filesystem::remove(temporary,ec); return false; }
    auto put = [&](std::uint32_t value, unsigned count) { for (unsigned byte = 0; byte < count; ++byte) zip.put(static_cast<char>(value >> (8 * byte))); };
    for (auto& entry : entries) {
        const auto position = zip.tellp();
        if (position < 0 || position > 0xffffffffull || entry.name.size() > 65535) { zip.setstate(std::ios::failbit); break; }
        entry.offset = static_cast<std::uint32_t>(position);
        put(0x04034b50,4); put(20,2); put(0x800,2); put(0,2); put(0,2); put(0,2);
        put(entry.crc,4); put(entry.size,4); put(entry.size,4); put(static_cast<std::uint32_t>(entry.name.size()),2); put(0,2);
        zip.write(entry.name.data(), static_cast<std::streamsize>(entry.name.size()));
        std::ifstream file(entry.path, std::ios::binary); std::array<char,65536> buffer{}; std::uint64_t written = 0; std::uint32_t crc=0xffffffffu;
        while (file && zip) {
            file.read(buffer.data(),buffer.size()); const auto count=file.gcount(); zip.write(buffer.data(),count); written += count;
            for (std::streamsize i=0;i<count;++i) crc=table[(crc^static_cast<unsigned char>(buffer[static_cast<std::size_t>(i)]))&255u]^(crc>>8);
        }
        if (written != entry.size || (crc^0xffffffffu)!=entry.crc) zip.setstate(std::ios::failbit);
    }
    const auto central = zip.tellp();
    for (const auto& entry : entries) {
        put(0x02014b50,4); put(20,2); put(20,2); put(0x800,2); put(0,2); put(0,2); put(0,2);
        put(entry.crc,4); put(entry.size,4); put(entry.size,4); put(static_cast<std::uint32_t>(entry.name.size()),2);
        put(0,2); put(0,2); put(0,2); put(0,2); put(0,4); put(entry.offset,4);
        zip.write(entry.name.data(),static_cast<std::streamsize>(entry.name.size()));
    }
    const auto end = zip.tellp();
    if (central < 0 || end < central || end > 0xffffffffull) zip.setstate(std::ios::failbit);
    put(0x06054b50,4); put(0,2); put(0,2); put(static_cast<std::uint32_t>(entries.size()),2); put(static_cast<std::uint32_t>(entries.size()),2);
    put(static_cast<std::uint32_t>(end - central),4); put(static_cast<std::uint32_t>(central),4); put(0,2);
    zip.flush(); const bool written = zip.good(); zip.close();
    if (written && !zip.fail()) {
        std::filesystem::permissions(temporary,std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,std::filesystem::perm_options::replace,ec);
        if (!ec) std::filesystem::rename(temporary,destination,ec);
        if (!ec) return true;
    }
    if (error) *error = "Private archive creation failed; the original diagnostics were retained";
    std::filesystem::remove(temporary,ec); return false;
}
std::string GitHubAddress(const Report& report)
{
    const auto title = (report.kind == "manual" ? "Bug report: " : "Crash: ") + SafeToken(report.exception, 60) + " in " + SafeToken(report.version, 64);
    const auto body = "Report ID: " + SafeToken(report.id) + "\n\nPaste the complete public report copied from Sally Bug Reporter below.\n\n";
    return "https://github.com/0xeb/sally/issues/new?template=crash_report.yml&title=" + Encode(title) +
           "&body=" + Encode(body) + "&diagnostics=" + Encode(body) + "&activity=See%20the%20complete%20diagnostic%20report%20below.";
}
}
