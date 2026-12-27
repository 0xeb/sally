# Developer Guide

## Repository Structure

```
\.github         GitHub Actions CI/CD workflows
\cmake           CMake build modules and cross-compilation toolchains
\cmake\scripts   Python scripts the build runs to generate sources
\convert         Conversion tables for the Convert command
\doc             Documentation
\src             Sally core source code
\src\common      Shared libraries
\src\common\dep  Shared third-party libraries
\src\lang        UI resources: English and every translation
\src\plugins     Plugins source code
\src\reglib      Access to Windows Registry files
\src\res         Image resources
\src\salmon      Crash detecting and reporting
\src\salspawn    Process spawning helper
\src\sfx7zip     Self-extractor based on 7-Zip
\src\shellext    Shell extension DLL
\src\tserver     Trace Server to display info and error messages
\translations-draft  Unfinished translations (not built)
```

The user manual is published at https://get-sally.app/manual/. Help commands (F1, What's
This?, dialog Help buttons, the Help menu, plugin help) open the matching page there:
`src/web_help_url.h` builds the address and `src/help_topics.inc` maps help context IDs to pages.

## Build-time Generated Content

Install the [build prerequisites](../README.md#prerequisites), including Python 3.10 or newer.
CMake automatically runs `cmake/scripts/generate-public-keys.py` to embed the public
verification keys from `src/common/supporter/public-keys.json`, and
`cmake/scripts/generate-release-metadata.py` to compile the localized notes and notices in
`doc/releases/` into the runtime release metadata. Both scripts use only Python's
standard library and write their output into the build directory. Building Sally
does not require private signing keys or the supporter issuer.

## Missing Plugins

A few Altap Salamander 4.0 plugins are either not included or cannot be compiled:

- **PictView**: The original closed engine `pvw32cnv.dll` was never open-sourced. Since 1.0.34 PictView is a new implementation built on [WIC](https://learn.microsoft.com/en-us/windows/win32/wic/-wic-about-windows-imaging-codec); scanning and the formats only that engine could read are not part of it.
- **Encrypt**: Incompatible with modern SSD disks and has been deprecated.
- **UnRAR**: RAR handling is statically linked into `salunrar.dll` from vendored [RARLAB UnRAR source](https://www.rarlab.com/rar_add.htm), which is source-available/freeware for handling RAR archives and is not GPL/OSI-free.
- **FTP**: Missing [OpenSSL](https://www.openssl.org/) libraries (solvable, open source).
- **WinSCP**: Requires Embarcadero C++ Builder to build.

## Code Style

Source and project files use UTF-8 text with CRLF line endings in the Windows working tree and are formatted with `clang-format` according to the `.clang-format` files in the tree.

## Developer Tool Targets

The CMake build keeps a standalone maintenance utility as an explicit target only. It is not part of default builds, `populate`, installs, or release packages. The target replaces an old first-party `.vcxproj` file that was preserved from the Open Salamander tree:

- `regparser`: builds `RegParser.exe`, a standalone parser/dumper for `.reg` files using `src/reglib`.

```bash
cmake --build build --config Debug --target regparser
```

The resulting executable is written under `build/out/sally/<Config>_<Arch>/devtools/`.
Because this maintenance target is `EXCLUDE_FROM_ALL`, a normal CMake build or `ALL_BUILD`
does not compile it. Before handing off a change that affects the generated Visual Studio
solution, verify the complete target set in both configurations:

```bash
cmake --build build --config Debug   --target ALL_BUILD regparser
cmake --build build --config Release --target ALL_BUILD regparser
```

The old Portables plugin Visual Studio project was removed without a separate dev-tool replacement because the normal CMake plugin build already covers `plugin_portables` and its English language file. `packages.config` is still used by `cmake/sal_nuget.cmake` to restore the WebView2 SDK for the CMake build.

## Translations

Every UI text, dialog and menu lives in one language catalog per module: `src/lang/<module>/english.json`
defines them (ids, layout, styles) and `src/lang/<module>/<language>.json` holds each translation (the
texts it changes, and a size or position where a longer text needs more room). The build copies
them beside each module as `lang/<language>.json`; native Sally, its plugins and the Qt frontend
read the same files, with English for anything a translation lacks. Sally uses the language chosen
in Configuration, or the Windows display language, when it starts.

To fix a translation, edit its text in `src/lang/<module>/<language>.json`. If a longer text needs more
room, give the control a `rect` (or the dialog a `size`); keep every name identical to English. A
name English does not have makes the whole translation fail to load.

If you spot a problem but do not want to fix it yourself, open a GitHub issue that names
the language and the dialog, menu or message.

To add a language, create `src/lang/<module>/<language>.json` for Sally and for every plugin that is
already translated, and add an entry to the table in `src/common/BuiltinLanguages.h` (its LANGID,
BCP-47 tag and the persisted name `<language>.slg`).
