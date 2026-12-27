// SPDX-FileCopyrightText: 1997-2026 Simon Tatham and contributors
// SPDX-FileCopyrightText: 2000-2023 Martin Prikryl
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
/* WinSCP's frontend boundary for the maintained PuTTY backend. */
#include "putty.h"
#include "storage.h"
#include "ssh.h"
#include "PuttyBridge.h"
#include <setjmp.h>
#ifndef _WIN32
#include <pthread.h>
#include <time.h>
#endif

struct WinscpSsh {
    Seat seat;
    LogPolicy log_policy;
    Conf *conf;
    Conf *jump_conf;
    char *jump_alias;
    struct WinscpSsh *next;
    Backend *backend;
    LogContext *log;
    WinscpSshCallbacks callbacks;
    void *context;
    char *error;
    prompts_t *prompts;
    uint64_t prompt_token, host_token;
    bool prompt_answered, prompt_cancelled, inside_prompt;
    void (*host_callback)(void *, SeatPromptResult);
    void *host_callback_context;
};

typedef struct PollContext { bool stopped, failed; uint64_t activity, deadline; } PollContext;
static bool initialized;
static unsigned sessions;
static WinscpSsh *live_sessions;
static uint64_t next_jump_alias;
static uint64_t activity, next_prompt_token;
#ifdef _WIN32
static DWORD owner;
#else
static pthread_t owner;
#endif
const char *const appname = "Sally WinSCP";
const int be_default_protocol = PROT_SSH;
const BackendVtable *const backends[] = { &ssh_backend, NULL };
const bool share_can_be_downstream = true;
const bool share_can_be_upstream = true;
static jmp_buf initialization_failure;
static bool initializing;
static char platform_warning[512];
bool winscp_event_can_cleanup(void);
void winscp_event_cleanup(void);
bool winscp_platform_can_cleanup(void);
void winscp_platform_cleanup(void);

/* Platform initialization errors return to the engine. An allocation failure
 * outside initialization follows PuTTY's fail-fast contract. Connection errors
 * use the per-session Seat callback and never enter this path. */
void modalfatalbox(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(platform_warning, sizeof platform_warning, format, args);
    va_end(args);
    if (initializing) longjmp(initialization_failure, 1);
    abort();
}
void nonfatal(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(platform_warning, sizeof platform_warning, format, args);
    va_end(args);
}
void old_keyfile_warning(void)
{
    snprintf(platform_warning, sizeof platform_warning,
             "A legacy PuTTY key-file format is in use; re-save it with current PuTTYgen");
}

static bool owns_thread(void)
{
#ifdef _WIN32
    return initialized && owner == GetCurrentThreadId();
#else
    return initialized && pthread_equal(owner, pthread_self());
#endif
}
int winscp_sha256(const void *bytes, size_t length, unsigned char output[32])
{
    ssh_hash *hash;
    if (!owns_thread() || (!bytes && length) || !output) return 0;
    hash = ssh_hash_new(&ssh_sha256);
    put_data(hash, bytes, length);
    ssh_hash_final(hash, output);
    return 1;
}
static WinscpSsh *from_seat(Seat *seat) { return container_of(seat, WinscpSsh, seat); }
static void set_error(WinscpSsh *s, const char *message)
{
    sfree(s->error);
    s->error = dupstr(message);
    ++activity;
    if (s->callbacks.error) s->callbacks.error(s->context, s->error);
}
static size_t output(Seat *seat, SeatOutputType type, const void *bytes, size_t length)
{
    WinscpSsh *s = from_seat(seat);
    ++activity;
    if (s->callbacks.output)
        s->callbacks.output(s->context, type == SEAT_OUTPUT_STDERR, bytes, length);
    return 0;
}
static void notify(Seat *seat) { (void)seat; ++activity; }
static void fatal(Seat *seat, const char *message) { set_error(from_seat(seat), message); }
static SeatPromptResult prompt(Seat *seat, prompts_t *p)
{
    WinscpSsh *s = from_seat(seat);
    if (s->prompts == p && s->prompt_answered) {
        bool cancelled = s->prompt_cancelled;
        s->prompts = NULL;
        return cancelled ? SPR_USER_ABORT : SPR_OK;
    }
    if (s->prompts == NULL) {
        s->prompts = p;
        s->prompt_token = ++next_prompt_token;
        s->prompt_answered = false;
        s->prompt_cancelled = false;
        s->inside_prompt = true;
        if (s->callbacks.prompt) s->callbacks.prompt(s->context, s, s->prompt_token);
        else { s->prompt_answered = true; s->prompt_cancelled = true; }
        s->inside_prompt = false;
        if (s->prompt_answered) {
            bool cancelled = s->prompt_cancelled;
            s->prompts = NULL;
            return cancelled ? SPR_USER_ABORT : SPR_OK;
        }
    }
    return SPR_INCOMPLETE;
}
static SeatPromptResult host_key(Seat *seat, const char *host, int port,
    const char *key_type, char *key, SeatDialogText *text, HelpCtx help,
    void (*callback)(void *, SeatPromptResult), void *callback_context)
{
    WinscpSsh *s = from_seat(seat);
    int decision;
    const char *fingerprint = "";
    size_t i;
    (void)help;
    for (i = 0; i < text->nitems; ++i)
        if (text->items[i].type == SDT_DISPLAY && strstr(text->items[i].text, "SHA256:"))
            fingerprint = text->items[i].text;
    s->host_token = ++next_prompt_token;
    if (!s->callbacks.host_key) return SPR_USER_ABORT;
    decision = s->callbacks.host_key(s->context, s, s->host_token, host, port, key_type, key, fingerprint);
    if (decision == 2) {
        s->host_callback = callback;
        s->host_callback_context = callback_context;
        return SPR_INCOMPLETE;
    }
    return decision == 1 ? SPR_OK : SPR_USER_ABORT;
}
static SeatPromptResult weak(Seat *seat, SeatDialogText *text,
    void (*callback)(void *, SeatPromptResult), void *context)
{
    (void)seat; (void)text; (void)callback; (void)context;
    return SPR_SW_ABORT("The connection requires unsupported legacy SSH settings");
}
static const SeatVtable seat_vtable = {
    .output = output, .eof = nullseat_eof, .sent = nullseat_sent,
    .banner = nullseat_banner, .get_userpass_input = prompt,
    .notify_session_started = notify, .notify_remote_exit = notify,
    .notify_remote_disconnect = notify, .connection_fatal = fatal, .nonfatal = fatal,
    .update_specials_menu = nullseat_update_specials_menu,
    .get_ttymode = nullseat_get_ttymode, .set_busy_status = nullseat_set_busy_status,
    .confirm_ssh_host_key = host_key, .confirm_weak_crypto_primitive = weak,
    .confirm_weak_cached_hostkey = weak, .prompt_descriptions = nullseat_prompt_descriptions,
    .is_utf8 = nullseat_is_always_utf8, .echoedit_update = nullseat_echoedit_update,
    .get_display = nullseat_get_display, .get_windowid = nullseat_get_windowid,
    .get_window_pixel_size = nullseat_get_window_pixel_size,
    .stripctrl_new = nullseat_stripctrl_new, .set_trust_status = nullseat_set_trust_status,
    .can_set_trust_status = nullseat_can_set_trust_status_no,
    .has_mixed_input_stream = nullseat_has_mixed_input_stream_no,
    .verbose = nullseat_verbose_no, .interactive = nullseat_interactive_no,
    .get_cursor_position = nullseat_get_cursor_position
};
static void log_event(LogPolicy *p, const char *message) { (void)p; (void)message; }
static int log_append(LogPolicy *p, Filename *file, void (*callback)(void *, int), void *ctx)
{ (void)p; (void)file; (void)callback; (void)ctx; return 0; }
static bool log_verbose(LogPolicy *p) { (void)p; return false; }
static const LogPolicyVtable log_vtable = {
    .eventlog = log_event, .askappend = log_append, .logging_error = log_event,
    .verbose = log_verbose
};

/* The CLI loop rechecks timers on each turn; it needs no GUI timer signal. */
void timer_change_notify(unsigned long next) { (void)next; }
void winscp_putty_loop_error(void *context, int error)
{ PollContext *p = context; (void)error; p->failed = true; }
static uint64_t monotonic_milliseconds(void)
{
#ifdef _WIN32
    return GetTickCount64();
#else
    struct timespec time;
    clock_gettime(CLOCK_MONOTONIC, &time);
    return (uint64_t)time.tv_sec * 1000 + time.tv_nsec / 1000000;
#endif
}
unsigned winscp_putty_loop_timeout(void *context)
{
    PollContext *p = context;
    uint64_t now = monotonic_milliseconds();
    if (now >= p->deadline) { p->stopped = true; return 0; }
    return (unsigned)(p->deadline - now);
}
#ifdef _WIN32
static bool poll_pre(void *context, const HANDLE **handles, size_t *count)
{
    PollContext *p = context;
    *handles = NULL; *count = 0;
    winscp_putty_loop_timeout(p);
    return !p->stopped && !p->failed && p->activity == activity;
}
static bool poll_post(void *context, size_t handle)
{ const HANDLE *h; size_t n; (void)handle; return poll_pre(context, &h, &n); }
#else
static bool poll_pre(void *context, pollwrapper *pw)
{ PollContext *p = context; (void)pw; winscp_putty_loop_timeout(p); return !p->stopped && !p->failed && p->activity == activity; }
static void poll_check(void *context, pollwrapper *pw) { (void)context; (void)pw; }
static bool poll_continue(void *context, bool fd, bool cb)
{ (void)fd; (void)cb; return poll_pre(context, NULL); }
char *platform_default_s(const char *name) { (void)name; return NULL; }
bool platform_default_b(const char *name, bool value) { (void)name; return value; }
int platform_default_i(const char *name, int value) { (void)name; return value; }
FontSpec *platform_default_fontspec(const char *name) { (void)name; return fontspec_new_default(); }
Filename *platform_default_filename(const char *name) { (void)name; return filename_from_str(""); }
char *x_get_default(const char *key) { (void)key; return NULL; }
char *platform_get_x_display(void) { return NULL; }
#endif

int winscp_ssh_initialize(void)
{
    if (initialized) return owns_thread();
#ifdef _WIN32
    owner = GetCurrentThreadId();
#else
    owner = pthread_self();
#endif
    if (setjmp(initialization_failure)) { initializing = false; return 0; }
    initializing = true;
    sk_init();
#ifdef _WIN32
    winselcli_setup();
#else
    uxsel_init();
#endif
    initializing = false;
    initialized = true;
    return 1;
}
int winscp_ssh_shutdown(void)
{
    const uint64_t deadline = monotonic_milliseconds() + 5000;
    if (!initialized) return 1;
    if (!owns_thread() || sessions) return 0;
    // Closed backends remove their callbacks. Drain residual platform work
    // before freeing its event structures; never discard an active context.
    while (!winscp_event_can_cleanup() || !winscp_platform_can_cleanup()) {
        if (monotonic_milliseconds() >= deadline || winscp_ssh_poll(10) < 0) return 0;
    }
    winscp_event_cleanup(); winscp_platform_cleanup();
    initialized = false; activity = next_prompt_token = 0;
    memset(platform_warning, 0, sizeof platform_warning);
    return 1;
}
WinscpSsh *winscp_ssh_open(const WinscpSshOptions *options,
                         const WinscpSshCallbacks *callbacks, void *context)
{
    WinscpSsh *s;
    char *error, *real_host = NULL;
    if (!owns_thread() || !options || !options->host || !options->user ||
        options->port == 0 || options->port > 65535 || options->keep_alive_seconds > 86400 || options->address_family > 2 ||
        options->proxy_method > 6 || options->proxy_dns > 2 || (options->proxy_method && options->proxy_method != 6 && (!options->proxy_host || !*options->proxy_host || !options->proxy_port || options->proxy_port > 65535)) ||
        (options->proxy_method == 6 && (!options->proxy_command || !*options->proxy_command)) ||
        options->upstream_method > 6 || options->upstream_method == 4 || options->upstream_dns > 2 ||
        (options->upstream_method && options->proxy_method != 4) ||
        (options->upstream_method && options->upstream_method != 6 && (!options->upstream_host || !*options->upstream_host || !options->upstream_port || options->upstream_port > 65535)) ||
        (options->upstream_method == 6 && (!options->upstream_command || !*options->upstream_command))) return NULL;
    s = snew(WinscpSsh);
    memset(s, 0, sizeof(*s));
    s->seat.vt = &seat_vtable; s->log_policy.vt = &log_vtable;
    if (callbacks) s->callbacks = *callbacks;
    s->context = context;
    s->conf = conf_new();
    settings_set_default_protocol(PROT_SSH); settings_set_default_port(22);
    load_open_settings(NULL, s->conf);
    conf_set_int(s->conf, CONF_protocol, PROT_SSH);
    conf_set_int(s->conf, CONF_sshprot, 3); /* SSH-2 only */
    conf_set_str(s->conf, CONF_host, options->host);
    conf_set_int(s->conf, CONF_port, (int)options->port);
    conf_set_str(s->conf, CONF_username, options->user);
    const bool server_command = options->sftp_server_command && *options->sftp_server_command;
    conf_set_str(s->conf, CONF_remote_cmd, options->command ? options->command : server_command ? options->sftp_server_command : "sftp");
    conf_set_str(s->conf, CONF_remote_cmd2, "");
    conf_set_bool(s->conf, CONF_ssh_subsys, options->command == NULL && !server_command);
    conf_set_bool(s->conf, CONF_ssh_subsys2, false);
    conf_set_bool(s->conf, CONF_ssh_no_shell, false);
    conf_set_bool(s->conf, CONF_nopty, true);
    conf_set_bool(s->conf, CONF_tryagent, options->use_agent != 0);
    conf_set_int(s->conf, CONF_ping_interval, (int)options->keep_alive_seconds);
    conf_set_bool(s->conf, CONF_compression, options->compression != 0);
    conf_set_int(s->conf, CONF_addressfamily, options->address_family == 1 ? ADDRTYPE_IPV4 :
                 options->address_family == 2 ? ADDRTYPE_IPV6 : ADDRTYPE_UNSPEC);
    /* Match WinSCP's explicit defaults, rather than PuTTY's standalone SSO
     * defaults. GSSAPI settings are not exposed by this adapter yet. */
    conf_set_bool(s->conf, CONF_try_gssapi_auth, false);
    conf_set_bool(s->conf, CONF_try_gssapi_kex, false);
    conf_set_bool(s->conf, CONF_gssapifwd, false);
    conf_set_bool(s->conf, CONF_agentfwd, false);
    if (options->host_key_fingerprint && *options->host_key_fingerprint)
        conf_set_str_str(s->conf, CONF_ssh_manual_hostkeys, options->host_key_fingerprint, "");
    if (options->private_key_file && *options->private_key_file) {
#ifdef _WIN32
        wchar_t *path = decode_utf8_to_wide_string(options->private_key_file);
        Filename *key = filename_from_wstr(path);
        sfree(path);
#else
        Filename *key = filename_from_str(options->private_key_file);
#endif
        conf_set_filename(s->conf, CONF_keyfile, key); filename_free(key);
    }
    if (options->proxy_method) {
        static const int methods[] = {PROXY_NONE, PROXY_SOCKS4, PROXY_SOCKS5, PROXY_HTTP, PROXY_SSH_TCPIP, PROXY_TELNET, PROXY_CMD};
        conf_set_int(s->conf, CONF_proxy_type, methods[options->proxy_method]);
        conf_set_str(s->conf, CONF_proxy_host, options->proxy_host);
        conf_set_int(s->conf, CONF_proxy_port, (int)options->proxy_port);
        conf_set_str(s->conf, CONF_proxy_username, options->proxy_user ? options->proxy_user : "");
        conf_set_int(s->conf, CONF_proxy_dns, options->proxy_dns == 1 ? FORCE_OFF : options->proxy_dns == 2 ? FORCE_ON : AUTO);
        conf_set_bool(s->conf, CONF_even_proxy_localhost, options->proxy_localhost != 0);
        if (options->proxy_command && *options->proxy_command) conf_set_str(s->conf, CONF_proxy_telnet_command, options->proxy_command);
        if (options->proxy_method == 4) {
            s->jump_conf = conf_new(); load_open_settings(NULL, s->jump_conf);
            conf_set_int(s->jump_conf, CONF_protocol, PROT_SSH); conf_set_int(s->jump_conf, CONF_sshprot, 3);
            conf_set_str(s->jump_conf, CONF_host, options->proxy_host); conf_set_int(s->jump_conf, CONF_port, (int)options->proxy_port);
            conf_set_str(s->jump_conf, CONF_username, options->proxy_user ? options->proxy_user : "");
            conf_set_bool(s->jump_conf, CONF_tryagent, options->proxy_agent != 0);
            conf_set_bool(s->jump_conf, CONF_try_gssapi_auth, false); conf_set_bool(s->jump_conf, CONF_try_gssapi_kex, false);
            if (options->upstream_method) {
                conf_set_int(s->jump_conf, CONF_proxy_type, methods[options->upstream_method]);
                conf_set_str(s->jump_conf, CONF_proxy_host, options->upstream_host ? options->upstream_host : "");
                conf_set_int(s->jump_conf, CONF_proxy_port, (int)options->upstream_port);
                conf_set_str(s->jump_conf, CONF_proxy_username, options->upstream_user ? options->upstream_user : "");
                conf_set_int(s->jump_conf, CONF_proxy_dns, options->upstream_dns == 1 ? FORCE_OFF : options->upstream_dns == 2 ? FORCE_ON : AUTO);
                conf_set_bool(s->jump_conf, CONF_even_proxy_localhost, options->upstream_localhost != 0);
                if (options->upstream_command && *options->upstream_command) conf_set_str(s->jump_conf, CONF_proxy_telnet_command, options->upstream_command);
            }
            if (options->proxy_private_key_file && *options->proxy_private_key_file) {
#ifdef _WIN32
                wchar_t *path = decode_utf8_to_wide_string(options->proxy_private_key_file);
                Filename *key = filename_from_wstr(path); sfree(path);
#else
                Filename *key = filename_from_str(options->proxy_private_key_file);
#endif
                conf_set_filename(s->jump_conf, CONF_keyfile, key); filename_free(key);
            }
            s->jump_alias = dupprintf("sally-winscp-jump-%llu", (unsigned long long)++next_jump_alias);
            conf_set_str(s->conf, CONF_proxy_host, s->jump_alias);
        }
    }
    s->next = live_sessions; live_sessions = s;
    s->log = log_init(&s->log_policy, s->conf);
    error = backend_init(&ssh_backend, &s->seat, &s->backend, s->log, s->conf,
                         options->host, (int)options->port, &real_host, true, true);
    sfree(real_host);
    ++sessions;
    if (error) { set_error(s, error); sfree(error); }
    return s;
}
int winscp_ssh_poll(unsigned milliseconds)
{
    PollContext p = { false, false, activity, 0 };
    if (!owns_thread() || milliseconds > INT_MAX) return -1;
    if (sessions == 0 && winscp_event_can_cleanup() && winscp_platform_can_cleanup()) return 0;
    p.deadline = monotonic_milliseconds() + (milliseconds ? milliseconds : 1);
#ifdef _WIN32
    cli_main_loop(poll_pre, poll_post, &p);
#else
    cli_main_loop(poll_pre, poll_check, poll_continue, &p);
#endif
    return p.failed ? -1 : (p.activity != activity);
}
/* The storage adapter exposes only these session-owned transient jump profiles. */
void *winscp_jump_settings(const char *name)
{
    WinscpSsh *s;
    if (!owns_thread() || !name) return NULL;
    for (s = live_sessions; s; s = s->next)
        if (s->jump_alias && !strcmp(s->jump_alias, name)) return conf_copy(s->jump_conf);
    return NULL;
}
int winscp_ssh_ready(WinscpSsh *s)
{ return owns_thread() && s && s->backend && !s->error && backend_sendok(s->backend); }
int winscp_ssh_connected(WinscpSsh *s)
{ return owns_thread() && s && s->backend && !s->error && backend_connected(s->backend); }
int winscp_ssh_exit_code(WinscpSsh *s)
{ return owns_thread() && s && s->backend && !s->error ? backend_exitcode(s->backend) : -1; }
int winscp_ssh_send(WinscpSsh *s, const void *bytes, size_t length)
{
    if (!winscp_ssh_ready(s) || (length && !bytes)) return 0;
    backend_send(s->backend, bytes, length); return 1;
}
size_t winscp_ssh_send_buffer(WinscpSsh *s)
{ return owns_thread() && s && s->backend ? backend_sendbuffer(s->backend) : 0; }
const char *winscp_ssh_error(WinscpSsh *s) { return s && s->error ? s->error : ""; }
void winscp_ssh_close(WinscpSsh *s)
{
    if (!owns_thread() || !s) return;
    s->prompts = NULL; s->host_callback = NULL;
    if (s->backend) backend_free(s->backend);
    if (s->log) log_free(s->log);
    { WinscpSsh **at = &live_sessions; while (*at && *at != s) at = &(*at)->next; if (*at == s) *at = s->next; }
    if (s->jump_conf) conf_free(s->jump_conf);
    sfree(s->jump_alias);
    conf_free(s->conf); sfree(s->error); sfree(s); --sessions;
}
size_t winscp_ssh_prompt_count(WinscpSsh *s) { return s && s->prompts ? s->prompts->n_prompts : 0; }
const char *winscp_ssh_prompt_text(WinscpSsh *s, size_t i)
{ return i < winscp_ssh_prompt_count(s) ? s->prompts->prompts[i]->prompt : ""; }
int winscp_ssh_prompt_echo(WinscpSsh *s, size_t i)
{ return i < winscp_ssh_prompt_count(s) && s->prompts->prompts[i]->echo; }
const char *winscp_ssh_prompt_title(WinscpSsh *s)
{ return s && s->prompts && s->prompts->name ? s->prompts->name : ""; }
const char *winscp_ssh_prompt_instruction(WinscpSsh *s)
{ return s && s->prompts && s->prompts->instruction ? s->prompts->instruction : ""; }
int winscp_ssh_prompt_from_server(WinscpSsh *s) { return s && s->prompts && s->prompts->from_server; }
int winscp_ssh_answer(WinscpSsh *s, uint64_t token, const char *const *answers, size_t count, int cancel)
{
    size_t i;
    if (!owns_thread() || !s || !s->prompts || s->prompt_token != token || s->prompt_answered) return 0;
    if (!cancel && (count != s->prompts->n_prompts || (count && !answers))) return 0;
    if (!cancel) for (i = 0; i < count; ++i) {
        if (!answers[i]) return 0;
    }
    if (!cancel) for (i = 0; i < count; ++i) prompt_set_result(s->prompts->prompts[i], answers[i]);
    s->prompt_cancelled = cancel != 0; s->prompt_answered = true;
    if (!s->inside_prompt && s->prompts->callback)
        queue_toplevel_callback(s->prompts->callback, s->prompts->callback_ctx);
    ++activity; return 1;
}
int winscp_ssh_answer_host_key(WinscpSsh *s, uint64_t token, int accept)
{
    void (*callback)(void *, SeatPromptResult); void *context;
    if (!owns_thread() || !s || !s->host_callback || s->host_token != token) return 0;
    callback = s->host_callback; context = s->host_callback_context;
    s->host_callback = NULL;
    callback(context, accept ? SPR_OK : SPR_USER_ABORT);
    ++activity; return 1;
}
