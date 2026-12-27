// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include <QAbstractNativeEventFilter>
#include "common/diagnostics/DiagnosticReport.h"
#ifndef _WIN32
#include "common/diagnostics/PosixDiagnosticCapture.h"
#endif
#include <QApplication>
#include <QBuffer>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QMetaObject>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <QWidget>
#include <QWindow>

#include <atomic>
#include <deque>
#include <future>
#include <mutex>
#include <shared_mutex>
#include <thread>

#include "common/PaneDelete.h"
#include "QtPluginBars.h"
#ifndef _WIN32
#include "plugins/shared/posix/SalWindowServices.h"
#endif
#include "../QtIconOverlays.h"
#include "../QtPluginHost.h"
#include "../QtShellIcons.h"
#include "common/unicode/TextMarkers.h"
#include "common/PluginHostCore.h"
#include "common/PluginRegistryValues.h"
#include "common/configuration/CheckedRegistryWriter.h"
#include "common/reg_sz_safe_length.h"
#include "common/TypedPath.h"

#include "QtPluginSdk.h"
#include "QtPluginSdkDefaults.h"
#include "QtPluginCrypt.h"
#ifdef _WIN32
#include "QtExternalArchivers.h"
#include "QtPluginActions.h"
#endif
#include "QtUiThread.h"
#include "common/SafeFileConflict.h"

#include "common/PaneColumnText.h"
#include "common/PathModel.h"
#ifdef _WIN32
#include "common/DocumentsFolder.h"
#include "common/SalPathWide.h"
#include "common/SubstResolution.h"
#include <commdlg.h>
#endif
#include "common/PathDisplayUtils.h"
#include "resource.rh2"
#include "web_help_url.h"
#include "common/text/MaskName.h"
#include "common/ui/ProgressDialogText.h"
#include "common/PathFullName.h"
#ifdef _WIN32
#include "common/FileNameComponent.h"
#include "common/PluginSearchData.h"
#include "common/PluginVarString.h"
#include "common/UserMenuExpansion.h"
#include "common/fsutil.h"
#include "common/text/WideCollation.h"
#include "common/unicode/helpers.h"
#include "plugins/shared/spl_bzip2.h"
#include "plugins/shared/spl_zlib.h"

#include <commoncontrols.h>
#include <shlobj.h>
#include <uxtheme.h>
#include <winnetwk.h>

#include "QtPluginControlsWin.h"
#include "common/ui/ArrangeDialogLines.h"

CSalamanderZLIBAbstract* SallyPluginZLIB();
CSalamanderBZIP2Abstract* SallyPluginBZIP2();
#endif
#include "common/ChangeDirectoryPath.h"
#include "common/PaneNavigation.h"
#include "common/PluginsVerPolicy.h"
#include "common/text/MaskGroup.h"
#include "common/text/PluralExpander.h"
#include "common/lang/LanguageCatalog.h"
#include "common/lang/LanguageServices.h"
#include "../QtPlatformServices.h"
#include "common/ViewerCodeTables.h"
#include "qt/app/CredentialSession.h"
#include "common/ConfigViewer.h"
#include "common/ConfigDrives.h"
#include "common/ViewerHexLayout.h"
#include "common/ui/GrayscaleMask.h"
#include "controls/QtControlPainter.h"
#include "plugin_sdk_version.h"
#include "texts.rh2"

#include <QByteArray>
#include <QAbstractEventDispatcher>
#include <QCoreApplication>
#include <QEvent>
#include <QCryptographicHash>
#include <QClipboard>
#include <QStyleHints>
#include <QImage>
#include <QFile>
#include <QGuiApplication>
#include <QScreen>
#include <QMetaObject>
#include <QString>
#include <QThread>

#ifdef _WIN32
#include "zlib/zlib.h"
#else
#include <zlib.h>
#include "QtPluginDialogsPosix.h"
#include "QtPluginWindowsPosix.h"
#include <dlfcn.h>
#include <execinfo.h>
#endif

extern "C" __declspec(dllexport) const SalLanguageServices* SalGetLanguageServices();

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <deque>
#include <tuple>
#include <map>
#include <memory>
#include <random>
#include <set>

static_assert(sally::plugins::MenuEventTrue == MENU_EVENT_TRUE && sally::plugins::MenuEventDisk == MENU_EVENT_DISK &&
                  sally::plugins::MenuEventFileFocused == MENU_EVENT_FILE_FOCUSED &&
                  sally::plugins::MenuEventDirFocused == MENU_EVENT_DIR_FOCUSED &&
                  sally::plugins::MenuEventUpDirFocused == MENU_EVENT_UPDIR_FOCUSED &&
                  sally::plugins::MenuEventFilesSelected == MENU_EVENT_FILES_SELECTED &&
                  sally::plugins::MenuEventDirsSelected == MENU_EVENT_DIRS_SELECTED &&
                  sally::plugins::MenuEventTargetDisk == MENU_EVENT_TARGET_DISK &&
                  sally::plugins::MenuEventSubdir == MENU_EVENT_SUBDIR &&
                  sally::plugins::MenuEventArchiveFocused == MENU_EVENT_ARCHIVE_FOCUSED,
              "the menu events are the SDK's");
static_assert(sally::plugins::MenuItemStateEnabled == MENU_ITEM_STATE_ENABLED &&
                  sally::plugins::MenuItemStateChecked == MENU_ITEM_STATE_CHECKED &&
                  sally::plugins::MenuItemStateRadio == MENU_ITEM_STATE_RADIO &&
                  sally::plugins::MenuItemStateHidden == MENU_ITEM_STATE_HIDDEN,
              "the item states are the SDK's");
static_assert(sally::plugins::HotKeyHint == SALHOTKEY_HINT, "the key hint is the SDK's");
static_assert(sally::qt::pluginfs::PanelSource == PANEL_SOURCE && sally::qt::pluginfs::PanelTarget == PANEL_TARGET &&
                  sally::qt::pluginfs::PanelLeft == PANEL_LEFT && sally::qt::pluginfs::PanelRight == PANEL_RIGHT &&
                  sally::qt::pluginfs::EventOpened == FSE_OPENED && sally::qt::pluginfs::EventActivateRefresh == FSE_ACTIVATEREFRESH &&
                  sally::qt::pluginfs::EventPathChanged == FSE_PATHCHANGED &&
                  sally::qt::pluginfs::TryCloseChangePath == FSTRYCLOSE_CHANGEPATH &&
                  sally::qt::pluginfs::TryCloseUnload == FSTRYCLOSE_UNLOADCLOSEFS,
              "the panel, event and close codes are the SDK's");

namespace sally::qt
{
sally::viewer::ConfigViewerValues& QtViewerConfiguration();
std::array<SalRgb, 4> QtViewerColors(const sally::viewer::ConfigViewerValues& config, const QtControlColors& theme);
std::optional<std::uint32_t>& QtPluginCurrentColor(int salcol)
{
    static std::array<std::optional<std::uint32_t>, 64> colors;
    static std::optional<std::uint32_t> none;
    if (salcol < 0 || salcol >= static_cast<int>(colors.size()))
    {
        none.reset();
        return none;
    }
    return colors[static_cast<size_t>(salcol)];
}
namespace
{
using plugins::PluginMenuItem;
using plugins::PluginMenuItemType;

constexpr int PluginReqVer = 103;

std::wstring FormatFields(std::wstring format, const std::vector<std::wstring>& fields)
{
    size_t at = 0;
    for (const std::wstring& field : fields)
    {
        at = format.find(L"%s", at);
        if (at == std::wstring::npos)
            break;
        format.replace(at, 2, field);
        at += field.size();
    }
    return format;
}

std::wstring SystemErrorText(DWORD error)
{
    wchar_t* buffer = nullptr;
    const DWORD length = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                                        nullptr, error, 0, reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
    std::wstring text = length != 0 && buffer != nullptr ? std::wstring(buffer, length) : std::wstring();
    if (buffer != nullptr)
        LocalFree(buffer);
    while (!text.empty() && (text.back() == L'\n' || text.back() == L'\r'))
        text.pop_back();
    return text;
}

#ifdef _WIN32
constexpr wchar_t PathSeparator = L'\\';
#else
constexpr wchar_t PathSeparator = L'/';
#endif

std::wstring ShownPluginPath(const wchar_t* path)
{
    std::wstring shown = path != nullptr ? path : L"";
    if (PathSeparator != L'\\')
        for (wchar_t& c : shown)
            if (c == L'\\')
                c = PathSeparator;
    return shown;
}

bool AbsolutePluginPath(const std::wstring& dll)
{
#ifdef _WIN32
    return dll.size() > 1 && (dll[1] == L':' || (dll[0] == L'\\' && dll[1] == L'\\'));
#else
    return !dll.empty() && dll[0] == L'/';
#endif
}

bool CloseHandleIfValid(HANDLE h)
{
    if (h == INVALID_HANDLE_VALUE)
        return false;
    CloseHandle(h);
    return true;
}

void RemoveTree(const std::wstring& dir)
{
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW((dir + L"\\*").c_str(), &data);
    if (find != INVALID_HANDLE_VALUE)
    {
        do
        {
            const std::wstring name = data.cFileName;
            if (name == L"." || name == L"..")
                continue;
            const std::wstring full = dir + L"\\" + name;
            if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
                RemoveTree(full);
            else
            {
                SetFileAttributesW(full.c_str(), FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(full.c_str());
            }
        } while (FindNextFileW(find, &data));
        FindClose(find);
    }
    RemoveDirectoryW(dir.c_str());
}

class HostDebug final : public CSalamanderDebugDefaults
{
public:
    unsigned WINAPI CallWithCallStack(unsigned(WINAPI* threadBody)(void*), void* param) override
    {
        return threadBody != nullptr ? threadBody(param) : 0;
    }
};

class HostMaskGroup final : public CSalamanderMaskGroup
{
public:
    void WINAPI SetMasksString(const wchar_t* masks, BOOL extendedMode) override
    {
        masks_ = masks != nullptr ? masks : L"";
        extended_ = extendedMode != FALSE;
        prepared_ = false;
    }
    BOOL WINAPI GetMasksString(CSalamanderStringBuffer* masks) override
    {
        return masks != nullptr && sally::plugin_abi::WriteStringBuffer(*masks, masks_) ? TRUE : FALSE;
    }
    BOOL WINAPI GetExtendedMode() override { return extended_ ? TRUE : FALSE; }
    BOOL WINAPI PrepareMasks(int& errorPos) override
    {
        group_ = MaskGroup();
        prepared_ = group_.Prepare(masks_, extended_, errorPos);
        return prepared_ ? TRUE : FALSE;
    }
    BOOL WINAPI AgreeMasks(const wchar_t* fileName, const wchar_t* fileExt) override
    {
        return prepared_ && fileName != nullptr && group_.Agree(fileName, fileExt, QtPlatformMaskFolds()) ? TRUE : FALSE;
    }

private:
    std::wstring masks_;
    bool extended_ = false;
    bool prepared_ = false;
    MaskGroup group_;
};

class OwnedDirectory final : public CSalamanderDirectoryAbstract
{
public:
    ~OwnedDirectory() { Release(); }
    void WINAPI Clear(CPluginDataInterfaceAbstract* pluginData) override
    {
        ReleasePluginData(pluginData);
        Release();
    }
    void WINAPI SetValidData(DWORD) override {}
    void WINAPI SetFlags(DWORD flags) override { caseSensitive_ = (flags & SALDIRFLAG_CASESENSITIVE) != 0; }
    BOOL WINAPI AddFile(const wchar_t* path, CFileData& file, CPluginDataInterfaceAbstract*) override
    {
        OwnedDirectory* folder = file.Name != nullptr ? Folder(path) : nullptr;
        if (folder == nullptr)
            return FALSE;
        folder->files_.push_back(file);
        return TRUE;
    }
    BOOL WINAPI AddDir(const wchar_t* path, CFileData& dir, CPluginDataInterfaceAbstract*) override
    {
        OwnedDirectory* folder = dir.Name != nullptr ? Folder(path) : nullptr;
        if (folder == nullptr || dir.Name[0] == 0)
            return FALSE;
        if (OwnedDirectory* existing = folder->Child(dir.Name))
        {
            CFileData& old = folder->dirs_[existing->index_];
            FreeNames(old);
            old = dir;
            return TRUE;
        }
        folder->Adopt(dir);
        return TRUE;
    }
    int WINAPI GetFilesCount() const override { return static_cast<int>(files_.size()); }
    int WINAPI GetDirsCount() const override { return static_cast<int>(dirs_.size()); }
    CFileData const* WINAPI GetFile(int index) const override
    {
        return index >= 0 && index < GetFilesCount() ? &files_[static_cast<size_t>(index)] : nullptr;
    }
    CFileData const* WINAPI GetDir(int index) const override
    {
        return index >= 0 && index < GetDirsCount() ? &dirs_[static_cast<size_t>(index)] : nullptr;
    }
    CSalamanderDirectoryAbstract const* WINAPI GetSalDir(int index) const override
    {
        return index >= 0 && index < GetDirsCount() ? subdirs_[static_cast<size_t>(index)].get() : nullptr;
    }
    void WINAPI SetApproximateCount(int, int) override {}

private:
    static void FreeNames(CFileData& data)
    {
        std::free(data.Name);
        std::free(data.DosName);
        data.Name = data.DosName = nullptr;
    }
    void ReleasePluginData(CPluginDataInterfaceAbstract* pluginData)
    {
        if (pluginData == nullptr)
            return;
        if (pluginData->CallReleaseForFiles())
            for (CFileData& f : files_)
                pluginData->ReleasePluginData(f, FALSE);
        if (pluginData->CallReleaseForDirs())
            for (CFileData& d : dirs_)
                pluginData->ReleasePluginData(d, TRUE);
        for (auto& sub : subdirs_)
            sub->ReleasePluginData(pluginData);
    }
    void Release()
    {
        for (CFileData& f : files_)
            FreeNames(f);
        for (CFileData& d : dirs_)
            FreeNames(d);
        files_.clear();
        dirs_.clear();
        subdirs_.clear();
    }
    OwnedDirectory* Child(const std::wstring& name)
    {
        for (auto& sub : subdirs_)
        {
            const wchar_t* have = dirs_[sub->index_].Name;
            if (have != nullptr && (caseSensitive_ ? name == have : QtPlatformMaskFolds().compareNoCase(name.c_str(), have) == 0))
                return sub.get();
        }
        return nullptr;
    }
    OwnedDirectory* Adopt(const CFileData& data)
    {
        auto sub = std::make_unique<OwnedDirectory>();
        sub->caseSensitive_ = caseSensitive_;
        sub->index_ = dirs_.size();
        dirs_.push_back(data);
        subdirs_.push_back(std::move(sub));
        return subdirs_.back().get();
    }
    OwnedDirectory* Folder(const wchar_t* path)
    {
        OwnedDirectory* at = this;
        for (const std::wstring& part : archives::ArchivePathParts(path != nullptr ? path : L""))
        {
            OwnedDirectory* next = at->Child(part);
            if (next == nullptr)
            {
                CFileData made{};
                const size_t bytes = (part.size() + 1) * sizeof(wchar_t);
                made.Name = static_cast<wchar_t*>(std::malloc(bytes));
                if (made.Name == nullptr)
                    return nullptr;
                std::memcpy(made.Name, part.c_str(), bytes);
                made.NameLen = static_cast<DWORD>(part.size());
                made.Ext = made.Name + made.NameLen;
                made.Attr = FILE_ATTRIBUTE_DIRECTORY;
                next = at->Adopt(made);
            }
            at = next;
        }
        return at;
    }

    std::vector<CFileData> files_, dirs_;
    std::vector<std::unique_ptr<OwnedDirectory>> subdirs_;
    size_t index_ = 0;
    bool caseSensitive_ = false;
};

class HostPasswordManager final : public CSalamanderPasswordManagerAbstract
{
public:
    explicit HostPasswordManager(const QtPluginHostServices& services) : services_(services) {}

    BOOL WINAPI IsUsingMasterPassword() override
    {
        return services_.passwords != nullptr && services_.passwords->IsUsingMasterPassword() ? TRUE : FALSE;
    }
    BOOL WINAPI IsMasterPasswordSet() override
    {
        return services_.passwords != nullptr && services_.passwords->IsMasterPasswordSet() ? TRUE : FALSE;
    }
    BOOL WINAPI AskForMasterPassword(HWND) override
    {
        if (!IsUsingMasterPassword() || !services_.askMasterPassword)
            return FALSE;
        return services_.askMasterPassword() ? TRUE : FALSE;
    }
    BOOL WINAPI EncryptPassword(const wchar_t* plainPassword, BYTE** encryptedPassword, int* encryptedPasswordSize,
                                BOOL encrypt) override
    {
        if (encryptedPassword != nullptr)
            *encryptedPassword = nullptr;
        if (encryptedPasswordSize != nullptr)
            *encryptedPasswordSize = 0;
        if (services_.passwords == nullptr || plainPassword == nullptr || encryptedPassword == nullptr ||
            encryptedPasswordSize == nullptr || services_.passwords->Damaged())
            return FALSE;
        const QByteArray utf8 = QString::fromWCharArray(plainPassword).toUtf8();
        const std::string plain(utf8.constData(), static_cast<size_t>(utf8.size()));
        auto* session = Session();
        auto stored = session != nullptr
                          ? session->Encrypt(plain, encrypt != FALSE)
                          : sally::passwords::EncryptPassword(plain, services_.passwords->MasterKey(), encrypt != FALSE, Random());
        if (!stored)
            return FALSE;
        auto* out = static_cast<BYTE*>(std::malloc(stored->size()));
        if (out == nullptr)
            return FALSE;
        std::memcpy(out, stored->data(), stored->size());
        *encryptedPassword = out;
        *encryptedPasswordSize = static_cast<int>(stored->size());
        return TRUE;
    }
    BOOL WINAPI DecryptPassword(const BYTE* encryptedPassword, int encryptedPasswordSize,
                                CSalamanderStringBuffer* plainPassword) override
    {
        if (services_.passwords == nullptr || encryptedPassword == nullptr || encryptedPasswordSize <= 0 ||
            services_.passwords->Damaged())
            return FALSE;
        const std::vector<std::uint8_t> stored(encryptedPassword, encryptedPassword + encryptedPasswordSize);
        auto* session = Session();
        auto plain = session != nullptr ? session->Decrypt(stored)
                                        : sally::passwords::DecryptPassword(stored, services_.passwords->MasterKey());
        if (!plain)
            return FALSE;
        const std::wstring text = QString::fromUtf8(plain->data(), static_cast<int>(plain->size())).toStdWString();
        sally::passwords::detail::Wipe(plain->data(), plain->size());
        return plainPassword == nullptr || sally::plugin_abi::WriteStringBuffer(*plainPassword, text) ? TRUE : FALSE;
    }
    BOOL WINAPI IsPasswordEncrypted(const BYTE* encryptedPassword, int encryptedPasswordSize) override
    {
        if (encryptedPassword == nullptr || encryptedPasswordSize <= 0)
            return FALSE;
        const std::vector<std::uint8_t> stored(encryptedPassword, encryptedPassword + encryptedPasswordSize);
        auto* session = Session();
        return (session != nullptr ? session->IsEncrypted(stored) : sally::passwords::IsEncrypted(stored)) ? TRUE : FALSE;
    }

private:
    sally::security::CredentialSession* Session() const { return services_.credentials ? services_.credentials() : nullptr; }
    static sally::passwords::RandomByte Random()
    {
        return [] {
            static std::random_device device;
            return static_cast<std::uint8_t>(device() & 0xFF);
        };
    }

    const QtPluginHostServices& services_;
};

class HostMD5 final : public CSalamanderMD5
{
public:
    void WINAPI Init() override { hash_.reset(); }
    void WINAPI Update(const void* input, DWORD length) override
    {
        hash_.addData(QByteArrayView(static_cast<const char*>(input), static_cast<qsizetype>(length)));
    }
    void WINAPI Finalize() override { digest_ = hash_.result(); }
    void WINAPI GetDigest(void* dest) override
    {
        if (dest != nullptr && digest_.size() == 16)
            std::memcpy(dest, digest_.constData(), 16);
    }

private:
    QCryptographicHash hash_{QCryptographicHash::Md5};
    QByteArray digest_;
};

bool AskFreeSpace(const QtPluginHostServices& services, const wchar_t* folder, std::uint64_t size, const std::function<bool(const std::wstring&)>& ask)
{
    ULARGE_INTEGER available{}, all{};
    if (folder == nullptr || !GetDiskFreeSpaceExW(folder, &available, &all, nullptr) || available.QuadPart >= size || !services.text ||
        !services.salMessageBox)
        return true;
    std::wstring text = services.text(IDS_NOTENOUGHSPACE);
    for (const std::uint64_t value : {size, static_cast<std::uint64_t>(available.QuadPart)})
        if (const size_t at = text.find(L"%s"); at != std::wstring::npos)
            text.replace(at, 2, PaneGroupedNumber(value, QtPlatformCellFormats(L"", L"", {}).thousands));
    return ask(text);
}

class PluginSettings
{
public:
    static QtPluginConfiguration Now(const QtPluginHostServices& services)
    {
        static PluginSettings kept;
        const QCoreApplication* app = QCoreApplication::instance();
        if (services.configuration && (app == nullptr || QThread::currentThread() == app->thread()))
        {
            QtPluginConfiguration now = services.configuration();
            const std::lock_guard<std::mutex> lock(kept.guard_);
            kept.value_ = now;
            return now;
        }
        const std::lock_guard<std::mutex> lock(kept.guard_);
        return kept.value_;
    }

private:
    std::mutex guard_;
    QtPluginConfiguration value_;
};

struct IdleState
{
    static inline std::atomic<bool> idle{false};
    static inline std::atomic<DWORD> since{0};
    static inline std::atomic<bool> beforeWake{false};
    static inline std::atomic<bool> waited{false};
};

class HostGeneral final : public CSalamanderGeneralDefaults
{
public:
    BOOL WINAPI GetThemeInfo(CSalamanderThemeInfo* info) override
    {
        if (info == nullptr || info->Size < sizeof(*info) || !services_.themeInfo)
            return FALSE;
        int mode = SALTHEME_MODE_UNKNOWN;
        bool dark = false;
        if (!OnUiThread([&] { return services_.themeInfo(mode, dark); }))
            return FALSE;
        info->ThemeMode = mode;
        info->UseDarkColors = dark ? TRUE : FALSE;
        return TRUE;
    }
    void WINAPI RecognizeFileType(HWND, const char* pattern, int patternLen, BOOL forceText, BOOL* isText,
                                  CSalamanderStringBuffer* codePage) override
    {
        if (isText != nullptr)
            *isText = forceText || sally::viewer::RecognizeText(reinterpret_cast<const std::uint8_t*>(pattern),
                                                                 patternLen > 0 ? static_cast<std::size_t>(patternLen) : 0)
                          ? TRUE
                          : FALSE;
        if (codePage != nullptr)
            sally::plugin_abi::WriteStringBuffer(*codePage, std::wstring());
    }

    DWORD WINAPI GetMouseWheelScrollLines() override
    {
        const int lines = QGuiApplication::styleHints() != nullptr ? QGuiApplication::styleHints()->wheelScrollLines() : 3;
        return static_cast<DWORD>(lines > 0 ? lines : 3);
    }
    DWORD WINAPI GetMouseWheelScrollChars() override { return 3; }
    BOOL WINAPI CopyTextToClipboard(const wchar_t* text, int textLen, BOOL, HWND) override
    {
        if (text == nullptr)
            return FALSE;
        const QString value = textLen < 0 ? QString::fromWCharArray(text) : QString::fromWCharArray(text, textLen);
        auto put = [&]() {
            if (QClipboard* clipboard = QGuiApplication::clipboard(); clipboard != nullptr)
                clipboard->setText(value);
        };
        if (QCoreApplication::instance() != nullptr && QThread::currentThread() != QCoreApplication::instance()->thread())
            QMetaObject::invokeMethod(QCoreApplication::instance(), put, Qt::BlockingQueuedConnection);
        else
            put();
        return TRUE;
    }
    BOOL WINAPI IsTheSamePath(const wchar_t* path1, const wchar_t* path2) override
    {
        if (path1 == nullptr || path2 == nullptr)
            return FALSE;
#ifdef _WIN32
        const bool caseless = true;
#else
        const bool caseless = false;
#endif
        return ::ConfigDrivesSamePath(path1, path2, caseless) ? TRUE : FALSE;
    }
    CSalamanderMD5* WINAPI AllocSalamanderMD5() override { return new HostMD5(); }
    void WINAPI FreeSalamanderMD5(CSalamanderMD5* md5) override { delete static_cast<HostMD5*>(md5); }
    COLORREF WINAPI GetCurrentColor(int color) override
    {
        auto ref = [](const SalRgb& c) { return static_cast<COLORREF>(c.R | (c.G << 8) | (c.B << 16)); };
        const QtControlColors& theme = QtControls().Colors();
        switch (color)
        {
        case SALCOL_VIEWER_FG_NORMAL:
        case SALCOL_VIEWER_BK_NORMAL:
        case SALCOL_VIEWER_FG_SELECTED:
        case SALCOL_VIEWER_BK_SELECTED:
            return ref(QtViewerColors(QtViewerConfiguration(), theme)[static_cast<size_t>(color - SALCOL_VIEWER_FG_NORMAL)]);
        case SALCOL_ITEM_FG_NORMAL: return ref(theme.windowText);
        case SALCOL_ITEM_BK_NORMAL: return ref(theme.window);
        default:
            if (const std::optional<std::uint32_t>& set = QtPluginCurrentColor(color); set)
                return static_cast<COLORREF>(*set);
            return COLORREF{};
        }
    }

    explicit HostGeneral(const QtPluginHostServices& services) : services_(services), passwordManager_(services) {}
    std::function<bool(bool)> setLoadOnStart;
    std::function<const std::vector<std::wstring>&()> fsNames;
    std::function<QtPluginRecord&()> menuOwner;
    void WINAPI CallLoadOrSaveConfiguration(BOOL load, FSalLoadOrSaveConfiguration callback, void* param) override;
    std::function<void(int id, bool idle)> postMenuCommand;
    void WINAPI PostMenuExtCommand(int id, BOOL waitForSalIdle) override
    {
        if (postMenuCommand)
            postMenuCommand(id, waitForSalIdle != FALSE);
    }
    bool entering = false;
    bool installing = false;

    BOOL WINAPI GetChangeDriveMenuItemVisibility() override
    {
        return QThread::currentThread() == QCoreApplication::instance()->thread() && menuOwner && menuOwner().showInDrive;
    }
    void WINAPI SetChangeDriveMenuItemVisibility(BOOL visible) override
    {
        if (QThread::currentThread() == QCoreApplication::instance()->thread() && installing && menuOwner)
            menuOwner().showInDrive = visible != FALSE;
    }
    void WINAPI SetPluginIsNethood() override
    {
        if (QThread::currentThread() == QCoreApplication::instance()->thread() && entering && menuOwner)
            menuOwner().isNethood = true;
    }
    std::function<bool(const std::wstring& name)> handlesArchive;
    std::function<bool(const std::wstring& fsName)> anyPluginFs;
    std::function<bool(const std::wstring& name)> anyArchive;

    BOOL WINAPI SalParsePath(HWND, CSalamanderStringBuffer* path, int& type, BOOL& isDir, DWORD& secondPartOffset,
                             const wchar_t* errorTitle, CSalamanderStringBuffer* nextFocus, BOOL curPathIsDiskOrArchive,
                             const wchar_t* curPath, const wchar_t* curArchivePath, int* error) override
    {
        const auto refuse = [&]() {
            type = -1;
            isDir = FALSE;
            secondPartOffset = SAL_STRING_BUFFER_NPOS;
            if (error != nullptr)
                *error = SPP_WINDOWSPATHERROR;
            return FALSE;
        };
        std::wstring staged;
        if (path == nullptr || path == nextFocus || !sally::plugin_abi::ReadStringBuffer(*path, staged))
            return refuse();
        const std::wstring title = errorTitle != nullptr ? errorTitle : L"";
        const std::wstring current = curPath != nullptr ? curPath : L"";
        const std::wstring archive = curArchivePath != nullptr ? curArchivePath : L"";

        const PathFlavor flavor = NativePathFlavor();
        TypedPathServices s;
        s.fullName = [flavor](std::wstring& name, const wchar_t* curDir, std::wstring* focus, bool allowRel) {
            return PathFullName(flavor, name, curDir, focus, nullptr, allowRel, {});
        };
        s.rootPath = [flavor](const std::wstring& name) { return PathRootTarget(flavor, name); };
        s.files = &QtPlatformFileSystem();
        s.lastError = [] { return static_cast<unsigned long>(GetLastError()); };
        s.pluginFsPath = [](const std::wstring& name, std::wstring& fsName, size_t& userPart) {
            if (!ChangeDirIsPluginPath(name, &fsName))
                return false;
            userPart = name.find(L':') + 1;
            return true;
        };
        s.isPluginFs = [this](const std::wstring& fsName) { return anyPluginFs && anyPluginFs(fsName); };
        s.sameRoot = [flavor](const std::wstring& root, const std::wstring& cur) {
            return PathsHaveTheSameRoot(flavor, root.c_str(), cur.c_str());
        };
        s.isArchive = [this](const std::wstring& name) { return anyArchive && anyArchive(name); };

        std::wstring focus;
        const TypedPathResult r = ParseTypedPath(staged, nextFocus != nullptr ? &focus : nullptr, curPathIsDiskOrArchive != FALSE,
                                                 curPath != nullptr ? current.c_str() : nullptr,
                                                 curArchivePath != nullptr ? archive.c_str() : nullptr, s);
        if (!r.ok && r.say && services_.messageBox)
        {
            const std::wstring what = r.textId != 0 && services_.text ? services_.text(r.textId) : SystemErrorText(r.systemError);
            std::wstring message = services_.text ? services_.text(IDS_PATHERRORFORMAT) : std::wstring(L"%s: %s");
            size_t from = 0;
            for (const std::wstring* part : std::initializer_list<const std::wstring*>{&staged, &what})
            {
                const size_t at = message.find(L"%s", from);
                if (at == std::wstring::npos)
                    break;
                message.replace(at, 2, *part);
                from = at + part->size();
            }
            services_.messageBox(message, title, MSGBOX_ERROR);
        }
        if (r.ok && r.secondPart == std::wstring::npos)
            return refuse();
        if (staged.size() >= (std::numeric_limits<DWORD>::max)() || focus.size() >= (std::numeric_limits<DWORD>::max)() ||
            !sally::plugin_abi::ReserveStringBuffer(*path, static_cast<DWORD>(staged.size() + 1)) ||
            (nextFocus != nullptr && !sally::plugin_abi::ReserveStringBuffer(*nextFocus, static_cast<DWORD>(focus.size() + 1))))
            return refuse();
        if (nextFocus != nullptr)
            sally::plugin_abi::WriteStringBuffer(*nextFocus, focus);
        sally::plugin_abi::WriteStringBuffer(*path, staged);
        type = r.type;
        isDir = r.isDir ? TRUE : FALSE;
        secondPartOffset = r.ok ? static_cast<DWORD>(r.secondPart) : SAL_STRING_BUFFER_NPOS;
        if (error != nullptr)
            *error = r.error;
        return r.ok ? TRUE : FALSE;
    }

    BOOL WINAPI GetMenuItemHotKey(int id, WORD* hotKey, CSalamanderStringBuffer* hotKeyText) override
    {
        std::uint32_t key = 0;
        if (!menuOwner || !PluginMenuItemHotKey(menuOwner().menu, id, key))
            return FALSE;
        if (services_.pluginKey && menuOwner().loaded)
            key = services_.pluginKey(menuOwner().dll, id);
        if (hotKey != nullptr)
            *hotKey = static_cast<WORD>(key);
        if (hotKeyText != nullptr &&
            (!sally::plugin_abi::IsValidStringBuffer(*hotKeyText) ||
             !sally::plugin_abi::WriteStringBuffer(*hotKeyText, QtPluginHost::HotKeyText(key))))
            return FALSE;
        return TRUE;
    }
    std::uint32_t firstMark = 0;
    int markCount = 0;
    std::set<const void*> dataInterfaces;

    BOOL WINAPI SalPathAddBackslash(CSalamanderStringBuffer* path) override
    {
        std::wstring value;
        if (path == nullptr || !sally::plugin_abi::ReadStringBuffer(*path, value))
            return FALSE;
        const wchar_t separator = ::PathSeparator(NativePathFlavor());
        if (!value.empty() && value.back() != separator)
            value += separator;
        return sally::plugin_abi::WriteStringBuffer(*path, value) ? TRUE : FALSE;
    }
    BOOL WINAPI SalPathAppend(CSalamanderStringBuffer* path, const wchar_t* name) override
    {
        std::wstring value;
        if (path == nullptr || name == nullptr || !sally::plugin_abi::ReadStringBuffer(*path, value))
            return FALSE;
        const wchar_t separator = ::PathSeparator(NativePathFlavor());
        while (*name == separator)
            ++name;
        if (!value.empty() && value.back() != separator && *name != 0)
            value += separator;
        value += name;
        return sally::plugin_abi::WriteStringBuffer(*path, value) ? TRUE : FALSE;
    }

    BOOL WINAPI PrintDiskSize(const CQuadWord& size, int mode, CSalamanderStringBuffer* text) override
    {
        if (text == nullptr || !services_.diskSize)
            return FALSE;
        const std::wstring value = services_.diskSize(size.Value, mode);
        return !value.empty() && sally::plugin_abi::WriteStringBuffer(*text, value) ? TRUE : FALSE;
    }

    BOOL WINAPI ExpandPluralString(const wchar_t* format, int parametersCount, const CQuadWord* parametersArray,
                                   CSalamanderStringBuffer* text) override
    {
        return text != nullptr && format != nullptr &&
                       sally::plugin_abi::WriteStringBuffer(*text, ExpandPluralStringOwnedW(format, parametersCount, parametersArray))
                   ? TRUE
                   : FALSE;
    }

    BOOL WINAPI IsArchiveHandledByThisPlugin(const wchar_t* name) override
    {
        return name != nullptr && handlesArchive && handlesArchive(name) ? TRUE : FALSE;
    }

    BOOL WINAPI GetPluginFSName(CSalamanderStringBuffer* name, int fsNameIndex) override
    {
        if (name == nullptr || !fsNames)
            return FALSE;
        const std::vector<std::wstring>& names = fsNames();
        if (fsNameIndex < 0 || fsNameIndex >= static_cast<int>(names.size()))
            return FALSE;
        return sally::plugin_abi::WriteStringBuffer(*name, names[static_cast<size_t>(fsNameIndex)]) ? TRUE : FALSE;
    }
    BOOL WINAPI GetPanelPath(int panel, CSalamanderStringBuffer* path, int* type, DWORD* archiveOrFSOffset, BOOL) override
    {
        QtPluginPanelState state;
        if (!services_.panelState || !services_.panelState(panel, state))
            return FALSE;
        if (type != nullptr)
            *type = state.pluginFs ? PATH_TYPE_FS : state.archiveOffset == std::wstring::npos ? PATH_TYPE_WINDOWS : PATH_TYPE_ARCHIVE;
        if (archiveOrFSOffset != nullptr)
            *archiveOrFSOffset = state.archiveOffset == std::wstring::npos ? static_cast<DWORD>(-1)
                                                                            : static_cast<DWORD>(state.archiveOffset);
        return path == nullptr || sally::plugin_abi::WriteStringBuffer(*path, state.path) ? TRUE : FALSE;
    }
    int WINAPI GetSourcePanel() override
    {
        QtPluginPanelState state;
        if (!services_.panelState || !services_.panelState(PANEL_SOURCE, state))
            return PANEL_LEFT;
        return state.left ? PANEL_LEFT : PANEL_RIGHT;
    }
    const CFileData* WINAPI GetPanelFocusedItem(int panel, BOOL* isDir) override
    {
        if (!Snapshot(panel))
            return nullptr;
        if (const QtPluginPanelState& state = panels_[Slot(panel)].state; state.focusedUpDir)
        {
            if (isDir != nullptr)
                *isDir = TRUE;
            if (state.pluginFs && ownRecords)
            {
                QtPluginPanelItem up;
                up.name = L"..";
                up.dir = true;
                const std::vector<CFileData*> own = ownRecords(panel, {up});
                if (!own.empty())
                    return own.front();
            }
            static wchar_t name[] = L"..";
            static CFileData item{};
            item.Name = name;
            item.NameLen = 2;
            item.Ext = name + 2;
            item.Attr = FILE_ATTRIBUTE_DIRECTORY;
            item.IconOverlayIndex = ICONOVERLAYINDEX_NOTUSED;
            return &item;
        }
        if (panels_[Slot(panel)].state.focused < 0)
            return nullptr;
        return Item(panel, static_cast<size_t>(panels_[Slot(panel)].state.focused), isDir);
    }
    const CFileData* WINAPI GetPanelSelectedItem(int panel, int* index, BOOL* isDir) override
    {
        if (index == nullptr || *index < 0 || ((*index == 0 || !panels_[Slot(panel)].valid) && !Snapshot(panel)))
            return nullptr;
        const std::vector<QtPluginPanelItem>& items = panels_[Slot(panel)].state.items;
        for (size_t i = static_cast<size_t>(*index); i < items.size(); i++)
            if (items[i].selected)
            {
                *index = static_cast<int>(i + 1);
                return Item(panel, i, isDir);
            }
        *index = static_cast<int>(items.size());
        return nullptr;
    }
    BOOL WINAPI GetPanelSelection(int panel, int* selectedFiles, int* selectedDirs) override
    {
        if (selectedFiles != nullptr)
            *selectedFiles = 0;
        if (selectedDirs != nullptr)
            *selectedDirs = 0;
        if (!Snapshot(panel))
            return FALSE;
        const QtPluginPanelState& state = panels_[Slot(panel)].state;
        int files = 0;
        int dirs = 0;
        for (const QtPluginPanelItem& item : state.items)
            if (item.selected)
                (item.dir ? dirs : files)++;
        if (selectedFiles != nullptr)
            *selectedFiles = files;
        if (selectedDirs != nullptr)
            *selectedDirs = dirs;
        return !state.items.empty() && (state.focused >= 0 || files + dirs > 0) ? TRUE : FALSE;
    }
    const CFileData* WINAPI GetPanelItem(int panel, int* index, BOOL* isDir) override
    {
        if (index == nullptr || *index < 0 || ((*index == 0 || !panels_[Slot(panel)].valid) && !Snapshot(panel)))
            return nullptr;
        const std::vector<QtPluginPanelItem>& items = panels_[Slot(panel)].state.items;
        if (static_cast<size_t>(*index) >= items.size())
            return nullptr;
        const size_t i = static_cast<size_t>(*index);
        *index = static_cast<int>(i + 1);
        return Item(panel, i, isDir);
    }
    BOOL WINAPI ChangePanelPath(int panel, const wchar_t* path, int* failReason, int top, const wchar_t* focusName, BOOL) override
    {
        return PathChanged(panel, path, failReason, top, focusName, false);
    }
    BOOL WINAPI ChangePanelPathToDisk(int panel, const wchar_t* path, int* failReason, int top, const wchar_t* focusName) override
    {
        return PathChanged(panel, path, failReason, top, focusName, true);
    }
    BOOL WINAPI ChangePanelPathToArchive(int panel, const wchar_t* archive, const wchar_t* inner, int* failReason, int top, const wchar_t* focusName,
                                         BOOL) override
    {
        std::wstring path = archive != nullptr ? archive : L"";
        if (inner != nullptr && *inner != 0)
            path += *inner == PathSeparator ? std::wstring(inner) : PathSeparator + std::wstring(inner);
        return PathChanged(panel, path.c_str(), failReason, top, focusName, false);
    }
    void WINAPI SelectPanelItem(int panel, const CFileData* file, BOOL select) override
    {
        const int item = ItemOf(panel, file);
        if (item >= 0) {
            auto& snapshot = panels_[Slot(panel)];
            snapshot.state.items[static_cast<size_t>(item)].selected = select != FALSE;
            snapshot.data[static_cast<size_t>(item)].Selected = select ? 1 : 0;
            if (static_cast<size_t>(item) < snapshot.own.size()) snapshot.own[static_cast<size_t>(item)]->Selected = select ? 1 : 0;
            if (services_.selectItem) services_.selectItem(panel, item, select != FALSE);
        }
    }
    void WINAPI SelectAllPanelItems(int panel, BOOL select, BOOL) override
    {
        if (services_.selectItem)
            services_.selectItem(panel, -1, select != FALSE);
    }
    void WINAPI SetPanelFocusedItem(int panel, const CFileData* file, BOOL) override
    {
        if (const int item = ItemOf(panel, file); item >= 0 && services_.focusItem)
            services_.focusItem(panel, item);
    }
    CPluginDataInterfaceAbstract* WINAPI GetPanelPluginData(int panel) override
    {
        void* data = ownFsData ? ownFsData(panel) : nullptr;
        if (data == nullptr && services_.panelPluginData)
            data = services_.panelPluginData(panel);
        return data != nullptr && dataInterfaces.count(data) != 0 ? static_cast<CPluginDataInterfaceAbstract*>(data) : nullptr;
    }
    void WINAPI OpenNetworkContextMenu(HWND, int panel, BOOL forItems, int menuX, int menuY, const wchar_t* netPath,
                                       wchar_t* newlyMappedDrive) override
    {
        if (newlyMappedDrive != nullptr)
            *newlyMappedDrive = 0;
        if (netPath == nullptr || netPath[0] != L'\\' || netPath[1] != L'\\' || wcschr(netPath + 2, L'\\') != nullptr || !services_.networkMenu)
            return;
        const wchar_t drive = services_.networkMenu(panel, forItems != FALSE, menuX, menuY, netPath);
        if (newlyMappedDrive != nullptr)
            *newlyMappedDrive = drive;
    }
#ifdef _WIN32
    void WINAPI SetPluginIconOverlays(int iconOverlaysCount, HICON* iconOverlays) override
    {
        firstMark = 0;
        markCount = 0;
        if (iconOverlays == nullptr || iconOverlaysCount <= 0)
            return;
        constexpr int sizes[3] = {16, 32, 48};
        std::vector<QtProviderMark> marks(static_cast<size_t>(iconOverlaysCount));
        bool good = iconOverlaysCount <= ICONOVERLAYINDEX_NOTUSED;
        for (int i = 0; i < 3 * iconOverlaysCount; i++)
        {
            good = iconOverlays[i] != nullptr && good &&
                   QtReadPluginIcon(reinterpret_cast<std::uintptr_t>(iconOverlays[i]), sizes[i % 3], marks[static_cast<size_t>(i / 3)].images[i % 3]);
            if (iconOverlays[i] != nullptr)
                DestroyIcon(iconOverlays[i]);
        }
        if (!good)
            return;
        for (QtProviderMark& mark : marks)
        {
            const std::uint32_t number = QtAddProviderMark(std::move(mark));
            if (markCount++ == 0)
                firstMark = number;
        }
    }
#endif
    void WINAPI RemoveCurrentPathFromHistory(int panel) override
    {
        if (services_.forgetPath)
            services_.forgetPath(panel);
    }
    void WINAPI SkipOneActivateRefresh() override
    {
        if (services_.skipActivateRefresh)
            services_.skipActivateRefresh();
    }
    void WINAPI PostRefreshPanelPath(int panel, BOOL) override
    {
        if (services_.refreshPanelPath)
            services_.refreshPanelPath(panel);
    }
    CPluginFSInterfaceAbstract* WINAPI GetPanelPluginFS(int panel) override
    {
        return services_.panelPluginFS ? reinterpret_cast<CPluginFSInterfaceAbstract*>(services_.panelPluginFS(panel)) : nullptr;
    }
    BOOL WINAPI ChangePanelPathToPluginFS(int panel, const wchar_t* fsName, const wchar_t* fsUserPart, int* failReason,
                                          int, const wchar_t* suggestedFocusName, BOOL, BOOL) override
    {
        const bool ok = fsName != nullptr && services_.changePanelPathToPluginFS &&
                        services_.changePanelPathToPluginFS(panel, fsName, fsUserPart != nullptr ? fsUserPart : L"",
                                                            suggestedFocusName != nullptr ? suggestedFocusName : L"");
        if (failReason != nullptr)
            *failReason = ok ? CHPPFR_SUCCESS : CHPPFR_INVALIDPATH;
        return ok ? TRUE : FALSE;
    }
    BOOL WINAPI ChangePanelPathToRescuePathOrFixedDrive(int panel, int* failReason) override
    {
        const bool ok = services_.changePanelPathToRescuePath && services_.changePanelPathToRescuePath(panel);
        if (failReason != nullptr)
            *failReason = ok ? CHPPFR_SUCCESS : CHPPFR_INVALIDPATH;
        return ok ? TRUE : FALSE;
    }

    BOOL WINAPI SetFlagLoadOnSalamanderStart(BOOL start) override
    {
        return setLoadOnStart ? setLoadOnStart(start != FALSE) : FALSE;
    }

    int WINAPI ShowMessageBox(const wchar_t* text, const wchar_t* title, int type) override
    {
        if (!services_.messageBox)
            return IDCANCEL;
        return OnUiThread([&] { return services_.messageBox(text != nullptr ? text : L"", title != nullptr ? title : L"", type); });
    }
    BOOL WINAPI ViewFileInPluginViewer(const wchar_t* pluginSPL, CSalamanderPluginViewerData* pluginData, BOOL,
                                       const wchar_t*, const wchar_t*, int& error) override
    {
        error = 0;
        if (pluginSPL != nullptr || pluginData == nullptr || !services_.openViewer)
            return FALSE;
        const auto* data = reinterpret_cast<const CSalamanderPluginInternalViewerData*>(pluginData);
        if (data->Size < static_cast<int>(sizeof(CSalamanderPluginInternalViewerData)) || data->FileName == nullptr)
            return FALSE;
        const std::wstring caption = data->WholeCaption && data->Caption != nullptr ? data->Caption : L"";
        return services_.openViewer(data->FileName, caption) ? TRUE : FALSE;
    }
    HWND WINAPI GetMsgBoxParent() override { return Parent(); }
    HWND WINAPI GetMainWindowHWND() override { return Parent(); }
    void WINAPI MultiMonGetClipRectByRect(const RECT* rect, RECT* workClipRect, RECT* monitorClipRect) override
    {
        QRect work(0, 0, 1024, 768), all = work;
        const QPoint center = rect != nullptr ? QPoint((rect->left + rect->right) / 2, (rect->top + rect->bottom) / 2) : QPoint();
        auto ask = [&]() {
            QScreen* screen = rect != nullptr ? QGuiApplication::screenAt(center) : nullptr;
            if (screen == nullptr)
                screen = QGuiApplication::primaryScreen();
            if (screen != nullptr)
                work = screen->availableGeometry(), all = screen->geometry();
        };
        if (QCoreApplication::instance() != nullptr && QThread::currentThread() != QCoreApplication::instance()->thread())
            QMetaObject::invokeMethod(QCoreApplication::instance(), ask, Qt::BlockingQueuedConnection);
        else
            ask();
        if (workClipRect != nullptr)
            *workClipRect = RECT{work.left(), work.top(), work.left() + work.width(), work.top() + work.height()};
        if (monitorClipRect != nullptr)
            *monitorClipRect = RECT{all.left(), all.top(), all.left() + all.width(), all.top() + all.height()};
    }
    void* WINAPI Alloc(int size) override { return std::malloc(size > 0 ? static_cast<size_t>(size) : 1); }
    void* WINAPI Realloc(void* ptr, int size) override { return std::realloc(ptr, size > 0 ? static_cast<size_t>(size) : 1); }
    void WINAPI Free(void* ptr) override { std::free(ptr); }
    wchar_t* WINAPI DupStr(const wchar_t* str) override
    {
        if (str == nullptr)
            return nullptr;
        const size_t length = std::wcslen(str) + 1;
        auto* copy = static_cast<wchar_t*>(std::malloc(length * sizeof(wchar_t)));
        if (copy != nullptr)
            std::memcpy(copy, str, length * sizeof(wchar_t));
        return copy;
    }

    int WINAPI SalMessageBox(HWND owner, LPCWSTR text, LPCWSTR caption, UINT type) override
    {
        if (!services_.salMessageBox)
            return IDCANCEL;
        return OnUiThread([&]
                          { return services_.salMessageBox(owner, text != nullptr ? text : L"", caption != nullptr ? caption : L"", type); });
    }
    int WINAPI SalMessageBoxEx(const MSGBOXEX_PARAMS* params) override
    {
        if (params == nullptr || !services_.salMessageBoxEx)
            return DIALOG_FAIL;
        std::wstring caption = params->Caption != nullptr ? params->Caption : L"";
        if (params->Caption == nullptr && services_.text)
            caption = services_.text(IDS_ERRORTITLE);
        bool checked = params->CheckBoxValue != nullptr && *params->CheckBoxValue != FALSE;
        const std::function<void()> help = [params] {
#ifdef _WIN32
            HELPINFO info{};
            info.cbSize = sizeof(info);
            info.iContextType = HELPINFO_WINDOW;
            info.dwContextId = params->ContextHelpId;
            GetCursorPos(&info.MousePos);
            if (params->HelpCallback != nullptr)
                params->HelpCallback(&info);
            else if (params->HParent != nullptr)
                SendMessageW(params->HParent, WM_HELP, 0, reinterpret_cast<LPARAM>(&info));
#endif
        };
        const int answer = OnUiThread([&]
                                      { return services_.salMessageBoxEx(params->HParent, params->Text != nullptr ? params->Text : L"", caption, params->Flags,
                                                                         params->CheckBoxText != nullptr ? params->CheckBoxText : L"", &checked,
                                                                         params->AliasBtnNames != nullptr ? params->AliasBtnNames : L"",
                                                                         params->URL != nullptr ? params->URL : L"",
                                                                         params->URLText != nullptr ? params->URLText : L"", help); });
        if (params->CheckBoxValue != nullptr)
            *params->CheckBoxValue = checked ? TRUE : FALSE;
        return answer;
    }
    int WINAPI DialogError(HWND, DWORD flags, const wchar_t* fileName, const wchar_t* error, const wchar_t* title) override
    {
        const DWORD buttons = flags & BUTTONS_MASK;
        if (services_.fileError && buttons <= BUTTONS_RETRYSKIPCANCEL)
        {
            const std::wstring caption = title != nullptr ? title : (services_.text ? services_.text(IDS_ERRORTITLE) : std::wstring());
            switch (services_.fileError(buttons, ShownPluginPath(fileName), error != nullptr ? error : L"", caption))
            {
            case IDOK: return DIALOG_OK;
            case IDRETRY: return DIALOG_RETRY;
            case 173: return DIALOG_SKIP;
            case 174: return DIALOG_SKIPALL;
            case IDCANCEL: return DIALOG_CANCEL;
            default: return DIALOG_FAIL;
            }
        }
        std::wstring text = fileName != nullptr ? fileName : L"";
        if (error != nullptr && error[0] != 0)
            text += (text.empty() ? L"" : L"\n") + std::wstring(error);
        const std::wstring caption = title != nullptr ? title : (services_.text ? services_.text(IDS_ERRORTITLE) : std::wstring());
        switch (flags & BUTTONS_MASK)
        {
        case BUTTONS_OK:
            SalMessageBox(nullptr, text.c_str(), caption.c_str(), MB_OK | MB_ICONEXCLAMATION);
            return DIALOG_OK;
        case BUTTONS_RETRYCANCEL:
        case BUTTONS_RETRYSKIPCANCEL:
            return SalMessageBox(nullptr, text.c_str(), caption.c_str(), MB_RETRYCANCEL | MB_ICONEXCLAMATION) == IDRETRY ? DIALOG_RETRY
                                                                                                                          : DIALOG_CANCEL;
        default:
            SalMessageBox(nullptr, text.c_str(), caption.c_str(), MB_OKCANCEL | MB_ICONEXCLAMATION);
            return DIALOG_CANCEL;
        }
    }
    int WINAPI DialogOverwrite(HWND, DWORD flags, const wchar_t* fileName1, const wchar_t* fileData1, const wchar_t* fileName2,
                               const wchar_t* fileData2) override
    {
        const DWORD buttons = flags & BUTTONS_MASK;
        if (buttons != BUTTONS_YESALLSKIPCANCEL && buttons != BUTTONS_YESNOCANCEL)
            return DIALOG_FAIL;
        if (services_.overwrite)
        {
            switch (services_.overwrite(ShownPluginPath(fileName1), fileData1 != nullptr ? fileData1 : L"",
                                        ShownPluginPath(fileName2), fileData2 != nullptr ? fileData2 : L"",
                                        buttons == BUTTONS_YESNOCANCEL))
            {
            case IDYES: return DIALOG_YES;
            case IDNO: return DIALOG_NO;
            case 185: return DIALOG_ALL;
            case 173: return DIALOG_SKIP;
            case 174: return DIALOG_SKIPALL;
            case IDCANCEL: return DIALOG_CANCEL;
            default: return DIALOG_FAIL;
            }
        }
        const std::wstring caption = services_.text ? services_.text(IDS_QUESTION) : std::wstring();
        const std::wstring text = std::wstring(fileName1 != nullptr ? fileName1 : L"") + L"\n" + (fileName2 != nullptr ? fileName2 : L"");
        const int answer = SalMessageBox(nullptr, text.c_str(), caption.c_str(), MB_YESNOCANCEL | MB_ICONQUESTION);
        if (answer == IDYES)
            return DIALOG_YES;
        if (answer == IDNO)
            return (flags & BUTTONS_MASK) == BUTTONS_YESNOCANCEL ? DIALOG_NO : DIALOG_SKIP;
        return DIALOG_CANCEL;
    }
    int WINAPI DialogQuestion(HWND, DWORD flags, const wchar_t* fileName, const wchar_t* question, const wchar_t* title) override
    {
        if (services_.question)
            switch (services_.question(flags & BUTTONS_MASK, ShownPluginPath(fileName), question != nullptr ? question : L"",
                                       title != nullptr ? title : L""))
            {
            case IDYES: return DIALOG_YES;
            case IDNO: return DIALOG_NO;
            case 185: return DIALOG_ALL;
            case 173: return DIALOG_SKIP;
            case 174: return DIALOG_SKIPALL;
            case IDCANCEL: return DIALOG_CANCEL;
            default: break;
            }
        const std::wstring text = std::wstring(fileName != nullptr ? fileName : L"") + L"\n" + (question != nullptr ? question : L"");
        const int answer = SalMessageBox(nullptr, text.c_str(), title != nullptr ? title : L"", MB_YESNOCANCEL | MB_ICONQUESTION);
        return answer == IDYES ? DIALOG_YES : answer == IDNO ? DIALOG_NO : DIALOG_CANCEL;
    }
    HWND WINAPI GetWndToFlash(HWND parent) override { return parent != nullptr ? parent : Parent(); }
    BOOL WINAPI SalGetFileSize(HANDLE file, CQuadWord& size, DWORD& err) override
    {
        LARGE_INTEGER value;
        if (file == nullptr || file == INVALID_HANDLE_VALUE || !GetFileSizeEx(file, &value))
        {
            err = file == nullptr || file == INVALID_HANDLE_VALUE ? ERROR_INVALID_HANDLE : GetLastError();
            return FALSE;
        }
        size.Set(value.LowPart, static_cast<DWORD>(value.HighPart));
        err = NO_ERROR;
        return TRUE;
    }
    DWORD WINAPI SalGetFileAttributes(const wchar_t* fileName) override
    {
        return fileName != nullptr ? GetFileAttributesW(fileName) : INVALID_FILE_ATTRIBUTES;
    }
    BOOL WINAPI ClearReadOnlyAttr(const wchar_t* name, DWORD attr) override
    {
        if (name == nullptr)
            return FALSE;
        if (attr == static_cast<DWORD>(-1))
            attr = GetFileAttributesW(name);
        if (attr == INVALID_FILE_ATTRIBUTES || (attr & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_HIDDEN)) == 0)
            return FALSE;
        return SetFileAttributesW(name, attr & ~(FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_HIDDEN)) ? TRUE : FALSE;
    }
    BOOL WINAPI CheckAndCreateDirectory(const wchar_t* dir, HWND, BOOL, CSalamanderStringBuffer* errorText,
                                        CSalamanderStringBuffer* firstCreatedDir, BOOL) override
    {
        if (firstCreatedDir != nullptr)
            sally::plugin_abi::WriteStringBuffer(*firstCreatedDir, std::wstring());
        if (dir == nullptr || dir[0] == 0)
            return FALSE;
        std::wstring path = dir;
        while (path.size() > 3 && (path.back() == L'\\' || path.back() == L'/'))
            path.pop_back();
        const DWORD attr = GetFileAttributesW(path.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES)
            return (attr & FILE_ATTRIBUTE_DIRECTORY) != 0 ? TRUE : FALSE;
        std::vector<std::wstring> missing;
        for (std::wstring p = path; !p.empty() && GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES;)
        {
            missing.push_back(p);
            const size_t cut = p.find_last_of(L"\\/");
            if (cut == std::wstring::npos || cut < 3)
                break;
            p.resize(cut);
        }
        for (size_t i = missing.size(); i-- > 0;)
            if (!CreateDirectoryW(missing[i].c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
            {
                if (errorText != nullptr)
                    sally::plugin_abi::WriteStringBuffer(*errorText, SystemErrorText(GetLastError()));
                return FALSE;
            }
        if (firstCreatedDir != nullptr && !missing.empty())
            sally::plugin_abi::WriteStringBuffer(*firstCreatedDir, missing.back());
        return TRUE;
    }
    BOOL WINAPI SalMoveFile(const wchar_t* srcName, const wchar_t* destName, DWORD* err) override
    {
        if (err != nullptr)
            *err = NO_ERROR;
        if (srcName == nullptr || destName == nullptr)
            return FALSE;
        if (MoveFileW(srcName, destName))
            return TRUE;
        DWORD e = GetLastError();
        if (e == ERROR_ACCESS_DENIED)
        {
            const DWORD attr = GetFileAttributesW(srcName);
            if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_READONLY) != 0)
            {
                SetFileAttributesW(srcName, FILE_ATTRIBUTE_ARCHIVE);
                if (MoveFileW(srcName, destName))
                {
                    SetFileAttributesW(destName, attr);
                    return TRUE;
                }
                e = GetLastError();
                SetFileAttributesW(srcName, attr);
            }
        }
        if (err != nullptr)
            *err = e;
        return FALSE;
    }
    BOOL WINAPI SalGetFullName(CSalamanderStringBuffer* name, int* errTextID, const wchar_t* curDir,
                               CSalamanderStringBuffer* nextFocus) override
    {
        std::wstring value, focus;
        if (errTextID != nullptr)
            *errTextID = 0;
        if (name == nullptr || !sally::plugin_abi::ReadStringBuffer(*name, value))
            return FALSE;
        const int err = PathFullName(NativePathFlavor(), value, curDir, nextFocus != nullptr ? &focus : nullptr, nullptr, false,
                                     [this](wchar_t drive) { return services_.driveFolder ? services_.driveFolder(drive) : std::wstring(); });
        if (err != 0)
        {
            if (errTextID != nullptr)
                *errTextID = GfnOf(err);
            return FALSE;
        }
        if (nextFocus != nullptr && !sally::plugin_abi::WriteStringBuffer(*nextFocus, focus))
            return FALSE;
        return sally::plugin_abi::WriteStringBuffer(*name, value) ? TRUE : FALSE;
    }
    BOOL WINAPI EnumConversionTables(HWND, int* index, const wchar_t** name, const char** table) override
    {
        if (name != nullptr)
            *name = nullptr;
        if (table != nullptr)
            *table = nullptr;
        const viewer::CodeTableSet* tables = services_.codeTables ? services_.codeTables() : nullptr;
        if (index == nullptr || tables == nullptr || *index < 0 || *index >= tables->Count())
            return FALSE;
        const viewer::CodeTableRow& row = tables->rows[static_cast<size_t>((*index)++)];
        if (!row.separator)
        {
            if (name != nullptr)
                *name = row.name.c_str();
            if (table != nullptr)
                *table = reinterpret_cast<const char*>(row.table.data());
        }
        return TRUE;
    }
    BOOL WINAPI GetConversionTable(HWND, char* table, const wchar_t* conversion) override
    {
        const viewer::CodeTableSet* tables = services_.codeTables ? services_.codeTables() : nullptr;
        if (table == nullptr || conversion == nullptr || tables == nullptr)
            return FALSE;
        for (const viewer::CodeTableRow& row : tables->rows)
            if (!row.separator && viewer::SameConversionName(row.name, conversion))
            {
                std::memcpy(table, row.table.data(), row.table.size());
                return TRUE;
            }
        return FALSE;
    }
    BOOL WINAPI GetWindowsCodePage(HWND, CSalamanderStringBuffer* codePage) override
    {
        const viewer::CodeTableSet* tables = services_.codeTables ? services_.codeTables() : nullptr;
        return codePage != nullptr && tables != nullptr && sally::plugin_abi::WriteStringBuffer(*codePage, tables->winCodePage) ? TRUE : FALSE;
    }
    BOOL WINAPI GetGFNErrorText(int gfn, CSalamanderStringBuffer* text) override
    {
        static const int ids[] = {0, IDS_SERVERNAMEMISSING, IDS_SHARENAMEMISSING, IDS_TOOLONGPATH, IDS_INVALIDDRIVE,
                                  IDS_INCOMLETEFILENAME, IDS_EMPTYNAMENOTALLOWED, IDS_PATHISINVALID};
        const std::wstring said = gfn > 0 && gfn < 8 && services_.text ? services_.text(ids[gfn]) : std::wstring();
        return text != nullptr && sally::plugin_abi::WriteStringBuffer(*text, said) ? TRUE : FALSE;
    }
    static int GfnOf(int ids)
    {
        switch (ids)
        {
        case IDS_SERVERNAMEMISSING: return GFN_SERVERNAMEMISSING;
        case IDS_SHARENAMEMISSING: return GFN_SHARENAMEMISSING;
        case IDS_TOOLONGPATH: return GFN_TOOLONGPATH;
        case IDS_INVALIDDRIVE: return GFN_INVALIDDRIVE;
        case IDS_INCOMLETEFILENAME: return GFN_INCOMLETEFILENAME;
        case IDS_EMPTYNAMENOTALLOWED: return GFN_EMPTYNAMENOTALLOWED;
        default: return GFN_PATHISINVALID;
        }
    }
    BOOL WINAPI CutDirectory(CSalamanderStringBuffer* path, CSalamanderStringBuffer* cutDir) override
    {
        std::wstring value;
        if (path == nullptr || !sally::plugin_abi::ReadStringBuffer(*path, value))
            return FALSE;
        const std::optional<std::wstring> parent = PathParent(NativePathFlavor(), value);
        if (!parent)
            return FALSE;
        const std::wstring leaf = PathLeaf(NativePathFlavor(), value);
        if (!sally::plugin_abi::WriteStringBuffer(*path, *parent))
            return FALSE;
        return cutDir == nullptr || sally::plugin_abi::WriteStringBuffer(*cutDir, leaf) ? TRUE : FALSE;
    }
    BOOL WINAPI SalGetTempFileName(const wchar_t* path, const wchar_t* prefix, CSalamanderStringBuffer* tmpName, BOOL file, DWORD* err) override
    {
        if (err != nullptr)
            *err = NO_ERROR;
        std::wstring dir;
        if (path != nullptr && path[0] != 0)
            dir = path;
        else
        {
            wchar_t temp[MAX_PATH + 1];
            const DWORD n = GetTempPathW(MAX_PATH + 1, temp);
            dir.assign(temp, n);
        }
        if (!dir.empty() && dir.back() != L'\\')
            dir += L'\\';
        const std::wstring stem = prefix != nullptr ? prefix : L"";
        for (unsigned attempt = 0; attempt < 0xFFFF; attempt++)
        {
            const unsigned value = (GetTickCount() + attempt * 7919u) & 0xFFFF;
            wchar_t number[8];
            swprintf(number, 8, L"%X", value);
            const std::wstring name = dir + stem + number + L".tmp";
            const bool made = file ? (CloseHandleIfValid(CreateFileW(name.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr)))
                                   : CreateDirectoryW(name.c_str(), nullptr) != FALSE;
            if (made)
                return tmpName != nullptr && sally::plugin_abi::WriteStringBuffer(*tmpName, name) ? TRUE : FALSE;
            const DWORD e = GetLastError();
            if (e != ERROR_FILE_EXISTS && e != ERROR_ALREADY_EXISTS)
            {
                if (err != nullptr)
                    *err = e;
                return FALSE;
            }
        }
        return FALSE;
    }
    void WINAPI RemoveTemporaryDir(const wchar_t* dir) override
    {
        if (dir != nullptr && dir[0] != 0)
            RemoveTree(dir);
    }
    void WINAPI GetDiskFreeSpace(CQuadWord* retValue, const wchar_t* path, CQuadWord* total) override
    {
        ULARGE_INTEGER available{}, all{};
        const bool ok = path != nullptr && GetDiskFreeSpaceExW(path, &available, &all, nullptr);
        if (retValue != nullptr)
            ok ? retValue->Set(available.LowPart, available.HighPart) : retValue->Set(0xFFFFFFFF, 0x7FFFFFFF);
        if (total != nullptr)
            ok ? total->Set(all.LowPart, all.HighPart) : total->Set(0, 0);
    }
    BOOL WINAPI TestFreeSpace(HWND parent, const wchar_t* path, const CQuadWord& totalSize, const wchar_t* messageTitle) override
    {
        return AskFreeSpace(services_, path, totalSize.Value, [&](const std::wstring& text) { return SalMessageBox(parent, text.c_str(), messageTitle, MB_YESNO | MB_ICONQUESTION) == IDYES; })
                   ? TRUE
                   : FALSE;
    }
    BOOL WINAPI GetErrorText(int err, CSalamanderStringBuffer* text) override
    {
        return text != nullptr && sally::plugin_abi::WriteStringBuffer(*text, QtPlatformErrorText(static_cast<std::uint32_t>(err))) ? TRUE : FALSE;
    }
    void WINAPI ExecuteAssociation(HWND, const wchar_t* path, const wchar_t* name) override
    {
        if (path != nullptr && name != nullptr && services_.openFile)
            OnUiThread([&] {
                services_.openFile(path, name);
                return 0;
            });
    }
    BOOL WINAPI SalGetFileSize2(const wchar_t* fileName, CQuadWord& size, DWORD* err) override
    {
        DWORD error = ERROR_INVALID_PARAMETER;
        const HANDLE file = fileName == nullptr ? INVALID_HANDLE_VALUE
                                                : CreateFileW(fileName, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                                              OPEN_EXISTING, 0, nullptr);
        BOOL read = FALSE;
        if (file != INVALID_HANDLE_VALUE)
        {
            read = SalGetFileSize(file, size, error);
            CloseHandle(file);
        }
        else if (fileName != nullptr)
            error = GetLastError();
        if (!read)
            size.Set(0, 0);
        if (err != nullptr)
            *err = error;
        return read;
    }
    int WINAPI IsFileLink(const wchar_t* ext) override
    {
        return ext != nullptr && (_wcsicmp(ext, L"lnk") == 0 || _wcsicmp(ext, L"pif") == 0 || _wcsicmp(ext, L"url") == 0) ? 1 : 0;
    }
    DWORD WINAPI UpdateCrc32(const void* buffer, DWORD count, DWORD crcVal) override
    {
        return buffer != nullptr ? static_cast<DWORD>(crc32(crcVal, static_cast<const Bytef*>(buffer), count)) : 0;
    }
    const wchar_t* WINAPI SalPathFindFileName(const wchar_t* path) override
    {
        if (path == nullptr)
            return nullptr;
        const wchar_t* name = path;
        for (const wchar_t* c = path; *c != 0; c++)
            if ((*c == L'\\' || *c == L'/') && c[1] != 0)
                name = c + 1;
        return name;
    }
    int WINAPI StrICmp(const wchar_t* s1, const wchar_t* s2) override { return QtPlatformMaskFolds().compareNoCase(s1, s2); }
    BOOL WINAPI ToLowerCase(CSalamanderStringBuffer* text) override { return ChangeCase(text, false); }
    BOOL WINAPI ToUpperCase(CSalamanderStringBuffer* text) override { return ChangeCase(text, true); }
    static BOOL ChangeCase(CSalamanderStringBuffer* text, bool upper)
    {
        std::wstring value;
        if (text == nullptr || !sally::plugin_abi::ReadStringBuffer(*text, value))
            return FALSE;
        const auto input = QString::fromStdWString(value);
        return sally::plugin_abi::WriteStringBuffer(*text, (upper ? input.toUpper() : input.toLower()).toStdWString());
    }
    int WINAPI StrNICmp(const wchar_t* s1, const wchar_t* s2, int n) override { return _wcsnicmp(s1, s2, n < 0 ? 0 : static_cast<size_t>(n)); }
    int WINAPI MemICmp(const void* buf1, const void* buf2, int n) override
    {
        return n > 0 ? _memicmp(buf1, buf2, static_cast<size_t>(n)) : 0;
    }
    BOOL WINAPI PrepareMask(const wchar_t* src, CSalamanderStringBuffer* mask) override
    {
        if (src == nullptr || mask == nullptr)
            return FALSE;
        std::vector<wchar_t> prepared(wcslen(src) + 1, L'\0');
        MaskPrepareInto(prepared.data(), src);
        return sally::plugin_abi::WriteStringBuffer(*mask, std::wstring(prepared.data())) ? TRUE : FALSE;
    }
    BOOL WINAPI PrepareExtMask(const wchar_t* src, CSalamanderStringBuffer* mask) override { return PrepareMask(src, mask); }
    BOOL WINAPI MaskName(const wchar_t* name, const wchar_t* mask, CSalamanderStringBuffer* maskedName) override
    {
        return name != nullptr && maskedName != nullptr && sally::plugin_abi::WriteStringBuffer(*maskedName, MaskNameOwned(name, mask)) ? TRUE : FALSE;
    }
    BOOL WINAPI GetFilterFromPanel(int panel, CSalamanderStringBuffer* masks) override
    {
        QtPluginPanelState state;
        return masks != nullptr && services_.panelState && services_.panelState(panel, state) && !state.filter.empty() &&
                       sally::plugin_abi::WriteStringBuffer(*masks, state.filter)
                   ? TRUE
                   : FALSE;
    }
    BOOL WINAPI GetLastWindowsPanelPath(int panel, CSalamanderStringBuffer* path) override
    {
        QtPluginPanelState state;
        return path != nullptr && services_.panelState && services_.panelState(panel, state) && !state.lastDisk.empty() &&
                       sally::plugin_abi::WriteStringBuffer(*path, state.lastDisk)
                   ? TRUE
                   : FALSE;
    }
    std::wstring Text(std::uint32_t id) const { return services_.text ? services_.text(id) : std::wstring(); }
    BOOL WINAPI AlterFileName(const wchar_t* srcName, int format, int changedParts, BOOL isDir, CSalamanderStringBuffer* targetName) override
    {
        return srcName != nullptr && targetName != nullptr &&
                       sally::plugin_abi::WriteStringBuffer(*targetName, AlterFileNameW(srcName, format, changedParts, isDir != FALSE))
                   ? TRUE
                   : FALSE;
    }
    BOOL WINAPI PrintTimeLeft(const CQuadWord& secs, CSalamanderStringBuffer* text) override
    {
        return text != nullptr && sally::plugin_abi::WriteStringBuffer(*text, ProgressTimeLeftText(secs.Value, Text(IDS_PROGDLGHOURS),
                                                                                                  Text(IDS_PROGDLGMINUTES), Text(IDS_PROGDLGSECS)))
                   ? TRUE
                   : FALSE;
    }
    template <typename Change>
    static BOOL Rewrite(CSalamanderStringBuffer* text, Change change)
    {
        std::wstring value;
        return text != nullptr && sally::plugin_abi::ReadStringBuffer(*text, value) && change(value) && sally::plugin_abi::WriteStringBuffer(*text, value)
                   ? TRUE
                   : FALSE;
    }
    BOOL WINAPI DuplicateAmpersands(CSalamanderStringBuffer* text) override
    {
        return Rewrite(text, [](std::wstring& value) {
            for (std::size_t at = 0; (at = value.find(L'&', at)) != std::wstring::npos; at += 2)
                value.insert(at, 1, L'&');
            return true;
        });
    }
    BOOL WINAPI SalRemovePointsFromPath(CSalamanderStringBuffer* afterRoot) override
    {
        std::wstring value;
        if (afterRoot == nullptr || !sally::plugin_abi::ReadStringBuffer(*afterRoot, value))
            return FALSE;
        const bool removed = PathRemovePoints(NativePathFlavor(), value, 0);
        return sally::plugin_abi::WriteStringBuffer(*afterRoot, value) && removed ? TRUE : FALSE;
    }
    BOOL WINAPI GetCommonFSOperSourceDescr(int panel, int selectedFiles, int selectedDirs, const wchar_t* fileOrDirName, BOOL isDir, BOOL forDlgCaption,
                                           CSalamanderStringBuffer* sourceDescr) override
    {
        if (sourceDescr == nullptr)
            return FALSE;
        if (selectedFiles + selectedDirs > 1)
            return ExpandPluralFilesDirs(selectedFiles, selectedDirs, epfdmNormal, forDlgCaption, sourceDescr);
        std::wstring name = fileOrDirName != nullptr ? fileOrDirName : L"";
        BOOL dir = isDir;
        if (panel != -1)
        {
            int index = 0;
            const CFileData* item = selectedFiles == 0 && selectedDirs == 0 ? GetPanelFocusedItem(panel, &dir) : GetPanelSelectedItem(panel, &index, &dir);
            if (item == nullptr || item->Name == nullptr)
                return FALSE;
            name = item->Name;
        }
        else if (fileOrDirName == nullptr)
            return FALSE;
        int format = 0;
        GetConfigParameter(SALCFG_FILENAMEFORMAT, &format, sizeof(format), nullptr);
        const std::uint32_t text = dir ? (forDlgCaption ? IDS_DLG_QUESTION_DIRECTORY : IDS_QUESTION_DIRECTORY)
                                       : (forDlgCaption ? IDS_DLG_QUESTION_FILE : IDS_QUESTION_FILE);
        return sally::plugin_abi::WriteStringBuffer(*sourceDescr, PaneFormatOne(Text(text), AlterFileNameW(name.c_str(), format, 0, dir != FALSE))) ? TRUE
                                                                                                                                                   : FALSE;
    }
#ifdef _WIN32
    static BOOL FileDialog(LPOPENFILENAMEW dialog, BOOL(WINAPI* show)(LPOPENFILENAMEW))
    {
        if (dialog == nullptr)
            return FALSE;
        BOOL chosen = show(dialog);
        if (!chosen && CommDlgExtendedError() == FNERR_INVALIDFILENAME)
        {
            std::wstring documents;
            DocumentsOrDesktopPath(*GetWin32Shell(), documents);
            const wchar_t* const before = dialog->lpstrInitialDir;
            dialog->lpstrInitialDir = documents.empty() ? nullptr : documents.c_str();
            if (dialog->lpstrFile != nullptr && dialog->nMaxFile > 0)
                dialog->lpstrFile[0] = 0;
            chosen = show(dialog);
            dialog->lpstrInitialDir = before;
        }
        return chosen;
    }
#else
    static BOOL FileDialog(LPOPENFILENAMEW dialog, BOOL(WINAPI* show)(LPOPENFILENAMEW)) { return show(dialog); }
#endif
    BOOL WINAPI SafeGetOpenFileName(LPOPENFILENAME dialog) override { return FileDialog(dialog, GetOpenFileNameW); }
    BOOL WINAPI SafeGetSaveFileName(LPOPENFILENAME dialog) override { return FileDialog(dialog, GetSaveFileNameW); }
    BOOL WINAPI GetTargetDirectory(HWND parent, HWND, const wchar_t* title, const wchar_t* comment, CSalamanderStringBuffer* path, BOOL onlyNet,
                                   const wchar_t* initDir) override
    {
#ifdef _WIN32
        FolderPickerOptions options;
        options.owner = parent;
        options.title = title;
        options.instruction = comment;
        options.initialDirectory = initDir;
        options.networkOnly = onlyNet != FALSE;
        std::wstring chosen;
        return path != nullptr && GetWin32Shell()->PickFolder(options, chosen).success && sally::plugin_abi::WriteStringBuffer(*path, chosen) ? TRUE : FALSE;
#else
        std::wstring chosen;
        (void)comment, (void)onlyNet;
        return path != nullptr && PickPluginFolder(parent, title, initDir, chosen) && sally::plugin_abi::WriteStringBuffer(*path, chosen) ? TRUE : FALSE;
#endif
    }
#ifdef _WIN32
    BOOL WINAPI SalPathRemoveBackslash(CSalamanderStringBuffer* path) override
    {
        return Rewrite(path, [](std::wstring& value) {
            if (!value.empty() && value.back() == L'\\')
                value.pop_back();
            return true;
        });
    }
    BOOL WINAPI SalPathStripPath(CSalamanderStringBuffer* path) override
    {
        return Rewrite(path, [](std::wstring& value) { SalPathStripPathW(value); return true; });
    }
    BOOL WINAPI SalPathRemoveExtension(CSalamanderStringBuffer* path) override
    {
        return Rewrite(path, [](std::wstring& value) { SalPathRemoveExtensionW(value); return true; });
    }
    BOOL WINAPI SalPathAddExtension(CSalamanderStringBuffer* path, const wchar_t* extension) override
    {
        return Rewrite(path, [extension](std::wstring& value) { return SalPathAddExtensionW(value, extension); });
    }
    BOOL WINAPI SalPathRenameExtension(CSalamanderStringBuffer* path, const wchar_t* extension) override
    {
        return Rewrite(path, [extension](std::wstring& value) { return SalPathRenameExtensionW(value, extension); });
    }
    BOOL WINAPI PointToLocalDecimalSeparator(CSalamanderStringBuffer* text) override
    {
        wchar_t separator[8] = L".";
        GetLocaleInfoW(LOCALE_USER_DEFAULT, LOCALE_SDECIMAL, separator, 8);
        return Rewrite(text, [&separator](std::wstring& value) {
            if (const std::size_t point = value.find_last_of(L'.'); point != std::wstring::npos)
                value.replace(point, 1, separator);
            return true;
        });
    }
    static bool WithoutSubsts(std::wstring& path)
    {
        return sally::paths::ResolveSubstChainW(path, [](wchar_t letter, std::wstring& target) {
                   const wchar_t device[3] = {letter, L':', 0};
                   std::vector<std::wstring> targets;
                   return QtPlatformFileSystem().QueryDosDeviceTargets(device, targets).success && !targets.empty() &&
                          sally::paths::ParseDosDeviceTargetW(targets.front().c_str(), target) != sally::paths::DosDeviceKind::Unresolvable;
               }) == sally::paths::SubstResolveResult::Resolved;
    }
    BOOL WINAPI ResolveSubsts(CSalamanderStringBuffer* path) override { return Rewrite(path, WithoutSubsts); }
    BOOL WINAPI GetResolvedPathMountPointAndGUID(const wchar_t* path, CSalamanderStringBuffer* mountPoint, CSalamanderStringBuffer* guidPath) override
    {
        if (path == nullptr)
            return FALSE;
        std::wstring resolved = path, guid;
        WithoutSubsts(resolved);
        std::vector<wchar_t> mount(resolved.size() + MAX_PATH + 2, L'\0');
        if (!GetVolumePathNameW(resolved.c_str(), mount.data(), static_cast<DWORD>(mount.size())))
            return FALSE;
        const std::wstring root = mount.data();
        if (!QtPlatformFileSystem().QueryVolumeGuidPath(root.c_str(), guid).success)
            return FALSE;
        if (!guid.empty() && guid.back() != L'\\')
            guid += L'\\';
        return (mountPoint == nullptr || sally::plugin_abi::WriteStringBuffer(*mountPoint, root)) &&
                       (guidPath == nullptr || sally::plugin_abi::WriteStringBuffer(*guidPath, guid))
                   ? TRUE
                   : FALSE;
    }
#endif
    CSalamanderMaskGroup* WINAPI AllocSalamanderMaskGroup() override { return new HostMaskGroup(); }
    void WINAPI FreeSalamanderMaskGroup(CSalamanderMaskGroup* maskGroup) override { delete static_cast<HostMaskGroup*>(maskGroup); }
    CSalamanderDirectoryAbstract* WINAPI AllocSalamanderDirectory(BOOL) override { return new OwnedDirectory(); }
    void WINAPI FreeSalamanderDirectory(CSalamanderDirectoryAbstract* salDir) override { delete static_cast<OwnedDirectory*>(salDir); }
    BOOL WINAPI AgreeMask(const wchar_t* filename, const wchar_t* mask, BOOL hasExtension) override
    {
        return filename != nullptr && mask != nullptr && MaskAgree(filename, mask, hasExtension != FALSE, false, QtPlatformMaskFolds()) ? TRUE
                                                                                                                                          : FALSE;
    }
    BOOL WINAPI GetConfigParameter(int paramID, void* buffer, int bufferSize, int* type) override
    {
        if (paramID == SALCFG_VIEWERFONT)
        {
            if (type != nullptr)
                *type = SALCFGTYPE_LOGFONT;
            if (buffer == nullptr || bufferSize < static_cast<int>(sizeof(LOGFONTW)))
                return FALSE;
            const sally::viewer::ViewerFont& f = QtViewerConfiguration().font;
            LOGFONTW lf{};
            lf.lfHeight = f.height;
            lf.lfWeight = f.weight;
            lf.lfItalic = static_cast<BYTE>(f.italic);
            lf.lfCharSet = static_cast<BYTE>(f.charSet);
            lf.lfOutPrecision = static_cast<BYTE>(f.outPrecision);
            lf.lfClipPrecision = static_cast<BYTE>(f.clipPrecision);
            lf.lfQuality = static_cast<BYTE>(f.quality);
            lf.lfPitchAndFamily = static_cast<BYTE>(f.pitchAndFamily);
            const size_t n = (std::min)(f.face.size(), static_cast<size_t>(LF_FACESIZE - 1));
            std::copy(f.face.begin(), f.face.begin() + static_cast<std::ptrdiff_t>(n), lf.lfFaceName);
            std::memcpy(buffer, &lf, sizeof(lf));
            return TRUE;
        }
        DWORD value = 0;
        int kind = SALCFGTYPE_BOOL;
        const QtPluginConfiguration now = PluginSettings::Now(services_);
        const sally::viewer::ConfigViewerValues& viewer = QtViewerConfiguration();
        switch (paramID)
        {
        case SALCFG_SELOPINCLUDEDIRS: value = now.panels.includeDirs; break;
        case SALCFG_SAVEONEXIT: value = now.general.autoSave; break;
        case SALCFG_MINBEEPWHENDONE: value = now.general.minBeepWhenDone; break;
        case SALCFG_HIDEHIDDENORSYSTEMFILES: value = now.panels.hideHiddenSystem; break;
        case SALCFG_ALWAYSONTOP: value = now.alwaysOnTop; break;
        case SALCFG_SORTUSESLOCALE: value = now.panels.sortUsesLocale; break;
        case SALCFG_SORTDETECTNUMBERS: value = now.panels.sortDetectNumbers; break;
        case SALCFG_SORTBYEXTDIRSASFILES: value = now.panels.sortDirsByExt; break;
        case SALCFG_SINGLECLICK: value = now.singleClick; break;
        case SALCFG_TOPTOOLBARVISIBLE: value = now.topToolBar; break;
        case SALCFG_MIDDLETOOLBARVISIBLE: value = now.middleToolBar; break;
        case SALCFG_BOTTOMTOOLBARVISIBLE: value = now.bottomToolBar; break;
        case SALCFG_USERMENUTOOLBARVISIBLE: value = now.userMenuBar; break;
        case SALCFG_SAVEHISTORY: value = now.history.saveHistory; break;
        case SALCFG_ENABLECMDLINEHISTORY: value = now.history.enableCmdLineHistory; break;
        case SALCFG_SAVECMDLINEHISTORY: value = now.history.saveCmdLineHistory; break;
        case SALCFG_SELECTWHOLENAME: value = now.general.quickRenameSelectAll; break;
        case SALCFG_COMPDIRSUSETIMERES: value = now.general.useTimeResolution; break;
        case SALCFG_CNFRMFILEDIRDEL: value = now.confirmations.fileDirDel; break;
        case SALCFG_CNFRMNEDIRDEL: value = now.confirmations.neDirDel; break;
        case SALCFG_CNFRMFILEOVER: value = now.confirmations.fileOver; break;
        case SALCFG_CNFRMDIROVER: value = now.confirmations.dirOver; break;
        case SALCFG_CNFRMSHFILEDEL: value = now.confirmations.shFileDel; break;
        case SALCFG_CNFRMSHDIRDEL: value = now.confirmations.shDirDel; break;
        case SALCFG_CNFRMSHFILEOVER: value = now.confirmations.shFileOver; break;
        case SALCFG_CNFRMCREATEPATH: value = now.confirmations.createPath; break;
        case SALCFG_DRVSPECFLOPPYMON: value = now.drives.floppyMon; break;
        case SALCFG_DRVSPECFLOPPYSIM: value = now.drives.floppySimple; break;
        case SALCFG_DRVSPECREMOVABLEMON: value = now.drives.removableMon; break;
        case SALCFG_DRVSPECREMOVABLESIM: value = now.drives.removableSimple; break;
        case SALCFG_DRVSPECFIXEDMON: value = now.drives.fixedMon; break;
        case SALCFG_DRVSPECFIXEDSIMPLE: value = now.drives.fixedSimple; break;
        case SALCFG_DRVSPECREMOTEMON: value = now.drives.remoteMon; break;
        case SALCFG_DRVSPECREMOTESIMPLE: value = now.drives.remoteSimple; break;
        case SALCFG_DRVSPECREMOTEDONOTREF: value = now.drives.remoteDoNotRefreshOnAct; break;
        case SALCFG_DRVSPECCDROMMON: value = now.drives.cdromMon; break;
        case SALCFG_DRVSPECCDROMSIMPLE: value = now.drives.cdromSimple; break;
        case SALCFG_VIEWEREOLCRLF: value = viewer.eolCrlf; break;
        case SALCFG_VIEWEREOLCR: value = viewer.eolCr; break;
        case SALCFG_VIEWEREOLLF: value = viewer.eolLf; break;
        case SALCFG_VIEWEREOLNULL: value = viewer.eolNull; break;
        case SALCFG_VIEWERSAVEPOSITION: value = viewer.savePosition; break;
        case SALCFG_VIEWERWRAPTEXT: value = viewer.wrapText; break;
        case SALCFG_AUTOCOPYSELTOCLIPBOARD: value = viewer.autoCopySelection; break;
        case SALCFG_ARCOTHERPANELFORPACK: value = now.packToOtherPanel; break;
        case SALCFG_ARCOTHERPANELFORUNPACK: value = now.unpackToOtherPanel; break;
        case SALCFG_ARCSUBDIRBYARCFORUNPACK: value = now.unpackToSubfolder; break;
        case SALCFG_ARCUSESIMPLEICONS: value = FALSE; break;
        case SALCFG_SIZEFORMAT: value = static_cast<DWORD>(now.panels.sizeFormat); break;
        case SALCFG_FILENAMEFORMAT:
            kind = SALCFGTYPE_INT;
            value = static_cast<DWORD>(now.panels.fileNameFormat);
            break;
        case SALCFG_USERECYCLEBIN:
            kind = SALCFGTYPE_INT;
            value = static_cast<DWORD>(now.recycle.useRecycleBin);
            break;
        case SALCFG_COMPDIRTIMERES:
            kind = SALCFGTYPE_INT;
            value = static_cast<DWORD>(now.general.timeResolution);
            break;
        case SALCFG_VIEWERTABSIZE:
            kind = SALCFGTYPE_INT;
            value = static_cast<DWORD>(viewer.tabSize);
            break;
        default:
            if (type != nullptr)
                *type = SALCFGTYPE_NOTFOUND;
            return FALSE;
        }
        if (type != nullptr)
            *type = kind;
        if (buffer == nullptr || bufferSize < static_cast<int>(sizeof(value)))
            return FALSE;
        std::memcpy(buffer, &value, sizeof(value));
        return TRUE;
    }
    BOOL WINAPI GetConfigParameterString(int paramID, CSalamanderStringBuffer* value) override
    {
        if (value == nullptr)
        {
            SetLastError(ERROR_INVALID_PARAMETER);
            return FALSE;
        }
        const QtPluginConfiguration now = PluginSettings::Now(services_);
        switch (paramID)
        {
        case SALCFG_INFOLINECONTENT: return sally::plugin_abi::WriteStringBuffer(*value, now.informationLine);
        case SALCFG_RECYCLEBINMASKS: return sally::plugin_abi::WriteStringBuffer(*value, now.recycle.masks);
        case SALCFG_IFPATHISINACCESSIBLEGOTO: return sally::plugin_abi::WriteStringBuffer(*value, now.rescuePath);
        default: SetLastError(ERROR_NOT_FOUND); return FALSE;
        }
    }
    BOOL WINAPI ChangePanelPathToDetachedFS(int panel, CPluginFSInterfaceAbstract* fs, int* failReason, int, const wchar_t* focusName) override
    {
        const int reason = services_.attachPluginFS && fs != nullptr
                               ? services_.attachPluginFS(panel, reinterpret_cast<std::uintptr_t>(fs), focusName != nullptr ? focusName : L"")
                               : CHPPFR_INVALIDPATH;
        if (failReason != nullptr)
            *failReason = reason;
        return reason == CHPPFR_SUCCESS ? TRUE : FALSE;
    }
    BOOL WINAPI CloseDetachedFS(HWND, CPluginFSInterfaceAbstract* fs) override
    {
        return services_.closeDetachedFS && fs != nullptr && services_.closeDetachedFS(reinterpret_cast<std::uintptr_t>(fs)) ? TRUE : FALSE;
    }
    void WINAPI DisconnectFSFromPanel(HWND, int panel) override
    {
        if (services_.leavePluginFS)
            services_.leavePluginFS(panel);
    }
    void WINAPI RefreshPanelPath(int panel, BOOL forceRefresh, BOOL) override
    {
        if (services_.refreshPanelNow)
            services_.refreshPanelNow(panel, forceRefresh != FALSE);
    }
    BOOL WINAPI GetPanelWithPluginFS(CPluginFSInterfaceAbstract* pluginFS, int& panel) override
    {
        for (const int side : {PANEL_LEFT, PANEL_RIGHT})
            if (pluginFS != nullptr && services_.panelPluginFS &&
                reinterpret_cast<CPluginFSInterfaceAbstract*>(services_.panelPluginFS(side)) == pluginFS)
            {
                panel = side;
                return TRUE;
            }
        return FALSE;
    }
    void WINAPI PostRefreshPanelFS(CPluginFSInterfaceAbstract* modifiedFS, BOOL focusFirstNewItem) override
    {
        PostRefreshPanelFS2(modifiedFS, focusFirstNewItem);
    }
    BOOL WINAPI PostRefreshPanelFS2(CPluginFSInterfaceAbstract* modifiedFS, BOOL) override
    {
        const auto refresh = [this, modifiedFS] {
            int panel = 0;
            const BOOL shown = GetPanelWithPluginFS(modifiedFS, panel);
            if (shown && services_.refreshPanelPath)
                services_.refreshPanelPath(panel);
            return shown;
        };
        if (QThread::currentThread() == QCoreApplication::instance()->thread())
            return refresh();
        if (later)
            later([refresh] { refresh(); });
        return TRUE;
    }
    void WINAPI PostChangeOnPathNotification(const wchar_t* path, BOOL includingSubdirs) override
    {
        if (services_.pathChanged && path != nullptr)
            services_.pathChanged(path, includingSubdirs != FALSE);
    }
    void WINAPI SetUserWorkedOnPanelPath(int panel) override
    {
        if (services_.workedOn)
            services_.workedOn(panel);
    }
    void WINAPI StoreSelectionOnPanelPath(int panel) override
    {
        if (services_.storeSelection)
            services_.storeSelection(panel);
    }
    void WINAPI ShowSecurityIcon(int panel, BOOL showIcon, BOOL isLocked, const wchar_t* tooltip) override
    {
        if (services_.securityIcon)
            services_.securityIcon(panel, showIcon != FALSE, isLocked != FALSE, tooltip != nullptr ? tooltip : L"");
    }
    int WINAPI StartThrobber(int panel, const wchar_t* tooltip, int delay) override
    {
        return services_.startBusy ? services_.startBusy(panel, tooltip != nullptr ? tooltip : L"", delay) : -1;
    }
    BOOL WINAPI StopThrobber(int id) override { return services_.stopBusy && services_.stopBusy(id); }
    void WINAPI RestoreFocusInSourcePanel() override
    {
        if (services_.focusSourcePanel)
            services_.focusSourcePanel();
    }
    void WINAPI PostSalamanderCommand(int command) override
    {
        for (const SallyCommand& row : SallyCommands)
            if (row.salCmd == command && services_.command)
                services_.command(row.command);
    }
    BOOL WINAPI GetSalamanderCommand(int salCmd, CSalamanderStringBuffer* name, BOOL* enabled, int* type) override
    {
        if (enabled != nullptr)
            *enabled = FALSE;
        if (type != nullptr)
            *type = sctyUnknown;
        for (const SallyCommand& row : SallyCommands)
            if (row.salCmd == salCmd)
                return ReadCommand(row, name, enabled, type);
        return FALSE;
    }
    BOOL WINAPI EnumSalamanderCommands(int* index, int* salCmd, CSalamanderStringBuffer* name, BOOL* enabled, int* type) override
    {
        if (salCmd != nullptr)
            *salCmd = -1;
        if (enabled != nullptr)
            *enabled = FALSE;
        if (type != nullptr)
            *type = sctyUnknown;
        if (index == nullptr || *index < 0 || *index >= static_cast<int>(std::size(SallyCommands)))
            return FALSE;
        const SallyCommand& row = SallyCommands[*index];
        if (!ReadCommand(row, name, enabled, type))
            return FALSE;
        if (salCmd != nullptr)
            *salCmd = row.salCmd;
        ++*index;
        return TRUE;
    }

#ifndef _WIN32
    void WINAPI CreateSafeWaitWindow(const wchar_t* message, const wchar_t* caption, int delay, BOOL closeButton, HWND foreground) override
    {
        const auto caller = std::this_thread::get_id();
        OnUiThread([&] {
            if (!safeWait_ && services_.safeWaitWindow) {
                safeWaitOwner_ = caller;
                safeWait_ = services_.safeWaitWindow(message ? message : L"", caption ? caption : L"Sally", delay,
                    closeButton != FALSE, reinterpret_cast<std::uintptr_t>(foreground));
            }
            return true;
        });
    }
    void WINAPI DestroySafeWaitWindow() override
    {
        const auto caller = std::this_thread::get_id();
        OnUiThread([&] { if (safeWaitOwner_ == caller) safeWait_.reset(); return true; });
    }
    void WINAPI ShowSafeWaitWindow(BOOL show) override
    {
        const auto caller = std::this_thread::get_id();
        OnUiThread([&] { if (safeWait_ && safeWaitOwner_ == caller) safeWait_->Show(show != FALSE); return true; });
    }
    BOOL WINAPI GetSafeWaitWindowClosePressed() override
    {
        const auto caller = std::this_thread::get_id();
        return OnUiThread([&] { return safeWait_ && safeWaitOwner_ == caller && safeWait_->ClosePressed(); }) ? TRUE : FALSE;
    }
    void WINAPI SetSafeWaitWindowText(const wchar_t* message) override
    {
        const auto caller = std::this_thread::get_id();
        OnUiThread([&] { if (safeWait_ && safeWaitOwner_ == caller) safeWait_->SetText(message ? message : L""); return true; });
    }
    std::shared_ptr<QtPluginSafeWaitWindow> safeWait_;
    std::thread::id safeWaitOwner_;
#endif
#ifdef _WIN32
    int WINAPI StrICmpEx(const wchar_t* s1, int l1, const wchar_t* s2, int l2) override { return Compared(s1, l1, s2, l2, TRUE, false, nullptr); }
    int WINAPI RegSetStrICmp(const wchar_t* s1, const wchar_t* s2) override { return Compared(s1, -1, s2, -1, TRUE, true, nullptr); }
    int WINAPI RegSetStrICmpEx(const wchar_t* s1, int l1, const wchar_t* s2, int l2, BOOL* equal) override { return Compared(s1, l1, s2, l2, TRUE, true, equal); }
    int WINAPI RegSetStrCmp(const wchar_t* s1, const wchar_t* s2) override { return Compared(s1, -1, s2, -1, FALSE, true, nullptr); }
    int WINAPI RegSetStrCmpEx(const wchar_t* s1, int l1, const wchar_t* s2, int l2, BOOL* equal) override { return Compared(s1, l1, s2, l2, FALSE, true, equal); }
    void WINAPI GetLowerAndUpperCase(unsigned char** lowerCase, unsigned char** upperCase) override
    {
        static unsigned char lower[256], upper[256];
        static const bool made = [] {
            for (int i = 0; i < 256; i++)
                lower[i] = upper[i] = static_cast<unsigned char>(i);
            CharLowerBuffA(reinterpret_cast<char*>(lower), 256);
            CharUpperBuffA(reinterpret_cast<char*>(upper), 256);
            return true;
        }();
        (void)made;
        if (lowerCase != nullptr)
            *lowerCase = lower;
        if (upperCase != nullptr)
            *upperCase = upper;
    }
    BOOL WINAPI IsANSIText(const char* text, int length) override
    {
        for (int i = 0; i < length; i++)
            if (static_cast<unsigned char>(text[i]) < ' ' && (text[i] == 0 || strchr("\a\b\r\f\n\t\v\x1a\x04\x06", text[i]) == nullptr))
                return FALSE;
        return TRUE;
    }
    BYTE WINAPI GetUserDefaultCharset() override
    {
        CHARSETINFO info = {};
        return TranslateCharsetInfo(reinterpret_cast<DWORD*>(static_cast<DWORD_PTR>(GetACP())), &info, TCI_SRCCODEPAGE)
                   ? static_cast<BYTE>(info.ciCharset)
                   : static_cast<BYTE>(DEFAULT_CHARSET);
    }
    BOOL WINAPI SalIsValidFileNameComponent(const wchar_t* name) override { return sally::names::IsValidFileNameComponent(name); }
    BOOL WINAPI SalMakeValidFileNameComponent(CSalamanderStringBuffer* name) override
    {
        std::wstring value;
        return name != nullptr && sally::plugin_abi::ReadStringBuffer(*name, value) &&
               sally::plugin_abi::WriteStringBuffer(*name, sally::names::MakeValidFileNameComponent(value.c_str()));
    }
    BOOL WINAPI ExpandPluralFilesDirs(int files, int dirs, int mode, BOOL forDlgCaption, CSalamanderStringBuffer* text) override
    {
        static const std::uint32_t form[2][3][3] = {{{IDS_PLURAL_X_FILES, IDS_PLURAL_X_DIRS, IDS_PLURAL_X_FILES_Y_DIRS},
                                                     {IDS_PLURAL_X_SEL_FILES, IDS_PLURAL_X_SEL_DIRS, IDS_PLURAL_X_SEL_FILES_Y_SEL_DIRS},
                                                     {IDS_PLURAL_X_HID_FILES, IDS_PLURAL_X_HID_DIRS, IDS_PLURAL_X_HID_FILES_Y_HID_DIRS}},
                                                    {{IDS_DLG_PLURAL_X_FILES, IDS_DLG_PLURAL_X_DIRS, IDS_DLG_PLURAL_X_FILES_Y_DIRS},
                                                     {IDS_DLG_PLURAL_X_SEL_FILES, IDS_DLG_PLURAL_X_SEL_DIRS, IDS_DLG_PLURAL_X_SEL_FILES_Y_SEL_DIRS},
                                                     {IDS_DLG_PLURAL_X_HID_FILES, IDS_DLG_PLURAL_X_HID_DIRS, IDS_DLG_PLURAL_X_HID_FILES_Y_HID_DIRS}}};
        if (text == nullptr || mode < 0 || mode > 2)
            return FALSE;
        const std::uint32_t* ids = form[forDlgCaption ? 1 : 0][mode];
        return sally::plugin_abi::WriteStringBuffer(*text, ExpandPluralCountsW(files, dirs, Text(ids[0]).c_str(), Text(ids[1]).c_str(), Text(ids[2]).c_str()));
    }
    BOOL WINAPI ValidateVarString(HWND msgParent, const wchar_t* varText, int& errorPos1, int& errorPos2, const CSalamanderVarStrEntry* variables) override
    {
        return sally::plugin_variables::Validate(varText, errorPos1, errorPos2, variables,
                                                 [&](const sally::unicode::WideVarError& error) { VariableError(msgParent, error, false); });
    }
    BOOL WINAPI ExpandVarString(HWND msgParent, const wchar_t* varText, CSalamanderStringBuffer* buffer, const CSalamanderVarStrEntry* variables, void* param,
                                BOOL ignoreEnvironment, CSalamanderTextRangeBuffer* varPlacements, BOOL detectMaxVarWidths, int* maxVarWidths,
                                int maxVarWidthsCount) override
    {
        return sally::plugin_variables::Expand(
            msgParent, varText, buffer, variables, param, varPlacements, detectMaxVarWidths, maxVarWidths, maxVarWidthsCount,
            [&](const sally::unicode::WideVarError& error) { VariableError(msgParent, error, false); },
            [&](const sally::unicode::WideVarError& error) { return msgParent == nullptr || ignoreEnvironment || VariableError(msgParent, error, true); });
    }

    CSalamanderBMSearchData* WINAPI AllocSalamanderBMSearchData() override { return new CSalamanderBMSearchDataImp; }
    void WINAPI FreeSalamanderBMSearchData(CSalamanderBMSearchData* data) override { delete static_cast<CSalamanderBMSearchDataImp*>(data); }
    CSalamanderREGEXPSearchData* WINAPI AllocSalamanderREGEXPSearchData() override { return new CSalamanderREGEXPSearchDataImp; }
    void WINAPI FreeSalamanderREGEXPSearchData(CSalamanderREGEXPSearchData* data) override { delete static_cast<CSalamanderREGEXPSearchDataImp*>(data); }
    CSalamanderZLIBAbstract* WINAPI GetSalamanderZLIB() override { return SallyPluginZLIB(); }
    CSalamanderBZIP2Abstract* WINAPI GetSalamanderBZIP2() override { return SallyPluginBZIP2(); }

    BOOL WINAPI IsUNCPath(const wchar_t* path) override { return ::IsUNCPathW(path); }
    BOOL WINAPI HasTheSameRootPath(const wchar_t* path1, const wchar_t* path2) override
    {
        return path1 != nullptr && path2 != nullptr && PathsHaveTheSameRoot(PathFlavor::Windows, path1, path2);
    }
    BOOL WINAPI GetRootPath(const wchar_t* path, CSalamanderStringBuffer* root) override
    {
        const std::wstring full = ::GetRootPath(path);
        return root != nullptr && !full.empty() && sally::plugin_abi::WriteStringBuffer(*root, full);
    }
    BOOL WINAPI IsPathPrefix(const wchar_t* prefix, const wchar_t* path) override
    {
        size_t length = prefix != nullptr ? wcslen(prefix) : 0;
        if (length < 3 || path == nullptr)
            return FALSE;
        const bool root = length == 3;
        if (!root && prefix[length - 1] == L'\\')
            length--;
        return wcslen(path) >= length && CompareStringOrdinal(prefix, static_cast<int>(length), path, static_cast<int>(length), TRUE) == CSTR_EQUAL &&
               (root || path[length] == 0 || path[length] == L'\\');
    }
    BOOL WINAPI PathsAreOnTheSameVolume(const wchar_t* path1, const wchar_t* path2, BOOL* resIsOnlyEstimation) override
    {
        if (resIsOnlyEstimation != nullptr)
            *resIsOnlyEstimation = TRUE;
        if (path1 == nullptr || path2 == nullptr)
            return FALSE;
        wchar_t volume1[64], volume2[64];
        if (!::IsUNCPathW(path1) && !::IsUNCPathW(path2) && GetVolumeNameForVolumeMountPointW(MountPoint(path1).c_str(), volume1, 64) &&
            GetVolumeNameForVolumeMountPointW(MountPoint(path2).c_str(), volume2, 64))
        {
            if (resIsOnlyEstimation != nullptr)
                *resIsOnlyEstimation = FALSE;
            return _wcsicmp(volume1, volume2) == 0;
        }
        return PathsHaveTheSameRoot(PathFlavor::Windows, path1, path2);
    }
    UINT WINAPI SalGetDriveType(const wchar_t* path) override { return path != nullptr ? GetDriveTypeW(MountPoint(path).c_str()) : DRIVE_UNKNOWN; }
    BOOL WINAPI SalGetDiskFreeSpace(const wchar_t* path, LPDWORD sectors, LPDWORD bytes, LPDWORD freeClusters, LPDWORD clusters) override
    {
        return path != nullptr && ::GetDiskFreeSpaceW(MountPoint(path).c_str(), sectors, bytes, freeClusters, clusters);
    }
    BOOL WINAPI SalGetVolumeInformation(const wchar_t* path, CSalamanderStringBuffer* root, CSalamanderStringBuffer* name, LPDWORD serial, LPDWORD component,
                                        LPDWORD flags, CSalamanderStringBuffer* system) override
    {
        if (path == nullptr)
            return FALSE;
        const std::wstring mount = MountPoint(path);
        wchar_t label[MAX_PATH + 1] = {}, kind[MAX_PATH + 1] = {};
        if (!GetVolumeInformationW(mount.c_str(), label, MAX_PATH + 1, serial, component, flags, kind, MAX_PATH + 1))
            return FALSE;
        return (root == nullptr || sally::plugin_abi::WriteStringBuffer(*root, mount)) &&
               (name == nullptr || sally::plugin_abi::WriteStringBuffer(*name, label)) &&
               (system == nullptr || sally::plugin_abi::WriteStringBuffer(*system, kind));
    }
    BOOL WINAPI FileExists(const wchar_t* fileName) override
    {
        const DWORD attributes = fileName != nullptr ? GetFileAttributesW(fileName) : INVALID_FILE_ATTRIBUTES;
        return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
    }
    HANDLE WINAPI SalCreateFileEx(const wchar_t* fileName, DWORD access, DWORD share, DWORD flags, DWORD* err) override
    {
        const HANDLE file = CreateFileW(fileName, access, share, nullptr, CREATE_NEW, flags, nullptr);
        if (err != nullptr)
            *err = GetLastError();
        return file;
    }
    BOOL WINAPI SalCreateDirectoryEx(const wchar_t* name, DWORD* err) override
    {
        const BOOL made = CreateDirectoryW(name, nullptr);
        if (err != nullptr)
            *err = made ? ERROR_SUCCESS : GetLastError();
        return made;
    }
    DWORD WINAPI SalCheckPath(BOOL echo, const wchar_t* path, DWORD err, HWND parent) override
    {
        if (err == ERROR_SUCCESS && path != nullptr)
        {
            const DWORD attributes = GetFileAttributesW(path);
            err = attributes == INVALID_FILE_ATTRIBUTES ? GetLastError() : (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0 ? ERROR_SUCCESS : ERROR_DIRECTORY;
        }
        if (err != ERROR_SUCCESS && echo && services_.salMessageBox)
            OnUiThread([&] {
                return services_.salMessageBox(parent, FormatFields(Text(IDS_PATHERRORFORMAT), {path != nullptr ? path : L"", QtPlatformErrorText(err)}),
                                               Text(IDS_ERRORTITLE), MB_OK | MB_ICONEXCLAMATION);
            });
        return err;
    }
    BOOL WINAPI SalCheckAndRestorePath(HWND parent, const wchar_t* path, BOOL) override
    {
        return SalCheckPath(TRUE, path, ERROR_SUCCESS, parent) == ERROR_SUCCESS;
    }
    BOOL WINAPI GetLinkTgtFileSize(HWND, const wchar_t* fileName, CQuadWord* size, BOOL* cancel, BOOL* ignoreAll) override
    {
        *cancel = FALSE;
        for (DWORD error = ERROR_SUCCESS; fileName != nullptr;)
        {
            if (SalGetFileSize2(fileName, *size, &error))
                return TRUE;
            const int answer = *ignoreAll ? DIALOG_SKIP
                                          : DialogError(nullptr, BUTTONS_RETRYSKIPCANCEL, fileName, QtPlatformErrorText(error).c_str(),
                                                        Text(IDS_ERRORGETTINGLINKTGTSIZE).c_str());
            if (answer == DIALOG_RETRY)
                continue;
            *ignoreAll = *ignoreAll || answer == DIALOG_SKIPALL;
            *cancel = answer != DIALOG_SKIP && answer != DIALOG_SKIPALL;
            break;
        }
        return FALSE;
    }
    LONG WINAPI SalRegQueryValueEx(HKEY key, LPCWSTR name, LPDWORD, LPDWORD type, LPBYTE data, LPDWORD size) override
    {
        return RegQueryValueExW(key, name, nullptr, type, data, size);
    }

    BOOL WINAPI IsRemoteSession() override { return GetSystemMetrics(SM_REMOTESESSION) != 0; }
#endif
    BOOL WINAPI CanUse256ColorsBitmap() override { return TRUE; }
#ifdef _WIN32
    DWORD WINAPI SalWNetAddConnection2Interactive(LPNETRESOURCE resource) override
    {
        return WNetAddConnection2W(resource, nullptr, nullptr, CONNECT_INTERACTIVE);
    }
    void WINAPI WaitForESCRelease() override
    {
        for (int i = 0; i < 20 && (GetAsyncKeyState(VK_ESCAPE) & 0x8001) != 0; i++)
            Sleep(10);
    }
#endif
    void WINAPI MultiMonGetClipRectByWindow(HWND window, RECT* work, RECT* monitor) override
    {
        MONITORINFO info = {sizeof(info)};
        GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY), &info);
        if (work != nullptr)
            *work = info.rcWork;
        if (monitor != nullptr)
            *monitor = info.rcMonitor;
    }
    BOOL WINAPI MultiMonEnsureRectVisible(RECT* rect, BOOL partialOK) override
    {
        RECT seen;
        MONITORINFO info = {sizeof(info)};
        GetMonitorInfoW(MonitorFromRect(rect, MONITOR_DEFAULTTONEAREST), &info);
        const RECT& work = info.rcWork;
        if (IntersectRect(&seen, rect, &work) && (partialOK || EqualRect(&seen, rect)))
            return FALSE;
        OffsetRect(rect, std::min<LONG>(0, work.right - rect->right), std::min<LONG>(0, work.bottom - rect->bottom));
        OffsetRect(rect, std::max<LONG>(0, work.left - rect->left), std::max<LONG>(0, work.top - rect->top));
        return TRUE;
    }
#ifdef _WIN32
    void WINAPI ActivateDropTarget(HWND dropTarget, HWND progressWnd) override
    {
        if (dropTarget == nullptr)
            return;
        for (HWND up; (up = ::GetParent(dropTarget)) != nullptr && IsWindowEnabled(up);)
            dropTarget = up;
        const auto main = services_.parentWindow ? TryOnUiThread([this] { return static_cast<HWND>(services_.parentWindow()); }) : std::nullopt;
        if (main && dropTarget != *main)
        {
            SetForegroundWindow(progressWnd);
            SetForegroundWindow(dropTarget);
        }
    }
    void WINAPI CloseAllOwnedEnabledDialogs(HWND parent, DWORD tid) override
    {
        if (IsWindowEnabled(parent))
            return;
        const auto close = [](HWND window, LPARAM data) -> BOOL {
            wchar_t name[16];
            if ((GetWindowLongW(window, GWL_STYLE) & WS_CHILD) == 0 && IsWindowEnabled(window) && IsWindowVisible(window) &&
                GetClassNameW(window, name, 16) != 0 && wcscmp(name, L"#32770") == 0)
                for (HWND owner = GetWindow(window, GW_OWNER); owner != nullptr; owner = GetWindow(owner, GW_OWNER))
                    if (owner == reinterpret_cast<HWND>(data))
                    {
                        PostMessageW(window, WM_CLOSE, 0, 0);
                        break;
                    }
            return TRUE;
        };
        EnumThreadWindows(tid == 0 ? GetCurrentThreadId() : tid, close, reinterpret_cast<LPARAM>(parent));
    }
    void WINAPI LockMainWindow(BOOL lock, HWND, const wchar_t*) override
    {
        if (services_.parentWindow)
            EnableWindow(static_cast<HWND>(services_.parentWindow()), !lock);
    }

    BOOL WINAPI InstallWordBreakProc(HWND window) override { return plugincontrols::InstallWordBreak(window); }
    void WINAPI CreateSafeWaitWindow(const wchar_t* message, const wchar_t* caption, int delay, BOOL showCloseButton, HWND foreground) override
    {
        plugincontrols::SafeWait::Instance().Open(message != nullptr ? message : L"", caption != nullptr ? caption : L"Sally", delay,
                                                  showCloseButton != FALSE, foreground != nullptr ? foreground : GetForegroundWindow());
    }
    void WINAPI DestroySafeWaitWindow() override { plugincontrols::SafeWait::Instance().Close(); }
    void WINAPI ShowSafeWaitWindow(BOOL show) override { plugincontrols::SafeWait::Instance().Show(show != FALSE); }
    BOOL WINAPI GetSafeWaitWindowClosePressed() override { return plugincontrols::SafeWait::Instance().ClosePressed(); }
    void WINAPI SetSafeWaitWindowText(const wchar_t* message) override { plugincontrols::SafeWait::Instance().SetText(message != nullptr ? message : L""); }
    BOOL WINAPI GetFileIcon(const wchar_t* path, HICON* icon, int iconSize, BOOL fallback, BOOL defaultIsDir) override
    {
        return IconFound(icon, path != nullptr && *path != 0 ? plugincontrols::ShellIcon(path, nullptr, 0, IconPixels(iconSize)) : nullptr, iconSize,
                         fallback, defaultIsDir);
    }
    BOOL WINAPI GetFileIconFromPIDL(LPCITEMIDLIST pidl, HICON* icon, int iconSize, BOOL fallback, BOOL defaultIsDir) override
    {
        return IconFound(icon, pidl != nullptr ? plugincontrols::ShellIcon(nullptr, pidl, 0, IconPixels(iconSize)) : nullptr, iconSize, fallback,
                         defaultIsDir);
    }
    HICON WINAPI GetSalamanderIcon(int icon, int iconSize) override
    {
        const bool folder = icon == SALICON_DIRECTORY || icon == SALICON_UPDIR;
        const wchar_t* like = icon == SALICON_EXECUTABLE ? L"x.exe" : icon == SALICON_ARCHIVE ? L"x.zip" : icon == SALICON_ASSOCIATED ? L"x.txt" : L"x";
        return plugincontrols::ShellIcon(like, nullptr, folder ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL, IconPixels(iconSize));
    }
    void WINAPI GetFocusedItemMenuPos(POINT* pos) override
    {
        if (pos != nullptr)
            GetCursorPos(pos);
    }

#endif
    int WINAPI GetPanelTopIndex(int panel) override { return services_.topItem ? services_.topItem(panel) : 0; }
#ifdef _WIN32
    void WINAPI CallPluginOperationFromDisk(int panel, SalPluginOperationFromDisk callback, void* param) override;
#endif
    void WINAPI GetPanelEnumFilesParams(int panel, int* source, int* index) override
    {
        int from = -1, at = -1;
        if (services_.viewerSource)
            TryOnUiThread([&] { return services_.viewerSource(panel, {}, from, at); });
        if (source != nullptr)
            *source = from;
        if (index != nullptr)
            *index = at;
    }
    BOOL WINAPI IsFileEnumSourcePanel(int source, int* panel) override
    {
        const int shown = services_.viewerSourcePanel ? TryOnUiThread([&] { return services_.viewerSourcePanel(source); }).value_or(0) : 0;
        if (shown != 0 && panel != nullptr)
            *panel = shown;
        return shown != 0;
    }
    BOOL WINAPI GetNextFileNameForViewer(int source, int* index, const wchar_t* last, BOOL preferSelected, BOOL onlyAssociated,
                                         CSalamanderStringBuffer* fileName, BOOL* noMoreFiles, BOOL* srcBusy) override
    {
        return ViewerStep(false, source, index, last, preferSelected, onlyAssociated, fileName, noMoreFiles, srcBusy);
    }
    BOOL WINAPI GetPreviousFileNameForViewer(int source, int* index, const wchar_t* last, BOOL preferSelected, BOOL onlyAssociated,
                                             CSalamanderStringBuffer* fileName, BOOL* noMoreFiles, BOOL* srcBusy) override
    {
        return ViewerStep(true, source, index, last, preferSelected, onlyAssociated, fileName, noMoreFiles, srcBusy);
    }
    BOOL WINAPI IsFileNameForViewerSelected(int source, int, const wchar_t* file, BOOL* isSelected, BOOL* srcBusy) override
    {
        const std::optional<bool> selected = ViewerSelected(source, file, {}, srcBusy);
        if (isSelected != nullptr)
            *isSelected = selected.value_or(false);
        return selected.has_value();
    }
    BOOL WINAPI SetSelectionOnFileNameForViewer(int source, int, const wchar_t* file, BOOL select, BOOL* srcBusy) override
    {
        return ViewerSelected(source, file, select != FALSE, srcBusy).has_value();
    }
    void WINAPI PostPluginMenuChanged() override
    {
        if (later && rebuildMenu)
            later([this] { rebuildMenu(); });
    }
    std::function<void()> rebuildMenu;
    std::function<std::wstring()> viewerMasks;
    BOOL WINAPI LookForSubTexts(CSalamanderStringBuffer* text, CSalamanderTextRangeBuffer* varPlacements) override
    {
        std::wstring parsed;
        std::vector<sally::unicode::WideTextRange> parts;
        if (text == nullptr || varPlacements == nullptr || !sally::plugin_abi::ReadStringBuffer(*text, parsed) ||
            !sally::unicode::TakeTextMarkers(parsed, parts))
            return FALSE;
        std::vector<CSalamanderTextRange> ranges;
        for (const sally::unicode::WideTextRange& part : parts)
            ranges.push_back({static_cast<DWORD>(part.Offset), static_cast<DWORD>(part.Length)});
        return sally::plugin_abi::WriteTextAndRanges(*text, *varPlacements, parsed, ranges) ? TRUE : FALSE;
    }
    BOOL WINAPI ExpandPluralBytesFilesDirs(const CQuadWord& bytes, int files, int dirs, BOOL useSubTexts, CSalamanderStringBuffer* text) override
    {
        CSalamanderStringBufferOwner number;
        std::wstring shown;
        if (text == nullptr || !number.IsValid() || !NumberToStr(bytes, number.Buffer()) || !number.GetValue(shown))
            return FALSE;
        return sally::plugin_abi::WriteStringBuffer(
            *text, ExpandPluralBytesCountsW(bytes.Value, shown, files, dirs,
                                            Text(useSubTexts ? IDS_PLURAL_X_BYTES_Y_SEL_FILES2 : IDS_PLURAL_X_BYTES_Y_SEL_FILES).c_str(),
                                            Text(useSubTexts ? IDS_PLURAL_X_BYTES_Y_SEL_DIRS2 : IDS_PLURAL_X_BYTES_Y_SEL_DIRS).c_str(),
                                            Text(useSubTexts ? IDS_PLURAL_X_BYTES_Y_SEL_FILES_Z_SEL_DIRS2 : IDS_PLURAL_X_BYTES_Y_SEL_FILES_Z_SEL_DIRS).c_str()));
    }

    BOOL WINAPI GetStdHistoryValues(int historyID, wchar_t*** historyArr, int* historyItemsCount) override
    {
        const std::vector<std::wstring>* kept =
            historyArr != nullptr && historyItemsCount != nullptr && services_.history ? services_.history(historyID) : nullptr;
        if (kept == nullptr)
            return FALSE;
        History& history = histories_[historyID];
        history.Take(*kept);
        *historyArr = history.pointers.data();
        *historyItemsCount = static_cast<int>(HistorySize);
        return TRUE;
    }
    void WINAPI AddValueToStdHistoryValues(wchar_t** historyArr, int, const wchar_t* value, BOOL caseSensitive) override
    {
        for (auto& [id, history] : histories_)
        {
            std::vector<std::wstring>* kept = history.pointers.data() == historyArr && services_.history ? services_.history(id) : nullptr;
            if (kept == nullptr || value == nullptr || *value == 0)
                continue;
            const std::wstring added = value;
            kept->erase(std::remove_if(kept->begin(), kept->end(),
                                       [&](const std::wstring& old) {
                                           return (caseSensitive ? wcscmp(old.c_str(), added.c_str()) : _wcsicmp(old.c_str(), added.c_str())) == 0;
                                       }),
                        kept->end());
            kept->insert(kept->begin(), added);
            if (kept->size() > HistorySize)
                kept->resize(HistorySize);
            history.Take(*kept);
        }
    }
    void WINAPI LoadComboFromStdHistoryValues(HWND combo, wchar_t** historyArr, int historyItemsCount) override
    {
        SendMessageW(combo, CB_RESETCONTENT, 0, 0);
        for (int i = 0; historyArr != nullptr && i < historyItemsCount && historyArr[i] != nullptr; i++)
            SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(historyArr[i]));
    }

    BOOL WINAPI AddPluginFSTimer(int timeout, CPluginFSInterfaceAbstract* timerOwner, DWORD timerParam) override
    {
        if (timerOwner == nullptr || !fsTimer)
            return FALSE;
        auto timer = std::make_shared<QTimer>();
        timer->setSingleShot(true);
        QObject::connect(timer.get(), &QTimer::timeout, timer.get(), [this, raw = timer.get()] {
            const auto at = std::find_if(timers_.begin(), timers_.end(), [raw](const FsTimer& t) { return t.timer.get() == raw; });
            if (at == timers_.end())
                return;
            if (busy && busy())
                return raw->start(50);
            const FsTimer due = *at;
            timers_.erase(at);
            fsTimer(due.owner, due.param);
        });
        timers_.push_back({timer, timerOwner, timerParam});
        timer->start(std::max(0, timeout));
        return TRUE;
    }
    int WINAPI KillPluginFSTimer(CPluginFSInterfaceAbstract* timerOwner, BOOL allTimers, DWORD timerParam) override
    {
        const size_t before = timers_.size();
        timers_.erase(std::remove_if(timers_.begin(), timers_.end(),
                                     [&](const FsTimer& t) { return t.owner == timerOwner && (allTimers || t.param == timerParam); }),
                      timers_.end());
        return static_cast<int>(before - timers_.size());
    }
    std::function<void(CPluginFSInterfaceAbstract* owner, DWORD param)> fsTimer;
    std::function<void(std::function<void()>)> later;
    std::function<bool()> busy;
    void WINAPI FocusNameInPanel(int panel, const wchar_t* path, const wchar_t* name) override
    {
        if (services_.focusName && path != nullptr && name != nullptr)
            services_.focusName(panel, path, name);
    }
    BOOL WINAPI SalamanderIsNotBusy(DWORD* lastIdleTime) override
    {
        const auto free = [lastIdleTime] {
            if (lastIdleTime != nullptr)
                *lastIdleTime = IdleState::since;
            return IdleState::idle.load();
        };
        if (free())
            return TRUE;
        if (QThread::currentThread() == QCoreApplication::instance()->thread())
            return IdleState::beforeWake.load() && !(busy && busy()) && QGuiApplication::modalWindow() == nullptr ? TRUE
                                                                                                                 : FALSE;
        Sleep(100);
        return free();
    }
    CSalamanderCryptAbstract* WINAPI GetSalamanderCrypt() override { return QtPluginCrypt(); }
#ifdef _WIN32
    DWORD WINAPI GetImageListColorFlags() override { return ILC_COLOR32; }
#endif
    void WINAPI SetPluginUsesPasswordManager() override
    {
        if (menuOwner)
            menuOwner().usesPasswordManager = true;
    }
    CSalamanderPasswordManagerAbstract* WINAPI GetSalamanderPasswordManager() override
    {
        return services_.passwords != nullptr ? &passwordManager_ : nullptr;
    }
    BOOL WINAPI NumberToStr(const CQuadWord& number, CSalamanderStringBuffer* text) override
    {
        if (text == nullptr)
            return FALSE;
        const std::wstring grouped = PaneGroupedNumber(number.Value, QtPlatformCellFormats(L"", L"", {}).thousands);
        return sally::plugin_abi::WriteStringBuffer(*text, grouped) ? TRUE : FALSE;
    }
    BOOL WINAPI LoadStr(HINSTANCE module, int resID, CSalamanderStringBuffer* text) override
    {
        if (text == nullptr)
            return FALSE;
        std::wstring s;
        const SalLanguageServices* languages = SalGetLanguageServices();
        const wchar_t* catalogText = nullptr;
        size_t length = 0;
        if (languages != nullptr && languages->String(module, static_cast<uint32_t>(resID), &catalogText, &length) && catalogText != nullptr)
            s.assign(catalogText, length);
        return sally::plugin_abi::WriteStringBuffer(*text, s) ? TRUE : FALSE;
    }
    void WINAPI SetHelpFileName(const wchar_t* chmName) override { helpFile_ = chmName != nullptr ? chmName : L""; }
    BOOL WINAPI OpenHtmlHelp(HWND, CHtmlHelpCommand command, DWORD_PTR dwData, BOOL quiet) override
    {
        WebHelpRequest request;
        if (helpFile_.empty() || !WebHelpRequestForCommand(command, request) || !services_.openManual)
            return FALSE;
        return services_.openManual(helpFile_, static_cast<int>(request), static_cast<unsigned long>(dwData), quiet != FALSE)
                   ? TRUE
                   : FALSE;
    }
    BOOL WINAPI OpenHtmlHelpForSalamander(HWND, CHtmlHelpCommand command, DWORD_PTR dwData, BOOL quiet) override
    {
        WebHelpRequest request;
        if (!WebHelpRequestForCommand(command, request) || !services_.openManual)
            return FALSE;
        unsigned long topic = 0;
        if (request == WebHelpRequest::Topic)
        {
            if (dwData != HTMLHELP_SALID_PWDMANAGER)
                return FALSE;
            topic = IDH_PWDMANAGER;
        }
        return services_.openManual(std::wstring(), static_cast<int>(request), topic, quiet != FALSE) ? TRUE : FALSE;
    }
    void WINAPI MultiMonCenterWindow(HWND window, HWND by, BOOL) override
    {
#ifdef _WIN32
        RECT r{}, o{};
        if (window == nullptr || !GetWindowRect(window, &r))
            return;
        HWND owner = by != nullptr ? by : Parent();
        if (owner == nullptr || !GetWindowRect(owner, &o))
            return;
        SetWindowPos(window, nullptr, o.left + ((o.right - o.left) - (r.right - r.left)) / 2,
                     o.top + ((o.bottom - o.top) - (r.bottom - r.top)) / 2, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
#else
        (void)window;
        (void)by;
#endif
    }

    void PluginCallOver()
    {
        retired_.clear();
        for (Panel& p : panels_)
            p.own.clear();
    }
    std::function<std::vector<CFileData*>(int panel, const std::vector<QtPluginPanelItem>& items)> ownRecords;
    std::function<void*(int panel)> ownFsData;

private:
    HWND Parent() const { return services_.parentWindow ? static_cast<HWND>(services_.parentWindow()) : nullptr; }
    struct Panel
    {
        bool valid = false;
        QtPluginPanelState state;
        std::vector<CFileData> data;
        std::vector<CFileData*> own;
    };
    BOOL PathChanged(int panel, const wchar_t* path, int* failReason, int top, const wchar_t* focusName, bool diskOnly)
    {
        const int reason = services_.changePanelPath && path != nullptr
                               ? services_.changePanelPath(panel, path, focusName != nullptr ? focusName : L"", top, diskOnly)
                               : CHPPFR_INVALIDPATH;
        if (failReason != nullptr)
            *failReason = reason;
        return reason == CHPPFR_SUCCESS;
    }
    int ItemOf(int panel, const CFileData* file) const
    {
        const std::vector<CFileData*>& own = panels_[Slot(panel)].own;
        if (const auto at = std::find(own.begin(), own.end(), file); at != own.end())
            return static_cast<int>(at - own.begin());
        const std::vector<CFileData>& data = panels_[Slot(panel)].data;
        return !data.empty() && file >= data.data() && file < data.data() + data.size() ? static_cast<int>(file - data.data()) : -1;
    }
    static size_t Slot(int panel) { return panel >= 0 && panel <= 4 ? static_cast<size_t>(panel) : 0; }
    static bool SameListing(const QtPluginPanelState& a, const QtPluginPanelState& b)
    {
        return a.path == b.path && a.archiveOffset == b.archiveOffset && a.items.size() == b.items.size() &&
               std::equal(a.items.begin(), a.items.end(), b.items.begin(), [](const QtPluginPanelItem& x, const QtPluginPanelItem& y) {
                   return x.dir == y.dir && x.extOffset == y.extOffset && x.name == y.name && x.dosName == y.dosName;
               });
    }
    bool Snapshot(int panel)
    {
        Panel& p = panels_[Slot(panel)];
        QtPluginPanelState now;
        const bool known = services_.panelState && services_.panelState(panel, now);
        const bool same = known && p.valid && SameListing(p.state, now);
        if (!same)
        {
            if (p.valid)
                retired_.push_back(std::move(p));
            p = Panel();
            if (!known)
                return false;
            p.state = std::move(now);
        }
        else
        {
            p.state.focused = now.focused;
            p.state.focusedUpDir = now.focusedUpDir;
            p.state.left = now.left;
            for (size_t i = 0; i < now.items.size(); i++)
            {
                QtPluginPanelItem& item = p.state.items[i];
                item.selected = now.items[i].selected;
                item.size = now.items[i].size;
                item.lastWrite = now.items[i].lastWrite;
                item.attributes = now.items[i].attributes;
            }
        }
        p.valid = true;
        p.data.resize(p.state.items.size());
        for (size_t i = 0; i < p.state.items.size(); i++)
        {
            QtPluginPanelItem& item = p.state.items[i];
            CFileData& d = p.data[i];
            d = CFileData();
            d.Name = item.name.data();
            d.NameLen = static_cast<DWORD>(item.name.size());
            d.Ext = d.Name + std::min(item.extOffset, item.name.size());
            d.DosName = item.dosName.empty() ? nullptr : item.dosName.data();
            d.Size = CQuadWord(static_cast<DWORD>(item.size), static_cast<DWORD>(item.size >> 32));
            d.Attr = item.attributes;
            d.LastWrite.dwLowDateTime = static_cast<DWORD>(item.lastWrite);
            d.LastWrite.dwHighDateTime = static_cast<DWORD>(item.lastWrite >> 32);
            d.Selected = item.selected ? 1 : 0;
        }
        p.own.clear();
        if (p.state.pluginFs && ownRecords)
            p.own = ownRecords(panel, p.state.items);
        for (size_t i = 0; i < p.own.size(); i++)
            p.own[i]->Selected = p.state.items[i].selected ? 1 : 0;
        return true;
    }
    struct SallyCommand
    {
        int salCmd;
        unsigned command;
        std::uint32_t text;
        int type;
    };
    static constexpr SallyCommand SallyCommands[] = {
        {SALCMD_VIEW, CM_VIEW, IDS_MENU_FILES_VIEW, sctyForFocusedFile},
        {SALCMD_ALTVIEW, CM_ALTVIEW, IDS_MENU_FILES_ALTVIEW, sctyForFocusedFile},
        {SALCMD_VIEWWITH, CM_VIEW_WITH, IDS_SALCMD_VIEWWITH, sctyForFocusedFile},
        {SALCMD_EDIT, CM_EDIT, IDS_MENU_FILES_EDIT, sctyForFocusedFile},
        {SALCMD_EDITWITH, CM_EDIT_WITH, IDS_SALCMD_EDITWITH, sctyForFocusedFile},
        {SALCMD_OPEN, CM_OPEN, IDS_SALCMD_OPEN, sctyForFocusedFileOrDirectory},
        {SALCMD_QUICKRENAME, CM_RENAMEFILE, IDS_MENU_FILES_RENAME, sctyForFocusedFileOrDirectory},
        {SALCMD_COPY, CM_COPYFILES, IDS_MENU_FILES_COPY, sctyForSelectedFilesAndDirectories},
        {SALCMD_MOVE, CM_MOVEFILES, IDS_MENU_FILES_MOVE, sctyForSelectedFilesAndDirectories},
        {SALCMD_EMAIL, CM_EMAILFILES, IDS_MENU_FILES_EMAIL, sctyForSelectedFilesAndDirectories},
        {SALCMD_DELETE, CM_DELETEFILES, IDS_MENU_FILES_DELETE, sctyForSelectedFilesAndDirectories},
        {SALCMD_PROPERTIES, CM_PROPERTIES, IDS_MENU_FILES_PROPERTIES, sctyForSelectedFilesAndDirectories},
        {SALCMD_CHANGECASE, CM_CHANGECASE, IDS_MENU_FILES_CHANGECASE, sctyForSelectedFilesAndDirectories},
        {SALCMD_CHANGEATTRS, CM_CHANGEATTR, IDS_MENU_FILES_CHANGEATTR, sctyForSelectedFilesAndDirectories},
        {SALCMD_OCCUPIEDSPACE, CM_OCCUPIEDSPACE, IDS_MENU_CMD_OCCUPIED, sctyForSelectedFilesAndDirectories},
        {SALCMD_EDITNEWFILE, CM_EDITNEW, IDS_MENU_FILES_EDITNEW, sctyForCurrentPath},
        {SALCMD_REFRESH, CM_ACTIVEREFRESH, IDS_MENU_LEFT_REFRESH, sctyForCurrentPath},
        {SALCMD_CREATEDIRECTORY, CM_CREATEDIR, IDS_MENU_CMD_CREATEDIR, sctyForCurrentPath},
        {SALCMD_DRIVEINFO, CM_DRIVEINFO, IDS_MENU_CMD_DRIVEINFO, sctyForCurrentPath},
        {SALCMD_CALCDIRSIZES, CM_CALCDIRSIZES, IDS_MENU_CMD_CALCDIRSIZES, sctyForCurrentPath},
        {SALCMD_DISCONNECT, CM_DISCONNECTNET, IDS_MENU_CMD_DISCONNECTNET, sctyForConnectedDrivesAndFS}};
    BOOL ReadCommand(const SallyCommand& row, CSalamanderStringBuffer* name, BOOL* enabled, int* type)
    {
        const QCoreApplication* app = QCoreApplication::instance();
        if (app == nullptr || QThread::currentThread() != app->thread() || !services_.text || !services_.commandState)
            return FALSE;
        std::wstring label = services_.text(row.text);
        const bool runs = services_.commandState(row.command, label);
        if (name != nullptr && !sally::plugin_abi::WriteStringBuffer(*name, label))
            return FALSE;
        if (enabled != nullptr)
            *enabled = runs ? TRUE : FALSE;
        if (type != nullptr)
            *type = row.type;
        return TRUE;
    }

    const CFileData* Item(int panel, size_t i, BOOL* isDir)
    {
        Panel& p = panels_[Slot(panel)];
        if (i >= p.data.size())
            return nullptr;
        if (isDir != nullptr)
            *isDir = p.state.items[i].dir ? TRUE : FALSE;
        return i < p.own.size() ? p.own[i] : &p.data[i];
    }
#ifdef _WIN32
    int Compared(const wchar_t* s1, int l1, const wchar_t* s2, int l2, BOOL ignoreCase, bool logical, BOOL* equal) const
    {
        s1 = s1 != nullptr ? s1 : L"";
        s2 = s2 != nullptr ? s2 : L"";
        l1 = l1 < 0 ? static_cast<int>(wcslen(s1)) : l1;
        l2 = l2 < 0 ? static_cast<int>(wcslen(s2)) : l2;
        if (!logical)
            return WideICmpEx(s1, l1, s2, l2);
        const ConfigPanelsValues panels = PluginSettings::Now(services_).panels;
        CWideCollationOptions options;
        options.UsesLocale = panels.sortUsesLocale;
        options.DetectNumbers = panels.sortDetectNumbers;
        if (equal != nullptr)
            *equal = FALSE;
        return StrCmpLogicalExW(s1, l1, s2, l2, equal, ignoreCase, options);
    }
    bool VariableError(HWND parent, const sally::unicode::WideVarError& error, bool ask)
    {
        const std::wstring said = sally::usermenu::ErrorText(error, [this](std::uint32_t id) { return Text(id); });
        if (parent == nullptr || said.empty() || !services_.salMessageBox)
            return true;
        return OnUiThread([&] {
                   return services_.salMessageBox(parent, said, Text(IDS_ERRORTITLE), (ask ? MB_OKCANCEL : MB_OK) | MB_ICONEXCLAMATION);
               }) == IDOK;
    }
    static int IconPixels(int iconSize) { return iconSize == SALICONSIZE_48 ? 48 : iconSize == SALICONSIZE_32 ? 32 : 16; }
    BOOL IconFound(HICON* to, HICON icon, int iconSize, BOOL fallback, BOOL defaultIsDir)
    {
        if (icon == nullptr && fallback)
            icon = GetSalamanderIcon(defaultIsDir ? SALICON_DIRECTORY : SALICON_NONASSOCIATED, iconSize);
        if (to != nullptr)
            *to = icon;
        else if (icon != nullptr)
            DestroyIcon(icon);
        return to != nullptr && icon != nullptr;
    }
    static std::wstring MountPoint(const wchar_t* path)
    {
        std::wstring mount(wcslen(path) + 2, L'\0');
        if (!GetVolumePathNameW(path, mount.data(), static_cast<DWORD>(mount.size())))
            return ::GetRootPath(path);
        mount.resize(wcslen(mount.c_str()));
        return mount;
    }
#endif
    BOOL ViewerStep(bool previous, int source, int* index, const wchar_t* last, BOOL preferSelected, BOOL onlyAssociated,
                    CSalamanderStringBuffer* fileName, BOOL* noMoreFiles, BOOL* srcBusy)
    {
        std::wstring file;
        const std::wstring current = last != nullptr ? last : L"", masks = onlyAssociated && viewerMasks ? viewerMasks() : L"*.*";
        const std::optional<int> answer =
            index != nullptr && fileName != nullptr && services_.viewerStep
                ? TryOnUiThread([&] { return services_.viewerStep(source, previous, preferSelected != FALSE, masks, current, *index, file); })
                : -1;
        if (noMoreFiles != nullptr)
            *noMoreFiles = answer == 0;
        if (srcBusy != nullptr)
            *srcBusy = !answer;
        return answer == 1 && sally::plugin_abi::WriteStringBuffer(*fileName, file);
    }
    std::optional<bool> ViewerSelected(int source, const wchar_t* file, std::optional<bool> select, BOOL* srcBusy)
    {
        if (srcBusy != nullptr)
            *srcBusy = FALSE;
        if (file == nullptr || !services_.viewerSelected)
            return {};
        const auto answer = TryOnUiThread([&] { return services_.viewerSelected(source, file, select); });
        if (srcBusy != nullptr)
            *srcBusy = !answer;
        return answer.value_or(std::nullopt);
    }
    static constexpr size_t HistorySize = 20;
    struct History
    {
        std::vector<std::wstring> texts;
        std::vector<wchar_t*> pointers;
        void Take(const std::vector<std::wstring>& from)
        {
            texts.assign(from.begin(), from.begin() + static_cast<std::ptrdiff_t>(std::min(from.size(), HistorySize)));
            pointers.resize(HistorySize);
            for (size_t i = 0; i < HistorySize; i++)
                pointers[i] = i < texts.size() ? texts[i].data() : nullptr;
        }
    };
    std::map<int, History> histories_;
    struct FsTimer
    {
        std::shared_ptr<QTimer> timer;
        CPluginFSInterfaceAbstract* owner;
        DWORD param;
    };
    std::vector<FsTimer> timers_;
    const QtPluginHostServices& services_;
    std::wstring helpFile_;
    HostPasswordManager passwordManager_;
    Panel panels_[5];
    std::vector<Panel> retired_;
};

class HostIconList final : public CGUIIconListDefaults
{
public:
    bool LoadStrip(const QImage& image, int width)
    {
        if (image.isNull() || width <= 0 || image.width() % width != 0)
            return false;
        size_ = width;
        images.clear();
        for (int i = 0; i < image.width(); i += width)
            images.push_back(image.copy(i, 0, width, image.height()));
        return true;
    }
    BOOL WINAPI CreateFromRawPNG(const void* data, DWORD length, int width) override
    {
        if (!data || !length || length > static_cast<DWORD>((std::numeric_limits<int>::max)()))
            return FALSE;
        return LoadStrip(QImage::fromData(static_cast<const uchar*>(data), static_cast<int>(length), "PNG"), width);
    }
#ifdef _WIN32
    BOOL WINAPI CreateFromPNG(HINSTANCE module, LPCWSTR name, int width) override
    {
        const HRSRC resource = FindResourceW(module, name, MAKEINTRESOURCEW(10));
        const HGLOBAL bytes = resource ? LoadResource(module, resource) : nullptr;
        return bytes && CreateFromRawPNG(LockResource(bytes), SizeofResource(module, resource), width);
    }
#endif
    BOOL WINAPI Create(int imageWidth, int imageHeight, int imageCount) override
    {
        if (imageWidth <= 0 || imageHeight <= 0 || imageCount < 0)
            return FALSE;
        size_ = imageWidth;
        images.assign(static_cast<size_t>(imageCount), QImage());
        return TRUE;
    }
    BOOL WINAPI CreateAsCopy(const CGUIIconListAbstract* iconList, BOOL grayscale) override
    {
        const auto* from = static_cast<const HostIconList*>(iconList);
        if (from == nullptr)
            return FALSE;
        size_ = from->size_;
        images = from->images;
        if (grayscale)
            for (QImage& image : images)
            {
                image = image.convertToFormat(QImage::Format_ARGB32);
                for (int y = 0; y < image.height(); y++)
                    for (auto *pixel = reinterpret_cast<QRgb*>(image.scanLine(y)), *end = pixel + image.width(); pixel != end; pixel++)
                    {
                        const int gray = qGray(*pixel);
                        *pixel = qRgba(gray, gray, gray, qAlpha(*pixel));
                    }
            }
        return TRUE;
    }
    BOOL WINAPI ReplaceIcon(int index, HICON hIcon) override
    {
        if (index < 0 || index >= static_cast<int>(images.size()) || hIcon == nullptr)
            return FALSE;
#ifdef _WIN32
        SalIconPixels pixels;
        if (!QtReadPluginIcon(reinterpret_cast<std::uintptr_t>(hIcon), size_, pixels))
            return FALSE;
        if (!pixels.HasAlpha())
            for (size_t i = 0; i < pixels.argb.size(); ++i)
                pixels.argb[i] = pixels.mask[i] ? 0 : (pixels.argb[i] | 0xff000000u);
        images[static_cast<size_t>(index)] = QImage(reinterpret_cast<const uchar*>(pixels.argb.data()), size_, size_,
                                                    QImage::Format_ARGB32)
                                                 .copy();
        return TRUE;
#else
        return FALSE;
#endif
    }
    HICON WINAPI GetIcon(int index) override
    {
        if (index < 0 || index >= static_cast<int>(images.size()) || images[static_cast<size_t>(index)].isNull())
            return nullptr;
#ifdef _WIN32
        return images[static_cast<size_t>(index)].toHICON();
#else
        return nullptr;
#endif
    }
    std::vector<std::uint8_t> SaveStrip() const
    {
        if (images.empty() || images.size() > static_cast<size_t>((std::numeric_limits<int>::max)() / 16))
            return {};
        QImage strip(static_cast<int>(images.size()) * 16, 16, QImage::Format_ARGB32);
        strip.fill(Qt::transparent);
        QPainter painter(&strip);
        for (size_t i = 0; i < images.size(); ++i)
            painter.drawImage(QRect(static_cast<int>(i) * 16, 0, 16, 16), images[i]);
        painter.end();
        QBuffer buffer;
        if (!buffer.open(QIODevice::WriteOnly) || !strip.save(&buffer, "PNG"))
        {
            qWarning("Cannot encode plugin icon strip");
            return {};
        }
        const auto& bytes = buffer.data();
        return {bytes.begin(), bytes.end()};
    }
    std::vector<QImage> images;

private:
    int size_ = 16;
};

class HostStaticText;
std::map<HWND, HostStaticText*>& PaintedStatics()
{
    static std::map<HWND, HostStaticText*> statics;
    return statics;
}
LRESULT CALLBACK HostStaticTextProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

class HostStaticText final : public CGUIStaticTextAbstract
{
public:
    HostStaticText(HWND window, DWORD flags) : window_(window), flags_(flags)
    {
        if ((flags_ & STF_BOLD) != 0)
        {
#ifdef _WIN32
            LOGFONTW font = {};
            if (GetObjectW(reinterpret_cast<HFONT>(SendMessageW(window_, WM_GETFONT, 0, 0)), sizeof(font), &font) != 0)
            {
                font.lfWeight = FW_BOLD;
                bold_ = CreateFontIndirectW(&font);
                SendMessageW(window_, WM_SETFONT, reinterpret_cast<WPARAM>(bold_), TRUE);
            }
#else
            SetPluginStaticBold(window_);
#endif
        }
        if ((flags_ & (STF_PATH_ELLIPSIS | STF_END_ELLIPSIS)) == 0)
            return;
        auto previous = PaintedStatics().find(window_);
        if (previous != PaintedStatics().end())
        {
            original_ = previous->second->original_;
            previous->second = this;
            return;
        }
        PaintedStatics()[window_] = this;
        original_ = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(window_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(HostStaticTextProc)));
    }
    ~HostStaticText()
    {
        auto found = PaintedStatics().find(window_);
        if (found != PaintedStatics().end() && found->second == this)
            PaintedStatics().erase(found);
#ifdef _WIN32
        if (bold_ != nullptr)
            DeleteObject(bold_);
#endif
    }
    LRESULT Proc(UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == WM_PAINT)
        {
            RECT r;
            PAINTSTRUCT ps;
            GetClientRect(window_, &r);
            HDC dc = BeginPaint(window_, &ps);
            HBRUSH face = CreateSolidBrush(GetSysColor(COLOR_BTNFACE));
            if (face != nullptr)
            {
                FillRect(dc, &r, face);
                DeleteObject(face);
            }
            HFONT font = reinterpret_cast<HFONT>(SendMessageW(window_, WM_GETFONT, 0, 0));
            HGDIOBJ old = SelectObject(dc, font);
            SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
            const int mode = SetBkMode(dc, TRANSPARENT);
            const UINT fit = (flags_ & STF_PATH_ELLIPSIS) != 0 ? DT_PATH_ELLIPSIS : DT_END_ELLIPSIS;
            const int length = GetWindowTextLengthW(window_);
            std::vector<wchar_t> shown(static_cast<size_t>(length > 0 ? length : 0) + 1, L'\0');
            const int got = GetWindowTextW(window_, shown.data(), static_cast<int>(shown.size()));
            DrawTextW(dc, shown.data(), got, &r, DT_SINGLELINE | DT_NOPREFIX | DT_LEFT | fit);
            SetBkMode(dc, mode);
            SelectObject(dc, old);
            EndPaint(window_, &ps);
            return 0;
        }
        return original_ != nullptr ? CallWindowProcW(original_, window_, message, wParam, lParam)
                                    : DefWindowProcW(window_, message, wParam, lParam);
    }
    BOOL WINAPI SetText(const wchar_t* text) override
    {
        text_ = text != nullptr ? text : L"";
        return SetWindowTextW(window_, text_.c_str());
    }
    const wchar_t* WINAPI GetText() override { return text_.c_str(); }
    void WINAPI SetPathSeparator(wchar_t) override {}
    BOOL WINAPI SetToolTipText(const wchar_t*) override { return TRUE; }
    void WINAPI SetToolTip(HWND, DWORD) override {}

private:
    HWND window_;
    DWORD flags_ = 0;
    WNDPROC original_ = nullptr;
    std::wstring text_;
#ifdef _WIN32
    HFONT bold_ = nullptr;
#endif
};

LRESULT CALLBACK HostStaticTextProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    auto found = PaintedStatics().find(window);
    return found != PaintedStatics().end() ? found->second->Proc(message, wParam, lParam)
                                           : DefWindowProcW(window, message, wParam, lParam);
}

#ifndef _WIN32
class HostColorArrowButton final : public CGUIColorArrowButtonAbstract
{
public:
    HostColorArrowButton(HWND window, BOOL arrow) : window_(window)
    {
        SetPluginColorButton(window, arrow != FALSE);
        SetColor(text_, background_);
    }
    void WINAPI SetColor(COLORREF textColor, COLORREF bkgndColor) override
    {
        text_ = textColor & 0x00FFFFFF, background_ = bkgndColor & 0x00FFFFFF;
        SetPluginColorSample(window_, text_, background_);
    }
    void WINAPI SetTextColor(COLORREF textColor) override { SetColor(textColor, background_); }
    void WINAPI SetBkgndColor(COLORREF bkgndColor) override { SetColor(text_, bkgndColor); }
    COLORREF WINAPI GetTextColor() override { return text_; }
    COLORREF WINAPI GetBkgndColor() override { return background_; }

private:
    HWND window_;
    COLORREF text_ = 0, background_ = 0x00FFFFFF;
};
#endif

class HostButton final : public CGUIButtonAbstract
{
public:
    BOOL WINAPI SetToolTipText(const wchar_t*) override { return FALSE; }
    void WINAPI SetToolTip(HWND, DWORD) override {}
};

#ifdef _WIN32
struct HostMenuKey
{
    QEvent::Type type = QEvent::None;
    int key = 0;
    Qt::KeyboardModifiers modifiers;
    QString text;
    bool repeat = false;
    quint64 time = 0;

    static bool IsKey(UINT message)
    {
        return message == WM_KEYDOWN || message == WM_SYSKEYDOWN || message == WM_KEYUP || message == WM_SYSKEYUP;
    }
    static bool IsCharacter(UINT message)
    {
        return message == WM_CHAR || message == WM_SYSCHAR || message == WM_DEADCHAR || message == WM_SYSDEADCHAR;
    }
    static HostMenuKey Of(const MSG& message)
    {
        static const std::pair<int, int> known[] = {
            {VK_MENU, Qt::Key_Alt}, {VK_CONTROL, Qt::Key_Control}, {VK_SHIFT, Qt::Key_Shift}, {VK_ESCAPE, Qt::Key_Escape},
            {VK_RETURN, Qt::Key_Return}, {VK_LEFT, Qt::Key_Left}, {VK_RIGHT, Qt::Key_Right}, {VK_UP, Qt::Key_Up},
            {VK_DOWN, Qt::Key_Down}, {VK_HOME, Qt::Key_Home}, {VK_END, Qt::Key_End}, {VK_PRIOR, Qt::Key_PageUp},
            {VK_NEXT, Qt::Key_PageDown}, {VK_TAB, Qt::Key_Tab}, {VK_SPACE, Qt::Key_Space}, {VK_APPS, Qt::Key_Menu},
            {VK_F10, Qt::Key_F10}};
        HostMenuKey k;
        const bool down = message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN;
        k.type = down ? QEvent::KeyPress : QEvent::KeyRelease;
        k.time = message.time;
        k.repeat = down && (message.lParam & 0x40000000) != 0;
        k.modifiers.setFlag(Qt::ShiftModifier, GetKeyState(VK_SHIFT) < 0);
        k.modifiers.setFlag(Qt::ControlModifier, GetKeyState(VK_CONTROL) < 0);
        k.modifiers.setFlag(Qt::AltModifier, GetKeyState(VK_MENU) < 0);
        const UINT vk = static_cast<UINT>(message.wParam);
        for (const auto& [from, to] : known)
            if (static_cast<UINT>(from) == vk)
            {
                k.key = to;
                return k;
            }
        if (vk >= VK_F1 && vk <= VK_F24)
        {
            k.key = Qt::Key_F1 + static_cast<int>(vk - VK_F1);
            return k;
        }
        k.key = static_cast<int>(MapVirtualKeyW(vk, MAPVK_VK_TO_CHAR) & 0x7FFF);
        BYTE state[256];
        if (down && GetKeyboardState(state))
        {
            state[VK_MENU] = state[VK_LMENU] = state[VK_RMENU] = state[VK_CONTROL] = state[VK_LCONTROL] = state[VK_RCONTROL] = 0;
            wchar_t text[4] = {};
            if (ToUnicode(vk, (message.lParam >> 16) & 0xFF, state, text, 4, 0x4) == 1)
                k.text = QString(QChar(text[0]));
        }
        return k;
    }
    void Send(QObject* target) const
    {
        QKeyEvent event(type, key, modifiers, text, repeat);
        event.setTimestamp(time);
        QCoreApplication::sendEvent(target, &event);
    }
};

#endif

const QtPluginHostServices*& MenuServices()
{
    static const QtPluginHostServices* services = nullptr;
    return services;
}

struct HostServicesScope
{
    explicit HostServicesScope(const QtPluginHostServices* services) { MenuServices() = services; }
};

QImage HostListImage(HIMAGELIST list, int index)
{
#ifdef _WIN32
    HICON icon = ImageList_GetIcon(list, index, ILD_NORMAL);
    if (icon == nullptr)
        return QImage();
    const QImage image = QImage::fromHICON(icon);
    DestroyIcon(icon);
    return image;
#else
    return pluginwindows::OwnListImage(reinterpret_cast<const SalImageList*>(list), index);
#endif
}

std::wstring PluginString(HINSTANCE module, int id)
{
    const SalLanguageServices* languages = SalGetLanguageServices();
    const wchar_t* text = nullptr;
    size_t length = 0;
    if (languages != nullptr && languages->String(module, static_cast<uint32_t>(id), &text, &length) && text != nullptr)
        return std::wstring(text, length);
    return std::wstring();
}

class HostMenuPopup final : public CGUIMenuPopupAbstract
{
public:
    struct Item
    {
        std::wstring text;
        DWORD type = MENU_TYPE_STRING;
        DWORD state = 0;
        DWORD id = 0;
        std::unique_ptr<HostMenuPopup> sub;
        int image = -1;
        DWORD skill = MENU_LEVEL_BEGINNER | MENU_LEVEL_INTERMEDIATE | MENU_LEVEL_ADVANCED;
        DWORD* enabler = nullptr;
        ULONG_PTR custom = 0;
        DWORD flags = 0;
    };

    BOOL WINAPI LoadFromTemplate(HINSTANCE hInstance, const MENU_TEMPLATE_ITEM* menuTemplate, DWORD* enablersOffset,
                                 HIMAGELIST hImageList, HIMAGELIST hHotImageList) override
    {
        if (menuTemplate == nullptr)
            return FALSE;
        items_.clear();
        imageList_ = hImageList;
        hotImageList_ = hHotImageList;
        const MENU_TEMPLATE_ITEM* row = menuTemplate;
        if (row->RowType == MNTT_PB)
        {
            popupId_ = row->ID;
            row++;
        }
        Load(hInstance, row, enablersOffset);
        return TRUE;
    }
    void WINAPI SetSelectedItemIndex(int index) override { selected_ = index; }
    int WINAPI GetSelectedItemIndex() override { return selected_; }
    void WINAPI SetTemplateMenu(HMENU hWindowsMenu) override { templateMenu_ = hWindowsMenu; }
    HMENU WINAPI GetTemplateMenu() override { return templateMenu_; }
    CGUIMenuPopupAbstract* WINAPI GetSubMenu(DWORD position, BOOL byPosition) override
    {
        Item* item = Find(position, byPosition);
        return item != nullptr ? item->sub.get() : nullptr;
    }
    BOOL WINAPI InsertItem(DWORD position, BOOL byPosition, const MENU_ITEM_INFO* mii) override
    {
        if (mii == nullptr)
            return FALSE;
        size_t at = items_.size();
        if (byPosition)
            at = position == static_cast<DWORD>(-1) || position > items_.size() ? items_.size() : position;
        else if (const int found = FindItemPosition(position); found >= 0)
            at = static_cast<size_t>(found);
        Item item;
        Apply(item, mii);
        items_.insert(items_.begin() + static_cast<std::ptrdiff_t>(at), std::move(item));
        return TRUE;
    }
    BOOL WINAPI SetItemInfo(DWORD position, BOOL byPosition, const MENU_ITEM_INFO* mii) override
    {
        Item* item = Find(position, byPosition);
        if (item == nullptr || mii == nullptr)
            return FALSE;
        Apply(*item, mii);
        return TRUE;
    }
    BOOL WINAPI GetItemInfo(DWORD position, BOOL byPosition, MENU_ITEM_INFO* mii) override
    {
        Item* item = Find(position, byPosition);
        if (item == nullptr || mii == nullptr)
            return FALSE;
        if (mii->Mask & MENU_MASK_TYPE)
            mii->Type = item->type;
        if (mii->Mask & MENU_MASK_STATE)
            mii->State = item->state;
        if (mii->Mask & MENU_MASK_ID)
            mii->ID = item->id;
        if (mii->Mask & MENU_MASK_SUBMENU)
            mii->SubMenu = item->sub.get();
        if (mii->Mask & MENU_MASK_IMAGEINDEX)
            mii->ImageIndex = item->image;
        if (mii->Mask & MENU_MASK_CUSTOMDATA)
            mii->CustomData = item->custom;
        if (mii->Mask & MENU_MASK_ENABLER)
            mii->Enabler = item->enabler;
        if (mii->Mask & MENU_MASK_SKILLLEVEL)
            mii->SkillLevel = item->skill;
        if (mii->Mask & MENU_MASK_FLAGS)
            mii->Flags = item->flags;
        if ((mii->Mask & MENU_MASK_STRING) && mii->String != nullptr && mii->StringLen > 0)
        {
            const size_t n = std::min<size_t>(item->text.size(), mii->StringLen - 1);
            std::copy_n(item->text.c_str(), n, mii->String);
            mii->String[n] = L'\0';
        }
        return TRUE;
    }
    BOOL WINAPI SetStyle(DWORD style) override
    {
        style_ = style;
        return TRUE;
    }
    BOOL WINAPI CheckItem(DWORD position, BOOL byPosition, BOOL checked) override
    {
        return SetState(position, byPosition, MENU_STATE_CHECKED, checked != FALSE);
    }
    BOOL WINAPI CheckRadioItem(DWORD positionFirst, DWORD positionLast, DWORD positionCheck, BOOL byPosition) override
    {
        int first = byPosition ? static_cast<int>(positionFirst) : FindItemPosition(positionFirst);
        int last = byPosition ? static_cast<int>(positionLast) : FindItemPosition(positionLast);
        const int check = byPosition ? static_cast<int>(positionCheck) : FindItemPosition(positionCheck);
        if (first < 0 || last < 0 || check < 0)
            return FALSE;
        if (first > last)
            std::swap(first, last);
        for (int i = first; i <= last && i < static_cast<int>(items_.size()); i++)
        {
            items_[static_cast<size_t>(i)].type |= MENU_TYPE_RADIOCHECK;
            if (i == check)
                items_[static_cast<size_t>(i)].state |= MENU_STATE_CHECKED;
            else
                items_[static_cast<size_t>(i)].state &= ~MENU_STATE_CHECKED;
        }
        return TRUE;
    }
    BOOL WINAPI SetDefaultItem(DWORD position, BOOL byPosition) override
    {
        for (Item& item : items_)
            item.state &= ~MENU_STATE_DEFAULT;
        if (position == static_cast<DWORD>(-1))
            return TRUE;
        return SetState(position, byPosition, MENU_STATE_DEFAULT, true);
    }
    BOOL WINAPI EnableItem(DWORD position, BOOL byPosition, BOOL enabled) override
    {
        return SetState(position, byPosition, MENU_STATE_GRAYED, enabled == FALSE);
    }
    int WINAPI GetItemCount() override { return static_cast<int>(items_.size()); }
    void WINAPI RemoveAllItems() override { items_.clear(); }
    BOOL WINAPI RemoveItemsRange(int firstIndex, int lastIndex) override
    {
        if (firstIndex < 0 || lastIndex < firstIndex || lastIndex >= static_cast<int>(items_.size()))
            return FALSE;
        items_.erase(items_.begin() + firstIndex, items_.begin() + lastIndex + 1);
        return TRUE;
    }
    BOOL WINAPI BeginModifyMode() override { return TRUE; }
    BOOL WINAPI EndModifyMode() override { return TRUE; }
    void WINAPI SetSkillLevel(DWORD skillLevel) override { skillLevel_ = skillLevel; }
    int WINAPI FindItemPosition(DWORD id) override
    {
        for (size_t i = 0; i < items_.size(); i++)
            if (!items_[i].sub && items_[i].id == id)
                return static_cast<int>(i);
        for (size_t i = 0; id != 0 && i < items_.size(); i++)
            if (items_[i].sub && items_[i].id == id)
                return static_cast<int>(i);
        return -1;
    }
    BOOL WINAPI FillMenuHandle(HMENU) override { return FALSE; }
    BOOL WINAPI GetStatesFromHWindowsMenu(HMENU) override { return FALSE; }
    void WINAPI SetImageList(HIMAGELIST hImageList, BOOL subMenu) override
    {
        imageList_ = hImageList;
        if (subMenu)
            for (Item& item : items_)
                if (item.sub)
                    item.sub->SetImageList(hImageList, TRUE);
    }
    void WINAPI SetHotImageList(HIMAGELIST hHotImageList, BOOL subMenu) override
    {
        hotImageList_ = hHotImageList;
        if (subMenu)
            for (Item& item : items_)
                if (item.sub)
                    item.sub->SetHotImageList(hHotImageList, TRUE);
    }
    DWORD WINAPI Track(DWORD trackFlags, int x, int y, HWND hwnd, const RECT* exclude) override
    {
#ifndef _WIN32
        if (hwnd != nullptr && pluginwindows::OwnIsOwn(hwnd))
        {
            const bool notify = (trackFlags & MENU_TRACK_NONOTIFY) == 0;
            struct Asked
            {
                HostMenuPopup* menu;
                QRect below;
                HWND window;
                bool notify;
                unsigned chosen;
            } asked{this, QRect(x, y, 1, 0), hwnd, notify, 0};
            if (exclude != nullptr && x == exclude->left && y == exclude->bottom)
                asked.below = QRect(QPoint(exclude->left, exclude->top), QPoint(exclude->right - 1, exclude->bottom - 1));
            pluginwindows::OwnRunOnUiThread(
                [](void* arg) {
                    auto& a = *static_cast<Asked*>(arg);
                    if (a.notify)
                    {
                        SendMessageW(a.window, WM_USER_ENTERMENULOOP, 0, 0);
                        a.menu->Prepare(a.window, 0);
                    }
                    a.chosen = TrackPluginMenu(a.menu->Rows(), a.below, a.window);
                    if (a.notify)
                        SendMessageW(a.window, WM_USER_LEAVEMENULOOP, 0, 0);
                },
                &asked);
            if ((trackFlags & MENU_TRACK_RETURNCMD) == 0 && asked.chosen != 0)
                PostMessageW(hwnd, WM_COMMAND, MAKEWPARAM(asked.chosen, 0), 0);
            if (notify)
                PostMessageW(hwnd, WM_USER_LEAVEMENULOOP2, 0, 0);
            return (trackFlags & MENU_TRACK_RETURNCMD) != 0 ? asked.chosen : TRUE;
        }
#endif
        const bool notify = (trackFlags & MENU_TRACK_NONOTIFY) == 0 && hwnd != nullptr;
        QRect below(x, y, 0, 0);
        if (exclude != nullptr && x == exclude->left && y == exclude->bottom)
            below = QRect(QPoint(exclude->left, exclude->top), QPoint(exclude->right - 1, exclude->bottom - 1));
#ifdef _WIN32
        if (notify)
        {
            SendMessageW(hwnd, WM_USER_ENTERMENULOOP, 0, 0);
            Prepare(hwnd, 0);
        }
#endif
        const unsigned chosen = Show(below, hwnd);
#ifdef _WIN32
        if (notify)
            SendMessageW(hwnd, WM_USER_LEAVEMENULOOP, 0, 0);
        if ((trackFlags & MENU_TRACK_RETURNCMD) == 0 && chosen != 0 && hwnd != nullptr)
            PostMessageW(hwnd, WM_COMMAND, MAKEWPARAM(chosen, 0), 0);
        if (notify)
            PostMessageW(hwnd, WM_USER_LEAVEMENULOOP2, 0, 0);
#else
        (void)notify;
#endif
        return (trackFlags & MENU_TRACK_RETURNCMD) != 0 ? chosen : TRUE;
    }
    BOOL WINAPI GetItemRect(int, RECT*) override { return FALSE; }
    void WINAPI UpdateItemsState() override {}
    void WINAPI SetMinWidth(int minWidth) override { minWidth_ = minWidth; }
    void WINAPI SetPopupID(DWORD id) override { popupId_ = id; }
    DWORD WINAPI GetPopupID() override { return popupId_; }
    void WINAPI AssignHotKeys() override {}

    static QRect LogicalMenuRect(const QRect& below, HWND owner)
    {
#ifdef _WIN32
        if (owner != nullptr)
        {
            const POINT anchor{below.left(), below.top() + below.height()};
            const HMONITOR monitor = MonitorFromPoint(anchor, MONITOR_DEFAULTTONEAREST);
            MONITORINFO info = {};
            info.cbSize = sizeof(info);
            if (monitor != nullptr && GetMonitorInfoW(monitor, &info))
            {
                const QPoint origin(info.rcMonitor.left, info.rcMonitor.top);
                for (QScreen* screen : QGuiApplication::screens())
                {
                    if (screen->geometry().topLeft() != origin)
                        continue;
                    const qreal ratio = screen->devicePixelRatio();
                    const QPoint popup = origin + (QPoint(anchor.x, anchor.y) - origin) / ratio;
                    const QSize size = below.size() / ratio;
                    return QRect(popup - QPoint(0, size.height()), size);
                }
            }
        }
#else
        (void)owner;
#endif
        return below;
    }

    unsigned Show(const QRect& below, HWND hwnd)
    {
        const QtPluginHostServices* services = MenuServices();
        QCoreApplication* app = QCoreApplication::instance();
        if (services == nullptr || !services->openMenu || app == nullptr)
            return 0;
        if (QThread::currentThread() != app->thread())
        {
            auto promise = std::make_shared<std::promise<unsigned>>();
            std::future<unsigned> result = promise->get_future();
            auto rows = Rows();
            QMetaObject::invokeMethod(app, [services, rows, below, hwnd, promise] {
                auto once = std::make_shared<bool>(false);
                services->openMenu(rows, LogicalMenuRect(below, hwnd), [promise, once](unsigned id) {
                    if (!*once)
                    {
                        *once = true;
                        promise->set_value(id);
                    }
                });
            }, Qt::QueuedConnection);
#ifdef _WIN32
            const HWND root = hwnd != nullptr ? GetAncestor(hwnd, GA_ROOT) : nullptr;
            const HWND active = GetForegroundWindow();
            bool quit = false;
            int quitCode = 0;
            std::vector<MSG> clicks;
            while (result.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready)
            {
                MsgWaitForMultipleObjects(0, nullptr, FALSE, 10, QS_ALLINPUT);
                const HWND now = GetForegroundWindow();
                if (now != active && now != root)
                    QMetaObject::invokeMethod(app, [now] {
                        const QWidget* widget = QWidget::find(reinterpret_cast<WId>(now));
                        if (widget == nullptr || widget->window()->windowType() != Qt::Popup)
                            CloseMenus();
                    }, Qt::QueuedConnection);
                MSG message;
                while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
                {
                    if (message.message == WM_QUIT)
                    {
                        quit = true, quitCode = static_cast<int>(message.wParam);
                        QMetaObject::invokeMethod(app, [] { CloseMenus(); }, Qt::QueuedConnection);
                    }
                    else if (HostMenuKey::IsKey(message.message))
                        QMetaObject::invokeMethod(app, [key = HostMenuKey::Of(message)] {
                            if (QWidget* popup = QApplication::activePopupWidget())
                                key.Send(popup);
                        }, Qt::QueuedConnection);
                    else if ((message.message > WM_MOUSEMOVE && message.message <= WM_MBUTTONDBLCLK) ||
                             (message.message > WM_NCMOUSEMOVE && message.message <= WM_NCMBUTTONDBLCLK))
                    {
                        const bool down = message.message != WM_LBUTTONUP && message.message != WM_RBUTTONUP && message.message != WM_MBUTTONUP &&
                                          message.message != WM_NCLBUTTONUP && message.message != WM_NCRBUTTONUP && message.message != WM_NCMBUTTONUP;
                        if (down && clicks.empty())
                            QMetaObject::invokeMethod(app, [] { CloseMenus(); }, Qt::QueuedConnection);
                        if (down || !clicks.empty())
                            clicks.push_back(message);
                        else
                            DispatchMessageW(&message);
                    }
                    else
                        DispatchMessageW(&message);
                }
            }
            if (!clicks.empty() && !(below.height() > 1 && below.contains(clicks.front().pt.x, clicks.front().pt.y)))
                for (const MSG& click : clicks)
                    PostMessageW(click.hwnd, click.message, click.wParam, click.lParam);
            if (quit)
                PostQuitMessage(quitCode);
#else
            (void)hwnd;
#endif
            return result.get();
        }
        struct State
        {
            unsigned id = 0;
            bool done = false;
            QEventLoop* loop = nullptr;
        };
        auto state = std::make_shared<State>();
        QEventLoop loop;
        state->loop = &loop;
#ifdef _WIN32
        const MenuKeys keys;
#endif
        services->openMenu(Rows(), LogicalMenuRect(below, hwnd), [state](unsigned id) {
            state->id = id;
            state->done = true;
            if (state->loop != nullptr)
                state->loop->quit();
        });
        if (!state->done)
            loop.exec();
        state->loop = nullptr;
        return state->id;
    }
#ifdef _WIN32
    static void CloseMenus()
    {
        while (QWidget* popup = QApplication::activePopupWidget())
            if (!popup->close())
                break;
    }
    struct MenuKeys final : QAbstractNativeEventFilter
    {
        MenuKeys() { QCoreApplication::instance()->installNativeEventFilter(this); }
        ~MenuKeys() override { QCoreApplication::instance()->removeNativeEventFilter(this); }
        bool nativeEventFilter(const QByteArray& type, void* event, qintptr*) override
        {
            const MSG& message = *static_cast<const MSG*>(event);
            QWidget* popup = QApplication::activePopupWidget();
            if (type != "windows_dispatcher_MSG" || popup == nullptr || !HostMenuKey::IsKey(message.message) ||
                QWidget::find(reinterpret_cast<WId>(message.hwnd)) != nullptr)
                return false;
            HostMenuKey::Of(message).Send(popup);
            return true;
        }
    };
#endif

    void Prepare(HWND notify, int position)
    {
        SendMessageW(notify, WM_USER_INITMENUPOPUP, reinterpret_cast<WPARAM>(static_cast<CGUIMenuPopupAbstract*>(this)),
                     MAKELPARAM(position, static_cast<WORD>(popupId_)));
        for (size_t i = 0; i < items_.size(); ++i)
            if (items_[i].sub)
                items_[i].sub->Prepare(notify, static_cast<int>(i));
    }

    std::vector<QtPluginMenuRow> Rows(HIMAGELIST parentImages = nullptr) const
    {
        std::vector<QtPluginMenuRow> rows;
        const HIMAGELIST images = hotImageList_ != nullptr ? hotImageList_ : imageList_ != nullptr ? imageList_ : parentImages;
        for (const Item& item : items_)
        {
            if ((item.skill & skillLevel_) == 0)
                continue;
            QtPluginMenuRow row;
            row.separator = (item.type & MENU_TYPE_SEPARATOR) != 0;
            row.text = item.text;
            row.id = item.sub ? 0 : item.id;
            row.unavailable = (item.state & MENU_STATE_GRAYED) != 0 || (item.enabler != nullptr && *item.enabler == 0);
            row.checked = (item.state & MENU_STATE_CHECKED) != 0;
            row.radio = (item.type & MENU_TYPE_RADIOCHECK) != 0;
            row.isDefault = (item.state & MENU_STATE_DEFAULT) != 0;
            row.imageIndex = item.image;
            if (item.image >= 0 && images != nullptr)
                row.icon = ListIcon(images, item.image);
            if (item.sub)
            {
                row.submenu = true;
                row.children = item.sub->Rows(images);
            }
            rows.push_back(std::move(row));
        }
        return rows;
    }
    HostMenuPopup* SubmenuOfRow(int n) const
    {
        for (const Item& item : items_)
        {
            if ((item.skill & skillLevel_) == 0)
                continue;
            if (n-- == 0)
                return item.sub.get();
        }
        return nullptr;
    }

private:
    static SalIconPixels ListIcon(HIMAGELIST list, int index)
    {
        SalIconPixels icon;
        const QImage image = HostListImage(list, index);
        if (image.isNull() || image.width() != image.height())
            return icon;
        icon.size = image.width();
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
            {
                const QRgb pixel = image.pixel(x, y);
                icon.argb.push_back(pixel & 0x00FFFFFF);
                icon.mask.push_back(qAlpha(pixel) == 0 ? 1 : 0);
            }
        return icon;
    }
    void Load(HINSTANCE module, const MENU_TEMPLATE_ITEM*& row, DWORD* enablersOffset)
    {
        for (; row->RowType != MNTT_PE; row++)
        {
            Item item;
            item.skill = row->SkillLevel != 0 ? row->SkillLevel : item.skill;
            item.state = row->State;
            item.image = row->ImageIndex;
            item.enabler = enablersOffset != nullptr && row->Enabler != nullptr
                               ? enablersOffset + reinterpret_cast<ULONG_PTR>(row->Enabler)
                               : row->Enabler;
            if (row->RowType == MNTT_SP)
                item.type = MENU_TYPE_SEPARATOR;
            else
            {
                item.text = PluginString(module, row->TextResID);
                item.id = row->ID;
            }
            if (row->RowType == MNTT_PB)
            {
                item.sub = std::make_unique<HostMenuPopup>();
                item.sub->skillLevel_ = skillLevel_;
                item.sub->popupId_ = item.id;
                row++;
                item.sub->Load(module, row, enablersOffset);
            }
            items_.push_back(std::move(item));
        }
    }
    Item* Find(DWORD position, BOOL byPosition)
    {
        const int index = byPosition ? static_cast<int>(position) : FindItemPosition(position);
        return index >= 0 && index < static_cast<int>(items_.size()) ? &items_[static_cast<size_t>(index)] : nullptr;
    }
    BOOL SetState(DWORD position, BOOL byPosition, DWORD flag, bool on)
    {
        Item* item = Find(position, byPosition);
        if (item == nullptr)
            return FALSE;
        item->state = on ? item->state | flag : item->state & ~flag;
        return TRUE;
    }
    static void Apply(Item& item, const MENU_ITEM_INFO* mii)
    {
        if (mii->Mask & MENU_MASK_TYPE)
            item.type = mii->Type;
        if (mii->Mask & MENU_MASK_STATE)
            item.state = mii->State;
        if (mii->Mask & MENU_MASK_ID)
            item.id = mii->ID;
        if ((mii->Mask & MENU_MASK_SUBMENU) && mii->SubMenu != nullptr)
            item.sub.reset(static_cast<HostMenuPopup*>(mii->SubMenu));
        if ((mii->Mask & MENU_MASK_STRING) && mii->String != nullptr)
            item.text = mii->String;
        if (mii->Mask & MENU_MASK_IMAGEINDEX)
            item.image = mii->ImageIndex;
        if (mii->Mask & MENU_MASK_CUSTOMDATA)
            item.custom = mii->CustomData;
        if (mii->Mask & MENU_MASK_ENABLER)
            item.enabler = mii->Enabler;
        if (mii->Mask & MENU_MASK_SKILLLEVEL)
            item.skill = mii->SkillLevel;
        if (mii->Mask & MENU_MASK_FLAGS)
            item.flags = mii->Flags;
    }

    std::vector<Item> items_;
    int selected_ = -1;
    HMENU templateMenu_ = nullptr;
    DWORD style_ = 0;
    DWORD skillLevel_ = MENU_LEVEL_ADVANCED | MENU_LEVEL_INTERMEDIATE | MENU_LEVEL_BEGINNER;
    HIMAGELIST imageList_ = nullptr;
    HIMAGELIST hotImageList_ = nullptr;
    int minWidth_ = 0;
    DWORD popupId_ = 0;
};

#ifdef _WIN32
const wchar_t kDropDownProc[] = L"SallyHostDropDownProc";

int DropDownWidth(HWND button)
{
    return MulDiv(14, static_cast<int>(GetDpiForWindow(button)), 96);
}

LRESULT CALLBACK DropDownButtonProc(HWND button, UINT message, WPARAM wParam, LPARAM lParam)
{
    const auto old = reinterpret_cast<WNDPROC>(GetPropW(button, kDropDownProc));
    if (old == nullptr)
        return DefWindowProcW(button, message, wParam, lParam);
    const auto dropDown = [button](BOOL fromKeyboard) {
        SendMessageW(GetParent(button), WM_USER_BUTTONDROPDOWN, static_cast<WPARAM>(GetDlgCtrlID(button)),
                     MAKELPARAM(fromKeyboard, 0));
    };
    switch (message)
    {
    case WM_GETDLGCODE:
        return CallWindowProcW(old, button, message, wParam, lParam) | DLGC_WANTARROWS;
    case WM_KEYDOWN:
        if (wParam == VK_DOWN || wParam == VK_UP)
        {
            dropDown(TRUE);
            return 0;
        }
        break;
    case WM_LBUTTONDOWN:
    {
        RECT r;
        GetClientRect(button, &r);
        if (static_cast<short>(LOWORD(lParam)) >= r.right - DropDownWidth(button))
        {
            SetFocus(button);
            dropDown(FALSE);
            return 0;
        }
        break;
    }
    case WM_PAINT:
    {
        const LRESULT result = CallWindowProcW(old, button, message, wParam, lParam);
        RECT r;
        GetClientRect(button, &r);
        const int w = DropDownWidth(button);
        HDC dc = GetDC(button);
        HPEN pen = CreatePen(PS_SOLID, 1, GetSysColor(COLOR_BTNSHADOW));
        HGDIOBJ oldPen = SelectObject(dc, pen);
        MoveToEx(dc, r.right - w, r.top + 4, nullptr);
        LineTo(dc, r.right - w, r.bottom - 4);
        SelectObject(dc, oldPen);
        DeleteObject(pen);
        const int cx = r.right - w / 2;
        const int cy = (r.top + r.bottom) / 2;
        const int a = w / 4;
        POINT arrow[3] = {{cx - a, cy - a / 2}, {cx + a + 1, cy - a / 2}, {cx, cy + a / 2 + 1}};
        HBRUSH brush = GetSysColorBrush(IsWindowEnabled(button) ? COLOR_BTNTEXT : COLOR_GRAYTEXT);
        HGDIOBJ oldBrush = SelectObject(dc, brush);
        HGDIOBJ noPen = SelectObject(dc, GetStockObject(NULL_PEN));
        Polygon(dc, arrow, 3);
        SelectObject(dc, noPen);
        SelectObject(dc, oldBrush);
        ReleaseDC(button, dc);
        return result;
    }
    case WM_NCDESTROY:
        SetWindowLongPtrW(button, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(old));
        RemovePropW(button, kDropDownProc);
        break;
    }
    return CallWindowProcW(old, button, message, wParam, lParam);
}

#endif

#ifdef _WIN32
class HostBarLink
{
public:
    HWND Hwnd() const { return shared_->child; }
    double PixelRatio() const { return shared_->pixelRatio.load(); }
    enum class Wait
    {
        Text,
        Rows,
        Menu
    };
    bool Ask(std::function<void()> call, Wait wait) const
    {
        const HWND child = shared_->child;
        if (!shared_->live.load() || !IsWindow(child))
            return false;
        if (GetWindowThreadProcessId(child, nullptr) == GetCurrentThreadId())
        {
            call();
            return true;
        }
        auto question = std::make_shared<Question>();
        question->call = std::move(call);
        {
            const std::lock_guard<std::mutex> guard(shared_->lock);
            shared_->questions.push_back(question);
        }
        PostMessageW(child, kAsk, 0, 0);
        const auto shared = shared_;
        ++shared->asking;
        QEventLoop loop;
        question->loop = &loop;
        QTimer watch;
        QObject::connect(&watch, &QTimer::timeout, &loop, [&loop, child] {
            if (!IsWindow(child))
                loop.quit();
        });
        watch.start(250);
        if (wait != Wait::Menu)
            QTimer::singleShot(wait == Wait::Text ? 500 : 3000, &loop, &QEventLoop::quit);
        loop.exec(wait == Wait::Text ? QEventLoop::ExcludeUserInputEvents : QEventLoop::AllEvents);
        question->loop = nullptr;
        if (--shared->asking == 0 && shared->gone)
            shared->DeleteWidget();
        int waiting = Question::Waiting;
        question->state.compare_exchange_strong(waiting, Question::Dropped);
        return question->state.load() == Question::Done;
    }
    void Tell(HWND window, UINT message, WPARAM wParam = 0) const { PostMessageW(window, message, wParam, 0); }
    void SetInMenu(bool in) const { shared_->inMenu.store(in); }
    bool InMenu() const { return shared_->inMenu.load(); }
    void OnMenuBar(std::function<void(QtMenuBar&)> call) const
    {
        auto shared = shared_;
        if (QCoreApplication* app = QCoreApplication::instance())
            QMetaObject::invokeMethod(app, [shared, call = std::move(call)] {
                const QPointer<QtMenuBar> bar(dynamic_cast<QtMenuBar*>(shared->widget.load()));
                if (bar)
                    bar->WhenOpened([shared, bar, call] {
                        if (bar)
                            call(*bar);
                        shared->inMenu.store(bar && (bar->Opening() || bar->InMenuLoop() || bar->OpenedPopup() != nullptr));
                    });
                else
                    shared->inMenu.store(false);
            }, Qt::QueuedConnection);
    }

private:
    friend class HostEmbeddedChild;
    static constexpr UINT kAsk = WM_APP + 1;
    struct Question
    {
        enum
        {
            Waiting,
            Running,
            Done,
            Dropped
        };
        std::function<void()> call;
        std::atomic<int> state{Waiting};
        QEventLoop* loop = nullptr;
        static void Answer(const std::shared_ptr<Question>& question, bool run)
        {
            int waiting = Waiting;
            if (question->state.compare_exchange_strong(waiting, run ? Running : Dropped) && run)
            {
                question->call();
                question->state.store(Done);
            }
            if (QCoreApplication* app = QCoreApplication::instance())
                QMetaObject::invokeMethod(app, [question] {
                    if (question->loop != nullptr)
                        question->loop->quit();
                }, Qt::QueuedConnection);
        }
    };
    struct Shared
    {
        HWND child = nullptr;
        std::atomic<QWidget*> widget{nullptr};
        std::atomic<double> pixelRatio{1.0};
        QWindow* foreign = nullptr;
        std::atomic<bool> live{true};
        std::atomic<bool> inMenu{false};
        std::mutex lock;
        std::deque<std::shared_ptr<Question>> questions;
        int asking = 0;
        bool gone = false;

        void DeleteWidget()
        {
            if (QWidget* bar = widget.exchange(nullptr))
                bar->deleteLater();
            if (foreign != nullptr)
                foreign->deleteLater();
            foreign = nullptr;
        }
        std::shared_ptr<Question> Next()
        {
            const std::lock_guard<std::mutex> guard(lock);
            if (questions.empty())
                return nullptr;
            auto next = questions.front();
            questions.pop_front();
            return next;
        }
    };
    std::shared_ptr<Shared> shared_ = std::make_shared<Shared>();
};

class HostEmbeddedChild
{
public:
    HWND Create(HWND parent, std::function<QWidget*(const HostBarLink&)> make)
    {
        link_.shared_->pixelRatio.store(PluginToolBarStyle().devicePixelRatio);
        static const wchar_t* className = RegisterClassOnce();
        HWND child = CreateWindowExW(0, className, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0,
                                     1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (child == nullptr)
            return nullptr;
        link_.shared_->child = child;
        SetWindowLongPtrW(child, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(new HostBarLink(link_)));
        QCoreApplication* app = QCoreApplication::instance();
        if (app != nullptr)
            QMetaObject::invokeMethod(app, [link = link_, make] {
                Shared& shared = *link.shared_;
                if (!shared.live.load() || !IsWindow(shared.child))
                    return;
                QWidget* widget = make(link);
                if (widget == nullptr)
                    return;
                shared.foreign = QWindow::fromWinId(reinterpret_cast<WId>(shared.child));
                widget->setAttribute(Qt::WA_NativeWindow);
                widget->setWindowFlags(Qt::FramelessWindowHint);
                widget->winId();
                const HWND pluginWindow = GetAncestor(shared.child, GA_ROOT);
                const bool pluginWasForeground = GetForegroundWindow() == pluginWindow;
                widget->windowHandle()->setParent(shared.foreign);
                const qreal ratio = widget->devicePixelRatioF();
                shared.pixelRatio.store(ratio);
                RECT r;
                GetClientRect(shared.child, &r);
                widget->setGeometry(0, 0, std::max(1, qRound(r.right / ratio)), std::max(1, qRound(r.bottom / ratio)));
                widget->show();
                shared.widget.store(widget);
                DWORD foregroundProcess = 0;
                GetWindowThreadProcessId(GetForegroundWindow(), &foregroundProcess);
                if (pluginWasForeground && foregroundProcess == GetCurrentProcessId() && IsWindow(pluginWindow))
                    SetForegroundWindow(pluginWindow);
            }, Qt::QueuedConnection);
        return child;
    }
    HWND Hwnd() const { return link_.shared_->child; }
    double PixelRatio() const { return link_.PixelRatio(); }
    const HostBarLink& Link() const { return link_; }
    void Update() const
    {
        auto shared = link_.shared_;
        QCoreApplication* app = QCoreApplication::instance();
        if (app != nullptr)
            QMetaObject::invokeMethod(app, [shared] {
                if (QWidget* widget = shared->widget.load())
                    widget->update();
            }, Qt::QueuedConnection);
    }
    void Destroy()
    {
        Release(link_);
        if (IsWindow(link_.shared_->child))
            DestroyWindow(link_.shared_->child);
    }
    template <class Call> static void Measure(Call call) { call(); }

private:
    using Shared = HostBarLink::Shared;
    static void Release(const HostBarLink& link)
    {
        auto shared = link.shared_;
        if (!shared->live.exchange(false))
            return;
        shared->inMenu.store(false);
        while (auto question = shared->Next())
            HostBarLink::Question::Answer(question, false);
        QCoreApplication* app = QCoreApplication::instance();
        if (app != nullptr)
            QMetaObject::invokeMethod(app, [shared] {
                shared->gone = true;
                if (shared->asking == 0)
                    shared->DeleteWidget();
            }, Qt::QueuedConnection);
    }
    static LRESULT CALLBACK ChildProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
    {
        auto* link = reinterpret_cast<HostBarLink*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        switch (message)
        {
        case HostBarLink::kAsk:
            if (link != nullptr)
            {
                const HostBarLink kept = *link;
                if (auto question = kept.shared_->Next())
                    HostBarLink::Question::Answer(question, true);
            }
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE:
            if (link != nullptr)
            {
                auto s = link->shared_;
                const int w = std::max<int>(1, LOWORD(lParam));
                const int h = std::max<int>(1, HIWORD(lParam));
                if (QCoreApplication* app = QCoreApplication::instance())
                    QMetaObject::invokeMethod(app, [s, w, h] {
                        if (QWidget* widget = s->widget.load())
                        {
                            const qreal ratio = widget->devicePixelRatioF();
                            s->pixelRatio.store(ratio);
                            widget->resize(std::max(1, qRound(w / ratio)), std::max(1, qRound(h / ratio)));
                        }
                    }, Qt::QueuedConnection);
            }
            break;
        case WM_NCDESTROY:
            if (link != nullptr)
            {
                Release(*link);
                SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
                delete link;
            }
            break;
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
    static const wchar_t* RegisterClassOnce()
    {
        static const wchar_t name[] = L"SallyHostPluginBar";
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = ChildProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = name;
        RegisterClassExW(&wc);
        return name;
    }

    HostBarLink link_;
};

QTimer* WatchPluginActivation(QObject* owner, HWND window, std::function<void()> leave)
{
    const HWND root = GetAncestor(window, GA_ROOT);
    const HWND active = GetForegroundWindow();
    auto* timer = new QTimer(owner);
    QObject::connect(timer, &QTimer::timeout, timer, [timer, root, active, leave = std::move(leave)] {
        const HWND now = GetForegroundWindow();
        if (now == root || now == active)
            return;
        const QWidget* widget = QWidget::find(reinterpret_cast<WId>(now));
        if (widget != nullptr && widget->window()->windowType() == Qt::Popup)
            return;
        timer->stop();
        leave();
    });
    timer->start(100);
    return timer;
}

#else
class HostBarLink
{
public:
    double PixelRatio() const { return 1.0; }
    HWND Hwnd() const { return *child_; }
    enum class Wait
    {
        Text,
        Rows,
        Menu
    };
    bool Ask(std::function<void()> call, Wait) const
    {
        call();
        return true;
    }
    void Tell(HWND window, UINT message, WPARAM wParam = 0) const
    {
        if (message == WM_USER_LEAVEMENULOOP || message == WM_USER_ENTERMENULOOP)
            SendMessageW(window, message, wParam, 0);
        else
            PostMessageW(window, message, wParam, 0);
    }
    void SetInMenu(bool) const {}

private:
    friend class HostEmbeddedChild;
    std::shared_ptr<HWND> child_ = std::make_shared<HWND>(nullptr);
};

class HostEmbeddedChild
{
public:
    HWND Create(HWND parent, std::function<QWidget*(const HostBarLink&)> make)
    {
        OnUi([&] {
            if (!pluginwindows::OwnIsOwn(parent))
                return;
            if (QWidget* widget = make(link_))
            {
                *link_.child_ = static_cast<HWND>(pluginwindows::OwnEmbed(parent, widget));
                if (Hwnd() == nullptr)
                    delete widget;
            }
        });
        return Hwnd();
    }
    HWND Hwnd() const { return link_.Hwnd(); }
    double PixelRatio() const { return 1.0; }
    void Update() const
    {
        HWND window = Hwnd();
        OnUi([window] {
            if (QWidget* widget = pluginwindows::OwnEmbedded(window))
                widget->update();
        });
    }
    void Destroy()
    {
        if (Hwnd() != nullptr && IsWindow(Hwnd()))
            DestroyWindow(Hwnd());
        *link_.child_ = nullptr;
    }
    template <class Call> static void OnUi(Call call)
    {
        pluginwindows::OwnRunOnUiThread([](void* arg) { (*static_cast<Call*>(arg))(); }, &call);
    }
    template <class Call> static void Measure(Call call) { OnUi(call); }

private:
    HostBarLink link_;
};
#endif

struct HostMenuBarWidget
{
    static std::vector<std::wstring> Labels(const HostMenuPopup* menu)
    {
        std::vector<std::wstring> labels;
        for (const QtPluginMenuRow& row : menu->Rows())
            if (!row.separator)
                labels.push_back(row.text);
        return labels;
    }
    static int NeededHeight()
    {
        int height = 0;
        HostEmbeddedChild::Measure([&] { height = QtMenuBar::NeededHeight(PluginMenuBarFont()); });
        return height;
    }
    static std::vector<QRect> CellsOf(const HostMenuPopup* menu)
    {
        std::vector<QRect> cells;
        const auto labels = Labels(menu);
        HostEmbeddedChild::Measure([&] { cells = QtMenuBar::ItemRects(PluginMenuBarFont(), labels); });
        return cells;
    }
    static int NeededWidth(const HostMenuPopup* menu)
    {
        const auto cells = CellsOf(menu);
        return cells.empty() ? 0 : cells.back().right() + 1;
    }
    static QWidget* Make(const std::vector<QtPluginMenuRow>& rows, HostMenuPopup* menu, HWND notify,
                         std::shared_ptr<std::atomic<bool>> live, const HostBarLink& link)
    {
        QtMenuBar* bar = MakePluginMenuBar(rows, nullptr);
        if (bar == nullptr)
            return nullptr;
        bar->setObjectName(QStringLiteral("pluginMenuBar"));
#ifdef _WIN32
        bar->SetForeignWindow();
#endif
        auto told = std::make_shared<std::atomic<bool>>(false);
        const auto left = [notify, live, link, told] {
            if (live->load() && told->exchange(false))
                link.Tell(notify, WM_USER_LEAVEMENULOOP);
        };
        bar->SetMenuLoopListener([bar, notify, live, link, told, left](bool in) {
            link.SetInMenu(in);
            if (!live->load())
                return;
            if (in)
            {
                if (!told->exchange(true))
                    link.Tell(notify, WM_USER_ENTERMENULOOP);
#ifdef _WIN32
                delete bar->findChild<QTimer*>(QStringLiteral("activationWatch"), Qt::FindDirectChildrenOnly);
                WatchPluginActivation(bar, notify, [bar] { bar->LeaveMenu(); })->setObjectName(QStringLiteral("activationWatch"));
#endif
                return;
            }
#ifdef _WIN32
            if (auto* watch = bar->findChild<QTimer*>(QStringLiteral("activationWatch"), Qt::FindDirectChildrenOnly))
                watch->stop();
#endif
            left();
            QTimer::singleShot(0, [notify, live, link] {
                if (live->load())
                    link.Tell(notify, WM_USER_LEAVEMENULOOP2);
            });
        });
        bar->SetPopupSource([menu, notify, live, link, told, left](int label) -> std::optional<std::vector<QtMenuPopupRow>> {
            auto children = std::make_shared<std::vector<QtPluginMenuRow>>();
            auto late = std::make_shared<std::atomic<bool>>(false);
            const bool answered = link.Ask([menu, notify, live, told, late, label, children] {
                HostMenuPopup* popup = live->load() ? menu->SubmenuOfRow(label) : nullptr;
                if (popup == nullptr)
                    return;
                if (!told->exchange(true))
                    SendMessageW(notify, WM_USER_ENTERMENULOOP, 0, 0);
                popup->Prepare(notify, label);
                const auto now = menu->Rows();
                if (label < static_cast<int>(now.size()))
                    *children = now[static_cast<size_t>(label)].children;
                if (late->load() && told->exchange(false))
                    SendMessageW(notify, WM_USER_LEAVEMENULOOP, 0, 0);
            }, HostBarLink::Wait::Rows);
            if (answered)
                return PluginMenuRows(*children);
            late->store(true);
            left();
            return std::nullopt;
        });
        bar->SetChosen([notify, live, link, left](unsigned id) {
            left();
            if (live->load())
                link.Tell(notify, WM_COMMAND, MAKEWPARAM(id, 0));
        });
        return bar;
    }
};

BOOL ScreenCell(HWND child, const std::vector<QRect>& cells, int index, RECT& r, double pixelRatio)
{
    RECT at;
    if (child == nullptr || index < 0 || index >= static_cast<int>(cells.size()) || !GetWindowRect(child, &at))
        return FALSE;
    const QRect c = cells[static_cast<size_t>(index)];
    r = RECT{at.left + qRound(c.left() * pixelRatio), at.top + qRound(c.top() * pixelRatio),
             at.left + qRound((c.left() + c.width()) * pixelRatio), at.top + qRound((c.top() + c.height()) * pixelRatio)};
    return TRUE;
}

class HostMenuBar final : public CGUIMenuBarAbstract
{
public:
    HostMenuBar(HostMenuPopup* menu, HWND notify) : menu_(menu), notify_(notify) {}
    ~HostMenuBar()
    {
        live_->store(false);
        child_.Destroy();
    }
    BOOL WINAPI CreateWnd(HWND hParent) override
    {
        return child_.Create(hParent, [rows = menu_->Rows(), menu = menu_, notify = notify_, live = live_](const HostBarLink& link) {
                   return HostMenuBarWidget::Make(rows, menu, notify, live, link);
               }) != nullptr
                   ? TRUE
                   : FALSE;
    }
    HWND WINAPI GetHWND() override { return child_.Hwnd(); }
    int WINAPI GetNeededWidth() override { return qRound(HostMenuBarWidget::NeededWidth(menu_) * child_.PixelRatio()); }
    int WINAPI GetNeededHeight() override { return qRound(HostMenuBarWidget::NeededHeight() * child_.PixelRatio()); }
    void WINAPI SetFont() override { child_.Update(); }
    BOOL WINAPI GetItemRect(int index, RECT& r) override
    {
        return ScreenCell(child_.Hwnd(), HostMenuBarWidget::CellsOf(menu_), index, r, child_.PixelRatio());
    }
    void WINAPI SetHelpMode(BOOL) override {}
#ifdef _WIN32
    void WINAPI EnterMenu() override
    {
        child_.Link().SetInMenu(true);
        child_.Link().OnMenuBar([](QtMenuBar& bar) { bar.EnterMenu(); });
    }
    BOOL WINAPI IsInMenuLoop() override { return child_.Link().InMenu() ? TRUE : FALSE; }
    BOOL WINAPI IsMenuBarMessage(CONST MSG* message) override
    {
        if (message == nullptr)
            return FALSE;
        const HostBarLink& link = child_.Link();
        const UINT kind = message->message;
        const bool button = (kind >= WM_LBUTTONDOWN && kind <= WM_MBUTTONDBLCLK) || (kind >= WM_NCLBUTTONDOWN && kind <= WM_NCMBUTTONDBLCLK);
        if (link.InMenu())
        {
            altAlone_ = false;
            if (HostMenuKey::IsKey(kind))
            {
                link.OnMenuBar([key = HostMenuKey::Of(*message)](QtMenuBar& bar) { key.Send(&bar); });
                return TRUE;
            }
            if (HostMenuKey::IsCharacter(kind))
                return TRUE;
            if (button)
                link.OnMenuBar([](QtMenuBar& bar) { bar.LeaveMenu(); });
            return FALSE;
        }
        switch (kind)
        {
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            if (message->wParam == VK_MENU)
            {
                if ((message->lParam & 0x40000000) == 0)
                {
                    altAlone_ = true;
                    link.OnMenuBar([](QtMenuBar& bar) { bar.ShowCues(); });
                }
                break;
            }
            wheel_ = false;
            altAlone_ = false;
            if (message->wParam == VK_F10 && GetKeyState(VK_SHIFT) >= 0 && GetKeyState(VK_MENU) >= 0 && GetKeyState(VK_CONTROL) >= 0)
            {
                EnterByKey();
                return TRUE;
            }
            break;
        case WM_KEYUP:
        case WM_SYSKEYUP:
        {
            const bool alone = std::exchange(altAlone_, false);
            if (message->wParam != VK_MENU)
                break;
            if (alone)
                EnterByKey();
            else
                link.OnMenuBar([](QtMenuBar& bar) { bar.LeaveMenu(); });
            return alone || std::exchange(wheel_, false) ? TRUE : FALSE;
        }
        case WM_SYSCHAR:
        {
            const int index = LabelOf(static_cast<wchar_t>(message->wParam));
            if (index < 0)
                break;
            link.SetInMenu(true);
            link.OnMenuBar([index](QtMenuBar& bar) { bar.OpenPopupByKey(index); });
            return TRUE;
        }
        case WM_MOUSEWHEEL:
            wheel_ = altAlone_ || GetKeyState(VK_MENU) < 0;
            altAlone_ = false;
            break;
        default:
            if (button)
                altAlone_ = false;
            break;
        }
        return FALSE;
    }

private:
    void EnterByKey()
    {
        child_.Link().SetInMenu(true);
        child_.Link().OnMenuBar([](QtMenuBar& bar) { bar.EnterMenuByKey(); });
    }
    int LabelOf(wchar_t key) const
    {
        const auto upper = [](wchar_t c) { return static_cast<wchar_t>(reinterpret_cast<ULONG_PTR>(CharUpperW(reinterpret_cast<LPWSTR>(static_cast<ULONG_PTR>(c))))); };
        const auto labels = HostMenuBarWidget::Labels(menu_);
        for (size_t i = 0; i < labels.size(); i++)
            for (size_t at = labels[i].find(L'&'); at != std::wstring::npos && at + 1 < labels[i].size(); at = labels[i].find(L'&', at + 2))
                if (labels[i][at + 1] != L'&')
                {
                    if (upper(labels[i][at + 1]) == upper(key))
                        return static_cast<int>(i);
                    break;
                }
        return -1;
    }
    bool altAlone_ = false;
    bool wheel_ = false;
#else
    void WINAPI EnterMenu() override
    {
        HostEmbeddedChild::OnUi([this] {
            if (auto* bar = dynamic_cast<QtMenuBar*>(pluginwindows::OwnEmbedded(child_.Hwnd())))
                bar->EnterMenu();
        });
    }
    BOOL WINAPI IsInMenuLoop() override
    {
        BOOL in = FALSE;
        HostEmbeddedChild::OnUi([&] {
            if (auto* bar = dynamic_cast<QtMenuBar*>(pluginwindows::OwnEmbedded(child_.Hwnd())))
                in = bar->InMenuLoop() ? TRUE : FALSE;
        });
        return in;
    }
    BOOL WINAPI IsMenuBarMessage(CONST MSG*) override { return FALSE; }

private:
#endif
    HostMenuPopup* menu_;
    HWND notify_;
    std::shared_ptr<std::atomic<bool>> live_ = std::make_shared<std::atomic<bool>>(true);
    HostEmbeddedChild child_;
};

struct HostToolBarModel
{
    struct Item
    {
        DWORD style = 0;
        DWORD state = 0;
        DWORD id = 0;
        int image = -1;
        DWORD* enabler = nullptr;
        DWORD custom = 0;
        std::wstring text;
    };
    std::mutex lock;
    std::vector<Item> items;
    HIMAGELIST images = nullptr;
    HIMAGELIST hot = nullptr;
    DWORD style = TLB_STYLE_IMAGE;
    std::atomic<bool> live{true};

    std::map<std::pair<HIMAGELIST, int>, QImage> drawn;
    const QImage& Image(HIMAGELIST list, int index)
    {
        const auto [at, made] = drawn.try_emplace({list, index});
        if (made)
            at->second = HostListImage(list, index);
        return at->second;
    }

    static bool Enabled(const Item& item)
    {
        return (item.state & TLBI_STATE_GRAYED) == 0 && (item.enabler == nullptr || *item.enabler != 0);
    }
};

#ifdef _WIN32
int HostListImageHeight(HIMAGELIST list)
{
    int width = 0, height = 0;
    return list != nullptr && ImageList_GetIconSize(list, &width, &height) ? height : 0;
}
#else
int HostListImageHeight(HIMAGELIST list) { return list != nullptr ? reinterpret_cast<const SalImageList*>(list)->cy : 0; }
#endif

struct HostToolBarWidget
{
    static QtPluginToolBar::Items ItemsOf(HostToolBarModel& model, double pixelRatio)
    {
        QtPluginToolBar::Items items;
        std::lock_guard<std::mutex> guard(model.lock);
        for (const HostToolBarModel::Item& from : model.items)
        {
            QtPluginToolBarItem& item = items.emplace_back();
            item.separator = (from.style & TLBI_STYLE_SEPARATOR) != 0;
            if (item.separator)
                continue;
            item.enabled = HostToolBarModel::Enabled(from);
            item.checked = (from.state & TLBI_STATE_CHECKED) != 0;
            item.dropDown = (from.style & TLBI_STYLE_DROPDOWN) != 0;
            item.wholeDropDown = (from.style & TLBI_STYLE_WHOLEDROPDOWN) != 0;
            item.separateDropDown = (from.style & TLBI_STYLE_SEPARATEDROPDOWN) != 0;
            item.prefix = (from.style & TLBI_STYLE_NOPREFIX) == 0;
            if ((model.style & TLB_STYLE_TEXT) != 0 && (from.style & TLBI_STYLE_SHOWTEXT) != 0)
                item.text = from.text;
            const HIMAGELIST images = item.enabled && model.hot != nullptr ? model.hot : model.images;
            if ((model.style & TLB_STYLE_IMAGE) != 0 && from.image >= 0 && images != nullptr)
            {
                item.image = model.Image(images, from.image);
                item.image.setDevicePixelRatio(pixelRatio);
            }
        }
        return items;
    }
    static int NeededHeight(const HostToolBarModel& model, double pixelRatio)
    {
        int height = 0;
        HostEmbeddedChild::Measure([&] {
            height = QtPluginToolBar::NeededHeight(PluginToolBarStyle(), (model.style & TLB_STYLE_TEXT) != 0,
                                                  qRound(HostListImageHeight(model.images) / pixelRatio));
        });
        return height;
    }
    static std::vector<QRect> CellsOf(HostToolBarModel& model, double pixelRatio)
    {
        std::vector<QRect> cells;
        const int height = NeededHeight(model, pixelRatio);
        HostEmbeddedChild::Measure([&] { cells = QtPluginToolBar::Cells(PluginToolBarStyle(), ItemsOf(model, pixelRatio), height); });
        return cells;
    }
    static int NeededWidth(HostToolBarModel& model, double pixelRatio)
    {
        int width = 0;
        HostEmbeddedChild::Measure([&] { width = QtPluginToolBar::NeededWidth(PluginToolBarStyle(), ItemsOf(model, pixelRatio)); });
        return width;
    }
    static QWidget* Make(std::shared_ptr<HostToolBarModel> model, HWND notify, const HostBarLink& link)
    {
        auto* widget = new QtPluginToolBar(PluginToolBarStyle(), [model, link] {
            return model->live.load() ? ItemsOf(*model, link.PixelRatio()) : QtPluginToolBar::Items{};
        }, nullptr);
        widget->SetCommand([model, notify, link](int index) {
            DWORD id = 0;
            {
                std::lock_guard<std::mutex> guard(model->lock);
                if (!model->live.load() || index >= static_cast<int>(model->items.size()))
                    return;
                auto& item = model->items[static_cast<size_t>(index)];
                id = item.id;
                if (id != 0 && (item.style & TLBI_STYLE_RADIO) != 0)
                    item.state |= TLBI_STATE_CHECKED;
                else if (id != 0 && (item.style & TLBI_STYLE_CHECK) != 0)
                    item.state ^= TLBI_STATE_CHECKED;
            }
            if (id != 0)
                link.Tell(notify, WM_COMMAND, MAKEWPARAM(id, 0));
        });
        widget->SetDropDown([model, notify, link](int index) {
            link.Ask([model, notify, link, index] {
                if (model->live.load())
                    SendMessageW(notify, WM_USER_TBDROPDOWN, reinterpret_cast<WPARAM>(link.Hwnd()), index);
            }, HostBarLink::Wait::Menu);
        });
        struct Told
        {
            std::map<int, std::wstring> texts;
            QElapsedTimer unanswered;
        };
        widget->SetToolTip(PluginToolTip(), [model, notify, link, told = std::make_shared<Told>()](int index) {
            if (told->unanswered.isValid() && !told->unanswered.hasExpired(2000))
                return told->texts[index];
            auto text = std::make_shared<std::vector<wchar_t>>(TOOLTIP_TEXT_MAX, L'\0');
            TOOLBAR_TOOLTIP asked{};
            {
                std::lock_guard<std::mutex> guard(model->lock);
                if (!model->live.load() || index < 0 || index >= static_cast<int>(model->items.size()))
                    return std::wstring();
                asked.ID = model->items[static_cast<size_t>(index)].id;
                asked.CustomData = model->items[static_cast<size_t>(index)].custom;
            }
            asked.HToolBar = link.Hwnd();
            asked.Index = static_cast<DWORD>(index);
            const bool answered = link.Ask([model, notify, asked, text]() mutable {
                asked.Buffer = text->data();
                if (model->live.load())
                    SendMessageW(notify, WM_USER_TBGETTOOLTIP, reinterpret_cast<WPARAM>(asked.HToolBar), reinterpret_cast<LPARAM>(&asked));
            }, HostBarLink::Wait::Text);
            if (answered)
            {
                told->unanswered.invalidate();
                told->texts[index] = text->data();
            }
            else
                told->unanswered.start();
            return told->texts[index];
        });
        return widget;
    }
};

class HostToolBar final : public CGUIToolBarAbstract
{
public:
    explicit HostToolBar(HWND notify) : notify_(notify) {}
    ~HostToolBar()
    {
        model_->live.store(false);
        child_.Destroy();
    }
    BOOL WINAPI CreateWnd(HWND hParent) override
    {
        return child_.Create(hParent, [model = model_, notify = notify_](const HostBarLink& link) {
                   return HostToolBarWidget::Make(model, notify, link);
               }) != nullptr
                   ? TRUE
                   : FALSE;
    }
    HWND WINAPI GetHWND() override { return child_.Hwnd(); }
    int WINAPI GetNeededWidth() override
    {
        const double ratio = child_.PixelRatio();
        return qRound(HostToolBarWidget::NeededWidth(*model_, ratio) * ratio);
    }
    int WINAPI GetNeededHeight() override
    {
        const double ratio = child_.PixelRatio();
        return qRound(HostToolBarWidget::NeededHeight(*model_, ratio) * ratio);
    }
    void WINAPI SetFont() override { Repaint(); }
    BOOL WINAPI GetItemRect(int index, RECT& r) override
    {
        const double ratio = child_.PixelRatio();
        return ScreenCell(child_.Hwnd(), HostToolBarWidget::CellsOf(*model_, ratio), index, r, ratio);
    }
    BOOL WINAPI CheckItem(DWORD position, BOOL byPosition, BOOL checked) override
    {
        return SetState(position, byPosition, TLBI_STATE_CHECKED, checked != FALSE);
    }
    BOOL WINAPI EnableItem(DWORD position, BOOL byPosition, BOOL enabled) override
    {
        return SetState(position, byPosition, TLBI_STATE_GRAYED, enabled == FALSE);
    }
    BOOL WINAPI ReplaceImage(DWORD, BOOL, HICON, BOOL, BOOL) override { return FALSE; }
    int WINAPI FindItemPosition(DWORD id) override
    {
        std::lock_guard<std::mutex> guard(model_->lock);
        for (size_t i = 0; i < model_->items.size(); i++)
            if (model_->items[i].id == id && (model_->items[i].style & TLBI_STYLE_SEPARATOR) == 0)
                return static_cast<int>(i);
        return -1;
    }
    void WINAPI SetImageList(HIMAGELIST list) override { SetImages(model_->images, list); }
    HIMAGELIST WINAPI GetImageList() override { return model_->images; }
    void WINAPI SetHotImageList(HIMAGELIST list) override { SetImages(model_->hot, list); }
    HIMAGELIST WINAPI GetHotImageList() override { return model_->hot; }
    void WINAPI SetStyle(DWORD style) override { model_->style = style; }
    DWORD WINAPI GetStyle() override { return model_->style; }
    BOOL WINAPI RemoveItem(DWORD position, BOOL byPosition) override
    {
        {
            std::lock_guard<std::mutex> guard(model_->lock);
            const int i = Index(position, byPosition);
            if (i < 0)
                return FALSE;
            model_->items.erase(model_->items.begin() + i);
        }
        Repaint();
        return TRUE;
    }
    void WINAPI RemoveAllItems() override
    {
        {
            std::lock_guard<std::mutex> guard(model_->lock);
            model_->items.clear();
        }
        Repaint();
    }
    int WINAPI GetItemCount() override
    {
        std::lock_guard<std::mutex> guard(model_->lock);
        return static_cast<int>(model_->items.size());
    }
    void WINAPI Customize() override {}
    void WINAPI SetPadding(const TOOLBAR_PADDING*) override {}
    void WINAPI GetPadding(TOOLBAR_PADDING* padding) override
    {
        if (padding != nullptr)
            *padding = TOOLBAR_PADDING{};
    }
    void WINAPI UpdateItemsState() override { Repaint(); }
    int WINAPI HitTest(int, int) override { return -1; }
    BOOL WINAPI InsertMarkHitTest(int, int, int&, BOOL&) override { return FALSE; }
    void WINAPI SetInsertMark(int, BOOL) override {}
    int WINAPI SetHotItem(int) override { return -1; }
    void WINAPI OnColorsChanged() override { Repaint(); }
    BOOL WINAPI InsertItem2(DWORD position, BOOL byPosition, const TLBI_ITEM_INFO2* tii) override
    {
        if (tii == nullptr)
            return FALSE;
        {
            std::lock_guard<std::mutex> guard(model_->lock);
            HostToolBarModel::Item item;
            Apply(item, tii);
            int at = byPosition ? (position == 0xFFFFFFFF ? -1 : static_cast<int>(position)) : Index(position, FALSE);
            if (at < 0 || at > static_cast<int>(model_->items.size()))
                at = static_cast<int>(model_->items.size());
            model_->items.insert(model_->items.begin() + at, item);
        }
        Repaint();
        return TRUE;
    }
    BOOL WINAPI SetItemInfo2(DWORD position, BOOL byPosition, const TLBI_ITEM_INFO2* tii) override
    {
        if (tii == nullptr)
            return FALSE;
        {
            std::lock_guard<std::mutex> guard(model_->lock);
            const int i = Index(position, byPosition);
            if (i < 0)
                return FALSE;
            Apply(model_->items[static_cast<size_t>(i)], tii);
        }
        Repaint();
        return TRUE;
    }
    BOOL WINAPI GetItemInfo2(DWORD position, BOOL byPosition, TLBI_ITEM_INFO2* tii) override
    {
        if (tii == nullptr)
            return FALSE;
        std::lock_guard<std::mutex> guard(model_->lock);
        const int i = Index(position, byPosition);
        if (i < 0)
            return FALSE;
        const auto& item = model_->items[static_cast<size_t>(i)];
        if (tii->Mask & TLBI_MASK_ID)
            tii->ID = item.id;
        if (tii->Mask & TLBI_MASK_STYLE)
            tii->Style = item.style;
        if (tii->Mask & TLBI_MASK_STATE)
            tii->State = item.state;
        if (tii->Mask & TLBI_MASK_IMAGEINDEX)
            tii->ImageIndex = item.image;
        if (tii->Mask & TLBI_MASK_ENABLER)
            tii->Enabler = item.enabler;
        if (tii->Mask & TLBI_MASK_CUSTOMDATA)
            tii->CustomData = item.custom;
        if ((tii->Mask & TLBI_MASK_TEXT) && tii->Text != nullptr && tii->TextLen > 0)
        {
            const size_t copied = std::min(static_cast<size_t>(tii->TextLen) - 1, item.text.size());
            std::copy_n(item.text.c_str(), copied, tii->Text);
            tii->Text[copied] = L'\0';
        }
        if (tii->Mask & TLBI_MASK_TEXTLEN)
            tii->TextLen = static_cast<int>(item.text.size());
        return TRUE;
    }

private:
    int Index(DWORD position, BOOL byPosition) const
    {
        if (byPosition)
            return position < model_->items.size() ? static_cast<int>(position) : -1;
        for (size_t i = 0; i < model_->items.size(); i++)
            if (model_->items[i].id == position)
                return static_cast<int>(i);
        return -1;
    }
    BOOL SetState(DWORD position, BOOL byPosition, DWORD flag, bool on)
    {
        {
            std::lock_guard<std::mutex> guard(model_->lock);
            const int i = Index(position, byPosition);
            if (i < 0)
                return FALSE;
            auto& item = model_->items[static_cast<size_t>(i)];
            item.state = on ? item.state | flag : item.state & ~flag;
        }
        Repaint();
        return TRUE;
    }
    static void Apply(HostToolBarModel::Item& item, const TLBI_ITEM_INFO2* tii)
    {
        if (tii->Mask & TLBI_MASK_STYLE)
            item.style = tii->Style;
        if (tii->Mask & TLBI_MASK_STATE)
            item.state = tii->State;
        if (tii->Mask & TLBI_MASK_ID)
            item.id = tii->ID;
        if (tii->Mask & TLBI_MASK_IMAGEINDEX)
            item.image = tii->ImageIndex;
        if (tii->Mask & TLBI_MASK_ENABLER)
            item.enabler = tii->Enabler;
        if (tii->Mask & TLBI_MASK_CUSTOMDATA)
            item.custom = tii->CustomData;
        if ((tii->Mask & TLBI_MASK_TEXT) && tii->Text != nullptr)
            item.text = tii->Text;
    }
    void Repaint()
    {
        {
            std::lock_guard<std::mutex> guard(model_->lock);
            model_->drawn.clear();
        }
        child_.Update();
    }
    void SetImages(HIMAGELIST& list, HIMAGELIST to)
    {
        {
            std::lock_guard<std::mutex> guard(model_->lock);
            list = to;
        }
        Repaint();
    }

    std::shared_ptr<HostToolBarModel> model_ = std::make_shared<HostToolBarModel>();
    HWND notify_;
    HostEmbeddedChild child_;
};

#ifndef _WIN32
class HostHyperLink final : public CGUIHyperLinkAbstract
{
public:
    HostHyperLink(HWND parent, HWND window, DWORD flags) : parent_(parent), window_(window), underline_((flags & STF_UNDERLINE) != 0) {}
    BOOL WINAPI SetText(const wchar_t* text) override { return SetWindowTextW(window_, text != nullptr ? text : L""); }
    const wchar_t* WINAPI GetText() override
    {
        std::vector<wchar_t> text(static_cast<size_t>(std::max(GetWindowTextLengthW(window_), 0)) + 1, L'\0');
        GetWindowTextW(window_, text.data(), static_cast<int>(text.size()));
        text_ = text.data();
        return text_.c_str();
    }
    void WINAPI SetActionOpen(const wchar_t* file) override
    {
        SetPluginLink(window_, underline_, [parent = parent_, target = std::wstring(file != nullptr ? file : L"")] {
            ShellExecuteW(parent, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        });
    }
    void WINAPI SetActionPostCommand(WORD command) override
    {
        SetPluginLink(window_, underline_, [parent = parent_, command] { PostMessageW(parent, WM_COMMAND, command, 0); });
    }
    BOOL WINAPI SetActionShowHint(const wchar_t*) override { return FALSE; }
    BOOL WINAPI SetToolTipText(const wchar_t*) override { return FALSE; }
    void WINAPI SetToolTip(HWND, DWORD) override {}

private:
    HWND parent_, window_;
    bool underline_;
    std::wstring text_;
};
#endif

class HostGUI final : public CSalamanderGUIDefaults
{
public:
    CGUIMenuPopupAbstract* WINAPI CreateMenuPopup() override { return new HostMenuPopup(); }
    BOOL WINAPI DestroyMenuPopup(CGUIMenuPopupAbstract* popup) override
    {
        delete static_cast<HostMenuPopup*>(popup);
        return TRUE;
    }
#ifdef _WIN32
    CGUIButtonAbstract* WINAPI AttachButton(HWND parent, int ctrlID, DWORD flags) override
    {
        HWND control = GetDlgItem(parent, ctrlID);
        if (control == nullptr)
            return nullptr;
        if ((flags & BTF_DROPDOWN) != 0 && GetPropW(control, kDropDownProc) == nullptr)
        {
            SetPropW(control, kDropDownProc, reinterpret_cast<HANDLE>(GetWindowLongPtrW(control, GWLP_WNDPROC)));
            SetWindowLongPtrW(control, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(DropDownButtonProc));
            InvalidateRect(control, nullptr, TRUE);
        }
        auto& button = buttons_[control];
        button = std::make_unique<HostButton>();
        return button.get();
    }
    CGUIProgressBarAbstract* WINAPI AttachProgressBar(HWND parent, int ctrlID) override
    {
        HWND control = GetDlgItem(parent, ctrlID);
        return control != nullptr ? new plugincontrols::ProgressBar(control) : nullptr;
    }
    CGUIHyperLinkAbstract* WINAPI AttachHyperLink(HWND parent, int ctrlID, DWORD flags) override
    {
        HWND control = GetDlgItem(parent, ctrlID);
        if (control == nullptr)
            return nullptr;
        const auto open = [this, parent](const std::wstring& file) {
            SHELLEXECUTEINFOW run = {sizeof(run)};
            run.fMask = SEE_MASK_FLAG_NO_UI;
            run.hwnd = parent;
            run.lpVerb = L"open";
            run.lpFile = file.c_str();
            run.nShow = SW_SHOWNORMAL;
            if (!ShellExecuteExW(&run) && services != nullptr && services->salMessageBox)
                services->salMessageBox(parent, QtPlatformErrorText(GetLastError()), services->text(IDS_ERRORTITLE), MB_OK | MB_ICONEXCLAMATION);
        };
        return new plugincontrols::HyperLink(control, flags, open, services != nullptr ? services->text(IDS_COPYTOCLIPBOARD) : L"&Copy");
    }
    BOOL WINAPI ChangeToArrowButton(HWND parent, int ctrlID) override
    {
        HWND control = GetDlgItem(parent, ctrlID);
        if (control == nullptr)
            return FALSE;
        new plugincontrols::ArrowButton(control);
        return TRUE;
    }
    CGUIToolbarHeaderAbstract* WINAPI AttachToolbarHeader(HWND parent, int ctrlID, HWND align, DWORD buttons) override
    {
        HWND control = GetDlgItem(parent, ctrlID);
        return control != nullptr ? new plugincontrols::ToolbarHeader(control, align, buttons) : nullptr;
    }
    BOOL WINAPI DisableWindowVisualStyles(HWND window) override { return SUCCEEDED(SetWindowTheme(window, L" ", L" ")); }
    void WINAPI SetSubjectTruncatedText(HWND subject, const wchar_t* format, const wchar_t* fileName, BOOL isDir, BOOL duplicateAmpersands) override
    {
        if (format == nullptr || fileName == nullptr)
            return;
        const int shown = services != nullptr ? PluginSettings::Now(*services).panels.fileNameFormat : ConfigPanelsValues().fileNameFormat;
        plugincontrols::SetSubject(subject, format, AlterFileNameW(fileName, shown, 0, isDir != FALSE), duplicateAmpersands != FALSE);
    }
    void WINAPI ArrangeHorizontalLines(HWND window) override
    {
        sally::ui::ArrangeDialogLines(window, [](const char*) {});
    }
    int WINAPI GetWindowFontHeight(HWND window) override
    {
        LOGFONTW font = {};
        const auto used = reinterpret_cast<HFONT>(SendMessageW(window, WM_GETFONT, 0, 0));
        return GetObjectW(used, sizeof(font), &font) != 0 ? font.lfHeight : -12;
    }
    BOOL WINAPI CreateGrayscaleAndMaskBitmaps(HBITMAP source, COLORREF transparent, HBITMAP& gray, HBITMAP& mask) override
    {
        return sally::ui::CreateGrayscaleAndMaskBitmaps(source, transparent, gray, mask);
    }
    const QtPluginHostServices* services = nullptr;
#endif
    CGUIToolBarAbstract* WINAPI CreateToolBar(HWND hNotifyWindow) override { return new HostToolBar(hNotifyWindow); }
    BOOL WINAPI DestroyToolBar(CGUIToolBarAbstract* bar) override
    {
        delete static_cast<HostToolBar*>(bar);
        return TRUE;
    }
    CGUIMenuBarAbstract* WINAPI CreateMenuBar(CGUIMenuPopupAbstract* menu, HWND hNotifyWindow) override
    {
        return menu != nullptr ? new HostMenuBar(static_cast<HostMenuPopup*>(menu), hNotifyWindow) : nullptr;
    }
    BOOL WINAPI DestroyMenuBar(CGUIMenuBarAbstract* bar) override
    {
        delete static_cast<HostMenuBar*>(bar);
        return TRUE;
    }
#ifndef _WIN32
    void WINAPI SetSubjectTruncatedText(HWND subject, const wchar_t* format, const wchar_t* fileName, BOOL isDir, BOOL duplicateAmpersands) override
    {
        if (format != nullptr && fileName != nullptr)
            SetPluginSubject(subject, format, fileName, duplicateAmpersands != FALSE);
        (void)isDir;
    }
    BOOL WINAPI DisableWindowVisualStyles(HWND) override { return TRUE; }
    CGUIButtonAbstract* WINAPI AttachButton(HWND parent, int ctrlID, DWORD flags) override
    {
        HWND control = GetDlgItem(parent, ctrlID);
        if (control == nullptr || !SetPluginButtonFlags(control, flags))
            return nullptr;
        auto& button = buttons_[control];
        button = std::make_unique<HostButton>();
        return button.get();
    }
    CGUIHyperLinkAbstract* WINAPI AttachHyperLink(HWND parent, int ctrlID, DWORD flags) override
    {
        HWND control = GetDlgItem(parent, ctrlID);
        if (control == nullptr)
            return nullptr;
        auto& link = links_[control];
        link = std::make_unique<HostHyperLink>(parent, control, flags);
        return link.get();
    }
#endif
    CGUIColorArrowButtonAbstract* WINAPI AttachColorArrowButton(HWND parent, int ctrlID, BOOL showArrow) override
    {
        HWND control = GetDlgItem(parent, ctrlID);
        if (control == nullptr)
            return nullptr;
#ifdef _WIN32
        return new plugincontrols::ColorArrowButton(control, showArrow != FALSE);
#else
        auto& button = colorButtons_[control];
        button = std::make_unique<HostColorArrowButton>(control, showArrow);
        return button.get();
#endif
    }
    CGUIStaticTextAbstract* WINAPI AttachStaticText(HWND parent, int ctrlID, DWORD flags) override
    {
        HWND control = GetDlgItem(parent, ctrlID);
        if (control == nullptr)
            return nullptr;
        auto& text = statics_[control];
        auto attached = std::make_unique<HostStaticText>(control, flags);
        text = std::move(attached);
        return text.get();
    }
    CGUIIconListAbstract* WINAPI CreateIconList() override { return new HostIconList(); }

private:
#ifndef _WIN32
    std::map<HWND, std::unique_ptr<HostHyperLink>> links_;
    std::map<HWND, std::unique_ptr<HostColorArrowButton>> colorButtons_;
#endif
    std::map<HWND, std::unique_ptr<HostButton>> buttons_;

public:
    BOOL WINAPI DestroyIconList(CGUIIconListAbstract* iconList) override
    {
        delete static_cast<HostIconList*>(iconList);
        return TRUE;
    }

private:
    std::map<HWND, std::unique_ptr<HostStaticText>> statics_;
};

class HostSafeFile final : public CSalamanderSafeFileDefaults
{
    CSalamanderGeneralAbstract& general_;
    const QtPluginHostServices& services_;
    std::wstring Text(int id) const { return services_.text ? services_.text(id) : std::wstring(); }

public:
    HostSafeFile(CSalamanderGeneralAbstract& general, const QtPluginHostServices& services) : general_(general), services_(services) {}
    BOOL WINAPI SafeFileOpen(SAFE_FILE* file, const wchar_t* fileName, DWORD access, DWORD share, DWORD disposition, DWORD flags,
                             HWND parent, DWORD, DWORD* pressedButton, DWORD*) override
    {
        if (pressedButton != nullptr)
            *pressedButton = DIALOG_CANCEL;
        if (fileName == nullptr)
            return FALSE;
        HANDLE h = CreateFileW(fileName, access, share, nullptr, disposition, flags, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            return FALSE;
        if (file != nullptr)
            Fill(*file, h, fileName, parent, access, share, disposition, flags);
        return TRUE;
    }
    HANDLE WINAPI SafeFileCreate(const wchar_t* fileName, DWORD access, DWORD share, DWORD flags, BOOL isDir, HWND parent,
                                 const wchar_t* srcFileName, const wchar_t* srcFileInfo, DWORD* silentMask, BOOL allowSkip, BOOL* skipped,
                                 wchar_t* skipPath, int skipPathMax, CQuadWord*, SAFE_FILE* file) override
    {
        using sally::safe_file::ExistingOutcome;
        using sally::safe_file::ExistingQuestion;
        if (skipped != nullptr)
            *skipped = FALSE;
        if (skipPath != nullptr && skipPathMax > 0)
            *skipPath = 0;
        if (fileName == nullptr)
            return INVALID_HANDLE_VALUE;
        const auto skip = [&](bool giveUpPath) {
            if (skipped != nullptr)
                *skipped = TRUE;
            if (giveUpPath && skipPath != nullptr && skipPathMax > 0)
            {
                size_t n = 0;
                for (; n + 1 < static_cast<size_t>(skipPathMax) && fileName[n] != 0; n++)
                    skipPath[n] = fileName[n];
                skipPath[n] = 0;
            }
            return INVALID_HANDLE_VALUE;
        };
        const auto again = [&](DWORD skipFlag, DWORD error, int caption, bool& left) {
            int answer = DIALOG_SKIP;
            if (silentMask == nullptr || (*silentMask & skipFlag) == 0 || !allowSkip)
                answer = OnUiThread([&] {
                    return general_.DialogError(parent, allowSkip ? BUTTONS_RETRYSKIPCANCEL : BUTTONS_RETRYCANCEL, fileName,
                                                QtPlatformErrorText(error).c_str(), Text(caption).c_str());
                });
            if (answer == DIALOG_SKIPALL && silentMask != nullptr)
                *silentMask |= skipFlag;
            left = answer == DIALOG_SKIP || answer == DIALOG_SKIPALL;
            return answer == DIALOG_RETRY;
        };
        DWORD attr;
        while ((attr = GetFileAttributesW(fileName)) != INVALID_FILE_ATTRIBUTES)
        {
            sally::safe_file::ExistingTarget existing;
            existing.Attributes = attr;
            existing.WantsFolder = isDir != FALSE;
            existing.AllowSkip = allowSkip != FALSE;
            existing.HasSource = srcFileName != nullptr;
            existing.ConfirmOverwrite = !services_.confirmOverwrite || services_.confirmOverwrite(false);
            existing.ConfirmHiddenOverwrite = !services_.confirmOverwrite || services_.confirmOverwrite(true);
            bool clearAttributes = false;
            const ExistingOutcome outcome = sally::safe_file::ResolveExistingTarget(
                existing, silentMask, clearAttributes, [&](ExistingQuestion question, DWORD buttons) {
                    return OnUiThread([&]() -> int {
                        const std::wstring overwriting = Text(IDS_CONFIRMFILEOVERWRITING);
                        switch (question)
                        {
                        case ExistingQuestion::FolderInTheWay:
                            return general_.DialogError(parent, buttons, fileName, Text(IDS_NAMEALREADYUSEDFORDIR).c_str(),
                                                        Text(IDS_ERRORCREATINGFILE).c_str());
                        case ExistingQuestion::FileInTheWay:
                            return general_.DialogError(parent, buttons, fileName, Text(IDS_NAMEALREADYUSED).c_str(),
                                                        Text(IDS_ERRORCREATINGDIR).c_str());
                        case ExistingQuestion::OverwriteHidden:
                            return general_.DialogQuestion(parent, buttons, fileName, Text(IDS_WANTOVERWRITESHFILE).c_str(),
                                                           overwriting.c_str());
                        case ExistingQuestion::Overwrite: break;
                        }
                        if (srcFileName == nullptr)
                            return general_.DialogQuestion(parent, buttons, fileName, Text(IDS_NEWLYCREATEDFILE).c_str(), overwriting.c_str());
                        const std::wstring info = services_.overwriteInfo ? services_.overwriteInfo(fileName) : std::wstring();
                        return general_.DialogOverwrite(parent, buttons, fileName, info.c_str(), srcFileName, srcFileInfo);
                    });
                });
            if (outcome == ExistingOutcome::UseFolder)
                return reinterpret_cast<HANDLE>(1);
            if (outcome == ExistingOutcome::Skipped)
                return skip(isDir != FALSE);
            if (outcome == ExistingOutcome::Refused)
                return INVALID_HANDLE_VALUE;
            if (outcome == ExistingOutcome::LookAgain)
                continue;
            if (clearAttributes)
                SetFileAttributesW(fileName, FILE_ATTRIBUTE_NORMAL);
            break;
        }
        bool left = false;
        if (attr == INVALID_FILE_ATTRIBUTES)
            while (!EnsurePath(fileName, isDir != FALSE))
                if (!again(SILENT_SKIP_DIR_CREATE, GetLastError(), IDS_ERRORCREATINGDIR, left))
                    return left ? skip(true) : INVALID_HANDLE_VALUE;
        if (isDir)
        {
            const DWORD made = GetFileAttributesW(fileName);
            return made != INVALID_FILE_ATTRIBUTES && (made & FILE_ATTRIBUTE_DIRECTORY) != 0 ? reinterpret_cast<HANDLE>(1) : INVALID_HANDLE_VALUE;
        }
        HANDLE h;
        while ((h = CreateFileW(fileName, access, share, nullptr, CREATE_ALWAYS, flags, nullptr)) == INVALID_HANDLE_VALUE)
            if (!again(SILENT_SKIP_FILE_CREATE, GetLastError(), IDS_ERRORCREATINGFILE, left))
                return left ? skip(false) : INVALID_HANDLE_VALUE;
        if (file != nullptr)
            Fill(*file, h, fileName, parent, access, share, CREATE_ALWAYS, flags);
        return h;
    }
    static bool EnsurePath(const std::wstring& name, bool self)
    {
        std::wstring target = name;
        if (!self)
        {
            const size_t cut = target.find_last_of(L"\\/");
            if (cut == std::wstring::npos)
                return true;
            target.resize(cut);
        }
        while (!target.empty() && (target.back() == L'\\' || target.back() == L'/'))
            target.pop_back();
        if (target.empty())
            return true;
        const DWORD attr = GetFileAttributesW(target.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES)
            return (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (!EnsurePath(target, false))
            return false;
        return CreateDirectoryW(target.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
    }
    void WINAPI SafeFileClose(SAFE_FILE* file) override
    {
        if (file == nullptr)
            return;
        if (file->HFile != nullptr && file->HFile != INVALID_HANDLE_VALUE)
            CloseHandle(file->HFile);
        file->HFile = nullptr;
        std::free(file->FileName);
        file->FileName = nullptr;
    }
    BOOL WINAPI SafeFileSeek(SAFE_FILE* file, CQuadWord* distance, DWORD moveMethod, DWORD* error) override
    {
        LARGE_INTEGER to, at;
        if (file == nullptr || distance == nullptr)
            return FALSE;
        to.LowPart = distance->LoDWord;
        to.HighPart = static_cast<LONG>(distance->HiDWord);
        if (!SetFilePointerEx(file->HFile, to, &at, moveMethod))
        {
            if (error != nullptr)
                *error = GetLastError();
            return FALSE;
        }
        distance->Set(at.LowPart, static_cast<DWORD>(at.HighPart));
        return TRUE;
    }
    BOOL WINAPI SafeFileSeekMsg(SAFE_FILE* file, CQuadWord* distance, DWORD moveMethod, HWND, DWORD, DWORD* pressedButton, DWORD*,
                                BOOL) override
    {
        if (pressedButton != nullptr)
            *pressedButton = DIALOG_CANCEL;
        return SafeFileSeek(file, distance, moveMethod, nullptr);
    }
    BOOL WINAPI SafeFileGetSize(SAFE_FILE* file, CQuadWord* fileSize, DWORD* error) override
    {
        LARGE_INTEGER size;
        if (file == nullptr || fileSize == nullptr || !GetFileSizeEx(file->HFile, &size))
        {
            if (error != nullptr)
                *error = GetLastError();
            return FALSE;
        }
        fileSize->Set(size.LowPart, static_cast<DWORD>(size.HighPart));
        return TRUE;
    }
    BOOL WINAPI SafeFileRead(SAFE_FILE* file, LPVOID buffer, DWORD count, LPDWORD read, HWND, DWORD, DWORD* pressedButton, DWORD*) override
    {
        if (pressedButton != nullptr)
            *pressedButton = DIALOG_CANCEL;
        return file != nullptr && ReadFile(file->HFile, buffer, count, read, nullptr) ? TRUE : FALSE;
    }
    BOOL WINAPI SafeFileWrite(SAFE_FILE* file, LPVOID buffer, DWORD count, LPDWORD written, HWND, DWORD, DWORD* pressedButton, DWORD*) override
    {
        if (pressedButton != nullptr)
            *pressedButton = DIALOG_CANCEL;
        return file != nullptr && WriteFile(file->HFile, buffer, count, written, nullptr) ? TRUE : FALSE;
    }

private:
    static void Fill(SAFE_FILE& file, HANDLE h, const wchar_t* name, HWND parent, DWORD access, DWORD share, DWORD disposition, DWORD flags)
    {
        file.HFile = h;
        const size_t length = std::wcslen(name) + 1;
        file.FileName = static_cast<wchar_t*>(std::malloc(length * sizeof(wchar_t)));
        if (file.FileName != nullptr)
            std::memcpy(file.FileName, name, length * sizeof(wchar_t));
        file.HParentWnd = parent;
        file.dwDesiredAccess = access;
        file.dwShareMode = share;
        file.dwCreationDisposition = disposition;
        file.dwFlagsAndAttributes = flags;
        file.WholeFileAllocated = FALSE;
    }
};

class HostRegistry final : public CSalamanderRegistryAbstract
{
public:
    HostRegistry(IRegistry& store, bool writable) : store_(store), writable_(writable) {}

    RegistryResult Result() const { return store_.Result().success ? validation_.result : store_.Result(); }

    BOOL WINAPI ClearKey(HKEY key) override
    {
        std::vector<std::wstring> children, values;
        if (!store_.EnumSubKeys(key, children).success || !store_.EnumValues(key, values).success)
            return FALSE;
        for (const auto& child : children)
            if (!store_.DeleteKeyRecursive(key, child.c_str()).success)
                return FALSE;
        for (const auto& value : values)
            if (!store_.DeleteValue(key, value.c_str()).success)
                return FALSE;
        return TRUE;
    }
    BOOL WINAPI CreateKey(HKEY key, const wchar_t* name, HKEY& child) override { return store_.CreateKey(key, name, child).success; }
    BOOL WINAPI OpenKey(HKEY key, const wchar_t* name, HKEY& child) override
    {
        return (writable_ ? store_.OpenKeyReadWrite(key, name, child) : store_.OpenKeyRead(key, name, child)).success;
    }
    void WINAPI CloseKey(HKEY key) override { store_.CloseKey(key); }
    BOOL WINAPI DeleteKey(HKEY key, const wchar_t* name) override { return store_.DeleteKey(key, name).success; }
    BOOL WINAPI DeleteValue(HKEY key, const wchar_t* name) override { return store_.DeleteValue(key, name).success; }
    BOOL WINAPI GetValue(HKEY key, const wchar_t* name, DWORD type, void* buffer, DWORD capacity) override
    {
        return plugins::ReadRegistryValue(store_, key, name, type, buffer, capacity);
    }
    BOOL WINAPI GetSize(HKEY key, const wchar_t* name, DWORD type, DWORD& bytes) override
    {
        return plugins::ReadRegistryValue(store_, key, name, type, nullptr, 0, &bytes);
    }
    BOOL WINAPI SetValue(HKEY key, const wchar_t* name, DWORD type, const void* data, DWORD bytes) override
    {
        if (type == REG_SZ)
        {
            const auto* text = static_cast<const wchar_t*>(data);
            size_t length = 0;
            if (!text || !ComputeRegSzSafeLength(text, length, bytes == DWORD(-1) ? 65536 : bytes / sizeof(wchar_t)))
                return validation_.Add(RegistryResult::Error(ERROR_INVALID_DATA));
            return store_.SetString(key, name, text).success;
        }
        if ((!data && bytes) || bytes == DWORD(-1) || (type == REG_DWORD && bytes != sizeof(DWORD)) ||
            (type == REG_QWORD && bytes != sizeof(uint64_t)))
            return validation_.Add(RegistryResult::Error(ERROR_INVALID_DATA));
        return store_.WriteValue(key, name, static_cast<RegValueType>(type), data, bytes).success;
    }

private:
    configuration::CheckedRegistryWriter store_;
    bool writable_;
    configuration::RegistryWriteBatch validation_;
};

class HostForOperations final : public CSalamanderForOperationsDefaults
{
public:
    explicit HostForOperations(const QtPluginHostServices& services) : services_(services) {}
    ~HostForOperations() { CloseProgressDialog(); }

    void WINAPI OpenProgressDialog(const wchar_t* title, BOOL twoProgressBars, HWND, BOOL fileProgress) override
    {
        if (window_ != nullptr || !services_.openProgress)
            return;
        two_ = twoProgressBars != FALSE;
        window_ = services_.openProgress(title != nullptr ? title : L"", two_, !two_ && fileProgress != FALSE);
        for (std::wstring& line : cache_)
            line.clear();
        index_ = 0;
        total_[0] = total_[1] = 1;
        actual_[0] = actual_[1] = 0;
        dirty_[0] = dirty_[1] = linesDirty_ = false;
        lastTick_ = 0;
    }
    HWND WINAPI ProgressGetHWND() override
    {
        if (window_ == nullptr)
            return HWND{};
#ifdef _WIN32
        return reinterpret_cast<HWND>(window_->NativeHandle());
#else
        if (handle_ == nullptr)
            handle_ = OpenPluginHostWindow();
        return static_cast<HWND>(handle_);
#endif
    }
    void WINAPI CloseProgressDialog() override
    {
        Flush();
#ifndef _WIN32
        if (handle_ != nullptr)
            ClosePluginHostWindow(handle_);
        handle_ = nullptr;
#endif
        window_.reset();
    }
    void WINAPI ProgressSetTotalSize(const CQuadWord& totalSize1, const CQuadWord& totalSize2) override
    {
        if (!two_ && totalSize2.Value != Unset)
            return;
        if (window_ == nullptr)
            return;
        for (int i = 0; i < 2; ++i)
        {
            const std::uint64_t total = (i == 0 ? totalSize1 : totalSize2).Value;
            if (total != Unset)
            {
                total_[i] = std::max<std::uint64_t>(1, total);
                dirty_[i] = false;
            }
        }
    }
    void WINAPI ProgressDialogAddText(const wchar_t* txt, BOOL delayedPaint) override
    {
        if (window_ == nullptr || txt == nullptr)
            return;
        while (true)
        {
            while (*txt == L'\r' || *txt == L'\n' || *txt == L' ' || *txt == L'\t')
                ++txt;
            if (*txt == 0)
                break;
            index_ = (index_ + 1) % Lines;
            std::wstring& line = cache_[index_];
            line.clear();
            for (; *txt != 0 && *txt != L'\r' && *txt != L'\n'; ++txt)
                if (line.size() < 299)
                    line.push_back(*txt == L'/' || *txt == L'\\' ? PathSeparator : *txt);
            linesDirty_ = true;
        }
        Update(delayedPaint != FALSE);
    }
    BOOL WINAPI ProgressAddSize(int size, BOOL delayedPaint) override
    {
        if (window_ == nullptr)
            return TRUE;
        for (int i = 0; i < (two_ ? 2 : 1); ++i)
        {
            actual_[i] += static_cast<std::uint64_t>(static_cast<std::int64_t>(size));
            if (size != 0)
                dirty_[i] = true;
        }
        Update(delayedPaint != FALSE);
        return window_->Cancelled() ? FALSE : TRUE;
    }
    BOOL WINAPI ProgressSetSize(const CQuadWord& size1, const CQuadWord& size2, BOOL delayedPaint) override
    {
        if (!two_ && size2.Value != Unset)
            return FALSE;
        if (window_ == nullptr)
            return TRUE;
        for (int i = 0; i < 2; ++i)
        {
            const std::uint64_t size = (i == 0 ? size1 : size2).Value;
            if (size != Unset && size != actual_[i])
            {
                actual_[i] = size;
                dirty_[i] = true;
            }
        }
        return ProgressAddSize(0, delayedPaint);
    }
    BOOL WINAPI MoveFiles(const wchar_t* source, const wchar_t* target, const wchar_t* remapNameFrom, const wchar_t* remapNameTo) override
    {
        if (source == nullptr || target == nullptr || !services_.moveFiles)
            return FALSE;
        return services_.moveFiles(source, target, remapNameFrom != nullptr ? remapNameFrom : L"",
                                   remapNameTo != nullptr ? remapNameTo : L"")
                   ? TRUE
                   : FALSE;
    }
    void WINAPI ProgressEnableCancel(BOOL enable) override
    {
        if (window_ != nullptr)
        {
            window_->EnableCancel(enable != FALSE);
            window_->Pump();
        }
    }

private:
    static constexpr std::uint64_t Unset = ~std::uint64_t(0);
    static constexpr int Lines = 5;

    void Update(bool delayed)
    {
        if (!delayed)
            Flush();
        const auto now = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
        if (now - lastTick_ > 100)
        {
            lastTick_ = now;
            if (delayed)
                Flush();
        }
        if (window_ != nullptr)
            window_->Pump();
    }
    void Flush()
    {
        if (window_ == nullptr)
            return;
        if (linesDirty_)
        {
            std::vector<std::wstring> lines(Lines);
            for (int i = 0; i < Lines; ++i)
                lines[static_cast<size_t>(i)] = cache_[static_cast<size_t>((index_ + 1 + i) % Lines)];
            window_->SetLines(lines);
            linesDirty_ = false;
        }
        for (int i = 0; i < (two_ ? 2 : 1); ++i)
            if (dirty_[i])
            {
                const std::uint64_t a = actual_[i], t = total_[i];
                window_->SetProgress(i, a >= t ? (t == 0 ? 0 : 1000) : static_cast<int>(a * 1000 / t));
                dirty_[i] = false;
            }
    }

    const QtPluginHostServices& services_;
    std::unique_ptr<QtPluginProgressWindow> window_;
#ifndef _WIN32
    void* handle_ = nullptr;
#endif
    bool two_ = false;
    std::wstring cache_[Lines];
    int index_ = 0;
    std::uint64_t total_[2] = {1, 1}, actual_[2] = {0, 0};
    bool dirty_[2] = {false, false}, linesDirty_ = false;
    std::uint64_t lastTick_ = 0;
};

void HostGeneral::CallLoadOrSaveConfiguration(BOOL load, FSalLoadOrSaveConfiguration callback, void* param)
{
    SetLastError(ERROR_SUCCESS);
    if (!callback || !menuOwner) { SetLastError(ERROR_INVALID_PARAMETER); return; }
    const auto& record = menuOwner();
    if (!services_.pluginStore || !(record.functions & FUNCTION_LOADSAVECONFIGURATION)) {
        if (load) { CSalamanderRegistryDefaults registry; callback(TRUE, nullptr, &registry, param); }
        else SetLastError(ERROR_NOT_SUPPORTED);
        return;
    }
    if (record.regKeyName.empty() || record.regKeyName.find(L'\\') != std::wstring::npos) { SetLastError(ERROR_INVALID_DATA); return; }
    const auto result = services_.pluginStore(!load, [&](IRegistry& store, const std::wstring& path) {
        HKEY key = nullptr;
        const auto name = path + L"\\" + record.regKeyName;
        const auto opened = load ? store.OpenKeyRead(HKEY_CURRENT_USER, name.c_str(), key) : store.CreateKey(HKEY_CURRENT_USER, name.c_str(), key);
        if (!opened.success && (!load || (!opened.notFound() && opened.errorCode != ERROR_PATH_NOT_FOUND))) return opened;
        HostRegistry registry(store, !load);
        callback(load, key, &registry, param);
        if (key) store.CloseKey(key);
        return registry.Result();
    });
    SetLastError(result.success ? ERROR_SUCCESS : result.errorCode);
}

template <class Base> class HostMenuBuilder : public Base
{
public:
    HostMenuBuilder(QtPluginRecord& record, bool accept) : record_(record), accept_(accept) {}

    void WINAPI AddMenuItem(int iconIndex, const wchar_t* name, DWORD hotKey, int id, BOOL callGetState, DWORD state_or,
                            DWORD state_and, DWORD skillLevel) override
    {
        if (!accept_)
            return;
        PluginMenuItem item;
        item.iconIndex = iconIndex < -1 ? -1 : iconIndex;
        if (name != nullptr)
        {
            item.name = name;
            const size_t tab = item.name.find(L'\t');
            if ((hotKey & SALHOTKEY_HINT) == 0 && tab != std::wstring::npos)
                item.name.resize(tab);
        }
        item.hotKey = hotKey;
        item.declaredHotKey = static_cast<std::uint16_t>(hotKey);
        item.defaultsKnown = true;
        item.id = id;
        item.callGetState = callGetState != FALSE;
        item.stateOr = state_or;
        item.stateAnd = state_and;
        item.skillLevel = skillLevel;
        record_.menu.push_back(item);
    }
    void WINAPI AddSubmenuStart(int iconIndex, const wchar_t* name, int id, BOOL callGetState, DWORD state_or, DWORD state_and,
                                DWORD skillLevel) override
    {
        if (!accept_ || name == nullptr)
            return;
        PluginMenuItem item;
        item.type = PluginMenuItemType::StartSubmenu;
        item.iconIndex = iconIndex < -1 ? -1 : iconIndex;
        item.name = name;
        item.id = id;
        item.callGetState = callGetState != FALSE;
        item.stateOr = state_or;
        item.stateAnd = state_and;
        item.skillLevel = skillLevel;
        record_.menu.push_back(item);
        level_++;
    }
    void WINAPI AddSubmenuEnd() override
    {
        if (!accept_ || level_ == 0)
            return;
        level_--;
        PluginMenuItem item;
        item.type = PluginMenuItemType::EndSubmenu;
        item.skillLevel = MENU_SKILLLEVEL_ALL;
        record_.menu.push_back(item);
    }

private:
    QtPluginRecord& record_;
    bool accept_;
    int level_ = 0;
};

class HostConnect final : public HostMenuBuilder<CSalamanderConnectDefaults>
{
public:
    HostConnect(QtPluginRecord& record, bool accept, std::unique_ptr<HostIconList>& icons, HMODULE module)
        : HostMenuBuilder(record, accept), record_(record), icons_(icons), module_(module)
    {
    }
    void WINAPI SetBitmapWithIcons(HBITMAP bitmap) override
    {
        if (!bitmap)
            return;
#ifdef _WIN32
        auto image = QImage::fromHBITMAP(bitmap).convertToFormat(QImage::Format_RGB32);
#else
        const auto surface = reinterpret_cast<void* (*)(HBITMAP)>(reinterpret_cast<void*>(GetProcAddress(module_, "SalPluginBitmapSurface")));
        auto image = surface != nullptr ? pluginwindows::SurfaceCopy(surface(bitmap)).convertToFormat(QImage::Format_RGB32) : QImage();
        if (image.isNull())
            return;
#endif
        image.setAlphaChannel(image.createMaskFromColor(qRgb(255, 0, 255), Qt::MaskOutColor));
        auto icons = std::make_unique<HostIconList>();
        if (icons->LoadStrip(image, 16))
            icons_ = std::move(icons);
    }
    void WINAPI SetIconListForGUI(CGUIIconListAbstract* iconList) override
    {
        icons_.reset(static_cast<HostIconList*>(iconList));
    }
    void WINAPI SetPluginIcon(int iconIndex) override { record_.pluginIconIndex = iconIndex; }
    void WINAPI AddPanelArchiver(const wchar_t* extensions, BOOL edit, BOOL) override
    {
        if (extensions == nullptr)
            return;
        for (const std::wstring& ext : archives::ArchiveExtensionList(extensions))
        {
            bool known = false;
            for (const std::wstring& had : archives::ArchiveExtensionList(record_.panelArchiverExts))
                known = known || archives::ArchiveNamesEqual(had, ext, false);
            if (!known)
            {
                record_.panelArchiverExts += (record_.panelArchiverExts.empty() ? L"" : L";") + ext;
                if (edit)
                    record_.panelArchiverEditExts += (record_.panelArchiverEditExts.empty() ? L"" : L";") + ext;
            }
        }
    }
    void WINAPI AddViewer(const wchar_t* masks, BOOL) override
    {
        if (masks == nullptr || std::wcschr(masks, L'|') != nullptr)
            return;
        for (const std::wstring& mask : archives::ArchiveExtensionList(masks))
        {
            bool known = false;
            for (const std::wstring& had : archives::ArchiveExtensionList(record_.viewerMasks))
                known = known || archives::ArchiveNamesEqual(had, mask, false);
            if (!known)
                record_.viewerMasks += (record_.viewerMasks.empty() ? L"" : L";") + mask;
        }
    }
    void WINAPI ForceRemoveViewer(const wchar_t* mask) override
    {
        const auto trimmed = [](std::wstring text) {
            text.erase(0, std::min(text.size(), text.find_first_not_of(L" \t")));
            text.erase(text.find_last_not_of(L" \t") + 1);
            return text;
        };
        std::wstring left;
        for (const std::wstring& had : archives::ArchiveExtensionList(record_.viewerMasks))
            if (mask == nullptr || !archives::ArchiveNamesEqual(trimmed(had), trimmed(mask), false))
                left += (left.empty() ? L"" : L";") + had;
        record_.viewerMasks = std::move(left);
    }
    void WINAPI SetPluginMenuAndToolbarIcon(int iconIndex) override { record_.submenuIconIndex = iconIndex; }
    void WINAPI SetThumbnailLoader(const wchar_t* masks) override { record_.thumbnailMasks = masks != nullptr ? masks : L""; }
    void WINAPI SetChangeDriveMenuItem(const wchar_t* title, int iconIndex) override
    {
        record_.changeDriveTitle = title != nullptr ? title : L"";
        record_.changeDriveIcon = iconIndex;
    }
    void WINAPI AddCustomPacker(const wchar_t* title, const wchar_t* defaultExtension, BOOL update) override
    {
        if (title == nullptr || defaultExtension == nullptr || (!record_.customPackerTitle.empty() && !update))
            return;
        record_.customPackerTitle = title;
        record_.customPackerExt = defaultExtension;
    }
    void WINAPI AddCustomUnpacker(const wchar_t* title, const wchar_t* masks, BOOL update) override
    {
        if (title == nullptr || masks == nullptr || (!record_.customUnpackerTitle.empty() && !update))
            return;
        record_.customUnpackerTitle = title;
        record_.customUnpackerMasks = masks;
    }

private:
    QtPluginRecord& record_;
    [[maybe_unused]] HMODULE module_;
    std::unique_ptr<HostIconList>& icons_;
};

class HostBuildMenuDefaults : public CSalamanderBuildMenuAbstract
{
public:
    void WINAPI SetIconListForMenu(CGUIIconListAbstract*) override {}
};

class HostBuildMenu final : public HostMenuBuilder<HostBuildMenuDefaults>
{
public:
    using HostMenuBuilder::HostMenuBuilder;
};

class HostEntry final : public CSalamanderPluginEntryDefaults
{
public:
    HostEntry(HWND parent, QtPluginRecord& record, CSalamanderDebugAbstract* debug, CSalamanderGeneralAbstract* general,
              CSalamanderGUIAbstract* gui, CSalamanderSafeFileAbstract* safeFile, DWORD loadInfo)
        : parent_(parent), record_(record), debug_(debug), general_(general), gui_(gui), safeFile_(safeFile), loadInfo_(loadInfo)
    {
    }

    bool DataValid() const { return valid_; }
    bool ShowError() const { return !error_; }
    DWORD Functions() const { return functions_; }

    int WINAPI GetVersion() override { return LAST_VERSION_OF_SALAMANDER; }
    HWND WINAPI GetParentWindow() override { return parent_; }
    CSalamanderDebugAbstract* WINAPI GetSalamanderDebug() override { return debug_; }
    CSalamanderGeneralAbstract* WINAPI GetSalamanderGeneral() override { return general_; }
    DWORD WINAPI GetLoadInformation() override { return loadInfo_; }
    WORD WINAPI GetCurrentSalamanderLanguageID() override { return MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US); }
    CSalamanderGUIAbstract* WINAPI GetSalamanderGUI() override { return gui_; }
    CSalamanderSafeFileAbstract* WINAPI GetSalamanderSafeFile() override { return safeFile_; }
    void WINAPI SetPluginHomePageURL(const wchar_t* url) override { record_.homePage = url != nullptr ? url : L""; }

    BOOL WINAPI SetBasicPluginData(const wchar_t* pluginName, DWORD functions, const wchar_t* version, const wchar_t* copyright,
                                   const wchar_t* description, const wchar_t* regKeyName, const wchar_t* extensions,
                                   const wchar_t* fsName) override
    {
        if (valid_)
            return FALSE;
        const bool loadSave = (functions & FUNCTION_LOADSAVECONFIGURATION) != 0;
        const bool panel = (functions & (FUNCTION_PANELARCHIVERVIEW | FUNCTION_PANELARCHIVEREDIT)) != 0;
        if (pluginName == nullptr || version == nullptr || copyright == nullptr || description == nullptr ||
            (loadSave && (regKeyName == nullptr || regKeyName[0] == 0)) || (panel && extensions == nullptr) ||
            ((functions & FUNCTION_FILESYSTEM) != 0 && fsName == nullptr))
        {
            error_ = true;
            return FALSE;
        }
        functions_ = functions;
        record_.functions = functions;
        record_.name = pluginName;
        record_.version = version;
        record_.copyright = copyright;
        record_.description = description;
        record_.extensions = panel ? extensions : L"";
        record_.fsNames.clear();
        if ((functions & FUNCTION_FILESYSTEM) != 0)
            record_.fsNames.push_back(fsName);
        if (!loadSave)
            record_.regKeyName.clear();
        else if (record_.regKeyName.empty())
            record_.regKeyName = regKeyName;
        valid_ = true;
        return TRUE;
    }

    BOOL WINAPI AddFSName(const wchar_t* fsName, int* newFSNameIndex) override
    {
        if (!valid_ || (functions_ & FUNCTION_FILESYSTEM) == 0 || fsName == nullptr || newFSNameIndex == nullptr)
            return FALSE;
        *newFSNameIndex = static_cast<int>(record_.fsNames.size());
        record_.fsNames.push_back(fsName);
        return TRUE;
    }

private:
    HWND parent_;
    QtPluginRecord& record_;
    CSalamanderDebugAbstract* debug_;
    CSalamanderGeneralAbstract* general_;
    CSalamanderGUIAbstract* gui_;
    CSalamanderSafeFileAbstract* safeFile_;
    DWORD loadInfo_;
    bool valid_ = false;
    bool error_ = false;
    DWORD functions_ = 0;
};

class ListedNames
{
public:
    ListedNames() = default;
    ListedNames(const ListedNames&) = delete;
    ListedNames& operator=(const ListedNames&) = delete;
    ~ListedNames()
    {
        for (void* name : names_)
            std::free(name);
    }
    void Keep(const CFileData& data, DWORD validData)
    {
        if (data.Name != nullptr)
            names_.push_back(data.Name);
        if ((validData & VALID_DATA_DOSNAME) != 0 && data.DosName != nullptr)
            names_.push_back(data.DosName);
    }

private:
    std::vector<void*> names_;
};

struct FsListing
{
    struct Record
    {
        CFileData data;
        bool dir;
    };
    std::vector<Record> records;
    CPluginDataInterfaceAbstract* data = nullptr;
    DWORD validData = 0;
    int iconsType = pitSimple;
    ListedNames names;
    CFileData* Find(const std::wstring& name, bool dir)
    {
        for (Record& r : records)
            if (r.dir == dir && name == r.data.Name)
                return &r.data;
        return nullptr;
    }
    void ReleaseRecords(CPluginDataInterfaceAbstract* owner)
    {
        if (owner != nullptr)
        {
            const bool files = owner->CallReleaseForFiles() != FALSE, dirs = owner->CallReleaseForDirs() != FALSE;
            for (Record& r : records)
                if (r.dir ? dirs : files)
                    owner->ReleasePluginData(r.data, r.dir ? TRUE : FALSE);
        }
        records.clear();
    }
};

std::uint32_t MarkOf(const CFileData& data, DWORD validData, const HostGeneral& plugin)
{
    return (validData & VALID_DATA_ICONOVERLAY) != 0 && static_cast<int>(data.IconOverlayIndex) < plugin.markCount
               ? plugin.firstMark + static_cast<std::uint32_t>(data.IconOverlayIndex)
               : 0;
}

class HostDirectory final : public CSalamanderDirectoryAbstract
{
public:
    HostDirectory(archives::ArchiveTree& tree, const HostGeneral& plugin) : plugin_(plugin), tree_(tree) {}
    void WINAPI Clear(CPluginDataInterfaceAbstract* pluginData) override
    {
        tree_ = archives::ArchiveTree();
        validData_ = DefaultValid;
        ReleaseListed(pluginData, listed);
    }

    struct Listed
    {
        std::wstring name;
        DWORD_PTR pluginData;
        bool directory;
    };
    std::vector<Listed> listed;
    static void ReleaseListed(CPluginDataInterfaceAbstract* pluginData, std::vector<Listed>& entries)
    {
        if (pluginData != nullptr)
        {
            const bool files = pluginData->CallReleaseForFiles() != FALSE, dirs = pluginData->CallReleaseForDirs() != FALSE;
            for (Listed& e : entries)
                if (e.directory ? dirs : files)
                {
                    CFileData data{};
                    data.Name = e.name.data();
                    data.NameLen = static_cast<DWORD>(e.name.size());
                    data.Ext = data.Name + data.NameLen;
                    data.PluginData = e.pluginData;
                    pluginData->ReleasePluginData(data, e.directory ? TRUE : FALSE);
                }
        }
        entries.clear();
    }
    void WINAPI SetValidData(DWORD validData) override { validData_ = validData; }
    void WINAPI SetFlags(DWORD flags) override { tree_.SetCaseSensitive((flags & SALDIRFLAG_CASESENSITIVE) != 0); }
    BOOL WINAPI AddFile(const wchar_t* path, CFileData& file, CPluginDataInterfaceAbstract*) override
    {
        const BOOL ok = file.Name != nullptr && tree_.AddFile(path != nullptr ? path : L"", Entry(file), file.PluginData) ? TRUE : FALSE;
        if (ok)
        {
            files_++;
            listed.push_back({file.Name, file.PluginData, false});
            Free(file);
        }
        return ok;
    }
    BOOL WINAPI AddDir(const wchar_t* path, CFileData& dir, CPluginDataInterfaceAbstract*) override
    {
        const BOOL ok = dir.Name != nullptr && tree_.AddDir(path != nullptr ? path : L"", Entry(dir), dir.PluginData) ? TRUE : FALSE;
        if (ok)
        {
            dirs_++;
            listed.push_back({dir.Name, dir.PluginData, true});
        }
        if (ok)
            Free(dir);
        return ok;
    }
    int WINAPI GetFilesCount() const override { return files_; }
    int WINAPI GetDirsCount() const override { return dirs_; }
    CFileData const* WINAPI GetFile(int) const override { return nullptr; }
    CFileData const* WINAPI GetDir(int) const override { return nullptr; }
    CSalamanderDirectoryAbstract const* WINAPI GetSalDir(int) const override { return nullptr; }
    void WINAPI SetApproximateCount(int, int) override {}

private:
    static constexpr DWORD DefaultValid = 0xFFFF & ~VALID_DATA_ICONOVERLAY;
    DiskListingEntry Entry(const CFileData& data) const
    {
        DiskListingEntry e;
        e.name = data.Name;
        if ((validData_ & VALID_DATA_DOSNAME) != 0 && data.DosName != nullptr)
            e.dosName = data.DosName;
        if ((validData_ & VALID_DATA_SIZE) != 0)
            e.size = data.Size.Value;
        if ((validData_ & VALID_DATA_ATTRIBUTES) != 0)
            e.attributes = data.Attr;
        if ((validData_ & (VALID_DATA_DATE | VALID_DATA_TIME)) != 0)
            e.lastWriteTime = DiskListingTicks(data.LastWrite);
        e.mark = MarkOf(data, validData_, plugin_);
        return e;
    }
    const HostGeneral& plugin_;
    void Free(const CFileData& data) { owned_.Keep(data, validData_); }
    ListedNames owned_;
    archives::ArchiveTree& tree_;
    DWORD validData_ = DefaultValid;
    int files_ = 0, dirs_ = 0;
};

class FsDirectory final : public CSalamanderDirectoryAbstract
{
public:
    FsDirectory(DiskListing& listing, const HostGeneral& plugin) : plugin_(plugin), listing_(listing) {}
    std::shared_ptr<FsListing> kept = std::make_shared<FsListing>();
    void WINAPI Clear(CPluginDataInterfaceAbstract* pluginData) override
    {
        kept->ReleaseRecords(pluginData);
        listing_.entries.clear();
        hasUpDir = false;
        validData_ = DefaultValid;
        files_ = dirs_ = 0;
    }
    void WINAPI SetValidData(DWORD validData) override { validData_ = validData; }
    void WINAPI SetFlags(DWORD) override {}
    BOOL WINAPI AddFile(const wchar_t* path, CFileData& file, CPluginDataInterfaceAbstract*) override
    {
        const bool ok = file.Name != nullptr && (path == nullptr || path[0] == 0);
        if (ok)
        {
            listing_.entries.push_back(Entry(file, false));
            files_++;
        }
        if (ok)
            Keep(file, false);
        return ok ? TRUE : FALSE;
    }
    BOOL WINAPI AddDir(const wchar_t* path, CFileData& dir, CPluginDataInterfaceAbstract*) override
    {
        const bool ok = dir.Name != nullptr && (path == nullptr || path[0] == 0);
        if (ok)
        {
            DiskListingEntry e = Entry(dir, true);
            if (e.name == L"..")
            {
                hasUpDir = true;
                upDir = e;
            }
            else
                listing_.entries.push_back(std::move(e));
            dirs_++;
        }
        if (ok)
            Keep(dir, true);
        return ok ? TRUE : FALSE;
    }
    int WINAPI GetFilesCount() const override { return files_; }
    int WINAPI GetDirsCount() const override { return dirs_; }
    CFileData const* WINAPI GetFile(int index) const override { return At(index, false); }
    CFileData const* WINAPI GetDir(int index) const override { return At(index, true); }
    CSalamanderDirectoryAbstract const* WINAPI GetSalDir(int) const override { return nullptr; }
    void WINAPI SetApproximateCount(int, int) override {}

    bool hasUpDir = false;
    DiskListingEntry upDir;
    DWORD ValidData() const { return validData_; }

private:
    static constexpr DWORD DefaultValid = 0xFFFF & ~VALID_DATA_ICONOVERLAY;
    DiskListingEntry Entry(const CFileData& data, bool dir) const
    {
        DiskListingEntry e;
        e.name = data.Name;
        if ((validData_ & VALID_DATA_DOSNAME) != 0 && data.DosName != nullptr)
            e.dosName = data.DosName;
        if (!dir && (validData_ & VALID_DATA_SIZE) != 0)
            e.size = data.Size.Value;
        if ((validData_ & VALID_DATA_ATTRIBUTES) != 0)
            e.attributes = data.Attr;
        if (dir)
            e.attributes |= FILE_ATTRIBUTE_DIRECTORY;
        if ((validData_ & (VALID_DATA_DATE | VALID_DATA_TIME)) != 0)
            e.lastWriteTime = DiskListingTicks(data.LastWrite);
        e.mark = MarkOf(data, validData_, plugin_);
        return e;
    }
    const HostGeneral& plugin_;
    void Keep(const CFileData& data, bool dir)
    {
        kept->names.Keep(data, validData_);
        FsListing::Record record{data, dir};
        CFileData& own = record.data;
        own.NameLen = static_cast<DWORD>(wcslen(own.Name));
        if ((validData_ & VALID_DATA_EXTENSION) == 0)
            own.Ext = own.Name + own.NameLen;
        if ((validData_ & VALID_DATA_DOSNAME) == 0)
            own.DosName = nullptr;
        if ((validData_ & VALID_DATA_SIZE) == 0)
            own.Size = CQuadWord(0, 0);
        if ((validData_ & VALID_DATA_ATTRIBUTES) == 0)
            own.Attr = dir ? FILE_ATTRIBUTE_DIRECTORY : 0;
        if ((validData_ & (VALID_DATA_DATE | VALID_DATA_TIME)) == 0)
            own.LastWrite = FILETIME{};
        if ((validData_ & VALID_DATA_ICONOVERLAY) == 0)
            own.IconOverlayIndex = ICONOVERLAYINDEX_NOTUSED;
        own.Selected = 0;
        kept->records.push_back(record);
    }
    const CFileData* At(int index, bool dir) const
    {
        for (const FsListing::Record& r : kept->records)
            if (r.dir == dir && index-- == 0)
                return &r.data;
        return nullptr;
    }
    DiskListing& listing_;
    DWORD validData_ = DefaultValid;
    int files_ = 0, dirs_ = 0;
};

class ArchiveSelection
{
public:
    ArchiveSelection(const archives::ArchiveNode& folder, std::vector<std::wstring> names, bool caseSensitive)
        : folder_(folder), names_(std::move(names)), caseSensitive_(caseSensitive)
    {
    }
    static const wchar_t* WINAPI Next(HWND, int enumFiles, BOOL* isDir, CQuadWord* size, const CFileData** fileData, void* param,
                                      int* errorOccured)
    {
        auto* self = static_cast<ArchiveSelection*>(param);
        if (errorOccured != nullptr)
            *errorOccured = SALENUM_SUCCESS;
        if (enumFiles == -1)
        {
            self->mode_ = -1;
            return nullptr;
        }
        if (enumFiles != self->mode_)
            self->Walk(enumFiles);
        if (self->at_ >= self->items_.size())
        {
            if (fileData != nullptr)
                *fileData = nullptr;
            return nullptr;
        }
        const size_t i = self->at_++;
        const archives::ArchiveWalkItem& item = self->items_[i];
        if (isDir != nullptr)
            *isDir = item.directory ? TRUE : FALSE;
        if (size != nullptr)
            *size = CQuadWord().SetUI64(item.directory && enumFiles != 0 ? 0 : item.node->entry.size);
        if (fileData != nullptr)
            *fileData = &self->data_[i];
        return item.name.c_str();
    }

private:
    void Walk(int mode)
    {
        mode_ = mode;
        at_ = 0;
        items_ = archives::ArchiveSelectionWalk(folder_, names_, mode, caseSensitive_);
        leaves_.clear();
        leaves_.reserve(items_.size());
        data_.assign(items_.size(), CFileData());
        for (size_t i = 0; i < items_.size(); i++)
        {
            leaves_.push_back(items_[i].node->entry.name);
            CFileData& d = data_[i];
            std::memset(&d, 0, sizeof(d));
            d.Name = &leaves_.back()[0];
            d.NameLen = static_cast<DWORD>(leaves_.back().size());
            const size_t dot = leaves_.back().rfind(L'.');
            d.Ext = d.Name + (dot != std::wstring::npos && !items_[i].directory ? dot + 1 : d.NameLen);
            d.Size = CQuadWord().SetUI64(items_[i].node->entry.size);
            d.Attr = items_[i].node->entry.attributes;
            d.LastWrite.dwLowDateTime = static_cast<DWORD>(items_[i].node->entry.lastWriteTime);
            d.LastWrite.dwHighDateTime = static_cast<DWORD>(items_[i].node->entry.lastWriteTime >> 32);
            d.IconOverlayIndex = ICONOVERLAYINDEX_NOTUSED;
            d.PluginData = static_cast<DWORD_PTR>(items_[i].node->pluginData);
        }
    }
    const archives::ArchiveNode& folder_;
    std::vector<std::wstring> names_;
    bool caseSensitive_;
    int mode_ = -2;
    size_t at_ = 0;
    std::vector<archives::ArchiveWalkItem> items_;
    std::vector<std::wstring> leaves_;
    std::vector<CFileData> data_;
};

class DiskSelection
{
public:
    DiskSelection(const std::wstring& folder, const std::vector<std::wstring>& names)
    {
        if (PathSeparator != L'\\' && folder.find(L'\\') != std::wstring::npos)
            return;
        for (const std::wstring& name : names)
            if (!Add(folder, name, {}))
                return;
        valid_ = true;
    }
    bool Valid() const { return valid_; }
    static const wchar_t* WINAPI Next(HWND, int enumFiles, const wchar_t** dosName, BOOL* isDir, CQuadWord* size, DWORD* attr,
                                      FILETIME* lastWrite, void* param, int* errorOccured)
    {
        auto* self = static_cast<DiskSelection*>(param);
        if (errorOccured != nullptr)
            *errorOccured = SALENUM_SUCCESS;
        if (enumFiles == -1)
        {
            self->at_ = 0;
            return nullptr;
        }
        while (self->at_ < self->items_.size() && enumFiles == 0 && !self->items_[self->at_].top)
            self->at_++;
        if (self->at_ >= self->items_.size())
            return nullptr;
        const Item& item = self->items_[self->at_++];
        if (dosName != nullptr)
            *dosName = nullptr;
        if (isDir != nullptr)
            *isDir = item.dir ? TRUE : FALSE;
        if (size != nullptr)
            *size = CQuadWord().SetUI64(item.dir ? 0 : item.size);
        if (attr != nullptr)
            *attr = item.attributes;
        if (lastWrite != nullptr)
            *lastWrite = item.lastWrite;
        return item.name.c_str();
    }

private:
    struct Item
    {
        std::wstring name;
        bool dir = false, top = false;
        std::uint64_t size = 0;
        DWORD attributes = 0;
        FILETIME lastWrite = {};
    };
    bool Add(const std::wstring& folder, const std::wstring& name, const std::wstring& prefix)
    {
        if (name.empty() || name == L".." || name == L"." || name.find_first_of(L"\\/*?") != std::wstring::npos)
            return false;
        WIN32_FIND_DATAW data;
        const std::wstring path = PathJoin(NativePathFlavor(), folder, name);
        HANDLE h = FindFirstFileW(path.c_str(), &data);
        if (h == INVALID_HANDLE_VALUE)
            return false;
        FindClose(h);
        Item item;
        item.name = prefix + name;
        item.top = prefix.empty();
        item.dir = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        item.size = (static_cast<std::uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
        item.attributes = data.dwFileAttributes;
        item.lastWrite = data.ftLastWriteTime;
        items_.push_back(item);
        if (!item.dir)
            return true;
        if (item.attributes & FILE_ATTRIBUTE_REPARSE_POINT)
            return false;
        h = FindFirstFileW((path + L"\\*").c_str(), &data);
        if (h == INVALID_HANDLE_VALUE)
            return GetLastError() == ERROR_FILE_NOT_FOUND;
        std::vector<std::wstring> below;
        do
            if (std::wcscmp(data.cFileName, L".") != 0 && std::wcscmp(data.cFileName, L"..") != 0)
                below.push_back(data.cFileName);
        while (FindNextFileW(h, &data));
        const DWORD error = GetLastError();
        FindClose(h);
        if (error != ERROR_NO_MORE_FILES)
            return false;
        const auto childPrefix = item.name + L"\\";
        for (const std::wstring& sub : below)
            if (!Add(path, sub, childPrefix))
                return false;
        return true;
    }
    bool valid_ = false;
    std::vector<Item> items_;
    size_t at_ = 0;
};

#ifdef _WIN32
void WINAPI HostGeneral::CallPluginOperationFromDisk(int panel, SalPluginOperationFromDisk callback, void* param)
{
    if (callback == nullptr || !Snapshot(panel))
        return;
    const QtPluginPanelState state = panels_[Slot(panel)].state;
    if (state.pluginFs || state.archiveOffset != std::wstring::npos)
        return;
    std::vector<std::wstring> names;
    for (const QtPluginPanelItem& item : state.items)
        if (item.selected)
            names.push_back(item.name);
    if (names.empty() && state.focused >= 0)
        names.push_back(state.items[static_cast<size_t>(state.focused)].name);
    DiskSelection selection(state.path, names);
    if (!names.empty() && selection.Valid())
        callback(state.path.c_str(), &DiskSelection::Next, &selection, param);
}
#endif

struct LoadedPlugin
{
    explicit LoadedPlugin(const QtPluginHostServices& services) : general(services), safeFile(general, services) {}
    std::shared_ptr<int> lifetime = std::make_shared<int>(0);
    HMODULE dll = nullptr;
    CPluginInterfaceAbstract* iface = nullptr;
    CPluginInterfaceForMenuExtAbstract* menuExt = nullptr;
    CPluginInterfaceForArchiverAbstract* archiver = nullptr;
    CPluginInterfaceForViewerAbstract* viewer = nullptr;
    CPluginInterfaceForFSAbstract* fs = nullptr;
    CPluginInterfaceForThumbLoaderAbstract* thumbLoader = nullptr;
    std::vector<CPluginFSInterfaceAbstract*> openFs;
    std::map<CPluginFSInterfaceAbstract*, std::shared_ptr<FsListing>> listings;
    HostDebug debug;
    HostGeneral general;
    HostGUI gui;
    HostSafeFile safeFile;
    std::unique_ptr<HostIconList> icons;
#ifdef _WIN32
    std::unique_ptr<QtPluginActionLink> actions;
#endif
};
}

bool FindArchiverIn(const std::vector<QtPluginRecord>& records, const std::wstring& name, size_t& plugin);

struct QtPluginHost::Impl
{
    QtPluginHostServices services;
    std::wstring directory;
    std::vector<QtPluginRecord> records;
    std::vector<std::unique_ptr<LoadedPlugin>> loaded;
    plugins::PluginLastCommand last;
    int lastPluginVer = 0;
    bool keepSorted = true;
    std::wstring removed;
    int inPlugin = 0;
    mutable std::shared_mutex thumbnailReaders;
    bool managing = false;

    QObject idleWatch;
    struct Retired
    {
        LoadedPlugin* plugin;
        std::weak_ptr<int> alive;
        std::shared_ptr<FsListing> listing;
    };
    std::vector<Retired> retired;
    void Retire(LoadedPlugin* plugin, CPluginFSInterfaceAbstract* fs)
    {
        const auto shown = plugin->listings.find(fs);
        if (shown == plugin->listings.end())
            return;
        retired.push_back({plugin, plugin->lifetime, std::move(shown->second)});
        plugin->listings.erase(shown);
    }
    void ReleaseRetired()
    {
        while (!retired.empty())
        {
            const Retired old = std::move(retired.back());
            retired.pop_back();
            CPluginDataInterfaceAbstract* data = old.listing->data;
            if (data == nullptr || old.alive.expired())
                continue;
            old.listing->ReleaseRecords(data);
            old.plugin->general.dataInterfaces.erase(data);
            old.listing->data = nullptr;
            old.plugin->iface->ReleasePluginDataInterface(data);
        }
    }
    struct Call
    {
        explicit Call(Impl& impl) : impl_(impl)
        {
            if (impl_.inPlugin++ != 0)
                return;
            PluginSettings::Now(impl_.services);
            MenuServices() = &impl_.services;
            UiThreadInPlugin() = true;
            if (impl_.services.pluginCall)
                impl_.services.pluginCall(true);
        }
        ~Call()
        {
            if (impl_.inPlugin == 1)
                impl_.ReleaseRetired();
            if (--impl_.inPlugin != 0)
                return;
            UiThreadInPlugin() = false;
            for (const auto& plugin : impl_.loaded)
                if (plugin)
                    plugin->general.PluginCallOver();
            if (impl_.services.pluginCall)
                impl_.services.pluginCall(false);
        }
        Impl& impl_;
    };

    std::wstring Text(std::uint32_t id) const { return services.text ? services.text(id) : std::wstring(); }
    void Error(const std::wstring& text) const
    {
        if (services.showError)
            services.showError(text);
    }
    HWND Parent() const { return services.parentWindow ? static_cast<HWND>(services.parentWindow()) : nullptr; }

    std::wstring FullPath(const std::wstring& dll) const
    {
        return AbsolutePluginPath(dll) ? dll : directory + PathSeparator + dll;
    }

    bool Install(const std::wstring& name, bool manifest)
    {
        if (inPlugin || name.empty() || plugins_ver::IsRetiredPluginDll(name))
            return false;
        for (const auto& record : records)
        {
            if (!QtPlatformPathsEqual(FullPath(record.dll), FullPath(name)))
                continue;
            if (!manifest)
                Error(FormatFields(Text(IDS_PLUGINEXISTS), {record.name, record.dll}));
            return false;
        }
        records.emplace_back();
        records.back().dll = name;
        const auto owner = records.back().instance;
        loaded.emplace_back();
        const bool ok = Load(records.size() - 1, false, LOADINFO_INSTALL | (manifest ? LOADINFO_NEWPLUGINSVER : 0));
        const auto item = std::find_if(records.begin(), records.end(), [&](const auto& record)
                                       { return record.instance == owner; });
        if (item == records.end())
            return false;
        if (!ok)
        {
            loaded.erase(loaded.begin() + (item - records.begin()));
            records.erase(item);
        }
        else if (!manifest)
            removed = plugins_ver::ListWithout(removed, name);
        return ok;
    }

    void AttachCatalog(HMODULE dll, const std::wstring& path) const
    {
        const size_t separator = path.find_last_of(L"\\/");
        if (separator == std::wstring::npos)
            return;
        const std::wstring langDirectory = path.substr(0, separator + 1) + L"lang" + PathSeparator;
        const std::wstring language = services.language.empty() ? std::wstring() : SalLanguageFileName(langDirectory, services.language);
        if (!language.empty() && SalAttachLanguageCatalog(dll, (langDirectory + language).c_str()))
            return;
        SalAttachLanguageCatalog(dll, (langDirectory + SalCatalogFileName(SAL_CATALOG_ENGLISH)).c_str());
    }
#ifndef _WIN32
    static bool CodeOnStack(const void* base)
    {
        static thread_local void* frames[4096];
        const int count = backtrace(frames, 4096);
        for (int i = 0; i < count; i++)
        {
            Dl_info info{};
            if (dladdr(frames[i], &info) != 0 && info.dli_fbase == base)
                return true;
        }
        return false;
    }
#endif
    static void FreePluginDll(HMODULE dll)
    {
        if (const SalLanguageServices* languages = SalGetLanguageServices())
            languages->Detach(dll);
        FreeLibrary(dll);
    }

    std::wstring UniqueKey(const QtPluginRecord& record) const
    {
        return plugins::UniqueConfigurationKey(record.regKeyName, [&](const std::wstring& key)
                                               { return std::any_of(records.begin(), records.end(), [&](const auto& other)
                                                                    { return &record != &other && _wcsicmp(key.c_str(), other.regKeyName.c_str()) == 0; }); });
    }

    RegistryResult LoadSettings(QtPluginRecord& record, LoadedPlugin& plugin, HWND parent)
    {
        CSalamanderRegistryDefaults defaults;
        if (!services.pluginStore || !(record.functions & FUNCTION_LOADSAVECONFIGURATION))
        {
            plugin.iface->LoadConfiguration(parent, nullptr, &defaults);
            return RegistryResult::Ok();
        }
        if (record.regKeyName.empty() || record.regKeyName.find(L'\\') != std::wstring::npos)
            return RegistryResult::Error(ERROR_INVALID_DATA);
        return services.pluginStore(false, [&](IRegistry& store, const std::wstring& path)
                                    {
            HKEY key = nullptr;
            const auto opened = store.OpenKeyRead(HKEY_CURRENT_USER, (path + L"\\" + record.regKeyName).c_str(), key);
            if (!opened.success && !opened.notFound() && opened.errorCode != ERROR_PATH_NOT_FOUND)
                return opened;
            HostRegistry registry(store, false);
            plugin.iface->LoadConfiguration(parent, key, &registry);
            if (key)
                store.CloseKey(key);
            return registry.Result(); });
    }

    bool Load(size_t index, bool quiet, DWORD loadInfo)
    {
        sally::diagnostics::RecordActivity(sally::diagnostics::Activity::PluginLoad, static_cast<std::uint16_t>(index));
        QtPluginRecord& record = records[index];
        if (loaded[index] != nullptr)
            return true;
        const std::wstring path = FullPath(record.dll);
        HMODULE dll = LoadLibraryExW(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (dll == nullptr)
        {
            const DWORD error = GetLastError();
            if (!quiet)
                Error(FormatFields(Text(IDS_UNABLETOLOADPLUGIN), {record.name, path, SystemErrorText(error)}));
            return false;
        }
#ifndef _WIN32
        sally::diagnostics::RefreshPosixDiagnosticModules();
#endif
        sally::diagnostics::RecordActivity(sally::diagnostics::Activity::PluginReady, static_cast<std::uint16_t>(index));
        AttachCatalog(dll, path);
        const auto entry = reinterpret_cast<FSalamanderPluginEntry>(reinterpret_cast<void*>(GetProcAddress(dll, "SalamanderPluginEntry")));
        if (entry == nullptr)
        {
            FreePluginDll(dll);
            if (!quiet)
                Error(FormatFields(Text(IDS_UNABLETOFINDPLUGINENTRY), {path}));
            return false;
        }
        const auto getReqVer = reinterpret_cast<FSalamanderPluginGetReqVer>(reinterpret_cast<void*>(GetProcAddress(dll, "SalamanderPluginGetReqVer")));
        const auto getSDKVer = reinterpret_cast<FSalamanderPluginGetSDKVer>(reinterpret_cast<void*>(GetProcAddress(dll, "SalamanderPluginGetSDKVer")));
        const int builtFor = sally::plugin_sdk::ResolveBuiltForVersion(getReqVer != nullptr ? getReqVer() : -1,
                                                                       getSDKVer != nullptr ? getSDKVer() : -1, PluginReqVer);
        if (!sally::plugin_sdk::IsLoadable(builtFor, LAST_VERSION_OF_SALAMANDER))
        {
            FreePluginDll(dll);
            if (!quiet)
                Error(record.name.empty() ? FormatFields(Text(IDS_OLDPLUGINVERSION2), {path})
                                          : FormatFields(Text(IDS_OLDPLUGINVERSION), {record.name, path}));
            return false;
        }
        auto plugin = std::make_unique<LoadedPlugin>(services);
        plugin->dll = dll;
        LoadedPlugin* self = plugin.get();
        auto at = [this, self, index]() {
            for (size_t i = 0; i < loaded.size(); i++)
                if (loaded[i].get() == self)
                    return i;
            return index;
        };
        plugin->general.setLoadOnStart = [this, at](bool start) {
            const bool old = records[at()].loadOnStart;
            records[at()].loadOnStart = start;
            return old;
        };
        plugin->general.fsNames = [this, at]() -> const std::vector<std::wstring>& { return records[at()].fsNames; };
        plugin->general.menuOwner = [this, at]() -> QtPluginRecord&
        { return records[at()]; };
        plugin->general.anyPluginFs = [this](const std::wstring& fsName) {
            for (const QtPluginRecord& r : records)
                for (const std::wstring& name : r.fsNames)
                    if (WideICmpEx(name.c_str(), static_cast<int>(name.size()), fsName.c_str(), static_cast<int>(fsName.size())) == 0)
                        return true;
            return false;
        };
        plugin->general.anyArchive = [this](const std::wstring& name) {
            size_t archiver = 0;
            return FindArchiverIn(records, name, archiver);
        };
        plugin->general.handlesArchive = [this, at](const std::wstring& name) {
            size_t archiver = 0;
            return FindArchiverIn(records, name, archiver) && archiver == at();
        };
        plugin->general.busy = [this] { return inPlugin != 0; };
        plugin->general.later = [alive = std::weak_ptr<int>(plugin->lifetime)](std::function<void()> run) {
            QMetaObject::invokeMethod(
                QCoreApplication::instance(),
                [alive, run = std::move(run)] {
                    if (!alive.expired())
                        run();
                },
                Qt::QueuedConnection);
        };
#ifdef _WIN32
        plugin->gui.services = &services;
#endif
        plugin->general.viewerMasks = [this, at] { return records[at()].viewerMasks; };
        plugin->general.rebuildMenu = [this, self, at, alive = std::weak_ptr<int>(plugin->lifetime)] {
            if (inPlugin == 0 && QGuiApplication::modalWindow() == nullptr)
                return BuildDynamicMenu(at());
            QTimer::singleShot(50, QCoreApplication::instance(), [self, alive] {
                if (!alive.expired())
                    self->general.rebuildMenu();
            });
        };
        plugin->general.fsTimer = [this, self](CPluginFSInterfaceAbstract* owner, DWORD param) {
            if (std::find(self->openFs.begin(), self->openFs.end(), owner) == self->openFs.end())
                return;
            Call call(*this);
            owner->Event(FSE_TIMER, param);
        };
        const auto listingOf = [this, self](int panel) -> FsListing* {
            auto* fs = services.panelPluginFS ? reinterpret_cast<CPluginFSInterfaceAbstract*>(services.panelPluginFS(panel)) : nullptr;
            const auto shown = self->listings.find(fs);
            return shown != self->listings.end() ? shown->second.get() : nullptr;
        };
        plugin->general.ownFsData = [listingOf](int panel) -> void* {
            const FsListing* listing = listingOf(panel);
            return listing != nullptr ? listing->data : nullptr;
        };
        plugin->general.ownRecords = [listingOf](int panel, const std::vector<QtPluginPanelItem>& items) {
            std::vector<CFileData*> records;
            FsListing* listing = listingOf(panel);
            if (listing == nullptr)
                return records;
            std::map<std::pair<bool, std::wstring>, CFileData*> byName;
            for (FsListing::Record& r : listing->records)
                byName.emplace(std::make_pair(r.dir, std::wstring(r.data.Name)), &r.data);
            for (const QtPluginPanelItem& item : items)
            {
                const auto found = byName.find({item.dir, item.name});
                if (found == byName.end())
                    return std::vector<CFileData*>();
                records.push_back(found->second);
            }
            return records;
        };
        plugin->general.postMenuCommand = [this, self, alive = std::weak_ptr<int>(plugin->lifetime)](int id, bool idle) {
            QMetaObject::invokeMethod(QCoreApplication::instance(), [this, self, alive, id, idle] { RunPosted(self, alive, id, idle); }, Qt::QueuedConnection);
        };
        HWND parent = Parent();
        Call call(*this);
        HostEntry salamander(parent, record, &plugin->debug, &plugin->general, &plugin->gui, &plugin->safeFile, loadInfo);
        const bool previousNethood = record.isNethood;
        record.isNethood = false;
        plugin->general.entering = true;
        plugin->general.installing = (loadInfo & LOADINFO_INSTALL) != 0;
        plugin->iface = entry(&salamander);
        plugin->general.entering = false;
        const DWORD functions = salamander.Functions();
        bool ok = plugin->iface != nullptr && salamander.DataValid();
        if (ok)
        {
            plugin->menuExt = plugin->iface->GetInterfaceForMenuExt();
            plugin->archiver = plugin->iface->GetInterfaceForArchiver();
            plugin->viewer = plugin->iface->GetInterfaceForViewer();
            plugin->fs = (functions & FUNCTION_FILESYSTEM) != 0 ? plugin->iface->GetInterfaceForFS() : nullptr;
            const bool archiver = (functions & (FUNCTION_PANELARCHIVERVIEW | FUNCTION_PANELARCHIVEREDIT |
                                                FUNCTION_CUSTOMARCHIVERPACK | FUNCTION_CUSTOMARCHIVERUNPACK)) == 0 ||
                                  plugin->iface->GetInterfaceForArchiver() != nullptr;
            const bool viewer = (functions & FUNCTION_VIEWER) == 0 || plugin->iface->GetInterfaceForViewer() != nullptr;
            const bool fs = (functions & FUNCTION_FILESYSTEM) == 0 || plugin->iface->GetInterfaceForFS() != nullptr;
            ok = archiver && viewer && fs;
        }
        if (!ok)
        {
            record.isNethood = previousNethood;
            if (plugin->iface != nullptr)
                plugin->iface->Release(parent, TRUE);
            FreePluginDll(dll);
            if (salamander.ShowError() && !quiet)
                Error(record.name.empty() ? FormatFields(Text(IDS_PLUGININVALID2), {path})
                                          : FormatFields(Text(IDS_PLUGININVALID), {record.name, path}));
            return false;
        }
        record.regKeyName = UniqueKey(record);
        const auto config = LoadSettings(record, *plugin, parent);
        if (!config.success)
        {
            record.isNethood = previousNethood;
            plugin->iface->Release(parent, TRUE);
            FreePluginDll(dll);
            if (!quiet)
                Error(record.name + L": " + QtPlatformErrorText(config.errorCode));
            return false;
        }
        record.hasMenuExt = plugin->menuExt != nullptr;
        const std::vector<PluginMenuItem> previousMenu = record.menu;
        record.menu.clear();
        record.pluginIconIndex = record.submenuIconIndex = -1;
        HostConnect connect(record, record.hasMenuExt && !record.Dynamic(), plugin->icons, dll);
        record.panelArchiverExts.clear();
        record.panelArchiverEditExts.clear();
        record.changeDriveTitle.clear();
        record.changeDriveIcon = -1;
        record.thumbnailMasks.clear();
        plugin->iface->Connect(parent, &connect);
        plugin->general.installing = false;
        record.iconStrip = plugin->icons ? plugin->icons->SaveStrip() : std::vector<std::uint8_t>();
        plugin->thumbLoader = plugin->iface->GetInterfaceForThumbLoader();
        record.panelArchiverConnected = true;
        record.connection = std::make_shared<const int>(0);
        record.loaded = true;
        loaded[index] = std::move(plugin);
        BuildDynamicMenu(index);
        PreserveDirtyPluginHotKeys(previousMenu, record.menu);
#ifdef _WIN32
        loaded[index]->actions = QtPluginActionLink::Connect(
            {record.dll, path, record.name}, dll,
            [this, self, alive = std::weak_ptr<int>(self->lifetime)](int id, std::function<bool()> still) {
                QMetaObject::invokeMethod(QCoreApplication::instance(),
                                          [this, self, alive, id, still = std::move(still)] { RunPosted(self, alive, id, true, still); }, Qt::QueuedConnection);
            });
#endif
        return true;
    }

    void RunPosted(LoadedPlugin* plugin, const std::weak_ptr<int>& alive, int id, bool idle, const std::function<bool()>& still = {})
    {
        if (alive.expired() || plugin->menuExt == nullptr || (still && !still()))
            return;
        if (idle && (inPlugin > 0 || QGuiApplication::modalWindow() != nullptr))
        {
            QTimer::singleShot(50, QCoreApplication::instance(), [this, plugin, alive, id, still] { RunPosted(plugin, alive, id, true, still); });
            return;
        }
        HostServicesScope menus(&services);
        Call call(*this);
        plugin->menuExt->ExecuteMenuItem(nullptr, Parent(), id, 0);
    }

    void BuildDynamicMenu(size_t index)
    {
        QtPluginRecord& record = records[index];
        LoadedPlugin* plugin = loaded[index].get();
        if (plugin == nullptr || !record.Dynamic() || plugin->menuExt == nullptr)
            return;
        Call call(*this);
        const std::vector<PluginMenuItem> previousMenu = record.menu;
        record.menu.clear();
        HostBuildMenu build(record, true);
        plugin->menuExt->BuildMenu(Parent(), &build);
        PreserveDirtyPluginHotKeys(previousMenu, record.menu);
        record.connection = std::make_shared<const int>(0);
    }

    bool Unload(size_t index, const std::function<bool(const std::wstring&)>* askForce = nullptr)
    {
        if (loaded[index] == nullptr)
            return true;
        LoadedPlugin* plugin = loaded[index].get();
#ifdef _WIN32
        if (plugin->actions && !plugin->actions->Pause() && askForce != nullptr)
        {
            plugin->actions->Resume();
            return false;
        }
#endif
        if (plugin->iface != nullptr)
        {
            Call call(*this);
            while (!plugin->openFs.empty())
            {
                CPluginFSInterfaceAbstract* fs = plugin->openFs.back();
                plugin->openFs.pop_back();
                BOOL detach = FALSE;
                fs->TryCloseOrDetach(TRUE, FALSE, detach, FSTRYCLOSE_UNLOADCLOSEFS);
                fs->ReleaseObject(Parent());
                if (plugin->fs != nullptr)
                    plugin->fs->CloseFS(fs);
                Retire(plugin, fs);
            }
            ReleaseRetired();
            if (!plugin->iface->Release(Parent(), askForce == nullptr))
            {
                if (!(*askForce)(records[index].name))
                {
#ifdef _WIN32
                    if (plugin->actions)
                        plugin->actions->Resume();
#endif
                    return false;
                }
                plugin->iface->Release(Parent(), TRUE);
            }
        }
        std::unique_ptr<LoadedPlugin> gone = std::move(loaded[index]);
        gone->lifetime.reset();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
#ifndef _WIN32
        bool running = false;
        if (void* entry = reinterpret_cast<void*>(GetProcAddress(gone->dll, "SalamanderPluginEntry")))
        {
            Dl_info info{};
            if (dladdr(entry, &info) != 0)
            {
                running = CodeOnStack(info.dli_fbase);
                if (!running)
                    pluginwindows::OwnDestroyModuleWindows(info.dli_fbase);
            }
        }
        if (!running)
#else
        if (!gone->actions || gone->actions->End())
#endif
            FreePluginDll(gone->dll);
        records[index].connection = std::make_shared<const int>(0);
        records[index].loaded = false;
        return true;
    }
};

QtPluginHost::QtPluginHost(QtPluginHostServices services) : impl_(std::make_unique<Impl>())
{
    if (auto* dispatcher = QAbstractEventDispatcher::instance(QCoreApplication::instance()->thread()))
    {
        QObject::connect(dispatcher, &QAbstractEventDispatcher::aboutToBlock, &impl_->idleWatch, [impl = impl_.get()] {
            const bool idle = impl->inPlugin == 0 && QGuiApplication::modalWindow() == nullptr;
            if (idle)
                IdleState::since = GetTickCount();
            IdleState::idle = idle;
            IdleState::waited = true;
        });
        QObject::connect(dispatcher, &QAbstractEventDispatcher::awake, &impl_->idleWatch, [] {
            if (IdleState::waited.exchange(false))
                IdleState::beforeWake = IdleState::idle.load();
            IdleState::idle = false;
        });
    }
    impl_->services = std::move(services);
}

QtPluginHost::~QtPluginHost()
{
    UnloadAll();
}

bool QtPluginHost::Available()
{
    return true;
}

void QtPluginHost::SetServices(QtPluginHostServices services)
{
    impl_->services = std::move(services);
}

void QtPluginHost::Restore(std::vector<plugins::PluginRecordValues> records, int lastPluginVer, const std::wstring& removed, bool keepSorted)
{
    impl_->records.clear();
    impl_->loaded.clear();
    for (plugins::PluginRecordValues& r : records)
    {
        if (sally::plugins_ver::IsRetiredPluginDll(r.dll))
            continue;
        QtPluginRecord record;
        static_cast<plugins::PluginRecordValues&>(record) = std::move(r);
        record.regKeyName = impl_->UniqueKey(record);
        impl_->records.push_back(std::move(record));
        impl_->loaded.emplace_back();
    }
    impl_->lastPluginVer = lastPluginVer;
    impl_->keepSorted = keepSorted;
    impl_->removed = removed;
}

std::vector<plugins::PluginRecordValues> QtPluginHost::Records() const
{
    return std::vector<plugins::PluginRecordValues>(impl_->records.begin(), impl_->records.end());
}

int QtPluginHost::LastPluginVer() const
{
    return impl_->lastPluginVer;
}

const std::wstring& QtPluginHost::RemovedPlugins() const
{
    return impl_->removed;
}

std::wstring QtPluginHost::HotKeyText(std::uint32_t hotKey)
{
    auto name = [](UINT vk) {
#ifdef _WIN32
        wchar_t buffer[64] = {};
        const int copied = GetKeyNameTextW(static_cast<LONG>(MapVirtualKeyW(vk, 0)) << 16, buffer, 64);
        return copied > 0 ? std::wstring(buffer, static_cast<size_t>(copied)) : std::wstring();
#else
        if (vk == VK_CONTROL)
            return std::wstring(L"Ctrl");
        if (vk == VK_SHIFT)
            return std::wstring(L"Shift");
        if (vk == VK_MENU)
            return std::wstring(L"Alt");
        if (vk >= VK_F1 && vk <= VK_F12)
            return L"F" + std::to_wstring(vk - VK_F1 + 1);
        if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z'))
            return std::wstring(1, static_cast<wchar_t>(vk));
        return std::wstring();
#endif
    };
    const BYTE vk = LOBYTE(LOWORD(hotKey)), mods = HIBYTE(LOWORD(hotKey));
    std::wstring text;
    if (vk == 0 && mods == 0)
        return text;
    if (mods & HOTKEYF_CONTROL)
        text += name(VK_CONTROL) + L"+";
    if (mods & HOTKEYF_SHIFT)
        text += name(VK_SHIFT) + L"+";
    if (mods & HOTKEYF_ALT)
        text += name(VK_MENU) + L"+";
    return text + name(vk);
}

void QtPluginHost::LoadOnStart()
{
    for (size_t i = 0; i < impl_->records.size(); i++)
        if (impl_->records[i].loadOnStart && !impl_->records[i].loaded)
            impl_->Load(i, true, LOADINFO_LOADONSTART);
}

void QtPluginHost::Event(int event, std::uint32_t param)
{
    for (size_t i = 0; i < impl_->loaded.size(); i++)
        if (LoadedPlugin* plugin = impl_->loaded[i].get())
        {
            Impl::Call call(*impl_);
            plugin->iface->Event(event, param);
        }
}

void QtPluginHost::ClearHistory()
{
    if (impl_->inPlugin > 0)
        return;
    for (size_t i = 0; i < impl_->records.size(); i++)
        if (impl_->Load(i, false, 0) && impl_->loaded[i])
        {
            Impl::Call call(*impl_);
            impl_->loaded[i]->iface->ClearHistory(impl_->Parent());
        }
}

bool QtPluginHost::PasswordManagerEvent(int event)
{
    bool told = true;
    for (size_t i = 0; i < impl_->records.size(); i++)
    {
        if (!impl_->records[i].usesPasswordManager)
            continue;
        if (!impl_->Load(i, false, 0) || !impl_->loaded[i])
        {
            told = false;
            continue;
        }
        Impl::Call call(*impl_);
        impl_->loaded[i]->iface->PasswordManagerEvent(impl_->Parent(), event);
    }
    return told;
}

RegistryResult QtPluginHost::SaveConfigurations(std::optional<size_t> only)
{
    if (!impl_->services.pluginStore)
        return RegistryResult::Ok();
    if (impl_->inPlugin)
        return RegistryResult::Error(ERROR_BUSY);
    if (only && *only >= impl_->records.size())
        return RegistryResult::Error(ERROR_INVALID_PARAMETER);
    std::vector<size_t> providers;
    for (size_t i = 0; i < impl_->loaded.size(); ++i)
        if ((!only || i == *only) && impl_->loaded[i] && (impl_->records[i].functions & FUNCTION_LOADSAVECONFIGURATION))
            providers.push_back(i);
    if (providers.empty())
        return RegistryResult::Ok();
    Impl::Call call(*impl_);
    return impl_->services.pluginStore(true, [&](IRegistry& store, const std::wstring& path)
                                       {
        for (const size_t index : providers)
        {
            HKEY key = nullptr;
            const auto created = store.CreateKey(HKEY_CURRENT_USER, (path + L"\\" + impl_->records[index].regKeyName).c_str(), key);
            if (!created.success)
                return created;
            HostRegistry registry(store, true);
            impl_->loaded[index]->iface->SaveConfiguration(impl_->Parent(), key, &registry);
            store.CloseKey(key);
            if (!registry.Result().success)
                return registry.Result();
        }
        return RegistryResult::Ok(); });
}

std::wstring QtPluginHost::FullPath(const std::wstring& dll) const { return impl_->FullPath(dll); }

bool QtPluginHost::ActionsBusy() const
{
#ifdef _WIN32
    for (const auto& plugin : impl_->loaded)
        if (plugin && plugin->actions && plugin->actions->Busy())
            return true;
#endif
    return false;
}

bool QtPluginHost::UnloadAllAsking(const std::function<bool(const std::wstring& name)>& askForce)
{
    if (impl_->inPlugin > 0)
        return false;
    bool all = true;
    for (size_t i = 0; i < impl_->loaded.size(); i++)
        all &= impl_->Unload(i, &askForce);
    return all;
}

bool QtPluginHost::PluginIcon(size_t plugin, int index, std::vector<std::uint32_t>& pixels) const
{
    if (plugin >= impl_->loaded.size() || index < 0)
        return false;
    QImage image;
    const auto& loaded = impl_->loaded[plugin];
    if (loaded && loaded->icons)
    {
        const auto& images = loaded->icons->images;
        if (static_cast<size_t>(index) >= images.size())
            return false;
        image = images[index].scaled(16, 16);
    }
    else
    {
        const auto& bytes = impl_->records[plugin].iconStrip;
        if (bytes.empty() || bytes.size() > static_cast<size_t>((std::numeric_limits<int>::max)()))
            return false;
        const auto strip = QImage::fromData(bytes.data(), static_cast<int>(bytes.size()), "PNG");
        if (strip.height() != 16 || index >= strip.width() / 16)
            return false;
        image = strip.copy(index * 16, 0, 16, 16);
    }
    if (image.isNull())
        return false;
    image = image.convertToFormat(QImage::Format_ARGB32);
    pixels.resize(16 * 16);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++)
            pixels[static_cast<size_t>(y) * 16 + x] = image.pixel(x, y);
    return true;
}

const std::wstring& QtPluginHost::PluginsDirectory() const { return impl_->directory; }

std::wstring QtPluginHost::ModulePath(size_t index) const
{
    return index < impl_->records.size() ? impl_->FullPath(impl_->records[index].dll) : std::wstring();
}

int QtPluginHost::AddPlugins(const std::vector<std::wstring>& files)
{
    std::wstring added;
    for (const auto& file : files)
    {
        const auto name = plugins::InstalledModuleName(impl_->directory, file, QtPlatformPathsEqual);
        if (impl_->Install(name, false))
            added = name;
    }
    if (added.empty())
        return -1;
    if (impl_->keepSorted)
        SortFrom(0);
    for (size_t i = 0; i < impl_->records.size(); ++i)
        if (impl_->records[i].dll == added)
            return static_cast<int>(i);
    return -1;
}

int QtPluginHost::InstallFromPluginsVer(const std::wstring& pluginsDirectory)
{
    const int lastPluginVer = impl_->lastPluginVer;
    std::wstring directory = pluginsDirectory;
    for (wchar_t& c : directory)
        if (c == L'/' || c == L'\\')
            c = PathSeparator;
    while (directory.size() > 1 && directory.back() == PathSeparator)
        directory.pop_back();
    impl_->directory = directory;
    QFile file(QString::fromStdWString(directory + PathSeparator + L"plugins.ver"));
    if (!file.open(QIODevice::ReadOnly))
        return lastPluginVer;
    const QList<QByteArray> rows = file.readAll().split('\n');
    bool first = true;
    std::vector<std::wstring> found;
    for (QByteArray row : rows)
    {
        row = row.trimmed();
        if (row.isEmpty())
            continue;
        const int separator = row.indexOf(':');
        const int ver = std::atoi(row.left(separator < 0 ? row.size() : separator).constData());
        const std::wstring name = separator < 0 ? std::wstring() : QString::fromUtf8(row.mid(separator + 1)).toStdWString();
        if (first)
        {
            first = false;
            if (ver <= lastPluginVer)
                return lastPluginVer;
            impl_->lastPluginVer = ver;
            continue;
        }
        if (!sally::plugins_ver::ShouldOffer(ver, lastPluginVer, name, impl_->removed))
            continue;
        const DWORD attributes = GetFileAttributesW(impl_->FullPath(name).c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
            found.push_back(name);
    }
    for (size_t i = impl_->records.size(); i-- > 0;)
        if (GetFileAttributesW(impl_->FullPath(impl_->records[i].dll).c_str()) == INVALID_FILE_ATTRIBUTES)
        {
            impl_->Unload(i);
            impl_->records.erase(impl_->records.begin() + static_cast<std::ptrdiff_t>(i));
            impl_->loaded.erase(impl_->loaded.begin() + static_cast<std::ptrdiff_t>(i));
        }
    const size_t firstNew = impl_->records.size();
    for (const std::wstring& name : found)
        impl_->Install(name, true);
    for (size_t i = 0; i < impl_->records.size(); i++)
        if (!impl_->records[i].loaded)
            impl_->Load(i, true, LOADINFO_NEWPLUGINSVER);
    SortFrom(plugins::PluginSortStart(impl_->keepSorted, firstNew));
    return impl_->lastPluginVer;
}

bool QtPluginHost::KeepSorted() const { return impl_->keepSorted; }

void QtPluginHost::ShowInBar(size_t plugin, bool visible)
{
    impl_->records.at(plugin).showInBar = visible;
}

void QtPluginHost::ShowInDrive(size_t plugin, bool visible)
{
    impl_->records.at(plugin).showInDrive = visible;
}

void QtPluginHost::SortByName()
{
    if (impl_->inPlugin || impl_->keepSorted)
        return;
    SortFrom(0);
    impl_->keepSorted = true;
}

void QtPluginHost::SortFrom(size_t firstNew)
{
    if (impl_->records.size() - firstNew > 1)
    {
        std::vector<size_t> order(impl_->records.size() - firstNew);
        for (size_t i = 0; i < order.size(); i++)
            order[i] = firstNew + i;
        std::stable_sort(order.begin(), order.end(), [this](size_t a, size_t b) {
            return std::wcscmp(impl_->records[a].name.c_str(), impl_->records[b].name.c_str()) < 0;
        });
        std::vector<QtPluginRecord> records;
        std::vector<std::unique_ptr<LoadedPlugin>> loaded;
        records.reserve(order.size());
        loaded.reserve(order.size());
        for (size_t i : order)
        {
            records.push_back(std::move(impl_->records[i]));
            loaded.push_back(std::move(impl_->loaded[i]));
        }
        for (size_t i = 0; i < order.size(); i++)
        {
            impl_->records[firstNew + i] = std::move(records[i]);
            impl_->loaded[firstNew + i] = std::move(loaded[i]);
        }
    }
}

const std::vector<QtPluginRecord>& QtPluginHost::Plugins() const
{
    return impl_->records;
}

bool QtPluginHost::PrepareMenu(size_t plugin, std::uint32_t skillLevel)
{
    if (plugin >= impl_->records.size()) return false;
    const auto& record = impl_->records[plugin];
    const bool needsPlugin = record.Dynamic() || [&] {
        for (std::size_t i = 0; i < record.menu.size(); ++i) {
            const auto& item = record.menu[i];
            if ((item.skillLevel & skillLevel) == 0) {
                if (item.type == plugins::PluginMenuItemType::StartSubmenu)
                    for (int depth = 1; depth > 0 && ++i < record.menu.size();)
                        depth += record.menu[i].type == plugins::PluginMenuItemType::StartSubmenu ? 1 :
                            record.menu[i].type == plugins::PluginMenuItemType::EndSubmenu ? -1 : 0;
                continue;
            }
            if (item.callGetState) return true;
        }
        return false;
    }();
    if (!needsPlugin) return true;
    const bool wasLoaded = impl_->loaded[plugin] != nullptr;
    if (!impl_->Load(plugin, false, 0)) return false;
    if (wasLoaded && impl_->records[plugin].Dynamic()) impl_->BuildDynamicMenu(plugin);
    return true;
}

std::uint32_t QtPluginHost::MenuItemState(size_t plugin, size_t item, std::uint32_t mask)
{
    if (plugin >= impl_->records.size() || item >= impl_->records[plugin].menu.size())
        return 0;
    const PluginMenuItem& m = impl_->records[plugin].menu[item];
    if (!m.callGetState)
        return plugins::PluginMenuItemEnabledByMasks(mask, m.stateOr, m.stateAnd) ? plugins::MenuItemStateEnabled : 0;
    LoadedPlugin* loaded = impl_->loaded[plugin].get();
    if (loaded == nullptr || loaded->menuExt == nullptr)
        return 0;
    Impl::Call call(*impl_);
    return loaded->menuExt->GetMenuItemState(m.id, mask);
}

bool QtPluginHost::Execute(size_t plugin, int id, std::uint32_t mask, bool& unselect)
{
    unselect = false;
    if (plugin >= impl_->records.size() || !impl_->Load(plugin, false, 0))
        return false;
    QtPluginRecord& record = impl_->records[plugin];
    for (const PluginMenuItem& m : record.menu)
        if (m.type == PluginMenuItemType::ItemOrSeparator && !m.name.empty() && m.id == id)
        {
            LoadedPlugin* loaded = impl_->loaded[plugin].get();
            if (loaded->menuExt != nullptr)
            {
                HostForOperations operations(impl_->services);
                HostServicesScope menus(&impl_->services);
                Impl::Call call(*impl_);
                unselect = loaded->menuExt->ExecuteMenuItem(&operations, impl_->Parent(), id, mask) != FALSE;
            }
            impl_->last.dll = record.dll;
            impl_->last.id = id;
            return true;
        }
    return false;
}

namespace
{
class HostThumbnailMaker final : public CSalamanderThumbnailMakerAbstract
{
public:
    HostThumbnailMaker(ThumbnailMakerCore& core, const std::function<bool()>& cancelled) : core_(core), cancelled_(cancelled) {}
    BOOL WINAPI SetParameters(int picWidth, int picHeight, DWORD flags) override
    {
        return core_.SetParameters(picWidth, picHeight, flags);
    }
    BOOL WINAPI ProcessBuffer(void* buffer, int rowsCount) override { return core_.ProcessBuffer(buffer, rowsCount, Cancelled()); }
    void* WINAPI GetBuffer(int rowsCount) override { return core_.GetBuffer(rowsCount); }
    void WINAPI SetError() override { core_.SetError(); }
    BOOL WINAPI GetCancelProcessing() override { return core_.GetCancelProcessing(Cancelled()); }
    bool Cancelled() const { return cancelled_ && cancelled_(); }

private:
    ThumbnailMakerCore& core_;
    const std::function<bool()>& cancelled_;
};

bool ThumbnailMasksTake(const std::wstring& masks, const std::wstring& name)
{
    MaskGroup group;
    int errorPos = 0;
    return !masks.empty() && group.Prepare(masks, false, errorPos) && group.Agree(name.c_str(), nullptr, QtPlatformMaskFolds());
}
}

bool QtPluginHost::BeginManaging()
{
    std::unique_lock lock(impl_->thumbnailReaders, std::try_to_lock);
    if (!lock || impl_->managing)
        return false;
    impl_->managing = true;
    return true;
}

void QtPluginHost::EndManaging()
{
    std::unique_lock lock(impl_->thumbnailReaders);
    impl_->managing = false;
}

bool QtPluginHost::ThumbnailLoaderTakes(const std::wstring& name) const
{
    for (size_t i = 0; i < impl_->records.size() && i < impl_->loaded.size(); i++)
        if (impl_->loaded[i] != nullptr && impl_->loaded[i]->thumbLoader != nullptr &&
            ThumbnailMasksTake(impl_->records[i].thumbnailMasks, name))
            return true;
    return false;
}

bool QtPluginHost::LoadThumbnail(const std::wstring& path, const std::wstring& name, int size, bool fast,
                                 ThumbnailMakerCore& maker, const std::function<bool()>& cancelled) const
{
    std::shared_lock lock(impl_->thumbnailReaders);
    if (impl_->managing)
        return false;
    for (size_t i = 0; i < impl_->records.size() && i < impl_->loaded.size(); i++)
    {
        const LoadedPlugin* plugin = impl_->loaded[i].get();
        if (plugin == nullptr || plugin->thumbLoader == nullptr || !ThumbnailMasksTake(impl_->records[i].thumbnailMasks, name))
            continue;
        maker.Clear(size);
        HostThumbnailMaker host(maker, cancelled);
        if (plugin->thumbLoader->LoadThumbnail(path.c_str(), size, size, &host, fast ? TRUE : FALSE))
        {
            maker.HandleIncompleteImages(host.Cancelled());
            if (maker.Ready())
            {
                maker.Transform();
                return true;
            }
            return false;
        }
    }
    maker.Clear();
    return false;
}

bool QtPluginHost::FindArchiver(const std::wstring& name, size_t& plugin) const
{
    return FindArchiverIn(impl_->records, name, plugin);
}

namespace
{
struct ViewerPlace
{
    int left = CW_USEDEFAULT, top = CW_USEDEFAULT, width = CW_USEDEFAULT, height = CW_USEDEFAULT;
    UINT show = SW_SHOWNORMAL;
};
ViewerPlace PlaceOfViewer(const QtPluginHostServices& services)
{
    ViewerPlace at;
#ifdef _WIN32
    WINDOWPLACEMENT place{};
    place.length = sizeof(place);
    const HWND main = services.parentWindow ? static_cast<HWND>(services.parentWindow()) : nullptr;
    if (main == nullptr || !GetWindowPlacement(main, &place))
        return at;
    RECT& r = place.rcNormalPosition;
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (GetMonitorInfoW(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST), &monitor))
        OffsetRect(&r, monitor.rcWork.left - monitor.rcMonitor.left, monitor.rcWork.top - monitor.rcMonitor.top);
    at = {r.left, r.top, r.right - r.left, r.bottom - r.top, place.showCmd};
    if (at.show == SW_MINIMIZE || at.show == SW_SHOWMINIMIZED || at.show == SW_SHOWMINNOACTIVE)
        at.show = SW_SHOWNORMAL;
#else
    bool maximized = false;
    const QRect main = services.mainPlacement ? services.mainPlacement(maximized) : QRect();
    if (!main.isEmpty())
        at = {main.left(), main.top(), main.width(), main.height(), static_cast<UINT>(maximized ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL)};
#endif
    return at;
}
}

bool QtPluginHost::ViewInPluginViewer(const std::wstring& path, std::optional<size_t> requested)
{
    sally::diagnostics::RecordActivity(sally::diagnostics::Activity::ViewerOpen);
    const size_t slash = path.find_last_of(L"\\/");
    const std::wstring name = slash == std::wstring::npos ? path : path.substr(slash + 1);
    for (size_t i = 0; i < impl_->records.size(); i++)
    {
        const auto& record = impl_->records[i];
        if (requested ? *requested != i : !(record.functions & plugins::FunctionViewer))
            continue;
        const bool discover = !requested && record.viewerMasks.empty();
        if (!requested && !discover && !ThumbnailMasksTake(record.viewerMasks, name))
            continue;
        if (!impl_->Load(i, discover, 0))
            continue;
        if (!requested && !ThumbnailMasksTake(impl_->records[i].viewerMasks, name))
            continue;
        LoadedPlugin* loaded = impl_->loaded[i].get();
        if (loaded == nullptr || loaded->viewer == nullptr)
            continue;
        Impl::Call call(*impl_);
        if (!requested && loaded->viewer->CanViewFile(path.c_str()) == FALSE)
            continue;
        int source = -1, place = -1;
        if (!impl_->services.viewerSource || !impl_->services.viewerSource(PANEL_SOURCE, path, source, place))
            source = place = -1;
        const ViewerPlace at = PlaceOfViewer(impl_->services);
        const BOOL topmost = PluginSettings::Now(impl_->services).alwaysOnTop ? TRUE : FALSE;
        if (loaded->viewer->ViewFile(path.c_str(), at.left, at.top, at.width, at.height, at.show, topmost, FALSE, nullptr, nullptr,
                                     nullptr, source, place) != FALSE)
            return true;
    }
    return false;
}

std::optional<std::vector<archives::ArchiveAssociationLine>>& QtArchiveAssociations()
{
    static std::optional<std::vector<archives::ArchiveAssociationLine>> lines;
    return lines;
}

std::optional<packers::PackerList>& QtCustomPackers()
{
    static std::optional<packers::PackerList> list;
    return list;
}

std::optional<packers::UnpackerList>& QtCustomUnpackers()
{
    static std::optional<packers::UnpackerList> list;
    return list;
}

namespace
{
bool ListsArchives(const QtPluginRecord& record)
{
    return (record.functions & (FUNCTION_PANELARCHIVERVIEW | FUNCTION_PANELARCHIVEREDIT)) != 0;
}
const std::wstring& ArchiverExtensions(const QtPluginRecord& record)
{
    return record.panelArchiverConnected ? record.panelArchiverExts : record.extensions;
}
const archives::ArchiveAssociationLine* ConfiguredLine(const std::wstring& name)
{
    const auto& lines = QtArchiveAssociations();
    if (!lines)
        return nullptr;
    const int found = archives::FindArchiveAssociation(*lines, name);
    return found >= 0 ? &(*lines)[static_cast<size_t>(found)] : nullptr;
}
}

std::vector<archives::ArchiveAssociationLine> QtPluginHost::ArchiveAssociations() const
{
    if (QtArchiveAssociations())
        return *QtArchiveAssociations();
    std::vector<archives::ArchiveAssociationLine> lines;
    for (size_t i = 0; i < impl_->records.size(); i++)
    {
        const QtPluginRecord& record = impl_->records[i];
        if (!ListsArchives(record) || ArchiverExtensions(record).empty())
            continue;
        archives::ArchiveAssociationLine line;
        line.ext = ArchiverExtensions(record);
        line.unpackerIndex = archives::PluginArchiverIndex(static_cast<int>(i));
        line.usePacker = (record.functions & FUNCTION_PANELARCHIVEREDIT) != 0;
        line.packerIndex = line.usePacker ? line.unpackerIndex : 0;
        lines.push_back(line);
    }
    return lines;
}

constexpr size_t FirstExternalArchiver = size_t(1) << 20;

bool FindArchiverIn(const std::vector<QtPluginRecord>& records, const std::wstring& name, size_t& plugin)
{
    if (const archives::ArchiveAssociationLine* line = ConfiguredLine(name))
    {
#ifdef _WIN32
        if (line->unpackerIndex >= 0 && line->unpackerIndex < archives::ExternalArchiverCount)
        {
            plugin = FirstExternalArchiver + static_cast<size_t>(line->unpackerIndex);
            return true;
        }
#endif
        const int index = archives::ArchiverPlugin(line->unpackerIndex);
        if (index < 0 || static_cast<size_t>(index) >= records.size() || !ListsArchives(records[static_cast<size_t>(index)]))
            return false;
        plugin = static_cast<size_t>(index);
        return true;
    }
    for (size_t i = 0; i < records.size(); i++)
    {
        const QtPluginRecord& record = records[i];
        if (!ListsArchives(record))
            continue;
        for (const std::wstring& ext : archives::ArchiveExtensionList(ArchiverExtensions(record)))
            if (archives::ArchiveExtensionMatches(name, ext))
            {
                plugin = i;
                return true;
            }
    }
    return false;
}

#ifdef _WIN32
namespace
{
external_archivers::Services ExternalServices(const QtPluginHostServices& host)
{
    external_archivers::Services services;
    services.text = [&host](std::uint32_t id) { return host.text ? host.text(id) : std::wstring(); };
    const auto box = [&host](const std::wstring& text, unsigned type) {
        return host.salMessageBox ? host.salMessageBox(host.parentWindow ? host.parentWindow() : nullptr, text,
                                                       host.text ? host.text(IDS_PACKERR_TITLE) : std::wstring(), type)
                                  : IDCANCEL;
    };
    services.error = [box](const std::wstring& text) { box(text, MB_OK | MB_ICONEXCLAMATION); };
    services.confirm = [box](const std::wstring& text) { return box(text, MB_OKCANCEL | MB_ICONQUESTION) == IDOK; };
    services.enoughSpace = [&host, box](const std::wstring& folder, std::uint64_t size) {
        return AskFreeSpace(host, folder.c_str(), size, [&box](const std::wstring& text) { return box(text, MB_YESNO | MB_ICONQUESTION) == IDYES; });
    };
    services.program = [&host](const std::wstring& variable) { return host.archiverProgram ? host.archiverProgram(variable) : std::wstring(); };
    services.move = [&host](const std::wstring& source, const std::wstring& target, const std::wstring& shown, const std::wstring& shownAs) {
        return host.moveFiles && host.moveFiles(source, target, shown, shownAs);
    };
    return services;
}

size_t PackerOfExternal(const std::wstring& file)
{
    const archives::ArchiveAssociationLine* line = ConfiguredLine(file);
    if (line == nullptr || !line->usePacker || line->packerIndex >= archives::ExternalArchiverCount)
        return static_cast<size_t>(-1);
    return line->packerIndex >= 0 ? FirstExternalArchiver + static_cast<size_t>(line->packerIndex)
                                  : static_cast<size_t>(archives::ArchiverPlugin(line->packerIndex));
}
}
#endif

bool QtPluginHost::ListArchive(size_t plugin, const std::wstring& file, archives::ArchiveTree& tree)
{
    tree = archives::ArchiveTree();
#ifdef _WIN32
    if (plugin >= FirstExternalArchiver)
    {
        Impl::Call call(*impl_);
        if (external_archivers::List(ExternalServices(impl_->services), static_cast<int>(plugin - FirstExternalArchiver), file, tree))
            return true;
        tree = archives::ArchiveTree();
        return false;
    }
#endif
    if (plugin >= impl_->records.size() || !impl_->Load(plugin, false, 0))
        return false;
    LoadedPlugin* loaded = impl_->loaded[plugin].get();
    if (loaded->archiver == nullptr)
        return false;
    HostForOperations operations(impl_->services);
    HostDirectory dir(tree, loaded->general);
    CPluginDataInterfaceAbstract* data = nullptr;
    Impl::Call call(*impl_);
    const bool ok = loaded->archiver->ListArchive(&operations, file.c_str(), &dir, data) != FALSE;
    if (!ok)
    {
        dir.listed.clear();
        tree = archives::ArchiveTree();
        return false;
    }
    if (data == nullptr)
    {
        HostDirectory::ReleaseListed(data, dir.listed);
        return true;
    }
    auto state = std::make_shared<std::vector<HostDirectory::Listed>>(std::move(dir.listed));
    std::weak_ptr<int> alive = loaded->lifetime;
    Impl* impl = impl_.get();
    tree.SetPluginState(std::shared_ptr<void>(data, [state, alive, impl, loaded](void* p)
                                              {
                            if (alive.expired())
                                return;
                            auto* pluginData = static_cast<CPluginDataInterfaceAbstract*>(p);
                            loaded->general.dataInterfaces.erase(p);
                            Impl::Call call(*impl);
                            HostDirectory::ReleaseListed(pluginData, *state);
                            loaded->iface->ReleasePluginDataInterface(pluginData); }),
                        data);
    loaded->general.dataInterfaces.insert(data);
    return true;
}

namespace
{
struct TransferVariables
{
    const CFileData* fileData = nullptr;
    int isDir = 0;
    wchar_t buffer[TRANSFER_BUFFER_MAX] = {};
    int len = 0;
    DWORD rowData = 0;
    CPluginDataInterfaceAbstract* pluginDataIface = nullptr;
    DWORD actCustomData = 0;
};
TransferVariables& Transfer()
{
    static TransferVariables transfer;
    return transfer;
}

std::wstring ColumnString(const wchar_t* text, size_t capacity)
{
    size_t n = 0;
    while (n < capacity && text[n] != L'\0')
        n++;
    return std::wstring(text, n);
}

void CopyColumnText(wchar_t* to, const wchar_t* text, size_t capacity)
{
    size_t n = 0;
    for (; text != nullptr && text[n] != L'\0' && n + 1 < capacity; n++)
        to[n] = text[n];
    to[n] = L'\0';
}

class HostView final : public CSalamanderViewAbstract
{
    static constexpr DWORD AllData = 0xFFFF;

public:
    HostView(bool detailed, const std::vector<QtPluginColumn>& columns, DWORD valid = AllData) : detailed_(detailed), valid_(valid)
    {
        for (const QtPluginColumn& c : columns)
            standard_.push_back(Make(c));
        SetViewMode(0, AllData);
    }
    DWORD WINAPI GetViewMode() override { return detailed_ ? VIEW_MODE_DETAILED : VIEW_MODE_BRIEF; }
    void WINAPI SetViewMode(DWORD, DWORD valid) override
    {
        columns_.clear();
        for (const CColumn& c : standard_)
            if (Shows(c.ID, valid & valid_))
                columns_.push_back(c);
    }
    void WINAPI GetTransferVariables(const CFileData**& transferFileData, int*& transferIsDir, wchar_t*& transferBuffer,
                                     int*& transferLen, DWORD*& transferRowData,
                                     CPluginDataInterfaceAbstract**& transferPluginDataIface,
                                     DWORD*& transferActCustomData) override
    {
        TransferVariables& t = Transfer();
        transferFileData = &t.fileData;
        transferIsDir = &t.isDir;
        transferBuffer = t.buffer;
        transferLen = &t.len;
        transferRowData = &t.rowData;
        transferPluginDataIface = &t.pluginDataIface;
        transferActCustomData = &t.actCustomData;
    }
    void WINAPI SetPluginSimpleIconCallback(FGetPluginIconIndex callback) override { iconIndex = callback; }
    FGetPluginIconIndex iconIndex = nullptr;
    int WINAPI GetColumnsCount() override { return static_cast<int>(columns_.size()); }
    const CColumn* WINAPI GetColumn(int index) override
    {
        return index >= 0 && static_cast<size_t>(index) < columns_.size() ? &columns_[static_cast<size_t>(index)] : nullptr;
    }
    BOOL WINAPI InsertColumn(int index, const CColumn* column) override
    {
        if (column == nullptr || index < Low() || static_cast<size_t>(index) > columns_.size() || column->ID != COLUMN_ID_CUSTOM)
            return FALSE;
        columns_.insert(columns_.begin() + index, *column);
        return TRUE;
    }
    BOOL WINAPI InsertStandardColumn(int index, DWORD id) override
    {
        if (index < Low() || static_cast<size_t>(index) > columns_.size() || (index != 1 && id == COLUMN_ID_EXTENSION) ||
            id == COLUMN_ID_NAME || id == COLUMN_ID_CUSTOM || id > COLUMN_ID_DESCRIPTION)
            return FALSE;
        QtPluginColumn c;
        c.standard = static_cast<int>(id) - 1;
        columns_.insert(columns_.begin() + index, Make(c));
        return TRUE;
    }
    BOOL WINAPI SetColumnName(int index, const wchar_t* name, const wchar_t* description, const wchar_t*,
                              const wchar_t*) override
    {
        if (index < 0 || static_cast<size_t>(index) >= columns_.size() || name == nullptr || *name == L'\0' ||
            description == nullptr || *description == L'\0')
            return FALSE;
        CColumn& c = columns_[static_cast<size_t>(index)];
        CopyColumnText(c.Name, name, COLUMN_NAME_MAX);
        CopyColumnText(c.Description, description, COLUMN_DESCRIPTION_MAX);
        return TRUE;
    }
    BOOL WINAPI DeleteColumn(int index) override
    {
        if (index <= 0 || static_cast<size_t>(index) >= columns_.size())
            return FALSE;
        columns_.erase(columns_.begin() + index);
        return TRUE;
    }
    BOOL WINAPI IsNameColumnExtensionMerged() override
    {
        return columns_.size() < 2 || columns_[1].ID != COLUMN_ID_EXTENSION ? TRUE : FALSE;
    }

    std::vector<QtPluginColumn> Result(const std::vector<QtPluginColumn>& given) const
    {
        std::vector<QtPluginColumn> out;
        for (const CColumn& c : columns_)
        {
            QtPluginColumn r;
            if (c.ID != COLUMN_ID_CUSTOM)
            {
                r.standard = static_cast<int>(c.ID) - 1;
                for (const QtPluginColumn& g : given)
                    if (g.standard == r.standard)
                        r = g;
            }
            else
            {
                r.name = ColumnString(c.Name, COLUMN_NAME_MAX);
                r.description = ColumnString(c.Description, COLUMN_DESCRIPTION_MAX);
                r.getText = reinterpret_cast<std::uintptr_t>(c.GetText);
            }
            r.leftAlignment = c.LeftAlignment != 0;
            r.sortable = c.SupportSorting != 0;
            r.fixedWidth = c.FixedWidth != 0;
            r.width = static_cast<int>(c.Width);
            r.customData = c.CustomData;
            out.push_back(std::move(r));
        }
        return out;
    }

private:
    int Low() const { return columns_.size() > 1 && columns_[1].ID == COLUMN_ID_EXTENSION ? 2 : 1; }
    static CColumn Make(const QtPluginColumn& c)
    {
        CColumn column{};
        CopyColumnText(column.Name, c.name.c_str(), COLUMN_NAME_MAX);
        CopyColumnText(column.Description, c.description.c_str(), COLUMN_DESCRIPTION_MAX);
        column.GetText = reinterpret_cast<FColumnGetText>(c.getText);
        column.CustomData = c.customData;
        column.ID = c.standard >= 0 ? static_cast<unsigned>(c.standard + 1) : COLUMN_ID_CUSTOM;
        const unsigned id = column.ID;
        column.LeftAlignment = c.standard >= 0 ? (id == COLUMN_ID_NAME || id == COLUMN_ID_EXTENSION || id == COLUMN_ID_DOSNAME ||
                                                  id == COLUMN_ID_TYPE || id == COLUMN_ID_DESCRIPTION)
                                               : c.leftAlignment;
        column.SupportSorting = c.standard >= 0 ? (id != COLUMN_ID_DOSNAME && id != COLUMN_ID_TYPE) : c.sortable;
        column.Width = static_cast<unsigned>(std::clamp(c.width, 0, 0xFFFF));
        column.FixedWidth = c.fixedWidth ? 1 : 0;
        return column;
    }
    static bool Shows(unsigned id, DWORD valid)
    {
        switch (id)
        {
        case COLUMN_ID_EXTENSION: return (valid & VALID_DATA_EXTENSION) != 0;
        case COLUMN_ID_DOSNAME: return (valid & VALID_DATA_DOSNAME) != 0;
        case COLUMN_ID_SIZE: return (valid & VALID_DATA_SIZE) != 0;
        case COLUMN_ID_TYPE: return (valid & VALID_DATA_TYPE) != 0;
        case COLUMN_ID_DATE: return (valid & VALID_DATA_DATE) != 0;
        case COLUMN_ID_TIME: return (valid & VALID_DATA_TIME) != 0;
        case COLUMN_ID_ATTRIBUTES: return (valid & VALID_DATA_ATTRIBUTES) != 0;
        case COLUMN_ID_DESCRIPTION: return false;
        default: return true;
        }
    }
    bool detailed_;
    DWORD valid_;
    std::vector<CColumn> standard_;
    std::vector<CColumn> columns_;
};
}

class QtPluginHost::PanelViewImpl : public QtPluginPanelView
{
public:
    PanelViewImpl(QtPluginHost::Impl* impl, std::weak_ptr<int> alive,
                  std::shared_ptr<const archives::ArchiveTree> tree, const archives::ArchiveNode& folder, std::wstring file,
                  std::wstring inner)
        : impl_(impl), alive_(std::move(alive)), tree_(std::move(tree)),
          file_(std::move(file)), inner_(std::move(inner))
    {
        for (const auto* list : {&folder.dirs, &folder.files})
            for (const auto& node : *list)
            {
                CFileData d{};
                const DiskListingEntry& e = node->entry;
                d.Name = const_cast<wchar_t*>(e.name.c_str());
                d.NameLen = static_cast<DWORD>(e.name.size());
                const size_t dot = e.name.rfind(L'.');
                d.Ext = d.Name + (dot == std::wstring::npos ? e.name.size() : dot + 1);
                d.Size.Value = e.size;
                d.Attr = e.attributes;
                d.LastWrite.dwLowDateTime = static_cast<DWORD>(e.lastWriteTime & 0xFFFFFFFFu);
                d.LastWrite.dwHighDateTime = static_cast<DWORD>(e.lastWriteTime >> 32);
                d.PluginData = static_cast<DWORD_PTR>(node->pluginData);
                rows_.push_back({node->directory, d});
            }
        upDir_.Name = const_cast<wchar_t*>(L"..");
        upDir_.NameLen = 2;
        upDir_.Ext = upDir_.Name + 2;
        upDir_.Attr = FILE_ATTRIBUTE_DIRECTORY;
    }

    std::vector<QtPluginColumn> Setup(bool leftPanel, bool detailed, const std::vector<QtPluginColumn>& columns) const override
    {
        CPluginDataInterfaceAbstract* data = Data();
        if (data == nullptr)
            return columns;
        HostView view(detailed, columns);
        const CFileData* upper = nullptr;
        CFileData upperData{};
        if (!inner_.empty())
        {
            const std::vector<std::wstring> parts = archives::ArchivePathParts(inner_);
            std::wstring parent;
            for (size_t i = 0; i + 1 < parts.size(); i++)
                parent += (i ? L"\\" : L"") + parts[i];
            if (const archives::ArchiveNode* up = tree_->Find(parent))
                for (const auto& dir : up->dirs)
                    if (archives::ArchiveNamesEqual(dir->entry.name, parts.back(), tree_->CaseSensitive()))
                    {
                        upperData.Name = const_cast<wchar_t*>(dir->entry.name.c_str());
                        upperData.NameLen = static_cast<DWORD>(dir->entry.name.size());
                        upperData.Ext = upperData.Name + upperData.NameLen;
                        upperData.Attr = dir->entry.attributes;
                        upperData.PluginData = static_cast<DWORD_PTR>(dir->pluginData);
                        upper = &upperData;
                    }
        }
        {
            Impl::Call call(*impl_);
            data->SetupView(leftPanel ? TRUE : FALSE, &view, file_.c_str(), upper);
        }
        return view.Result(columns);
    }

    std::wstring Text(const QtPluginColumn& column, const std::wstring& name, bool directory, bool upDir) const override
    {
        CPluginDataInterfaceAbstract* data = Data();
        if (data == nullptr || column.getText == 0)
            return std::wstring();
        const CFileData* row = Row(name, directory, upDir);
        if (row == nullptr)
            return std::wstring();
        TransferVariables& t = Transfer();
        t.fileData = row;
        t.isDir = upDir ? 2 : directory ? 1 : 0;
        t.rowData = 0;
        t.pluginDataIface = data;
        t.actCustomData = column.customData;
        t.len = 0;
        reinterpret_cast<FColumnGetText>(column.getText)();
        return std::wstring(t.buffer, static_cast<size_t>(std::clamp(t.len, 0, TRANSFER_BUFFER_MAX)));
    }

    void WidthChanged(bool leftPanel, const QtPluginColumn& column, int width, bool fixed) const override
    {
        CPluginDataInterfaceAbstract* data = Data();
        if (data == nullptr)
            return;
        CColumn c{};
        CopyColumnText(c.Name, column.name.c_str(), COLUMN_NAME_MAX);
        CopyColumnText(c.Description, column.description.c_str(), COLUMN_DESCRIPTION_MAX);
        c.GetText = reinterpret_cast<FColumnGetText>(column.getText);
        c.CustomData = column.customData;
        c.ID = COLUMN_ID_CUSTOM;
        c.Width = static_cast<unsigned>(std::clamp(column.width, 0, 0xFFFF));
        c.FixedWidth = column.fixedWidth ? 1 : 0;
        Impl::Call call(*impl_);
        if (fixed != column.fixedWidth)
        {
            data->ColumnFixedWidthShouldChange(leftPanel ? TRUE : FALSE, &c, fixed ? 1 : 0);
            c.FixedWidth = fixed ? 1 : 0;
        }
        if (fixed)
        {
            c.Width = static_cast<unsigned>(std::clamp(width, 0, 0xFFFF));
            data->ColumnWidthWasChanged(leftPanel ? TRUE : FALSE, &c, width);
        }
    }

    bool InfoLine(bool leftPanel, const std::wstring& name, bool directory, bool upDir, int files, int dirs, bool sizeKnown,
                  std::uint64_t size, std::wstring& text, std::vector<sally::unicode::WideTextRange>& hot) const override
    {
        hot.clear();
        CPluginDataInterfaceAbstract* data = Data();
        if (data == nullptr)
            return false;
        const bool item = upDir || !name.empty();
        const CFileData* row = item ? Row(name, directory, upDir) : nullptr;
        if (item && row == nullptr)
            return false;
        CSalamanderStringBufferOwner buffer;
        CSalamanderTextRangeBufferOwner ranges;
        CQuadWord bytes;
        bytes.SetUI64(size);
        if (!buffer.IsValid() || !ranges.IsValid() ||
            !data->GetInfoLineContent(leftPanel ? PANEL_LEFT : PANEL_RIGHT, row, item && (directory || upDir) ? TRUE : FALSE, files, dirs,
                                      sizeKnown ? TRUE : FALSE, bytes, buffer.Buffer(), ranges.Buffer()) ||
            !buffer.GetValue(text))
            return false;
        std::vector<CSalamanderTextRange> given;
        if (ranges.GetValue(given))
            for (const CSalamanderTextRange& range : given)
                if (range.Offset <= text.size() && range.Length <= text.size() - range.Offset)
                    hot.push_back({range.Offset, range.Length});
        return true;
    }

protected:
    PanelViewImpl(QtPluginHost::Impl* impl, std::weak_ptr<int> alive) : impl_(impl), alive_(std::move(alive)) {}
    virtual CPluginDataInterfaceAbstract* Data() const
    {
        if (alive_.expired())
            return nullptr;
        return static_cast<CPluginDataInterfaceAbstract*>(tree_->PluginInterface());
    }
    virtual const CFileData* Row(const std::wstring& name, bool directory, bool upDir) const
    {
        if (upDir)
            return &upDir_;
        for (const auto& row : rows_)
            if (row.first == directory && archives::ArchiveNamesEqual(row.second.Name, name, tree_->CaseSensitive()))
                return &row.second;
        return nullptr;
    }
    QtPluginHost::Impl* impl_;
    std::weak_ptr<int> alive_;

private:
    std::shared_ptr<const archives::ArchiveTree> tree_;
    std::wstring file_, inner_;
    std::vector<std::pair<bool, CFileData>> rows_;
    CFileData upDir_{};
};

class QtPluginHost::FsPanelViewImpl final : public PanelViewImpl
{
public:
    FsPanelViewImpl(QtPluginHost::Impl* impl, std::weak_ptr<int> alive, std::shared_ptr<FsListing> listing)
        : PanelViewImpl(impl, std::move(alive)), listing_(std::move(listing))
    {
    }
    std::vector<QtPluginColumn> Setup(bool leftPanel, bool detailed, const std::vector<QtPluginColumn>& columns) const override
    {
        HostView view(detailed, columns, listing_->validData);
        if (CPluginDataInterfaceAbstract* data = Data())
        {
            Impl::Call call(*impl_);
            data->SetupView(leftPanel ? TRUE : FALSE, &view, nullptr, nullptr);
        }
        iconIndex_ = view.iconIndex;
        return view.Result(columns);
    }
#ifdef _WIN32
    bool Icon(const std::wstring& name, bool directory, int size, SalIconPixels& icon) const override
    {
        CPluginDataInterfaceAbstract* data = Data();
        if (data == nullptr || iconIndex_ == nullptr || listing_->iconsType != pitFromPlugin)
            return false;
        const CFileData* row = Row(name, directory, false);
        if (row == nullptr)
            return false;
        if (!data->HasSimplePluginIcon(*const_cast<CFileData*>(row), directory ? TRUE : FALSE))
        {
            const ItemKey key{size, directory, name};
            const auto read = items_.find(key);
            if (read == items_.end())
            {
                items_.emplace(key, SalIconPixels());
                wanted_.push_back(key);
            }
            else if (read->second.IsValid())
            {
                icon = read->second;
                return true;
            }
        }
        TransferVariables& t = Transfer();
        t.fileData = row;
        t.isDir = directory ? 1 : 0;
        t.pluginDataIface = data;
        const int index = iconIndex_();
        const auto kept = icons_.find({size, index});
        if (kept != icons_.end())
        {
            icon = kept->second;
            return icon.IsValid();
        }
        if (listSize_ != size)
        {
            list_ = data->GetSimplePluginIcons(size == 48 ? SALICONSIZE_48 : size == 32 ? SALICONSIZE_32 : SALICONSIZE_16);
            listSize_ = size;
        }
        SalIconPixels read;
        if (const HICON one = list_ != nullptr ? ImageList_GetIcon(list_, index, ILD_NORMAL) : nullptr)
        {
            if (!QtReadPluginIcon(reinterpret_cast<std::uintptr_t>(one), size, read))
                read = SalIconPixels();
            DestroyIcon(one);
        }
        icon = icons_.emplace(std::make_pair(size, index), std::move(read)).first->second;
        return icon.IsValid();
    }
    bool IconsWanted() const override { return !wanted_.empty(); }
    bool LoadNextIcon() const override
    {
        if (wanted_.empty() || impl_->inPlugin != 0)
            return false;
        const ItemKey key = wanted_.front();
        wanted_.pop_front();
        CPluginDataInterfaceAbstract* data = Data();
        const CFileData* row = data != nullptr ? Row(std::get<2>(key), std::get<1>(key), false) : nullptr;
        if (row == nullptr)
            return true;
        const int size = std::get<0>(key);
        BOOL destroy = FALSE;
        const HICON own = data->GetPluginIcon(row, size == 48 ? SALICONSIZE_48 : size == 32 ? SALICONSIZE_32 : SALICONSIZE_16, destroy);
        if (own != nullptr)
        {
            SalIconPixels read;
            if (QtReadPluginIcon(reinterpret_cast<std::uintptr_t>(own), size, read))
                items_[key] = std::move(read);
            if (destroy)
                DestroyIcon(own);
        }
        return true;
    }
#endif

private:
#ifdef _WIN32
    mutable HIMAGELIST list_ = nullptr;
    mutable int listSize_ = 0;
    mutable std::map<std::pair<int, int>, SalIconPixels> icons_;
    using ItemKey = std::tuple<int, bool, std::wstring>;
    mutable std::map<ItemKey, SalIconPixels> items_;
    mutable std::deque<ItemKey> wanted_;
#endif
    mutable FGetPluginIconIndex iconIndex_ = nullptr;
    CPluginDataInterfaceAbstract* Data() const override { return alive_.expired() ? nullptr : listing_->data; }
    const CFileData* Row(const std::wstring& name, bool directory, bool upDir) const override
    {
        return listing_->Find(upDir ? std::wstring(L"..") : name, directory || upDir);
    }
    std::shared_ptr<FsListing> listing_;
};

std::shared_ptr<const QtPluginPanelView> QtPluginHost::PanelView(std::shared_ptr<const archives::ArchiveTree> tree,
                                                                 const std::wstring& file, const std::wstring& inner)
{
    if (tree == nullptr || tree->PluginInterface() == nullptr)
        return nullptr;
    void* data = tree->PluginInterface();
    for (size_t i = 0; i < impl_->loaded.size(); i++)
    {
        LoadedPlugin* loaded = impl_->loaded[i].get();
        if (loaded == nullptr || loaded->general.dataInterfaces.count(data) == 0)
            continue;
        const archives::ArchiveNode* folder = tree->Find(inner);
        if (folder == nullptr)
            return nullptr;
        return std::make_shared<PanelViewImpl>(impl_.get(), loaded->lifetime, tree, *folder, file, inner);
    }
    return nullptr;
}

bool QtPluginHost::HandlesPanelArchive(size_t plugin, const std::wstring& name) const
{
    if (const auto* line = ConfiguredLine(name))
        return archives::ArchiverPlugin(line->unpackerIndex) == static_cast<int>(plugin) ||
               (line->usePacker && archives::ArchiverPlugin(line->packerIndex) == static_cast<int>(plugin));
    size_t archiver = 0;
    return FindArchiver(name, archiver) && archiver == plugin;
}

bool QtPluginHost::ArchiverEdits(size_t plugin, const std::wstring& name) const
{
#ifdef _WIN32
    if (plugin >= FirstExternalArchiver)
    {
        const size_t packer = PackerOfExternal(name);
        if (packer == static_cast<size_t>(-1))
            return false;
        return packer >= FirstExternalArchiver ||
               (packer < impl_->records.size() && (impl_->records[packer].functions & FUNCTION_PANELARCHIVEREDIT) != 0);
    }
#endif
    if (plugin >= impl_->records.size())
        return false;
    const QtPluginRecord& record = impl_->records[plugin];
    if ((record.functions & FUNCTION_PANELARCHIVEREDIT) == 0)
        return false;
    if (const archives::ArchiveAssociationLine* line = ConfiguredLine(name))
        return line->usePacker && archives::ArchiverPlugin(line->packerIndex) == static_cast<int>(plugin);
    if (!record.panelArchiverConnected)
        return true;
    for (const std::wstring& ext : archives::ArchiveExtensionList(record.panelArchiverEditExts))
        if (archives::ArchiveExtensionMatches(name, ext))
            return true;
    return false;
}

namespace
{
const archives::ArchiveNode* FolderIn(const archives::ArchiveTree& tree, const std::wstring& root)
{
    return tree.Find(root);
}
CPluginDataInterfaceAbstract* PluginDataOf(const archives::ArchiveTree& tree)
{
    return static_cast<CPluginDataInterfaceAbstract*>(tree.PluginInterface());
}
}

bool QtPluginHost::UnpackArchive(size_t plugin, const std::wstring& file, const archives::ArchiveTree& tree, const std::wstring& root,
                                 const std::vector<std::wstring>& names, const std::wstring& targetDir)
{
    const archives::ArchiveNode* folder = FolderIn(tree, root);
#ifdef _WIN32
    if (folder != nullptr && plugin >= FirstExternalArchiver)
    {
        Impl::Call call(*impl_);
        return external_archivers::Unpack(ExternalServices(impl_->services), static_cast<int>(plugin - FirstExternalArchiver), file, *folder,
                                          tree.CaseSensitive(), root, names, targetDir);
    }
#endif
    if (folder == nullptr || plugin >= impl_->records.size() || !impl_->Load(plugin, false, 0))
        return false;
    LoadedPlugin* loaded = impl_->loaded[plugin].get();
    if (loaded->archiver == nullptr)
        return false;
    ArchiveSelection selection(*folder, names, tree.CaseSensitive());
    HostForOperations operations(impl_->services);
    Impl::Call call(*impl_);
    return loaded->archiver->UnpackArchive(&operations, file.c_str(), PluginDataOf(tree), targetDir.c_str(), root.c_str(),
                                           &ArchiveSelection::Next, &selection) != FALSE;
}

bool QtPluginHost::DeleteFromArchive(size_t plugin, const std::wstring& file, const archives::ArchiveTree& tree,
                                     const std::wstring& root, const std::vector<std::wstring>& names)
{
    const archives::ArchiveNode* folder = FolderIn(tree, root);
#ifdef _WIN32
    if (plugin >= FirstExternalArchiver)
        plugin = PackerOfExternal(file);
    if (folder != nullptr && plugin != static_cast<size_t>(-1) && plugin >= FirstExternalArchiver)
    {
        Impl::Call call(*impl_);
        return external_archivers::Delete(ExternalServices(impl_->services), static_cast<int>(plugin - FirstExternalArchiver), file, *folder,
                                          tree.CaseSensitive(), root, names);
    }
#endif
    if (folder == nullptr || plugin >= impl_->records.size() || !impl_->Load(plugin, false, 0))
        return false;
    LoadedPlugin* loaded = impl_->loaded[plugin].get();
    if (loaded->archiver == nullptr)
        return false;
    ArchiveSelection selection(*folder, names, tree.CaseSensitive());
    HostForOperations operations(impl_->services);
    Impl::Call call(*impl_);
    return loaded->archiver->DeleteFromArchive(&operations, file.c_str(), PluginDataOf(tree), root.c_str(), &ArchiveSelection::Next,
                                               &selection) != FALSE;
}

bool QtPluginHost::PackToArchive(size_t plugin, const std::wstring& file, const std::wstring& root, bool move,
                                 const std::wstring& sourceDir, const std::vector<std::wstring>& names)
{
#ifdef _WIN32
    if (plugin >= FirstExternalArchiver)
        plugin = PackerOfExternal(file);
    if (plugin != static_cast<size_t>(-1) && plugin >= FirstExternalArchiver)
    {
        Impl::Call call(*impl_);
        return external_archivers::Pack(ExternalServices(impl_->services), static_cast<int>(plugin - FirstExternalArchiver), file, root, move,
                                        sourceDir, names);
    }
#endif
    if (plugin >= impl_->records.size() || !impl_->Load(plugin, false, 0))
        return false;
    LoadedPlugin* loaded = impl_->loaded[plugin].get();
    if (loaded->archiver == nullptr)
        return false;
    DiskSelection selection(sourceDir, names);
    if (!selection.Valid())
    {
        impl_->Error(impl_->Text(IDS_ERRORBUILDINGSCRIPT));
        return false;
    }
    HostForOperations operations(impl_->services);
    Impl::Call call(*impl_);
    return loaded->archiver->PackToArchive(&operations, file.c_str(), root.c_str(), move ? TRUE : FALSE, sourceDir.c_str(),
                                           &DiskSelection::Next, &selection) != FALSE;
}

bool QtPluginHost::UnpackOneFile(size_t plugin, const std::wstring& file, const archives::ArchiveTree& tree,
                                 const std::wstring& shownName, const std::wstring& targetDir)
{
    std::wstring nameInArchive = shownName;
    if (PathSeparator != L'\\')
        std::replace(nameInArchive.begin(), nameInArchive.end(), PathSeparator, L'\\');
    const size_t slash = nameInArchive.rfind(L'\\');
    const std::wstring root = slash == std::wstring::npos ? std::wstring() : nameInArchive.substr(0, slash);
    const std::wstring leaf = slash == std::wstring::npos ? nameInArchive : nameInArchive.substr(slash + 1);
#ifdef _WIN32
    if (plugin >= FirstExternalArchiver)
    {
        Impl::Call call(*impl_);
        return external_archivers::UnpackOneFile(ExternalServices(impl_->services), static_cast<int>(plugin - FirstExternalArchiver), file,
                                                 nameInArchive, targetDir);
    }
#endif
    const archives::ArchiveNode* folder = FolderIn(tree, root);
    if (folder == nullptr || plugin >= impl_->records.size() || !impl_->Load(plugin, false, 0))
        return false;
    LoadedPlugin* loaded = impl_->loaded[plugin].get();
    if (loaded->archiver == nullptr)
        return false;
    ArchiveSelection selection(*folder, {leaf}, tree.CaseSensitive());
    const CFileData* data = nullptr;
    BOOL isDir = FALSE;
    if (ArchiveSelection::Next(nullptr, 0, &isDir, nullptr, &data, &selection, nullptr) == nullptr || isDir)
        return false;
    HostForOperations operations(impl_->services);
    Impl::Call call(*impl_);
    BOOL renamingNotSupported = FALSE;
    return loaded->archiver->UnpackOneFile(&operations, file.c_str(), PluginDataOf(tree), nameInArchive.c_str(), data, targetDir.c_str(), nullptr,
                                           &renamingNotSupported) != FALSE;
}

namespace
{
int NativePackerRank(const std::wstring& dll)
{
    const std::wstring folder = dll.substr(0, dll.find_first_of(L"/\\"));
    if (_wcsicmp(folder.c_str(), L"zip") == 0)
        return 0;
    if (_wcsicmp(folder.c_str(), L"pak") == 0)
        return 1;
    return 2;
}
template <class Entry>
void SortAsNativePackers(std::vector<Entry>& entries, const std::vector<QtPluginRecord>& records)
{
    std::stable_sort(entries.begin(), entries.end(), [&records](const Entry& a, const Entry& b) {
        return NativePackerRank(records[a.plugin].dll) < NativePackerRank(records[b.plugin].dll);
    });
}
}

std::vector<QtPluginHost::Packer> QtPluginHost::Packers() const
{
    std::vector<Packer> packers;
    for (size_t i = 0; i < impl_->records.size(); i++)
        if (!impl_->records[i].customPackerTitle.empty() && (impl_->records[i].functions & FUNCTION_CUSTOMARCHIVERPACK) != 0)
            packers.push_back({i, impl_->records[i].customPackerTitle, impl_->records[i].customPackerExt});
    SortAsNativePackers(packers, impl_->records);
    return packers;
}

std::vector<QtPluginHost::Packer> QtPluginHost::Unpackers() const
{
    std::vector<Packer> unpackers;
    for (size_t i = 0; i < impl_->records.size(); i++)
        if (!impl_->records[i].customUnpackerTitle.empty() && (impl_->records[i].functions & FUNCTION_CUSTOMARCHIVERUNPACK) != 0)
            unpackers.push_back({i, impl_->records[i].customUnpackerTitle, impl_->records[i].customUnpackerMasks});
    SortAsNativePackers(unpackers, impl_->records);
    return unpackers;
}

namespace
{
class HostVolumes final : public CDynamicString
{
public:
    explicit HostVolumes(std::vector<std::wstring>& names) : names_(names) {}
    BOOL WINAPI Add(const wchar_t* str, int len) override
    {
        if (str == nullptr)
            return FALSE;
        const size_t length = len < 0 ? wcslen(str) : static_cast<size_t>(len);
        std::wstring text(str, length);
        size_t from = 0;
        while (from <= text.size())
        {
            const size_t end = text.find(L'\0', from);
            const std::wstring name = text.substr(from, end == std::wstring::npos ? std::wstring::npos : end - from);
            if (!name.empty())
                names_.push_back(name);
            if (end == std::wstring::npos)
                break;
            from = end + 1;
        }
        return TRUE;
    }

private:
    std::vector<std::wstring>& names_;
};
}

#ifdef _WIN32
bool QtPluginHost::PackWithProgram(const std::wstring& program, const std::wstring& arguments, bool ansiList, const std::wstring& file,
                                   const std::wstring& sourceDir, const std::vector<std::wstring>& names)
{
    Impl::Call call(*impl_);
    return external_archivers::PackCustom(ExternalServices(impl_->services), {program, arguments, ansiList}, file, sourceDir, names);
}

bool QtPluginHost::UnpackWithProgram(const std::wstring& program, const std::wstring& arguments, bool ansiList, const std::wstring& file,
                                     const std::wstring& masks, const std::wstring& targetDir)
{
    Impl::Call call(*impl_);
    return external_archivers::UnpackCustom(ExternalServices(impl_->services), {program, arguments, ansiList}, file, masks, targetDir);
}
#endif

bool QtPluginHost::UnpackWholeArchive(size_t plugin, const std::wstring& file, const std::wstring& mask, const std::wstring& targetDir,
                                      bool deleteArchive, std::vector<std::wstring>& volumes)
{
    volumes.clear();
    if (plugin >= impl_->records.size() || !impl_->Load(plugin, false, 0))
        return false;
    LoadedPlugin* loaded = impl_->loaded[plugin].get();
    if (loaded->archiver == nullptr)
        return false;
    HostForOperations operations(impl_->services);
    HostVolumes names(volumes);
    Impl::Call call(*impl_);
    return loaded->archiver->UnpackWholeArchive(&operations, file.c_str(), mask.c_str(), targetDir.c_str(), deleteArchive ? TRUE : FALSE,
                                                deleteArchive ? &names : nullptr) != FALSE;
}

const plugins::PluginLastCommand& QtPluginHost::LastCommand() const
{
    return impl_->last;
}

bool QtPluginHost::FindLastCommand(size_t& plugin, size_t& item)
{
    if (impl_->last.dll.empty())
        return false;
    for (size_t i = 0; i < impl_->records.size(); i++)
    {
        QtPluginRecord& record = impl_->records[i];
        if (_wcsicmp(record.dll.c_str(), impl_->last.dll.c_str()) != 0)
            continue;
        if (record.loaded)
            for (size_t j = 0; j < record.menu.size(); j++)
                if (record.menu[j].type == PluginMenuItemType::ItemOrSeparator && record.menu[j].id == impl_->last.id)
                {
                    plugin = i;
                    item = j;
                    return true;
                }
        break;
    }
    impl_->last.dll.clear();
    return false;
}

bool QtPluginHost::InPlugin() const
{
    return impl_->inPlugin > 0;
}

void QtPluginHost::UnloadAll()
{
    if (impl_->inPlugin > 0)
        return;
    for (size_t i = 0; i < impl_->loaded.size(); i++)
        impl_->Unload(i);
}

namespace
{
LoadedPlugin* OwnerOf(const std::vector<std::unique_ptr<LoadedPlugin>>& loaded, QtPluginHost::FsHandle fs, size_t* index = nullptr)
{
    for (size_t i = 0; i < loaded.size(); i++)
        if (loaded[i] != nullptr)
            for (CPluginFSInterfaceAbstract* open : loaded[i]->openFs)
                if (reinterpret_cast<QtPluginHost::FsHandle>(open) == fs)
                {
                    if (index != nullptr)
                        *index = i;
                    return loaded[i].get();
                }
    return nullptr;
}

CPluginFSInterfaceAbstract* FsOf(QtPluginHost::FsHandle fs)
{
    return reinterpret_cast<CPluginFSInterfaceAbstract*>(fs);
}

struct FsFileData
{
    explicit FsFileData(const DiskListingEntry& e)
    {
        std::memset(&data, 0, sizeof(data));
        const size_t length = e.name.size();
        data.Name = static_cast<wchar_t*>(std::malloc((length + 1) * sizeof(wchar_t)));
        if (data.Name != nullptr)
            std::memcpy(data.Name, e.name.c_str(), (length + 1) * sizeof(wchar_t));
        data.NameLen = static_cast<DWORD>(length);
        wchar_t* dot = data.Name != nullptr ? std::wcsrchr(data.Name, L'.') : nullptr;
        data.Ext = data.Name == nullptr ? nullptr : (dot != nullptr && (e.attributes & FILE_ATTRIBUTE_DIRECTORY) == 0 ? dot + 1 : data.Name + length);
        data.Size.Value = e.size;
        data.Attr = e.attributes;
        data.LastWrite.dwLowDateTime = static_cast<DWORD>(e.lastWriteTime);
        data.LastWrite.dwHighDateTime = static_cast<DWORD>(e.lastWriteTime >> 32);
        data.IconOverlayIndex = ICONOVERLAYINDEX_NOTUSED;
    }
    ~FsFileData() { std::free(data.Name); }
    FsFileData(const FsFileData&) = delete;
    FsFileData& operator=(const FsFileData&) = delete;
    CFileData data;
};
}

bool QtPluginHost::FindFsName(const std::wstring& fsName, size_t& plugin, int& fsNameIndex) const
{
    for (size_t i = 0; i < impl_->records.size(); i++)
        for (size_t n = 0; n < impl_->records[i].fsNames.size(); n++)
            if (archives::ArchiveNamesEqual(impl_->records[i].fsNames[n], fsName, false))
            {
                plugin = i;
                fsNameIndex = static_cast<int>(n);
                return true;
            }
    return false;
}

void QtPluginHost::ExecuteChangeDriveItem(size_t plugin, int panel)
{
    if (plugin >= impl_->records.size() || !impl_->Load(plugin, false, 0))
        return;
    LoadedPlugin* loaded = impl_->loaded[plugin].get();
    if (loaded->fs == nullptr || impl_->records[plugin].changeDriveTitle.empty() || !impl_->records[plugin].showInDrive)
        return;
    Impl::Call call(*impl_);
    loaded->fs->ExecuteChangeDriveMenuItem(panel);
}

void QtPluginHost::ChangeDriveItemMenu(size_t plugin, int sdkPanel, int x, int y, FsHandle fs, const std::wstring& fsName, int fsNameIndex,
                                       bool detached)
{
    if (plugin >= impl_->records.size() || !impl_->Load(plugin, false, 0))
        return;
    LoadedPlugin* loaded = impl_->loaded[plugin].get();
    if (loaded->fs == nullptr || (fs != 0 && OwnerOf(impl_->loaded, fs) != loaded))
        return;
    Impl::Call call(*impl_);
    BOOL refreshMenu = FALSE, closeMenu = FALSE;
    int command = 0;
    void* parameter = nullptr;
    if (loaded->fs->ChangeDriveMenuItemContextMenu(impl_->Parent(), sdkPanel, x, y, fs != 0 ? FsOf(fs) : nullptr,
                                                   fs != 0 ? fsName.c_str() : nullptr, fs != 0 ? fsNameIndex : -1, detached ? TRUE : FALSE, refreshMenu,
                                                   closeMenu, command, parameter) &&
        closeMenu && command != 0)
        loaded->fs->ExecuteChangeDrivePostCommand(sdkPanel, command, parameter);
}

QtPluginHost::FsHandle QtPluginHost::OpenFs(size_t plugin, const std::wstring& fsName, int& fsNameIndex)
{
    if (plugin >= impl_->records.size())
        return 0;
    const auto owner = impl_->records[plugin].instance;
    if (!impl_->Load(plugin, false, 0) || !FindFsName(fsName, plugin, fsNameIndex) || impl_->records[plugin].instance != owner)
        return 0;
    LoadedPlugin* loaded = impl_->loaded[plugin].get();
    if (loaded->fs == nullptr)
        return 0;
    Impl::Call call(*impl_);
    CPluginFSInterfaceAbstract* fs = loaded->fs->OpenFS(fsName.c_str(), fsNameIndex);
    if (fs == nullptr)
        return 0;
    loaded->openFs.push_back(fs);
    return reinterpret_cast<FsHandle>(fs);
}

void QtPluginHost::FsClose(FsHandle fs)
{
    LoadedPlugin* loaded = OwnerOf(impl_->loaded, fs);
    if (loaded == nullptr)
        return;
    Impl::Call call(*impl_);
#ifdef _WIN32
    loaded->general.KillPluginFSTimer(FsOf(fs), TRUE, 0);
#endif
    for (size_t i = 0; i < loaded->openFs.size(); i++)
        if (reinterpret_cast<FsHandle>(loaded->openFs[i]) == fs)
        {
            loaded->openFs.erase(loaded->openFs.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    impl_->Retire(loaded, FsOf(fs));
    FsOf(fs)->ReleaseObject(impl_->Parent());
    loaded->fs->CloseFS(FsOf(fs));
}

bool QtPluginHost::FsTryClose(FsHandle fs, bool force, int reason, bool* keep)
{
    if (keep != nullptr)
        *keep = false;
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return true;
    Impl::Call call(*impl_);
    BOOL detach = FALSE;
    const bool agreed = FsOf(fs)->TryCloseOrDetach(force ? TRUE : FALSE, keep != nullptr ? TRUE : FALSE, detach, reason) != FALSE || force;
    if (keep != nullptr)
        *keep = agreed && detach != FALSE;
    return agreed;
}

bool QtPluginHost::FsIsOurPath(FsHandle fs, int currentIndex, int fsNameIndex, const std::wstring& userPart)
{
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return false;
    Impl::Call call(*impl_);
    return FsOf(fs)->IsOurPath(currentIndex, fsNameIndex, userPart.c_str()) != FALSE;
}

bool QtPluginHost::FsIsCurrentPath(FsHandle fs, int currentIndex, int fsNameIndex, const std::wstring& userPart)
{
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return false;
    Impl::Call call(*impl_);
    return FsOf(fs)->IsCurrentPath(currentIndex, fsNameIndex, userPart.c_str()) != FALSE;
}

bool QtPluginHost::FsChangePath(FsHandle fs, int currentIndex, std::wstring& fsName, int fsNameIndex, const std::wstring& userPart,
                                int mode, bool forceRefresh, bool& cut, std::wstring& cutFile)
{
    cut = false;
    cutFile.clear();
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return false;
    Impl::Call call(*impl_);
    CSalamanderStringBufferOwner name(fsName);
    CSalamanderStringBufferOwner file(L"");
    BOOL wasCut = FALSE;
    if (!name.IsValid() || !file.IsValid())
        return false;
    const bool ok = FsOf(fs)->ChangePath(currentIndex, name.Buffer(), fsNameIndex, userPart.c_str(),
                                         mode == 3 ? file.Buffer() : nullptr, &wasCut, forceRefresh ? TRUE : FALSE, mode) != FALSE;
    std::wstring value;
    if (name.GetValue(value) && !value.empty())
        fsName = value;
    if (mode == 3)
        file.GetValue(cutFile);
    cut = wasCut != FALSE;
    return ok;
}

bool QtPluginHost::FsList(FsHandle fs, bool forceRefresh, DiskListing& listing, bool& hasUpDir, DiskListingEntry& upDir)
{
    listing = DiskListing();
    hasUpDir = false;
    size_t index = 0;
    LoadedPlugin* loaded = OwnerOf(impl_->loaded, fs, &index);
    if (loaded == nullptr)
        return false;
    Impl::Call call(*impl_);
    FsDirectory dir(listing, loaded->general);
    CPluginDataInterfaceAbstract* data = nullptr;
    int iconsType = pitSimple;
    const bool ok = FsOf(fs)->ListCurrentPath(&dir, data, iconsType, forceRefresh ? TRUE : FALSE) != FALSE;
    if (!ok)
    {
        listing = DiskListing();
        return false;
    }
    dir.kept->validData = dir.ValidData();
    dir.kept->iconsType = iconsType;
    impl_->Retire(loaded, FsOf(fs));
    dir.kept->data = data;
    loaded->listings[FsOf(fs)] = dir.kept;
    if (data != nullptr)
        loaded->general.dataInterfaces.insert(data);
#ifdef _WIN32
    const DWORD valid = dir.ValidData();
    const bool ownSize = (valid & VALID_DATA_SIZE) == 0 && (valid & VALID_DATA_PL_SIZE) != 0;
    const bool ownTime = (valid & (VALID_DATA_DATE | VALID_DATA_TIME)) == 0 && (valid & VALID_DATA_PL_DATE) != 0;
    size_t at = 0;
    for (const FsListing::Record& record : dir.kept->records)
    {
        if (data == nullptr || (!ownSize && !ownTime))
            break;
        if (record.dir && wcscmp(record.data.Name, L"..") == 0)
            continue;
        if (at >= listing.entries.size())
            break;
        DiskListingEntry& entry = listing.entries[at++];
        CQuadWord size(0, 0);
        if (ownSize && !record.dir && data->GetByteSize(&record.data, FALSE, &size))
            entry.size = size.Value;
        SYSTEMTIME local{};
        if (ownTime && data->GetLastWriteDate(&record.data, record.dir ? TRUE : FALSE, &local))
        {
            if ((valid & VALID_DATA_PL_TIME) != 0)
                data->GetLastWriteTime(&record.data, record.dir ? TRUE : FALSE, &local);
            FILETIME written{}, utc{};
            if (SystemTimeToFileTime(&local, &written) && LocalFileTimeToFileTime(&written, &utc))
                entry.lastWriteTime = DiskListingTicks(utc);
        }
    }
#endif
    listing.status = DiskListingStatus::Complete;
    hasUpDir = dir.hasUpDir;
    upDir = dir.upDir;
    return true;
}

bool QtPluginHost::FsDelete(FsHandle fs, const std::wstring& fsName, int sdkPanel, int mode, int files, int dirs,
                            bool& cancelOrError)
{
    cancelOrError = false;
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return false;
    Impl::Call call(*impl_);
    HWND parent = impl_->services.parentWindow ? reinterpret_cast<HWND>(impl_->services.parentWindow()) : nullptr;
    BOOL cancel = FALSE;
    const bool ok = FsOf(fs)->Delete(fsName.c_str(), mode, parent, sdkPanel, files, dirs, cancel) != FALSE;
    cancelOrError = cancel != FALSE;
    return ok;
}

bool QtPluginHost::FsQuickRename(FsHandle fs, const std::wstring& fsName, int mode, const std::wstring& name, bool isDir,
                                 std::wstring& newName, bool& cancel)
{
    cancel = false;
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return false;
    Impl::Call call(*impl_);
    std::wstring stored = name;
    CFileData file{};
    file.Name = stored.data();
    file.NameLen = static_cast<int>(stored.size());
    const size_t dot = stored.find_last_of(L'.');
    file.Ext = dot == std::wstring::npos || isDir ? file.Name + file.NameLen : file.Name + dot + 1;
    file.Attr = isDir ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
    CSalamanderStringBufferOwner typed(newName);
    if (!typed.IsValid())
        return false;
    HWND parent = impl_->services.parentWindow ? reinterpret_cast<HWND>(impl_->services.parentWindow()) : nullptr;
    BOOL wasCancel = FALSE;
    LoadedPlugin* loaded = OwnerOf(impl_->loaded, fs);
    const auto shown = loaded->listings.find(FsOf(fs));
    const std::shared_ptr<FsListing> listing = shown != loaded->listings.end() ? shown->second : nullptr;
    CFileData* own = listing ? listing->Find(name, isDir) : nullptr;
    const bool ok = FsOf(fs)->QuickRename(fsName.c_str(), mode, parent, own != nullptr ? *own : file, isDir ? TRUE : FALSE, typed.Buffer(),
                                          wasCancel) != FALSE;
    cancel = wasCancel != FALSE;
    std::wstring value;
    if (typed.GetValue(value))
        newName = value;
    return ok;
}

bool QtPluginHost::FsCreateDir(FsHandle fs, const std::wstring& fsName, int mode, std::wstring& newName, bool& cancel)
{
    cancel = false;
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return false;
    Impl::Call call(*impl_);
    CSalamanderStringBufferOwner typed(newName);
    if (!typed.IsValid())
        return false;
    HWND parent = impl_->services.parentWindow ? reinterpret_cast<HWND>(impl_->services.parentWindow()) : nullptr;
    BOOL wasCancel = FALSE;
    const bool ok = FsOf(fs)->CreateDir(fsName.c_str(), mode, parent, typed.Buffer(), wasCancel) != FALSE;
    cancel = wasCancel != FALSE;
    std::wstring value;
    if (typed.GetValue(value))
        newName = value;
    return ok;
}

bool QtPluginHost::FsChangeAttributes(FsHandle fs, const std::wstring& fsName, int sdkPanel, int files, int dirs)
{
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return false;
    Impl::Call call(*impl_);
    HWND parent = impl_->services.parentWindow ? reinterpret_cast<HWND>(impl_->services.parentWindow()) : nullptr;
    return FsOf(fs)->ChangeAttributes(fsName.c_str(), parent, sdkPanel, files, dirs) != FALSE;
}

bool QtPluginHost::FsCopyOrMoveFromFs(FsHandle fs, bool copy, int mode, const std::wstring& fsName, int sdkPanel,
                                      int files, int dirs, std::wstring& targetPath, bool& operationMask,
                                      bool& cancelOrHandlePath)
{
    cancelOrHandlePath = false;
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return false;
    Impl::Call call(*impl_);
    CSalamanderStringBufferOwner target(targetPath);
    if (!target.IsValid())
        return false;
    HWND parent = impl_->services.parentWindow ? reinterpret_cast<HWND>(impl_->services.parentWindow()) : nullptr;
    BOOL opMask = operationMask ? TRUE : FALSE;
    BOOL cancelOrHandle = FALSE;
    const bool ok = FsOf(fs)->CopyOrMoveFromFS(copy ? TRUE : FALSE, mode, fsName.c_str(), parent, sdkPanel, files, dirs,
                                               target.Buffer(), opMask, cancelOrHandle, nullptr) != FALSE;
    operationMask = opMask != FALSE;
    cancelOrHandlePath = cancelOrHandle != FALSE;
    std::wstring value;
    if (target.GetValue(value))
        targetPath = value;
    return ok;
}

bool QtPluginHost::FsConvertUserPath(FsHandle fs, const std::wstring& name, int nameIndex, std::wstring& part, bool toInternal)
{
    auto* owner = OwnerOf(impl_->loaded, fs);
    if (!owner || !owner->fs)
        return false;
    Impl::Call call(*impl_);
    CSalamanderStringBufferOwner value(part);
    return value.IsValid() && (toInternal ? owner->fs->ConvertPathToInternal(name.c_str(), nameIndex, value.Buffer())
                                          : owner->fs->ConvertPathToExternal(name.c_str(), nameIndex, value.Buffer())) &&
           value.GetValue(part);
}

bool QtPluginHost::FsCopyOrMoveFromDiskToFs(FsHandle fs, bool copy, int mode, const std::wstring& fsName,
                                            const std::wstring& sourcePath, const std::vector<std::wstring>& names,
                                            int files, int dirs, std::wstring& targetPath, bool& invalidPathOrCancel)
{
    invalidPathOrCancel = false;
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return false;
    Impl::Call call(*impl_);
    if (!(FsOf(fs)->GetSupportedServices() & (copy ? FS_SERVICE_COPYFROMDISKTOFS : FS_SERVICE_MOVEFROMDISKTOFS)))
        return false;
    CSalamanderStringBufferOwner target(targetPath);
    if (!target.IsValid())
        return false;
    DiskSelection selection(sourcePath, names);
    if (!selection.Valid())
    {
        invalidPathOrCancel = true;
        impl_->Error(impl_->Text(IDS_ERRORBUILDINGSCRIPT));
        return false;
    }
    HWND parent = impl_->services.parentWindow ? reinterpret_cast<HWND>(impl_->services.parentWindow()) : nullptr;
    BOOL invalidOrCancel = FALSE;
    const bool ok = FsOf(fs)->CopyOrMoveFromDiskToFS(copy ? TRUE : FALSE, mode, fsName.c_str(), parent,
                                                     mode == 1 ? nullptr : sourcePath.c_str(), mode == 1 ? nullptr : &DiskSelection::Next,
                                                     mode == 1 ? nullptr : &selection, files, dirs, target.Buffer(),
                                                     mode == 1 ? nullptr : &invalidOrCancel) != FALSE;
    invalidPathOrCancel = invalidOrCancel != FALSE;
    std::wstring value;
    if (target.GetValue(value))
        targetPath = value;
    return ok;
}

bool QtPluginHost::FsExecuteCommandLine(FsHandle fs, std::wstring& command, int& selFrom, int& selTo)
{
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return false;
    Impl::Call call(*impl_);
    CSalamanderStringBufferOwner cmd(command);
    if (!cmd.IsValid())
        return false;
    HWND parent = impl_->services.parentWindow ? reinterpret_cast<HWND>(impl_->services.parentWindow()) : nullptr;
    const bool ok = FsOf(fs)->ExecuteCommandLine(parent, cmd.Buffer(), selFrom, selTo) != FALSE;
    std::wstring value;
    if (cmd.GetValue(value))
        command = value;
    return ok;
}

bool QtPluginHost::FsGetFreeSpace(FsHandle fs, std::uint64_t& freeSpace)
{
    freeSpace = static_cast<std::uint64_t>(-1);
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return false;
    Impl::Call call(*impl_);
    CQuadWord q(static_cast<DWORD>(-1), static_cast<DWORD>(-1));
    FsOf(fs)->GetFSFreeSpace(&q);
    freeSpace = q.Value;
    return freeSpace != static_cast<std::uint64_t>(-1);
}

bool QtPluginHost::FsGetFullPath(FsHandle fs, const std::wstring& fsName, std::wstring& path, bool& success)
{
    success = false;
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return false;
    Impl::Call call(*impl_);
    CSalamanderStringBufferOwner buf(path);
    if (!buf.IsValid())
        return false;
    HWND parent = impl_->services.parentWindow ? reinterpret_cast<HWND>(impl_->services.parentWindow()) : nullptr;
    BOOL ok = FALSE;
    const bool handled = FsOf(fs)->GetFullFSPath(parent, fsName.c_str(), buf.Buffer(), ok) != FALSE;
    success = ok != FALSE;
    std::wstring value;
    if (buf.GetValue(value))
        path = value;
    return handled;
}

std::shared_ptr<const QtPluginPanelView> QtPluginHost::FsPanelView(FsHandle fs)
{
    LoadedPlugin* loaded = OwnerOf(impl_->loaded, fs);
    if (loaded == nullptr)
        return nullptr;
    const auto listed = loaded->listings.find(FsOf(fs));
    if (listed == loaded->listings.end())
        return nullptr;
    return std::make_shared<FsPanelViewImpl>(impl_.get(), loaded->lifetime, listed->second);
}

void QtPluginHost::FsContextMenu(FsHandle fs, const std::wstring& fsName, int x, int y, int type, int sdkPanel, int files, int dirs)
{
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return;
    Impl::Call call(*impl_);
#ifdef _WIN32
    class MenuMessages final : public QAbstractNativeEventFilter
    {
    public:
        explicit MenuMessages(CPluginFSInterfaceAbstract* owner) : owner_(owner) { QCoreApplication::instance()->installNativeEventFilter(this); }
        ~MenuMessages() override { QCoreApplication::instance()->removeNativeEventFilter(this); }
        bool nativeEventFilter(const QByteArray&, void* message, qintptr* result) override
        {
            const MSG* msg = static_cast<const MSG*>(message);
            if (msg == nullptr || (msg->message != WM_INITMENUPOPUP && msg->message != WM_DRAWITEM && msg->message != WM_MEASUREITEM &&
                                   msg->message != WM_MENUCHAR))
                return false;
            LRESULT answer = 0;
            if (!owner_->HandleMenuMsg(msg->message, msg->wParam, msg->lParam, &answer))
                return false;
            if (result != nullptr)
                *result = static_cast<qintptr>(answer);
            return true;
        }

    private:
        CPluginFSInterfaceAbstract* owner_;
    } messages(FsOf(fs));
#endif
    FsOf(fs)->ContextMenu(fsName.c_str(), impl_->Parent(), x, y, type, sdkPanel, files, dirs);
}

std::vector<int> QtPluginHost::FsPathParts(FsHandle fs, const std::wstring& text, int pathLength)
{
    std::vector<int> parts;
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return parts;
    Impl::Call call(*impl_);
    int end = 0;
    while (end < pathLength)
    {
        const int last = end;
        if (!FsOf(fs)->GetNextDirectoryLineHotPath(text.c_str(), pathLength, end))
            end = pathLength;
        if (end <= last)
            end = last + 1;
        end = std::min(end, pathLength);
        parts.push_back(end);
    }
    return parts;
}

void QtPluginHost::FsCompletePathPart(FsHandle fs, std::wstring& path)
{
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return;
    Impl::Call call(*impl_);
    CSalamanderStringBufferOwner buffer(path);
    std::wstring whole;
    if (buffer.IsValid() && FsOf(fs)->CompleteDirectoryLineHotPath(buffer.Buffer()) && buffer.GetValue(whole))
        path = whole;
}

bool QtPluginHost::FsOpenFind(FsHandle fs, const std::wstring& fsName, int sdkPanel)
{
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return false;
    Impl::Call call(*impl_);
    return FsOf(fs)->OpenFindDialog(fsName.c_str(), sdkPanel) != FALSE;
}

void QtPluginHost::FsShowProperties(FsHandle fs, const std::wstring& fsName, int sdkPanel, int files, int dirs)
{
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return;
    Impl::Call call(*impl_);
    FsOf(fs)->ShowProperties(fsName.c_str(), impl_->Parent(), sdkPanel, files, dirs);
}

void QtPluginHost::FsOpenActiveFolder(FsHandle fs, const std::wstring& fsName)
{
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return;
    Impl::Call call(*impl_);
    FsOf(fs)->OpenActiveFolder(fsName.c_str(), impl_->Parent());
}

bool QtPluginHost::FsTitlePath(FsHandle fs, const std::wstring& fsName, int mode, std::wstring& path)
{
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return false;
    Impl::Call call(*impl_);
    CSalamanderStringBufferOwner buffer;
    return buffer.IsValid() && FsOf(fs)->GetPathForMainWindowTitle(fsName.c_str(), mode, buffer.Buffer()) && buffer.GetValue(path);
}

bool QtPluginHost::FsNoItemsText(FsHandle fs, std::wstring& text)
{
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return false;
    Impl::Call call(*impl_);
    CSalamanderStringBufferOwner buffer;
    return buffer.IsValid() && FsOf(fs)->GetNoItemsInPanelText(buffer.Buffer()) && buffer.GetValue(text);
}

void QtPluginHost::FsShowInfo(FsHandle fs, const std::wstring& fsName)
{
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return;
    Impl::Call call(*impl_);
    FsOf(fs)->ShowInfoDialog(fsName.c_str(), impl_->Parent());
}

bool QtPluginHost::FsIcon(FsHandle fs, SalIconPixels& icon)
{
#ifdef _WIN32
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return false;
    Impl::Call call(*impl_);
    BOOL destroy = FALSE;
    const HICON own = FsOf(fs)->GetFSIcon(destroy);
    if (own == nullptr)
        return false;
    const bool read = QtReadPluginIcon(reinterpret_cast<std::uintptr_t>(own), 16, icon);
    if (destroy)
        DestroyIcon(own);
    return read;
#else
    (void)fs;
    (void)icon;
    return false;
#endif
}

bool QtPluginHost::FsCurrentPath(FsHandle fs, std::wstring& userPart)
{
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return false;
    Impl::Call call(*impl_);
    CSalamanderStringBufferOwner path(L"");
    return path.IsValid() && FsOf(fs)->GetCurrentPath(path.Buffer()) != FALSE && path.GetValue(userPart);
}

bool QtPluginHost::FsRootPath(FsHandle fs, std::wstring& userPart)
{
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return false;
    Impl::Call call(*impl_);
    CSalamanderStringBufferOwner path(L"");
    return path.IsValid() && FsOf(fs)->GetRootPath(path.Buffer()) != FALSE && path.GetValue(userPart);
}

std::uint32_t QtPluginHost::FsServices(FsHandle fs)
{
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return 0;
    Impl::Call call(*impl_);
    return FsOf(fs)->GetSupportedServices();
}

void QtPluginHost::FsPathChanged(FsHandle fs, const std::wstring& fsName, const std::wstring& path, bool subfolders)
{
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return;
    Impl::Call call(*impl_);
    FsOf(fs)->AcceptChangeOnPathNotification(fsName.c_str(), path.c_str(), subfolders ? TRUE : FALSE);
}

namespace
{
class ViewFileOnFs final : public CSalamanderForViewFileOnFSAbstract
{
public:
    ViewFileOnFs(const QtPluginHostServices& services, bool alternate, int with) : services_(services), alternate_(alternate), with_(with) {}
    const wchar_t* WINAPI AllocFileNameInCache(HWND, const wchar_t*, const wchar_t* nameInCache, const wchar_t*, BOOL& fileExists) override
    {
        fileExists = FALSE;
        const std::wstring folder = nameInCache != nullptr && services_.cacheFolder ? services_.cacheFolder() : std::wstring();
        if (folder.empty())
        {
            if (services_.showError)
                services_.showError(services_.text(IDS_VIEWFILEFAILED));
            return nullptr;
        }
        file_ = folder + PathSeparator + nameInCache;
        return file_.c_str();
    }
    BOOL WINAPI OpenViewer(HWND, const wchar_t* fileName, HANDLE* fileLock, BOOL* fileLockOwner) override
    {
        if (fileLock != nullptr)
            *fileLock = nullptr;
        if (fileLockOwner != nullptr)
            *fileLockOwner = FALSE;
        return fileName != nullptr && services_.viewCopy && services_.viewCopy(fileName, alternate_, with_);
    }
    void WINAPI FreeFileNameInCache(const wchar_t*, BOOL, BOOL newFileOK, const CQuadWord&, HANDLE, BOOL, BOOL) override
    {
        if (!newFileOK && !file_.empty())
            DeleteFileW(file_.c_str());
    }

private:
    const QtPluginHostServices& services_;
    bool alternate_;
    int with_;
    std::wstring file_;
};
}

bool QtPluginHost::FsViewFile(FsHandle fs, const std::wstring& fsName, const std::wstring& name, bool alternate, int with)
{
    LoadedPlugin* loaded = OwnerOf(impl_->loaded, fs);
    const auto shown = loaded != nullptr ? loaded->listings.find(FsOf(fs)) : std::map<CPluginFSInterfaceAbstract*, std::shared_ptr<FsListing>>::iterator();
    if (loaded == nullptr || shown == loaded->listings.end() || (FsOf(fs)->GetSupportedServices() & FS_SERVICE_VIEWFILE) == 0)
        return false;
    const std::shared_ptr<FsListing> listing = shown->second;
    CFileData* file = listing->Find(name, false);
    if (file == nullptr)
        return false;
    Impl::Call call(*impl_);
    ViewFileOnFs view(impl_->services, alternate, with);
    FsOf(fs)->ViewFile(fsName.c_str(), impl_->Parent(), &view, *file);
    return true;
}

void QtPluginHost::FsSecurityInfo(FsHandle fs)
{
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return;
    Impl::Call call(*impl_);
    FsOf(fs)->ShowSecurityInfo(impl_->Parent());
}

void QtPluginHost::FsEvent(FsHandle fs, int event, std::uint32_t param)
{
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return;
    Impl::Call call(*impl_);
    FsOf(fs)->Event(event, param);
}

bool QtPluginHost::FsDisconnect(FsHandle fs, const std::wstring& fsName, int fsNameIndex, int sdkPanel, std::uintptr_t parent)
{
    LoadedPlugin* loaded = OwnerOf(impl_->loaded, fs);
    if (loaded == nullptr || loaded->fs == nullptr)
        return true;
    Impl::Call call(*impl_);
    return loaded->fs->DisconnectFS(reinterpret_cast<HWND>(parent), sdkPanel != 0 ? TRUE : FALSE, sdkPanel, FsOf(fs), fsName.c_str(), fsNameIndex) != FALSE;
}

bool QtPluginHost::FsChangeDriveItem(FsHandle fs, const std::wstring& fsName, std::wstring& title, SalIconPixels* pixels)
{
    if (OwnerOf(impl_->loaded, fs) == nullptr)
        return false;
    Impl::Call call(*impl_);
    if ((FsOf(fs)->GetSupportedServices() & FS_SERVICE_GETCHANGEDRIVEORDISCONNECTITEM) == 0)
        return false;
    wchar_t* text = nullptr;
    HICON icon = nullptr;
    BOOL destroyIcon = FALSE;
    const bool ok = FsOf(fs)->GetChangeDriveOrDisconnectItem(fsName.c_str(), text, icon, destroyIcon) != FALSE;
#ifdef _WIN32
    if (ok && icon != nullptr && pixels != nullptr && !QtReadPluginIcon(reinterpret_cast<std::uintptr_t>(icon), 16, *pixels))
        *pixels = SalIconPixels();
#else
    (void)pixels;
#endif
    if (ok && icon != nullptr && destroyIcon)
        DestroyIcon(icon);
    title = ok && text != nullptr ? text : L"";
    std::free(text);
    return ok && !title.empty();
}

void QtPluginHost::FsExecute(FsHandle fs, int panel, const std::wstring& fsName, int fsNameIndex, const DiskListingEntry& item, int isDir)
{
    LoadedPlugin* loaded = OwnerOf(impl_->loaded, fs);
    if (loaded == nullptr || loaded->fs == nullptr)
        return;
    FsFileData file(item);
    if (file.data.Name == nullptr)
        return;
    Impl::Call call(*impl_);
    const auto shown = loaded->listings.find(FsOf(fs));
    const std::shared_ptr<FsListing> listing = shown != loaded->listings.end() ? shown->second : nullptr;
    CFileData* own = listing ? listing->Find(item.name, isDir != 0) : nullptr;
    loaded->fs->ExecuteOnFS(panel, FsOf(fs), fsName.c_str(), fsNameIndex, own != nullptr ? *own : file.data, isDir);
}

bool QtPluginHost::FsPlugin(FsHandle fs, size_t& plugin) const
{
    return OwnerOf(impl_->loaded, fs, &plugin) != nullptr;
}

bool QtPluginHost::Test(size_t plugin)
{
    return plugin < impl_->records.size() && impl_->Load(plugin, false, 0);
}

bool QtPluginHost::UnloadOne(size_t plugin, const std::function<bool(const std::wstring&)>& askForce)
{
    if (plugin >= impl_->records.size() || impl_->inPlugin > 0)
        return false;
    return impl_->Unload(plugin, &askForce);
}

bool QtPluginHost::Remove(size_t plugin, const std::function<bool(const std::wstring&)>& askForce)
{
    if (plugin >= impl_->records.size() || !UnloadOne(plugin, askForce))
        return false;
    const auto key = impl_->records[plugin].regKeyName;
    if (impl_->services.pluginStore && !key.empty())
    {
        const auto deleted = impl_->services.pluginStore(true, [&](IRegistry& store, const std::wstring& path)
                                                         {
            if (key.find(L'\\') != std::wstring::npos)
                return RegistryResult::Error(ERROR_INVALID_DATA);
            auto result = store.DeleteKeyRecursive(HKEY_CURRENT_USER, (path + L"\\" + key).c_str());
            return result.notFound() || result.errorCode == ERROR_PATH_NOT_FOUND ? RegistryResult::Ok() : result; });
        if (!deleted.success)
        {
            impl_->Error(QtPlatformErrorText(deleted.errorCode));
            return false;
        }
    }
    const std::wstring dll = impl_->records[plugin].dll;
    if (!AbsolutePluginPath(dll) && !sally::plugins_ver::ListContains(impl_->removed, dll))
        impl_->removed += (impl_->removed.empty() ? L"" : L";") + dll;
    if (_wcsicmp(impl_->last.dll.c_str(), dll.c_str()) == 0)
        impl_->last = plugins::PluginLastCommand();
    impl_->records.erase(impl_->records.begin() + static_cast<std::ptrdiff_t>(plugin));
    impl_->loaded.erase(impl_->loaded.begin() + static_cast<std::ptrdiff_t>(plugin));
    return true;
}

void QtPluginHost::Move(size_t from, size_t to)
{
    if (impl_->inPlugin || from >= impl_->records.size() || to >= impl_->records.size() || from == to)
        return;
    QtPluginRecord record = std::move(impl_->records[from]);
    std::unique_ptr<LoadedPlugin> loaded = std::move(impl_->loaded[from]);
    impl_->records.erase(impl_->records.begin() + static_cast<std::ptrdiff_t>(from));
    impl_->loaded.erase(impl_->loaded.begin() + static_cast<std::ptrdiff_t>(from));
    impl_->records.insert(impl_->records.begin() + static_cast<std::ptrdiff_t>(to), std::move(record));
    impl_->loaded.insert(impl_->loaded.begin() + static_cast<std::ptrdiff_t>(to), std::move(loaded));
    impl_->keepSorted = false;
}

bool QtPluginHost::HasConfiguration(size_t plugin) const
{
    return plugin < impl_->records.size() && (impl_->records[plugin].functions & FUNCTION_CONFIGURATION) != 0;
}

bool QtPluginHost::Configure(size_t plugin)
{
    if (!HasConfiguration(plugin) || !impl_->Load(plugin, false, 0))
        return false;
    Impl::Call call(*impl_);
    impl_->loaded[plugin]->iface->Configuration(impl_->Parent());
    return true;
}

bool QtPluginHost::About(size_t plugin, std::uintptr_t owner)
{
    if (plugin >= impl_->records.size() || !impl_->Load(plugin, false, 0))
        return false;
    Impl::Call call(*impl_);
    impl_->loaded[plugin]->iface->About(owner ? reinterpret_cast<HWND>(owner) : impl_->Parent());
    return true;
}

}
