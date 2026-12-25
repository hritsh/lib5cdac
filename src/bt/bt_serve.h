// The supervisor: a small process that owns the power switch and talks to the app.
#ifndef BT_SERVE_H
#define BT_SERVE_H
// socket_path NULL: take the socket from launchd. Returns the exit code.
int bt_serve(const char *self, const char *state_dir, const char *socket_path, char *const worker_args[]);
#endif
