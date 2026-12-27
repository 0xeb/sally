// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtPlatformServices.h"
#include "common/DateTimePicture.h"
#include "common/DocumentsFolder.h"
#include "common/ManualBugReport.h"
#include "common/diagnostics/DiagnosticReport.h"
#include <QSysInfo>
#ifdef _WIN32
#include "common/diagnostics/WindowsDiagnosticCapture.h"
#else
#include "common/diagnostics/PosixDiagnosticCapture.h"
#endif
#include "common/PlatformCapabilities.h"

#include "common/IShell.h"
#include "common/IEnvironment.h"
#include "common/PathModel.h"
#include "common/PaneNavigation.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QProcessEnvironment>
#include "common/ExternalEnvironment.h"
#include <QStandardPaths>
#include <QStringList>
#include <QUrl>
#include "common/SalLocale.h"
#include "common/SalTimeConvert.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <thread>
#include <utility>
#include <vector>
#if defined(_WIN32)
#include "common/text/CaseFolding.h"
#include "common/unicode/helpers.h"

#include <shlobj.h>
#include <tlhelp32.h>
#include <shobjidl.h>
#include <commctrl.h>
#include <QWidget>
#include "plugins/QtUiThread.h"
#endif

#if !defined(_WIN32)
#include "linux/PosixFileServices.h"
#include "linux/PosixSettingsServices.h"
#include "linux/PosixSystemServices.h"
#include "linux/PosixPath.h"

#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <mutex>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#if defined(__linux__)
#include <sched.h>
#include <link.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

#include <QCollator>
#if !defined(_WIN32) && !defined(__APPLE__)
#include <cwchar>
#endif
#include <QDir>
#include <QDate>
#include <QLocale>
#include <QRegularExpression>
#include <QString>
#include <QTime>
#endif

std::wstring ThousandsSeparator = L" ";

namespace sally::qt
{
#if defined(_WIN32)
    namespace
    {
        constexpr UINT DialogPaletteCommand = 0xeed0;
        struct DialogPaletteMenu
        {
            QtPrepareDialogPalette prepare;
            std::function<void()> invoke;
        };
        LRESULT CALLBACK DialogPaletteProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR data)
        {
            auto* state = reinterpret_cast<DialogPaletteMenu*>(data);
            if (message == WM_INITMENUPOPUP && reinterpret_cast<HMENU>(wParam) == GetSystemMenu(window, FALSE))
            {
                std::wstring label;
                state->invoke = state->prepare(label);
                ModifyMenuW(reinterpret_cast<HMENU>(wParam), DialogPaletteCommand, MF_BYCOMMAND | MF_STRING | (state->invoke ? MF_ENABLED : MF_GRAYED), DialogPaletteCommand, label.c_str());
            }
            if (message == WM_SYSCOMMAND && (wParam & 0xfff0) == DialogPaletteCommand)
            {
                auto invoke = std::move(state->invoke);
                if (invoke)
                    invoke();
                return 0;
            }
            if (message == WM_NCDESTROY)
            {
                RemoveWindowSubclass(window, DialogPaletteProc, id);
                delete state;
            }
            return DefSubclassProc(window, message, wParam, lParam);
        }
    }
#endif

    bool QtPlatformDialogPalette(QWidget& dialog, const std::wstring& label, QtPrepareDialogPalette prepare)
    {
#if defined(_WIN32)
        const auto window = reinterpret_cast<HWND>(dialog.winId());
        const auto menu = GetSystemMenu(window, FALSE);
        auto callback = std::make_unique<DialogPaletteMenu>();
        callback->prepare = std::move(prepare);
        if (!menu || !SetWindowSubclass(window, DialogPaletteProc, DialogPaletteCommand, reinterpret_cast<DWORD_PTR>(callback.get())))
        {
            qWarning("Cannot attach the dialog command palette");
            return false;
        }
        const int index = GetMenuItemCount(menu);
        if (!AppendMenuW(menu, MF_SEPARATOR, 0, nullptr) || !AppendMenuW(menu, MF_STRING, DialogPaletteCommand, label.c_str()))
        {
            if (index >= 0 && GetMenuItemCount(menu) > index)
                DeleteMenu(menu, index, MF_BYPOSITION);
            RemoveWindowSubclass(window, DialogPaletteProc, DialogPaletteCommand);
            qWarning("Cannot append the dialog command palette");
            return false;
        }
        callback.release();
        return true;
#else
        (void)dialog;
        (void)label;
        (void)prepare;
        return false;
#endif
    }

namespace
{
IShell& PlatformShell()
{
#if defined(_WIN32)
    return *GetWin32Shell();
#else
    return *GetPosixShell();
#endif
}
}

bool QtPlatformDocuments(std::wstring& path)
{
    return DocumentsOrDesktopPath(PlatformShell(), path);
}

namespace
{
    std::wstring ManualReportPath()
    {
#ifdef _WIN32
        std::wstring base;
        if (!PlatformShell().GetKnownFolderPath(FOLDERID_LocalAppData, base).success)
            return {};
#else
        const auto base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation).toStdWString();
#endif
        if (base.empty()) return {};
        const auto path = diagnostics::ManualReportPath(NativePathFlavor(), base);
        const auto explicitFolder = qEnvironmentVariable("SALLY_DIAGNOSTIC_DIRECTORY");
        return explicitFolder.isEmpty() ? path : (std::filesystem::path(explicitFolder.toStdWString()) / std::filesystem::path(path).filename()).wstring();
    }

    QStringList LoadedModules()
    {
        QStringList names;
#ifdef _WIN32
        const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
        if (snapshot != INVALID_HANDLE_VALUE)
        {
            MODULEENTRY32W module{};
            module.dwSize = sizeof(module);
            if (Module32FirstW(snapshot, &module))
                do
                    names.append(QString::fromWCharArray(module.szModule));
                while (Module32NextW(snapshot, &module));
            CloseHandle(snapshot);
        }
#elif defined(__linux__)
        dl_iterate_phdr([](dl_phdr_info* module, size_t, void* context)
                        {
        if (module->dlpi_name && *module->dlpi_name)
            static_cast<QStringList*>(context)->append(QFileInfo(QString::fromUtf8(module->dlpi_name)).fileName());
        return 0; }, &names);
#elif defined(__APPLE__)
        const auto count = _dyld_image_count();
        for (uint32_t i = 0; i < count; ++i)
            if (const char* name = _dyld_get_image_name(i))
                names.append(QFileInfo(QString::fromUtf8(name)).fileName());
#endif
        return names;
    }
}

std::filesystem::path QtPlatformDiagnosticDirectory()
{
    const auto path = ManualReportPath();
    return path.empty() ? std::filesystem::path() : std::filesystem::path(path).parent_path();
}

std::wstring QtPlatformWriteManualReport(const std::wstring& version, const QStringList& configuration)
{
    const auto path = ManualReportPath();
    const auto modules = LoadedModules();
    if (path.empty() || modules.isEmpty())
        return {};
    const auto caps = CurrentPlatformCapabilities();
    QStringList lines{QStringLiteral("Sally Bug Report File"), QString::fromStdWString(version), QStringLiteral("Manual report requested."),
                      QStringLiteral("Qt %1 (%2)").arg(QString::fromLatin1(qVersion()), QGuiApplication::platformName()),
                      QStringLiteral("Configuration:")};
    lines << configuration << QStringLiteral("Shell integration:")
          << QStringLiteral("Shell undo: %1; Windows shares: %2").arg(caps.supportsShellFileUndo).arg(caps.supportsWindowsShares)
          << QStringLiteral("Loaded modules:") << modules;
    const auto bytes = (lines.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n")).toUtf8();
    QFile file(QString::fromStdWString(path));
    if (!QDir().mkpath(QFileInfo(file).absolutePath()) ||
        !file.open(QIODevice::WriteOnly | QIODevice::NewOnly, QFileDevice::ReadOwner | QFileDevice::WriteOwner))
        return {};
    const bool written = file.write(bytes) == bytes.size() && file.flush();
    file.close();
    if (written && file.error() == QFileDevice::NoError)
    {
        auto base = std::filesystem::path(path); base.replace_extension();
#ifdef _WIN32
        auto report = diagnostics::CaptureWindowsManualReport();
#else
        auto report = diagnostics::CapturePosixManualReport(QString::fromStdWString(version).toUtf8().toStdString());
#endif
        report.frontend = "Qt";
        if (!diagnostics::SaveReport(base,report)) return {};
        return path;
    }
    if (!file.remove())
        qWarning("Could not remove an incomplete manual report");
    return {};
}

bool QtPlatformNetworkFolder(std::uintptr_t owner, const std::wstring& title,
                             const std::wstring& instruction, std::wstring& path)
{
#if defined(_WIN32)
    FolderPickerOptions options;
    options.owner = reinterpret_cast<HWND>(owner);
    options.title = title.c_str();
    options.instruction = instruction.c_str();
    options.networkOnly = true;
    return PlatformShell().PickFolder(options, path).success;
#else
    (void)owner;
    (void)title;
    (void)instruction;
    path.clear();
    return false;
#endif
}

std::uint32_t QtPlatformOpenFile(std::uintptr_t owner, const std::wstring& folder, const std::wstring& name)
{
    const std::wstring file = PathJoin(NativePathFlavor(), folder, name);
#if defined(_WIN32)
    if (QtPlatformFileSystem().GetFileAttributes(file.c_str()) == INVALID_FILE_ATTRIBUTES)
        if (const DWORD error = GetLastError(); error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
            return error;
#endif
    ShellExecInfo info;
    info.hwnd = reinterpret_cast<HWND>(owner);
    info.file = file.c_str();
    info.directory = folder.c_str();
    const auto result = PlatformShell().Execute(info);
#if defined(_WIN32)
    (void)result;
    return 0;
#else
    return result.success ? 0 : result.errorCode != 0 ? result.errorCode : ERROR_GEN_FAILURE;
#endif
}

QtShortcut QtPlatformResolveShortcut(std::uintptr_t owner, const std::wstring& path, std::wstring& target)
{
    target.clear();
#if defined(_WIN32)
    ShortcutInfo shortcut;
    if (!PlatformShell().ReadShortcut(path.c_str(), shortcut).success)
        return QtShortcut::NotRead;
    if (!PlatformShell().ResolveShortcut(path.c_str(), reinterpret_cast<HWND>(owner), shortcut).success)
        return QtShortcut::GivenUp;
    target = shortcut.target;
    return target.empty() ? QtShortcut::NoPath : QtShortcut::Resolved;
#else
    (void)owner;
    (void)path;
    return QtShortcut::NotRead;
#endif
}

std::wstring QtPlatformStockIconFile()
{
#if defined(_WIN32)
    std::wstring folder(MAX_PATH, L'\0');
    UINT length = GetSystemDirectoryW(folder.data(), static_cast<UINT>(folder.size()));
    if (length >= folder.size())
    {
        folder.resize(length + 1);
        length = GetSystemDirectoryW(folder.data(), static_cast<UINT>(folder.size()));
    }
    folder.resize(length);
    return folder.empty() ? std::wstring() : folder + L"\\SHELL32.DLL";
#else
    return {};
#endif
}

bool QtPlatformWindowsRebar()
{
#if defined(_WIN32)
    static const bool wine = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr;
    return !wine;
#else
    return false;
#endif
}

bool QtPlatformNormalWindowRect(std::uintptr_t window, int& left, int& top, int& right, int& bottom)
{
#if defined(_WIN32)
    WINDOWPLACEMENT placement{};
    placement.length = sizeof(placement);
    if (window == 0 || !GetWindowPlacement(reinterpret_cast<HWND>(window), &placement))
        return false;
    left = placement.rcNormalPosition.left;
    top = placement.rcNormalPosition.top;
    right = placement.rcNormalPosition.right;
    bottom = placement.rcNormalPosition.bottom;
    return right > left && bottom > top;
#else
    (void)window, (void)left, (void)top, (void)right, (void)bottom;
    return false;
#endif
}

#if defined(_WIN32)
namespace
{
void ActivateForeignOwner(HWND window)
{
    if (!IsWindow(window) || !IsWindowVisible(window) || !IsWindowEnabled(window))
        return;
    if (GetActiveWindow() != window)
        SetActiveWindow(window);
    const HWND front = GetForegroundWindow();
    DWORD process = 0;
    if (front != nullptr)
        GetWindowThreadProcessId(front, &process);
    if (front == nullptr || process == GetCurrentProcessId())
        SetForegroundWindow(window);
}
}
#endif

QtPlatformForeignOwner::QtPlatformForeignOwner(void* owner)
{
#if defined(_WIN32)
    HWND window = static_cast<HWND>(owner);
    if (window == nullptr || !IsWindow(window) || QWidget::find(reinterpret_cast<WId>(GetAncestor(window, GA_ROOT))) != nullptr)
        window = GetActiveWindow();
    window = window != nullptr ? GetAncestor(window, GA_ROOT) : nullptr;
    if (window == nullptr || QWidget::find(reinterpret_cast<WId>(window)) != nullptr || !IsWindowEnabled(window))
        return;
    EnableWindow(window, FALSE);
    window_ = window;
#else
    (void)owner;
#endif
}

QtPlatformForeignOwner::~QtPlatformForeignOwner()
{
    Restore();
}

bool QtPlatformForeignOwner::Restore()
{
#if defined(_WIN32)
    const HWND window = static_cast<HWND>(std::exchange(window_, nullptr));
    if (window == nullptr || !IsWindow(window))
        return false;
    const UiThreadWaiting waiting;
    EnableWindow(window, TRUE);
    ActivateForeignOwner(window);
    return true;
#else
    return false;
#endif
}

bool QtPlatformPickFolder(std::uintptr_t owner, const std::wstring& title, const std::wstring& instruction,
                          const std::wstring& initial, std::wstring& path)
{
#if defined(_WIN32)
    FolderPickerOptions options;
    options.owner = reinterpret_cast<HWND>(owner);
    options.title = title.c_str();
    options.instruction = instruction.c_str();
    options.initialDirectory = initial.c_str();
    return PlatformShell().PickFolder(options, path).success;
#else
    (void)owner, (void)title, (void)instruction, (void)initial;
    path.clear();
    return false;
#endif
}

QtLinkTarget QtPlatformLinkTarget(const std::wstring& path, std::wstring& target)
{
    target.clear();
#if defined(_WIN32)
    std::vector<BYTE> data;
    if (!QtPlatformFileSystem().GetReparseData(path.c_str(), data).success || data.size() < 16)
        return QtLinkTarget::NotLink;
    auto word = [&data](size_t at) { return static_cast<size_t>(data[at] | (data[at + 1] << 8)); };
    const DWORD tag = static_cast<DWORD>(data[0] | (data[1] << 8) | (data[2] << 16) | (static_cast<DWORD>(data[3]) << 24));
    if (tag != IO_REPARSE_TAG_MOUNT_POINT && tag != IO_REPARSE_TAG_SYMLINK)
        return QtLinkTarget::NotLink;
    const size_t names = tag == IO_REPARSE_TAG_SYMLINK ? 20 : 16;
    auto name = [&](size_t offset, size_t length, std::wstring& out) {
        const size_t begin = names + offset;
        if ((offset & 1) != 0 || (length & 1) != 0 || begin > data.size() || length > data.size() - begin)
            return false;
        out.assign(reinterpret_cast<const wchar_t*>(data.data() + begin), length / sizeof(wchar_t));
        return true;
    };
    std::wstring substitute, print;
    if (!name(word(8), word(10), substitute) || !name(word(12), word(14), print))
        return QtLinkTarget::NotLink;
    target = print;
    if (target.empty())
    {
        target = substitute;
        if (target.size() >= 4 && target.compare(0, 4, L"\\??\\") == 0)
            target.erase(0, 4);
    }
    if (tag == IO_REPARSE_TAG_MOUNT_POINT && substitute.size() >= 10 && _wcsnicmp(substitute.c_str(), L"\\??\\Volume", 10) == 0)
        return QtLinkTarget::MountPoint;
    return tag == IO_REPARSE_TAG_MOUNT_POINT ? QtLinkTarget::Junction : QtLinkTarget::Link;
#else
    std::string native;
    if (!SalPosixPathFromWide(path.c_str(), native))
        return QtLinkTarget::NotLink;
    std::string text(4096, '\0');
    for (;;)
    {
        const ssize_t length = readlink(native.c_str(), text.data(), text.size());
        if (length < 0)
            return QtLinkTarget::NotLink;
        if (static_cast<size_t>(length) < text.size())
        {
            text.resize(static_cast<size_t>(length));
            break;
        }
        text.resize(text.size() * 2);
    }
    target = SalWidePathFromPosix(text);
    return QtLinkTarget::Link;
#endif
}

FileResult QtPlatformCloneLink(const std::wstring& link, const std::wstring& target)
{
#if defined(_WIN32)
    IFileSystem& fs = QtPlatformFileSystem();
    std::vector<BYTE> data;
    FileResult result = fs.GetReparseData(link.c_str(), data);
    if (!result.success)
        return result;
    result = fs.CreateDirectory(target.c_str());
    const bool made = result.success;
    if (!result.success && result.errorCode != ERROR_ALREADY_EXISTS)
        return result;
    result = fs.SetReparseData(target.c_str(), data.data(), data.size());
    if (!result.success && made)
        fs.RemoveDirectory(target.c_str());
    return result;
#else
    std::wstring text;
    if (QtPlatformLinkTarget(link, text) == QtLinkTarget::NotLink)
        return FileResult::Error(SalGetLastError() != 0 ? SalGetLastError() : ERROR_INVALID_PARAMETER);
    std::string from, to;
    if (!SalPosixPathFromWide(text.c_str(), from) || !SalPosixPathFromWide(target.c_str(), to))
        return FileResult::Error(ERROR_INVALID_NAME);
    if (symlink(from.c_str(), to.c_str()) != 0)
        return FileResult::Error(SalWin32ErrorFromErrno(errno));
    return FileResult::Ok();
#endif
}

#if !defined(_WIN32)
namespace
{
void ShowInFileManager(const QString& uri, bool item, const QString& fallbackArg, const QString& directory)
{
    auto* call = new QProcess();
    call->setProcessEnvironment(QtPlatformExternalEnvironment());
    call->setProgram("dbus-send");
    call->setArguments({"--session", "--print-reply", "--reply-timeout=2000", "--dest=org.freedesktop.FileManager1",
                        "/org/freedesktop/FileManager1",
                        item ? "org.freedesktop.FileManager1.ShowItems" : "org.freedesktop.FileManager1.ShowFolders",
                        "array:string:" + uri, "string:"});
    auto fallback = [call, fallbackArg, directory](bool failed) {
        if (failed)
            QtPlatformStartExternal("xdg-open", {fallbackArg}, directory);
        call->deleteLater();
    };
    QObject::connect(call, &QProcess::finished, call,
                     [fallback](int code, QProcess::ExitStatus status) { fallback(code != 0 || status != QProcess::NormalExit); });
    QObject::connect(call, &QProcess::errorOccurred, call, [fallback](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            fallback(true);
    });
    call->start();
}
}
#endif

#if defined(_WIN32)
namespace
{
std::uint32_t ShellRun(SHELLEXECUTEINFOW& run)
{
    run.fMask |= SEE_MASK_FLAG_NO_UI;
    if (ShellExecuteExW(&run))
        return 0;
    const DWORD error = GetLastError();
    return error == ERROR_CANCELLED ? 0 : error != ERROR_SUCCESS ? error : ERROR_GEN_FAILURE;
}
}
#endif

std::uint32_t QtPlatformOpenFolder(std::uintptr_t owner, const std::wstring& folder, const std::wstring& item)
{
#if defined(_WIN32)
    std::wstring full = item.empty() ? folder : PathJoin(PathFlavor::Windows, folder, item);
    size_t start = PathRootLength(PathFlavor::Windows, full);
    for (size_t i = start; i <= full.size(); i++)
        if (i == full.size() || full[i] == L'\\')
        {
            if (i > start && (full[i - 1] == L' ' || full[i - 1] == L'.'))
                return ERROR_INVALID_NAME;
            start = i + 1;
        }
    bool opened = false;
    if (!item.empty())
        if (PIDLIST_ABSOLUTE pidl = ILCreateFromPathW(full.c_str()))
        {
            opened = SUCCEEDED(SHOpenFolderAndSelectItems(pidl, 0, nullptr, 0));
            ILFree(pidl);
        }
    if (opened)
        return 0;
    SHELLEXECUTEINFOW run = {};
    run.cbSize = sizeof(run);
    run.hwnd = reinterpret_cast<HWND>(owner);
    run.lpVerb = L"open";
    run.lpFile = folder.c_str();
    run.nShow = SW_SHOWNORMAL;
    return ShellRun(run);
#elif defined(__APPLE__)
    (void)owner;
    const QString folderText = QString::fromStdWString(folder);
    if (!item.empty())
    {
        const QString fullPath = QString::fromStdWString(PathJoin(PathFlavor::Posix, folder, item));
        QtPlatformStartExternal(QStringLiteral("open"), {QStringLiteral("-R"), fullPath}, folderText);
    }
    else
        QtPlatformStartExternal(QStringLiteral("open"), {folderText}, folderText);
    return 0;
#else
    (void)owner;
    const QString folderText = QString::fromStdWString(folder);
    const QString uri = QUrl::fromLocalFile(item.empty() ? folderText : QString::fromStdWString(PathJoin(PathFlavor::Posix, folder, item)))
                            .toString(QUrl::FullyEncoded);
    ShowInFileManager(uri, !item.empty(), folderText, folderText);
    return 0;
#endif
}

namespace
{
#if !defined(_WIN32)
QString BusFileUri(const std::wstring& path)
{
    return QUrl::fromLocalFile(QString::fromStdWString(path)).toString(QUrl::FullyEncoded).replace(QLatin1Char(','), QLatin1String("%2C"));
}
#else
IContextMenu* ShellItemsMenu(HWND owner, const std::wstring& folder, const std::vector<std::wstring>& names)
{
    IShellFolder* desktop = nullptr;
    if (FAILED(SHGetDesktopFolder(&desktop)) || desktop == nullptr)
        return nullptr;
    IContextMenu* menu = nullptr;
    PIDLIST_RELATIVE folderPidl = nullptr;
    IShellFolder* shellFolder = nullptr;
    if (SUCCEEDED(desktop->ParseDisplayName(owner, nullptr, const_cast<LPWSTR>(folder.c_str()), nullptr, &folderPidl, nullptr)) &&
        SUCCEEDED(desktop->BindToObject(folderPidl, nullptr, IID_IShellFolder, reinterpret_cast<void**>(&shellFolder))))
    {
        std::vector<PITEMID_CHILD> children;
        bool all = true;
        for (const std::wstring& name : names)
        {
            PIDLIST_RELATIVE child = nullptr;
            if (FAILED(shellFolder->ParseDisplayName(owner, nullptr, const_cast<LPWSTR>(name.c_str()), nullptr, &child, nullptr)))
            {
                all = false;
                break;
            }
            children.push_back(reinterpret_cast<PITEMID_CHILD>(child));
        }
        if (all && !children.empty())
            shellFolder->GetUIObjectOf(owner, static_cast<UINT>(children.size()), const_cast<PCUITEMID_CHILD_ARRAY>(children.data()),
                                       IID_IContextMenu, nullptr, reinterpret_cast<void**>(&menu));
        for (PITEMID_CHILD child : children)
            ILFree(reinterpret_cast<PIDLIST_RELATIVE>(child));
        shellFolder->Release();
    }
    if (folderPidl != nullptr)
        ILFree(folderPidl);
    desktop->Release();
    return menu;
}
#endif
}

bool QtPlatformHasSpecialFolder(QtSpecialFolder folder)
{
#if defined(_WIN32)
    (void)folder;
    return true;
#else
    switch (folder)
    {
    case QtSpecialFolder::Desktop:
    case QtSpecialFolder::RecycleBin:
    case QtSpecialFolder::Fonts:
    case QtSpecialFolder::Documents:
    case QtSpecialFolder::Templates: return true;
    default: return false;
    }
#endif
}

std::uint32_t QtPlatformOpenSpecialFolder(std::uintptr_t owner, QtSpecialFolder folder)
{
#if defined(_WIN32)
    static const int csidl[] = {CSIDL_DESKTOP, CSIDL_DRIVES, CSIDL_CONTROLS, CSIDL_NETWORK, CSIDL_BITBUCKET, CSIDL_FONTS,
                                CSIDL_PRINTERS, CSIDL_RECENT, CSIDL_PERSONAL, CSIDL_TEMPLATES, CSIDL_SENDTO,
                                CSIDL_DESKTOPDIRECTORY, CSIDL_STARTMENU, CSIDL_PROGRAMS, CSIDL_STARTUP};
    PIDLIST_ABSOLUTE pidl = nullptr;
    const HRESULT found = SHGetSpecialFolderLocation(nullptr, csidl[static_cast<int>(folder)], &pidl);
    if (found != NOERROR || pidl == nullptr)
        return HRESULT_FACILITY(found) == FACILITY_WIN32 && HRESULT_CODE(found) != 0 ? HRESULT_CODE(found) : ERROR_PATH_NOT_FOUND;
    SHELLEXECUTEINFOW se = {};
    se.cbSize = sizeof(se);
    se.fMask = SEE_MASK_IDLIST;
    se.lpVerb = L"open";
    se.hwnd = reinterpret_cast<HWND>(owner);
    se.nShow = SW_SHOWNORMAL;
    se.lpIDList = pidl;
    const std::uint32_t error = ShellRun(se);
    ILFree(pidl);
    return error;
#else
    (void)owner;
    if (folder == QtSpecialFolder::RecycleBin)
    {
#if defined(__APPLE__)
        const QString trash = QDir::homePath() + QStringLiteral("/.Trash");
        QtPlatformStartExternal(QStringLiteral("open"), {trash}, QDir::homePath());
#else
        ShowInFileManager(QStringLiteral("trash:///"), false, QStringLiteral("trash:///"), QDir::homePath());
#endif
        return 0;
    }
    static const GUID desktop = {0xB4BFCC3A, 0xDB2C, 0x424C, {0xB0, 0x29, 0x7F, 0xE9, 0x9A, 0x87, 0xC6, 0x41}};
    static const GUID documents = {0xFDD39AD0, 0x238F, 0x46AF, {0xAD, 0xB4, 0x6C, 0x85, 0x48, 0x03, 0x69, 0xC7}};
    static const GUID templates = {0xA63293E8, 0x664E, 0x48DB, {0xA0, 0x79, 0xDF, 0x75, 0x9E, 0x05, 0x09, 0xF7}};
    static const GUID fonts = {0xFD228CB7, 0xAE11, 0x4AE3, {0x86, 0x4C, 0x16, 0xF3, 0x91, 0x0A, 0xB8, 0xFE}};
    const GUID* id = folder == QtSpecialFolder::Desktop     ? &desktop
                     : folder == QtSpecialFolder::Documents ? &documents
                     : folder == QtSpecialFolder::Templates ? &templates
                     : folder == QtSpecialFolder::Fonts     ? &fonts
                                                            : nullptr;
    std::wstring path;
    if (id == nullptr || !PlatformShell().GetKnownFolderPath(*id, path).success || path.empty())
        return ERROR_PATH_NOT_FOUND;
    const QString text = QString::fromStdWString(path);
    if (!QDir(text).exists())
        return ERROR_PATH_NOT_FOUND;
#if defined(__APPLE__)
    QtPlatformStartExternal(QStringLiteral("open"), {text}, text);
#else
    ShowInFileManager(QUrl::fromLocalFile(text).toString(QUrl::FullyEncoded), false, text, text);
#endif
    return 0;
#endif
}

void QtPlatformShowProperties(std::uintptr_t owner, const std::wstring& folder, const std::vector<std::wstring>& names)
{
    if (names.empty())
        return;
#if defined(_WIN32)
    const HWND hwnd = reinterpret_cast<HWND>(owner);
    IContextMenu* menu = ShellItemsMenu(hwnd, folder, names);
    if (menu == nullptr)
        return;
    CMINVOKECOMMANDINFOEX ici;
    ZeroMemory(&ici, sizeof(ici));
    ici.cbSize = sizeof(ici);
    ici.fMask = CMIC_MASK_UNICODE;
    ici.hwnd = hwnd;
    ici.lpVerb = "properties";
    ici.lpVerbW = L"properties";
    ici.lpDirectoryW = folder.c_str();
    ici.nShow = SW_SHOWNORMAL;
    menu->InvokeCommand(reinterpret_cast<CMINVOKECOMMANDINFO*>(&ici));
    menu->Release();
#elif defined(__APPLE__)
    (void)owner;
    QStringList args = {QStringLiteral("-e"),
                        QStringLiteral("on run argv\n"
                                       "  tell application \"Finder\"\n"
                                       "    repeat with p in argv\n"
                                       "      open information window of (POSIX file p as alias)\n"
                                       "    end repeat\n"
                                       "    activate\n"
                                       "  end tell\n"
                                       "end run")};
    for (const std::wstring& name : names)
        args << QString::fromStdWString(PathJoin(PathFlavor::Posix, folder, name));
    QtPlatformStartExternal(QStringLiteral("osascript"), args, QString::fromStdWString(folder));
#else
    (void)owner;
    QStringList uris;
    for (const std::wstring& name : names)
        uris << BusFileUri(PathJoin(PathFlavor::Posix, folder, name));
    QtPlatformStartExternal("dbus-send", {"--session", "--print-reply", "--reply-timeout=2000", "--dest=org.freedesktop.FileManager1",
                                          "/org/freedesktop/FileManager1", "org.freedesktop.FileManager1.ShowItemProperties",
                                          "array:string:" + uris.join(QLatin1Char(',')), "string:"},
                            QString::fromStdWString(folder));
#endif
}

void QtPlatformOpenWith(std::uintptr_t owner, const std::wstring& folder, const std::wstring& name)
{
#if defined(_WIN32)
    const std::wstring file = PathJoin(PathFlavor::Windows, folder, name);
    OPENASINFO info = {};
    info.pcszFile = file.c_str();
    info.oaifInFlags = OAIF_ALLOW_REGISTRATION | OAIF_REGISTER_EXT | OAIF_EXEC;
    SHOpenWithDialog(reinterpret_cast<HWND>(owner), &info);
#else
    const QString parent = QGuiApplication::platformName() == QLatin1String("xcb") && owner != 0
                               ? QStringLiteral("x11:%1").arg(static_cast<qulonglong>(owner), 0, 16)
                               : QString();
    QtPlatformStartExternal("gdbus", {"call", "--session", "--dest", "org.freedesktop.portal.Desktop", "--object-path",
                                      "/org/freedesktop/portal/desktop", "--method", "org.freedesktop.portal.OpenURI.OpenURI",
                                      parent, BusFileUri(PathJoin(PathFlavor::Posix, folder, name)), "{'ask': <true>}"},
                            QString::fromStdWString(folder));
#endif
}

namespace
{
#if !defined(_WIN32)
QStringList DesktopExec(const QString& exec, const QString& file)
{
    QStringList args;
    QString current;
    bool quoted = false, any = false;
    for (int i = 0; i < exec.size(); i++)
    {
        const QChar c = exec[i];
        if (c == '"')
        {
            quoted = !quoted;
            any = true;
            continue;
        }
        if (c == '\\' && quoted && i + 1 < exec.size())
        {
            current += exec[++i];
            continue;
        }
        if (c.isSpace() && !quoted)
        {
            if (any || !current.isEmpty())
                args << current;
            current.clear();
            any = false;
            continue;
        }
        current += c;
    }
    if (any || !current.isEmpty())
        args << current;
    QStringList out;
    for (const QString& a : args)
    {
        if (a == "%f" || a == "%F" || a == "%u" || a == "%U")
            out << file;
        else if (a.size() == 2 && a[0] == '%')
            continue;
        else
            out << QString(a).replace("%%", "%");
    }
    return out;
}

QString TextEditorExec()
{
    QProcess query;
    query.setProcessEnvironment(QtPlatformExternalEnvironment());
    query.start("xdg-mime", {"query", "default", "text/plain"});
    if (!query.waitForFinished(3000) || query.exitCode() != 0)
        return QString();
    const QString id = QString::fromUtf8(query.readAllStandardOutput()).trimmed();
    if (id.isEmpty())
        return QString();
    QStringList dirs;
    const QString dataHome = qEnvironmentVariable("XDG_DATA_HOME", QDir::homePath() + "/.local/share");
    dirs << dataHome;
    dirs << qEnvironmentVariable("XDG_DATA_DIRS", "/usr/local/share:/usr/share").split(':', Qt::SkipEmptyParts);
    for (const QString& dir : dirs)
    {
        QFile entry(dir + "/applications/" + id);
        if (!entry.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        bool main = false;
        while (!entry.atEnd())
        {
            const QString line = QString::fromUtf8(entry.readLine()).trimmed();
            if (line.startsWith('['))
                main = line == "[Desktop Entry]";
            else if (main && line.startsWith("Exec="))
                return line.mid(5);
        }
    }
    return QString();
}

bool StartDetached(const QStringList& args, const std::wstring& folder, std::wstring& command, std::uint32_t& error)
{
    if (args.isEmpty())
        return false;
    command = args.front().toStdWString();
    if (QtPlatformStartExternal(args.front(), args.mid(1), QString::fromStdWString(folder)))
        return true;
    error = ERROR_FILE_NOT_FOUND;
    return false;
}
#endif
}

bool QtPlatformEdit(const std::wstring& folder, const std::wstring& name, std::wstring& command, std::uint32_t& error)
{
    error = 0;
#if defined(_WIN32)
    command = L"notepad.exe";
    if (QProcess::startDetached("notepad.exe", {QString::fromStdWString(name)}, QString::fromStdWString(folder)))
        return true;
    error = ERROR_FILE_NOT_FOUND;
    return false;
#elif defined(__APPLE__)
    const QString file = QString::fromStdWString(PathJoin(PathFlavor::Posix, folder, name));
    return StartDetached({QStringLiteral("open"), QStringLiteral("-t"), file}, folder, command, error);
#else
    const QString file = QString::fromStdWString(PathJoin(PathFlavor::Posix, folder, name));
    const QString exec = TextEditorExec();
    if (!exec.isEmpty() && StartDetached(DesktopExec(exec, file), folder, command, error))
        return true;
    return StartDetached({"xdg-open", file}, folder, command, error);
#endif
}

bool QtPlatformView(const std::wstring& folder, const std::wstring& name, std::wstring& command, std::uint32_t& error)
{
#if defined(_WIN32)
    return QtPlatformEdit(folder, name, command, error);
#elif defined(__APPLE__)
    error = 0;
    return StartDetached({QStringLiteral("open"), QString::fromStdWString(PathJoin(PathFlavor::Posix, folder, name))},
                         folder, command, error);
#else
    error = 0;
    return StartDetached({"xdg-open", QString::fromStdWString(PathJoin(PathFlavor::Posix, folder, name))}, folder, command, error);
#endif
}

sally::usermenu::Environment QtPlatformUserMenuEnvironment()
{
    sally::usermenu::Environment environment;
    environment.flavor = NativePathFlavor();
    environment.modulePath = QDir::toNativeSeparators(QCoreApplication::applicationFilePath()).toStdWString();
#if defined(_WIN32)
    environment.shortPath = [](const std::wstring& path) {
        std::vector<wchar_t> buffer(path.size() + 1);
        for (int attempt = 0; attempt < 3; attempt++)
        {
            const DWORD length = GetShortPathNameW(path.c_str(), buffer.data(), static_cast<DWORD>(buffer.size()));
            if (length == 0)
                return std::wstring();
            if (length < buffer.size())
                return std::wstring(buffer.data(), length);
            buffer.resize(length + 1);
        }
        return std::wstring();
    };
    environment.windowsDirectory = [](std::wstring& path) { return gEnvironment != nullptr && gEnvironment->GetWindowsDirectory(path).success; };
    environment.systemDirectory = [](std::wstring& path) { return gEnvironment != nullptr && gEnvironment->GetSystemDirectory(path).success; };
#endif
    return environment;
}

bool QtPlatformStartProgram(const std::wstring& command, const std::wstring& arguments, const std::wstring& directory, std::uint32_t& error)
{
#if defined(_WIN32)
    std::wstring line = command;
    if (!line.empty() && line.front() != L'"' && line.find(L' ') != std::wstring::npos)
        line = L'"' + line + L'"';
    line += L' ' + arguments;
    STARTUPINFOW start{};
    start.cb = sizeof(start);
    start.dwFlags = STARTF_USESHOWWINDOW;
    start.wShowWindow = SW_SHOWNORMAL;
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, NORMAL_PRIORITY_CLASS, nullptr,
                        directory.empty() ? nullptr : directory.c_str(), &start, &process))
    {
        error = GetLastError();
        return false;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    error = 0;
    return true;
#else
    return QtPlatformUserMenuRun(0, command, arguments, directory, error);
#endif
}

bool QtPlatformUserMenuRun(std::uintptr_t owner, const std::wstring& command, const std::wstring& arguments,
                           const std::wstring& directory, std::uint32_t& error)
{
    ShellExecInfo info;
    info.hwnd = reinterpret_cast<HWND>(owner);
    info.verb = nullptr;
    info.file = command.c_str();
    info.parameters = arguments.c_str();
    info.directory = directory.empty() ? nullptr : directory.c_str();
    const ShellExecResult result = PlatformShell().Execute(info);
    error = result.success ? 0 : result.errorCode;
    return result.success;
}

bool QtPlatformUserMenuScriptLine(const sally::usermenu::Run& run, std::uint32_t& error)
{
    error = 0;
#if defined(_WIN32)
    for (const std::wstring* text : {&run.initDir, &run.command})
    {
        if (text->empty())
            continue;
        BOOL usedDefault = FALSE;
        const int length = WideCharToMultiByte(CP_OEMCP, WC_NO_BEST_FIT_CHARS, text->c_str(), static_cast<int>(text->size()),
                                               nullptr, 0, nullptr, &usedDefault);
        if (length <= 0 || usedDefault)
        {
            error = ERROR_NO_UNICODE_TRANSLATION;
            return false;
        }
    }
#else
    (void)run;
#endif
    return true;
}

std::uint64_t QtPlatformCurrentThreadId()
{
#if defined(_WIN32)
    return GetCurrentThreadId();
#elif defined(__linux__)
    return static_cast<std::uint64_t>(gettid());
#else
    return 0;
#endif
}

void QtPlatformSetThreadBackground(std::uint64_t thread, bool background)
{
    if (thread == 0)
        return;
#if defined(_WIN32)
    if (HANDLE handle = OpenThread(THREAD_SET_INFORMATION, FALSE, static_cast<DWORD>(thread)))
    {
        SetThreadPriority(handle, background ? THREAD_PRIORITY_BELOW_NORMAL : THREAD_PRIORITY_NORMAL);
        CloseHandle(handle);
    }
#elif defined(__linux__)
    sched_param param{};
    param.sched_priority = 0;
    sched_setscheduler(static_cast<pid_t>(thread), background ? SCHED_BATCH : SCHED_OTHER, &param);
#else
    (void)background;
#endif
}

bool QtPlatformHasRecycleBin(const std::wstring& folder)
{
#if defined(_WIN32)
    const std::wstring root = PathRootTarget(PathFlavor::Windows, folder);
    return GetDriveTypeW(root.c_str()) == DRIVE_FIXED;
#else
    std::string path;
    if (!SalPosixPathFromWide(folder.c_str(), path))
        return false;
    const char* data = std::getenv("XDG_DATA_HOME");
    const char* home = std::getenv("HOME");
    std::string trashHome = data != nullptr && data[0] == '/' ? data : home != nullptr ? std::string(home) + "/.local/share" : "";
    struct stat inFolder, inTrash;
    if (trashHome.empty() || stat(path.c_str(), &inFolder) != 0)
        return false;
    while (stat(trashHome.c_str(), &inTrash) != 0)
    {
        const size_t slash = trashHome.find_last_of('/');
        if (slash == std::string::npos || slash == 0)
            return false;
        trashHome.resize(slash);
    }
    if (inFolder.st_dev != inTrash.st_dev)
        return false;
    struct statvfs volume;
    if (statvfs(path.c_str(), &volume) == 0 && (volume.f_flag & ST_RDONLY) != 0)
        return false;
#if defined(__linux__) && defined(STATX_MNT_ID)
    struct statx folderMount, trashMount;
    if (statx(AT_FDCWD, path.c_str(), 0, STATX_MNT_ID, &folderMount) == 0 &&
        statx(AT_FDCWD, trashHome.c_str(), 0, STATX_MNT_ID, &trashMount) == 0 &&
        (folderMount.stx_mask & trashMount.stx_mask & STATX_MNT_ID) != 0)
        return folderMount.stx_mnt_id == trashMount.stx_mnt_id;
#endif
    return true;
#endif
}

std::uint32_t QtPlatformRecycle(std::uintptr_t owner, const std::vector<std::wstring>& paths)
{
    const ShellResult result =
        PlatformShell().FileOperation(ShellFileOp::Delete, paths, std::wstring(), OpAllowUndo, reinterpret_cast<HWND>(owner));
    return result.success ? 0 : result.errorCode;
}

std::uint32_t QtPlatformShellDelete(std::uintptr_t owner, const std::vector<std::wstring>& paths, bool toRecycle)
{
    const ShellResult result = PlatformShell().FileOperation(ShellFileOp::Delete, paths, std::wstring(), toRecycle ? OpAllowUndo : 0,
                                                             reinterpret_cast<HWND>(owner));
    return result.success ? 0 : result.errorCode;
}

std::uint32_t QtPlatformShellUndo(std::uintptr_t owner, const std::function<bool(bool, const std::wstring&)>& decide)
{
    auto& shell = PlatformShell();
    const ShellResult result = shell.UndoLastShellOperation(reinterpret_cast<HWND>(owner), [&](const ShellUndoState& state)
                                                            {
#ifdef _WIN32
        MSG queued;
        while (PeekMessageW(&queued, nullptr, WM_KEYFIRST, WM_KEYLAST, PM_REMOVE))
        {
        }
#endif
        return decide(state.available, state.caption); });
    shell.ReleaseShellUndoState();
    return result.success ? 0 : (result.errorCode != 0 ? result.errorCode : 31u);
}

std::vector<std::wstring> QtPlatformNewTemplates()
{
    std::vector<std::wstring> found;
#if !defined(_WIN32)
    const QString home = QDir::homePath();
    QString config = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (config.isEmpty())
        config = home + QStringLiteral("/.config");
    QFile dirs(config + QStringLiteral("/user-dirs.dirs"));
    if (!dirs.open(QIODevice::ReadOnly | QIODevice::Text))
        return found;
    QString folder;
    while (!dirs.atEnd())
    {
        const QString line = QString::fromUtf8(dirs.readLine()).trimmed();
        if (!line.startsWith(QStringLiteral("XDG_TEMPLATES_DIR=")))
            continue;
        QString value = line.mid(18).trimmed();
        if (value.size() >= 2 && value.startsWith(QLatin1Char('"')) && value.endsWith(QLatin1Char('"')))
            value = value.mid(1, value.size() - 2);
        if (value.startsWith(QStringLiteral("$HOME")))
            value = home + value.mid(5);
        folder = value;
    }
    if (folder.isEmpty() || QDir(folder) == QDir(home))
        return found;
    QDir templates(folder);
    for (const QFileInfo& info : templates.entryInfoList(QDir::Files | QDir::Readable, QDir::Name | QDir::IgnoreCase))
        found.push_back(QDir::toNativeSeparators(info.absoluteFilePath()).toStdWString());
#endif
    return found;
}

bool QtPlatformShellAsks()
{
#if defined(_WIN32)
    return true;
#else
    return false;
#endif
}

IVolumes& QtPlatformVolumes()
{
#if defined(_WIN32)
    return *GetWin32Volumes();
#else
    return *GetPosixVolumes();
#endif
}

IFileSystem& QtPlatformFileSystem()
{
#if defined(_WIN32)
    return *GetWin32FileSystem();
#else
    return *GetPosixFileSystem();
#endif
}

std::unique_ptr<IChangeNotifier> QtPlatformChangeNotifier(void (*onChange)(void* context, ChangeWatchOwner owner),
                                                         void* context)
{
#if defined(_WIN32)
    return QtCreateWindowsChangeNotifier(onChange, context);
#else
    return CreatePosixChangeNotifier(onChange, context);
#endif
}

#if !defined(_WIN32)
namespace
{
int CollatorCompare(const wchar_t* s1, int l1, const wchar_t* s2, int l2, BOOL ignoreCase)
{
#if !defined(__APPLE__)
    constexpr int kStackLimit = 255;
    if (l1 >= 0 && l2 >= 0 && l1 <= kStackLimit && l2 <= kStackLimit)
    {
        wchar_t b1[kStackLimit + 1];
        wchar_t b2[kStackLimit + 1];
        bool ascii = true;
        for (int i = 0; i < l1; i++)
        {
            const wchar_t c = s1[i];
            if (c <= 0 || c >= 128)
            {
                ascii = false;
                break;
            }
            b1[i] = (ignoreCase && c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c + (L'a' - L'A')) : c;
        }
        if (ascii)
        {
            for (int i = 0; i < l2; i++)
            {
                const wchar_t c = s2[i];
                if (c <= 0 || c >= 128)
                {
                    ascii = false;
                    break;
                }
                b2[i] = (ignoreCase && c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c + (L'a' - L'A')) : c;
            }
        }
        if (ascii)
        {
            b1[l1] = L'\0';
            b2[l2] = L'\0';
            const int res = std::wcscoll(b1, b2);
            return res < 0 ? -1 : res > 0 ? 1 : 0;
        }
    }
#endif
    thread_local const QCollator collator(QLocale::system().collation());
#ifdef __APPLE__
    static std::mutex firstUse;
    thread_local const bool ready = [] {
        std::lock_guard<std::mutex> guard(firstUse);
        return collator.compare(QStringLiteral("a"), QStringLiteral("b")) != 0;
    }();
    (void)ready;
#endif
    QString a = QString::fromWCharArray(s1, l1), b = QString::fromWCharArray(s2, l2);
    if (ignoreCase)
    {
        a = a.toCaseFolded();
        b = b.toCaseFolded();
    }
    const int res = collator.compare(a, b);
    return res < 0 ? -1 : res > 0 ? 1 : 0;
}
}
#endif

int (*QtPlatformLocaleCompare())(const wchar_t*, int, const wchar_t*, int, BOOL)
{
#if defined(_WIN32)
    return nullptr;
#else
    return &CollatorCompare;
#endif
}
PaneCellFormats QtPlatformCellFormats(const std::wstring& dirText, const std::wstring& invalidText,
                                      const QtFormatPictures& pictures)
{
    PaneCellFormats f;
    f.dirText = dirText;
    f.invalidText = invalidText;
    f.toLocal = [](std::uint64_t ticks, SYSTEMTIME& local) {
        FILETIME utc, localTime;
        utc.dwLowDateTime = static_cast<DWORD>(ticks);
        utc.dwHighDateTime = static_cast<DWORD>(ticks >> 32);
        return SalFileTimeToLocalFileTime(&utc, &localTime) && SalFileTimeToSystemTime(&localTime, &local);
    };
#if defined(_WIN32)
    f.thousands = SalUserLocaleText(LOCALE_STHOUSAND, L" ");
    f.decimal = SalUserLocaleText(LOCALE_SDECIMAL, L".");
    const std::wstring datePicture = pictures.date, timePicture = pictures.time;
    f.date = [datePicture](const SYSTEMTIME& t) {
        wchar_t buffer[100];
        const int n = datePicture.empty() ? SalGetDateFormat(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &t, NULL, buffer, 100)
                                          : SalGetDateFormat(LOCALE_USER_DEFAULT, 0, &t, datePicture.c_str(), buffer, 100);
        return n > 0 ? std::wstring(buffer, static_cast<size_t>(n - 1))
                     : std::to_wstring(t.wDay) + L"." + std::to_wstring(t.wMonth) + L"." + std::to_wstring(t.wYear);
    };
    f.time = [timePicture](const SYSTEMTIME& t) {
        wchar_t buffer[100];
        const int n = SalGetTimeFormat(LOCALE_USER_DEFAULT, 0, &t, timePicture.empty() ? NULL : timePicture.c_str(), buffer, 100);
        if (n > 0)
            return std::wstring(buffer, static_cast<size_t>(n - 1));
        wchar_t fallback[32];
        swprintf(fallback, 32, L"%u:%02u:%02u", t.wHour, t.wMinute, t.wSecond);
        return std::wstring(fallback);
    };
#else
    const QLocale locale = QLocale::system();
    auto spaces = [](QString text, QChar narrow) { return text.replace(QChar(0x202F), narrow); };
    f.thousands = spaces(locale.groupSeparator(), QChar(0x00A0)).toStdWString();
    f.decimal = locale.decimalPoint().toStdWString();
    QString timeFormat = locale.timeFormat(QLocale::LongFormat);
    timeFormat.remove(QRegularExpression(QStringLiteral("\\s*t+")));
    f.date = [locale, spaces, pictures](const SYSTEMTIME& t) {
        std::wstring out;
        if (!pictures.date.empty() &&
            FormatDateTimePicture(pictures.date, {t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond}, pictures.am,
                                  pictures.pm, out))
            return out;
        return spaces(locale.toString(QDate(t.wYear, t.wMonth, t.wDay), QLocale::ShortFormat), QChar(' ')).toStdWString();
    };
    f.time = [locale, timeFormat, spaces, pictures](const SYSTEMTIME& t) {
        std::wstring out;
        if (!pictures.time.empty() &&
            FormatDateTimePicture(pictures.time, {t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond}, pictures.am,
                                  pictures.pm, out))
            return out;
        return spaces(locale.toString(QTime(t.wHour, t.wMinute, t.wSecond), timeFormat.trimmed()), QChar(' '))
            .toStdWString();
    };
#endif
    return f;
}
#if defined(_WIN32)
namespace
{
wchar_t NativeFoldChar(wchar_t c) { return sally::unicode::FoldCharW(c); }
int NativeCompareNoCase(const wchar_t* a, const wchar_t* b) { return sally::text::CompareFolded(a, b); }
}
#else
namespace
{
wchar_t QtFoldChar(wchar_t c) { return static_cast<wchar_t>(QChar::toCaseFolded(static_cast<char32_t>(c))); }
int QtCompareNoCase(const wchar_t* a, const wchar_t* b)
{
    return QString::compare(QString::fromWCharArray(a), QString::fromWCharArray(b), Qt::CaseInsensitive);
}
}
#endif

MaskFolds QtPlatformMaskFolds()
{
#if defined(_WIN32)
    return MaskFolds{NativeFoldChar, NativeCompareNoCase};
#else
    return MaskFolds{QtFoldChar, QtCompareNoCase};
#endif
}

QByteArray QtLocalFileUri(const std::wstring& path)
{
#ifdef _WIN32
    return QUrl::fromLocalFile(QDir::fromNativeSeparators(QString::fromStdWString(path))).toEncoded();
#else
    return "file://" + QByteArray::fromStdString(SalUtf8FromWide(path)).toPercentEncoding("/");
#endif
}

std::wstring QtLocalPathFromUrl(const QUrl& url)
{
    if (!url.isLocalFile())
        return {};
#ifdef _WIN32
    return QDir::toNativeSeparators(url.toLocalFile()).toStdWString();
#else
    const auto bytes = QByteArray::fromPercentEncoding(url.path(QUrl::FullyEncoded).toLatin1());
    if (bytes.contains('\0') || !bytes.startsWith('/') || (!url.host().isEmpty() && url.host() != "localhost"))
        return {};
    return SalWidePathFromPosix(bytes.toStdString());
#endif
}

static FileResult OpenItemIdentity(const std::wstring& path, std::shared_ptr<void>& handle, HandleInformation& identity)
{
    auto& fs = QtPlatformFileSystem();
    DWORD flags = FILE_FLAG_BACKUP_SEMANTICS;
#ifdef _WIN32
    flags |= FILE_FLAG_OPEN_REPARSE_POINT;
#endif
    const auto h = fs.CreateFile(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                 OPEN_EXISTING, flags, nullptr);
    if (h == INVALID_HANDLE_VALUE) return FileResult::Error(SalGetLastError());
    handle = std::shared_ptr<void>(h, [&fs](HANDLE owned) { fs.CloseFileHandle(owned); });
    return fs.QueryHandleInformation(h, identity);
}

FileResult QtOpenDirectoryIdentity(const std::wstring& path, std::shared_ptr<void>& handle, HandleInformation& identity)
{
    const auto result = OpenItemIdentity(path, handle, identity);
    if (!result.success) return result;
    return identity.attributes & FILE_ATTRIBUTE_DIRECTORY ? FileResult::Ok() : FileResult::Error(ERROR_DIRECTORY);
}

std::optional<std::pair<uint64_t, uint64_t>> QtFileObjectKey(const std::wstring& path)
{
#ifdef _WIN32
    std::shared_ptr<void> handle;
    HandleInformation identity{};
    if (OpenItemIdentity(path, handle, identity).success)
        return std::pair<uint64_t, uint64_t>{identity.volumeSerialNumber, identity.fileIndex};
#else
    struct stat identity{};
    if (lstat(SalUtf8FromWide(path).c_str(), &identity) == 0)
        return std::pair<uint64_t, uint64_t>{identity.st_dev, identity.st_ino};
#endif
    return std::nullopt;
}

bool QtDirectoryTargetInsideSource(const std::wstring& source, const std::wstring& destination)
{
    auto& fs = QtPlatformFileSystem();
    if (!fs.DirectoryExists(source.c_str()))
        return false;
    const auto under = [](const std::wstring& child, const std::wstring& parent) {
        for (auto here = child; !here.empty(); here = PathParent(NativePathFlavor(), here).value_or(std::wstring()))
            if (QtPlatformPathsEqual(here, parent))
                return true;
        return false;
    };
    if (under(destination, source))
        return true;
    std::wstring physicalSource, physicalDestination;
    return fs.ResolvePathForComparison(source.c_str(), physicalSource).success &&
           fs.ResolvePathForComparison(destination.c_str(), physicalDestination).success && under(physicalDestination, physicalSource);
}

bool QtPlatformPathsEqual(const std::wstring& a, const std::wstring& b)
{
#if defined(_WIN32)
    return sally::text::CompareFolded(a, b) == 0;
#else
    return a == b;
#endif
}

QString QtPlatformDataDirectory()
{
    const QString program = QCoreApplication::applicationDirPath();
#if defined(Q_OS_MACOS)
    if (program.endsWith(QStringLiteral("/Contents/MacOS")))
    {
        const QString resources = QDir::cleanPath(program + QStringLiteral("/../Resources"));
        if (QDir(resources + QStringLiteral("/lang")).exists())
            return resources;
    }
#endif
    return program;
}

bool QtPlatformCaseOnlyRename(const std::wstring& source, const std::wstring& target)
{
#if defined(_WIN32)
    return source != target && QtPlatformPathsEqual(source, target);
#else
    if (source == target ||
        QString::fromStdWString(source).compare(QString::fromStdWString(target), Qt::CaseInsensitive) != 0)
        return false;
    std::string from, to;
    struct stat a, b;
    return SalPosixPathFromWide(source.c_str(), from) && SalPosixPathFromWide(target.c_str(), to) &&
           lstat(from.c_str(), &a) == 0 && lstat(to.c_str(), &b) == 0 && a.st_dev == b.st_dev && a.st_ino == b.st_ino;
#endif
}

#if !defined(_WIN32)
namespace
{
const wchar_t* OracleErrorText(std::uint32_t error)
{
    switch (error)
    {
    case 1: return L"Invalid function.";
    case 2: return L"File not found.";
    case 3: return L"Path not found.";
    case 4: return L"Too many open files.";
    case 5: return L"Access denied.";
    case 17: return L"Not same device.";
    case 19: return L"Write protected.";
    case 21: return L"Not ready.";
    case 27: return L"Sector not found.";
    case 32: return L"Sharing violation.";
    case 50: return L"Request not supported.";
    case 39: return L"Disk full.";
    case 65: return L"Network access denied.";
    case 80: return L"File exists.";
    case 112: return L"Disk full.";
    case 123: return L"Invalid name.";
    case 145: return L"Directory is not empty.";
    case 161: return L"Path is invalid.";
    case 183: return L"File already exists.";
    case 206: return L"File name is too long.";
    case 267: return L"Directory name invalid.";
    case 6: return L"Invalid handle.";
    case 8: return L"Not enough memory.";
    case 87: return L"Invalid parameter.";
    case 170: return L"Resource in use.";
    case 1223: return L"Operation canceled by user.";
    case 1921: return L"The filename cannot be resolved.";
    case 53: return L"Network path not found.";
    case 67: return L"Network name not found.";
    case 1326: return L"Logon failure.";
    default: return nullptr;
    }
}
}
#endif

std::wstring QtPlatformErrorText(std::uint32_t error)
{
    wchar_t prefix[32];
    std::swprintf(prefix, 32, static_cast<int>(error) < 0 ? L"(%08X) " : L"(%u) ", error);
    std::wstring result(prefix);
#if defined(_WIN32)
    wchar_t* systemText = nullptr;
    const DWORD length = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_ALLOCATE_BUFFER |
                                            FORMAT_MESSAGE_IGNORE_INSERTS,
                                        nullptr, error, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                                        reinterpret_cast<wchar_t*>(&systemText), 0, nullptr);
    const bool found = length != 0 && systemText != nullptr && *systemText != 0;
    if (found)
        result.append(systemText, length);
    if (systemText != nullptr)
        LocalFree(systemText);
#else
    const wchar_t* text = OracleErrorText(error);
    const bool found = text != nullptr;
    if (found)
        result += std::wstring(text) + L"\r\n";
#endif
    if (!found)
    {
        wchar_t fallback[96];
        std::swprintf(fallback, 96,
                      static_cast<int>(error) < 0 ? L"System error %08X, text description is not available."
                                                  : L"System error %u, text description is not available.",
                      error);
        result = fallback;
    }
    return result;
}

std::shared_ptr<IRegistry> QtPlatformSettingsStore(const std::string& file)
{
#if defined(_WIN32)
    (void)file;
    return std::shared_ptr<IRegistry>(GetWin32Registry(), [](IRegistry*) {});
#else
    return std::shared_ptr<IRegistry>(CreatePosixRegistry(file.empty() ? SalDefaultRegistryStorePath() : file));
#endif
}

void QtPlatformFlushSettings(IRegistry& store)
{
#if defined(_WIN32)
    (void)store;
#else
    FlushPosixRegistry(&store);
#endif
}

#if defined(_WIN32)
namespace
{
struct QtMapiFileDesc
{
    ULONG ulReserved, flFlags, nPosition;
    LPSTR lpszPathName, lpszFileName;
    LPVOID lpFileType;
};
struct QtMapiMessage
{
    ULONG ulReserved;
    LPSTR lpszSubject, lpszNoteText, lpszMessageType, lpszDateReceived, lpszConversationID;
    ULONG flFlags;
    LPVOID lpOriginator;
    ULONG nRecipCount;
    LPVOID lpRecips;
    ULONG nFileCount;
    QtMapiFileDesc* lpFiles;
};
using QtMapiSendMail = ULONG(WINAPI*)(ULONG_PTR, ULONG_PTR, QtMapiMessage*, ULONG, ULONG);
constexpr ULONG QtMapiLogonUi = 0x00000001, QtMapiDialog = 0x00000008;

HMODULE QtMapiLibrary()
{
    HMODULE module = LoadLibraryW(L"mapi32.dll");
    if (module == NULL)
        module = LoadLibraryW(L"msoemapi.dll");
    return module;
}

bool QtAcpBytes(const std::wstring& text, std::string& out, bool lossy)
{
    out.clear();
    if (text.empty())
        return true;
    BOOL defaulted = FALSE;
    const int n = WideCharToMultiByte(CP_ACP, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0, nullptr, lossy ? nullptr : &defaulted);
    if (n <= 0 || defaulted)
        return false;
    out.resize(static_cast<size_t>(n));
    WideCharToMultiByte(CP_ACP, 0, text.c_str(), static_cast<int>(text.size()), out.data(), n, nullptr, lossy ? nullptr : &defaulted);
    return !defaulted;
}
}

bool QtPlatformMailAvailable()
{
    HMODULE module = QtMapiLibrary();
    if (module == NULL)
        return false;
    const bool found = GetProcAddress(module, "MAPISendMail") != nullptr;
    FreeLibrary(module);
    return found;
}

void QtPlatformSendMail(const std::wstring& subject, const std::wstring& body, const std::vector<std::wstring>& files,
                        std::function<void(const QtMailFailure&)> failed)
{
    struct Attachment
    {
        std::string path, name;
    };
    auto attachments = std::make_shared<std::vector<Attachment>>();
    for (const std::wstring& file : files)
    {
        Attachment a;
        if (!QtAcpBytes(file, a.path, false))
        {
            wchar_t shortPath[32768];
            const DWORD n = GetShortPathNameW(file.c_str(), shortPath, 32768);
            if (n == 0 || n >= 32768 || !QtAcpBytes(shortPath, a.path, false))
            {
                failed({QtMailFailure::Kind::Path, file, 0});
                return;
            }
        }
        const size_t slash = a.path.find_last_of("\\/");
        a.name = slash == std::string::npos ? a.path : a.path.substr(slash + 1);
        attachments->push_back(std::move(a));
    }
    auto texts = std::make_shared<std::pair<std::string, std::string>>();
    QtAcpBytes(subject, texts->first, true);
    QtAcpBytes(body, texts->second, true);
    const auto work = [attachments, texts, failed]() {
        HMODULE module = QtMapiLibrary();
        if (module == NULL)
        {
            failed({QtMailFailure::Kind::NoMail, {}, 0});
            return;
        }
        if (auto send = reinterpret_cast<QtMapiSendMail>(GetProcAddress(module, "MAPISendMail")))
        {
            std::vector<QtMapiFileDesc> desc(attachments->size());
            for (size_t i = 0; i < desc.size(); i++)
            {
                desc[i] = {};
                desc[i].nPosition = 0xFFFFFFFF;
                desc[i].lpszPathName = (*attachments)[i].path.data();
                desc[i].lpszFileName = (*attachments)[i].name.data();
            }
            QtMapiMessage message = {};
            message.lpszSubject = texts->first.data();
            message.lpszNoteText = texts->second.data();
            message.nFileCount = static_cast<ULONG>(desc.size());
            message.lpFiles = desc.data();
            const ULONG result = send(0, 0, &message, QtMapiLogonUi | QtMapiDialog, 0);
            if (result != 0 && result != 1)
                failed({QtMailFailure::Kind::Provider, {}, result});
        }
        else
            failed({QtMailFailure::Kind::NoMail, {}, 0});
        FreeLibrary(module);
    };
    try
    {
        std::thread(work).detach();
    }
    catch (const std::system_error&)
    {
        failed({QtMailFailure::Kind::System, {}, ERROR_NO_SYSTEM_RESOURCES});
    }
}
#else
bool QtPlatformMailAvailable()
{
    return !QStandardPaths::findExecutable(QStringLiteral("xdg-email")).isEmpty();
}

void QtPlatformSendMail(const std::wstring& subject, const std::wstring& body, const std::vector<std::wstring>& files,
                        std::function<void(const QtMailFailure&)> failed)
{
    QStringList arguments{QStringLiteral("--utf8"), QStringLiteral("--subject"), QString::fromStdWString(subject),
                          QStringLiteral("--body"), QString::fromStdWString(body)};
    for (const std::wstring& file : files)
        arguments << QStringLiteral("--attach") << QString::fromStdWString(file);
    if (!QtPlatformStartExternal(QStringLiteral("xdg-email"), arguments))
        failed({QtMailFailure::Kind::NoMail, {}, 0});
}
#endif
#if defined(_WIN32)
void QtPlatformTaskbarProgress(std::uintptr_t window, int permille, bool paused)
{
    static ITaskbarList3* list = nullptr;
    static bool tried = false;
    if (!tried)
    {
        tried = true;
        if (FAILED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&list))) ||
            FAILED(list->HrInit()))
            list = nullptr;
    }
    if (list == nullptr || window == 0)
        return;
    const HWND hwnd = reinterpret_cast<HWND>(window);
    if (permille < 0)
    {
        list->SetProgressState(hwnd, TBPF_NOPROGRESS);
        return;
    }
    list->SetProgressValue(hwnd, static_cast<ULONGLONG>(permille), 1000);
    list->SetProgressState(hwnd, paused ? TBPF_PAUSED : TBPF_NORMAL);
}
#else
void QtPlatformTaskbarProgress(std::uintptr_t window, int permille, bool paused)
{
    (void)window;
    (void)paused;
    static int lastPercent = -2;
    const int percent = permille < 0 ? -1 : permille / 10;
    if (percent == lastPercent)
        return;
    lastPercent = percent;
    const QString properties = percent < 0 ? QStringLiteral("{'progress-visible': <false>}")
                                           : QStringLiteral("{'progress': <%1>, 'progress-visible': <true>}")
                                                 .arg(QString::number(percent / 100.0, 'f', 2));
    QtPlatformStartExternal(QStringLiteral("gdbus"),
                            {QStringLiteral("emit"), QStringLiteral("--session"), QStringLiteral("--object-path"),
                             QStringLiteral("/com/canonical/unity/launcherentry/sally_qt"), QStringLiteral("--signal"),
                             QStringLiteral("com.canonical.Unity.LauncherEntry.Update"),
                             QStringLiteral("application://%1.desktop").arg(QGuiApplication::desktopFileName()), properties});
}
#endif
bool QtPlatformVolumeId(const std::wstring& path, std::uint64_t& volume)
{
    volume = 0;
#if defined(_WIN32)
    const std::wstring root = PathRootTarget(PathFlavor::Windows, path);
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
        return false;
    DWORD serial = 0;
    if (!GetVolumeInformationW(root.c_str(), nullptr, 0, &serial, nullptr, nullptr, nullptr, 0))
        return false;
    volume = static_cast<std::uint64_t>(serial) + 1;
    return true;
#else
    std::string native;
    struct stat st;
    if (!SalPosixPathFromWide(path.c_str(), native) || stat(native.c_str(), &st) != 0)
        return false;
    volume = static_cast<std::uint64_t>(st.st_dev) + 1;
    return true;
#endif
}
bool QtPlatformVolumeInformation(const std::wstring& root, std::wstring& name, std::uint32_t& serial,
                                 std::uint32_t& maximumComponentLength, std::uint32_t& flags)
{
#if defined(_WIN32)
    DWORD s = 0, length = 0, f = 0;
    wchar_t text[MAX_PATH + 1] = L"";
    if (!GetVolumeInformationW(root.c_str(), text, MAX_PATH + 1, &s, &length, &f, nullptr, 0))
        return false;
    name = text;
    serial = s;
    maximumComponentLength = length;
    flags = f;
    return true;
#else
    (void)root, (void)name, (void)serial, (void)maximumComponentLength, (void)flags;
    return false;
#endif
}

std::wstring QtPlatformFixedDriveRoot()
{
#if defined(_WIN32)
    wchar_t windows[MAX_PATH] = L"";
    if (GetWindowsDirectoryW(windows, MAX_PATH) >= 2 && windows[1] == L':')
        return std::wstring(windows, 2) + L"\\";
    return L"C:\\";
#else
    return L"/";
#endif
}
QProcessEnvironment QtPlatformExternalEnvironment()
{
    const QStringList current = QProcessEnvironment::systemEnvironment().toStringList();
    std::vector<std::string> entries;
    entries.reserve(static_cast<size_t>(current.size()));
    for (const QString& entry : current)
        entries.push_back(entry.toStdString());
    QProcessEnvironment child;
    for (const std::string& entry : sally::environment::ExternalEnvironment(entries))
    {
        const size_t equals = entry.find('=');
        if (equals != std::string::npos)
            child.insert(QString::fromStdString(entry.substr(0, equals)), QString::fromStdString(entry.substr(equals + 1)));
    }
    return child;
}

bool QtPlatformStartExternal(const QString& program, const QStringList& arguments, const QString& directory)
{
    QProcess process;
    process.setProgram(program);
    process.setArguments(arguments);
    if (!directory.isEmpty())
        process.setWorkingDirectory(directory);
    process.setProcessEnvironment(QtPlatformExternalEnvironment());
    return process.startDetached();
}

bool QtPlatformOpenWebAddress(std::uintptr_t owner, const std::wstring& url)
{
#if defined(_WIN32)
    return reinterpret_cast<INT_PTR>(ShellExecuteW(reinterpret_cast<HWND>(owner), L"open", url.c_str(), nullptr, nullptr,
                                                   SW_SHOWNORMAL)) > 32;
#else
    (void)owner;
    auto* opener = new QProcess();
    opener->setProcessEnvironment(QtPlatformExternalEnvironment());
#if defined(__APPLE__)
    opener->setProgram(QStringLiteral("open"));
#else
    opener->setProgram(QStringLiteral("xdg-open"));
#endif
    opener->setArguments({QString::fromStdWString(url)});
    opener->setStandardInputFile(QProcess::nullDevice());
    opener->start();
    if (!opener->waitForStarted(5000))
    {
        delete opener;
        return false;
    }
    if (opener->waitForFinished(3000))
    {
        const bool opened = opener->exitStatus() == QProcess::NormalExit && opener->exitCode() == 0;
        delete opener;
        return opened;
    }
    QObject::connect(opener, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), opener, &QObject::deleteLater);
    return true;
#endif
}
}
