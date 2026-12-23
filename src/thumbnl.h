// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ThumbnailMaker.h"

//******************************************************************************
//
// CSalamanderThumbnailMaker
//
// Used to shrink the original image into a thumbnail (common/ThumbnailMaker.h does the work, shared with
// the Qt frontends).
//

class CSalamanderThumbnailMaker : public CSalamanderThumbnailMakerAbstract
{
protected:
    CFilesWindow* Window; // panel window in whose icon-reader we operate
    ThumbnailMakerCore Core;

public:
    CSalamanderThumbnailMaker(CFilesWindow* window) : Window(window) { Core.Clear(-1); }

    // clears the object - called before processing the next thumbnail or when
    // the thumbnail from this object is no longer needed (ready or not)
    // parameter 'thumbnailMaxSize' specifies the maximum possible width and height
    // of the thumbnail in pixels; if it is -1, it is ignored
    void Clear(int thumbnailMaxSize = -1) { Core.Clear(thumbnailMaxSize); }

    // returns TRUE if a complete thumbnail is ready in this object (it was obtained
    // from the plugin)
    BOOL ThumbnailReady() { return Core.Ready(); }

    // performs thumbnail transform according to the picture's flags (SSTHUMB_MIRROR_VERT is already done,
    // SSTHUMB_MIRROR_HOR and SSTHUMB_ROTATE_90CW remain)
    void TransformThumbnail() { Core.Transform(); }

    // converts finished thumbnail to a DDB and stores its dimensions and raw data in 'data'
    BOOL RenderToThumbnailData(CThumbnailData* data);

    // if the whole thumbnail was not created and no error occurred, fills
    // the rest of the thumbnail with white (so the undefined part does not show
    // leftovers of the previous thumbnail); if not even three thumbnail rows were created,
    // nothing is filled (the thumbnail would be useless anyway)
    void HandleIncompleteImages();

    BOOL IsOnlyPreview() { return Core.OnlyPreview(); }

    // *********************************************************************************
    // methods of the CSalamanderThumbnailMakerAbstract interface
    // *********************************************************************************

    virtual BOOL WINAPI SetParameters(int picWidth, int picHeight, DWORD flags) { return Core.SetParameters(picWidth, picHeight, flags); }
    virtual BOOL WINAPI ProcessBuffer(void* buffer, int rowsCount);
    virtual void* WINAPI GetBuffer(int rowsCount) { return Core.GetBuffer(rowsCount); }
    virtual void WINAPI SetError() { Core.SetError(); }
    virtual BOOL WINAPI GetCancelProcessing();
};
