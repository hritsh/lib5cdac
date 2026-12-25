// btstack_uart_t on top of the kernel control socket.
//
// The kernel drops incoming bytes when the socket's small buffer is full, and one lost byte
// breaks H4 framing. So a high-priority thread does nothing but move bytes from the kernel
// into a large socketpair, which the BTstack run loop reads at its own pace.
#include "bt_uart.h"
#include "bt_kctl.h"
#include "btstack_debug.h"
#include "btstack_run_loop.h"
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static const btstack_uart_config_t *config;
static btstack_data_source_t ds;
static int uart = -1, pump_fd = -1, wake = -1;
static pthread_t pump_thread;
static void (*on_received)(void), (*on_sent)(void);
static uint8_t *rx; static uint16_t rx_left;
static uint64_t rx_total, tx_total;
static btstack_timer_source_t idle; static uint64_t idle_mark;

void bt_uart_counters(uint64_t *in, uint64_t *out) { *in = rx_total; *out = tx_total; }

static void *pump(void *arg) {
    (void)arg;
    pthread_setname_np("pr.uart");
    static uint8_t buf[16384];
    for (;;) {
        ssize_t n = read(uart, buf, sizeof buf);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { log_error("uart read: %d errno %d", (int)n, errno); break; }
        rx_total += (uint64_t)n;
        for (ssize_t off = 0; off < n; ) {
            ssize_t w = write(pump_fd, buf + off, (size_t)(n - off));
            if (w < 0 && errno == EINTR) continue;
            if (w <= 0) return NULL;
            off += w;
        }
    }
    shutdown(pump_fd, SHUT_WR);
    return NULL;
}

// The chip sleeps, and holds off our data, unless its wake line is asserted. The driver asserts
// it for as long as this device is open. Let go after a few idle seconds so both can sleep.
static void on_idle(btstack_timer_source_t *t) {
    if (idle_mark == rx_total + tx_total) { if (wake >= 0) close(wake); wake = -1; return; }
    idle_mark = rx_total + tx_total;
    btstack_run_loop_set_timer(t, 3000); btstack_run_loop_add_timer(t);
}
static void wake_chip(void) {
    if (wake >= 0) return;
    wake = open("/dev/btwake", O_RDWR);
    if (wake < 0) wake = open("/dev/btwake", O_RDONLY);
    if (wake < 0) log_error("btwake: errno %d", errno); else usleep(20000);
    idle_mark = rx_total + tx_total;
    btstack_run_loop_remove_timer(&idle);
    btstack_run_loop_set_timer_handler(&idle, on_idle);
    btstack_run_loop_set_timer(&idle, 3000); btstack_run_loop_add_timer(&idle);
}

static void process(btstack_data_source_t *d, btstack_data_source_callback_type_t type) {
    if (type == DATA_SOURCE_CALLBACK_WRITE) {
        btstack_run_loop_disable_data_source_callbacks(d, DATA_SOURCE_CALLBACK_WRITE);
        if (on_sent) on_sent();
        return;
    }
    if (!rx_left) { btstack_run_loop_disable_data_source_callbacks(d, DATA_SOURCE_CALLBACK_READ); return; }
    ssize_t n = read(d->source.fd, rx, rx_left);
    if (n < 0 && errno == EINTR) return;
    if (n <= 0) { log_error("uart closed"); exit(3); }   // the parent process restores iOS
    rx += n; rx_left = (uint16_t)(rx_left - n);
    if (rx_left) return;
    btstack_run_loop_disable_data_source_callbacks(d, DATA_SOURCE_CALLBACK_READ);
    if (on_received) on_received();
}

static int set_speed(uint32_t baud) {
    struct termios t; int r = bt_kctl_get(uart, &t);
    if (r) { log_error("uart get termios: %d", r); return r; }
    log_info("uart was: ispeed %u cflag %x", (unsigned)t.c_ispeed, (unsigned)t.c_cflag);
    cfmakeraw(&t);
    cfsetspeed(&t, baud);
    t.c_iflag |= IGNPAR;
    t.c_cflag = CS8 | CREAD | CLOCAL | CCTS_OFLOW | CRTS_IFLOW;   // 0x38B00: 8N1, RTS/CTS
    r = bt_kctl_set(uart, &t);
    if (r) log_error("uart set termios: %d", r); else log_info("uart now: %u baud", (unsigned)baud);
    return r;
}

static int u_init(const btstack_uart_config_t *c) { config = c; return 0; }
static int u_open(void) {
    int pair[2], big = 262144;
    wake_chip();
    uart = bt_kctl_open(config->device_name);
    if (uart < 0) { log_error("open %s: %d", config->device_name, uart); return -1; }
    if (setsockopt(uart, SOL_SOCKET, SO_RCVBUF, &big, sizeof big)) log_info("uart rcvbuf stays default");
    if (set_speed(config->baudrate) || socketpair(AF_UNIX, SOCK_STREAM, 0, pair)) { close(uart); return -1; }
    for (int i = 0; i < 2; i++) {
        setsockopt(pair[i], SOL_SOCKET, SO_SNDBUF, &big, sizeof big);
        setsockopt(pair[i], SOL_SOCKET, SO_RCVBUF, &big, sizeof big);
    }
    pump_fd = pair[1];
    btstack_run_loop_set_data_source_fd(&ds, pair[0]);
    btstack_run_loop_set_data_source_handler(&ds, process);
    btstack_run_loop_add_data_source(&ds);
    pthread_attr_t a; struct sched_param p = { .sched_priority = 47 };
    pthread_attr_init(&a);
    pthread_attr_setschedpolicy(&a, SCHED_RR); pthread_attr_setschedparam(&a, &p);
    pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED);
    return pthread_create(&pump_thread, &a, pump, NULL) ? -1 : 0;
}
static int u_close(void) {
    btstack_run_loop_remove_data_source(&ds);
    btstack_run_loop_remove_timer(&idle);
    shutdown(uart, SHUT_RDWR);
    shutdown(ds.source.fd, SHUT_RDWR);
    pthread_join(pump_thread, NULL);
    close(uart); close(ds.source.fd); close(pump_fd);
    if (wake >= 0) close(wake);
    uart = pump_fd = wake = -1; rx_left = 0;
    return 0;
}
static void u_set_received(void (*h)(void)) { on_received = h; }
static void u_set_sent(void (*h)(void)) { on_sent = h; }
static int u_baud(uint32_t b) { return set_speed(b); }
static int u_ignore(int v) { (void)v; return 0; }
static void u_receive(uint8_t *p, uint16_t n) {
    rx = p; rx_left = n;
    btstack_run_loop_enable_data_source_callbacks(&ds, DATA_SOURCE_CALLBACK_READ);
}
static void u_send(const uint8_t *p, uint16_t n) {
    int stalls = 0;
    wake_chip();
    while (n) {
        ssize_t w = send(uart, p, n, MSG_DONTWAIT);   // blocking here would also block shutdown
        if (w > 0) { p += w; n = (uint16_t)(n - w); tx_total += (uint64_t)w; stalls = 0; continue; }
        if (errno == EINTR) continue;
        if ((errno != ENOBUFS && errno != EAGAIN) || ++stalls > 400) { log_error("uart write: errno %d", errno); printf("chip is not accepting data (errno %d)\n", errno); fflush(NULL); _exit(3); }
        usleep(5000);
    }
    btstack_run_loop_enable_data_source_callbacks(&ds, DATA_SOURCE_CALLBACK_WRITE);
}

const btstack_uart_t *bt_uart_instance(void) {
    static const btstack_uart_t u = {
        .init = u_init, .open = u_open, .close = u_close,
        .set_block_received = u_set_received, .set_block_sent = u_set_sent,
        .set_baudrate = u_baud, .set_parity = u_ignore, .set_flowcontrol = u_ignore,
        .receive_block = u_receive, .send_block = u_send,
    };
    return &u;
}
