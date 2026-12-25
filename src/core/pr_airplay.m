#import <Foundation/Foundation.h>
#import <pthread.h>
#import "pr_airplay.h"
#import "raopserver.h"
#import "webserverconnection.h"
#import "raopsession.h"
#import "log.h"

static raop_server_p server;
static pr_airplay_info info;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

// Replaces libairfloat's log.c, which only prints to stdout.
void log_message(int level, const char *fmt, ...) {
    if (level != LOG_ERROR && level != LOG_INFO) return;
    char line[512]; va_list a; va_start(a, fmt); vsnprintf(line, sizeof line, fmt, a); va_end(a);
    NSLog(@"PR raop: %s", line);
}
void log_data(int level, const void *data, size_t size) {}

static void started(raop_session_p s, void *c) {
    pthread_mutex_lock(&lock); info.playing = true; pthread_mutex_unlock(&lock);
    NSLog(@"PR airplay started");
}
static void ended(raop_session_p s, void *c) {
    pthread_mutex_lock(&lock); info.playing = false; pthread_mutex_unlock(&lock);
    NSLog(@"PR airplay ended");
}
static void track(raop_session_p s, const char *t, const char *ar, const char *al, void *c) {
    pthread_mutex_lock(&lock);
    strlcpy(info.title, t ?: "", sizeof info.title);
    strlcpy(info.artist, ar ?: "", sizeof info.artist);
    strlcpy(info.album, al ?: "", sizeof info.album);
    pthread_mutex_unlock(&lock);
}
static void volume(raop_session_p s, float v, void *c) {
    pthread_mutex_lock(&lock); info.volume = v; pthread_mutex_unlock(&lock);
    NSLog(@"PR airplay volume %f", v);
}
static void new_session(raop_server_p srv, raop_session_p s, void *c) {
    NSLog(@"PR airplay session");
    raop_session_set_client_started_recording_callback(s, started, NULL);
    raop_session_set_client_ended_recording_callback(s, ended, NULL);
    raop_session_set_client_updated_track_info_callback(s, track, NULL);
    raop_session_set_client_updated_volume_callback(s, volume, NULL);
}

bool pr_airplay_start(const char *name) {
    if (server) return true;
    server = raop_server_create((struct raop_server_settings_t){ name, NULL, false });
    raop_server_set_new_session_callback(server, new_session, NULL);
    bool ok = false;
    for (uint16_t port = 5000; port < 5010 && !(ok = raop_server_start(server, port)); port++) {}
    info.advertised = ok;
    return ok;
}
void pr_airplay_stop(void) {
    if (!server) return;
    raop_server_stop(server);
    object_release(server);
    server = NULL;
    memset(&info, 0, sizeof info);
}
void pr_airplay_get_info(pr_airplay_info *out) {
    pthread_mutex_lock(&lock); *out = info; pthread_mutex_unlock(&lock);
}
