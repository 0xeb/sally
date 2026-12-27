<!-- SPDX-FileCopyrightText: 2026 Elias Bachaalany -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# PuTTY source for the WinSCP port

`upstream/` is the unmodified PuTTY 0.85 source release, distributed under its
included `LICENCE`. `upstream-source.json` records the release archive and every
file's SHA-256. The files beside this directory are the inherited WinSCP-specific
PuTTY 0.62 fork, retained while its adapter is ported. They are not linked into
the portable engine target.

The maintained backend is compiled in an isolated CMake project because upstream
uses generic target names and source-root-relative generators. Only the SSH
backend libraries are requested. Sally does not build or distribute the
upstream executables.

Preserve the upstream source unmodified. Put integration code outside `upstream/`.
Changes required when refreshing a release must retain a reviewed patch record.
