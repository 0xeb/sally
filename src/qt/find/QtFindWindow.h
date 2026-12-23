// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "dialogs/QtDialogHost.h"
#include "common/FilterCriteria.h"
#include "common/PaneColumnText.h"
#include "common/find/FindFoundItem.h"
#include "common/find/FindIgnore.h"
#include "common/find/FindLog.h"
#include "common/ui/FindLayout.h"
#include "mainwindow/QtMainFrameSpec.h"
#include "mainwindow/QtMainClientSpec.h"

#include <functional>
#include <QPointer>
#include <memory>
#include <string>
#include <vector>

class IFileSystem;
class QTimer;

namespace sally::qt
{
class QtMenuBar;
class QtMainFrame;
class QtFindSearch;

struct QtFindWindowContext
{
    std::function<QtMenuBar*(const std::vector<std::wstring>& labels, const std::vector<std::vector<QtMenuPopupRow>>& rows,
                             QWidget* parent)>
        menuBar;
    QtMenuFontSpec envFont;
    PaneCellFormats cells;
    IFileSystem* files = nullptr;
    wchar_t separator = L'\\';
    std::function<void(const std::wstring& folder, const std::wstring& name)> focusFile, openFile;
    std::function<std::function<bool()>()> captureFocusTarget;
    std::function<void(const std::wstring& folder, const std::wstring& name, bool alternate)> viewFile;
    std::function<void(const sally::find::FindPreset& searched)> viewerFind;
    std::function<void(const std::wstring& folder, const std::wstring& name)> editFile;
    std::shared_ptr<QtFindKept> kept;
    std::function<void(QWidget* owner, const QPoint& at, const std::wstring& text)> showHint;
    std::function<std::wstring(const std::wstring& name, bool isDir)> nameText;
    std::function<void(const std::wstring& full, QWidget* owner)> uncToClipboard;
    std::function<void(const std::vector<std::wstring>& paths, bool cut)> filesToClipboard;
    std::function<void(QWidget* owner, const std::wstring& start, std::uint32_t titleId, std::uint32_t textId,
                       std::function<void(const std::wstring&)> chosen)>
        pickFolder;
};

class QtFindWindow final : public QtDialogHost
{
public:
    void FitColumnWidths();
    QtFindWindow(const CLanguageCatalog& catalog, const std::wstring& lookIn, const QtControlPainter& painter,
                 QtFindWindowContext context, QWidget* centreOn);
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    void CaretAtStart();

    ~QtFindWindow() override;
    std::pair<std::uint64_t, std::uint64_t> DialogRevisions() const;

protected:
    void ClientResized() override;
    void Command(std::uint32_t id) override;
    void Clicked(std::uint32_t id) override;
    void keyPressEvent(QKeyEvent* event) override;
    void changeEvent(QEvent* event) override;
    void PaintBackground(QImage& client) const override;

private:
    void Layout();
    bool ActionEnabled(unsigned command, bool original) const;
    void OpenPalette();
    void AttachActions(QtDialogHost& dialog, const std::wstring& context);
    find::FindPreset CurrentPreset() const;
    void LoadPreset(const find::FindPreset& preset, bool initial);
    bool SavedAction(const std::wstring& id, bool run);
    bool NamedAction(const std::wstring& id, bool run);
    void OpenChoices(unsigned command);
    std::function<bool()> CaptureActionTarget() const;
    void PrepareMenu(std::vector<QtMenuPopupRow>& rows);
    std::vector<std::wstring> savedMenu_;
    std::uint64_t menuRevision_ = 0;
    QPointer<QtMainFrame> actionHost_;
    std::uint64_t resultsGeneration_ = 0;
    void SetContentVisible(bool visible);
    void ExpressionsMenu();
    void LookInMenu();
    void OnCutOrCopy(bool cut);
    void OnCopyName(std::uint32_t id);
    void OnProperties();
    void ApplyFullRow();
    void SetLookIn(const std::wstring& text, int caret);
    void UpdateAdvancedText();
    int StatusBarHeight() const;
    void SetTwoStatusParts(bool two);
    std::wstring String(std::uint32_t id) const;
    bool Checked(std::uint32_t id) const;
    void SetChecked(std::uint32_t id, bool checked);

    const CLanguageCatalog& catalog_;
    sally::find::FindLayoutParams params_;
    bool expanded_ = true;
    bool hexMode_ = false, regular_ = false;
    int combosH_ = 0;
    SalFilterCriteria criteria_;
    QtMenuBar* menuBar_ = nullptr;
    std::vector<QtMenuPopupRow> findPopupRows_;
    QtFindWindowContext context_;
    void InitColumns();

    bool ValidateData();
    bool TransferData();
    void KeepPlacement();
    void CloseRequested(bool escape);
    void Ask(std::uint32_t text, std::uint32_t checkText, bool* confirm, std::function<void(bool yes)> answered);
    bool processingEscape_ = false;
    bool asking_ = false;
    void StartSearch(std::uint32_t command);
    void StopSearch();
    void UpdateListViewItems();
    void EnableToolBar();
    void EnableControls();
    void UpdateStatusText();
    void OnFocusFile();
    void ShowLog();
    void EditIgnoreList();
    sally::find::FindLog log_;
    std::vector<sally::find::FindIgnoreEntry> ignore_;
    std::vector<sally::find::FindIgnoreEntry>& IgnoreList();
    bool ignoreLoaded_ = false;
    void OnViewEditFile(bool edit, bool alternate);
    void SortItems(int sortBy);
    void HideRows(bool duplicates);
    void OnDelete(bool toRecycle);
    void AskDuplicates();
    unsigned duplicates_ = 0;
    unsigned duplicatesAsked_ = 0;
    void RemoveDeletedItems(int lastFocusedIndex, const sally::find::FindFoundItem& lastFocused);
    void OnOpen(bool onlyFocused);
    void OnSaveResults();
    void OnLoadResults();
    void BrowseResultsFile(bool save, std::function<void(const std::wstring& file, int format)> chosen);
    void ShowResultsError(std::uint32_t text, const std::wstring& error);
    bool CellPath(QImage& cell, const QRect& box, int item, bool selected, bool listFocused) const;
    std::unique_ptr<QtFindSearch> search_;
    bool searchInProgress_ = false;
    std::vector<sally::find::FindFoundItem> found_;
    int foundVisibleCount_ = 0;
    std::wstring findNowText_;
    QTimer* repaint_ = nullptr;
};
}
