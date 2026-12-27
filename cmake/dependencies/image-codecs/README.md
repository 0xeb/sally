<!-- SPDX-FileCopyrightText: 2026 Elias Bachaalany -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# PictView image codecs

PictView and WinSCP are regular bundled plugins in native Windows and Qt builds.
Windows uses the vendored image libraries. Linux and macOS require this pinned
static codec manifest, including the maintained JPEG XR port and damaged-file
patches. Missing codecs stop configuration; PictView is never silently omitted.

From the Sally source root, provision dependencies outside the checkout:

```sh
bash cmake/dependencies/image-codecs/install.sh \
  --vcpkg-root /external/tools/pictview-vcpkg \
  --install-root /external/pictview-codecs
cmake --preset qt-linux -DSALLY_IMAGE_CODECS_DIR=/external/pictview-codecs/x64-linux
```

For macOS use `qt-macos` and `arm64-osx` (or `x64-osx` on Intel). The installer
detects the host triplet and refuses an existing vcpkg checkout at another revision.
The private Buildyard Linux wrapper provisions this same manifest automatically.

Normal frontend builds include both plugins and the adjacent WinSCP SSH backend.
`populate`, Qt builds and bundle creation validate the binaries and discovery file.
Release CI also validates the final ZIP and the expected machine architecture:

```sh
python3 -B cmake/scripts/verify-bundled-plugins.py \
  --archive /external/sally.zip --platform linux --arch x64
```

Use `--plugins /external/runtime/plugins` to check an unpacked runtime. SFTP is
the supported WinSCP protocol; legacy SCP remains deferred.
