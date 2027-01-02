// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtViewerDialogs.h"
#include "common/ConfigViewer.h"
#include "common/ViewerCodeTables.h"
#include "common/ViewerFileBuffer.h"
#include "common/ViewerHexLayout.h"
#include "common/ViewerSearch.h"
#include "common/ViewerTextLayout.h"
#include "common/ui/MainFramePalette.h"
#include "mainwindow/QtMainFrameSpec.h"
#include "controls/QtControlPainter.h"

#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
#include <QWidget>

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

class CLanguageCatalog;

namespace sally::qt
{
const sally::viewer::CodeTableSet& QtCodeTables(const CLanguageCatalog& catalog);
struct QtCodeTableDirInfo
{
    std::wstring dirName;
    std::wstring winCodePage;
    std::wstring description;
    std::uint32_t winCodePageId = 0;
};
std::vector<QtCodeTableDirInfo> QtEnumerateCodeTableDirs();
std::wstring QtSelectedCodeTableDir();
void QtSetSelectedCodeTableDir(const std::wstring& dirName);

class QtGdiText;
class QtDialogHost;
class QtMenuBar;
class QtWaitWindow;
class QtScrollBar;
struct QtMenuPopupRow;

sally::viewer::ConfigViewerValues& QtViewerConfiguration();
void QtViewerCopyFind(const struct QtViewerFindOptions& options);
sally::viewer::ConfigAssociations& QtViewerAssociations();
std::array<SalRgb, 4> QtViewerColors(const sally::viewer::ConfigViewerValues& config, const QtControlColors& theme);

struct QtViewerContext
{
    QtMenuFontSpec font;
    SalRgb text{0, 0, 0};
    SalRgb background{255, 255, 255};
    SalRgb selectedText{255, 255, 255};
    SalRgb selectedBackground{0, 120, 215};
    const CLanguageCatalog* catalog = nullptr;
    std::function<QtMenuBar*(const std::vector<std::wstring>&, const std::vector<std::vector<QtMenuPopupRow>>&, QWidget*)> menuBar;
    std::wstring title;
    std::wstring longLine;
    MaskFolds folds{nullptr, nullptr};
    int wheelScrollLines = 3;
    int wheelScrollChars = 3;
    int menuHeight = 19;
    int scrollWidth = 17;
    QtMenuFontSpec envFont;
    SalRgb waitFace{240, 240, 240};
    SalRgb waitInk{0, 0, 0};
    std::wstring thousands = L",";
    unsigned codePage = 1252;
    unsigned oemCodePage = 850;
    std::function<bool(sally::viewer::OtherFileStep step, const std::wstring& current, int& lastIndex, std::wstring& path)> otherFile;
    std::function<void(const std::wstring& folder)> pathChanged;
    std::function<void()> configure;
    std::wstring wholeCaption;
    std::wstring temporary;
};

class QtViewerWindow final : public QWidget
{
public:
    QtViewerWindow(QtViewerContext context, QWidget* owner);
    ~QtViewerWindow() override;

    void OpenFile(const std::wstring& path);

    void PaintText(QImage& image) const;

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    friend class QtViewerTextArea;
    enum class Command
    {
        LineUp, LineDown, PageUp, PageDown, Begin, End, Left, Right, FastLeft, FastRight
    };

    enum class Load
    {
        Open, Reread, Refresh
    };
    void LoadFile(const std::wstring& path, Load how);
    void ClearFile();
    void CheckReadFailure();
    void ReadFailed();
    int WindowRows() const;
    int Columns() const;
    int PaintedRows() const;
    void Arrange();
    void Relayout();
    bool Move(Command command);
    void ChangeType(bool hex);
    void ToHex();
    void ToText();
    void Wrap();
    void CheckLongLine(std::int64_t seek, int rows, bool backward);
    void OfferHex();
    void Changed();
    void SetScrollBars();
    void ThumbTo(int pos);
    std::wstring Mapped(const std::string& cells) const;
    std::wstring DecodeCodePage(const std::uint8_t* bytes, size_t length) const;
    DWORD EncodeCodePage(const std::wstring& text, std::string& bytes) const;
    void SetCodeType(int codeType);
    void SetCaption();
    std::int64_t SeekY() const { return hex_ ? hexView_.seekY : view_.seekY; }
    std::int64_t ViewSize() const;

    void Run(unsigned command);
    void BuildMenuBar();
    std::vector<QtMenuPopupRow> ContextRows() const;
    bool CommandEnabled(unsigned command, bool original) const;
    void AttachActions(QtDialogHost& dialog, const std::wstring& context);
    void PrepareRows(std::vector<QtMenuPopupRow>& rows) const;
    void MousePress(const QPoint& p, Qt::MouseButton button, Qt::KeyboardModifiers modifiers);
    void MouseMove(const QPoint& p);
    void MouseRelease(const QPoint& p);
    void MouseDoubleClick(const QPoint& p, Qt::KeyboardModifiers modifiers);
    bool OffsetAt(int x, int y, std::int64_t& offset, bool leftMost = false, bool* onHexNum = nullptr) const;
    void DragTo(int x, int y);
    void EndDrag();
    void SelectionChanged();
    void Find(unsigned command);
    void RunFind(bool forward);
    void StepFind();
    void EndFind(bool canceled);
    void ShowMatch();
    void GoToOffset();
    void CopyToClipboard();
    void CopySelection();
    void CopyToFile();
    void WriteCopy(const std::wstring& file, bool exists);
    void OpenOther();
    void OtherFile(unsigned command);
    bool OtherFileAvailable(unsigned command) const;
    void SetToolTipOffset(std::int64_t offset);
    void ShowToolTip();
    void SelectAll();
    void FullScreen();
    std::vector<std::uint8_t> SelectedBytes(std::int64_t limit) const;
    void ShowInfo(const std::wstring& title, const std::wstring& text, bool error = false);
    std::wstring Text(std::uint32_t id) const;
    std::int64_t OriginX() const { return hex_ ? hexView_.originX : view_.originX; }

    QtViewerContext context_;
    std::unique_ptr<QtGdiText> gdi_;
    int charWidth_ = 1, charHeight_ = 1;
    wchar_t mapping_[256] = {};
    const sally::viewer::CodeTableSet* codeTables_ = nullptr;
    int codeType_ = 0;
    bool codePageAutoSelect_ = true;
    std::wstring defaultConvert_;
    std::wstring path_;
    std::unique_ptr<sally::viewer::ViewerByteReader> reader_;
    sally::viewer::ViewerFileBuffer buffer_;
    bool failureQueued_ = false;
    sally::viewer::CodePageText text_;
    sally::viewer::CodePageView view_;
    sally::viewer::HexView hexView_;
    bool hex_ = false;
    bool wrap_ = true;
    int defViewMode_ = 0;
    bool canSwitchToHex_ = true;
    bool canSwitchQuietlyToHex_ = false;
    bool forceTextMode_ = false;
    bool paintBlocked_ = false;
    int wheelAccumulator_ = 0, hWheelAccumulator_ = 0;
    double scrollScaleY_ = 1, scrollScaleX_ = 1;
    QWidget* menuBand_ = nullptr;
    QWidget* textArea_ = nullptr;
    QWidget* corner_ = nullptr;
    QtScrollBar* vertical_ = nullptr;
    QtScrollBar* horizontal_ = nullptr;
    QtMenuBar* menuBar_ = nullptr;
    std::int64_t startSelection_ = -1, endSelection_ = -1;
    bool mouseDrag_ = false;
    bool pressedInSelection_ = false;
    QPoint pressedAt_;
    std::int64_t pressedOffset_ = 0;
    QTimer autoScroll_;
    QPoint lastMouse_;
    bool changingSelWithShiftKey_ = false;
    std::int64_t endSelectionPrefX_ = -1;
    std::int64_t findOffset_ = 0;
    bool resetFindOffset_ = true;
    bool selectionIsFindResult_ = false;
    std::int64_t lastFindSeekY_ = -1, lastFindOffset_ = -1;
    bool scrollToSelection_ = false;
    QPointer<QWidget> opener_;
    QtViewerFindOptions find_;
    bool dialogOpen_ = false;
    struct Search;
    std::unique_ptr<Search> search_;
    QPointer<QtWaitWindow> wait_;
    sally::viewer::BigSelectionMemory bigSelection_;
    qlonglong copies_ = 0;
    int lastFileIndex_ = -1;
    std::int64_t toolTipOffset_ = -1;
    QTimer toolTipTimer_;
    QTimer thumbTimer_;
    int thumbPos_ = -1;
};
}
