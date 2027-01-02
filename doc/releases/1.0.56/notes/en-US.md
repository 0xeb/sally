<!-- SPDX-FileCopyrightText: 2026 Elias Bachaalany -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

- **Folder Tree on network shares**: Press Ctrl+Shift+E on a mapped network drive, a Windows UNC share (`\\server\share`), or a mounted network share on Linux and macOS to browse its folder tree beside a synchronized Files tab.
- **Pack dialog & retired DOS archivers**: Pressing Alt+F5 now selects `ZIP (Plugin)` by default instead of a legacy DOS archiver (#217). Legacy 16-bit MS-DOS archivers and external PKZIP have been retired; existing configurations migrate automatically on startup while keeping Win32 JAR, RAR, ARJ and ACE alongside Sally's built-in archive plugins.
- **Edit New File (Shift+F4)**: The arrow menu now offers three choices — *Save current file name as default*, *Revert default file name to new.txt* (sets `new.txt` as the fixed default), and *Use name derived from focused item* — and saves your choice immediately even when automatic configuration saving on exit is turned off (#216).
- **Panel folder visibility after Folder Tree**: Closing a Folder Tree tab, stopping synchronization, relinking, or reopening a closed companion tab now restores subdirectories and `..` automatically unless you explicitly toggled *Show folders*; opening a folder in a new tab always shows folders by default (#218).
- **WinSCP Change Drive menu**: WinSCP's item in the Change Drive menu (Alt+F1 / Alt+F2) now aligns in the description column instead of widening the drive-letter column (#215).
