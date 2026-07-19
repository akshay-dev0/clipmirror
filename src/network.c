#include "internal.h"
#include <sodium.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <time.h>
#include <unistd.h>

#define WIRE_HEADER 57u
#define WIRE_MAGIC "CLM1"
#ifdef __APPLE__
#define CM_SEND_FLAGS 0
#else
#define CM_SEND_FLAGS MSG_NOSIGNAL
#endif

static void configure_socket(int fd) {
    struct timeval timeout = {2, 0};
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
#ifdef __APPLE__
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#else
    (void)fd;
#endif
}

static uint64_t to_be64(uint64_t x) {
    uint8_t b[8];
    for (int i = 7; i >= 0; --i) { b[i] = (uint8_t)x; x >>= 8; }
    uint64_t y; memcpy(&y, b, 8); return y;
}
static uint64_t from_be64(uint64_t x) { return to_be64(x); }

static int send_all(int fd, const void *buf, size_t n) {
    const uint8_t *p = buf;
    while (n) {
        ssize_t r = send(fd, p, n, CM_SEND_FLAGS);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return -1;
        p += (size_t)r; n -= (size_t)r;
    }
    return 0;
}

static int recv_all(int fd, void *buf, size_t n) {
    uint8_t *p = buf;
    while (n) {
        ssize_t r = recv(fd, p, n, 0);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return -1;
        p += (size_t)r; n -= (size_t)r;
    }
    return 0;
}

static int send_frame(cm_app_t *app, int fd, const char *text, size_t length,
                      uint64_t sequence) {
    size_t clen = length + crypto_secretbox_MACBYTES;
    uint8_t *frame = malloc(WIRE_HEADER + clen);
    if (!frame) return -1;
    memcpy(frame, WIRE_MAGIC, 4);
    frame[4] = 1;
    memcpy(frame + 5, app->config.device_id, CM_DEVICE_ID_BYTES);
    uint64_t seqbe = to_be64(sequence);
    memcpy(frame + 21, &seqbe, 8);
    randombytes_buf(frame + 29, crypto_secretbox_NONCEBYTES);
    uint32_t cbe = htonl((uint32_t)clen);
    memcpy(frame + 53, &cbe, 4);
    crypto_secretbox_easy(frame + WIRE_HEADER, (const uint8_t *)text,
                          (unsigned long long)length, frame + 29, app->config.key);
    int rc = send_all(fd, frame, WIRE_HEADER + clen);
    sodium_memzero(frame, WIRE_HEADER + clen);
    free(frame);
    return rc;
}

static int connect_peer(const cm_peer_config_t *peer) {
    char port[8]; snprintf(port, sizeof(port), "%u", peer->port);
    struct addrinfo hints = {0}, *list = NULL;
    hints.ai_socktype = SOCK_STREAM; hints.ai_family = AF_UNSPEC;
    if (getaddrinfo(peer->host, port, &hints, &list) != 0) return -1;
    int fd = -1;
    for (struct addrinfo *a = list; a; a = a->ai_next) {
        fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (fd >= 0) configure_socket(fd);
        if (fd >= 0) {
            int flags = fcntl(fd, F_GETFL, 0);
            fcntl(fd, F_SETFL, flags | O_NONBLOCK);
            int rc = connect(fd, a->ai_addr, a->ai_addrlen);
            if (rc < 0 && errno == EINPROGRESS) {
                fd_set wfds; FD_ZERO(&wfds); FD_SET(fd, &wfds);
                struct timeval tv = {3, 0};
                rc = select(fd + 1, NULL, &wfds, NULL, &tv);
                if (rc > 0) {
                    int error = 0; socklen_t n = sizeof(error);
                    if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &n) || error) rc = -1;
                } else rc = -1;
            }
            fcntl(fd, F_SETFL, flags);
            if (rc == 0) break;
            close(fd);
        }
        fd = -1;
    }
    freeaddrinfo(list); return fd;
}

static void *peer_connector(void *arg) {
    cm_peer_t *peer = arg;
    unsigned failures = 0;
    while (atomic_load(&peer->app->running)) {
        int fd = connect_peer(&peer->config);
        if (fd >= 0) {
            failures = 0;
            pthread_mutex_lock(&peer->socket_lock); peer->socket_fd = fd;
            pthread_mutex_unlock(&peer->socket_lock);
            cm_log(peer->app, "connected to %s:%u", peer->config.host, peer->config.port);
            while (atomic_load(&peer->app->running)) {
                struct timespec ts = {1, 0}; nanosleep(&ts, NULL);
                pthread_mutex_lock(&peer->socket_lock);
                bool alive = peer->socket_fd >= 0;
                pthread_mutex_unlock(&peer->socket_lock);
                if (!alive) break;
            }
        } else {
            ++failures;
            if (failures == 1 || failures % 5 == 0)
                cm_log(peer->app, "cannot connect to %s:%u; retrying",
                       peer->config.host, peer->config.port);
        }
        if (atomic_load(&peer->app->running)) {
            struct timespec ts = {2, 0}; nanosleep(&ts, NULL);
        }
    }
    return NULL;
}

typedef struct { cm_app_t *app; int fd; } client_arg_t;

static void *incoming_client(void *arg) {
    client_arg_t *ca = arg; cm_app_t *app = ca->app; int fd = ca->fd; free(ca);
    uint8_t h[WIRE_HEADER];
    while (atomic_load(&app->running) && recv_all(fd, h, sizeof(h)) == 0) {
        if (memcmp(h, WIRE_MAGIC, 4) || h[4] != 1) break;
        uint64_t seqbe, seq; uint32_t cbe, clen;
        memcpy(&seqbe, h + 21, 8); seq = from_be64(seqbe);
        memcpy(&cbe, h + 53, 4); clen = ntohl(cbe);
        if (clen <= crypto_secretbox_MACBYTES || clen > CM_MAX_TEXT + crypto_secretbox_MACBYTES) break;
        uint8_t *cipher = malloc(clen); uint8_t *plain = malloc(clen - crypto_secretbox_MACBYTES + 1);
        if (!cipher || !plain || recv_all(fd, cipher, clen) != 0) { free(cipher); free(plain); break; }
        if (crypto_secretbox_open_easy(plain, cipher, clen, h + 29, app->config.key) == 0) {
            size_t n = clen - crypto_secretbox_MACBYTES; plain[n] = 0;
            cm_app_remote_text(app, h + 5, seq, (char *)plain, n);
        } else cm_log(app, "rejected unauthenticated frame");
        sodium_memzero(plain, clen - crypto_secretbox_MACBYTES); free(plain); free(cipher);
    }
    close(fd); return NULL;
}

static void *listener(void *arg) {
    cm_app_t *app = arg;
    /* Both supported peers currently use IPv4 LAN addresses. Binding an IPv6
       socket and relying on IPv4-mapped addresses is inconsistent across
       Darwin, Linux and host firewall configurations. */
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return NULL;
    configure_socket(fd);
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in a = {0}; a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY); a.sin_port = htons(app->config.listen_port);
    if (bind(fd, (struct sockaddr *)&a, sizeof(a)) || listen(fd, 16)) {
        cm_log(app, "cannot listen on port %u", app->config.listen_port); close(fd); return NULL;
    }
    cm_log(app, "listening on port %u", app->config.listen_port);
    while (atomic_load(&app->running)) {
        int c = accept(fd, NULL, NULL);
        if (c < 0) { if (errno == EINTR) continue; break; }
        configure_socket(c);
        client_arg_t *ca = malloc(sizeof(*ca));
        if (!ca) { close(c); continue; }
        ca->app = app; ca->fd = c; pthread_t t;
        if (!pthread_create(&t, NULL, incoming_client, ca)) pthread_detach(t);
        else { close(c); free(ca); }
    }
    close(fd); return NULL;
}

int cm_network_start(cm_app_t *app) {
    if (pthread_create(&app->listener_thread, NULL, listener, app)) return -1;
    for (size_t i = 0; i < app->config.peer_count; ++i) {
        cm_peer_t *p = &app->peers[i]; p->app = app; p->config = app->config.peers[i]; p->socket_fd = -1;
        pthread_mutex_init(&p->socket_lock, NULL);
        if (pthread_create(&p->thread, NULL, peer_connector, p)) return -1;
    }
    return 0;
}

void cm_network_broadcast(cm_app_t *app, const char *text, size_t length,
                          uint64_t sequence) {
    for (size_t i = 0; i < app->config.peer_count; ++i) {
        cm_peer_t *p = &app->peers[i];
        pthread_mutex_lock(&p->socket_lock);
        if (p->socket_fd >= 0 && send_frame(app, p->socket_fd, text, length, sequence) != 0) {
            close(p->socket_fd); p->socket_fd = -1;
        }
        pthread_mutex_unlock(&p->socket_lock);
    }
}

void cm_network_stop(cm_app_t *app) {
    atomic_store(&app->running, false);
    for (size_t i = 0; i < app->config.peer_count; ++i) {
        cm_peer_t *p = &app->peers[i];
        pthread_mutex_lock(&p->socket_lock);
        if (p->socket_fd >= 0) { shutdown(p->socket_fd, SHUT_RDWR); close(p->socket_fd); p->socket_fd = -1; }
        pthread_mutex_unlock(&p->socket_lock);
        pthread_join(p->thread, NULL); pthread_mutex_destroy(&p->socket_lock);
    }
    /* listener accept is released by a loopback connection */
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s >= 0) {
        struct sockaddr_in a = {0}; a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = htons(app->config.listen_port);
        connect(s, (struct sockaddr *)&a, sizeof(a)); close(s);
    }
    pthread_join(app->listener_thread, NULL);
}
