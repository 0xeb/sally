// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtExternalArchivers.h"

#include "../QtPlatformServices.h"
#include "common/ExternalArchivers.h"
#include "common/PackerCommandLinePolicy.h"
#include "common/PackerConfig.h"
#include "common/PackerListingParser.h"
#include "common/SalTimeConvert.h"
#include "texts.rh2"

#include <QCursor>
#include <QDir>
#include <QDirIterator>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QRandomGenerator>
#include <QTemporaryFile>

#include <optional>

namespace sally::qt::external_archivers
{
namespace
{
using archives::ArchiveNode;

// FormatMessage's %1 and %2
std::wstring Filled(std::wstring text, const std::wstring& first = {}, const std::wstring& second = {})
{
    std::wstring out;
    for (size_t i = 0; i < text.size(); i++)
        if (text[i] == L'%' && i + 1 < text.size() && (text[i + 1] == L'1' || text[i + 1] == L'2'))
            out += text[++i] == L'1' ? first : second;
        else
            out += text[i];
    return out;
}

bool Fail(const Services& services, std::uint32_t id, const std::wstring& first = {}, const std::wstring& second = {})
{
    services.error(Filled(services.text(id), first, second));
    return false;
}

struct Names
{
    std::wstring archive;   // $(ArchiveFullName), and from it $(ArchivePath) and $(ArchiveFileName)
    std::wstring source;    // $(SourcePath)
    std::wstring target;    // $(TargetPath)
    std::wstring list;      // $(ListFullName)
    std::wstring extracted; // $(ExtractFullName)
};

// PackExpandCmdLine, PackExpandInitDir: nothing for a variable that is none of these
std::optional<std::wstring> Expanded(const std::wstring& text, const Names& names)
{
    const size_t slash = names.archive.find_last_of(L'\\');
    const std::wstring folder = slash == std::wstring::npos ? std::wstring() : names.archive.substr(0, slash);
    std::wstring out;
    for (size_t i = 0; i < text.size(); i++)
    {
        if (text[i] != L'$' || i + 1 == text.size())
        {
            out += text[i];
            continue;
        }
        if (text[i + 1] == L'$')
        {
            out += L'$';
            i++;
            continue;
        }
        const size_t end = text[i + 1] == L'(' ? text.find(L')', i) : std::wstring::npos;
        if (end == std::wstring::npos)
            return {};
        const std::wstring name = text.substr(i + 2, end - i - 2);
        if (name == L"ArchiveFullName")
            out += names.archive;
        else if (name == L"ArchiveFileName")
            out += slash == std::wstring::npos ? names.archive : names.archive.substr(slash + 1);
        else if (name == L"ArchivePath")
            out += folder.size() == 2 ? folder + L'\\' : folder; // a drive's root
        else if (name == L"SourcePath")
            out += names.source;
        else if (name == L"TargetPath")
            out += names.target;
        else if (name == L"ListFullName")
            out += names.list;
        else if (name == L"ExtractFullName")
            out += names.extracted;
        else
            return {};
        i = end;
    }
    return out;
}

// PackExecute, and PackList's run when 'output' is given: the listing without a window and without input, everything else
// in a console of its own, where the archiver can ask (a password)
bool RunProgram(const Services& services, const std::wstring& program, const std::wstring& arguments, const std::wstring& folder,
                const TPackReturnCode* codes, QByteArray* output)
{
    QProcess process;
    process.setProgram(QString::fromStdWString(program));
    process.setNativeArguments(QString::fromStdWString(arguments).trimmed());
    process.setWorkingDirectory(QString::fromStdWString(folder));
    if (output != nullptr)
    {
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.setStandardInputFile(QProcess::nullDevice());
    }
    else
        process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* create) {
            create->flags = (create->flags & ~static_cast<unsigned long>(CREATE_NO_WINDOW)) | CREATE_NEW_CONSOLE;
            create->startupInfo->dwFlags = (create->startupInfo->dwFlags & ~static_cast<DWORD>(STARTF_USESTDHANDLES)) | STARTF_USESHOWWINDOW;
            create->startupInfo->wShowWindow = SW_SHOWNOACTIVATE; // seen at once: it may be waiting for an answer
        });
    // the main window takes no input until the archiver has ended, and is drawn meanwhile
    QEventLoop loop;
    QObject::connect(&process, &QProcess::finished, &loop, &QEventLoop::quit);
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    process.start();
    const bool started = process.waitForStarted(-1);
    if (started && process.state() != QProcess::NotRunning)
        loop.exec(QEventLoop::ExcludeUserInputEvents);
    QGuiApplication::restoreOverrideCursor();
    if (!started)
        return Fail(services, IDS_PACKERR_PROCESS, program, process.errorString().toStdWString());
    if (process.state() != QProcess::NotRunning) // the program ends meanwhile
        return false;
    if (output != nullptr)
        *output = process.readAll();
    const int code = process.exitCode();
    if (process.exitStatus() == QProcess::NormalExit && code == 0)
        return true;
    std::wstring reason = services.text(codes != nullptr ? IDS_PACKRET_UNKNOWN : IDS_PACKRET_GENERAL);
    if (codes == nullptr)
    {
        if (const size_t at = reason.find(L"%d"); at != std::wstring::npos)
            reason.replace(at, 2, std::to_wstring(code));
    }
    else
        for (; codes->Code != -1; codes++)
            if (codes->Code == code)
                reason = services.text(static_cast<std::uint32_t>(codes->Text));
    return Fail(services, IDS_PACKERR_RETURN, program, reason);
}

// a command of the archivers' tables
bool Run(const Services& services, const wchar_t* command, const wchar_t* initDir, const Names& names, bool longNames,
         const TPackReturnCode* codes, QByteArray* output, const std::function<void(std::wstring&)>& adjust = {})
{
    // the command begins with the archiver's program: $(Rar32bitExecutable) ...
    const std::wstring whole = command;
    const size_t end = whole.find(L')');
    if (whole.compare(0, 2, L"$(") != 0 || end == std::wstring::npos)
        return Fail(services, IDS_PACKERR_CMDLNERR);
    std::wstring program = services.program(whole.substr(2, end - 2));
    if (program.size() > 1 && program.front() == L'"' && program.back() == L'"')
        program = program.substr(1, program.size() - 2);
    if (program.empty())
        return Fail(services, IDS_PACKERR_CMDLNERR);
    if (!longNames) // a DOS program
        return Fail(services, IDS_PACKERR_PROCESS, program, QtPlatformErrorText(ERROR_EXE_MACHINE_TYPE_MISMATCH));
    std::optional<std::wstring> arguments = Expanded(whole.substr(end + 1), names);
    if (!arguments)
        return Fail(services, IDS_PACKERR_CMDLNERR);
    if (adjust)
        adjust(*arguments);
    const std::optional<std::wstring> folder = Expanded(initDir, names);
    if (!folder)
        return Fail(services, IDS_PACKERR_IDIRERR);
    return RunProgram(services, program, *arguments, *folder, codes, output);
}

// the file that names the items to the archiver, in the encoding its command line asks for; gone with this object
class ListFile
{
public:
    ListFile(const wchar_t* command, bool ansi)
        : encoding_(pack::ListFileEncodingFromCommandLine(command, ansi ? pack::EListFileEncoding::Ansi : pack::EListFileEncoding::Oem))
    {
        // QTemporaryFile only makes the name: it keeps its file open for writing after close(), and RAR then cannot read it
        {
            QTemporaryFile made(QDir::tempPath() + QStringLiteral("/PACKXXXXXX.tmp"));
            made.setAutoRemove(false);
            if (!made.open())
                return;
            file_.setFileName(made.fileName());
        }
        good_ = file_.open(QIODevice::WriteOnly | QIODevice::Truncate);
        Write(pack::ListFileBom(encoding_));
    }
    ~ListFile()
    {
        if (!file_.fileName().isEmpty())
            file_.remove();
    }
    ListFile(const ListFile&) = delete;
    ListFile& operator=(const ListFile&) = delete;
    // false: the name cannot be written exactly (a '?' would be a wildcard), or the disk is full
    bool Add(const std::wstring& name)
    {
        std::string bytes;
        good_ = good_ && pack::TryEncodeListFileEntry(encoding_, name, bytes);
        Write(bytes);
        return good_;
    }
    bool Close()
    {
        good_ = good_ && file_.flush();
        file_.close();
        return good_;
    }
    std::wstring Name() const { return QDir::toNativeSeparators(file_.fileName()).toStdWString(); }

private:
    void Write(const std::string& bytes)
    {
        good_ = good_ && file_.write(bytes.data(), static_cast<qint64>(bytes.size())) == static_cast<qint64>(bytes.size());
    }
    pack::EListFileEncoding encoding_;
    QFile file_;
    bool good_ = false;
};

// 'use' for every item below 'node', its folders after what they hold
bool Walk(const ArchiveNode& node, const std::wstring& path, const std::function<bool(const std::wstring&, bool)>& use)
{
    if (!node.directory)
        return use(path, false);
    for (const auto& file : node.files)
        if (!Walk(*file, path + L'\\' + file->entry.name, use))
            return false;
    for (const auto& dir : node.dirs)
        if (!Walk(*dir, path + L'\\' + dir->entry.name, use))
            return false;
    return use(path, true);
}
bool WalkSelected(const ArchiveNode& folder, bool caseSensitive, const std::wstring& root, const std::vector<std::wstring>& names,
                  const std::function<bool(const std::wstring&, bool)>& use)
{
    std::wstring prefix;
    for (const std::wstring& part : archives::ArchivePathParts(root))
        prefix += part + L'\\';
    for (const std::wstring& name : names)
        for (const auto* items : {&folder.files, &folder.dirs})
            for (const auto& item : *items)
                if (archives::ArchiveNamesEqual(item->entry.name, name, caseSensitive) && !Walk(*item, prefix + item->entry.name, use))
                    return false;
    return true;
}

// a new folder in 'parent', removed with this object. It has the rights every folder made there has: QTemporaryDir's are
// the user's alone, which a network share may refuse, and the files moved out of it would keep them
class TemporaryFolder
{
public:
    explicit TemporaryFolder(const std::wstring& parent)
    {
        const std::wstring start = !parent.empty() && parent.back() == L'\\' ? parent : parent + L'\\';
        for (int i = 0; i < 100 && path_.empty(); i++)
        {
            const std::wstring path = start + QStringLiteral("PACK%1.tmp").arg(QRandomGenerator::global()->bounded(0x10000), 4, 16, QLatin1Char('0')).toStdWString();
            const FileResult made = QtPlatformFileSystem().CreateDirectory(path.c_str());
            if (made.success)
                path_ = path;
            else if (error_ = made.errorCode; error_ != ERROR_ALREADY_EXISTS && error_ != ERROR_FILE_EXISTS)
                return;
        }
    }
    ~TemporaryFolder()
    {
        if (!path_.empty())
            QDir(path()).removeRecursively();
    }
    TemporaryFolder(const TemporaryFolder&) = delete;
    TemporaryFolder& operator=(const TemporaryFolder&) = delete;
    bool isValid() const { return !path_.empty(); }
    QString path() const { return QDir::fromNativeSeparators(QString::fromStdWString(path_)); }
    std::wstring Error() const { return QtPlatformErrorText(error_); }

private:
    std::wstring path_;
    DWORD error_ = ERROR_SUCCESS;
};

// what the chosen items take unpacked (PackUniversalUncompress's totalSize)
std::uint64_t SizeOf(const ArchiveNode& node)
{
    std::uint64_t size = node.directory ? 0 : node.entry.size;
    for (const auto& file : node.files)
        size += SizeOf(*file);
    for (const auto& dir : node.dirs)
        size += SizeOf(*dir);
    return size;
}
std::uint64_t SizeOfSelected(const ArchiveNode& folder, bool caseSensitive, const std::vector<std::wstring>& names)
{
    std::uint64_t size = 0;
    for (const std::wstring& name : names)
        for (const auto* items : {&folder.files, &folder.dirs})
            for (const auto& item : *items)
                if (archives::ArchiveNamesEqual(item->entry.name, name, caseSensitive))
                    size += SizeOf(*item);
    return size;
}

// the only item of 'folder' (its name may be spelled another way than the listing's)
QFileInfo OnlyItem(const QString& folder)
{
    const QFileInfoList items = QDir(folder).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    return items.isEmpty() ? QFileInfo() : items.front();
}

std::uint64_t LastWrite(const pack::ListedItem& item, bool& bad)
{
    SYSTEMTIME time = {};
    time.wYear = item.date.Year;
    time.wMonth = item.date.Month;
    time.wDay = item.date.Day;
    time.wHour = item.hour;
    time.wMinute = item.minute;
    time.wSecond = item.second;
    FILETIME local = {}, utc = {};
    if (!SalSystemTimeToFileTime(&time, &local))
    {
        bad = true;
        time = {};
        time.wYear = 1980;
        time.wMonth = time.wDay = 1;
        SalSystemTimeToFileTime(&time, &local);
    }
    SalLocalFileTimeToFileTime(&local, &utc);
    return (static_cast<std::uint64_t>(utc.dwHighDateTime) << 32) | utc.dwLowDateTime;
}
} // namespace

bool List(const Services& services, int archiver, const std::wstring& file, archives::ArchiveTree& tree)
{
    const SPackBrowseTable& table = PackBrowseTable[archiver];
    Names names;
    names.archive = file;
    QByteArray output;
    if (!Run(services, table.ListCommand, table.ListInitDir, names, table.SupportLongNames, table.ErrorTable, &output))
        return false;
    std::vector<std::string> lines;
    const auto take = [&lines](std::string_view line) {
        lines.emplace_back(line);
        return true;
    };
    pack::PackerListingLines split;
    split.Append(std::string_view(output.constData(), static_cast<size_t>(output.size())), take);
    split.Finish(take);
    if (lines.empty())
        return Fail(services, IDS_PACKERR_NOOUTPUT);
    bool badTime = false;
    const pack::ListingResult read = pack::ParseListing(
        static_cast<int>(lines.size()), [&lines](int i) { return lines[static_cast<size_t>(i)].c_str(); }, table,
        pack::DecodeOemListingText, [&tree, &badTime](const pack::ListedItem& item) {
            DiskListingEntry entry;
            entry.name = item.name;
            entry.size = item.size;
            entry.lastWriteTime = LastWrite(item, badTime);
            entry.attributes = (item.readOnly ? FILE_ATTRIBUTE_READONLY : 0) | (item.archive ? FILE_ATTRIBUTE_ARCHIVE : 0) |
                               (item.system ? FILE_ATTRIBUTE_SYSTEM : 0) | (item.hidden ? FILE_ATTRIBUTE_HIDDEN : 0);
            return item.directory ? tree.AddDir(item.path, entry) : tree.AddFile(item.path, entry);
        });
    if (badTime)
        Fail(services, IDS_PACKERR_DATETIME); // said once; those items have 1.1.1980
    switch (read)
    {
    case pack::ListingResult::Configuration: return Fail(services, IDS_PACKERR_ARCCFG);
    case pack::ListingResult::Incomplete: return Fail(services, IDS_PACKERR_PARSE);
    case pack::ListingResult::Stopped: return Fail(services, IDS_PACKERR_FDATA);
    case pack::ListingResult::Done: break;
    }
    return true;
}

bool Unpack(const Services& services, int archiver, const std::wstring& file, const ArchiveNode& folder, bool caseSensitive,
            const std::wstring& root, const std::vector<std::wstring>& names, const std::wstring& targetDir)
{
    // unpacked beside the target first, then moved there under Sally's own questions
    const SPackBrowseTable& table = PackBrowseTable[archiver];
    ListFile list(table.UncompressCommand, table.NeedANSIListFile);
    if (!WalkSelected(folder, caseSensitive, root, names, [&list](const std::wstring& name, bool dir) { return dir || list.Add(name); }) ||
        !list.Close())
        return Fail(services, IDS_PACKERR_FILE);
    TemporaryFolder temporary(targetDir);
    if (!temporary.isValid())
        return Fail(services, IDS_PACKERR_GENERAL, temporary.Error());
    Names values;
    values.archive = file;
    values.list = list.Name();
    values.target = QDir::toNativeSeparators(temporary.path()).toStdWString();
    if (services.enoughSpace && !services.enoughSpace(values.target, SizeOfSelected(folder, caseSensitive, names)))
        return false;
    if (!Run(services, table.UncompressCommand, table.UncompressInitDir, values, table.SupportLongNames, table.ErrorTable, nullptr))
        return false;
    QString source = temporary.path();
    for (size_t level = archives::ArchivePathParts(root).size(); level > 0; level--)
    {
        const QFileInfo inner = OnlyItem(source);
        if (!inner.isDir())
            return Fail(services, IDS_PACKERR_MOVE);
        source = inner.filePath();
    }
    return services.move(QDir::toNativeSeparators(source).toStdWString(), targetDir, values.target, file) ||
           Fail(services, IDS_PACKERR_MOVE);
}

bool UnpackOneFile(const Services& services, int archiver, const std::wstring& file, const std::wstring& nameInArchive,
                   const std::wstring& targetDir)
{
    const SPackBrowseTable& table = PackBrowseTable[archiver];
    TemporaryFolder temporary(targetDir);
    if (!temporary.isValid())
        return Fail(services, IDS_PACKERR_GENERAL, temporary.Error());
    Names values;
    values.archive = file;
    values.extracted = nameInArchive;
    values.target = QDir::toNativeSeparators(temporary.path()).toStdWString();
    if (!Run(services, table.ExtractCommand, table.ExtractInitDir, values, table.SupportLongNames, table.ErrorTable, nullptr))
        return false;
    const QFileInfo extracted = OnlyItem(temporary.path());
    const std::wstring leaf = nameInArchive.substr(nameInArchive.find_last_of(L'\\') + 1);
    QFile moved(extracted.filePath());
    if (!extracted.isFile() || !moved.rename(QString::fromStdWString(targetDir + L'\\' + leaf)))
        return Fail(services, IDS_PACKERR_GENERAL, moved.errorString().toStdWString());
    return true;
}

// every file to pack, those in folders and below included, by its path from 'sourceDir'
static void AddFiles(ListFile& list, const std::wstring& sourceDir, const std::vector<std::wstring>& names)
{
    const QDir folder(QString::fromStdWString(sourceDir));
    for (const std::wstring& name : names)
    {
        const QFileInfo info(folder.filePath(QString::fromStdWString(name)));
        if (!info.isDir())
        {
            list.Add(name);
            continue;
        }
        QDirIterator files(info.filePath(), QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
        while (files.hasNext())
            list.Add(QDir::toNativeSeparators(folder.relativeFilePath(files.next())).toStdWString());
    }
}

// the program and arguments of a command of the user's own, 'names' put into them
static bool RunCustom(const Services& services, const CustomCommand& command, const Names& names, const std::wstring& folder)
{
    const std::wstring program = packers::PackerProgram(
        packers::ExpandPackerCommand(command.program, names.archive, {}, {}, names.list, services.program));
    const std::optional<std::wstring> arguments = Expanded(command.arguments, names);
    if (program.empty() || !arguments)
        return Fail(services, IDS_PACKERR_CMDLNERR);
    return RunProgram(services, program, *arguments, folder, nullptr, nullptr);
}

bool PackCustom(const Services& services, const CustomCommand& command, const std::wstring& file, const std::wstring& sourceDir,
                const std::vector<std::wstring>& names)
{
    ListFile list((command.program + L' ' + command.arguments).c_str(), command.ansiList);
    AddFiles(list, sourceDir, names);
    if (!list.Close())
        return Fail(services, IDS_PACKERR_FILE);
    Names values;
    values.archive = file;
    values.source = sourceDir.size() == 2 ? sourceDir + L'\\' : sourceDir;
    values.list = list.Name();
    return RunCustom(services, command, values, values.source);
}

bool UnpackCustom(const Services& services, const CustomCommand& command, const std::wstring& file, const std::wstring& masks,
                  const std::wstring& targetDir)
{
    ListFile list((command.program + L' ' + command.arguments).c_str(), command.ansiList);
    std::wstring rest = masks;
    wchar_t* next = rest.data();
    while (const wchar_t* mask = pack::NextMaskFromEnd(next))
        list.Add(mask);
    if (!list.Close())
        return Fail(services, IDS_PACKERR_FILE);
    TemporaryFolder temporary(targetDir);
    if (!temporary.isValid())
        return Fail(services, IDS_PACKERR_GENERAL, temporary.Error());
    Names values;
    values.archive = file;
    values.list = list.Name();
    values.target = QDir::toNativeSeparators(temporary.path()).toStdWString();
    if (!RunCustom(services, command, values, targetDir))
        return false;
    // a command without $(TargetPath) has unpacked into the target itself
    if (QDir(temporary.path()).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot))
        return true;
    return services.move(values.target, targetDir, values.target, file) || Fail(services, IDS_PACKERR_MOVE);
}

bool Pack(const Services& services, int archiver, const std::wstring& file, const std::wstring& root, bool move,
          const std::wstring& sourceDir, const std::vector<std::wstring>& names)
{
    const SPackModifyTable& table = PackModifyTable[archiver];
    if (move && table.MoveCommand == nullptr)
    {
        if (!services.confirm(services.text(IDS_PACKQRY_NOMOVE)))
            return false;
        move = false;
    }
    std::wstring inner;
    for (const std::wstring& part : archives::ArchivePathParts(root))
        inner += L'\\' + part;
    if (!inner.empty() && !table.CanPackToDir)
    {
        if (!services.confirm(services.text(IDS_PACKQRY_ARCPATH)))
            return false;
        inner.clear();
    }
    const wchar_t* const command = move ? table.MoveCommand : table.CompressCommand;
    ListFile list(command, table.NeedANSIListFile);
    AddFiles(list, sourceDir, names);
    if (!list.Close())
        return Fail(services, IDS_PACKERR_FILE);
    Names values;
    values.archive = file;
    values.source = sourceDir.size() == 2 ? sourceDir + L'\\' : sourceDir;
    values.target = inner;
    values.list = list.Name();
    const bool rar = std::wstring(command).rfind(L"$(Rar32bitExecutable) ", 0) == 0;
    return Run(services, command, move ? table.MoveInitDir : table.CompressInitDir, values, table.SupportLongNames, table.ErrorTable,
               nullptr, [rar](std::wstring& arguments) {
                   // RAR takes neither an empty -ap"" nor a path in the archive that begins with a backslash
                   if (!rar)
                       return;
                   if (const size_t empty = arguments.find(L"\" -ap\"\" @\""); empty != std::wstring::npos)
                       arguments.replace(empty + 1, 7, 7, L' ');
                   else if (const size_t path = arguments.find(L"\" -ap\"\\"); path != std::wstring::npos)
                       arguments.erase(path + 6, 1);
               });
}

bool Delete(const Services& services, int archiver, const std::wstring& file, const ArchiveNode& folder, bool caseSensitive,
            const std::wstring& root, const std::vector<std::wstring>& names)
{
    const SPackModifyTable& table = PackModifyTable[archiver];
    ListFile list(table.DeleteCommand, table.NeedANSIListFile);
    if (!WalkSelected(folder, caseSensitive, root, names,
                      [&list, &table](const std::wstring& name, bool dir) {
                          return (dir && table.DelEmptyDir == PMT_EMPDIRS_DONOTDELETE) ||
                                 list.Add(dir && table.DelEmptyDir == PMT_EMPDIRS_DELETEWITHASTERISK ? name + L"\\*" : name);
                      }) ||
        !list.Close())
        return Fail(services, IDS_PACKERR_FILE);
    Names values;
    values.archive = file;
    values.list = list.Name();
    if (!Run(services, table.DeleteCommand, table.DeleteInitDir, values, table.SupportLongNames, table.ErrorTable, nullptr))
        return false;
    QFile archive(QString::fromStdWString(file)); // the last file deleted: an empty archive stays, not none
    if (!archive.exists() && archive.open(QIODevice::NewOnly))
        archive.close();
    return true;
}
} // namespace sally::qt::external_archivers
