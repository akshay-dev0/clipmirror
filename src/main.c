#include "clipmirror.h"
#include <sodium.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static cm_app_t *g_app;
static void on_signal(int sig) { (void)sig; if (g_app) cm_app_stop(g_app); }

static void usage(const char *name) {
    fprintf(stderr,
      "Usage: %s --listen PORT --key 64_HEX [--peer HOST:PORT]... [--id 32_HEX] [-v]\n"
      "       %s --generate-key\n", name, name);
}

static int parse_port(const char *s, uint16_t *port) {
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (!s[0] || *end || v < 1 || v > 65535) return -1;
    *port = (uint16_t)v;
    return 0;
}

static int parse_peer(const char *s, cm_peer_config_t *p) {
    const char *colon = strrchr(s, ':');
    if (!colon || colon == s || (size_t)(colon - s) >= sizeof(p->host)) return -1;
    memcpy(p->host, s, (size_t)(colon - s));
    p->host[colon - s] = 0;
    return parse_port(colon + 1, &p->port);
}

int main(int argc, char **argv) {
    if (sodium_init() < 0) return 1;
    cm_config_t cfg = { .listen_port = 45900 };
    bool have_key = false;
    randombytes_buf(cfg.device_id, sizeof(cfg.device_id));
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--generate-key")) {
            uint8_t k[CM_KEY_BYTES]; char hex[CM_KEY_BYTES * 2 + 1];
            randombytes_buf(k, sizeof(k));
            sodium_bin2hex(hex, sizeof(hex), k, sizeof(k));
            puts(hex); return 0;
        } else if (!strcmp(argv[i], "--listen") && i + 1 < argc) {
            if (parse_port(argv[++i], &cfg.listen_port)) { usage(argv[0]); return 2; }
        } else if (!strcmp(argv[i], "--key") && i + 1 < argc) {
            const char *value = argv[++i];
            size_t outlen;
            if (sodium_hex2bin(cfg.key, sizeof(cfg.key), value, strlen(value),
                               NULL, &outlen, NULL) || outlen != sizeof(cfg.key)) {
                fputs("Invalid key: expected exactly 64 hexadecimal characters\n", stderr); return 2;
            }
            have_key = true;
        } else if (!strcmp(argv[i], "--id") && i + 1 < argc) {
            const char *value = argv[++i];
            size_t outlen;
            if (sodium_hex2bin(cfg.device_id, sizeof(cfg.device_id), value, strlen(value),
                               NULL, &outlen, NULL) || outlen != sizeof(cfg.device_id)) {
                fputs("Invalid id: expected exactly 32 hexadecimal characters\n", stderr); return 2;
            }
        } else if (!strcmp(argv[i], "--peer") && i + 1 < argc && cfg.peer_count < CM_MAX_PEERS) {
            if (parse_peer(argv[++i], &cfg.peers[cfg.peer_count++])) { usage(argv[0]); return 2; }
        } else if (!strcmp(argv[i], "-v") || !strcmp(argv[i], "--verbose")) cfg.verbose = true;
        else { usage(argv[0]); return 2; }
    }
    if (!have_key) { usage(argv[0]); return 2; }
    if (cm_app_init(&g_app, &cfg) != 0) return 1;
    signal(SIGINT, on_signal); signal(SIGTERM, on_signal);
    int rc = cm_app_run(g_app);
    cm_app_destroy(g_app); g_app = NULL;
    return rc == 0 ? 0 : 1;
}
