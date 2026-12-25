// 5cdacd: Bluetooth receiver daemon for iOS 10 (32-bit). Run as root.
#include "bt_audio.h"
#include "bt_control.h"
#include "bt_ctl.h"
#include "bt_kctl.h"
#include "bt_media.h"
#include "bt_nowplaying.h"
#include "bt_serve.h"
#include "bt_sink.h"
#include <CoreFoundation/CoreFoundation.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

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

static void button(int which) { ctl_on_stack(media_button, which); }
static void pause_source(void) { button(MEDIA_PAUSE); }
static void *stack_thread(void *o) { pthread_setname_np("pr.bluetooth"); exit(bt_sink_run(o)); }

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    static bt_sink_options o = { .name = "iPhone 5c DAC", .uart = BT_KCTL_UART, .state_dir = "/var/mobile/Library/lib5cdac", .control_fd = -1 };
    const char *cmd = argc > 1 ? argv[1] : "", *socket_path = NULL;
    char *pass[8] = { NULL }; int npass = 0;            // options for the Bluetooth process
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--log")) { o.packet_log = true; if (npass < 6) pass[npass++] = argv[i]; }
        else if (!strcmp(argv[i], "--name") && i + 1 < argc) { if (npass < 6) { pass[npass++] = argv[i]; pass[npass++] = argv[i + 1]; } o.name = argv[++i]; }
        else if (!strcmp(argv[i], "--socket") && i + 1 < argc) socket_path = argv[++i];
        else if (!strcmp(argv[i], "--control") && i + 1 < argc) o.control_fd = atoi(argv[++i]);
        else { fprintf(stderr, "unknown option %s\n", argv[i]); return 1; }
    }
    if (!strcmp(cmd, "probe")) return probe();
    if (!strcmp(cmd, "tone")) return bt_audio_tone(6, -30);
    if (!getuid() && !strcmp(cmd, "restore")) { bt_control_release(); return 0; }
    if (!getuid() && !strcmp(cmd, "serve")) return bt_serve(argv[0], o.state_dir, socket_path, pass);
    uint8_t mac[6]; uint32_t baud = 0;
    if (!getuid() && !strcmp(cmd, "chip") && bt_control_hw_info(mac, &o.baud)) {
        mac[0] |= 0x02; o.probe_only = true;
        int e = bt_control_take(mac, 0);
        if (!e) e = bt_sink_run(&o);
        bt_control_release();
        return e;
    }
    if (!getuid() && !strcmp(cmd, "stack") && bt_control_hw_info(mac, &baud)) {
        o.baud = baud;
        np_start(button); bt_audio_watch(pause_source);
        pthread_attr_t a; struct sched_param p = { .sched_priority = 45 }; pthread_t t;
        pthread_attr_init(&a); pthread_attr_setschedpolicy(&a, SCHED_RR); pthread_attr_setschedparam(&a, &p);
        pthread_attr_setinheritsched(&a, PTHREAD_EXPLICIT_SCHED);
        if (pthread_create(&t, &a, stack_thread, &o)) return 1;
        for (;;) { CFRunLoopRunInMode(kCFRunLoopDefaultMode, 1e9, false); usleep(100000); }   // iOS delivers buttons here
    }
    fprintf(stderr, "usage (as root): 5cdacd serve | probe | tone | chip | restore\n"
        "  serve    wait for the app; Bluetooth runs only while switched on\n  probe    look only, changes nothing\n"
        "  tone     play a quiet test tone, no Bluetooth\n  chip     start the chip, print its version, give it back\n"
        "  restore  restart iOS's Bluetooth daemons\n"
        "options: --socket PATH (instead of launchd's)  --name N  --log (record Bluetooth packets)\n");
    return 1;
}
