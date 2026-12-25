#include "bt_kctl.h"
#include <errno.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

// The iOS SDK leaves out <sys/kern_control.h>. These are the public XNU definitions.
#define PF_SYSTEM_ 32
#define SYSPROTO_CONTROL_ 2
#define AF_SYS_CONTROL_ 2
struct ctl_info_ { uint32_t ctl_id; char ctl_name[96]; };
struct sockaddr_ctl_ {
    uint8_t sc_len, sc_family; uint16_t ss_sysaddr; uint32_t sc_id, sc_unit, sc_reserved[5];
};
#define CTLIOCGINFO_ _IOWR('N', 3, struct ctl_info_)

static int lookup(int fd, const char *name, uint32_t *id) {
    struct ctl_info_ info = { 0 };
    strlcpy(info.ctl_name, name, sizeof info.ctl_name);
    if (ioctl(fd, CTLIOCGINFO_, &info)) return -errno;
    *id = info.ctl_id;
    return 0;
}
int bt_kctl_lookup(const char *name, uint32_t *id) {
    int fd = socket(PF_SYSTEM_, SOCK_STREAM, SYSPROTO_CONTROL_);
    if (fd < 0) return -errno;
    int r = lookup(fd, name, id);
    close(fd);
    return r;
}
int bt_kctl_open(const char *name) {
    struct sockaddr_ctl_ a = { .sc_len = sizeof a, .sc_family = PF_SYSTEM_, .ss_sysaddr = AF_SYS_CONTROL_ };
    int fd = socket(PF_SYSTEM_, SOCK_STREAM, SYSPROTO_CONTROL_);
    if (fd < 0) return -errno;
    int r = lookup(fd, name, &a.sc_id);
    if (!r && connect(fd, (struct sockaddr *)&a, sizeof a)) r = -errno;
    if (r) { close(fd); return r; }
    return fd;
}
// The driver takes the tty ioctl numbers as socket options.
int bt_kctl_get(int fd, struct termios *t) {
    socklen_t n = sizeof *t;
    return getsockopt(fd, SYSPROTO_CONTROL_, (int)TIOCGETA, t, &n) ? -errno : 0;
}
int bt_kctl_set(int fd, const struct termios *t) {
    return setsockopt(fd, SYSPROTO_CONTROL_, (int)TIOCSETA, t, sizeof *t) ? -errno : 0;
}
