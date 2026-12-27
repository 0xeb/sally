// SPDX-FileCopyrightText: 1997-2026 Simon Tatham and contributors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
// Adapted from PuTTY 0.85 stubs/no-storage.c. Trust is supplied by the engine.
// An absent pin MUST prompt. Never assume an unknown host is trusted.
/*
 * Stub module implementing the saved-session storage APIs for tools
 * that don't load or save sessions.
 */

#include "putty.h"
#include "storage.h"

settings_w *open_settings_w(const char *sessionname, char **errmsg)
{ return NULL; }
void write_setting_s(settings_w *handle, const char *key, const char *value)
{ unreachable("where did you get a settings_w from?"); }
void write_setting_i(settings_w *handle, const char *key, int value)
{ unreachable("where did you get a settings_w from?"); }
void write_setting_fontspec(settings_w *handle, const char *name, FontSpec *fs)
{ unreachable("where did you get a settings_w from?"); }
void write_setting_filename(settings_w *handle, const char *name, Filename *fn)
{ unreachable("where did you get a settings_w from?"); }
void close_settings_w(settings_w *handle)
{ unreachable("where did you get a settings_w from?"); }

void *winscp_jump_settings(const char *sessionname);
settings_r *open_settings_r(const char *sessionname)
{ return (settings_r *)winscp_jump_settings(sessionname); }
char *read_setting_s(settings_r *handle, const char *key)
{
    Conf *conf = (Conf *)handle;
    if (!conf) return NULL;
    if (!strcmp(key, "Protocol")) return dupstr("ssh");
    if (!strcmp(key, "HostName")) return dupstr(conf_get_str(conf, CONF_host));
    if (!strcmp(key, "UserName")) return dupstr(conf_get_str_ambi(conf, CONF_username, NULL));
    if (!strcmp(key, "ProxyHost")) return dupstr(conf_get_str(conf, CONF_proxy_host));
    if (!strcmp(key, "ProxyUsername")) return dupstr(conf_get_str(conf, CONF_proxy_username));
    if (!strcmp(key, "ProxyTelnetCommand")) return dupstr(conf_get_str(conf, CONF_proxy_telnet_command));
    return NULL;
}
int read_setting_i(settings_r *handle, const char *key, int defvalue)
{
    Conf *conf = (Conf *)handle;
    if (!conf) return defvalue;
    if (!strcmp(key, "PortNumber")) return conf_get_int(conf, CONF_port);
    if (!strcmp(key, "SshProt")) return 3;
    if (!strcmp(key, "TryAgent")) return conf_get_bool(conf, CONF_tryagent);
    if (!strcmp(key, "AuthGSSAPI") || !strcmp(key, "GSSAPIKEX") || !strcmp(key, "GssapiFwd")) return 0;
    if (!strcmp(key, "ProxyMethod")) {
        switch (conf_get_int(conf, CONF_proxy_type)) {
          case PROXY_NONE: return 0;
          case PROXY_SOCKS4: return 1;
          case PROXY_SOCKS5: return 2;
          case PROXY_HTTP: return 3;
          case PROXY_TELNET: return 4;
          case PROXY_CMD: return 5;
          default: unreachable("a transient jump may only use an external upstream proxy");
        }
    }
    if (!strcmp(key, "ProxyPort")) return conf_get_int(conf, CONF_proxy_port);
    if (!strcmp(key, "ProxyDNS")) return conf_get_int(conf, CONF_proxy_dns) == FORCE_OFF ? 0 : conf_get_int(conf, CONF_proxy_dns) == FORCE_ON ? 2 : 1;
    if (!strcmp(key, "ProxyLocalhost")) return conf_get_bool(conf, CONF_even_proxy_localhost);
    return defvalue;
}
FontSpec *read_setting_fontspec(settings_r *handle, const char *name)
{ return fontspec_new_default(); }
Filename *read_setting_filename(settings_r *handle, const char *name)
{ return handle && !strcmp(name, "PublicKeyFile") ? filename_copy(conf_get_filename((Conf *)handle, CONF_keyfile)) : filename_from_str(""); }
void close_settings_r(settings_r *handle) { if (handle) conf_free((Conf *)handle); }

void del_settings(const char *sessionname) {}

settings_e *enum_settings_start(void)
{ return NULL; }
bool enum_settings_next(settings_e *handle, strbuf *out)
{ unreachable("where did you get a settings_e from?"); }
void enum_settings_finish(settings_e *handle)
{ unreachable("where did you get a settings_e from?"); }

int check_stored_host_key(const char *hostname, int port,
                          const char *keytype, const char *key) { return 1; }
void store_host_key(Seat *seat, const char *hostname, int port,
                    const char *keytype, const char *key) {}
bool have_ssh_host_key(const char *host, int port, const char *keytype) { return false; }

void read_random_seed(noise_consumer_t consumer) {}
void write_random_seed(void *data, int len) {}

host_ca_enum *enum_host_ca_start(void) { return NULL; }
bool enum_host_ca_next(host_ca_enum *handle, strbuf *out) { return false; }
void enum_host_ca_finish(host_ca_enum *handle) {}

host_ca *host_ca_load(const char *name) { return NULL; }
char *host_ca_save(host_ca *hca) { return NULL; }
char *host_ca_delete(const char *name) { return NULL; }

host_ca *host_ca_new(void) { return NULL; }
void host_ca_free(host_ca *hca) {}
