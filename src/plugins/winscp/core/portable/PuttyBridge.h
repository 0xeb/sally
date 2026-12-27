// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
# if defined(WINSCP_SSH_EXPORTS)
#  define WINSCP_SSH_API __declspec(dllexport)
# else
#  define WINSCP_SSH_API __declspec(dllimport)
# endif
#else
# define WINSCP_SSH_API __attribute__((visibility("default")))
#endif

typedef struct WinscpSsh WinscpSsh;
typedef struct WinscpSshOptions {
    const char *host;
    unsigned port;
    const char *user;
    const char *host_key_fingerprint;
    const char *private_key_file;
    int use_agent;
    const char *command;
    unsigned keep_alive_seconds;
    int compression;
    unsigned address_family;
    unsigned proxy_method;
    const char *proxy_host, *proxy_user, *proxy_private_key_file;
    unsigned proxy_port, proxy_dns;
    int proxy_agent, proxy_localhost;
    const char *proxy_command, *sftp_server_command;
    unsigned upstream_method, upstream_port, upstream_dns;
    const char *upstream_host, *upstream_user, *upstream_command;
    int upstream_localhost;
} WinscpSshOptions;

typedef struct WinscpSshCallbacks {
    void (*output)(void *context, int stderr_stream, const void *bytes, size_t length);
    void (*prompt)(void *context, WinscpSsh *session, uint64_t token);
    int (*host_key)(void *context, WinscpSsh *session, uint64_t token,
                    const char *host, int port, const char *key_type, const char *key,
                    const char *fingerprint);
    void (*error)(void *context, const char *message);
} WinscpSshCallbacks;

WINSCP_SSH_API int winscp_ssh_initialize(void);
WINSCP_SSH_API int winscp_ssh_shutdown(void);
WINSCP_SSH_API int winscp_sha256(const void *bytes, size_t length, unsigned char output[32]);
WINSCP_SSH_API WinscpSsh *winscp_ssh_open(const WinscpSshOptions *options,
                         const WinscpSshCallbacks *callbacks, void *context);
WINSCP_SSH_API int winscp_ssh_poll(unsigned milliseconds);
WINSCP_SSH_API int winscp_ssh_ready(WinscpSsh *session);
WINSCP_SSH_API int winscp_ssh_connected(WinscpSsh *session);
WINSCP_SSH_API int winscp_ssh_exit_code(WinscpSsh *session);
WINSCP_SSH_API int winscp_ssh_send(WinscpSsh *session, const void *bytes, size_t length);
WINSCP_SSH_API size_t winscp_ssh_send_buffer(WinscpSsh *session);
WINSCP_SSH_API const char *winscp_ssh_error(WinscpSsh *session);
WINSCP_SSH_API void winscp_ssh_close(WinscpSsh *session);

WINSCP_SSH_API size_t winscp_ssh_prompt_count(WinscpSsh *session);
WINSCP_SSH_API const char *winscp_ssh_prompt_text(WinscpSsh *session, size_t index);
WINSCP_SSH_API int winscp_ssh_prompt_echo(WinscpSsh *session, size_t index);
WINSCP_SSH_API const char *winscp_ssh_prompt_title(WinscpSsh *session);
WINSCP_SSH_API const char *winscp_ssh_prompt_instruction(WinscpSsh *session);
WINSCP_SSH_API int winscp_ssh_prompt_from_server(WinscpSsh *session);
WINSCP_SSH_API int winscp_ssh_answer(WinscpSsh *session, uint64_t token,
                      const char *const *answers, size_t count, int cancel);
WINSCP_SSH_API int winscp_ssh_answer_host_key(WinscpSsh *session, uint64_t token, int accept);

#ifdef __cplusplus
}
#endif
