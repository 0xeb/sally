<p align="center">
  <a href="https://get-sally.app/"><img src="https://get-sally.app/images/gecko_01-mascot.png" alt="Sally, the glasses-wearing Gecko holding a folder beside her desk" width="200"></a>
</p>

<h1 align="center">Sally</h1>

<p align="center"><strong>Your friendly file manager</strong></p>

[![Release](https://img.shields.io/github/v/release/0xeb/sally)](https://github.com/0xeb/sally/releases)
[![Build](https://img.shields.io/github/actions/workflow/status/0xeb/sally/pr-cmake.yml?label=build)](https://github.com/0xeb/sally/actions)
[![Stars](https://img.shields.io/github/stars/0xeb/sally?style=social)](https://github.com/0xeb/sally)
[![License: GPL v2](https://img.shields.io/badge/License-GPLv2-blue.svg)](LICENSE)

Sally is a fast, keyboard-first dual-panel file manager for Windows, Linux and macOS. It keeps the classic [Open Salamander](https://github.com/OpenSalamander/salamander) workflow alive and moves it forward for current machines: tabs in both panels, Folder Tree tabs and linked navigation, Unicode and long paths, dark mode, Windows Terminal integration, native ARM64, modern viewing, active plugin packaging, native Linux and macOS builds, built-in languages, and a real release pipeline.

Source builds include WinSCP (SFTP Client) and PictView as regular bundled plugins
on native Windows and Qt Windows/Linux/macOS. POSIX builds require the pinned
[image codecs](cmake/dependencies/image-codecs/README.md); missing dependencies
stop configuration. Normal builds and release ZIPs check both plugin modules,
their discovery entries and WinSCP's adjacent SSH backend.

<p align="center">
  <a href="https://github.com/0xeb/sally/releases/latest"><img alt="Download Sally" src="https://img.shields.io/badge/Download-Sally-1e6fd9?style=for-the-badge"></a>
  <a href="https://paypal.me/EliasBachaalany"><img alt="Donate with PayPal" src="https://img.shields.io/badge/Donate-PayPal-0070e0?style=for-the-badge&logo=paypal&logoColor=white"></a>
  <a href="https://buymeacoffee.com/0xeb"><img alt="Buy Me a Coffee" src="https://img.shields.io/badge/Buy_Me_a_Coffee-FFDD00?style=for-the-badge&logo=buymeacoffee&logoColor=black"></a>
  <a href="https://github.com/0xeb/sally"><img alt="Star Sally on GitHub" src="https://img.shields.io/github/stars/0xeb/sally?style=for-the-badge&logo=github&label=Star&color=24292f"></a>
</p>

<p align="center">
  <a href="https://get-sally.app/">Website</a> ·
  <a href="https://get-sally.app/manual/">Manual</a> ·
  <a href="https://get-sally.app/manual/sally/shortcuts_keyboard.html">Keyboard shortcuts</a> ·
  <a href="https://get-sally.app/changelog/">Changelog</a> ·
  <a href="https://get-sally.app/get-involved/">Ways to help</a>
</p>

<p align="center">
  <img src="doc/images/sally-dark-panels.png" alt="Sally in dark mode with two panels, three tabs in the left panel (two of them colored), and Greek and Cyrillic folder names" width="900">
  <br>
  <em>Sally in dark mode on Windows with colored tabs and dark scroll bars in both panels.</em>
</p>

<p align="center">
  <a href="doc/images/sally-dark-folder-tree.png"><img src="doc/images/sally-dark-folder-tree.png" alt="Sally 1.0.52 in dark mode with the Projects folder selected in a Folder Tree on the left and its files in the synchronized Files tab on the right" width="900"></a>
  <br>
  <em>Folder Tree tabs, new in Sally 1.0.52: browse folders on the left with a synchronized Files tab on the right.</em>
</p>

See the [screenshot gallery](https://get-sally.app/screenshots/) for light mode,
Folder Tree navigation, archive browsing, viewers, Find and plugin dialogs.

## Why Sally

Open Salamander became loved because it made serious file work feel direct: two panels, fast keyboard commands, rich viewers, archive handling, plugins, and a compact Win32 UI that stays out of the way. Sally preserves that muscle memory while removing the places where the original codebase was showing its age.

- **Command palette and custom shortcuts (new in 1.0.50)**: find commands by name or plugin with `Ctrl+Shift+P`, see effective shortcuts, and customize bindings for each window and profile.
- **Configuration profiles**: keep separate setups side by side. Each profile has its own settings and shortcuts and runs in its own window; pick one for the next start, or launch it directly with `sally.exe -profile name`.
- **Tabs in both panels**: keep several folders, archives and FTP sites open per panel, each with its own view, sort, filter, selection and history, and get them back at the next start.
- **Folder Tree tabs and linked navigation (new in 1.0.52)**: browse folders in a tree beside a linked Files tab, with folder navigation following in both directions.
- **Built for real file names**: Unicode and Windows long paths work through copy, move, delete, rename, drag/drop, panel state, directory history, Find, viewers, editors, startup paths, and network/UNC navigation.
- **Classic workflow, current polish**: the dense dual-panel interface remains, now with `Light`, `Dark`, and `System` theme modes across the core UI and first-party plugins.
- **Small project, fast movement**: user reports have turned into fixes for ARM64 FTP, Unicode context menus, viewer edge cases, Windows 11 automation changes, network long paths, release packaging, and translations.
- **Open and actively shipped**: runtime zips, symbols, and x64/x86/ARM64 builds are published through GitHub Releases.
- **AI-assisted development velocity**: AI helps grind through modernization work, tests, translations, and release plumbing while the project stays open source and user-driven.

## Feature Highlights

### Folder Tree Tabs And Linked Navigation — New In 1.0.52

On a local or network-share folder tab, choose **Folder tree** from its tab menu or press `Ctrl+Shift+E`. Sally shows the drive's or share's folder tree (`\\server\share\`, mapped network drives, or mounted shares on Linux and macOS) and creates a linked Files tab in the opposite panel.

In the tree, `Ctrl+Down` scrolls down one row, moving the visible folders upward; `Ctrl+Up` scrolls the other way. Hold the keys to keep scrolling. The selected folder and keyboard focus stay in place, even when the folder scrolls off-screen, and the linked Files tab does not navigate. These commands also work while typing a folder search and can be reassigned in Keyboard configuration. On macOS, use the physical Control key; if Mission Control or App Exposé intercepts the shortcuts, rebind them in Sally or macOS Keyboard settings.

- Folder navigation follows in both directions. Matching tab markers identify the pair; closing, duplicating or reopening one tab leaves the other alone. Regular Files tabs can also synchronize with each other.
- Type to search folders in expanded branches, and sort the tree by Name or Date modified using its tab badge. The linked Files tab keeps its own sorting.
- Copy, move, rename or delete the selected Tree folder, open Properties, calculate occupied space, use Hot Paths, or run compatible folder-capable plugin commands.
- The linked Files tab hides folders by default; use **Show folders** in its tab menu to reveal them. **Options > Configuration > Tabs** groups tab, synchronization and destination-suggestion preferences.

Press `Ctrl+Shift+E` again, or choose **Return to file list**, to return to the selected folder with your original Files view. You can change the shortcut in Keyboard configuration.

The linked file list can hide folders on disk. Inside an archive it keeps folders and the parent row available, so you can browse the archive normally.

<p align="center">
  <a href="doc/images/sally-tree-return.png"><img src="doc/images/sally-tree-return.png" alt="Folder Tree beside its linked file list, with Return to file list and Ctrl+Shift+E in the tab menu" width="900"></a>
  <br>
  <em>Return to the file list at the folder selected in the tree.</em>
</p>

See [Folder Tree](https://get-sally.app/manual/sally/environment_foldertree.html) and [Synchronizing tabs](https://get-sally.app/manual/sally/environment_synchronization.html) for navigation, linking and recovery details.

### Command Palette And Custom Shortcuts — New In 1.0.50

Press `Ctrl+Shift+P` in the main window, or choose **Commands > Command palette**, to find a command without searching menus. Search by command name or plugin; the **Provider** column identifies Sally or the owning plugin, and unavailable commands explain why they cannot run. Press Enter or double-click to run a result.

Choose **Edit shortcut...** in the palette (`Alt+E` in the English UI), or open **Options > Configuration > Keyboard > Command shortcuts...**. Add aliases, replace or remove a selected binding, reset defaults, and resolve conflicts before applying changes. **Apply** activates your draft; **Save** applies and saves it to the current profile; **Cancel** discards changes since Apply.

Supported plugin windows have contextual palettes through their menus. Their existing keys stay in their own contexts: PictView keeps both `Ctrl+Shift+P` and `Ctrl+P` for Print.

<p align="center">
  <a href="doc/images/sally-light-command-palette.png"><img src="doc/images/sally-light-command-palette.png" alt="Sally 1.0.50 command palette finding PictView commands with effective shortcuts and Provider names" width="900"></a>
  <br>
  <em>Find commands by name or provider, including commands that are currently unavailable.</em>
</p>

<p align="center">
  <a href="doc/images/sally-dark-command-shortcuts.png"><img src="doc/images/sally-dark-command-shortcuts.png" alt="Sally 1.0.50 shortcut editor in dark mode with Copy selected, its F5 binding, and Add, Replace, Remove, Reset and Swap controls" width="900"></a>
  <br>
  <em>Edit a command's binding list and save shortcuts independently for each profile.</em>
</p>

See [Commands and shortcuts](https://get-sally.app/features/commands/) and [Keyboard configuration](https://get-sally.app/manual/sally/configuration_keyboard.html) for the full workflow. The screenshots show Sally 1.0.50.

### Configuration Profiles

A profile is a separate Sally configuration: its own settings, panels, shortcuts and window. Use one to try a setting or a new version without touching your usual setup, or to keep a work and a personal configuration apart.

- **Manage them in Sally**: **Options > Configuration > General > Configuration profile** shows the profile in use. **Manage profiles...** creates a profile with default settings or deletes an unused one, and **Next startup** chooses the profile for the next normal start.
- **Start one directly**: `sally.exe -profile name` opens that profile, creating it with defaults the first time; `-profile-default` opens the usual configuration. An explicit option overrides the remembered choice without changing it.
- **One window each**: the profile name leads the window title, and the single-instance option activates only a window that uses the same profile, so different profiles can run side by side.

See [Starting Sally with parameters](https://get-sally.app/manual/sally/othertask_param.html) and [General configuration](https://get-sally.app/manual/sally/configuration_gener.html).

### Tabs In Both Panels

Each panel holds as many tabs as you need, so a dual-panel workflow no longer means juggling two folders at a time.

- A tab shows a folder on disk, a place inside an archive, or a plugin file system such as FTP or the Registry. Each tab keeps its own view, sort order, filter, focused item, selection and Back/Forward history.
- `Ctrl+Shift+T` opens a tab at the current folder, `Ctrl+Shift+W` closes it, and `Ctrl+Tab`/`Ctrl+Shift+Tab` (or `Alt+Shift+Right`/`Left`) switch to the next and previous tab. The command line, which `Ctrl+Tab` used to open, is now `Ctrl+Shift+Down`. A double-click on the tab bar opens a tab, a middle-click closes one, and the mouse wheel over the bar switches.
- Right-click a tab to duplicate, rename, lock, color, move or close it, close the others, or reopen the tabs you closed. Locked tabs stay open; renamed tabs keep their name.
- Give a tab one of eight colors, separately for light and dark mode; the active colored tab shows a thin line in a stronger shade. The **+** at the right end of the tab bar opens a new tab.
- Drag tabs into order, and drop folders from a panel or from Explorer on the tab bar to open each in a new tab.
- Tabs are saved with the configuration and come back at the next start. Background tabs read their folders only when you switch to them, so many tabs do not slow startup.
- Coming from Total Commander? `Ctrl+Tab` already switches tabs; turn on its other tab keys (`Ctrl+T`, `Ctrl+W`) in Configuration, and choose whether new tabs open at the end of the bar.

### File Operations That Respect Modern Paths

Sally's biggest modernization effort is path correctness. A file manager is only trustworthy if it acts on the exact file you selected, even when that name is long, non-ASCII, on a network share, or outside the active Windows code page.

- Unicode filenames and Windows long paths up to 32,767 characters.
- Wide-path handling across copy, move, delete, rename, create directory, quick rename, F4 edit, Alt+F3 external view, drag/drop, shell paste, directory history, and panel refresh.
- Safer Find result actions: loaded result files are validated, re-statted, and guarded against lossy ANSI fallbacks before destructive or shell-backed operations.
- Long UNC and WSL-style network paths are handled in more viewer and file-operation paths.
- Non-ASCII install paths work for startup, language loading, `config.reg`, and crash reporter launch.
- Cancellable network/UNC path checks prevent unreachable saved paths from hanging startup.
- Ongoing hardening covers ADS streams, reparse points, recursive delete prompts, same-volume moves, and Unicode worker error reporting.

<p align="center">
  <img src="doc/images/sally-dark-unicode-long-path.png" alt="Sally browsing a path longer than 260 characters alongside Greek and Cyrillic folder names" width="900">
  <br>
  <em>Sally browsing a folder beyond the old 260-character path limit.</em>
</p>

### Fast Find And Safer Results

Find is not just a dialog; it is part of the file-operation surface.

- Save and load Find results.
- Preserve Unicode `Look in` roots in saved presets.
- Filter results by all items, files, or folders.
- Keep full Unicode status paths internally before display ellipsizing.
- Refuse unsafe ANSI-backed actions when a Unicode row cannot round-trip cleanly.

### Dark Mode That Keeps The Classic UI

Sally adds early dark-mode support without turning the app into a different product.

- Configure it under `Options` > `Configuration...` > `Appearance` > `Theme` > `Mode`.
- Choose `Light`, `Dark`, or `System` to follow the Windows app theme.
- Windows High Contrast remains authoritative and disables custom dark painting.
- Recent releases polished common dialogs, Find controls, About, size results, file panels, and bundled plugin surfaces.

Configuration can be resized in both directions. Appearance includes a Gecko application icon and independent Splash/About color, shade, lettering and font choices, with a preview before applying changes.

### Modern Viewing

The viewer stack has moved away from legacy Internet Explorer-era assumptions.

- WebView2-based Web Viewer replaces the old IE WebBrowser control.
- Markdown renders with images and GitHub-style CSS support.
- Web Viewer can handle HTML, Markdown, XML, SVG, PNG, and related preview workflows.
- BOM-marked UTF-8, UTF-16LE, and UTF-16BE text files open decoded in Auto/Text mode while Hex mode still shows raw bytes.
- Viewer fixes cover final-line navigation, decoded row clipping, Unicode windows, prompt ownership, and WebView2 process cleanup.

### Windows Terminal And Shell Integration

Sally meets the tools you already use instead of assuming a bare `cmd.exe`.

- **Preferred command shell**: Sally discovers **Windows Terminal** (`wt.exe`), reads its Stable, Preview, and unpackaged profiles, and builds a dynamic `Commands` > `Windows Terminal` submenu. Launch any profile — PowerShell, a WSL distribution, or Command Prompt — straight into the active panel's folder.
- **Set your default**: `Commands` > `Default Shell...` picks what the Command Shell action (`Num /`) opens — `%COMSPEC%`, the Terminal default, or a named profile — and remembers it. One-off profile launches never overwrite the saved default, and the submenu simply disappears when Windows Terminal is not installed.
- **Rich icon overlays**: version-control and cloud status badges from tools like TortoiseGit, TortoiseSVN, OneDrive, Dropbox, and Google Drive appear in the panels — and Sally can show more of them at once than Explorer's tighter overlay-handler limit allows.

### Startup Profiles And Actions

From 1.0.37, `-profile name` uses a separate named configuration, and `-do view`
or `-do edit` opens the active panel's focused item in its configured viewer or editor.
A panel path can name a file, so a shortcut can open a picture immediately:

```text
sally.exe -profile preview -l "C:\Pictures\beach.jpg" -p 1 -do view
```

Configuration > General > Configuration profile manages named profiles and chooses
the profile for the next normal startup. Save the choice and restart Sally.
An explicit `-profile name` overrides that choice; `-profile-default` selects the
usual configuration without changing the saved startup preference. Single-instance
activation routes to a window using the same profile.

See [Starting Sally with Parameters](https://get-sally.app/manual/sally/othertask_param.html)
for the full syntax and single-instance limitations.

### Bundled Plugins

Current Sally builds package a broad first-party plugin set instead of leaving users to assemble the basics.

- Archive and package tools: 7-Zip, ZIP, TAR, UnRAR, UnISO, UnARJ, UnCAB, UnCHM, UnLHA, UnMIME, UnOLE2, PAK, Split & Combine.
- File and system tools: WinSCP (SFTP), FTP Client, File Comparator, Checksum, DiskMap, Registry Editor, Renamer, PE Viewer, Database Viewer, Network, Portable Devices, Windows Mobile.
- Viewer and automation tools: PictView, Web Viewer, Multimedia Viewer, Automation.
- Plugin packaging now generates `plugins.ver`, resolves side-by-side plugin dependencies from plugin DLL directories, and offers newly shipped plugins to existing users at each release (a plugin removed in the Plugins Manager stays removed).
- Plugins use Sally's SDK 109; legacy Altap Salamander 4.0 DLLs need to be rebuilt for the current SDK.

**WinSCP** and **PictView** run on Windows, Linux and macOS. Choose **Plugins → WinSCP → Connect to Server**
(`Ctrl+Alt+Shift+W`) for SFTP over SSH. You can queue transfers, synchronize folders
and keep a remote folder up to date. SCP-only servers are unsupported.
Press `F1` in a WinSCP dialog for local help or `F3` on a picture to open PictView.
For a network share, press `Shift+F7` and enter `smb://server/share` or `\\server\share`.

<p align="center">
  <img src="doc/images/sally-dark-winscp.png" alt="WinSCP connection dialog with host, port, user, authentication and remote directory options" width="497">
</p>

### Platforms, Releases, And Compatibility

Sally is not a one-off binary drop. The release machinery is part of the product.

- Runtime zips for Windows (x64, x86 and ARM64, including Windows on ARM), Linux (x64 and ARM64) and macOS (Apple silicon), from one release workflow.
- Separate debug-symbol zips for crash dump investigation.
- Integrated GitHub release checks over HTTPS, with the update window in `utils\salupdate.exe`;
  use Help > Check For New Versions or the configurable automatic schedule.
- [Native Linux and macOS builds](#linux-and-macos) share one core with Windows: file operations, panels, Find, viewers, configuration, plugin hosting and commands.
- Modern CMake build covers Sally, bundled plugins, trace server, shell extension, helper tools, every UI language, and release population.
- Clang-CL/xwin toolchains support Windows x64 and ARM64 cross-compilation with the MSVC ABI.

### Localization Is Alive

Sally ships 11 maintained UI languages across supported release packages:

Chinese (Simplified), Czech, Dutch, French, German, Hungarian, Korean, Romanian, Russian, Slovak, and Spanish.

Every UI text, dialog and menu lives in one language catalog per module:
`src/lang/<module>/english.json` defines them, and `src/lang/<module>/<language>.json`
holds each translation. Native Sally and the Qt frontend read the same files.
Translation updates are welcome as pull requests.

## Downloads

Pre-built binaries are available on the [Releases](https://github.com/0xeb/sally/releases) page.

- Pick `Sally-<version>-x64.zip` for most modern Intel/AMD Windows systems.
- Pick `Sally-<version>-ARM64.zip` for native Windows on ARM.
- Pick `Sally-<version>-x86.zip` for 32-bit systems.
- Download `Sally-<version>-pdb.zip` only if you need symbols for debugging.

### Updating Sally

Use **Help → Check For New Versions**. With active support, **Install and Restart**
installs a verified update. From 1.0.55, Sally Qt can install a later release
when it has a signed package list for your platform. Manual updates are free.
For Sally Qt, unpack the matching Qt archive and use the new folder or app.

### Manual update of native Sally for Windows

First, close Sally and the Sally update window.

Download the release ZIP for your processor and leave it zipped. Save the release's `SHA256SUMS` file beside it for checksum verification.

Drag the ZIP onto `utils\salupdate.exe` in your Sally installation, or open Command Prompt in that `utils` folder and run:

```cmd
salupdate.exe "%USERPROFILE%\Downloads\Sally-v1.0.51-x64.zip"
```

Replace the filename with your downloaded release and follow the prompts.

## Linux and macOS

Sally runs natively on Linux (x64 and ARM64) and on Macs with Apple silicon. It is the same
Sally: one core, shared with Windows, drives the dual panels and tabs, the keyboard workflow,
Find, the viewers, configuration and the Command Palette, and the archive plugins open ZIP,
7-Zip, RAR, TAR, ARJ, LHA, ISO, CHM and more. On a Mac, Sally keeps the Ctrl shortcuts you
know from Windows and Linux and works with Finder.

For the foreseeable future Sally is released in two lines, side by side: **Sally**, the native
Windows release, and **Sally Qt**, for Linux, macOS and Windows. Sally Qt
is in alpha and a work in progress: on Linux and macOS, plugins built on Windows services (FTP,
Registry Editor, Undelete, Network and Multimedia Viewer) are not there yet. Download the
`sally-qt-linux-*` or `sally-qt-macos-arm64` zip from the
[Releases](https://github.com/0xeb/sally/releases) page; on Linux, unzip it and run
`./sally-qt`, on macOS move `Sally.app` to Applications. See
[Linux and macOS](https://get-sally.app/download/#linux-macos) on the website for details,
and please [report what you find](https://github.com/0xeb/sally/issues).

## Support Sally

Sally is free, with no ads, no telemetry and no paid edition. If it saves you time, a donation pays for the next fix, and a star helps a small independent project get found.

An optional supporter key acknowledges your contribution locally. Import or paste it through **Help → Support Sally → Enter supporter key**; verification works offline. Your name and support dates are available in About, with an optional title-bar acknowledgement. Automatic updates are included with active support. File management, plugins and manual updates remain free when the support term ends. See [Support Sally](https://get-sally.app/support-sally/) for contribution and key-delivery details.

<p>
  <a href="https://paypal.me/EliasBachaalany"><img alt="Donate with PayPal" src="https://img.shields.io/badge/Donate-PayPal-0070e0?style=for-the-badge&logo=paypal&logoColor=white"></a>
  <a href="https://buymeacoffee.com/0xeb"><img alt="Buy Me a Coffee" src="https://img.shields.io/badge/Buy_Me_a_Coffee-FFDD00?style=for-the-badge&logo=buymeacoffee&logoColor=black"></a>
  <a href="https://github.com/0xeb/sally"><img alt="Star Sally on GitHub" src="https://img.shields.io/github/stars/0xeb/sally?style=for-the-badge&logo=github&label=Star&color=24292f"></a>
</p>

Donations help pay for the AI-assisted development workflow and keep more time and tokens flowing into Sally.

Bug reports, focused testing, translation help, and careful feature requests are also valuable. Sally has moved fastest when users reported exact workflows and came back to verify the fix.

## Building

### Prerequisites

- [Visual Studio 2022](https://visualstudio.microsoft.com/downloads/) with the **Desktop development with C++** workload
- [Windows 11 SDK](https://developer.microsoft.com/en-us/windows/downloads/windows-sdk/) (10.0.26100 or newer)
- Python 3.10 or newer available on `PATH` for build-time public-key and release-metadata generation (standard library only)

### Build Commands

```bash
# Configure and build (x64 default)
cmake -S . -B build
cmake --build build --config RelWithDebInfo

# Populate output directory
cmake --build build --config RelWithDebInfo --target populate
```

Output: `build/out/sally/<Config>_<Arch>/`

When you run Sally from `build/out`, rebuild and repopulate that exact configuration first. For example, use `cmake --build build --config Release --target populate` before launching `build/out/sally/Release_x64/` so plugin DLLs and the `lang/*.json` language catalogs stay in sync.

## Contributing

Contributions are welcome. See the [Developer Guide](doc/DEV.md) for repository structure, build targets, and internals.

If you want to help with UI translations, edit the relevant
`src/lang/<module>/<language>.json` catalogs and open a pull request.

Spotted a mistake in the [manual](https://get-sally.app/manual/)? Open an issue with the
page address and the correction.

Good issue reports include the Sally version, architecture, exact path or filename shape when relevant, steps to reproduce, and whether the bug happens with the latest release.

In Sally Bug Reporter, describe what you were doing and whether it happens again.
Preview the public report, remove sensitive details from your description, then use
**Copy Complete Report** and paste it into the issue. Keep the private archive
and any memory dump off public trackers. Opening GitHub leaves submission to you.

## About

Sally is an independent fork of [Open Salamander](https://github.com/OpenSalamander/salamander), maintained by [Elias Bachaalany](https://github.com/0xeb). The original Open Salamander authors are not responsible for this project and do not provide support for it. Development is AI-assisted using [Claude Code](https://docs.anthropic.com/en/docs/claude-code). See [Origin](doc/ORIGIN.md) for the full project history.

## License

Sally is a modified version of Open Salamander, open source software licensed under [GPLv2](LICENSE).

- Copyright © 1997-2023 Open Salamander Authors — see [doc/AUTHORS](doc/AUTHORS).
- Modifications © 2025-2026 Elias Bachaalany and Sally contributors — see [AUTHORS](AUTHORS).

Files throughout `src/` have been modified from their Open Salamander originals since 2025-10-17; see [NOTICE](NOTICE). Per-file provenance is recorded in SPDX headers, so a file derived from Open Salamander carries both copyright lines while a file written for Sally carries only the fork line.

Individual components and libraries have separate but compatible licenses, and some retain their individual authors' copyright; see [third_party.txt](doc/third_party.txt) for details.

## Resources

[Sally Website](https://get-sally.app/) | [Releases](https://github.com/0xeb/sally/releases) | [Discussions](https://github.com/0xeb/sally/discussions) | [Issues](https://github.com/0xeb/sally/issues) | [Upstream Repository](https://github.com/OpenSalamander/salamander) | [Wikipedia](https://en.wikipedia.org/wiki/Altap_Salamander)
