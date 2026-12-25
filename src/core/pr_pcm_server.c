#include "pr_pcm_server.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

static pr_engine *engine;
static pr_pcm_callbacks cbs;
static int listener = -1;

static int read_full(int fd, void *buf, size_t n) {
    uint8_t *p = buf;
    while (n) {
        ssize_t r = recv(fd, p, n, 0);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return -1;
        p += r; n -= (size_t)r;
    }
    return 0;
}

static double now(void) { struct timeval t; gettimeofday(&t, NULL); return t.tv_sec + t.tv_usec / 1e6; }

static void serve(int fd, const char *peer) {
    struct { char magic[4]; uint32_t rate, flags; } h;
    if (read_full(fd, &h, sizeof h) || memcmp(h.magic, "PRP1", 4)) return;
    if (h.rate < 8000 || h.rate > 96000) return;
    cbs.begin(cbs.ctx, h.rate, (h.flags & 1) ? "Bluetooth" : peer);

    uint8_t buf[4096 + 4]; size_t held = 0; double next = 0;
    const uint32_t limit = pr_engine_target(engine) - 512;   // one push then lands at the target
    for (;;) {
        ssize_t r = recv(fd, buf + held, 4096, 0);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        size_t have = held + (size_t)r;
        uint32_t frames = (uint32_t)(have / 4), done = 0;
        // A sender may run faster than real time. Not reading makes TCP slow it down,
        // which keeps the buffer near its target instead of dropping audio.
        // A live source (flag 1, Bluetooth) has its own clock: never hold it back, let the
        // engine's drift loop follow it.
        if (h.flags & 1) { pr_engine_push(engine, (int16_t *)(void *)buf, frames); done = frames; }
        while (done < frames) {
            pr_stats s; pr_engine_get_stats(engine, &s);
            if (s.buffered > limit) { usleep(5000); continue; }
            done += pr_engine_push(engine, (int16_t *)(void *)buf + 2 * done, frames - done);
        }
        held = have - frames * 4;
        memmove(buf, buf + frames * 4, held);

        double t = now();
        if (t >= next) {
            char line[512]; int n = cbs.status(cbs.ctx, line, sizeof line - 1);
            if (n > 0) { line[n] = '\n'; send(fd, line, (size_t)n + 1, MSG_DONTWAIT); }
            next = t + 1;
        }
    }
    // Play out what is queued before stopping.
    for (int i = 0; i < 300; i++) {
        pr_stats s; pr_engine_get_stats(engine, &s);
        if (!s.playing || s.buffered < 64) break;
        usleep(10000);
    }
    cbs.end(cbs.ctx);
}

static void *loop(void *arg) {
    (void)arg;
    pthread_setname_np("pr.pcm");
    for (;;) {
        struct sockaddr_in a; socklen_t l = sizeof a;
        int fd = accept(listener, (struct sockaddr *)&a, &l);
        if (fd < 0) { usleep(200000); continue; }
        int on = 1, rcv = 32768;
        setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
        setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &on, sizeof on);
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
        setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &rcv, sizeof rcv);
        char peer[INET_ADDRSTRLEN]; inet_ntop(AF_INET, &a.sin_addr, peer, sizeof peer);
        serve(fd, a.sin_addr.s_addr == htonl(INADDR_LOOPBACK) ? "USB" : peer);
        close(fd);
    }
    return NULL;
}

int pr_pcm_server_start(pr_engine *e, int port, const pr_pcm_callbacks *cb) {
    engine = e; cbs = *cb;
    listener = socket(AF_INET, SOCK_STREAM, 0);
    int on = 1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(port), .sin_addr.s_addr = htonl(INADDR_ANY) };
    if (bind(listener, (struct sockaddr *)&a, sizeof a) || listen(listener, 1)) { close(listener); return -errno; }
    pthread_t t;
    return pthread_create(&t, NULL, loop, NULL);
}
