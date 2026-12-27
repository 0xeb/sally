<!-- SPDX-FileCopyrightText: 2026 Elias Bachaalany -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

# Embedded transport integration

The release in `upstream/` stays byte-for-byte identical to PuTTY 0.85. Sally
builds its SSH client, event loop, platform networking, settings defaults, agent
and cryptography into `sally-winscp-ssh`. Only the C API in
`core/portable/PuttyBridge.h` crosses this library boundary. Upstream executable
frontends and their settings stores do not participate in this runtime.

`BridgeTargets.cmake` makes the following explicit adaptations:

- `core/portable/PuttyBridge.c` replaces WinSCP's inherited `core/PuttyIntf.cpp`
  callbacks with the modern Seat and LogPolicy APIs. It preserves session-owned
  output, authentication prompts and host-key decisions. Weak-algorithm warnings
  fail closed. There is no terminal emulator or interactive CLI input.
- `core/portable/putty_loop_windows.c` and `putty_loop_unix.c` derive from the
  corresponding upstream `cliloop.c`. Poll failures return to the engine.
  Each wait is bounded by the caller's independent monotonic deadline, including
  when PuTTY has queued callbacks or no pending internal timers. Timers are checked
  even with queued callbacks. No GUI window or application message loop is used.
- `core/portable/PuttyStorage.c` derives from upstream `stubs/no-storage.c`.
  Without a stored key, `check_stored_host_key` returns **absent (1)**,
  never trusted (0). A pin is validated by upstream; an unpinned key always goes
  to the engine's trust callback. Accept-once is not persisted. PuTTY's personal
  sessions, registry, known keys and CA store are not read or written. The engine's
  session and trust adapters own Sally storage. OS entropy collection remains
  upstream; no cryptographic source or algorithm is modified.
- Upstream `stubs/no-ldisc.c` supplies the file-transfer-only terminal boundary;
  Windows uses upstream `select-cli.c` and `no-jump-list.c`. Unix Unicode
  conversion comes from upstream `unix/unicode.c` and `charset`.
- The Windows build copy of `windows/gss.c` changes
  `return find234(libraries_to_never_unload, module, NULL);` to compare the result
  with `NULL`. This fixes MSVC C4047 and avoids pointer truncation when returning
  PuTTY's boolean type. The configuration fails if this exact patch stops
  matching. The original file and its provenance hash remain unchanged.
- The build copy of `proxy/http.c` completes an empty HTTP header line on its
  own CRLF (or LF), without waiting for a following body byte. This repairs
  stalled CONNECT authentication when a 407 response has `Content-Length: 0`.
  Only the non-cryptographic header framing helper changes. The pinned source
  marker must match. The 722 vendored files remain unchanged.

The inherited 0.62 fork and its registry interception remain present for reference
and legacy configuration import. They are not linked into this transport. The
modern adapter does not yet cover all inherited proxy, tunnel, banner, security
information and logging surfaces; those require explicit feature acceptance.

Authentication answers, including immediate synchronous frontend answers, resume
through the engine loop after the Seat callback returns. This matters for the
Telnet negotiator's initial deferred callback: its prompt continuation must run
the outer proxy continuation to flush the connect command and activate the
socket. Returning an immediate Seat answer there can leave the command buffered
until a network event that will never arrive. A local-command proxy carries
raw TCP while the embedded backend continues to own SSH.

The event-lifetime and platform-lifetime adapters compile the original callback,
timer, network and select sources through include wrappers. They add shutdown
functions that refuse live sessions, callbacks, timers or registered handles,
then free the empty private trees, close the Windows selection event and balance
WinSock cleanup. The portable SecureShell boundary exposes owner-thread shutdown;
the SDK worker calls it after destroying its sessions and before joining. Crypto
and entropy sources remain unchanged. Repeated real-server worker restarts are
an explicit integration case, separate from plugin UI unload/reload acceptance.

Windows `PuttyHandleLifetimeWindows.c` compiles the unchanged `handle-io.c` with
local allocation/destruction and thread-creation adapters. It retains original
thread handles until workers return, counts actual pipe-owner destruction and
releases the shared ready event/critical section only after every worker joins.
The two pinned callers only close a returned thread handle; the adapter keeps
ownership instead. It does not depend on a fallible handle duplication to keep
live worker contexts safe.
Retirement cancels a worker's pending synchronous pipe I/O before closing the
pipe, avoiding a blocking CloseHandle while an idle stderr read is outstanding.
The platform wrapper removes that one owned wait registration; other registered
waits still prevent shutdown. A bounded final drain services retired I/O even
after the final backend closes. Windows local-command and chained-local route
tests caught the earlier permanent ready-event registration and exercise this
unload boundary. No source in the 722-file upstream release is modified.
The generated Windows `handle-socket.c` copy additionally frees its optional
stderr reader and closes its distinct stderr pipe during socket close. Upstream
0.85 closes only the stdin/stdout owners there, leaving the stderr callback's
socket context dangling. The exact marker is checked during configuration; the
vendored original remains byte-for-byte unchanged.
The generated Windows `local-proxy.c` copy uses explicit UTF-16 process creation
and initialized startup/process records. Failed process creation closes all six
owned pipe ends and returns the captured Windows error before installing a pipe
socket. This applies to both direct and chained local-command routes.
