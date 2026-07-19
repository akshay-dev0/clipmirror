#include "internal.h"
#include <sodium.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void cm_log(const cm_app_t *app, const char *fmt, ...) {
    if (app && !app->config.verbose) return;
    va_list ap;
    va_start(ap, fmt);
    fputs("clipmirror: ", stderr);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
}

static void hash_text(uint8_t out[CM_HASH_BYTES], const char *text, size_t length) {
    crypto_generichash(out, CM_HASH_BYTES, (const unsigned char *)text,
                       (unsigned long long)length, NULL, 0);
}

int cm_app_init(cm_app_t **out, const cm_config_t *config) {
    if (!out || !config || sodium_init() < 0) return -1;
    cm_app_t *app = calloc(1, sizeof(*app));
    if (!app) return -1;
    app->config = *config;
    atomic_init(&app->running, true);
    pthread_mutex_init(&app->state_lock, NULL);
    *out = app;
    return 0;
}

void cm_app_destroy(cm_app_t *app) {
    if (!app) return;
    pthread_mutex_destroy(&app->state_lock);
    sodium_memzero(app->config.key, sizeof(app->config.key));
    free(app);
}

int cm_app_run(cm_app_t *app) {
    if (cm_network_start(app) != 0) return -1;
    if (cm_platform_init(app) != 0) {
        cm_network_stop(app);
        return -1;
    }
    int rc = cm_platform_run(app);
    cm_network_stop(app);
    return rc;
}

void cm_app_stop(cm_app_t *app) {
    atomic_store(&app->running, false);
    cm_platform_stop();
}

void cm_app_local_text(cm_app_t *app, const char *utf8, size_t length) {
    if (!utf8 || length == 0 || length > CM_MAX_TEXT ||
        !cm_utf8_valid((const uint8_t *)utf8, length)) return;
    uint8_t hash[CM_HASH_BYTES];
    hash_text(hash, utf8, length);
    pthread_mutex_lock(&app->state_lock);
    if (app->expected_write &&
        sodium_memcmp(hash, app->expected_write_hash, CM_HASH_BYTES) == 0) {
        app->expected_write = false;
        pthread_mutex_unlock(&app->state_lock);
        cm_log(app, "suppressed remote-write echo");
        return;
    }
    app->expected_write = false;
    if (app->have_last_local &&
        sodium_memcmp(hash, app->last_local_hash, CM_HASH_BYTES) == 0) {
        pthread_mutex_unlock(&app->state_lock);
        return;
    }
    memcpy(app->last_local_hash, hash, CM_HASH_BYTES);
    app->have_last_local = true;
    uint64_t seq = ++app->local_sequence;
    pthread_mutex_unlock(&app->state_lock);
    cm_log(app, "local text change: %zu bytes, sequence %llu", length,
           (unsigned long long)seq);
    cm_network_broadcast(app, utf8, length, seq);
}

void cm_app_remote_text(cm_app_t *app, const uint8_t origin[CM_DEVICE_ID_BYTES],
                        uint64_t sequence, const char *utf8, size_t length) {
    (void)origin;
    if (!utf8 || length == 0 || length > CM_MAX_TEXT ||
        !cm_utf8_valid((const uint8_t *)utf8, length)) return;
    uint8_t hash[CM_HASH_BYTES];
    hash_text(hash, utf8, length);
    pthread_mutex_lock(&app->state_lock);
    memcpy(app->expected_write_hash, hash, CM_HASH_BYTES);
    app->expected_write = true;
    pthread_mutex_unlock(&app->state_lock);
    if (cm_platform_write_text(utf8, length) != 0) {
        pthread_mutex_lock(&app->state_lock);
        app->expected_write = false;
        pthread_mutex_unlock(&app->state_lock);
        cm_log(app, "failed to write remote clipboard");
        return;
    }
    cm_log(app, "applied remote text: %zu bytes, sequence %llu", length,
           (unsigned long long)sequence);
}

