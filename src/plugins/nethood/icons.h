// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
	Network Plugin for Open Salamander
	
	Copyright (c) 2008-2023 Milan Kase <manison@manison.cz>
	
	TODO:
	Open-source license goes here...
*/

#pragma once

#include "common/ui/StockIconNames.h"

/// Icon cache.
class CNethoodIcons
{
public:
    /// Identifier of the supported icon.
    enum Icon
    {
        IconSimpleFile,
        IconSimpleDirectory,
        IconDomainOrGroup,
        IconServer,
        IconShare,
        IconNetwork,
        IconEntireNetwork,
        IconMain,
        IconNetDrive,

        /// Number of supported icons.
        _IconLast,

    };

private:
    /// Handle to the image list containing small (16x16) icons.
    HIMAGELIST m_himlSmall;

    /// Handle to the image list containing large (32x32) icons.
    HIMAGELIST m_himlLarge;

    /// Handle to the image list containing tile (48x48) icons.
    HIMAGELIST m_himlTile;

    /// The bundled icon of each Icon (StockIconTable.h).
    static const StockIcon s_aStockIcon[_IconLast];

    void Destroy();

    bool CreateImageLists();

    bool LoadSystemIcons();

public:
    /// Constructor.
    CNethoodIcons();

    /// Destructor.
    ~CNethoodIcons();

    /// Loads the icons from the system into the icon cache.
    /// \return If all the icons are successfully loaded the return
    ///         value is true. If the method fails the return value
    ///         is false.
    bool Load();

    /// Retrieves appropriate image list.
    /// \param nSize Size of the icons required. One of the
    ///        SALICONSIZE_xxx values.
    /// \return Returns handle to the image list. The return value
    ///         is NULL if the nSize parameter is invalid or the
    ///         required image list is not loaded.
    HIMAGELIST GetImageList(int nSize) const;

    /// Returns appropriate network icon.
    /// \param nSize Size of the requested icon. This is one
    ///        of the SALICONSIZE_xxx constans.
    /// \param icon Identifier of the icon to retrieve. This is
    ///        value from the Icon enumeration.
    /// \return If the method succeeds the return value is handle
    ///         to the requested icon. The caller is responsible
    ///         for destroying the icon using the DestroyIcon function
    ///         when it no longer needs it. If the method fails the
    ///         return value is NULL.
    HICON GetIcon(int nSize, Icon icon) const;
};
