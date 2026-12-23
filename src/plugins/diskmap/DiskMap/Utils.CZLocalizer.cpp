// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "Utils.CZLocalizer.h"
#include "../../../common/IModuleLoader.h"

CZLocalizer* CZResourceString::s_localizer = NULL;

#ifdef SAL_POSIX_PLUGIN
extern CSalamanderGeneralAbstract* SalamanderGeneral;
namespace
{
// on POSIX the plugin's strings are its catalog, which Sally attaches to the module: read through the SDK, as the other
// plugins read theirs (the module loader of the plugin's own platform copy has no catalog); LoadStringW's contract
int LoadLocalized(HINSTANCE module, int id, wchar_t* buffer, int capacity)
{
    std::wstring text;
    if (buffer == NULL || capacity < 2 || !SPLLoadStrOwned(SalamanderGeneral, module, id, text))
        return 0;
    const size_t length = text.size() < static_cast<size_t>(capacity - 1) ? text.size() : static_cast<size_t>(capacity - 1);
    text.copy(buffer, length);
    buffer[length] = L'\0';
    return static_cast<int>(length);
}
} // namespace
#endif

CZLocalizer::CZLocalizer(HINSTANCE HModule)
{
    //first populate the error message
    //this->_errlen = ARRAYSIZE(szStrLoadError);
    //_tcscpy(_buffer, szStrLoadError);
    //load all strings - we cannot delay it because thread synchronization would be required
    this->_freepos = this->_buffer;
    // ARRAYSIZE, not sizeof: this is wchar_t* arithmetic, so a byte count would put _bufferend
    // twice as far out as the buffer reaches and LoadStringW would be told it has double the real
    // capacity - writing past _buffer into _start[]/_length[]/_freepos once the strings outgrow it.
    this->_bufferend = this->_buffer + ARRAYSIZE(this->_buffer);
    for (int i = IDS_DISKMAP_FIRST; i <= IDS_DISKMAP_LAST; i++)
    {
        // Room for at least one character plus its terminator; a full buffer takes the fallback.
        const ptrdiff_t remaining = this->_bufferend - this->_freepos;
        int size = (remaining >= 2)
#ifdef SAL_POSIX_PLUGIN
                       ? LoadLocalized(HModule, i, this->_freepos, (int)remaining)
#else
                       ? LoadStringResourceTo(HModule, i, this->_freepos, (int)remaining)
#endif
                       : 0;
        if (size == 0) //not found, or no room left
        {
            this->_start[i - IDS_DISKMAP_FIRST] = szStrLoadError;
            this->_length[i - IDS_DISKMAP_FIRST] = ARRAYSIZE(szStrLoadError);
        }
        else
        {
            this->_start[i - IDS_DISKMAP_FIRST] = this->_freepos;
            this->_length[i - IDS_DISKMAP_FIRST] = size;
            this->_freepos += size + 1;
        }
    }
    CZResourceString::s_localizer = this;
    //		CZLocalizer::s_instance = this;
}