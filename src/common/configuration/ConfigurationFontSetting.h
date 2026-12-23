// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "../ConfigViewer.h"
#include "../IRegistry.h"
#include <algorithm>

namespace sally::configuration
{
    struct FontSetting
    {
        bool custom = false;
        viewer::ViewerFont font{L"MS Shell Dlg 2", -11, 400, 0, 1, 0, 0, 0, 0};
        bool operator==(const FontSetting& other) const { return custom == other.custom && (!custom || font == other.font); }
    };

    inline int FontPoints(int height, int dpi)
    {
        const auto pixels = height < 0 ? -static_cast<long long>(height) : static_cast<long long>(height);
        dpi = dpi > 0 ? dpi : 96;
        return static_cast<int>(std::clamp((pixels * 72 + dpi / 2) / dpi, 1LL, 65535LL));
    }

    inline bool ConfigurationFontIsCustom(bool choiceStored, bool choice, bool fontLoaded, bool panelChoice, bool panelFontLoaded)
    {
        return choiceStored ? choice && fontLoaded : panelChoice && panelFontLoaded;
    }

    inline FontSetting ReadPanelFontSetting(IRegistry& registry, HKEY config)
    {
        FontSetting choice;
        DWORD on = 0;
        registry.GetDWord(config, L"Use Custom Panel Font", on);
        std::wstring text;
        const bool loaded = (registry.GetString(config, L"Panel Font W", text).success && viewer::ParseViewerFont(text, choice.font)) ||
                            (registry.GetString(config, L"Panel Font", text).success && viewer::ParseViewerFont(text, choice.font));
        choice.custom = on != 0 && loaded;
        return choice;
    }

    inline FontSetting ReadFontSetting(IRegistry& registry, HKEY config)
    {
        FontSetting choice;
        DWORD on = 0;
        const bool separate = registry.GetDWord(config, L"Use Custom Configuration Font", on).success;
        if (!separate)
            registry.GetDWord(config, L"Use Custom Panel Font", on);
        const std::wstring name = separate ? L"Configuration Font" : L"Panel Font";
        std::wstring text;
        const bool loaded = (registry.GetString(config, (name + L" W").c_str(), text).success && viewer::ParseViewerFont(text, choice.font)) ||
                            (registry.GetString(config, name.c_str(), text).success && viewer::ParseViewerFont(text, choice.font));
        choice.custom = separate ? ConfigurationFontIsCustom(true, on != 0, loaded, false, false)
                                 : ConfigurationFontIsCustom(false, false, false, on != 0, loaded);
        return choice;
    }
}
