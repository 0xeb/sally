// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

#include "common/IChangeNotifier.h"
#include "common/UserMenuExpansion.h"
#if defined(_WIN32)
#include "windows/QtChangeNotifierWindows.h"
#endif

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

class QString;
class QUrl;
class QWidget;

#include "common/IFileSystem.h"
#include "common/IRegistry.h"
#include "common/IVolumes.h"
#include "common/PaneColumnText.h"
#include "common/text/MaskGroup.h"

namespace sally::qt
{
QByteArray QtLocalFileUri(const std::wstring& path);
std::wstring QtLocalPathFromUrl(const QUrl& url);
using QtPrepareDialogPalette = std::function<std::function<void()>(std::wstring& label)>;
bool QtPlatformDialogPalette(QWidget& dialog, const std::wstring& label, QtPrepareDialogPalette prepare);
bool QtPlatformDocuments(std::wstring& path);
bool QtPlatformNetworkFolder(std::uintptr_t owner, const std::wstring& title,
                             const std::wstring& instruction, std::wstring& path);

std::uint32_t QtPlatformOpenFile(std::uintptr_t owner, const std::wstring& folder, const std::wstring& name);
bool QtPlatformMailAvailable();
bool QtPlatformVolumeId(const std::wstring& path, std::uint64_t& volume);
bool QtPlatformVolumeInformation(const std::wstring& root, std::wstring& name, std::uint32_t& serial,
                                 std::uint32_t& maximumComponentLength, std::uint32_t& flags);
std::wstring QtPlatformFixedDriveRoot();
void QtPlatformTaskbarProgress(std::uintptr_t window, int permille, bool paused);
struct QtMailFailure
{
    enum class Kind
    {
        Path,
        NoMail,
        Provider,
        System,
    };
    Kind kind = Kind::System;
    std::wstring path;
    std::uint32_t code = 0;
};
void QtPlatformSendMail(const std::wstring& subject, const std::wstring& body, const std::vector<std::wstring>& files,
                        std::function<void(const QtMailFailure&)> failed);
bool QtPlatformEdit(const std::wstring& folder, const std::wstring& name, std::wstring& command, std::uint32_t& error);
bool QtPlatformView(const std::wstring& folder, const std::wstring& name, std::wstring& command, std::uint32_t& error);

sally::usermenu::Environment QtPlatformUserMenuEnvironment();
bool QtPlatformStartProgram(const std::wstring& command, const std::wstring& arguments, const std::wstring& directory, std::uint32_t& error);
bool QtPlatformUserMenuRun(std::uintptr_t owner, const std::wstring& command, const std::wstring& arguments,
                           const std::wstring& directory, std::uint32_t& error);
bool QtPlatformUserMenuScriptLine(const sally::usermenu::Run& run, std::uint32_t& error);

enum class QtShortcut
{
    NotRead,
    GivenUp,
    NoPath,
    Resolved,
};
QtShortcut QtPlatformResolveShortcut(std::uintptr_t owner, const std::wstring& path, std::wstring& target);

std::wstring QtPlatformStockIconFile();

bool QtPlatformWindowsRebar();

bool QtPlatformNormalWindowRect(std::uintptr_t window, int& left, int& top, int& right, int& bottom);

class QtPlatformForeignOwner
{
public:
    explicit QtPlatformForeignOwner(void* owner = nullptr);
    ~QtPlatformForeignOwner();
    bool Restore();
    QtPlatformForeignOwner(const QtPlatformForeignOwner&) = delete;
    QtPlatformForeignOwner& operator=(const QtPlatformForeignOwner&) = delete;

private:
    void* window_ = nullptr;
};

enum class QtLinkTarget
{
    NotLink,
    Link,
    MountPoint,
    Junction,
};
QtLinkTarget QtPlatformLinkTarget(const std::wstring& path, std::wstring& target);

FileResult QtPlatformCloneLink(const std::wstring& link, const std::wstring& target);

std::uint32_t QtPlatformOpenFolder(std::uintptr_t owner, const std::wstring& folder, const std::wstring& item);

enum class QtSpecialFolder
{
    Desktop, Computer, ControlPanel, Network, RecycleBin, Fonts, Printers, Recent, Documents, Templates, SendTo,
    DesktopDirectory, StartMenu, Programs, Startup
};

bool QtPlatformHasSpecialFolder(QtSpecialFolder folder);

std::uint32_t QtPlatformOpenSpecialFolder(std::uintptr_t owner, QtSpecialFolder folder);

void QtPlatformShowProperties(std::uintptr_t owner, const std::wstring& folder, const std::vector<std::wstring>& names);

void QtPlatformOpenWith(std::uintptr_t owner, const std::wstring& folder, const std::wstring& name);

bool QtPlatformPickFolder(std::uintptr_t owner, const std::wstring& title, const std::wstring& instruction,
                          const std::wstring& initial, std::wstring& path);

bool QtPlatformHasRecycleBin(const std::wstring& folder);
std::uint32_t QtPlatformRecycle(std::uintptr_t owner, const std::vector<std::wstring>& paths);
std::uint32_t QtPlatformShellDelete(std::uintptr_t owner, const std::vector<std::wstring>& paths, bool toRecycle);
bool QtPlatformShellAsks();
std::vector<std::wstring> QtPlatformNewTemplates();
std::uint32_t QtPlatformShellUndo(std::uintptr_t owner, const std::function<bool(bool, const std::wstring&)>& decide);
std::uint64_t QtPlatformCurrentThreadId();
void QtPlatformSetThreadBackground(std::uint64_t thread, bool background);

IVolumes& QtPlatformVolumes();
IFileSystem& QtPlatformFileSystem();

std::unique_ptr<IChangeNotifier> QtPlatformChangeNotifier(void (*onChange)(void* context, ChangeWatchOwner owner),
                                                         void* context);
int (*QtPlatformLocaleCompare())(const wchar_t*, int, const wchar_t*, int, BOOL);
struct QtFormatPictures
{
    std::wstring date, time, am, pm;
};
PaneCellFormats QtPlatformCellFormats(const std::wstring& dirText, const std::wstring& invalidText,
                                      const QtFormatPictures& pictures = QtFormatPictures());
MaskFolds QtPlatformMaskFolds();
bool QtPlatformPathsEqual(const std::wstring& a, const std::wstring& b);
bool QtDirectoryTargetInsideSource(const std::wstring& source, const std::wstring& destination);
FileResult QtOpenDirectoryIdentity(const std::wstring& path, std::shared_ptr<void>& handle, HandleInformation& identity);
std::optional<std::pair<uint64_t, uint64_t>> QtFileObjectKey(const std::wstring& path);
bool QtPlatformCaseOnlyRename(const std::wstring& source, const std::wstring& target);
QString QtPlatformDataDirectory();
std::wstring QtPlatformWriteManualReport(const std::wstring& version, const QStringList& configuration);
std::filesystem::path QtPlatformDiagnosticDirectory();
std::wstring QtPlatformErrorText(std::uint32_t error);

std::shared_ptr<IRegistry> QtPlatformSettingsStore(const std::string& file);
void QtPlatformFlushSettings(IRegistry& store);

QProcessEnvironment QtPlatformExternalEnvironment();
bool QtPlatformStartExternal(const QString& program, const QStringList& arguments, const QString& directory = QString());
bool QtPlatformOpenWebAddress(std::uintptr_t owner, const std::wstring& url);
}
