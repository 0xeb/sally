// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtMainMenuPopups.h"

#include "QtLanguage.h"
#include "common/ui/FindMenuTemplate.h"
#include "common/ui/MainMenuTemplate.h"
#include "common/ui/MenuHotKeys.h"
#include "common/ui/ViewModeMenu.h"
#include "texts.rh2"

#include <algorithm>
#include <QChar>
#include <QString>

#include <functional>
#include <iterator>

namespace sally::qt
{
std::vector<std::vector<QtMenuPopupRow>> TemplateMenuPopups(const MainMenuRow* template_, size_t count,
                                                           const std::function<std::wstring(std::uint32_t)>& text,
                                                           unsigned char skill, std::vector<unsigned>* labelIds)
{
    size_t next = 0;
    auto popupRows = [&](auto&& self, size_t row) -> std::vector<QtMenuPopupRow> {
        std::vector<QtMenuPopupRow> rows;
        while (row < count && template_[row].type != MainMenuPopupEnd)
        {
            const MainMenuRow& r = template_[row];
            QtMenuPopupRow popupRow;
            popupRow.separator = r.type == MainMenuSeparator;
            popupRow.submenu = r.type == MainMenuPopupBegin;
            popupRow.imageIndex = r.imageIndex;
            popupRow.id = r.id;
            if (!popupRow.separator)
                popupRow.text = text(static_cast<std::uint32_t>(r.textResId));
            row++;
            if (popupRow.submenu)
            {
                popupRow.children = self(self, row);
                row = next + 1;
            }
            if ((r.skill & skill) != 0)
                rows.push_back(popupRow);
        }
        next = row;
        return rows;
    };
    std::vector<std::vector<QtMenuPopupRow>> popups;
    const std::vector<QtMenuPopupRow> labels = popupRows(popupRows, 1);
    for (const QtMenuPopupRow& label : labels)
    {
        popups.push_back(label.children);
        if (labelIds != nullptr)
            labelIds->push_back(label.id);
    }
    return popups;
}

bool SpecialFolderCommand(unsigned id, QtSpecialFolder& folder)
{
    switch (id)
    {
    case CM_OPENDESKTOP: folder = QtSpecialFolder::Desktop; return true;
    case CM_OPENMYCOMP: folder = QtSpecialFolder::Computer; return true;
    case CM_OPENCONROLPANEL: folder = QtSpecialFolder::ControlPanel; return true;
    case CM_OPENNETNEIGHBOR: folder = QtSpecialFolder::Network; return true;
    case CM_OPENRECYCLEBIN: folder = QtSpecialFolder::RecycleBin; return true;
    case CM_OPENFONTS: folder = QtSpecialFolder::Fonts; return true;
    case CM_OPENPRINTERS: folder = QtSpecialFolder::Printers; return true;
    case CM_OPENRECENT: folder = QtSpecialFolder::Recent; return true;
    case CM_OPENPERSONAL: folder = QtSpecialFolder::Documents; return true;
    case CM_OPENTEMPLATES: folder = QtSpecialFolder::Templates; return true;
    case CM_OPENSENDTO: folder = QtSpecialFolder::SendTo; return true;
    case CM_OPENDESKTOPDIR: folder = QtSpecialFolder::DesktopDirectory; return true;
    case CM_OPENSTARTMENU: folder = QtSpecialFolder::StartMenu; return true;
    case CM_OPENPROGRAMS: folder = QtSpecialFolder::Programs; return true;
    case CM_OPENSTARTUP: folder = QtSpecialFolder::Startup; return true;
    default: return false;
    }
}

std::vector<std::vector<QtMenuPopupRow>> MainMenuPopups(const QtLanguage& language, unsigned char skill,
                                                       std::vector<unsigned>* labelIds)
{
    std::vector<std::vector<QtMenuPopupRow>> popups = TemplateMenuPopups(
        MainMenuRows, std::size(MainMenuRows), [&language](std::uint32_t id) { return language.String(id); }, skill, labelIds);
    auto sortBy = [&](bool left) {
        static const unsigned leftIds[] = {CM_LEFTNAME, CM_LEFTEXT, CM_LEFTTIME, CM_LEFTSIZE, CM_LEFTATTR};
        static const unsigned rightIds[] = {CM_RIGHTNAME, CM_RIGHTEXT, CM_RIGHTTIME, CM_RIGHTSIZE, CM_RIGHTATTR};
        static_assert(std::size(leftIds) == std::size(SortByMenuRows), "the sort types");
        std::vector<QtMenuPopupRow> rows;
        for (size_t i = 0; i < std::size(SortByMenuRows); i++)
        {
            QtMenuPopupRow row;
            row.text = language.String(static_cast<std::uint32_t>(SortByMenuRows[i].textResId));
            row.imageIndex = SortByMenuRows[i].imageIndex;
            row.id = left ? leftIds[i] : rightIds[i];
            row.checked = static_cast<int>(i) == SortByDefault;
            rows.push_back(row);
        }
        QtMenuPopupRow separator;
        separator.separator = true;
        rows.push_back(separator);
        QtMenuPopupRow options;
        options.text = language.String(IDS_MENU_LEFT_SORTOPTIONS);
        options.id = CM_SORTOPTIONS;
        rows.push_back(options);
        return rows;
    };
    for (std::vector<QtMenuPopupRow>& popup : popups)
        for (QtMenuPopupRow& row : popup)
            if (row.id == CML_LEFT_SORTBY || row.id == CML_RIGHT_SORTBY)
                row.children = sortBy(row.id == CML_LEFT_SORTBY);
    for (std::vector<QtMenuPopupRow>& popup : popups)
        for (QtMenuPopupRow& row : popup)
            if (row.id == CML_COMMANDS_FOLDERS)
            {
                std::vector<QtMenuPopupRow> kept;
                for (const QtMenuPopupRow& r : row.children)
                {
                    QtSpecialFolder folder;
                    if (!r.separator && SpecialFolderCommand(r.id, folder) && !QtPlatformHasSpecialFolder(folder))
                        continue;
                    if (r.separator && (kept.empty() || kept.back().separator))
                        continue;
                    kept.push_back(r);
                }
                while (!kept.empty() && kept.back().separator)
                    kept.pop_back();
                row.children = std::move(kept);
            }
    for (std::vector<QtMenuPopupRow>& popup : popups)
        for (QtMenuPopupRow& row : popup)
            if (row.id == CM_LAST_PLUGIN_CMD)
                row.unavailable = true;
    for (std::vector<QtMenuPopupRow>& popup : popups)
        for (QtMenuPopupRow& row : popup)
            if (row.id == CML_FILES_NEW)
            {
                QtMenuPopupRow none;
                none.text = language.String(IDS_NEWISNOTAVAILABLE);
                none.unavailable = true;
                row.children = {none};
            }
    for (std::vector<QtMenuPopupRow>& popup : popups)
        for (size_t i = 0; i < popup.size(); i++)
            if (popup[i].id == CML_LEFT_VIEWS1 || popup[i].id == CML_RIGHT_VIEWS1)
            {
                std::vector<QtMenuPopupRow> views;
                for (int t = 1; t <= static_cast<int>(std::size(ViewTemplateDefaultNameIds)); t++)
                {
                    QtMenuPopupRow view;
                    view.text = ViewModeMenuLabel(
                        language.String(static_cast<std::uint32_t>(ViewTemplateDefaultNameIds[t - 1])), t);
                    view.radio = true;
                    view.checked = t == ViewTemplateDefault;
                    view.id = (popup[i].id == CML_LEFT_VIEWS1 ? CM_LEFTMODE_1 : CM_RIGHTMODE_1) + static_cast<unsigned>(t);
                    views.push_back(view);
                }
                popup.insert(popup.begin() + static_cast<std::ptrdiff_t>(i) + 1, views.begin(), views.end());
                break;
            }
    return popups;
}

std::vector<std::vector<QtMenuPopupRow>> FindMenuPopups(const std::function<std::wstring(std::uint32_t)>& text,
                                                       std::vector<std::wstring>* labels)
{
    std::vector<std::vector<QtMenuPopupRow>> popups =
        TemplateMenuPopups(FindMenuRows, std::size(FindMenuRows), text, MainMenuAdvanced, nullptr);
    if (labels != nullptr)
        for (size_t row = 1, depth = 0; row < std::size(FindMenuRows); row++)
        {
            const MainMenuRow& r = FindMenuRows[row];
            if (r.type == MainMenuPopupBegin && depth++ == 0)
                labels->push_back(text(static_cast<std::uint32_t>(r.textResId)));
            else if (r.type == MainMenuPopupEnd && depth-- == 0)
                break;
        }
    return popups;
}

void AssignHotKeys(std::vector<QtMenuPopupRow>& rows)
{
    std::vector<MenuHotKeyRow> keys(rows.size());
    for (size_t i = 0; i < rows.size(); i++)
    {
        keys[i].textRow = !rows[i].separator;
        keys[i].text = rows[i].text;
        keys[i].noHotKey = rows[i].id == CM_LAST_PLUGIN_CMD;
    }
    AssignMenuHotKeys(
        keys, [](wchar_t c) { return QChar(static_cast<char16_t>(c)).isLetter(); },
        [](wchar_t c) {
            const char16_t u = QChar(static_cast<char16_t>(c)).toUpper().unicode();
            return u < 256 ? static_cast<wchar_t>(u) : c;
        },
        [](wchar_t c) { return QChar(static_cast<char16_t>(c)).decomposition().size() > 1; });
    for (size_t i = 0; i < rows.size(); i++)
        rows[i].text = keys[i].text;
}
}
