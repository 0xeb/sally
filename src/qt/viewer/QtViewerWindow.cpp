// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtViewerWindow.h"
#include "ViewerDecodedRegex.h"
#include "../platform/QtDpiImage.h"
#include "common/ui/DialogPalette.h"

#include "common/HistoryList.h"
#include "common/ViewerSelection.h"
#include "common/lang/LanguageCatalog.h"
#include "common/text/LegacySearchTextEncoding.h"
#include "common/text/WindowsAnsiCodePages.h"
#ifdef _WIN32
#include "common/SalCodePage.h"
#endif
#include "common/unicode/HexPattern.h"
#include "common/PaneViewport.h"
#include "common/SalWinTypes.h"
#include "common/regexp.h"
#include "common/unicode/ViewerBomText.h"
#include "controls/QtControlPainter.h"
#include "controls/QtScrollBar.h"
#include "dialogs/QtMessageBox.h"
#include "dialogs/QtWaitWindow.h"
#include "find/QtFindSearch.h"
#include "platform/QtPlatformServices.h"
#include "viewer_find_seed.h"
#include "viewer_text_core.h"
#include "mainwindow/QtMenuBar.h"
#include "mainwindow/QtMainFrame.h"
#include <tuple>
#include "platform/QtGdiText.h"
#include "resource.rh2"
#include "texts.rh2"

#include "../controls/QtFileDialogColumns.h"

#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMimeData>
#include <QTemporaryFile>
#include <QToolTip>
#include <QUrl>
#include <QGuiApplication>
#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <cstdlib>

#if !defined(_WIN32)
#include "linux/PosixPath.h"
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace sally::qt
{
sally::viewer::ConfigViewerValues& QtViewerConfiguration()
{
    static sally::viewer::ConfigViewerValues values;
    return values;
}

std::array<SalRgb, 4> QtViewerColors(const sally::viewer::ConfigViewerValues& config, const QtControlColors& theme)
{
    const std::array<SalRgb, 4> automatic = {theme.windowText, theme.window,
                                             theme.dark ? SalRgb{255, 255, 255} : theme.window,
                                             theme.dark ? DialogDarkHighlight : theme.windowText};
    std::array<SalRgb, 4> out = automatic;
    for (size_t i = 0; i < out.size(); i++)
    {
        const std::uint32_t c = config.colors[i];
        if (!sally::viewer::ColorIsDefault(c))
            out[i] = SalRgb{static_cast<std::uint8_t>(c & 0xFF), static_cast<std::uint8_t>((c >> 8) & 0xFF),
                            static_cast<std::uint8_t>((c >> 16) & 0xFF)};
    }
    return out;
}

sally::viewer::ConfigAssociations& QtViewerAssociations()
{
    static sally::viewer::ConfigAssociations associations = sally::viewer::DefaultAssociations();
    return associations;
}

namespace
{
constexpr int BorderWidth = 3;

QColor Color(const SalRgb& c)
{
    return QColor(c.R, c.G, c.B);
}

class QtViewerBand final : public QWidget
{
public:
    explicit QtViewerBand(QWidget* parent)
        : QWidget(parent)
    {
        setAttribute(Qt::WA_OpaquePaintEvent, true);
        setFocusPolicy(Qt::NoFocus);
    }

protected:
    void paintEvent(QPaintEvent*) override { QPainter(this).fillRect(rect(), Color(QtControls().Colors().face)); }
};
QtViewerFindOptions& GlobalFindOptions()
{
    static QtViewerFindOptions options = [] {
        const sally::viewer::ViewerFindSettings& kept = QtViewerConfiguration().find;
        QtViewerFindOptions o;
        o.text = kept.text;
        o.forward = kept.forward;
        o.wholeWords = kept.wholeWords;
        o.caseSensitive = kept.caseSensitive;
        o.hex = kept.hexMode;
        o.regular = kept.regular;
        return o;
    }();
    return options;
}
void KeepFindOptions(const QtViewerFindOptions& o)
{
    GlobalFindOptions() = o;
    sally::viewer::ViewerFindSettings& kept = QtViewerConfiguration().find;
    kept.text = o.text;
    kept.forward = o.forward;
    kept.wholeWords = o.wholeWords;
    kept.caseSensitive = o.caseSensitive;
    kept.hexMode = o.hex;
    kept.regular = o.regular;
}
std::vector<std::wstring> ViewerHistory;
#define GoToOffsetIsHex (QtViewerConfiguration().goToOffsetIsHex)
#define AutoCopySelection (QtViewerConfiguration().autoCopySelection)

constexpr std::int64_t FindSeedMaxBytes = 4096;
constexpr int ConvertMenuIndex = 4;
constexpr std::int64_t AutomationRowsLimit = 256 * 1024;

class QtViewerFileReader final : public sally::viewer::ViewerByteReader
{
public:
    explicit QtViewerFileReader(std::wstring path) : path_(std::move(path)) {}
    ~QtViewerFileReader() override { Close(); }

    bool Open(std::int64_t& size, std::wstring& error) override
    {
        Close();
#if !defined(_WIN32)
        std::string posix;
        if (!SalPosixPathFromWide(path_.c_str(), posix))
        {
            error = QtPlatformErrorText(3);
            return false;
        }
        fd_ = ::open(posix.c_str(), O_RDONLY | O_CLOEXEC);
        struct stat st = {};
        if (fd_ < 0 || ::fstat(fd_, &st) != 0)
        {
            error = QtPlatformErrorText(SalWin32ErrorFromErrno(errno));
            Close();
            return false;
        }
        size = static_cast<std::int64_t>(st.st_size);
        return true;
#else
        file_.setFileName(QString::fromStdWString(path_));
        if (!file_.open(QIODevice::ReadOnly))
        {
            error = file_.errorString().toStdWString();
            return false;
        }
        size = file_.size();
        return true;
#endif
    }

    bool ReadAt(std::int64_t offset, std::uint8_t* out, std::int64_t bytes, std::int64_t& read, std::wstring& error) override
    {
        read = 0;
#if !defined(_WIN32)
        while (read < bytes)
        {
            const ssize_t got = ::pread(fd_, out + read, static_cast<size_t>(bytes - read), static_cast<off_t>(offset + read));
            if (got < 0 && errno == EINTR)
                continue;
            if (got < 0)
            {
                error = QtPlatformErrorText(SalWin32ErrorFromErrno(errno));
                return false;
            }
            if (got == 0)
                break;
            read += got;
        }
        return true;
#else
        if (!file_.seek(offset))
        {
            error = file_.errorString().toStdWString();
            return false;
        }
        const qint64 got = file_.read(reinterpret_cast<char*>(out), bytes);
        if (got < 0)
        {
            error = file_.errorString().toStdWString();
            return false;
        }
        read = got;
        return true;
#endif
    }

    void Close() override
    {
#if !defined(_WIN32)
        if (fd_ >= 0)
            ::close(fd_);
        fd_ = -1;
#else
        file_.close();
#endif
    }

private:
    std::wstring path_;
#if !defined(_WIN32)
    int fd_ = -1;
#else
    QFile file_;
#endif
};

QString FileInFolder(const QDir& dir, const QString& name)
{
    if (QFileInfo(name).isAbsolute())
        return name;
    if (dir.exists(name))
        return dir.filePath(name);
    for (const QString& entry : dir.entryList(QDir::Files))
        if (entry.compare(name, Qt::CaseInsensitive) == 0)
            return dir.filePath(entry);
    return QString();
}

bool ReadByteTable(const QString& path, sally::viewer::ByteTable& table)
{
    QFile file(path);
    if (path.isEmpty() || !file.open(QIODevice::ReadOnly) || file.size() != 256)
        return false;
    const QByteArray bytes = file.readAll();
    if (bytes.size() != 256)
        return false;
    for (int i = 0; i < 256; i++)
        table[static_cast<size_t>(i)] = static_cast<std::uint8_t>(bytes[i]);
    return true;
}

void OemTables(const QDir& dir, std::uint32_t ansi, unsigned oem, sally::viewer::ByteTable& oemToAnsi,
               sally::viewer::ByteTable& ansiToOem)
{
    oemToAnsi = ansiToOem = sally::viewer::IdentityByteTable();
#ifdef _WIN32
    (void)dir, (void)ansi, (void)oem;
    SalOemToCharBuffA(reinterpret_cast<const char*>(oemToAnsi.data()), reinterpret_cast<char*>(oemToAnsi.data()), 256);
    SalCharToOemBuffA(reinterpret_cast<const char*>(ansiToOem.data()), reinterpret_cast<char*>(ansiToOem.data()), 256);
#else
    if (!ReadByteTable(FileInFolder(dir, QStringLiteral("c%1%2.tab").arg(oem).arg(ansi)), oemToAnsi))
        oemToAnsi = sally::viewer::IdentityByteTable();
    if (!ReadByteTable(FileInFolder(dir, QStringLiteral("%1c%2.tab").arg(ansi).arg(oem)), ansiToOem))
        ansiToOem = sally::viewer::IdentityByteTable();
#endif
}

std::unique_ptr<sally::viewer::CodeTableSet>& LoadedCodeTableSet()
{
    static std::unique_ptr<sally::viewer::CodeTableSet> loaded;
    return loaded;
}

std::wstring& SelectedCodeTableDirStorage()
{
    static std::wstring dir = L"*";
    return dir;
}

const sally::viewer::CodeTableSet& ViewerCodeTables(unsigned codePage, unsigned oemCodePage,
                                                    const std::function<std::wstring(std::uint32_t)>& text)
{
    std::unique_ptr<sally::viewer::CodeTableSet>& loaded = LoadedCodeTableSet();
    if (loaded != nullptr)
        return *loaded;
    const QDir convert(QCoreApplication::applicationDirPath() + QStringLiteral("/convert"));
    std::vector<std::pair<std::wstring, std::uint32_t>> dirs;
    std::vector<sally::viewer::CodeTableSet> sets;
    for (const QString& name : convert.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
    {
        const QDir dir(convert.filePath(name));
        QFile cfgFile(FileInFolder(dir, QStringLiteral("convert.cfg")));
        if (!cfgFile.open(QIODevice::ReadOnly))
            continue;
        const QByteArray bytes = cfgFile.readAll();
        const std::string cfg(bytes.constData(), static_cast<size_t>(bytes.size()));
        const auto reader = [&dir](const std::wstring& file, sally::viewer::ByteTable& table) {
            return ReadByteTable(FileInFolder(dir, QString::fromStdWString(file)), table);
        };
        sally::viewer::ByteTable oemToAnsi, ansiToOem;
        sally::viewer::CodeTableSet set;
        sally::viewer::ParseConvertCfg(cfg, nullptr, sally::viewer::IdentityByteTable(), sally::viewer::IdentityByteTable(), set);
        OemTables(dir, set.winCodePageId, oemCodePage, oemToAnsi, ansiToOem);
        sally::viewer::ParseConvertCfg(cfg, reader, oemToAnsi, ansiToOem, set);
        if (set.winCodePage.empty() || set.winCodePageId == 0xFFFFFFFF || set.description.empty())
            continue;
        dirs.emplace_back(name.toStdWString(), set.winCodePageId);
        sets.push_back(std::move(set));
    }
    const std::wstring& wanted = SelectedCodeTableDirStorage();
    const std::wstring best = sally::viewer::BestConversionDirectory(wanted.empty() ? L"*" : wanted, codePage, dirs);
    for (size_t i = 0; i < dirs.size(); i++)
        if (dirs[i].first == best)
            loaded = std::make_unique<sally::viewer::CodeTableSet>(sets[i]);
    if (loaded == nullptr)
    {
        sally::viewer::ByteTable oemToAnsi, ansiToOem;
        OemTables(QDir(), codePage, oemCodePage, oemToAnsi, ansiToOem);
        loaded = std::make_unique<sally::viewer::CodeTableSet>(sally::viewer::DefaultCodeTables(
            text(IDS_VIEWERANSICODEPAGE), text(IDS_VIEWEROEM2ANSICODING), text(IDS_VIEWERANSI2OEMCODING), oemToAnsi,
            ansiToOem));
    }
    return *loaded;
}
}

const sally::viewer::CodeTableSet& QtCodeTables(const CLanguageCatalog& catalog)
{
#ifdef _WIN32
    const unsigned codePage = SalGetACP(), oemCodePage = SalGetOEMCP();
#else
    const unsigned langId = catalog.LangId() != 0 ? catalog.LangId() : 0x0409;
    const unsigned codePage = sally::text::WindowsAnsiCodePageForLanguage(langId);
    const unsigned oemCodePage = sally::text::WindowsOemCodePageForLanguage(langId);
#endif
    return ViewerCodeTables(codePage, oemCodePage, [&catalog](std::uint32_t id)
                            {
        const auto* value = catalog.FindStringPointer(id);
        return value ? *value : std::wstring(); });
}

std::vector<QtCodeTableDirInfo> QtEnumerateCodeTableDirs()
{
    std::vector<QtCodeTableDirInfo> out;
    const QDir convert(QCoreApplication::applicationDirPath() + QStringLiteral("/convert"));
    for (const QString& name : convert.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
    {
        const QDir dir(convert.filePath(name));
        QFile cfgFile(FileInFolder(dir, QStringLiteral("convert.cfg")));
        if (!cfgFile.open(QIODevice::ReadOnly))
            continue;
        const QByteArray bytes = cfgFile.readAll();
        const std::string cfg(bytes.constData(), static_cast<size_t>(bytes.size()));
        sally::viewer::CodeTableSet set;
        sally::viewer::ParseConvertCfg(cfg, nullptr, sally::viewer::IdentityByteTable(), sally::viewer::IdentityByteTable(), set);
        if (set.winCodePage.empty() || set.winCodePageId == 0xFFFFFFFF || set.description.empty())
            continue;
        out.push_back({name.toStdWString(), set.winCodePage, set.description, set.winCodePageId});
    }
    return out;
}

std::wstring QtSelectedCodeTableDir()
{
    return SelectedCodeTableDirStorage();
}

void QtSetSelectedCodeTableDir(const std::wstring& dirName)
{
    SelectedCodeTableDirStorage() = dirName.empty() ? L"*" : dirName;
    LoadedCodeTableSet().reset();
}

struct QtViewerWindow::Search
{
    enum class Kind
    {
        Bytes,
        Regular,
        Decoded,
        DecodedRegular
    };
    Kind kind = Kind::Bytes;
    bool forward = true;
    std::int64_t oldFindOffset = 0;
    std::vector<std::uint8_t> pattern;
    CRegularExpression regexp;
    std::wstring text;
    std::size_t patternCells = 0;
    bool started = false;
    std::int64_t lineBegin = 0, lineEnd = 0;
    bool done = false, matched = false, noNotFound = false, canceled = false;
    bool error = false;
    QElapsedTimer clock;
};

class QtViewerTextArea final : public QWidget
{
public:
    QtViewerTextArea(QtViewerWindow& owner, QWidget* parent)
        : QWidget(parent), owner_(owner)
    {
        setAttribute(Qt::WA_OpaquePaintEvent, true);
        setFocusPolicy(Qt::NoFocus);
        setMouseTracking(true);
        setProperty("fidelityClient", true);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QImage image = MakePaintImage(size(), devicePixelRatioF());
        if (image.isNull())
            return;
        owner_.PaintText(image);
        QPainter(this).drawImage(0, 0, image);
    }
    void mousePressEvent(QMouseEvent* event) override
    {
        owner_.MousePress(event->position().toPoint(), event->button(), event->modifiers());
    }
    void mouseMoveEvent(QMouseEvent* event) override { owner_.MouseMove(event->position().toPoint()); }
    void leaveEvent(QEvent*) override { owner_.SetToolTipOffset(-1); }
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton)
            owner_.MouseRelease(event->position().toPoint());
    }
    void mouseDoubleClickEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton)
            owner_.MouseDoubleClick(event->position().toPoint(), event->modifiers());
        else
            mousePressEvent(event);
    }

private:
    QtViewerWindow& owner_;
};

void QtViewerCopyFind(const QtViewerFindOptions& options)
{
    KeepFindOptions(options);
    const MaskFolds folds = QtPlatformMaskFolds();
    HistoryAddToFront(ViewerHistory, static_cast<int>(ViewerHistorySize), options.text,
                      [folds](const std::wstring& a, const std::wstring& b) { return folds.compareNoCase(a.c_str(), b.c_str()) == 0; });
}

QtViewerWindow::QtViewerWindow(QtViewerContext context, QWidget* owner)
    : QWidget(owner, Qt::Window), context_(std::move(context)), opener_(QApplication::activeWindow())
{
    setAttribute(Qt::WA_DeleteOnClose, true);
    setFocusPolicy(Qt::StrongFocus);
    setProperty("fidelityWindow", true);
    gdi_ = std::make_unique<QtGdiText>(context_.font);
    if (gdi_->IsValid())
    {
        const QtGdiTextMetrics m = gdi_->Metrics();
        charWidth_ = std::max(1, m.aveCharWidth);
        charHeight_ = std::max(1, m.height);
        wchar_t subst = L'\xB7';
        for (int x = 0; x < 256; x++)
        {
            const wchar_t c = sally::text::WindowsAnsiHighHalf(context_.codePage) != nullptr
                                  ? sally::text::DecodeWindowsAnsiByte(context_.codePage, static_cast<std::uint8_t>(x))
                                  : sally::legacy_search::DecodeDisplayCellAcp(static_cast<std::uint8_t>(x));
            mapping_[x] = c;
            if (gdi_->PlainWidth(std::wstring(1, c)) != charWidth_)
            {
                if (x == 0xB7)
                {
                    subst = L' ';
                    for (int z = 0; z < x; z++)
                        if (mapping_[z] == L'\xB7')
                            mapping_[z] = subst;
                }
                mapping_[x] = subst;
            }
        }
    }
    codeTables_ = &ViewerCodeTables(context_.codePage, context_.oemCodePage,
                                    [this](std::uint32_t id) { return Text(id); });
    menuBand_ = new QtViewerBand(this);
    textArea_ = new QtViewerTextArea(*this, this);
    textArea_->setObjectName("viewerText");
    corner_ = new QtViewerBand(this);
    vertical_ = new QtScrollBar(true, this);
    vertical_->setObjectName("viewerVScroll");
    horizontal_ = new QtScrollBar(false, this);
    horizontal_->setObjectName("viewerHScroll");
    vertical_->SetScrolled([this](PaneScroll code, int pos) {
        bool moved = false;
        switch (code)
        {
        case PaneScroll::LineUp: moved = Move(Command::LineUp); break;
        case PaneScroll::LineDown: moved = Move(Command::LineDown); break;
        case PaneScroll::PageUp: moved = Move(Command::PageUp); break;
        case PaneScroll::PageDown: moved = Move(Command::PageDown); break;
        case PaneScroll::Position:
            if (search_ != nullptr)
                return;
            thumbPos_ = pos;
            if (!thumbTimer_.isActive())
                thumbTimer_.start();
            return;
        case PaneScroll::None:
            if (thumbPos_ >= 0)
            {
                thumbTimer_.stop();
                ThumbTo(thumbPos_);
                thumbPos_ = -1;
            }
            return;
        }
        if (moved)
        {
            resetFindOffset_ = true;
            Changed();
        }
    });
    horizontal_->SetScrolled([this](PaneScroll code, int pos) {
        bool moved = false;
        switch (code)
        {
        case PaneScroll::LineUp: moved = Move(Command::Left); break;
        case PaneScroll::LineDown: moved = Move(Command::Right); break;
        case PaneScroll::PageUp: moved = Move(Command::FastLeft); break;
        case PaneScroll::PageDown: moved = Move(Command::FastRight); break;
        case PaneScroll::Position:
            (hex_ ? hexView_.originX : view_.originX) = std::max<std::int64_t>(0, static_cast<std::int64_t>(pos * scrollScaleX_ + 0.5));
            moved = true;
            break;
        case PaneScroll::None: break;
        }
        if (moved)
        {
            resetFindOffset_ = true;
            Changed();
        }
    });
    setWindowTitle(QString::fromStdWString(context_.title));
    setAcceptDrops(true);
    setProperty("copies", copies_);
    setProperty("offsetTip", QString());
    thumbTimer_.setInterval(20);
    connect(&thumbTimer_, &QTimer::timeout, this, [this] {
        if (thumbPos_ >= 0)
            ThumbTo(thumbPos_);
    });
    toolTipTimer_.setSingleShot(true);
    toolTipTimer_.setInterval(500);
    connect(&toolTipTimer_, &QTimer::timeout, this, [this] { ShowToolTip(); });
    find_ = GlobalFindOptions();
    defViewMode_ = QtViewerConfiguration().defViewMode;
    wrap_ = QtViewerConfiguration().wrapText;
    autoScroll_.setInterval(20);
    connect(&autoScroll_, &QTimer::timeout, this, [this] {
        if (mouseDrag_)
            DragTo(lastMouse_.x(), lastMouse_.y());
        else
            autoScroll_.stop();
    });
    BuildMenuBar();
}

QtViewerWindow::~QtViewerWindow()
{
    if (wait_ != nullptr)
        wait_->deleteLater();
    if (!context_.temporary.empty())
        QtPlatformFileSystem().DeleteFile(context_.temporary.c_str());
}

void QtViewerWindow::ThumbTo(int pos)
{
    if (path_.empty())
        return;
    const std::int64_t offset = std::min(static_cast<std::int64_t>(pos * scrollScaleY_ + 0.5), text_.Size());
    const std::int64_t before = SeekY();
    if (hex_)
        hexView_.seekY = std::min(offset - offset % 16, sally::viewer::HexView::MaxSeekY(text_.Size(), sally::viewer::CodePageView::FullRows(PaintedRows())));
    else
    {
        const int row = text_.RowAt(offset);
        const std::int64_t seek = row < 0 ? 0 : text_.Rows()[static_cast<size_t>(row)].begin;
        view_.seekY = std::min(seek, text_.MaxSeekY(sally::viewer::CodePageView::FullRows(PaintedRows())));
    }
    if (SeekY() == before)
        return;
    resetFindOffset_ = true;
    Changed();
}

void QtViewerWindow::OpenFile(const std::wstring& path)
{
    LoadFile(path, Load::Open);
}

void QtViewerWindow::ClearFile()
{
    path_.clear();
    buffer_.Attach(nullptr, 0);
    reader_.reset();
    text_.SetEncoding(Sally::Unicode::BomEncoding::LegacyBytes, 0);
    text_.Attach(&buffer_, text_.Layout(), WindowRows());
    view_ = {};
    hexView_ = {};
    startSelection_ = endSelection_ = -1;
    EndDrag();
    findOffset_ = 0;
    lastFindSeekY_ = -1;
    lastFindOffset_ = 0;
    setWindowTitle(QString::fromStdWString(context_.title));
    setProperty("caption", windowTitle());
}

void QtViewerWindow::LoadFile(const std::wstring& name, Load how)
{
    const std::wstring path = name;
    const std::int64_t oldSeekY = SeekY(), oldOriginX = OriginX();
    failureQueued_ = false;
    auto reader = std::make_unique<QtViewerFileReader>(path);
    std::int64_t size = 0;
    std::wstring error;
    const bool opened = !path.empty() && reader->Open(size, error);
    reader->Close();
    startSelection_ = endSelection_ = -1;
    EndDrag();
    findOffset_ = 0;
    resetFindOffset_ = true;
    lastFindSeekY_ = lastFindOffset_ = -1;
    selectionIsFindResult_ = false;
    if (how == Load::Open)
    {
        canSwitchToHex_ = true;
        forceTextMode_ = false;
    }
    if (!opened)
    {
        ClearFile();
        Arrange();
        Changed();
        if (!path.empty())
        {
            paintBlocked_ = true;
            QPointer<QtViewerWindow> alive(this);
            QtMessageBox::Start(Text(IDS_ERRORREADINGFILE), error, QtSystemIcon::Exclamation, QtControls(), this,
                                [alive](int) {
                                    if (alive != nullptr)
                                    {
                                        alive->paintBlocked_ = false;
                                        alive->Changed();
                                    }
                                });
        }
        return;
    }
    path_ = path;
    reader_ = std::move(reader);
    buffer_.Attach(reader_.get(), size);
    if (how == Load::Open)
    {
        int codeType = 0;
        if (!codePageAutoSelect_ && !codeTables_->CodeType(defaultConvert_, codeType))
            codeType = 0;
        codeType_ = codeTables_->Valid(codeType) ? codeType : 0;
        buffer_.SetCodeTable(codeType_ > 0 ? codeTables_->Table(codeType_)->data() : nullptr);
    }
    Sally::Unicode::BomInfo encoding;
    if (size > 0)
    {
        const std::vector<std::uint8_t> head = buffer_.Read(0, 4096);
        encoding = Sally::Viewer::ProbeTextEncoding(head.data(), head.size());
    }
    const bool decoded = Sally::Unicode::IsDecodedEncoding(encoding.Encoding);
    if (decoded && codeType_ != 0)
    {
        codeType_ = 0;
        buffer_.SetCodeTable(nullptr);
    }
    canSwitchQuietlyToHex_ = how == Load::Open;
    if (how == Load::Open)
    {
        const size_t slash = path_.find_last_of(L"/\\");
        const std::wstring name = slash == std::wstring::npos ? path_ : path_.substr(slash + 1);
        const std::vector<std::uint8_t> first = decoded ? std::vector<std::uint8_t>()
                                                        : buffer_.Read(0, sally::viewer::RecognizeFileTypeBufferLen);
        const sally::viewer::ConfigViewerValues& config = QtViewerConfiguration();
        bool quiet = true;
        const int mode = sally::viewer::ChooseDefaultMode(defViewMode_, name, context_.folds, config.textMasks, config.hexMasks, quiet);
        if (decoded)
        {
            hex_ = mode == 2;
            canSwitchQuietlyToHex_ = quiet;
        }
        else if (mode == 0)
        {
            const sally::viewer::ModeChoice choice = sally::viewer::ChooseViewMode(
                name, context_.folds, first.data(), static_cast<std::int64_t>(first.size()), std::wstring(), std::wstring());
            hex_ = choice.hex;
            canSwitchQuietlyToHex_ = choice.quiet;
        }
        else
        {
            hex_ = mode == 2;
            canSwitchQuietlyToHex_ = quiet;
        }
    }
    Arrange();
    sally::viewer::CodePageLayout layout;
    {
        const sally::viewer::ConfigViewerValues& config = QtViewerConfiguration();
        layout.eolCrlf = config.eolCrlf;
        layout.eolCr = config.eolCr;
        layout.eolLf = config.eolLf;
        layout.eolNul = config.eolNull;
        layout.tabSize = sally::viewer::TabSizeValid(config.tabSize) ? config.tabSize : 8;
    }
    layout.columns = Columns();
    layout.wrap = wrap_;
    text_.SetEncoding(encoding.Encoding, encoding.TextOffset);
    text_.Attach(&buffer_, layout, WindowRows());
    view_ = {};
    hexView_ = {};
    view_.seekY = text_.Start();
    SetCaption();
    const int painted = PaintedRows(), full = sally::viewer::CodePageView::FullRows(painted);
    if (how != Load::Open)
    {
        if (hex_)
        {
            const std::int64_t kept = std::min(oldSeekY, sally::viewer::HexView::MaxSeekY(size, full));
            hexView_.seekY = how == Load::Refresh ? kept - kept % 16 : sally::viewer::NewHexSeekY(oldSeekY, size, painted);
            hexView_.originX = how == Load::Refresh ? oldOriginX : 0;
        }
        else
        {
            view_.seekY = how == Load::Refresh ? text_.SeekBefore(std::min(oldSeekY, text_.MaxSeekY(full)), 1)
                                               : sally::viewer::NewTextSeekY(oldSeekY, text_, painted);
            view_.seekY = std::max(view_.seekY, text_.Start());
            view_.originX = how == Load::Refresh ? oldOriginX : 0;
        }
    }
    if (!hex_)
    {
        CheckLongLine(text_.Size(), full, true);
        if (!hex_)
            CheckLongLine(view_.seekY, 0, false);
    }
    canSwitchQuietlyToHex_ = false;
    Changed();
}

int QtViewerWindow::WindowRows() const
{
    return std::max(64, 3 * PaintedRows());
}

void QtViewerWindow::CheckReadFailure()
{
    if (buffer_.Failure() == sally::viewer::ViewerReadFailure::None || failureQueued_)
        return;
    failureQueued_ = true;
    QPointer<QtViewerWindow> alive(this);
    QTimer::singleShot(0, this, [alive] {
        if (alive != nullptr)
            alive->ReadFailed();
    });
}

void QtViewerWindow::ReadFailed()
{
    failureQueued_ = false;
    const sally::viewer::ViewerReadFailure failure = buffer_.Failure();
    if (failure == sally::viewer::ViewerReadFailure::None || path_.empty())
        return;
    if (failure == sally::viewer::ViewerReadFailure::Changed)
    {
        LoadFile(path_, Load::Refresh);
        return;
    }
    const std::wstring message = !buffer_.Error().empty() ? buffer_.Error() : Text(IDS_VIEWER_UNKNOWNERR);
    const bool retry = failure == sally::viewer::ViewerReadFailure::Read;
    if (!retry)
        ClearFile();
    paintBlocked_ = true;
    if (textArea_ != nullptr)
        textArea_->update();
    QPointer<QtViewerWindow> alive(this);
    QtMessageBox::Start(Text(IDS_ERRORREADINGFILE), message, QtSystemIcon::Exclamation, QtControls(), this,
                        [alive, retry](int answer) {
                            if (alive == nullptr)
                                return;
                            alive->paintBlocked_ = false;
                            if (retry && answer == 4)
                            {
                                alive->buffer_.ClearFailure();
                                alive->text_.Invalidate();
                            }
                            else if (retry)
                                alive->ClearFile();
                            alive->Changed();
                        },
                        retry ? QtMessageBoxButtons::RetryCancel : QtMessageBoxButtons::Ok);
}

int QtViewerWindow::Columns() const
{
    return std::max(0, (textArea_ != nullptr ? textArea_->width() : 0) - BorderWidth) / charWidth_;
}

int QtViewerWindow::PaintedRows() const
{
    return (textArea_ != nullptr ? textArea_->height() : 0) / charHeight_ + 1;
}

void QtViewerWindow::Relayout()
{
    sally::viewer::CodePageLayout layout = text_.Layout();
    if (layout.columns == Columns() && layout.wrap == wrap_)
        return;
    layout.columns = Columns();
    layout.wrap = wrap_;
    text_.Relayout(layout);
    const int row = text_.RowAt(view_.seekY);
    view_.seekY = row < 0 ? 0 : text_.Rows()[static_cast<size_t>(row)].begin;
    view_.seekY = std::min(view_.seekY, text_.MaxSeekY(sally::viewer::CodePageView::FullRows(PaintedRows())));
}

void QtViewerWindow::closeEvent(QCloseEvent* event)
{
    sally::viewer::ConfigViewerValues& config = QtViewerConfiguration();
    if (config.savePosition)
    {
        const QRect r = isMaximized() || isMinimized() ? normalGeometry() : geometry();
        config.placement = sally::viewer::ViewerPlacement{r.left(), r.top(), r.left() + r.width(), r.top() + r.height(),
                                                          isMaximized() ? 3 : 1};
    }
    config.defViewMode = defViewMode_;
    config.wrapText = wrap_;
    KeepFindOptions(find_);
    EndDrag();
    if (search_ != nullptr)
        search_->canceled = true;
    if (wait_ != nullptr)
        wait_->close();
    QToolTip::hideText();
    if (QWidget* owner = parentWidget(); owner != nullptr && isActiveWindow())
        (opener_ != nullptr && opener_->isVisible() ? opener_.data() : owner->window())->activateWindow();
    QWidget::closeEvent(event);
}

void QtViewerWindow::Arrange()
{
    const int s = context_.scrollWidth;
    const int textWidth = std::max(0, width() - s), textHeight = std::max(0, height() - context_.menuHeight - s);
    menuBand_->setGeometry(0, 0, width(), context_.menuHeight);
    if (menuBar_ != nullptr)
        menuBar_->setGeometry(0, 0, width(), context_.menuHeight);
    textArea_->setGeometry(0, context_.menuHeight, textWidth, textHeight);
    vertical_->setGeometry(textWidth, context_.menuHeight, s, textHeight);
    horizontal_->setGeometry(0, context_.menuHeight + textHeight, textWidth, s);
    corner_->setGeometry(textWidth, context_.menuHeight + textHeight, s, s);
}

void QtViewerWindow::resizeEvent(QResizeEvent*)
{
    Arrange();
    text_.SetWindowRows(WindowRows());
    Relayout();
    if (hex_)
        hexView_.seekY = std::min(hexView_.seekY, sally::viewer::HexView::MaxSeekY(text_.Size(), sally::viewer::CodePageView::FullRows(PaintedRows())));
    Changed();
}

bool QtViewerWindow::Move(Command command)
{
    const int painted = PaintedRows(), columns = Columns();
    const std::int64_t size = text_.Size();
    if (path_.empty())
        return false;
    if (hex_)
    {
        switch (command)
        {
        case Command::LineUp: return hexView_.LineUp();
        case Command::LineDown: return hexView_.LineDown(size, painted);
        case Command::PageUp: return hexView_.PageUp(size, painted);
        case Command::PageDown: return hexView_.PageDown(size, painted);
        case Command::Begin: return hexView_.Begin();
        case Command::End: return hexView_.End(size, painted);
        case Command::Left: return hexView_.Left(columns, false);
        case Command::FastLeft: return hexView_.Left(columns, true);
        case Command::Right: return hexView_.Right(size, columns, false);
        case Command::FastRight: return hexView_.Right(size, columns, true);
        }
        return false;
    }
    switch (command)
    {
    case Command::LineUp:
        CheckLongLine(view_.seekY, 2, true);
        return !hex_ && view_.LineUp(text_);
    case Command::LineDown: return view_.LineDown(text_, painted);
    case Command::PageUp:
        CheckLongLine(view_.seekY, std::max(2, sally::viewer::CodePageView::FullRows(painted)), true);
        return !hex_ && view_.PageUp(text_, painted);
    case Command::PageDown: return view_.PageDown(text_, painted);
    case Command::Begin:
    {
        const bool moved = view_.Begin();
        view_.seekY = text_.Start();
        return moved;
    }
    case Command::End: return view_.End(text_, painted);
    case Command::Left: return view_.Left(columns, false);
    case Command::FastLeft: return view_.Left(columns, true);
    case Command::Right: return view_.Right(text_, painted, columns, false);
    case Command::FastRight: return view_.Right(text_, painted, columns, true);
    }
    return false;
}

void QtViewerWindow::ChangeType(bool hex)
{
    const std::int64_t oldSeekY = SeekY();
    hex_ = hex;
    const int painted = PaintedRows();
    if (hex_)
    {
        hexView_ = {};
        hexView_.seekY = sally::viewer::NewHexSeekY(oldSeekY, text_.Size(), painted);
    }
    else
    {
        Relayout();
        view_ = {};
        CheckLongLine(text_.Size(), sally::viewer::CodePageView::FullRows(painted), true);
        if (hex_)
            return;
        view_.seekY = sally::viewer::NewTextSeekY(oldSeekY, text_, painted);
        CheckLongLine(view_.seekY, 0, false);
        if (hex_)
            return;
    }
    Changed();
}

void QtViewerWindow::ToHex()
{
    forceTextMode_ = false;
    if (!path_.empty() && !hex_)
        ChangeType(true);
}

void QtViewerWindow::ToText()
{
    forceTextMode_ = false;
    if (!path_.empty() && hex_)
        ChangeType(false);
}

void QtViewerWindow::Wrap()
{
    if (path_.empty() || hex_)
        return;
    wrap_ = !wrap_;
    ChangeType(false);
}

void QtViewerWindow::CheckLongLine(std::int64_t seek, int rows, bool backward)
{
    if (hex_ || paintBlocked_ || !canSwitchToHex_ || forceTextMode_)
        return;
    const bool met = backward ? sally::viewer::BackwardMeetsLongLine(text_, seek, rows)
                              : sally::viewer::ForwardMeetsLongLine(text_, view_.seekY, PaintedRows());
    if (met)
        OfferHex();
}

void QtViewerWindow::OfferHex()
{
    if (!canSwitchQuietlyToHex_)
        canSwitchToHex_ = false;
    if (canSwitchQuietlyToHex_)
    {
        canSwitchQuietlyToHex_ = false;
        ChangeType(true);
        return;
    }
    paintBlocked_ = true;
    if (textArea_ != nullptr)
        textArea_->update();
    QPointer<QtViewerWindow> alive(this);
    QtMessageBox::Start(context_.title, context_.longLine, QtSystemIcon::Question, QtControls(), this,
                        [alive](int answer) {
                            if (alive.isNull())
                                return;
                            alive->paintBlocked_ = false;
                            if (answer == 6)
                                alive->ToHex();
                            else
                            {
                                alive->forceTextMode_ = true;
                                alive->Changed();
                            }
                        },
                        QtMessageBoxButtons::YesNo);
}

void QtViewerWindow::keyPressEvent(QKeyEvent* event)
{
    const Qt::KeyboardModifiers mods = event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier);
    const bool ctrl = mods & Qt::ControlModifier, shift = mods & Qt::ShiftModifier, alt = mods & Qt::AltModifier;
    if (search_ != nullptr)
    {
        if (event->key() == Qt::Key_Escape)
            search_->canceled = true;
        return;
    }
    if (event->key() == Qt::Key_Shift)
        changingSelWithShiftKey_ = false;
    if (!dialogOpen_ && !mouseDrag_ && !QWidget::mouseGrabber() &&
        !(event->key() >= Qt::Key_Home && event->key() <= Qt::Key_PageDown) &&
        event->key() != Qt::Key_Escape && event->key() != Qt::Key_Tab && event->key() != Qt::Key_Menu &&
        !(event->key() == Qt::Key_F4 && alt) && !(event->key() == Qt::Key_F10 && shift))
        if (auto* frame = dynamic_cast<QtMainFrame*>(parentWidget()))
            if (const auto mapped = frame->WindowShortcut(L"core.viewer", *event))
            {
                if (*mapped && CommandEnabled(*mapped, true))
                    Run(*mapped);
                return;
            }
    if (shift && !alt && !ctrl &&
        (event->key() == Qt::Key_Left || event->key() == Qt::Key_Right || event->key() == Qt::Key_Home ||
         event->key() == Qt::Key_End || event->key() == Qt::Key_Up || event->key() == Qt::Key_Down))
    {
        if (startSelection_ == endSelection_ || mouseDrag_ || hex_ || path_.empty())
            return;
        using sally::viewer::SelectKey;
        const SelectKey key = event->key() == Qt::Key_Left    ? SelectKey::Left
                              : event->key() == Qt::Key_Right ? SelectKey::Right
                              : event->key() == Qt::Key_Home  ? SelectKey::Home
                              : event->key() == Qt::Key_End   ? SelectKey::End
                              : event->key() == Qt::Key_Up    ? SelectKey::Up
                                                              : SelectKey::Down;
        const std::int64_t oldEnd = endSelection_;
        if (!sally::viewer::ExtendSelection(text_, view_, textArea_->height() / charHeight_, Columns(), startSelection_,
                                            endSelection_, endSelectionPrefX_, key))
            return;
        if (oldEnd != endSelection_)
            changingSelWithShiftKey_ = true;
        selectionIsFindResult_ = false;
        lastFindSeekY_ = -1;
        lastFindOffset_ = 0;
        findOffset_ = endSelection_ != -1 ? endSelection_ : 0;
        Changed();
        return;
    }
    unsigned command = 0;
    switch (event->key())
    {
    case Qt::Key_Escape: command = !mods ? CM_EXIT : 0; break;
    case Qt::Key_F1: command = !mods ? CM_VIEWERHLP_INTRO : 0; break;
    case Qt::Key_F2: command = !mods ? CM_WRAPED : 0; break;
    case Qt::Key_F3:
        command = !mods ? CM_FINDNEXT : mods == Qt::ShiftModifier ? CM_FINDPREV : mods == Qt::ControlModifier ? CM_FINDSET : 0;
        break;
    case Qt::Key_F6: command = !mods ? CM_FINDNEXT : mods == Qt::ShiftModifier ? CM_FINDPREV : 0; break;
    case Qt::Key_F7: command = !mods ? CM_FINDSET : 0; break;
    case Qt::Key_F8: command = !mods ? CM_NEXTCODING : mods == Qt::ShiftModifier ? CM_PREVCODING : 0; break;
    case Qt::Key_F4: command = !mods ? CM_TO_HEX : 0; break;
    case Qt::Key_F5: command = !mods ? CM_TO_TEXT : 0; break;
    case Qt::Key_F11: command = !mods ? CM_VIEW_FULLSCREEN : 0; break;
    case Qt::Key_Insert: command = mods == Qt::ControlModifier ? CM_COPYTOCLIP : 0; break;
    case Qt::Key_Backspace:
        command = !mods ? CM_PREVFILE : mods == Qt::ControlModifier ? CM_PREVSELFILE : mods == Qt::ShiftModifier ? CM_FIRSTFILE : 0;
        break;
    case Qt::Key_Space:
        command = !mods ? CM_NEXTFILE : mods == Qt::ControlModifier ? CM_NEXTSELFILE : mods == Qt::ShiftModifier ? CM_LASTFILE : 0;
        break;
    case Qt::Key_Home:
    case Qt::Key_End:
        if (ctrl && shift && !alt)
        {
            if (startSelection_ == endSelection_ || mouseDrag_)
                return;
            endSelectionPrefX_ = -1;
            const std::int64_t end = event->key() == Qt::Key_Home ? 0 : text_.Size();
            if (endSelection_ != end)
                changingSelWithShiftKey_ = true;
            endSelection_ = end;
            selectionIsFindResult_ = false;
            lastFindSeekY_ = -1;
            lastFindOffset_ = 0;
            findOffset_ = endSelection_;
            Move(event->key() == Qt::Key_Home ? Command::Begin : Command::End);
            Changed();
            return;
        }
        break;
    default:
        if (mods == Qt::ControlModifier)
            switch (event->key())
            {
            case Qt::Key_A: command = CM_SELECTALLTEXT; break;
            case Qt::Key_C: command = CM_COPYTOCLIP; break;
            case Qt::Key_F: command = CM_FINDSET; break;
            case Qt::Key_G: command = CM_GOTOOFFSET; break;
            case Qt::Key_L:
            case Qt::Key_N: command = CM_FINDNEXT; break;
            case Qt::Key_P: command = CM_FINDPREV; break;
            case Qt::Key_H: command = CM_TO_HEX; break;
            case Qt::Key_T: command = CM_TO_TEXT; break;
            case Qt::Key_W: command = CM_WRAPED; break;
            case Qt::Key_O: command = CM_OPENFILE; break;
            case Qt::Key_R: command = CM_REREADFILE; break;
            case Qt::Key_S: command = CM_COPYTOFILE; break;
            default: break;
            }
        break;
    }
    if (command != 0)
    {
        if (menuBar_ != nullptr)
            menuBar_->CommandShortcutUsed();
        Run(command);
        return;
    }
    bool moved = false;
    switch (event->key())
    {
    case Qt::Key_Up:
        if (!mods)
            moved = Move(Command::LineUp);
        break;
    case Qt::Key_Down:
        if (!mods)
            moved = Move(Command::LineDown);
        break;
    case Qt::Key_Left:
        if (!shift && !alt)
            moved = Move(ctrl ? Command::FastLeft : Command::Left);
        break;
    case Qt::Key_Right:
        if (!shift && !alt)
            moved = Move(ctrl ? Command::FastRight : Command::Right);
        break;
    case Qt::Key_PageDown:
        if (!shift && !alt)
            moved = Move(ctrl ? Command::End : Command::PageDown);
        break;
    case Qt::Key_PageUp:
        if (!shift && !alt)
            moved = Move(ctrl ? Command::Begin : Command::PageUp);
        break;
    case Qt::Key_Home:
        if (!shift && !alt)
            moved = Move(Command::Begin);
        break;
    case Qt::Key_End:
        if (!shift && !alt)
            moved = Move(Command::End);
        break;
    default:
        QWidget::keyPressEvent(event);
        return;
    }
    if (moved)
    {
        resetFindOffset_ = true;
        Changed();
    }
}

void QtViewerWindow::keyReleaseEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Shift && changingSelWithShiftKey_)
    {
        changingSelWithShiftKey_ = false;
        if (AutoCopySelection && startSelection_ != endSelection_)
            CopyToClipboard();
    }
    QWidget::keyReleaseEvent(event);
}

void QtViewerWindow::wheelEvent(QWheelEvent* event)
{
    event->accept();
    if (path_.empty())
        return;
    const Qt::KeyboardModifiers mods = event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier);
    const int pageHeight = std::max(1, textArea_->height() / charHeight_);
    const int pageWidth = std::max(1, Columns());
    bool moved = false;
    auto sideways = [&](int zDelta, int perNotch, bool tilt) {
        const int step = std::max(1, std::min(perNotch, pageWidth - 1));
        const int chars = PaneWheelLines(hWheelAccumulator_, zDelta, step);
        if (chars == 0)
            return;
        const bool left = tilt ? zDelta < 0 : zDelta > 0;
        if (std::abs(chars) < std::abs(pageWidth - 1))
            for (int i = 0; i < std::abs(chars); i++)
                moved = Move(left ? Command::Left : Command::Right) || moved;
        else
            moved = Move(left ? Command::FastLeft : Command::FastRight) || moved;
    };
    const int delta = event->angleDelta().y();
    if (delta != 0 && mods == Qt::NoModifier)
    {
        if ((delta < 0 && wheelAccumulator_ > 0) || (delta > 0 && wheelAccumulator_ < 0))
            hWheelAccumulator_ = 0;
        const int step = std::max(1, std::min(context_.wheelScrollLines, pageHeight - 1));
        const int lines = PaneWheelLines(wheelAccumulator_, delta, step);
        if (std::abs(lines) > pageHeight - 1)
            moved = Move(delta > 0 ? Command::PageUp : Command::PageDown);
        else
            for (int i = 0; i < std::abs(lines); i++)
                moved = Move(delta > 0 ? Command::LineUp : Command::LineDown) || moved;
    }
    else if (delta != 0 && mods == Qt::ShiftModifier)
        sideways(delta, context_.wheelScrollLines, false);
    if (const int tilt = -event->angleDelta().x(); tilt != 0)
        sideways(tilt, context_.wheelScrollChars, true);
    if (moved)
    {
        resetFindOffset_ = true;
        Changed();
    }
}

std::wstring QtViewerWindow::Text(std::uint32_t id) const
{
    const std::wstring* text = context_.catalog != nullptr ? context_.catalog->FindStringPointer(id) : nullptr;
    return text != nullptr ? *text : std::wstring();
}

std::int64_t QtViewerWindow::ViewSize() const
{
    const int painted = PaintedRows();
    if (hex_)
        return sally::viewer::HexView::ViewSize(text_.Size(), hexView_.seekY, painted);
    std::int64_t size = 0;
    const int top = text_.RowAt(view_.seekY);
    for (int i = 0; top >= 0 && i < painted - 1 && static_cast<size_t>(top + i) < text_.Rows().size(); i++)
    {
        const auto& r = text_.Rows()[static_cast<size_t>(top + i)];
        if (r.next == r.begin)
            break;
        size += r.next - r.begin;
    }
    return size;
}

namespace
{
std::vector<QtMenuPopupRow> CatalogRows(const std::vector<SalLangMenuItem>& items)
{
    std::vector<QtMenuPopupRow> rows;
    for (const SalLangMenuItem& item : items)
    {
        QtMenuPopupRow row;
        row.separator = item.Type == SalLangMenuItem::Kind::Separator;
        row.submenu = item.Type == SalLangMenuItem::Kind::Popup;
        row.text = item.Text;
        row.id = item.Id;
        if (row.submenu)
            row.children = CatalogRows(item.Items);
        rows.push_back(std::move(row));
    }
    return rows;
}
}

void QtViewerWindow::BuildMenuBar()
{
    if (!context_.menuBar || context_.catalog == nullptr)
        return;
    const SalLangMenu* menu = context_.catalog->FindMenu(IDM_VIEWERMENU);
    if (menu == nullptr)
        return;
    std::vector<std::wstring> labels;
    std::vector<std::vector<QtMenuPopupRow>> popups;
    for (const SalLangMenuItem& item : menu->Items)
        if (item.Type == SalLangMenuItem::Kind::Popup)
        {
            labels.push_back(item.Text);
            popups.push_back(CatalogRows(item.Items));
        }
    if (!popups.empty() && dynamic_cast<QtMainFrame*>(parentWidget()))
    {
        popups.front().emplace_back().separator = true;
        auto& palette = popups.front().emplace_back();
        palette.id = CM_COMMAND_PALETTE;
        palette.text = Text(IDS_ACTION_PALETTE);
    }
    std::vector<QtMenuPopupRow> convert;
    auto add = [&](unsigned id, std::uint32_t text) {
        QtMenuPopupRow row;
        row.id = id;
        if (id == 0)
            row.separator = true;
        else
            row.text = Text(text);
        convert.push_back(row);
    };
    add(CM_RECOGNIZE_CODEPAGE, IDS_VIEWERAUTOCODING);
    add(0, 0);
    {
        QtMenuPopupRow none;
        none.id = CM_CODING_MIN;
        none.text = Text(IDS_VIEWERNONECODING);
        none.radio = true;
        convert.push_back(none);
        for (int i = 0; i < codeTables_->Count(); i++)
        {
            const sally::viewer::CodeTableRow& table = codeTables_->rows[static_cast<size_t>(i)];
            if (CM_CODING_MIN + i + 1 > CM_CODING_MAX)
                break;
            QtMenuPopupRow row;
            if (table.separator)
            {
                if (i == codeTables_->Count() - 1)
                    continue;
                row.separator = true;
            }
            else
            {
                row.id = static_cast<unsigned>(CM_CODING_MIN + i + 1);
                row.text = table.name;
                row.radio = true;
            }
            convert.push_back(row);
        }
    }
    add(0, 0);
    add(CM_SETDEFAULT_CODING, IDS_VIEWERSETDEFAULTCODING);
    add(CM_NEXTCODING, IDS_VIEWERNEXTCODING);
    add(CM_PREVCODING, IDS_VIEWERPREVIOUSCODING);
    const size_t at = std::min<size_t>(ConvertMenuIndex, labels.size());
    labels.insert(labels.begin() + static_cast<std::ptrdiff_t>(at), Text(IDS_VIEWERCODINGMENU));
    popups.insert(popups.begin() + static_cast<std::ptrdiff_t>(at), convert);
    menuBar_ = context_.menuBar(labels, popups, this);
    if (menuBar_ == nullptr)
        return;
    menuBar_->setObjectName("viewerMenuBar");
    QPointer<QtViewerWindow> self(this);
    menuBar_->SetChosen([self](unsigned command) {
        if (self != nullptr)
            self->Run(command);
    });
    menuBar_->SetCommandEnabled([self](unsigned command, bool original) {
        return self != nullptr ? self->CommandEnabled(command, original) : original;
    });
    menuBar_->SetPreparePopups([self](std::vector<QtMenuPopupRow>& rows) {
        if (self != nullptr)
            self->PrepareRows(rows);
    });
    menuBar_->show();
    menuBar_->raise();
}

void QtViewerWindow::AttachActions(QtDialogHost& dialog, const std::wstring& context)
{
    if (auto* frame = dynamic_cast<QtMainFrame*>(parentWidget()))
    {
        const auto identity = QtFileObjectKey(path_);
        frame->AttachDialogActions(dialog, menuBar_, context, [this, identity, path = path_]
                                   { return isVisible() && dialogOpen_ && path == path_ && QtFileObjectKey(path_) == identity; });
    }
}

bool QtViewerWindow::CommandEnabled(unsigned command, bool original) const
{
    const bool file = !path_.empty();
    switch (command)
    {
    case CM_COPYTOCLIP: return file && startSelection_ != endSelection_;
    case CM_REREADFILE:
    case CM_FINDSET:
    case CM_FINDNEXT:
    case CM_FINDPREV:
    case CM_SELECTALLTEXT:
    case CM_COPYTOFILE:
    case CM_GOTOOFFSET: return file;
    case CM_WRAPED: return !hex_;
    case CM_PREVFILE:
    case CM_NEXTFILE:
    case CM_PREVSELFILE:
    case CM_NEXTSELFILE:
    case CM_FIRSTFILE:
    case CM_LASTFILE: return OtherFileAvailable(command);
    default: return original;
    }
}

void QtViewerWindow::PrepareRows(std::vector<QtMenuPopupRow>& rows) const
{
    if (auto* frame = dynamic_cast<QtMainFrame*>(parentWidget()))
        frame->WindowShortcutHints(L"core.viewer", rows);
    int defaultCode = 0;
    if (!codeTables_->CodeType(defaultConvert_, defaultCode))
        defaultCode = 0;
    for (QtMenuPopupRow& row : rows)
    {
        switch (row.id)
        {
        case CM_VIEW_AUTOSEL: row.checked = defViewMode_ == 0; break;
        case CM_TO_HEX:
            row.radio = true;
            row.checked = hex_;
            break;
        case CM_TO_TEXT:
            row.radio = true;
            row.checked = !hex_;
            break;
        case CM_WRAPED: row.checked = wrap_; break;
        case CM_VIEW_FULLSCREEN: row.checked = isMaximized(); break;
        case CM_VIEWER_AUTOCOPY: row.checked = AutoCopySelection; break;
        case CM_VIEWER_CONFIG: break;
        case CM_RECOGNIZE_CODEPAGE: row.checked = codePageAutoSelect_; break;
        default:
            if (row.id >= CM_CODING_MIN && row.id <= CM_CODING_MAX)
            {
                row.radio = true;
                row.checked = row.id == CM_CODING_MIN + static_cast<unsigned>(codeType_);
                row.isDefault = !codePageAutoSelect_ && row.id == CM_CODING_MIN + static_cast<unsigned>(defaultCode);
            }
            break;
        }
        row.unavailable = !row.separator && !row.submenu && !CommandEnabled(row.id, !row.unavailable);
        if (row.submenu)
            PrepareRows(row.children);
    }
}

std::vector<QtMenuPopupRow> QtViewerWindow::ContextRows() const
{
    std::vector<QtMenuPopupRow> rows;
    if (context_.catalog == nullptr)
        return rows;
    if (const SalLangMenu* menu = context_.catalog->FindMenu(IDM_VIEWERCONTEXTMENU); menu != nullptr && !menu->Items.empty())
        rows = CatalogRows(menu->Items.front().Items);
    PrepareRows(rows);
    return rows;
}

void QtViewerWindow::Run(unsigned command)
{
    if (dialogOpen_ || search_ != nullptr)
        return;
    switch (command)
    {
    case CM_COMMAND_PALETTE:
    {
        auto* frame = dynamic_cast<QtMainFrame*>(parentWidget());
        if (!frame || mouseDrag_)
            return;
        const auto state = [this]
        {
            return std::make_tuple(path_, startSelection_, endSelection_, SeekY(), OriginX(), hex_, codeType_, wrap_,
                                   defViewMode_, codePageAutoSelect_, isMaximized());
        };
        const auto original = state();
        const auto identity = QtFileObjectKey(path_);
        frame->OpenWindowPalette(this, L"core.viewer", [this, state, original, identity]
                                 { return !dialogOpen_ && !search_ && !mouseDrag_ && state() == original &&
                                          (path_.empty() || QtFileObjectKey(path_) == identity); }, [this](unsigned id)
                                 { return CommandEnabled(id, true); }, [this](unsigned id)
                                 { Run(id); });
        return;
    }
    case CM_VIEWERHLP_INTRO:
    case CM_VIEWERHLP_KEYBOARD:
        if (auto* frame = dynamic_cast<QtMainFrame*>(parentWidget()))
            frame->HelpCommand(command);
        return;
    case CM_EXIT: close(); return;
    case CM_WRAPED:
        if (!mouseDrag_)
            Wrap();
        return;
    case CM_TO_HEX:
        if (!mouseDrag_)
            ToHex();
        return;
    case CM_TO_TEXT:
        if (!mouseDrag_)
            ToText();
        return;
    case CM_FINDSET:
    case CM_FINDNEXT:
    case CM_FINDPREV: Find(command); return;
    case CM_GOTOOFFSET: GoToOffset(); return;
    case CM_COPYTOCLIP: CopyToClipboard(); return;
    case CM_COPYTOFILE: CopyToFile(); return;
    case CM_OPENFILE: OpenOther(); return;
    case CM_PREVFILE:
    case CM_NEXTFILE:
    case CM_PREVSELFILE:
    case CM_NEXTSELFILE:
    case CM_FIRSTFILE:
    case CM_LASTFILE: OtherFile(command); return;
    case CM_SELECTALLTEXT: SelectAll(); return;
    case CM_VIEW_FULLSCREEN: FullScreen(); return;
    case CM_VIEWER_AUTOCOPY: AutoCopySelection = !AutoCopySelection; return;
    case CM_VIEW_AUTOSEL:
        defViewMode_ = defViewMode_ == 0 ? (hex_ ? 2 : 1) : 0;
        return;
    case CM_VIEW_SETDEFAULT: defViewMode_ = hex_ ? 2 : 1; return;
    case CM_VIEWER_CONFIG:
        if (context_.configure)
            context_.configure();
        return;
    case CM_REREADFILE:
        if (mouseDrag_ || path_.empty())
            return;
        forceTextMode_ = false;
        LoadFile(path_, Load::Reread);
        return;
    case CM_RECOGNIZE_CODEPAGE:
        codePageAutoSelect_ = !codePageAutoSelect_;
        defaultConvert_.clear();
        return;
    case CM_SETDEFAULT_CODING:
        codePageAutoSelect_ = false;
        if (!codeTables_->CodeName(codeType_, Text(IDS_VIEWERNONECODING), defaultConvert_))
            defaultConvert_.clear();
        return;
    case CM_NEXTCODING:
    case CM_PREVCODING:
    {
        if (command == CM_NEXTCODING && mouseDrag_)
            return;
        int codeType = codeType_;
        if (command == CM_NEXTCODING)
            codeTables_->Next(codeType);
        else
            codeTables_->Previous(codeType);
        if (command == CM_PREVCODING)
            codeType_ = codeType;
        if (mouseDrag_)
            return;
        Run(static_cast<unsigned>(CM_CODING_MIN + codeType));
        return;
    }
    default:
        if (command >= static_cast<unsigned>(CM_CODING_MIN) && command <= static_cast<unsigned>(CM_CODING_MAX))
        {
            const int codeType = static_cast<int>(command) - CM_CODING_MIN;
            if (mouseDrag_ || !codeTables_->Valid(codeType))
                return;
            SetCodeType(codeType);
            if (!path_.empty())
                LoadFile(path_, Load::Reread);
        }
        return;
    }
}

void QtViewerWindow::FullScreen()
{
    if (isMaximized())
        showNormal();
    else
        showMaximized();
}

void QtViewerWindow::SelectionChanged()
{
    if (textArea_ != nullptr)
        textArea_->update();
    const sally::viewer::SelectionSpan sel = sally::viewer::NormalizedSelection(startSelection_, endSelection_);
    setProperty("selectionStart", static_cast<qlonglong>(sel.start));
    setProperty("selectionEnd", static_cast<qlonglong>(sel.end));
}

void QtViewerWindow::SelectAll()
{
    if (mouseDrag_)
        return;
    startSelection_ = text_.Start();
    endSelection_ = text_.Size();
    selectionIsFindResult_ = false;
    SelectionChanged();
    if (AutoCopySelection && startSelection_ != endSelection_)
        CopyToClipboard();
}

std::vector<std::uint8_t> QtViewerWindow::SelectedBytes(std::int64_t limit) const
{
    const sally::viewer::SelectionSpan sel = sally::viewer::NormalizedSelection(startSelection_, endSelection_);
    const std::int64_t end = limit > 0 ? std::min(sel.end, sel.start + limit) : sel.end;
    if (sel.Empty() || sel.start >= text_.Size())
        return {};
    return text_.Read(sel.start, std::min(end, text_.Size()) - sel.start);
}

void QtViewerWindow::CopyToClipboard()
{
    if (mouseDrag_ || startSelection_ == endSelection_ || dialogOpen_)
        return;
    const sally::viewer::SelectionSpan sel = sally::viewer::NormalizedSelection(startSelection_, endSelection_);
    const std::int64_t bytes = sel.end - sel.start;
    if (bigSelection_.NeedsAsking(bytes))
    {
        dialogOpen_ = true;
        QPointer<QtViewerWindow> alive(this);
        QtMessageBox::Start(context_.title, Text(IDS_VIEWER_BLOCKTOOBIG), QtSystemIcon::Question, QtControls(), this,
                            [alive](int answer) {
                                if (alive == nullptr)
                                    return;
                                alive->dialogOpen_ = false;
                                const sally::viewer::BigSelectionAnswer a = answer == 6   ? sally::viewer::BigSelectionAnswer::Yes
                                                                            : answer == 7 ? sally::viewer::BigSelectionAnswer::No
                                                                                          : sally::viewer::BigSelectionAnswer::Cancel;
                                if (alive->bigSelection_.Answer(a))
                                    alive->CopySelection();
                            },
                            QtMessageBoxButtons::YesNoCancel);
        return;
    }
    if (bigSelection_.Allowed(bytes))
        CopySelection();
}

void QtViewerWindow::CopySelection()
{
    if (startSelection_ == endSelection_)
        return;
    const std::vector<std::uint8_t> bytes = SelectedBytes(0);
    std::wstring text;
    if (text_.Decoded())
        text = Sally::Unicode::DecodeBytes(text_.Encoding(), bytes.data(), bytes.size(), 0, true).Text;
    else
        text = DecodeCodePage(bytes.data(), bytes.size());
    std::replace(text.begin(), text.end(), L'\0', L' ');
    QGuiApplication::clipboard()->setText(QString::fromStdWString(text));
    setProperty("copies", ++copies_);
}

namespace
{
std::wstring NativePath(const QString& chosen)
{
    return QDir::toNativeSeparators(QFileInfo(chosen).absoluteFilePath()).toStdWString();
}

std::wstring Folder(const std::wstring& path)
{
    const size_t slash = path.find_last_of(L"/\\");
    return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash == 0 ? 1 : slash);
}
}

void QtViewerWindow::CopyToFile()
{
    if (mouseDrag_ || path_.empty() || dialogOpen_)
        return;
    auto* chooser = new QFileDialog(this, QString::fromStdWString(Text(IDS_VIEWERCOPYTOFILE)));
    QtFitFileDialogColumns(chooser);
    chooser->setObjectName(QStringLiteral("viewerCopyToFile"));
    chooser->setProperty("title", QString::fromStdWString(Text(IDS_VIEWERCOPYTOFILE)));
    chooser->setAttribute(Qt::WA_DeleteOnClose);
    chooser->setAcceptMode(QFileDialog::AcceptSave);
    chooser->setFileMode(QFileDialog::AnyFile);
    chooser->setOption(QFileDialog::DontConfirmOverwrite);
    chooser->selectFile(QString::fromStdWString(path_));
    dialogOpen_ = true;
    QPointer<QtViewerWindow> self(this);
    connect(chooser, &QFileDialog::finished, this, [self](int result) {
        if (self == nullptr)
            return;
        if (result != QFileDialog::Accepted)
            self->dialogOpen_ = false;
        self->activateWindow();
    });
    connect(chooser, &QFileDialog::fileSelected, this, [self](const QString& chosen) {
        if (self == nullptr)
            return;
        self->dialogOpen_ = false;
        const std::wstring file = NativePath(chosen);
        const QFileInfo info(chosen);
        auto again = [self] {
            if (self != nullptr)
                QTimer::singleShot(0, self, [self] { self->CopyToFile(); });
        };
        if (info.isDir())
        {
            self->dialogOpen_ = true;
            QtMessageBox::Start(self->Text(IDS_ERRORTITLE), self->Text(IDS_NAMEALREADYUSEDFORDIR), QtSystemIcon::Exclamation,
                                QtControls(), self, [self, again](int) {
                                    if (self != nullptr)
                                        self->dialogOpen_ = false;
                                    again();
                                });
            return;
        }
        if (info.exists() || info.isSymLink())
        {
            std::wstring message = self->Text(IDS_FILEALREADYEXIST);
            if (const size_t at = message.find(L"%s"); at != std::wstring::npos)
                message.replace(at, 2, file);
            self->dialogOpen_ = true;
            QtMessageBox::Start(self->context_.title, message, QtSystemIcon::Question, QtControls(), self,
                                [self, again, file](int answer) {
                                    if (self == nullptr)
                                        return;
                                    self->dialogOpen_ = false;
                                    if (answer == 7)
                                        again();
                                    else if (answer == 6)
                                        self->WriteCopy(file, true);
                                },
                                QtMessageBoxButtons::YesNoCancel);
            return;
        }
        self->WriteCopy(file, false);
    });
    chooser->open();
}

void QtViewerWindow::WriteCopy(const std::wstring& file, bool exists)
{
    const sally::viewer::SelectionSpan sel = sally::viewer::NormalizedSelection(startSelection_, endSelection_);
    const std::int64_t start = sel.Empty() ? 0 : sel.start, end = sel.Empty() ? text_.Size() : std::min(sel.end, text_.Size());
    const QString target = QString::fromStdWString(file);
    QString temporary = target;
    auto error = [this](const QString& text) {
        QtMessageBox::Start(Text(IDS_ERRORTITLE), text.toStdWString(), QtSystemIcon::Exclamation, QtControls(), this);
    };
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    if (exists)
    {
        QTemporaryFile tmp(QFileInfo(target).absolutePath() + QStringLiteral("/salXXXXXX"));
        tmp.setAutoRemove(false);
        if (!tmp.open())
        {
            QGuiApplication::restoreOverrideCursor();
            error(tmp.errorString());
            return;
        }
        temporary = tmp.fileName();
    }
    QFile out(temporary);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        QGuiApplication::restoreOverrideCursor();
        if (exists)
            QFile::remove(temporary);
        error(out.errorString());
        return;
    }
    std::int64_t off = start;
    bool written = true;
    while (off < end)
    {
        const std::vector<std::uint8_t> bytes = text_.Read(off, std::min<std::int64_t>(sally::viewer::ViewerFileBuffer::BufferSize, end - off));
        if (bytes.empty() || text_.Failed())
            break;
        if (out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<qint64>(bytes.size())) != static_cast<qint64>(bytes.size()))
        {
            written = false;
            QGuiApplication::restoreOverrideCursor();
            error(out.errorString());
            QGuiApplication::setOverrideCursor(Qt::WaitCursor);
            break;
        }
        off += static_cast<std::int64_t>(bytes.size());
    }
    out.close();
    if (!written || off != end || text_.Failed())
        QFile::remove(temporary);
    else if (exists)
    {
        const QFileDevice::Permissions permissions = QFile::permissions(target);
        const bool setWritable = !(permissions & QFileDevice::WriteUser);
        if (setWritable)
            QFile::setPermissions(target, permissions | QFileDevice::WriteUser);
        QFile old(target);
        if (old.remove())
        {
            if (!QFile::rename(temporary, target))
                error(QFile(temporary).errorString());
        }
        else
        {
            if (setWritable)
                QFile::setPermissions(target, permissions);
            QFile::remove(temporary);
            error(old.errorString());
        }
    }
    QGuiApplication::restoreOverrideCursor();
    if (context_.pathChanged)
        context_.pathChanged(Folder(file));
    CheckReadFailure();
}

void QtViewerWindow::OpenOther()
{
    if (mouseDrag_ || dialogOpen_)
        return;
    auto* chooser = new QFileDialog(this);
    QtFitFileDialogColumns(chooser);
    chooser->setObjectName(QStringLiteral("viewerOpen"));
    chooser->setAttribute(Qt::WA_DeleteOnClose);
    chooser->setAcceptMode(QFileDialog::AcceptOpen);
    chooser->setFileMode(QFileDialog::ExistingFile);
    const std::wstring folder = Folder(path_);
    if (!folder.empty())
        chooser->setDirectory(QString::fromStdWString(folder));
    chooser->setProperty("folder", QString::fromStdWString(folder));
    dialogOpen_ = true;
    QPointer<QtViewerWindow> self(this);
    connect(chooser, &QFileDialog::finished, this, [self](int) {
        if (self == nullptr)
            return;
        self->dialogOpen_ = false;
        self->activateWindow();
    });
    connect(chooser, &QFileDialog::fileSelected, this, [self](const QString& chosen) {
        if (self == nullptr)
            return;
        self->dialogOpen_ = false;
        self->LoadFile(NativePath(chosen), Load::Open);
    });
    chooser->open();
}

namespace
{
sally::viewer::OtherFileStep StepOf(unsigned command)
{
    switch (command)
    {
    case CM_PREVFILE: return sally::viewer::OtherFileStep::Previous;
    case CM_NEXTSELFILE: return sally::viewer::OtherFileStep::NextSelected;
    case CM_PREVSELFILE: return sally::viewer::OtherFileStep::PreviousSelected;
    case CM_FIRSTFILE: return sally::viewer::OtherFileStep::First;
    case CM_LASTFILE: return sally::viewer::OtherFileStep::Last;
    default: return sally::viewer::OtherFileStep::Next;
    }
}
}

void QtViewerWindow::OtherFile(unsigned command)
{
    if (mouseDrag_ || path_.empty() || !context_.otherFile)
        return;
    int index = lastFileIndex_;
    std::wstring next;
    if (!context_.otherFile(StepOf(command), path_, index, next))
        return;
    LoadFile(next, Load::Open);
    lastFileIndex_ = index;
}

bool QtViewerWindow::OtherFileAvailable(unsigned command) const
{
    if (path_.empty() || !context_.otherFile)
        return false;
    int index = lastFileIndex_;
    std::wstring next;
    if (command == CM_FIRSTFILE || command == CM_LASTFILE)
        return context_.otherFile(sally::viewer::OtherFileStep::First, path_, index, next);
    return context_.otherFile(StepOf(command), path_, index, next);
}

bool QtViewerWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == wait_ && event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape)
    {
        if (search_ != nullptr)
            search_->canceled = true;
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void QtViewerWindow::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData() != nullptr && event->mimeData()->hasUrls())
        for (const QUrl& url : event->mimeData()->urls())
            if (url.isLocalFile())
            {
                event->acceptProposedAction();
                return;
            }
    event->ignore();
}

void QtViewerWindow::dropEvent(QDropEvent* event)
{
    if (event->mimeData() == nullptr || dialogOpen_ || search_ != nullptr)
        return;
    for (const QUrl& url : event->mimeData()->urls())
        if (url.isLocalFile())
        {
            event->acceptProposedAction();
            EndDrag();
            LoadFile(NativePath(url.toLocalFile()), Load::Open);
            return;
        }
}

void QtViewerWindow::ShowInfo(const std::wstring& title, const std::wstring& text, bool error)
{
    dialogOpen_ = true;
    QPointer<QtViewerWindow> alive(this);
    QtMessageBox::Start(title, text, error ? QtSystemIcon::Exclamation : QtSystemIcon::Asterisk, QtControls(), this, [alive](int) {
        if (alive != nullptr)
            alive->dialogOpen_ = false;
    });
}

void QtViewerWindow::Find(unsigned command)
{
    if (mouseDrag_ || path_.empty())
        return;
    if (lastFindSeekY_ == SeekY() && lastFindOffset_ != findOffset_)
        findOffset_ = lastFindOffset_;
    if (resetFindOffset_)
    {
        resetFindOffset_ = false;
        findOffset_ = SeekY() + (find_.forward ? 0 : ViewSize());
    }
    if (command != CM_FINDSET && !find_.text.empty())
    {
        RunFind((command != CM_FINDPREV) ^ !find_.forward);
        return;
    }
    if (context_.catalog == nullptr || QtViewerFindDialog::Template(*context_.catalog) == nullptr)
        return;
    std::wstring seedText;
    if (text_.Decoded() && startSelection_ != endSelection_)
    {
        const sally::viewer::SelectionSpan sel = sally::viewer::NormalizedSelection(startSelection_, endSelection_);
        const std::int64_t from = std::max(sel.start, text_.Start());
        const std::int64_t to = Sally::Viewer::ClampFindSeedRange(from, std::max(sel.end, from));
        Sally::Unicode::DecodedRun run;
        if (text_.DecodeRange(from, to, true, run))
        {
            seedText = run.Text;
            Sally::Viewer::ClampFindSeedText(seedText);
        }
    }
    else if (startSelection_ != endSelection_)
    {
        const std::vector<std::uint8_t> seed = SelectedBytes(FindSeedMaxBytes);
        seedText = DecodeCodePage(seed.data(), seed.size());
        seedText.resize(std::wcslen(seedText.c_str()));
    }
    auto* dialog = new QtViewerFindDialog(*context_.catalog, find_, ViewerHistory, SelectedBytes(FindSeedMaxBytes), seedText,
                                          QtControls(), this);
    dialog->setObjectName("viewerFind");
    AttachActions(*dialog, L"core.viewer.find");
    {
        QPointer<QtViewerWindow> owner(this);
        dialog->SetOpenMenu([owner](const std::vector<QtMenuPopupRow>& rows, const QRect& button, std::function<void(unsigned)> chosen) {
            if (owner == nullptr || owner->menuBar_ == nullptr)
                return;
            auto delivered = std::make_shared<bool>(false);
            auto deliver = [delivered, chosen](unsigned id) {
                if (*delivered)
                    return;
                *delivered = true;
                chosen(id);
            };
            owner->menuBar_->OpenDropDown(
                rows, QRect(button.right() + 1, button.top(), 0, 0), L"viewerRegExpMenu",
                [deliver] { QTimer::singleShot(0, [deliver] { deliver(0); }); }, false, -1, deliver);
        });
    }
    dialogOpen_ = true;
    QPointer<QtViewerWindow> self(this);
    dialog->Open([self, dialog, command](int result) {
        dialog->deleteLater();
        if (self == nullptr)
            return;
        self->dialogOpen_ = false;
        if (result != 1 || dialog->Options().text.empty())
            return;
        const bool forward = self->find_.forward;
        self->find_ = dialog->Options();
        if (self->find_.forward != forward)
            self->findOffset_ = self->SeekY() + (self->find_.forward ? 0 : self->ViewSize());
        self->RunFind((command != CM_FINDPREV) ^ !self->find_.forward);
    });
}

void QtViewerWindow::RunFind(bool forward)
{
    if (search_ != nullptr || path_.empty())
        return;
    auto job = std::make_unique<Search>();
    job->forward = forward;
    job->oldFindOffset = findOffset_;
    if (startSelection_ != endSelection_ && selectionIsFindResult_ &&
        (findOffset_ == startSelection_ || findOffset_ == endSelection_))
        findOffset_ = forward ? std::max(startSelection_, endSelection_) : std::min(startSelection_, endSelection_);
    const WORD flags = static_cast<WORD>((find_.caseSensitive ? sfCaseSensitive : 0) | (forward ? sfForward : 0));
    const auto refuse = [this, &job](const std::wstring& message) {
        endSelection_ = startSelection_;
        findOffset_ = job->oldFindOffset;
        SelectionChanged();
        ShowInfo(Text(IDS_FINDTITLE), message, true);
        lastFindSeekY_ = SeekY();
        lastFindOffset_ = findOffset_;
    };
    if (text_.Decoded() && !find_.regular && !find_.hex)
    {
        job->kind = Search::Kind::Decoded;
        job->text = find_.text;
        job->patternCells = Sally::Unicode::CountPatternCells(find_.text);
        if (job->patternCells == 0)
            job->done = true;
    }
    else if (find_.regular)
    {
        const bool decoded = text_.Decoded();
        job->kind = decoded ? Search::Kind::DecodedRegular : Search::Kind::Regular;
        std::vector<std::wstring> texts;
        for (std::uint32_t id = IDS_REGEXPERROR1; id <= IDS_REGEXPERROR13; id++)
            texts.push_back(Text(id));
        QtFindSetRegExpErrorTexts(texts);
        std::string pattern;
        DWORD problem = ERROR_SUCCESS;
        if (decoded)
        {
            const auto converted = sally::legacy_search::EncodePatternUtf8(find_.text, pattern);
            problem = converted.Succeeded() ? ERROR_SUCCESS : converted.Win32Error;
            job->regexp.SetFoldEncoding(CRegularExpression::FoldEncoding::Utf8);
        }
        else
            problem = EncodeCodePage(find_.text, pattern);
        if (problem != ERROR_SUCCESS)
        {
            refuse(QtPlatformErrorText(problem));
            return;
        }
        if (!job->regexp.Set(pattern.c_str(), 0) || !job->regexp.SetFlags(static_cast<WORD>(decoded ? flags | sfForward : flags)))
        {
            std::wstring message;
            std::wstring error;
            if (const char* e = job->regexp.GetLastErrorText(); e != nullptr)
                sally::legacy_search::DecodeAcp(e, std::strlen(e), error);
            if (job->regexp.GetPattern() != nullptr)
            {
                message = Text(IDS_INVALIDREGEXP);
                if (const size_t at = message.find(L"%s"); at != std::wstring::npos)
                    message.replace(at, 2, find_.text);
                if (const size_t at = message.find(L"%s"); at != std::wstring::npos)
                    message.replace(at, 2, error);
            }
            else
                message = error;
            refuse(message);
            return;
        }
    }
    else
    {
        job->kind = Search::Kind::Bytes;
        if (find_.hex)
            Sally::Unicode::ParseHexPattern(find_.text, job->pattern);
        else
        {
            std::string bytes;
            if (const DWORD problem = EncodeCodePage(find_.text, bytes); problem != ERROR_SUCCESS)
            {
                refuse(QtPlatformErrorText(problem));
                return;
            }
            job->pattern.assign(bytes.begin(), bytes.end());
        }
    }
    job->clock.start();
    search_ = std::move(job);
    setProperty("searching", true);
    StepFind();
}

void QtViewerWindow::StepFind()
{
    if (search_ == nullptr)
        return;
    Search& job = *search_;
    const std::int64_t size = text_.Size();
    const bool cs = find_.caseSensitive, ww = find_.wholeWords;
    const auto byteAt = [this](std::int64_t q) { return text_.ByteAt(q); };
    sally::viewer::CodePageLayout eol = text_.Layout();
    eol.eolNul = true;
    if (!job.done && !job.canceled)
        switch (job.kind)
        {
        case Search::Kind::Bytes:
        {
            std::int64_t found = -1;
            const auto read = [this](std::int64_t o, std::int64_t n) { return text_.Read(o, n); };
            job.done = sally::viewer::FindBytesStep(read, size, job.pattern, job.forward, cs, ww, findOffset_, found);
            if (found >= 0)
            {
                startSelection_ = found;
                endSelection_ = found + static_cast<std::int64_t>(job.pattern.size());
                findOffset_ = job.forward ? endSelection_ : startSelection_;
                job.matched = true;
            }
            break;
        }
        case Search::Kind::Regular:
        {
            if (!job.started)
            {
                job.started = true;
                std::int64_t dummy = 0;
                if (job.forward)
                {
                    if (!sally::viewer::FindLineBegin(byteAt, size, findOffset_, findOffset_ - sally::viewer::FindLineLen, eol, job.lineBegin, dummy))
                        job.lineBegin = findOffset_;
                }
                else if (!sally::viewer::FindNextLineEnd(byteAt, size, findOffset_, findOffset_ + sally::viewer::FindLineLen, eol, job.lineEnd, dummy))
                    job.lineEnd = findOffset_;
            }
            std::int64_t read = 0;
            while (!job.done && read < sally::viewer::FindStepBytes && !text_.Failed())
            {
                std::int64_t lineBegin = 0, lineEnd = 0, after = 0;
                if (job.forward)
                {
                    if (job.lineBegin >= size)
                    {
                        job.done = true;
                        break;
                    }
                    lineBegin = job.lineBegin;
                    const std::int64_t maxSeek = std::min(size, lineBegin + sally::viewer::FindLineLen);
                    if (!sally::viewer::FindNextLineEnd(byteAt, size, lineBegin, maxSeek, eol, lineEnd, after))
                        lineEnd = after = maxSeek;
                }
                else
                {
                    if (job.lineEnd <= text_.Start())
                    {
                        job.done = true;
                        break;
                    }
                    lineEnd = job.lineEnd;
                    if (!sally::viewer::FindLineBegin(byteAt, size, lineEnd, lineEnd - sally::viewer::FindLineLen, eol, lineBegin, after))
                        lineBegin = after = lineEnd - sally::viewer::FindLineLen;
                }
                if (lineBegin < lineEnd)
                {
                    const std::vector<std::uint8_t> line = text_.Read(lineBegin, lineEnd - lineBegin);
                    if (static_cast<std::int64_t>(line.size()) == lineEnd - lineBegin &&
                        job.regexp.SetLine(reinterpret_cast<const char*>(line.data()), reinterpret_cast<const char*>(line.data() + line.size())))
                    {
                        const std::int64_t length = lineEnd - lineBegin;
                        const auto word = [&](std::int64_t i) { return i >= 0 && i < length && sally::viewer::WordByte(line[static_cast<size_t>(i)]); };
                        int foundLen = 0, found = -1;
                        if (job.forward)
                        {
                            int start = findOffset_ > lineBegin ? static_cast<int>(findOffset_ - lineBegin) : 0;
                            for (;;)
                            {
                                found = job.regexp.SearchForward(start, foundLen);
                                if (found == -1 || !ww || !(word(found - 1) || word(found + foundLen)))
                                    break;
                                start = found + 1;
                                if (start >= length)
                                {
                                    found = -1;
                                    break;
                                }
                            }
                        }
                        else
                        {
                            int len = findOffset_ < lineEnd ? static_cast<int>(findOffset_ - lineBegin) : static_cast<int>(length);
                            for (;;)
                            {
                                found = job.regexp.SearchBackward(len, foundLen);
                                if (found == -1 || !ww || !(word(found - 1) || word(found + foundLen)))
                                    break;
                                len = found + foundLen - 1;
                                if (len <= 0)
                                {
                                    found = -1;
                                    break;
                                }
                            }
                        }
                        if (found != -1)
                        {
                            job.done = true;
                            if (foundLen == 0)
                            {
                                job.noNotFound = true;
                                job.text = Text(IDS_EMPTYMATCH);
                                break;
                            }
                            startSelection_ = lineBegin + found;
                            endSelection_ = startSelection_ + foundLen;
                            findOffset_ = job.forward ? endSelection_ : startSelection_;
                            job.matched = true;
                            break;
                        }
                    }
                    read += lineEnd - lineBegin;
                }
                read += 1;
                if (job.forward)
                    job.lineBegin = after;
                else
                    job.lineEnd = after;
            }
            break;
        }
        case Search::Kind::DecodedRegular:
        {
            using sally::viewer::DecodedRegexStep;
            std::int64_t start = 0, end = 0;
            DWORD problem = ERROR_SUCCESS;
            const DecodedRegexStep step =
                sally::viewer::FindDecodedRegexStep(text_, job.regexp, job.forward, ww, findOffset_, start, end, problem);
            job.done = step != DecodedRegexStep::More;
            if (step == DecodedRegexStep::Found)
            {
                startSelection_ = start;
                endSelection_ = end;
                job.matched = true;
            }
            else if (step == DecodedRegexStep::EmptyMatch || step == DecodedRegexStep::TextError || step == DecodedRegexStep::EngineError)
            {
                job.noNotFound = true;
                job.error = step != DecodedRegexStep::EmptyMatch;
                job.text = step == DecodedRegexStep::EmptyMatch  ? Text(IDS_EMPTYMATCH)
                           : step == DecodedRegexStep::TextError ? QtPlatformErrorText(problem)
                                                                 : sally::legacy_search::DecodeEngineAcp(job.regexp.GetLastErrorText());
            }
            break;
        }
        case Search::Kind::Decoded:
        {
            const std::int64_t textStart = text_.Start();
            std::int64_t read = 0;
            while (!job.done && read < sally::viewer::FindStepBytes)
            {
                Sally::Unicode::DecodedRun run;
                Sally::Unicode::LiteralMatch match;
                if (job.forward)
                {
                    const std::int64_t off = std::max(findOffset_, textStart);
                    if (off >= size)
                    {
                        job.done = true;
                        break;
                    }
                    const std::int64_t end = std::min(size, off + sally::viewer::FindLineLen);
                    if (!text_.DecodeRange(off, end, end >= size, run) || run.CellCount() == 0)
                    {
                        job.done = true;
                        break;
                    }
                    std::size_t startCell = 0;
                    while (startCell < run.CellCount() && run.RawEnd[startCell] <= findOffset_)
                        startCell++;
                    if (Sally::Unicode::FindLiteralForward(run, job.text, cs, ww, startCell, match))
                    {
                        startSelection_ = match.RawStart;
                        endSelection_ = findOffset_ = match.RawEnd;
                        job.matched = job.done = true;
                        break;
                    }
                    std::int64_t next = run.CellCount() > job.patternCells ? run.RawStart[run.CellCount() - job.patternCells + 1]
                                                                           : run.RawEnd[0];
                    if (next <= findOffset_)
                        next = findOffset_ + 1;
                    read += next - off;
                    findOffset_ = next;
                }
                else
                {
                    const std::int64_t off = std::min(findOffset_, size);
                    if (off <= textStart)
                    {
                        job.done = true;
                        break;
                    }
                    const std::int64_t start = std::max(textStart, off - sally::viewer::FindLineLen);
                    if (!text_.DecodeRange(start, off, off >= size, run) || run.CellCount() == 0)
                    {
                        job.done = true;
                        break;
                    }
                    std::size_t limitCell = run.CellCount();
                    while (limitCell > 0 && run.RawStart[limitCell - 1] >= findOffset_)
                        limitCell--;
                    if (Sally::Unicode::FindLiteralBackward(run, job.text, cs, ww, limitCell, match))
                    {
                        startSelection_ = findOffset_ = match.RawStart;
                        endSelection_ = match.RawEnd;
                        job.matched = job.done = true;
                        break;
                    }
                    if (start == textStart)
                    {
                        job.done = true;
                        break;
                    }
                    std::int64_t next = run.CellCount() > job.patternCells ? run.RawEnd[job.patternCells - 1] : run.RawStart[0];
                    if (next >= findOffset_)
                        next = findOffset_ - 1;
                    read += off - next;
                    findOffset_ = next;
                }
            }
            break;
        }
        }
    if (text_.Failed())
        job.done = true;
    if (!job.done && !job.canceled)
    {
        if (wait_ == nullptr && job.clock.elapsed() >= sally::viewer::FindWaitDelayMs)
        {
            QPointer<QtViewerWindow> self(this);
            auto* wait = new QtWaitWindow(Text(IDS_SEARCHINGTEXTESC), context_.envFont, Color(context_.waitFace),
                                          Color(context_.waitInk), this, [self] {
                                              if (self != nullptr && self->search_ != nullptr)
                                                  self->search_->canceled = true;
                                          });
            wait->setObjectName("viewerWait");
            wait->installEventFilter(this);
            wait->setWindowTitle(QString::fromStdWString(context_.title));
            wait->setProperty("caption", QString::fromStdWString(context_.title));
            wait_ = wait;
            wait->show();
        }
        QPointer<QtViewerWindow> self(this);
        QTimer::singleShot(1, this, [self] {
            if (self != nullptr)
                self->StepFind();
        });
        return;
    }
    EndFind(job.canceled);
}

void QtViewerWindow::EndFind(bool canceled)
{
    if (wait_ != nullptr)
    {
        wait_->hide();
        wait_->deleteLater();
        wait_ = nullptr;
    }
    const std::unique_ptr<Search> job = std::move(search_);
    if (job == nullptr)
        return;
    setProperty("searching", false);
    if (text_.Failed())
    {
        CheckReadFailure();
        return;
    }
    if (!canceled && job->noNotFound)
    {
        ShowInfo(Text(IDS_FINDTITLE), job->text, job->error);
        if (startSelection_ != endSelection_)
            ShowMatch();
        lastFindSeekY_ = SeekY();
        lastFindOffset_ = findOffset_;
        return;
    }
    const bool matched = job->matched && !canceled;
    if (!matched)
    {
        endSelection_ = startSelection_;
        findOffset_ = job->oldFindOffset;
        SelectionChanged();
        if (canceled)
            ShowInfo(Text(IDS_INFOTITLE), Text(IDS_FINDTERMINATEDBYUSER));
        else
        {
            std::wstring message = Text(find_.regular ? IDS_FIND_NOREGEXPMATCH : IDS_FIND_NOMATCH);
            if (const size_t at = message.find(L"%s"); at != std::wstring::npos)
                message.replace(at, 2, find_.text);
            ShowInfo(Text(IDS_FINDTITLE), message);
        }
    }
    else
    {
        selectionIsFindResult_ = true;
        ShowMatch();
    }
    lastFindSeekY_ = SeekY();
    lastFindOffset_ = findOffset_;
}

void QtViewerWindow::ShowMatch()
{
    const sally::viewer::SelectionSpan sel = sally::viewer::NormalizedSelection(startSelection_, endSelection_);
    const int painted = PaintedRows(), pageRows = textArea_->height() / charHeight_;
    if (sel.start < SeekY() || sel.end > SeekY() + ViewSize())
    {
        const int full = sally::viewer::CodePageView::FullRows(painted);
        const std::int64_t max = hex_ ? sally::viewer::HexView::MaxSeekY(text_.Size(), full) : text_.MaxSeekY(full);
        std::vector<std::int64_t> starts;
        if (hex_)
            for (std::int64_t o = std::max<std::int64_t>(0, sel.start - sel.start % 16 - 16 * 4); o <= sel.start; o += 16)
                starts.push_back(o);
        else
        {
            const int at = text_.RowAt(sel.start);
            for (int i = std::max(0, at - 4); at >= 0 && i <= at; i++)
                starts.push_back(text_.Rows()[static_cast<size_t>(i)].begin);
        }
        (hex_ ? hexView_.seekY : view_.seekY) = sally::viewer::MatchSeekY(starts, sel.start, pageRows, max);
    }
    if (!hex_)
    {
        const int columns = Columns();
        const int row = text_.RowAt(sel.start);
        if (row >= 0)
        {
            const std::int64_t startCell = sally::viewer::CodePageCellOf(text_, static_cast<size_t>(row), sel.start);
            const std::int64_t endCell = sally::viewer::CodePageCellOf(text_, static_cast<size_t>(row), sel.end) +
                                         std::max<std::int64_t>(0, sel.end - text_.Rows()[static_cast<size_t>(row)].end);
            const std::int64_t lineLen = static_cast<std::int64_t>(text_.Rows()[static_cast<size_t>(row)].cells.size());
            std::int64_t xRollLimit = columns / 6;
            if (columns - 2 * xRollLimit < endCell - startCell)
                xRollLimit = std::max<std::int64_t>(0, (columns - (endCell - startCell)) / 2);
            if (startCell < lineLen)
            {
                std::int64_t originX = view_.originX;
                if (startCell < view_.originX)
                    originX = std::max<std::int64_t>(0, startCell - xRollLimit);
                else if (startCell >= view_.originX + columns || (endCell < lineLen && endCell >= view_.originX + columns))
                    originX = std::min(std::max<std::int64_t>(0, startCell - xRollLimit),
                                       std::max<std::int64_t>(0, endCell - columns + 1 + xRollLimit));
                view_.originX = originX;
            }
        }
    }
    SelectionChanged();
    Changed();
}

void QtViewerWindow::GoToOffset()
{
    if (mouseDrag_ || path_.empty() || context_.catalog == nullptr || QtViewerGoToDialog::Template(*context_.catalog) == nullptr)
        return;
    auto* dialog = new QtViewerGoToDialog(*context_.catalog, SeekY(), GoToOffsetIsHex, QtControls(), this);
    dialog->setObjectName("viewerGoTo");
    AttachActions(*dialog, L"core.viewer.offset");
    dialogOpen_ = true;
    QPointer<QtViewerWindow> self(this);
    dialog->Open([self, dialog](int result) {
        dialog->deleteLater();
        if (self == nullptr)
            return;
        self->dialogOpen_ = false;
        if (result != 1)
            return;
        GoToOffsetIsHex = dialog->Hex();
        const int full = sally::viewer::CodePageView::FullRows(self->PaintedRows());
        if (self->hex_)
        {
            const std::int64_t seek = std::min(std::max<std::int64_t>(0, dialog->Offset()),
                                               sally::viewer::HexView::MaxSeekY(self->text_.Size(), full));
            self->hexView_.seekY = seek - seek % 16;
        }
        else
        {
            const std::int64_t seek = std::min(std::max<std::int64_t>(0, dialog->Offset()), self->text_.MaxSeekY(full));
            const int row = self->text_.RowAt(seek);
            self->view_.seekY = row < 0 ? 0 : self->text_.Rows()[static_cast<size_t>(row)].begin;
        }
        self->resetFindOffset_ = true;
        self->Changed();
    });
}

bool QtViewerWindow::OffsetAt(int x, int y, std::int64_t& offset, bool leftMost, bool* onHexNum) const
{
    if (onHexNum != nullptr)
        *onHexNum = false;
    if (path_.empty() || x < 0 || y < 0 || x >= textArea_->width() || y >= textArea_->height())
        return false;
    const std::int64_t column = sally::viewer::PointColumn(x, BorderWidth, charWidth_, leftMost);
    const int row = y / charHeight_;
    if (hex_)
    {
        offset = sally::viewer::HexOffsetAt(text_.Size(), hexView_.seekY + 16 * static_cast<std::int64_t>(row),
                                            column + hexView_.originX, onHexNum);
        return true;
    }
    const int top = text_.RowAt(view_.seekY);
    if (top < 0 || row >= PaintedRows() || static_cast<size_t>(top + row) >= text_.Rows().size())
        return false;
    offset = sally::viewer::CodePageOffsetAt(text_, static_cast<size_t>(top + row), column + view_.originX);
    return true;
}

void QtViewerWindow::MousePress(const QPoint& p, Qt::MouseButton button, Qt::KeyboardModifiers modifiers)
{
    endSelectionPrefX_ = -1;
    if (button == Qt::RightButton)
    {
        EndDrag();
        if (menuBar_ == nullptr || dialogOpen_)
            return;
        QPointer<QtViewerWindow> self(this);
        menuBar_->OpenDropDown(ContextRows(), QRect(textArea_->mapToGlobal(p), QSize(0, 0)), L"viewerContextMenu", {},
                               false, -1, [self](unsigned id) {
                                   if (self != nullptr && id != 0)
                                       self->Run(id);
                               });
        return;
    }
    if (button != Qt::LeftButton || dialogOpen_)
        return;
    const bool shift = modifiers & Qt::ShiftModifier;
    std::int64_t off = 0;
    bool onHexNum = false;
    pressedInSelection_ = false;
    if (!shift && OffsetAt(p.x(), p.y(), off, true, &onHexNum) && startSelection_ != endSelection_ &&
        (off >= startSelection_ || off >= endSelection_) && (off < startSelection_ || off < endSelection_) &&
        (!hex_ || (off != startSelection_ && off != endSelection_) || onHexNum))
    {
        pressedInSelection_ = true;
        pressedAt_ = p;
        pressedOffset_ = off;
        return;
    }
    if (shift && startSelection_ != -1)
    {
        mouseDrag_ = true;
        selectionIsFindResult_ = false;
        changingSelWithShiftKey_ = false;
        DragTo(p.x(), p.y());
        return;
    }
    if (!OffsetAt(p.x(), p.y(), off))
        return;
    mouseDrag_ = true;
    selectionIsFindResult_ = false;
    changingSelWithShiftKey_ = false;
    startSelection_ = endSelection_ = off;
    SelectionChanged();
}

void QtViewerWindow::MouseMove(const QPoint& p)
{
    lastMouse_ = p;
    if (mouseDrag_)
    {
        DragTo(p.x(), p.y());
        return;
    }
    std::int64_t offset = -1;
    if (hex_ && !path_.empty() && p.x() >= 0 && p.y() >= 0 && p.x() < textArea_->width() && p.y() < textArea_->height())
        offset = sally::viewer::HexTipOffset((p.x() - BorderWidth) / charWidth_ + hexView_.originX, p.y() / charHeight_,
                                             hexView_.seekY, text_.Size());
    SetToolTipOffset(offset);
}

void QtViewerWindow::SetToolTipOffset(std::int64_t offset)
{
    if (offset == toolTipOffset_)
        return;
    toolTipOffset_ = offset;
    toolTipTimer_.stop();
    QToolTip::hideText();
    setProperty("offsetTip", QString());
    if (offset != -1)
        toolTipTimer_.start();
}

void QtViewerWindow::ShowToolTip()
{
    if (toolTipOffset_ == -1 || textArea_ == nullptr)
        return;
    const std::wstring text = sally::viewer::HexTipText(Text(IDS_VIEWEROFFSETTIP), toolTipOffset_, text_.Size(), context_.thousands);
    QToolTip::showText(textArea_->mapToGlobal(lastMouse_ + QPoint(0, 20)), QString::fromStdWString(text), textArea_, QRect(), 10000);
    setProperty("offsetTip", QString::fromStdWString(text));
}

void QtViewerWindow::DragTo(int px, int py)
{
    std::int64_t x = px, y = py;
    bool wait = false, moved = false;
    const int height = textArea_->height(), width = textArea_->width();
    if (y < 0)
    {
        y = 0;
        wait = true;
        moved = Move(Command::LineUp) || moved;
    }
    if (y > (height / charHeight_) * charHeight_)
    {
        y = std::max(0, (height / charHeight_) * charHeight_ - 1);
        wait = true;
        moved = Move(Command::LineDown) || moved;
    }
    if (!hex_ && view_.seekY == 0)
    {
        const int top = text_.RowAt(0);
        const std::int64_t rows = std::min<std::int64_t>(PaintedRows(), static_cast<std::int64_t>(text_.Rows().size()) - std::max(top, 0));
        if (y / charHeight_ >= rows)
            y = std::max<std::int64_t>(0, rows * charHeight_ - 1);
    }
    if (hex_ && hexView_.seekY == 0 && y / charHeight_ >= (text_.Size() - 1) / 16 + 1)
        y = std::max<std::int64_t>(0, ((text_.Size() - 1) / 16 + 1) * charHeight_ - 1);
    if (x < BorderWidth)
    {
        x = BorderWidth;
        wait = true;
        moved = Move(Command::Left) || moved;
    }
    if (x > width)
    {
        x = width - 1;
        wait = true;
        moved = Move(Command::Right) || moved;
    }
    std::int64_t off = 0;
    if (OffsetAt(static_cast<int>(x), static_cast<int>(y), off) && off != endSelection_)
    {
        endSelection_ = off;
        SelectionChanged();
    }
    if (moved)
    {
        resetFindOffset_ = true;
        Changed();
    }
    if (wait)
    {
        if (!autoScroll_.isActive())
            autoScroll_.start();
    }
    else
        autoScroll_.stop();
}

void QtViewerWindow::EndDrag()
{
    autoScroll_.stop();
    mouseDrag_ = false;
}

void QtViewerWindow::MouseRelease(const QPoint& p)
{
    if (pressedInSelection_)
    {
        pressedInSelection_ = false;
        if (std::abs(p.x() - pressedAt_.x()) < 2 && std::abs(p.y() - pressedAt_.y()) < 2)
        {
            lastFindSeekY_ = -1;
            findOffset_ = pressedOffset_;
            endSelection_ = startSelection_;
            SelectionChanged();
        }
        return;
    }
    if (!mouseDrag_)
        return;
    EndDrag();
    lastFindSeekY_ = -1;
    findOffset_ = endSelection_ != -1 ? endSelection_ : 0;
    if (AutoCopySelection && startSelection_ != endSelection_)
        CopyToClipboard();
}

void QtViewerWindow::MouseDoubleClick(const QPoint& p, Qt::KeyboardModifiers modifiers)
{
    std::int64_t off = 0;
    if (dialogOpen_ || !OffsetAt(p.x(), p.y(), off))
        return;
    EndDrag();
    pressedInSelection_ = false;
    const bool wholeLine = (modifiers & Qt::ControlModifier) != 0;
    sally::viewer::SelectionSpan span;
    if (!text_.Decoded() || wholeLine)
        span = sally::viewer::WordOrLineAt(sally::viewer::TextBytes{text_}, off, wholeLine, text_.Layout());
    else if (!text_.DecodedWordAt(off, sally::viewer::DecodedWordCharacter, span.start, span.end))
        return;
    startSelection_ = span.start;
    endSelection_ = span.end;
    selectionIsFindResult_ = false;
    SelectionChanged();
    if (AutoCopySelection && startSelection_ != endSelection_)
        CopyToClipboard();
}

std::wstring QtViewerWindow::DecodeCodePage(const std::uint8_t* bytes, size_t length) const
{
    std::wstring text;
    if (sally::text::WindowsAnsiHighHalf(context_.codePage) != nullptr)
        text = sally::text::DecodeWindowsAnsi(context_.codePage, reinterpret_cast<const char*>(bytes), length);
    else
        sally::legacy_search::DecodeAcp(reinterpret_cast<const char*>(bytes), length, text);
    return text;
}

DWORD QtViewerWindow::EncodeCodePage(const std::wstring& text, std::string& bytes) const
{
    if (sally::text::WindowsAnsiHighHalf(context_.codePage) != nullptr)
        return sally::text::EncodeWindowsAnsi(context_.codePage, text, bytes) ? ERROR_SUCCESS : ERROR_NO_UNICODE_TRANSLATION;
    const auto converted = sally::legacy_search::EncodePatternAcpExact(text, bytes);
    return converted.Succeeded() ? ERROR_SUCCESS : converted.Win32Error;
}

void QtViewerWindow::SetCodeType(int codeType)
{
    codeType_ = codeType;
    const sally::viewer::ByteTable* table = codeTables_->Table(codeType_);
    if (table == nullptr)
        codeType_ = 0;
    buffer_.SetCodeTable(table != nullptr ? table->data() : nullptr);
    SetCaption();
}

void QtViewerWindow::SetCaption()
{
    std::wstring caption = path_.empty() ? std::wstring() : path_ + L" - ";
    caption += context_.title;
    if (!context_.wholeCaption.empty() && !path_.empty() && path_ == context_.temporary)
        caption = context_.wholeCaption;
    std::wstring name;
    if (codeType_ > 0 && codeTables_->CodeName(codeType_, std::wstring(), name))
        caption += L" - [" + sally::viewer::ConversionCaptionName(name) + L"]";
    setWindowTitle(QString::fromStdWString(caption));
    setProperty("caption", windowTitle());
    setProperty("codeType", codeType_);
}

std::wstring QtViewerWindow::Mapped(const std::string& cells) const
{
    std::wstring out(cells.size(), L' ');
    for (size_t i = 0; i < cells.size(); i++)
        out[i] = mapping_[static_cast<unsigned char>(cells[i])];
    return out;
}

void QtViewerWindow::PaintText(QImage& image) const
{
    const QColor background = Color(context_.background), text = Color(context_.text);
    const QColor selBackground = Color(context_.selectedBackground), selText = Color(context_.selectedText);
    image.fill(background);
    if (path_.empty() || paintBlocked_ || gdi_ == nullptr || !gdi_->IsValid())
        return;
    const int width = LogicalImageSize(image).width(), columns = Columns(), painted = PaintedRows();
    const sally::viewer::SelectionSpan sel = sally::viewer::NormalizedSelection(startSelection_, endSelection_);
    QImage row = MakePaintImage(std::max(width, 1), charHeight_, image.devicePixelRatio());
    QPainter p(&image);
    auto cells = [&](const std::wstring& shown, std::int64_t from, std::int64_t to, bool selected) {
        from = std::max<std::int64_t>(0, from);
        to = std::min<std::int64_t>(static_cast<std::int64_t>(shown.size()), to);
        if (from >= to)
            return;
        const int x = static_cast<int>(from * charWidth_);
        if (selected)
        {
            QPainter(&row).fillRect(QRect(x, 0, static_cast<int>((to - from) * charWidth_), charHeight_), selBackground);
            gdi_->DrawPlain(row, x, 0, shown.substr(static_cast<size_t>(from), static_cast<size_t>(to - from)), selText);
        }
        else
            gdi_->DrawPlain(row, x, 0, shown.substr(static_cast<size_t>(from), static_cast<size_t>(to - from)), text);
    };
    if (hex_)
    {
        for (int i = 0; i < painted; i++)
        {
            const std::int64_t offset = hexView_.seekY + 16 * static_cast<std::int64_t>(i);
            if (offset >= text_.Size())
                break;
            const std::string all = sally::viewer::HexRow(text_, offset);
            const std::int64_t lineLen = static_cast<std::int64_t>(all.size());
            if (hexView_.originX >= lineLen)
                continue;
            const std::int64_t len2 = std::min<std::int64_t>(columns + 1, lineLen - hexView_.originX);
            const std::wstring shown = Mapped(all.substr(static_cast<size_t>(hexView_.originX)));
            const sally::viewer::HexRowSelection h = sally::viewer::HexLineSelection(text_.Size(), offset, hexView_.originX, sel);
            row.fill(background);
            cells(shown, h.u2, lineLen, false);
            cells(shown, h.u1, h.u2, true);
            cells(shown, h.t2, h.u1, false);
            cells(shown, h.t1, h.t2, true);
            cells(shown, 0, h.t1, false);
            const int copied = static_cast<int>(std::min<std::int64_t>(width - BorderWidth, (len2 + 1) * charWidth_));
            BlitLogicalImage(p, QRect(BorderWidth, charHeight_ * i, copied, charHeight_), row, QRect(0, 0, copied, charHeight_));
        }
        return;
    }
    const int first = text_.RowAt(view_.seekY);
    for (int i = 0; first >= 0 && i < painted; i++)
    {
        const size_t index = static_cast<size_t>(first + i);
        if (index >= text_.Rows().size())
            break;
        const sally::viewer::CodePageRow& textRow = text_.Rows()[index];
        const std::string& all = textRow.cells;
        const sally::viewer::RowSelection r = sally::viewer::CodePageRowSelection(text_, index, view_.originX, columns, sel);
        const int y = charHeight_ * i;
        if (r.len2 == 0)
        {
            if (r.blackEnd)
                p.fillRect(QRect(BorderWidth, y, width - BorderWidth, charHeight_), selBackground);
            continue;
        }
        const std::wstring shown = textRow.decoded ? textRow.wide.substr(static_cast<size_t>(view_.originX), static_cast<size_t>(r.len2))
                                                   : Mapped(all.substr(static_cast<size_t>(view_.originX), static_cast<size_t>(r.len2)));
        row.fill(background);
        if (r.blackEnd)
        {
            const int end = static_cast<int>((r.u1 + r.u2 + r.u3) * charWidth_);
            QPainter(&row).fillRect(QRect(end, 0, width - BorderWidth - end, charHeight_), selBackground);
        }
        cells(shown, r.u1 + r.u2, r.u1 + r.u2 + r.u3, false);
        cells(shown, r.u1, r.u1 + r.u2, true);
        cells(shown, 0, r.u1, false);
        const int copied = static_cast<int>(std::min<std::int64_t>(width - BorderWidth, (r.len2 + 1) * charWidth_));
        BlitLogicalImage(p, QRect(BorderWidth, y, copied, charHeight_), row, QRect(0, 0, copied, charHeight_));
        if (r.blackEnd && BorderWidth + copied < width)
            p.fillRect(QRect(BorderWidth + copied, y, width - BorderWidth - copied, charHeight_), selBackground);
    }
}

void QtViewerWindow::Changed()
{
    if (textArea_ != nullptr)
        textArea_->update();
    SetScrollBars();
    CheckReadFailure();
    setProperty("encoding", text_.Encoding() == Sally::Unicode::BomEncoding::Utf8      ? "utf-8"
                            : text_.Encoding() == Sally::Unicode::BomEncoding::Utf16Le ? "utf-16le"
                            : text_.Encoding() == Sally::Unicode::BomEncoding::Utf16Be ? "utf-16be"
                                                                                     : "code-page");
    setProperty("fileSize", static_cast<qlonglong>(text_.Size()));
    setProperty("bytesRead", static_cast<qlonglong>(buffer_.BytesRead()));
    setProperty("mode", hex_ ? "hex" : "text");
    setProperty("wrap", wrap_);
    setProperty("seekY", static_cast<qlonglong>(SeekY()));
    setProperty("originX", static_cast<qlonglong>(OriginX()));
    setProperty("columns", Columns());
    setProperty("cellWidth", charWidth_);
    setProperty("cellHeight", charHeight_);
    setProperty("fullRows", sally::viewer::CodePageView::FullRows(PaintedRows()));
    const sally::viewer::SelectionSpan sel = sally::viewer::NormalizedSelection(startSelection_, endSelection_);
    setProperty("selectionStart", static_cast<qlonglong>(sel.start));
    setProperty("selectionEnd", static_cast<qlonglong>(sel.end));
    if (hex_)
    {
        const std::string top = sally::viewer::HexRow(text_, hexView_.seekY);
        setProperty("topRow", QString::fromStdWString(Mapped(top)));
        setProperty("topRowIndex", static_cast<int>(hexView_.seekY / 16));
        setProperty("rowCount", static_cast<int>((text_.Size() + 15) / 16));
        return;
    }
    const int top = text_.RowAt(view_.seekY);
    const sally::viewer::CodePageRow* topRow = top < 0 ? nullptr : &text_.Rows()[static_cast<size_t>(top)];
    setProperty("topRow", topRow == nullptr ? QString() : QString::fromStdWString(topRow->decoded ? topRow->wide : Mapped(topRow->cells)));
    {
        QStringList shown;
        const int full = sally::viewer::CodePageView::FullRows(PaintedRows());
        for (int i = top; i >= 0 && i < top + full && i < static_cast<int>(text_.Rows().size()); i++)
        {
            const sally::viewer::CodePageRow& row = text_.Rows()[static_cast<size_t>(i)];
            shown << QString::fromStdWString(row.decoded ? row.wide : Mapped(row.cells));
        }
        setProperty("rows", shown.join(QLatin1Char('\n')));
    }
    int topIndex = -1, rowCount = -1;
    if (text_.Size() <= AutomationRowsLimit && reader_ != nullptr)
    {
        sally::viewer::ViewerFileBuffer whole;
        whole.Attach(reader_.get(), text_.Size());
        sally::viewer::CodePageText all;
        all.SetEncoding(text_.Encoding(), text_.Start());
        all.Attach(&whole, text_.Layout(), 0);
        rowCount = static_cast<int>(all.Rows().size());
        topIndex = all.RowAt(view_.seekY);
    }
    setProperty("topRowIndex", topIndex);
    setProperty("rowCount", rowCount);
}

void QtViewerWindow::SetScrollBars()
{
    const int painted = PaintedRows();
    const int full = sally::viewer::CodePageView::FullRows(painted);
    std::int64_t maxSeekY = 0, viewSize = 0, longest = 0;
    if (hex_)
    {
        maxSeekY = sally::viewer::HexView::MaxSeekY(text_.Size(), full);
        viewSize = sally::viewer::HexView::ViewSize(text_.Size(), hexView_.seekY, painted);
        longest = path_.empty() ? 0 : sally::viewer::HexRowCells(text_.Size());
    }
    else
    {
        maxSeekY = text_.MaxSeekY(full);
        const int top = text_.RowAt(view_.seekY);
        for (int i = 0; top >= 0 && i < painted - 1 && static_cast<size_t>(top + i) < text_.Rows().size(); i++)
        {
            const auto& r = text_.Rows()[static_cast<size_t>(top + i)];
            if (r.next == r.begin)
                break;
            viewSize += r.next - r.begin;
        }
        longest = sally::viewer::CodePageView::MaxVisibleLineLen(text_, view_.seekY, painted);
    }
    PaneScrollInfo v;
    const std::int64_t max = viewSize + maxSeekY;
    scrollScaleY_ = std::max(static_cast<double>(max) / 20000.0, 0.00001);
    if (max != 0 && maxSeekY != 0)
    {
        v.max = static_cast<int>(max / scrollScaleY_ + 0.5 + 1);
        v.page = static_cast<int>(viewSize / scrollScaleY_ + 0.5 + 1);
        v.pos = static_cast<int>(SeekY() / scrollScaleY_ + 0.5);
    }
    vertical_->SetInfo(v);
    PaneScrollInfo h;
    const std::int64_t maxX = std::max(OriginX() + Columns(), longest);
    scrollScaleX_ = std::max(static_cast<double>(maxX) / 20000.0, 0.00001);
    if (maxX != 0)
    {
        h.max = static_cast<int>(maxX / scrollScaleX_ + 0.5 + 1);
        h.page = static_cast<int>(Columns() / scrollScaleX_ + 0.5 + 2);
        h.pos = static_cast<int>(OriginX() / scrollScaleX_ + 0.5);
    }
    horizontal_->SetInfo(h);
}
}
