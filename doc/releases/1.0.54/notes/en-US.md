<!-- SPDX-FileCopyrightText: 2026 Elias Bachaalany -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

- **Sally is now a file manager for Windows, Linux and macOS.** It runs natively on Linux (x64 and ARM64) and on Macs with Apple silicon, from the same core as on Windows: the dual panels and tabs, the keyboard workflow, Find, the viewers, configuration and the Command Palette.
- **Two lines, released side by side for the foreseeable future:** **Sally**, the native Windows release, and **Sally Qt**, for Linux, macOS and Windows. Sally Qt is in alpha and a work in progress; Sally for Windows stays the one to rely on.
- On Linux and macOS, the archive plugins open, extract and pack ZIP, 7-Zip, RAR, TAR, ARJ, LHA, ISO, CHM, MIME, OLE, PAK and FAT disk images, File Comparator compares files, and DiskMap shows what takes up a folder's space. Plugins built on Windows services (FTP, Registry Editor, Undelete, Network, the image and media viewers and others) are not there yet.
- Linux: one self-contained folder; unzip it and run `./sally-qt` on Ubuntu 24.04, Fedora 40, Debian 13 or newer, on X11 or XWayland.
- macOS: `Sally.app` for Apple silicon. Sally keeps its Ctrl shortcuts as on Windows and Linux, and opens, reveals and shows file properties with Finder.
- Every language now lives in shared catalogs read by Sally, its plugins and the Linux and macOS builds.
- Sally speaks Arabic, its thirteenth language, on Windows, Linux and macOS. Its layout still reads left to right; the right-to-left layout comes later.
- Fixed the first start after a while taking up to a minute on "Reading configuration from registry...": Sally no longer opens every plugin to read its commands while it starts.
- Fixed files with extensions of eight characters or more (such as `.sas7bdat`) sometimes showing the generic icon instead of their own.
- Fixed the FTP Client plugin not loading on Windows set to use UTF-8 for worldwide language support, or to Chinese or Korean.
- Fixed Find's Path column opening very narrow, and stripes appearing in the results while widening it.
