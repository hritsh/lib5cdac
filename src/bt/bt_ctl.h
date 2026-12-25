// The Bluetooth process's line to the supervisor: JSON lines out, text commands in.
#ifndef BT_CTL_H
#define BT_CTL_H
void ctl_open(int fd, void (*on_line)(char *line));       // on the BTstack thread; fd < 0 prints instead
void ctl_send(const char *fmt, ...) __attribute__((format(printf, 1, 2)));   // one line, any thread
const char *ctl_quote(char buf[600], const char *s);      // JSON string with quotes; fixes broken UTF-8
void ctl_on_stack(void (*fn)(int), int arg);              // run on the BTstack thread, from any thread
#endif
