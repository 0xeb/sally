// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

/*
	Network Plugin for Open Salamander
	
	Copyright (c) 2008-2023 Milan Kase <manison@manison.cz>
	
	TODO:
	Open-source license goes here...
*/

#include "precomp.h"

#include "icons.h"
#include "StockIconTable.h"
#include "common/ui/StockIconsWin32.h"
#include "nethood.h"
#include "nethoodfs.h"
#include "globals.h"

// The bundled icon of each Icon (StockIconTable.h).
const StockIcon CNethoodIcons::s_aStockIcon[_IconLast] =
    {
        StockIcon::File,                /* IconSimpleFile	(SIID_DOCNOASSOC) */
        StockIcon::Folder,              /* IconSimpleDirectory	(SIID_FOLDER) */
        StockIcon::Workgroup,           /* IconDomainOrGroup	*/
        StockIcon::Computer,            /* IconServer		(SIID_SERVER) */
        StockIcon::Share,               /* IconShare		(SIID_SERVERSHARE) */
        StockIcon::NetworkNeighborhood, /* IconNetwork		(the same drawing as IconMain) */
        StockIcon::EntireNetwork,       /* IconEntireNetwork	(SIID_WORLD) */
        StockIcon::NetworkNeighborhood, /* IconMain		*/
        StockIcon::DriveNetwork,        /* IconNetDrive		(SIID_DRIVENET) */
};

CNethoodIcons::CNethoodIcons()
{
    m_himlSmall = NULL;
    m_himlLarge = NULL;
    m_himlTile = NULL;
}

CNethoodIcons::~CNethoodIcons()
{
    Destroy();
}

bool CNethoodIcons::Load()
{
    Destroy();

    if (!CreateImageLists())
    {
        Destroy();
        return false;
    }

    if (!LoadSystemIcons())
    {
        Destroy();
        return false;
    }

    return true;
}

HICON CNethoodIcons::GetIcon(int nSize, Icon icon) const
{
    HIMAGELIST himl;
    HICON hIcon = NULL;

    himl = GetImageList(nSize);
    if (himl != NULL)
    {
        hIcon = ImageList_GetIcon(himl, icon, ILD_NORMAL);
    }

    return hIcon;
}

void CNethoodIcons::Destroy()
{
    if (m_himlSmall != NULL)
    {
        ImageList_Destroy(m_himlSmall);
        m_himlSmall = NULL;
    }

    if (m_himlLarge != NULL)
    {
        ImageList_Destroy(m_himlLarge);
        m_himlLarge = NULL;
    }

    if (m_himlTile != NULL)
    {
        ImageList_Destroy(m_himlTile);
        m_himlTile = NULL;
    }
}

bool CNethoodIcons::CreateImageLists()
{
    UINT uFlags;
    BITMAPINFO bmi = {
        0,
    };

    uFlags = ILC_MASK | SalamanderGeneral->GetImageListColorFlags();

    m_himlSmall = ImageList_Create(16, 16, uFlags, _IconLast, 0);
    if (m_himlSmall != NULL)
    {
        ImageList_SetImageCount(m_himlSmall, _IconLast);
    }

    m_himlLarge = ImageList_Create(32, 32, uFlags, _IconLast, 0);
    if (m_himlLarge != NULL)
    {
        ImageList_SetImageCount(m_himlLarge, _IconLast);
    }

    m_himlTile = ImageList_Create(48, 48, uFlags, _IconLast, 0);
    if (m_himlTile != NULL)
    {
        ImageList_SetImageCount(m_himlTile, _IconLast);
    }

    return (m_himlSmall != NULL) && (m_himlLarge != NULL) &&
           (m_himlTile != NULL);
}

bool CNethoodIcons::LoadSystemIcons()
{
    static const int sizes[] = {16, 32, 48};
    const HIMAGELIST lists[] = {m_himlSmall, m_himlLarge, m_himlTile};

    int i;
    for (i = 0; i < _IconLast; i++)
    {
        int s;
        for (s = 0; s < 3; s++)
        {
            HICON hIcon = LoadStockIconFromModule(g_hInstance, StockIconTable, s_aStockIcon[i], sizes[s]);
            if (hIcon != NULL)
            {
                ImageList_ReplaceIcon(lists[s], i, hIcon);
                DestroyIcon(hIcon);
            }
        }
    }

    return true;
}

HIMAGELIST CNethoodIcons::GetImageList(int nSize) const
{
    switch (nSize)
    {
    case SALICONSIZE_16:
        return m_himlSmall;

    case SALICONSIZE_32:
        return m_himlLarge;

    case SALICONSIZE_48:
        return m_himlTile;
    }

    assert(0);
    return NULL;
}
