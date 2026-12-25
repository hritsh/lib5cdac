// launchd starts this when the app opens the socket. Bluetooth runs in a separate process, so
// whatever happens there, this one gives the chip back to iOS. When the receiver is off and
// nobody is connected, it exits and nothing of lib5cdac is left running.
#include "bt_serve.h"
#include "bt_control.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

int launch_activate_socket(const char *name, int **fds, size_t *count);
int memorystatus_control(uint32_t cmd, int32_t pid, uint32_t flags, void *buf, size_t size);

#define MAX_CLIENTS 4
#define ON_FILE "/var/run/lib5cdac.on"         // exists while the receiver should be on
typedef struct { int fd; size_t have; char buf[4096]; } peer;
static peer client[MAX_CLIENTS], stack = { .fd = -1 };
static pid_t stack_pid;
static bool on, stopping, eq_dirty;
static time_t started, quit_at;
static int restarts;
static char eq_line[600], state_file[512];
static char *const *worker_args; static const char *self_path;
static volatile sig_atomic_t terminate;
static void on_term(int s) { (void)s; terminate = 1; }

// ---- what a newly opened app needs to know: the last line of each kind ----
static struct { char kind[12]; char *line; } last[16];
static void remember(const char *line) {
    char kind[12];
    if (sscanf(line, "{\"t\":\"%11[a-z]\"", kind) != 1 || !strcmp(kind, "stats") || !strcmp(kind, "vu") || !strcmp(kind, "paired")) return;
    for (int i = 0; i < 16; i++) if (!*last[i].kind || !strcmp(last[i].kind, kind)) {
        strcpy(last[i].kind, kind); free(last[i].line); last[i].line = strdup(line); return;
    }
}
static int clients(void) { int n = 0; for (int i = 0; i < MAX_CLIENTS; i++) n += client[i].fd >= 0; return n; }
static void to_stack(const char *line) { if (stack.fd >= 0) { char b[4200]; int n = snprintf(b, sizeof b, "%s\n", line); if (write(stack.fd, b, (size_t)n) < 0) { } } }
static void drop(peer *c) {
    close(c->fd); c->fd = -1; c->have = 0;
    char b[32]; snprintf(b, sizeof b, "watchers %d", clients()); to_stack(b);
}
static void to_client(peer *c, const char *line) {
    char b[4200]; int n = snprintf(b, sizeof b, "%s\n", line);
    if (n < (int)sizeof b && write(c->fd, b, (size_t)n) != n) drop(c);     // app suspended and not reading
}
static void broadcast(const char *line) { remember(line); for (int i = 0; i < MAX_CLIENTS; i++) if (client[i].fd >= 0) to_client(&client[i], line); }
static void power(const char *v, const char *why) {
    char b[200]; snprintf(b, sizeof b, "{\"t\":\"power\",\"v\":\"%s\",\"error\":\"%s\"}", v, why);
    printf("%s\n", b); broadcast(b);
}

// ---- survive a crash, but not a reboot ----
static long boot_time(void) { struct timeval t = {0}; size_t n = sizeof t; sysctlbyname("kern.boottime", &t, &n, NULL, 0); return t.tv_sec; }
static void mark(int tries) {
    if (tries < 0) { unlink(ON_FILE); return; }
    FILE *f = fopen(ON_FILE, "w"); if (f) { fprintf(f, "%ld %d\n", boot_time(), tries); fclose(f); }
}
static int marked(void) {                      // -1: should be off
    long b = 0; int tries = -1; FILE *f = fopen(ON_FILE, "r");
    if (!f) return -1;
    if (fscanf(f, "%ld %d", &b, &tries) != 2 || labs(b - boot_time()) > 120) tries = -1;
    fclose(f);
    return tries;
}
static void save_eq(void) {
    if (!eq_dirty) return;
    eq_dirty = false;
    FILE *f = fopen(state_file, "w"); if (f) { fprintf(f, "%s\n", eq_line); fclose(f); }
}

// ---- the Bluetooth process ----
static int start_stack(void) {
    uint8_t mac[6]; uint32_t baud = 0; int pair[2], big = 65536; char fdarg[16], *argv[12]; int n = 0;
    if (!bt_control_hw_info(mac, &baud)) return -1;
    mac[0] |= 0x02;                            // our own address, so iOS's pairings stay untouched
    int e = bt_control_take(mac, 0);
    if (e || socketpair(AF_UNIX, SOCK_STREAM, 0, pair)) { bt_control_release(); return e ? e : -1; }
    fcntl(pair[0], F_SETFD, FD_CLOEXEC); fcntl(pair[0], F_SETFL, O_NONBLOCK);
    for (int i = 0; i < 2; i++) setsockopt(pair[i], SOL_SOCKET, SO_SNDBUF, &big, sizeof big);
    snprintf(fdarg, sizeof fdarg, "%d", pair[1]);
    argv[n++] = (char *)self_path; argv[n++] = "stack"; argv[n++] = "--control"; argv[n++] = fdarg;
    for (int i = 0; worker_args[i] && n < 11; i++) argv[n++] = worker_args[i];
    argv[n] = NULL;
    extern char **environ;
    e = posix_spawn(&stack_pid, self_path, NULL, NULL, argv, environ);
    close(pair[1]);
    if (e) { close(pair[0]); bt_control_release(); return e; }
    // Same standing as music playback: do not kill it to free memory for an app.
    struct { int32_t priority; uint64_t user; } p = { 12, 0 };
    memorystatus_control(2, stack_pid, 0, &p, sizeof p);
    stack.fd = pair[0]; stack.have = 0; started = time(NULL);
    if (*eq_line) to_stack(eq_line);
    char b[32]; snprintf(b, sizeof b, "watchers %d", clients()); to_stack(b);
    return 0;
}
static void turn_on(int tries) {
    if (on) return;
    on = true; stopping = false; restarts = tries; mark(tries + 1);
    power("starting", "");
    if (start_stack()) { on = false; mark(-1); power("off", "The Bluetooth chip did not start"); }
}
static void turn_off(void) {
    if (!on || stopping) return;
    stopping = true; mark(-1); save_eq(); quit_at = time(NULL);
    power("stopping", "");
    to_stack("quit");
}
static void stack_gone(void) {
    int st = 0;
    close(stack.fd); stack.fd = -1;
    kill(stack_pid, SIGKILL); waitpid(stack_pid, &st, 0);
    printf("stack ended: status 0x%x after %ld s\n", st, (long)(time(NULL) - started));
    bt_control_release();
    for (int i = 0; i < 16; i++) { free(last[i].line); last[i].line = NULL; last[i].kind[0] = 0; }
    on = false;
    bool crashed = !stopping, stable = time(NULL) - started > 60;
    stopping = false;
    if (crashed && !terminate && (stable || restarts < 2)) turn_on(stable ? 0 : restarts + 1);
    else { mark(-1); power("off", crashed ? "Bluetooth stopped unexpectedly" : ""); }
}

// ---- lines ----
static void from_app(peer *c, char *line) {
    (void)c;
    if (!strcmp(line, "on")) turn_on(0);
    else if (!strcmp(line, "off")) turn_off();
    else if (!strncmp(line, "eq", 2) && (line[2] == ' ' || !line[2])) { snprintf(eq_line, sizeof eq_line, "%s", line); eq_dirty = true; to_stack(eq_line); }
    else if (strcmp(line, "quit") && strncmp(line, "watchers", 8)) to_stack(line);
}
static void from_stack(peer *c, char *line) {
    (void)c;
    if (!strncmp(line, "{\"t\":\"ready\"", 12)) power("on", ""); else broadcast(line);
}
static bool pump(peer *p, void (*handle)(peer *, char *)) {        // false: closed
    ssize_t n = read(p->fd, p->buf + p->have, sizeof p->buf - 1 - p->have);
    if (n < 0 && (errno == EAGAIN || errno == EINTR)) return true;
    if (n <= 0) return false;
    p->have += (size_t)n; p->buf[p->have] = 0;
    char *line = p->buf, *nl;
    while ((nl = strchr(line, '\n'))) { *nl = 0; if (*line) handle(p, line); if (p->fd < 0) return true; line = nl + 1; }
    p->have -= (size_t)(line - p->buf);
    if (p->have == sizeof p->buf - 1) return false;
    memmove(p->buf, line, p->have);
    return true;
}
static void welcome(int fd) {
    int big = 65536;
    for (int i = 0; i < MAX_CLIENTS; i++) if (client[i].fd < 0) {
        client[i].fd = fd; client[i].have = 0;
        fcntl(fd, F_SETFL, O_NONBLOCK); fcntl(fd, F_SETFD, FD_CLOEXEC);
        setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &big, sizeof big);
        for (int k = 0; k < 16 && client[i].fd >= 0; k++) if (last[k].line) to_client(&client[i], last[k].line);
        if (!on && client[i].fd >= 0) to_client(&client[i], "{\"t\":\"power\",\"v\":\"off\",\"error\":\"\"}");
        char b[32]; snprintf(b, sizeof b, "watchers %d", clients()); to_stack(b);
        return;
    }
    close(fd);
}

static int own_socket(const char *path) {
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    int s = socket(AF_UNIX, SOCK_STREAM, 0);
    snprintf(a.sun_path, sizeof a.sun_path, "%s", path); unlink(path);
    if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 4)) return -1;
    if (chown(path, 501, 0) || chmod(path, 0600)) { }
    return s;
}

int bt_serve(const char *self, const char *state_dir, const char *socket_path, char *const args[]) {
    self_path = self; worker_args = args;
    int listener = -1, *fds = NULL; size_t nfds = 0;
    if (socket_path) listener = own_socket(socket_path);
    else if (!launch_activate_socket("control", &fds, &nfds) && nfds) listener = fds[0];
    if (listener < 0) { fprintf(stderr, "no control socket\n"); return 1; }
    fcntl(listener, F_SETFD, FD_CLOEXEC); fcntl(listener, F_SETFL, O_NONBLOCK);
    for (int i = 0; i < MAX_CLIENTS; i++) client[i].fd = -1;
    struct sigaction sa = { .sa_handler = on_term };
    sigaction(SIGTERM, &sa, NULL); sigaction(SIGINT, &sa, NULL); sigaction(SIGHUP, &sa, NULL); signal(SIGPIPE, SIG_IGN);

    mkdir(state_dir, 0755);
    snprintf(state_file, sizeof state_file, "%s/eq", state_dir);
    FILE *f = fopen(state_file, "r");
    if (f) { if (fgets(eq_line, sizeof eq_line, f)) eq_line[strcspn(eq_line, "\n")] = 0; fclose(f); }

    int tries = marked();                      // we crashed or were killed while on
    if (tries >= 0 && tries < 3) turn_on(tries); else if (tries >= 3) { mark(-1); bt_control_release(); }

    for (;;) {
        if (terminate) { if (!on) break; turn_off(); }
        struct pollfd p[MAX_CLIENTS + 2]; int n = 0;
        p[n++] = (struct pollfd){ .fd = listener, .events = POLLIN };
        p[n++] = (struct pollfd){ .fd = stack.fd, .events = POLLIN };
        for (int i = 0; i < MAX_CLIENTS; i++) p[n++] = (struct pollfd){ .fd = client[i].fd, .events = POLLIN };
        int wait = stopping ? 1000 : on || clients() ? -1 : 10000;
        int r = poll(p, (nfds_t)n, wait);
        if (r < 0) { if (errno == EINTR) continue; break; }
        if (stopping && time(NULL) - quit_at > 6 && stack.fd >= 0) { stack_gone(); continue; }
        if (r == 0) { if (!on && !clients()) break; continue; }
        if (p[1].revents && stack.fd >= 0 && !pump(&stack, from_stack)) stack_gone();
        for (int i = 0; i < MAX_CLIENTS; i++) if (p[2 + i].revents && client[i].fd == p[2 + i].fd && client[i].fd >= 0 && !pump(&client[i], from_app)) { save_eq(); drop(&client[i]); }
        if (p[0].revents) { int c = accept(listener, NULL, NULL); if (c >= 0) welcome(c); }
    }
    save_eq();
    if (socket_path) unlink(socket_path);
    return 0;
}
