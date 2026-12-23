// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The internal viewer (CViewerWindow): a window of its own showing a file as code-page text or a hex dump, its
// rows laid out by common/ViewerTextLayout.h and common/ViewerHexLayout.h and drawn as native's Paint draws them
// (QtGdiText, the viewer's font and colours); Auto-Select's mode on opening, F4/F5 switching, F2's wrap, the
// long-line offer; the keys and the wheel move the view; Esc closes it. Its menu bar (IDM_VIEWERMENU) and context
// menu (IDM_VIEWERCONTEXTMENU), the selection (the mouse, a double click, Select All, Ctrl+Shift+Home/End), Copy,
// Find (IDD_FINDSET, Find Next and Previous over code-page text and hex bytes) and Go To Offset. The file is read
// through native's 60000-byte sliding buffer (common/ViewerFileBuffer.h), never whole; its read errors and a change
// of its size are handled as native handles them; UTF-8 and UTF-16 text is decoded (rule/view-files/encoding).
// The long searches (a step at a time, the wait window and Esc), regular expressions and decoded text's search,
// Copy to File, the 100 MB question, Other Files through the panel it came from, Open and a dropped file, the hex
// offset's tooltip and the thumb's tracking. Code-page text is read in the code page native's Windows uses for
// the language (common/text/WindowsAnsiCodePages.h); Convert's conversions (convert/<directory>/convert.cfg,
// common/ViewerCodeTables.h) recode the bytes as read, F8 and Shift+F8 step through them.

#include "QtViewerDialogs.h"
#include "common/ConfigViewer.h"
#include "common/ViewerCodeTables.h"
#include "common/ViewerFileBuffer.h"
#include "common/ViewerHexLayout.h"
#include "common/ViewerSearch.h"
#include "common/ViewerTextLayout.h"
#include "common/ui/MainFramePalette.h" // SalRgb
#include "mainwindow/QtMainFrameSpec.h" // QtMenuFontSpec
#include "controls/QtControlPainter.h" // QtControlColors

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
// CodeTables (codetbl.cpp): the conversions loaded once for the program, the viewer's and Convert's alike
// (Init: the best convert/<directory> for the current code page, else the default rows).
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

// The internal viewer's settings and the viewer and editor associations every viewer and the main window share
// (native's Configuration, MainWindow->ViewerMasks, AltViewerMasks, EditorMasks): read from the profile at the
// start, changed by the configuration's pages and by the viewers (the default mode, the wrap, the placement, the
// find options as the last viewer left them), written back by SaveConfig
sally::viewer::ConfigViewerValues& QtViewerConfiguration();
// what the next viewer's Find starts with, also first in its history (GlobalFindDialog, ViewerHistory)
void QtViewerCopyFind(const struct QtViewerFindOptions& options);
sally::viewer::ConfigAssociations& QtViewerAssociations();
// UpdateViewerColors: the four viewer colours, a colour left automatic (SCF_DEFAULT) the theme's - light: the window
// text on the window colour, the selection inverted; dark: the dark input colours, white on the dark highlight
std::array<SalRgb, 4> QtViewerColors(const sally::viewer::ConfigViewerValues& config, const QtControlColors& theme);

struct QtViewerContext
{
    QtMenuFontSpec font;               // the viewer's font (GetDefaultViewerLogFont: Consolas, 10 pt, fixed pitch)
    SalRgb text{0, 0, 0};              // ViewerColors[VIEWER_FG_NORMAL] as UpdateViewerColors resolves it
    SalRgb background{255, 255, 255};  // VIEWER_BK_NORMAL
    SalRgb selectedText{255, 255, 255};       // VIEWER_FG_SELECTED (the theme's highlight text)
    SalRgb selectedBackground{0, 120, 215};   // VIEWER_BK_SELECTED (the theme's highlight)
    const CLanguageCatalog* catalog = nullptr; // the menus, the dialogs and their texts
    // the menu bar (CMenuBar's look, as the Find window's): the labels and their popups
    std::function<QtMenuBar*(const std::vector<std::wstring>&, const std::vector<std::vector<QtMenuPopupRow>>&, QWidget*)> menuBar;
    std::wstring title;                // IDS_VIEWERTITLE ("Viewer")
    std::wstring longLine;             // IDS_VIEWER_BINFILE: the long-line question
    MaskFolds folds{nullptr, nullptr}; // the masks' case folding ("Force Text mode for files", ...)
    int wheelScrollLines = 3;          // SPI_GETWHEELSCROLLLINES
    int wheelScrollChars = 3;          // SPI_GETWHEELSCROLLCHARS
    int menuHeight = 19;               // SM_CYMENU: the menu bar's band
    int scrollWidth = 17;              // SM_CXVSCROLL, SM_CYHSCROLL
    QtMenuFontSpec envFont;            // the safe wait window's text (the environment font)
    SalRgb waitFace{240, 240, 240};    // its face and text (Sally's dark palette in dark mode)
    SalRgb waitInk{0, 0, 0};
    std::wstring thousands = L",";     // the locale's thousands separator (NumberToStr)
    unsigned codePage = 1252;          // GetACP: code-page text's characters (the language's Windows code page)
    unsigned oemCodePage = 850;        // GetOEMCP: Convert's OEM - ANSI and ANSI - OEM
    // File > Other Files (GetNext/PreviousFileNameForViewer): the full path of the file a step goes to from
    // 'current' in the panel the viewer was opened from, 'lastIndex' its place there (kept by the viewer); false
    // when there is none or the link to the panel broke. Empty: a viewer with no panel behind it
    std::function<bool(sally::viewer::OtherFileStep step, const std::wstring& current, int& lastIndex, std::wstring& path)> otherFile;
    std::function<void(const std::wstring& folder)> pathChanged; // PostChangeOnPathNotificationW
    std::function<void()> configure; // Options > Configuration... (WM_USER_VIEWERCONFIG: the Internal Viewer page)
    std::wstring wholeCaption; // the viewer's caption as given (WholeCaption: Make File List's), empty: "<path> - Viewer"
    std::wstring temporary;    // a file the viewer owns (the disk cache's copy): removed when it closes
};

class QtViewerWindow final : public QWidget
{
public:
    QtViewerWindow(QtViewerContext context, QWidget* owner);
    ~QtViewerWindow() override;

    // OpenFile: the file opened, its caption, the view at its start
    void OpenFile(const std::wstring& path);

    // the paint (CViewerWindow::Paint, code-page text) into an image of the text area's size
    void PaintText(QImage& image) const;

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override; // Esc on the wait window, where a platform activates it

private:
    friend class QtViewerTextArea;
    enum class Command
    {
        LineUp, LineDown, PageUp, PageDown, Begin, End, Left, Right, FastLeft, FastRight
    };

    // FileChanged as OpenFile (the mode chosen), CM_REREADFILE (the mode kept, the top near the same offset) and
    // WM_USER_VIEWERREFRESH (after a change of the file's size: the top and the column restored) call it
    enum class Load
    {
        Open, Reread, Refresh
    };
    void LoadFile(const std::wstring& path, Load how);
    void ClearFile();          // the file forgotten: an empty viewer captioned "Viewer"
    void CheckReadFailure();   // a failure the buffer met: handled once the current command is done
    void ReadFailed();         // FatalFileErrorOccured, the message boxes of LoadBefore/LoadBehind/FileChanged
    int WindowRows() const;    // the rows the text keeps laid out around the view
    int Columns() const;     // (Width - BORDER_WIDTH) / CharWidth
    int PaintedRows() const; // Height / CharHeight + 1
    void Arrange();          // the band, the text and the scroll bars placed for the window's size
    void Relayout();         // the rows for the window's columns (a resize rewraps), the view kept in the file
    bool Move(Command command); // the view's commands in the current mode
    void ChangeType(bool hex);  // ChangeType: the mode (or the wrap) changed, the top near the same offset
    void ToHex();               // CM_TO_HEX
    void ToText();              // CM_TO_TEXT
    void Wrap();                // CM_WRAPED
    // FindPreviousEOL's and the paint's long-line check, OfferHexForLongLine: the scan back from 'seek' over
    // 'rows' rows, or the rows painted forwards (rows 0)
    void CheckLongLine(std::int64_t seek, int rows, bool backward);
    void OfferHex();
    void Changed();          // repaint, the scroll bars, the automation's view of the state
    void SetScrollBars();    // SetScrollBar
    void ThumbTo(int pos);   // the vertical thumb at 'pos': the view to the line holding its offset
    std::wstring Mapped(const std::string& cells) const; // ViewerFontMapping: a cell per byte
    std::wstring DecodeCodePage(const std::uint8_t* bytes, size_t length) const; // bytes as code-page text
    // text as code-page bytes; an error when the code page lacks one of its characters
    DWORD EncodeCodePage(const std::wstring& text, std::string& bytes) const;
    void SetCodeType(int codeType); // SetCodeType: the conversion, its table for the buffer, the caption
    void SetCaption();              // SetViewerCaption: "<path> - Viewer", " - [<conversion>]" while one applies
    std::int64_t SeekY() const { return hex_ ? hexView_.seekY : view_.seekY; }
    std::int64_t ViewSize() const; // the fully visible rows' bytes

    // WM_COMMAND: the menus', the context menu's and the keys' commands (CM_*)
    void Run(unsigned command);
    void BuildMenuBar();
    std::vector<QtMenuPopupRow> ContextRows() const;
    bool CommandEnabled(unsigned command, bool original) const; // WM_INITMENUPOPUP's enablers
    void AttachActions(QtDialogHost& dialog, const std::wstring& context);
    void PrepareRows(std::vector<QtMenuPopupRow>& rows) const; // the checks and the radio
    // the mouse on the text (WM_LBUTTONDOWN, WM_MOUSEMOVE, WM_LBUTTONUP, WM_LBUTTONDBLCLK, WM_RBUTTONDOWN)
    void MousePress(const QPoint& p, Qt::MouseButton button, Qt::KeyboardModifiers modifiers);
    void MouseMove(const QPoint& p);
    void MouseRelease(const QPoint& p);
    void MouseDoubleClick(const QPoint& p, Qt::KeyboardModifiers modifiers);
    bool OffsetAt(int x, int y, std::int64_t& offset, bool leftMost = false, bool* onHexNum = nullptr) const; // GetOffset
    void DragTo(int x, int y); // the drag's move: the view scrolled when outside, the selection's end
    void EndDrag();            // ReleaseMouseDrag
    void SelectionChanged();   // repaint and the automation's view of the selection
    void Find(unsigned command); // CM_FINDSET, CM_FINDNEXT, CM_FINDPREV
    void RunFind(bool forward);
    void StepFind();             // a step of the running search, the next one posted
    void EndFind(bool canceled); // the search over: the wait window gone, the match shown or the message
    void ShowMatch();            // the view moved to the match, sideways too
    void GoToOffset();           // CM_GOTOOFFSET
    void CopyToClipboard();      // CM_COPYTOCLIP: the 100 MB question, then the copy
    void CopySelection();        // the copy itself (GetSelectedText, CopyAcpHTextToClipboard)
    void CopyToFile();           // CM_COPYTOFILE
    void WriteCopy(const std::wstring& file, bool exists); // the selection or the file written there
    void OpenOther();            // CM_OPENFILE
    void OtherFile(unsigned command); // CM_NEXTFILE, CM_PREVFILE, CM_NEXTSELFILE, CM_PREVSELFILE, CM_FIRSTFILE, CM_LASTFILE
    bool OtherFileAvailable(unsigned command) const; // WM_INITMENU's Other Files enablers
    void SetToolTipOffset(std::int64_t offset); // the hex offset's tooltip: shown after 500 ms, -1 none
    void ShowToolTip();
    void SelectAll();            // CM_SELECTALLTEXT
    void FullScreen();           // CM_VIEW_FULLSCREEN
    std::vector<std::uint8_t> SelectedBytes(std::int64_t limit) const;
    void ShowInfo(const std::wstring& title, const std::wstring& text, bool error = false);
    std::wstring Text(std::uint32_t id) const;
    std::int64_t OriginX() const { return hex_ ? hexView_.originX : view_.originX; }

    QtViewerContext context_;
    std::unique_ptr<QtGdiText> gdi_;
    int charWidth_ = 1, charHeight_ = 1; // tmAveCharWidth, tmHeight
    wchar_t mapping_[256] = {};
    const sally::viewer::CodeTableSet* codeTables_ = nullptr; // CodeTables (shared by every viewer)
    int codeType_ = 0;                                         // CodeType: 0 Don't Convert, else the row + 1
    bool codePageAutoSelect_ = true;                           // CodePageAutoSelect
    std::wstring defaultConvert_;                              // DefaultConvert: the default conversion's name
    std::wstring path_;
    std::unique_ptr<sally::viewer::ViewerByteReader> reader_; // the viewed file, opened for each load
    sally::viewer::ViewerFileBuffer buffer_;                  // Buffer, Seek, Loaded
    bool failureQueued_ = false;
    sally::viewer::CodePageText text_;
    sally::viewer::CodePageView view_;
    sally::viewer::HexView hexView_;
    bool hex_ = false;                   // Type == vtHex
    bool wrap_ = true;                   // WrapText
    int defViewMode_ = 0;                // DefViewMode: 0 Auto-Select, 1 Text, 2 Hex
    bool canSwitchToHex_ = true;         // CanSwitchToHex: the long line not yet offered for this file
    bool canSwitchQuietlyToHex_ = false; // CanSwitchQuietlyToHex: while the file is opened, text not forced
    bool forceTextMode_ = false;         // ForceTextMode: the offer refused
    bool paintBlocked_ = false;          // SalMessageBoxViewerPaintBlocked: only the background while the box is up
    int wheelAccumulator_ = 0, hWheelAccumulator_ = 0; // MouseWheelAccumulator, MouseHWheelAccumulator
    double scrollScaleY_ = 1, scrollScaleX_ = 1;
    QWidget* menuBand_ = nullptr;
    QWidget* textArea_ = nullptr;
    QWidget* corner_ = nullptr;
    QtScrollBar* vertical_ = nullptr;
    QtScrollBar* horizontal_ = nullptr;
    QtMenuBar* menuBar_ = nullptr;
    // the selection (StartSelection, EndSelection: -1 none), the drag (MouseDrag), the search (FindOffset,
    // ResetFindOffsetOnNextPaint, SelectionIsFindResult, LastFindSeekY, LastFindOffset)
    std::int64_t startSelection_ = -1, endSelection_ = -1;
    bool mouseDrag_ = false;
    bool pressedInSelection_ = false; // a press inside the block (its drag-out): released unmoved clears it
    QPoint pressedAt_;
    std::int64_t pressedOffset_ = 0;
    QTimer autoScroll_;               // IDT_AUTOSCROLL: every 20 ms while the mouse is outside
    QPoint lastMouse_;
    bool changingSelWithShiftKey_ = false;
    std::int64_t endSelectionPrefX_ = -1; // EndSelectionPrefX: Shift+Up/Down's column
    std::int64_t findOffset_ = 0;
    bool resetFindOffset_ = true;
    bool selectionIsFindResult_ = false;
    std::int64_t lastFindSeekY_ = -1, lastFindOffset_ = -1;
    bool scrollToSelection_ = false;
    QPointer<QWidget> opener_; // the window active when this one was opened: the Find window, else the main window
    QtViewerFindOptions find_; // FindDialog: the viewer's own, from the last viewer's (GlobalFindDialog)
    bool dialogOpen_ = false; // a modal dialog of the viewer's is up
    struct Search;
    std::unique_ptr<Search> search_; // the running Find Next (FindingSoDonotSwitchToHex)
    QPointer<QtWaitWindow> wait_;    // CreateSafeWaitWindow
    sally::viewer::BigSelectionMemory bigSelection_; // TooBigSelAction
    qlonglong copies_ = 0;           // the automation's count of the copies made
    int lastFileIndex_ = -1;         // EnumFileNamesLastFileIndex
    std::int64_t toolTipOffset_ = -1; // ToolTipOffset
    QTimer toolTipTimer_;            // TTDT_INITIAL (500 ms)
    QTimer thumbTimer_;              // IDT_THUMBSCROLL: the dragged thumb applied every 20 ms
    int thumbPos_ = -1;              // VScrollWParam's position, -1 none
};
}
