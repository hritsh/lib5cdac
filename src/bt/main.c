// 5cdacd: Bluetooth receiver daemon for iOS 10 (32-bit). Run as root.
#include "bt_audio.h"
#include "bt_control.h"
#include "bt_kctl.h"
#include "bt_sink.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static volatile sig_atomic_t child, stopping;
static void forward(int s) { (void)s; stopping = 1; if (child > 0) kill(child, SIGTERM); }

// Read only: does not connect to anything or change any state.
static int probe(void) {
    const char *names[] = { BT_KCTL_UART, BT_KCTL_SKYWALK };
    uint8_t mac[6]; uint32_t baud = 0, id;
    printf("uid %d\n", getuid());
    for (int i = 0; i < 2; i++) {
        int r = bt_kctl_lookup(names[i], &id);
        if (r) printf("%s: %s\n", names[i], strerror(-r)); else printf("%s: control id %u\n", names[i], (unsigned)id);
    }
    bool ok = bt_control_hw_info(mac, &baud);
    printf("device tree: address %s, uart speed %u\n", ok ? "found" : "missing", (unsigned)baud);
    return 0;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    bt_sink_options o = { .name = "lib5cdac", .uart = BT_KCTL_UART, .state_dir = "/var/mobile/Library/lib5cdac" };
    uint32_t tool_baud = 0; bool own_address = false;
    const char *cmd = argc > 1 ? argv[1] : "";
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--log")) o.packet_log = true;
        else if (!strcmp(argv[i], "--own-address")) own_address = true;
        else if (!strcmp(argv[i], "--name") && i + 1 < argc) o.name = argv[++i];
        else if (!strcmp(argv[i], "--baud") && i + 1 < argc) o.baud = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--set-chip-baud") && i + 1 < argc) tool_baud = (uint32_t)atoi(argv[++i]);
        else { fprintf(stderr, "unknown option %s\n", argv[i]); return 1; }
    }
    if (!strcmp(cmd, "probe")) return probe();
    if (!strcmp(cmd, "tone")) return bt_audio_tone(6, -30);
    if (!strcmp(cmd, "restore")) { bt_control_release(); return 0; }
    if (strcmp(cmd, "chip") && strcmp(cmd, "sink")) {
        fprintf(stderr, "usage: 5cdacd probe | tone | chip | sink | restore\n"
            "  probe    look only, changes nothing\n  tone     play a quiet test tone, no Bluetooth\n  chip     start the chip, print its version, give it back\n"
            "  sink     receive audio until stopped\n  restore  restart iOS's Bluetooth daemons\n"
            "options: --log  --name N  --own-address  --baud N  --set-chip-baud N\n");
        return 1;
    }
    if (getuid()) { fprintf(stderr, "must run as root\n"); return 1; }
    o.probe_only = !strcmp(cmd, "chip");

    uint8_t mac[6]; uint32_t baud = 0;
    if (!bt_control_hw_info(mac, &baud)) { fprintf(stderr, "no Bluetooth address in the device tree\n"); return 1; }
    if (!o.baud) o.baud = baud ? baud : 3000000;
    // A separate address keeps iOS's own pairings, on this phone and on the other side, intact.
    if (!own_address) mac[0] |= 0x02;
    mkdir(o.state_dir, 0700);

    signal(SIGINT, forward); signal(SIGTERM, forward); signal(SIGHUP, forward); signal(SIGPIPE, SIG_IGN);
    int st = 0, code = bt_control_take(mac, tool_baud);
    if (code) printf("chip setup failed: %d\n", code);
    else if (!stopping) {
        // The stack runs in a child, so whatever happens to it, the parent gives the chip back.
        fflush(NULL);
        pid_t p = fork();
        if (p == 0) _exit(bt_sink_run(&o));
        child = p;
        if (p < 0) code = errno;
        else {
            if (stopping) kill(p, SIGTERM);
            for (int late = 0; waitpid(p, &st, WNOHANG) == 0; usleep(100000))
                if (stopping && ++late == 60) kill(p, SIGKILL);     // 6 s to stop cleanly
            code = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
        }
    }
    printf("stack exit %d; giving Bluetooth back to iOS\n", code);
    bt_control_release();
    return code;
}
