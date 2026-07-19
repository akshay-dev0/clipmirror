#ifndef CLIPMIRROR_H
#define CLIPMIRROR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CM_MAX_TEXT (4u * 1024u * 1024u)
#define CM_MAX_PEERS 16
#define CM_DEVICE_ID_BYTES 16
#define CM_KEY_BYTES 32
#define CM_HASH_BYTES 32

typedef struct cm_app cm_app_t;

typedef struct {
    char host[256];
    uint16_t port;
} cm_peer_config_t;

typedef struct {
    uint16_t listen_port;
    uint8_t key[CM_KEY_BYTES];
    uint8_t device_id[CM_DEVICE_ID_BYTES];
    cm_peer_config_t peers[CM_MAX_PEERS];
    size_t peer_count;
    bool verbose;
} cm_config_t;

int cm_app_init(cm_app_t **out, const cm_config_t *config);
void cm_app_destroy(cm_app_t *app);
int cm_app_run(cm_app_t *app);
void cm_app_stop(cm_app_t *app);
void cm_app_local_text(cm_app_t *app, const char *utf8, size_t length);
void cm_app_remote_text(cm_app_t *app, const uint8_t origin[CM_DEVICE_ID_BYTES],
                        uint64_t sequence, const char *utf8, size_t length);

int cm_platform_init(cm_app_t *app);
int cm_platform_run(cm_app_t *app);
void cm_platform_stop(void);
int cm_platform_write_text(const char *utf8, size_t length);

bool cm_utf8_valid(const uint8_t *s, size_t n);
void cm_log(const cm_app_t *app, const char *fmt, ...);

#endif

