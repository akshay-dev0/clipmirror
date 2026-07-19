#ifndef CLIPMIRROR_INTERNAL_H
#define CLIPMIRROR_INTERNAL_H

#include "clipmirror.h"
#include <pthread.h>
#include <stdatomic.h>

typedef struct cm_peer {
    cm_app_t *app;
    cm_peer_config_t config;
    pthread_t thread;
    pthread_mutex_t socket_lock;
    int socket_fd;
} cm_peer_t;

struct cm_app {
    cm_config_t config;
    atomic_bool running;
    pthread_t listener_thread;
    cm_peer_t peers[CM_MAX_PEERS];
    pthread_mutex_t state_lock;
    uint64_t local_sequence;
    uint8_t last_local_hash[CM_HASH_BYTES];
    bool have_last_local;
    uint8_t expected_write_hash[CM_HASH_BYTES];
    bool expected_write;
};

int cm_network_start(cm_app_t *app);
void cm_network_stop(cm_app_t *app);
void cm_network_broadcast(cm_app_t *app, const char *text, size_t length,
                          uint64_t sequence);

#endif

