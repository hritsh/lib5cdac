// The daemons are unloaded without -w, so nothing persists: a reboot restores them too.
#include "bt_control.h"
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;

#define JOBS "/System/Library/LaunchDaemons/"
static const char *const jobs[] = {   // unloaded in this order, reloaded in reverse
    JOBS "com.apple.BTServer.avrcp.plist", JOBS "com.apple.BTServer.map.plist", JOBS "com.apple.BTServer.pbap.plist",
    JOBS "com.apple.BTServer.le.plist", JOBS "com.apple.BTServer.plist", JOBS "com.apple.BlueTool.plist",
};
#define NJOBS ((int)(sizeof jobs / sizeof *jobs))

// Runs a program with `input` on stdin; its output goes to our stdout. Kills it after `secs`.
static int run(char *const argv[], const char *input, int secs) {
    int in[2]; pid_t pid; int st = 0;
    if (pipe(in)) return -errno;
    fcntl(in[1], F_SETFD, FD_CLOEXEC);
    posix_spawn_file_actions_t fa; posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, in[0], 0);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    posix_spawn_file_actions_addclose(&fa, in[0]);
    printf("$"); for (int i = 0; argv[i]; i++) printf(" %s", argv[i]); printf("\n"); fflush(stdout);
    int e = posix_spawn(&pid, argv[0], &fa, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&fa);
    close(in[0]);
    if (e) { close(in[1]); printf("  cannot run: %s\n", strerror(e)); return -e; }
    if (input) (void)write(in[1], input, strlen(input));
    close(in[1]);
    for (int i = 0; ; i++) {
        pid_t r = waitpid(pid, &st, WNOHANG);
        if (r == pid) break;
        if (r < 0 && errno != EINTR) return -errno;
        if (i > secs * 20) { printf("  timed out\n"); kill(pid, SIGKILL); waitpid(pid, &st, 0); return -ETIMEDOUT; }
        usleep(50000);
    }
    int code = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
    if (code) printf("  exit %d\n", code);
    return code;
}
static void launchctl(const char *verb, const char *plist) {
    if (access(plist, R_OK)) return;
    char *path = access("/bin/launchctl", X_OK) ? "/usr/bin/launchctl" : "/bin/launchctl";
    run((char *[]){ path, (char *)verb, (char *)plist, NULL }, NULL, 20);
}

// IOKit is private on iOS, so its few calls are looked up at run time.
bool bt_control_hw_info(uint8_t mac[6], uint32_t *baud) {
    void *h = dlopen("/System/Library/Frameworks/IOKit.framework/IOKit", RTLD_LAZY);
    if (!h) return false;
    CFMutableDictionaryRef (*match)(const char *) = dlsym(h, "IOServiceNameMatching");
    uint32_t (*get)(uint32_t, CFDictionaryRef) = dlsym(h, "IOServiceGetMatchingService");
    CFTypeRef (*prop)(uint32_t, const char *, CFStringRef, CFAllocatorRef, uint32_t) = dlsym(h, "IORegistryEntrySearchCFProperty");
    if (!match || !get || !prop) return false;
    uint32_t s = get(0, match("bluetooth"));
    if (!s) return false;
    CFTypeRef m = prop(s, "IODeviceTree", CFSTR("local-mac-address"), NULL, 1);
    CFTypeRef b = prop(s, "IODeviceTree", CFSTR("transport-speed"), NULL, 1);
    bool ok = m && CFGetTypeID(m) == CFDataGetTypeID() && CFDataGetLength(m) >= 6;
    if (ok) CFDataGetBytes(m, CFRangeMake(0, 6), mac);
    if (b && CFGetTypeID(b) == CFDataGetTypeID() && CFDataGetLength(b) >= 4) CFDataGetBytes(b, CFRangeMake(0, 4), (UInt8 *)baud);
    if (m) CFRelease(m);
    if (b) CFRelease(b);
    return ok;
}

int bt_control_take(const uint8_t a[6], uint32_t baud) {
    for (int i = 0; i < NJOBS; i++) launchctl("unload", jobs[i]);
    sleep(2);
    char *tool = "/usr/sbin/BlueTool", script[400], speed[64] = "";
    int r = run((char *[]){ tool, "-F", "boot", NULL }, NULL, 30);
    if (r) return r;
    if ((r = run((char *[]){ tool, "-F", "init", NULL }, NULL, 30))) return r;
    if (baud) snprintf(speed, sizeof speed, "bcm -b %u\nmsleep 200\n", (unsigned)baud);
    // Same sequence BTstack's old iOS port used: address, optional speed, sleep mode.
    snprintf(script, sizeof script,
        "device -D -S\nwake on\nbcm -a %02x:%02x:%02x:%02x:%02x:%02x\n%s"
        "bcm -s 0x01,0x00,0x00,0x01,0x01,0x00,0x01,0x00,0x00,0x00,0x00,0x01\nmsleep 50\nwake off\nquit\n",
        a[0], a[1], a[2], a[3], a[4], a[5], speed);
    return run((char *[]){ tool, NULL }, script, 30);
}

void bt_control_release(void) {
    sleep(1);
    for (int i = NJOBS - 1; i >= 0; i--) launchctl("load", jobs[i]);
}
