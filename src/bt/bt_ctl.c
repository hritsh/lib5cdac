#include "bt_ctl.h"
#include "btstack.h"
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int link_fd = -1;
static btstack_data_source_t ds;
static void (*handler)(char *);

static void on_data(btstack_data_source_t *d, btstack_data_source_callback_type_t type) {
    static char buf[2048]; static size_t have;
    (void)type;
    ssize_t n = read(d->source.fd, buf + have, sizeof buf - 1 - have);
    if (n < 0 && (errno == EINTR || errno == EAGAIN)) return;
    if (n <= 0) { btstack_run_loop_remove_data_source(d); hci_power_control(HCI_POWER_OFF); return; }   // supervisor gone
    have += (size_t)n; buf[have] = 0;
    char *line = buf, *nl;
    while ((nl = strchr(line, '\n'))) { *nl = 0; if (*line) handler(line); line = nl + 1; }
    have -= (size_t)(line - buf);
    if (have == sizeof buf - 1) have = 0;                  // absurdly long line
    memmove(buf, line, have);
}
void ctl_open(int fd, void (*on_line)(char *)) {
    handler = on_line; link_fd = fd;
    if (fd < 0) return;
    btstack_run_loop_set_data_source_fd(&ds, fd);
    btstack_run_loop_set_data_source_handler(&ds, on_data);
    btstack_run_loop_enable_data_source_callbacks(&ds, DATA_SOURCE_CALLBACK_READ);
    btstack_run_loop_add_data_source(&ds);
}
void ctl_send(const char *fmt, ...) {
    char b[4096]; va_list a;
    va_start(a, fmt); int n = vsnprintf(b, sizeof b - 1, fmt, a); va_end(a);
    if (n <= 0 || n >= (int)sizeof b - 1) return;
    b[n++] = '\n';
    if (write(link_fd < 0 ? 1 : link_fd, b, (size_t)n) < 0) { /* supervisor gone: on_data notices */ }
}
const char *ctl_quote(char out[600], const char *s) {
    char *o = out, *end = out + 590; *o++ = '"';
    const unsigned char *p = (const unsigned char *)s;
    while (*p && o < end) {
        int n = *p < 0x80 ? 1 : *p >= 0xC2 && *p < 0xE0 ? 2 : (*p & 0xF0) == 0xE0 ? 3 : *p >= 0xF0 && *p < 0xF5 ? 4 : 0;
        for (int i = 1; i < n; i++) if ((p[i] & 0xC0) != 0x80) n = 0;      // a source may cut text mid-character
        if (n == 3 && ((*p == 0xE0 && p[1] < 0xA0) || (*p == 0xED && p[1] > 0x9F))) n = 0;
        if (n == 4 && ((*p == 0xF0 && p[1] < 0x90) || (*p == 0xF4 && p[1] > 0x8F))) n = 0;
        if (!n) { p++; continue; }
        if (n == 1 && *p < 0x20) { *o++ = ' '; p++; continue; }
        if (*p == '"' || *p == '\\') *o++ = '\\';
        while (n--) *o++ = (char)*p++;
    }
    *o++ = '"'; *o = 0;
    return out;
}
typedef struct { btstack_context_callback_registration_t r; void (*fn)(int); int arg; } call;
static void run_call(void *c) { call k = *(call *)c; free(c); k.fn(k.arg); }
void ctl_on_stack(void (*fn)(int), int arg) {
    call *c = calloc(1, sizeof *c);
    if (!c) return;
    c->fn = fn; c->arg = arg; c->r.callback = run_call; c->r.context = c;
    btstack_run_loop_execute_on_main_thread(&c->r);
}
