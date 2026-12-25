#include "bt_media.h"
#include "bt_ctl.h"
#include "bt_nowplaying.h"
#include "bt_pair.h"
#include "btstack.h"
#include <stdio.h>
#include <string.h>

#define ART_PATH "/var/run/lib5cdac-art.jpg"
static uint16_t cid;
static float gain = 1.f;
static bd_addr_t addr;
static struct { char title[256], artist[256], album[256], art[8]; uint32_t ms; } now, next;
static uint8_t state = AVRCP_PLAYBACK_STATUS_STOPPED;
static uint32_t pos_ms;
static uint32_t events;
static bool streaming, want_info, want_status;
static int button = -1, button_tries;
static btstack_timer_source_t retry, follow, settle;

// ---- cover art (Basic Imaging over L2CAP). Only if the source offers it. ----
static avrcp_cover_art_client_t art;
static uint16_t art_cid; static bool art_open, art_up, art_busy;    // open: BTstack still uses `art`
static uint8_t art_ertm[2000], art_data[60000]; static uint32_t art_len; static unsigned art_serial;
static bool art_wanted;
static char art_have[8], art_asked[8];
static l2cap_ertm_config_t art_config = { 1, 2, 2000, 12000, 512, 2, 2, 1 };
static void pump(void);
static void art_connect(void);

static void art_clear(void) { if (*art_have) { *art_have = 0; ctl_send("{\"t\":\"art\"}"); np_art(NULL, 0); } }
static void art_next(void) {
    if (!art_up || art_busy || !strcmp(now.art, art_have)) return;
    if (!*now.art) { art_clear(); return; }
    if (!strcmp(now.art, art_asked)) return;                // already failed for this one
    strcpy(art_asked, now.art); art_len = 0;
    art_busy = avrcp_cover_art_client_get_linked_thumbnail(art_cid, art_asked) == ERROR_CODE_SUCCESS;
}
static void art_done(uint8_t status) {
    art_busy = false;
    printf("cover art: status 0x%02x, %u bytes\n", status, (unsigned)art_len);
    if (!strcmp(art_asked, now.art)) {
        FILE *f = status || art_len < 4 || art_len > sizeof art_data ? NULL : fopen(ART_PATH ".new", "w");
        if (f) {
            fwrite(art_data, 1, art_len, f); fclose(f); rename(ART_PATH ".new", ART_PATH);
            strcpy(art_have, art_asked);
            ctl_send("{\"t\":\"art\",\"id\":%u,\"path\":\"%s\"}", ++art_serial, ART_PATH);
            np_art(art_data, art_len);
        } else art_clear();
    }
    art_next();
}
static void on_art(uint8_t type, uint16_t ch, uint8_t *p, uint16_t n) {
    (void)ch;
    if (type == BIP_DATA_PACKET) {
        if (!art_up) return;                                // the previous device, on its way out
        if (art_len + n <= sizeof art_data) memcpy(art_data + art_len, p, n);
        art_len += n;
        return;
    }
    if (type != HCI_EVENT_PACKET || hci_event_packet_get_type(p) != HCI_EVENT_AVRCP_META) return;
    switch (hci_event_avrcp_meta_get_subevent_code(p)) {
        case AVRCP_SUBEVENT_COVER_ART_CONNECTION_ESTABLISHED: {
            uint8_t st = avrcp_subevent_cover_art_connection_established_get_status(p);
            printf("cover art connection: 0x%02x\n", st);
            if (st) art_open = false;
            if (avrcp_subevent_cover_art_connection_established_get_avrcp_cid(p) != cid) { if (st) art_connect(); break; }
            art_up = st == 0;
            if (art_up) { *art_asked = 0; want_info = true; pump(); }        // sources name the image only now
            break;
        }
        case AVRCP_SUBEVENT_COVER_ART_OPERATION_COMPLETE: if (art_up) art_done(avrcp_subevent_cover_art_operation_complete_get_status(p)); break;
        case AVRCP_SUBEVENT_COVER_ART_CONNECTION_RELEASED:
            art_open = art_up = art_busy = false; printf("cover art connection closed\n");
            if (art_wanted) art_connect();
            break;
        default: break;
    }
}
static void art_connect(void) {
    if (!cid || art_up) return;
    art_wanted = art_open;                                  // still closing for the previous device: later
    if (!art_open) art_open = avrcp_cover_art_client_connect(&art, on_art, addr, art_ertm, sizeof art_ertm, &art_config, &art_cid) == ERROR_CODE_SUCCESS;
}

// ---- one AVRCP request at a time ----
static void on_retry(btstack_timer_source_t *t) { (void)t; pump(); }
static void again(void) {
    btstack_run_loop_remove_timer(&retry);
    btstack_run_loop_set_timer_handler(&retry, on_retry);
    btstack_run_loop_set_timer(&retry, 120);
    btstack_run_loop_add_timer(&retry);
}
static void pump(void) {
    if (!cid) return;
    if (button >= 0) {
        uint8_t r = button == MEDIA_PLAY ? avrcp_controller_play(cid) : button == MEDIA_PAUSE ? avrcp_controller_pause(cid) :
            button == MEDIA_NEXT ? avrcp_controller_forward(cid) : avrcp_controller_backward(cid);
        if (r == ERROR_CODE_SUCCESS || ++button_tries > 20) button = -1;
    } else if (want_info) { if (avrcp_controller_get_now_playing_info(cid) == ERROR_CODE_SUCCESS) { want_info = false; memset(&next, 0, sizeof next); } }
    else if (want_status) { if (avrcp_controller_get_play_status(cid) == ERROR_CODE_SUCCESS) want_status = false; }
    if (button >= 0 || want_info || want_status) again();
}
static bool is_playing(void) { return state == AVRCP_PLAYBACK_STATUS_PLAYING || (state == AVRCP_PLAYBACK_STATUS_ERROR && streaming); }
void media_button(int which) {
    if (which == MEDIA_TOGGLE) which = is_playing() ? MEDIA_PAUSE : MEDIA_PLAY;
    button = which; button_tries = 0; pump();
}
void media_refresh(void) { if (cid) { want_status = true; pump(); } }

static void publish_play(void) {
    ctl_send("{\"t\":\"play\",\"v\":\"%s\",\"pos\":%u}", is_playing() ? "playing" : state == AVRCP_PLAYBACK_STATUS_PAUSED ? "paused" : "stopped", (unsigned)pos_ms);
    np_play(is_playing(), pos_ms);
}
static void publish_track(void) {
    char a[600], b[600], c[600];
    ctl_send("{\"t\":\"track\",\"title\":%s,\"artist\":%s,\"album\":%s,\"dur\":%u}", ctl_quote(a, now.title), ctl_quote(b, now.artist), ctl_quote(c, now.album), (unsigned)now.ms);
    np_track(now.title, now.artist, now.album, now.ms);
}
void media_streaming(bool on) {
    streaming = on;
    if (state == AVRCP_PLAYBACK_STATUS_ERROR || !cid) publish_play();
}
// BTstack 8084741 miscounts the reply by one byte and never reports it complete, so the track is
// taken as complete shortly after its last field.
static void on_settle(btstack_timer_source_t *t) {
    (void)t;
    if (!strcmp(next.title, "Not Provided")) memset(next.title, 0, sizeof next.title);   // Android's word for nothing
    if (memcmp(&now, &next, sizeof now)) { now = next; publish_track(); art_next(); }
}
static void field(void) {
    btstack_run_loop_remove_timer(&settle);
    btstack_run_loop_set_timer_handler(&settle, on_settle);
    btstack_run_loop_set_timer(&settle, 60);
    btstack_run_loop_add_timer(&settle);
}
#define TEXT(dst, kind) do { uint8_t n = avrcp_subevent_now_playing_##kind##_info_get_value_len(p); \
    memcpy(dst, avrcp_subevent_now_playing_##kind##_info_get_value(p), n); dst[n] = 0; field(); } while (0)

static void on_controller(uint8_t type, uint16_t ch, uint8_t *p, uint16_t n) {
    (void)ch; (void)n;
    if (type != HCI_EVENT_PACKET || hci_event_packet_get_type(p) != HCI_EVENT_AVRCP_META || !cid || little_endian_read_16(p, 3) != cid) return;
    switch (p[2]) {
        case AVRCP_SUBEVENT_GET_CAPABILITY_EVENT_ID: events |= 1u << avrcp_subevent_get_capability_event_id_get_event_id(p); break;
        case AVRCP_SUBEVENT_GET_CAPABILITY_EVENT_ID_DONE: {
            // Not the position: some sources would then wake us every second.
            static const uint8_t useful[] = { AVRCP_NOTIFICATION_EVENT_PLAYBACK_STATUS_CHANGED, AVRCP_NOTIFICATION_EVENT_TRACK_CHANGED,
                AVRCP_NOTIFICATION_EVENT_NOW_PLAYING_CONTENT_CHANGED, AVRCP_NOTIFICATION_EVENT_UIDS_CHANGED };
            for (unsigned i = 0; i < sizeof useful; i++) if (events & (1u << useful[i])) avrcp_controller_enable_notification(cid, useful[i]);
            printf("AVRCP events 0x%x\n", (unsigned)events);
            want_info = want_status = true; pump();
            art_connect();
            break;
        }
        case AVRCP_SUBEVENT_NOTIFICATION_PLAYBACK_STATUS_CHANGED:
            state = avrcp_subevent_notification_playback_status_changed_get_play_status(p);
            want_info = want_status = true; pump();         // some players name the track only once they play
            break;
        case AVRCP_SUBEVENT_NOTIFICATION_TRACK_CHANGED:
        case AVRCP_SUBEVENT_NOTIFICATION_NOW_PLAYING_CONTENT_CHANGED:
            want_info = want_status = true; pump();
            break;
        case AVRCP_SUBEVENT_NOTIFICATION_EVENT_UIDS_CHANGED: *art_asked = 0; want_info = true; pump(); break;
        case AVRCP_SUBEVENT_NOW_PLAYING_TITLE_INFO:  TEXT(next.title, title); break;
        case AVRCP_SUBEVENT_NOW_PLAYING_ARTIST_INFO: TEXT(next.artist, artist); break;
        case AVRCP_SUBEVENT_NOW_PLAYING_ALBUM_INFO:  TEXT(next.album, album); break;
        case AVRCP_SUBEVENT_NOW_PLAYING_SONG_LENGTH_MS_INFO: next.ms = avrcp_subevent_now_playing_song_length_ms_info_get_song_length(p); field(); break;
        case AVRCP_SUBEVENT_NOW_PLAYING_COVER_ART_INFO:
            if (avrcp_subevent_now_playing_cover_art_info_get_value_len(p) == 7) { memcpy(next.art, avrcp_subevent_now_playing_cover_art_info_get_value(p), 7); next.art[7] = 0; field(); }
            break;
        case AVRCP_SUBEVENT_PLAY_STATUS:
            state = avrcp_subevent_play_status_get_play_status(p);
            pos_ms = avrcp_subevent_play_status_get_song_position(p);
            if (pos_ms == 0xFFFFFFFF) pos_ms = 0;
            publish_play(); pump();
            break;
        case AVRCP_SUBEVENT_OPERATION_COMPLETE: pump(); break;
        default: break;
    }
}
static void on_avrcp(uint8_t type, uint16_t ch, uint8_t *p, uint16_t n) {
    (void)ch; (void)n;
    if (type != HCI_EVENT_PACKET || hci_event_packet_get_type(p) != HCI_EVENT_AVRCP_META) return;
    if (p[2] == AVRCP_SUBEVENT_CONNECTION_ESTABLISHED) {
        uint8_t st = avrcp_subevent_connection_established_get_status(p);
        printf("AVRCP connection: 0x%02x\n", st);
        bd_addr_t a; avrcp_subevent_connection_established_get_bd_addr(p, a);
        if (st || bd_addr_cmp(a, pair_peer())) return;
        cid = avrcp_subevent_connection_established_get_avrcp_cid(p);
        bd_addr_copy(addr, a);
        avrcp_target_support_event(cid, AVRCP_NOTIFICATION_EVENT_VOLUME_CHANGED);
        events = 0;
        avrcp_controller_get_supported_events(cid);
    } else if (!cid || little_endian_read_16(p, 3) != cid) return;
    else if (p[2] == AVRCP_SUBEVENT_CONNECTION_RELEASED) { cid = 0; printf("AVRCP closed\n"); }
    else if (p[2] == AVRCP_SUBEVENT_NOTIFICATION_VOLUME_CHANGED) {
        float v = (float)avrcp_subevent_notification_volume_changed_get_absolute_volume(p) / 127.f;
        gain = v * v;                                       // roughly even loudness steps
        ctl_send("{\"t\":\"vol\",\"v\":%d}", (int)(v * 100 + 0.5f));
    }
}
float media_gain(void) { return gain; }

static void on_follow(btstack_timer_source_t *t) { (void)t; if (!cid) { uint16_t c; avrcp_connect(addr, &c); } }
void media_link_up(const uint8_t a[6]) {
    bd_addr_copy(addr, a); state = AVRCP_PLAYBACK_STATUS_ERROR;
    btstack_run_loop_remove_timer(&follow);
    btstack_run_loop_set_timer_handler(&follow, on_follow);
    btstack_run_loop_set_timer(&follow, 1500);              // most sources open it themselves
    btstack_run_loop_add_timer(&follow);
}
void media_link_down(void) {
    btstack_run_loop_remove_timer(&follow); btstack_run_loop_remove_timer(&retry); btstack_run_loop_remove_timer(&settle);
    cid = 0; button = -1; want_info = want_status = art_up = art_busy = art_wanted = false; gain = 1.f; pos_ms = 0;
    state = AVRCP_PLAYBACK_STATUS_STOPPED; streaming = false; *art_asked = 0;
    memset(&now, 0, sizeof now); publish_track(); publish_play(); art_clear();
}
void media_init(void) {
    static uint8_t sdp_ct[250], sdp_tg[200];
    avrcp_init(); avrcp_controller_init(); avrcp_target_init(); avrcp_cover_art_client_init();
    avrcp_register_packet_handler(on_avrcp);
    avrcp_controller_register_packet_handler(on_controller);
    avrcp_target_register_packet_handler(on_avrcp);
    avrcp_controller_create_sdp_record(sdp_ct, sdp_create_service_record_handle(), 1 << AVRCP_CONTROLLER_SUPPORTED_FEATURE_CATEGORY_PLAYER_OR_RECORDER |
        1 << AVRCP_CONTROLLER_SUPPORTED_FEATURE_COVER_ART_GET_IMAGE_PROPERTIES | 1 << AVRCP_CONTROLLER_SUPPORTED_FEATURE_COVER_ART_GET_IMAGE |
        1 << AVRCP_CONTROLLER_SUPPORTED_FEATURE_COVER_ART_GET_LINKED_THUMBNAIL, NULL, NULL);
    sdp_register_service(sdp_ct);
    avrcp_target_create_sdp_record(sdp_tg, sdp_create_service_record_handle(), 1 << AVRCP_TARGET_SUPPORTED_FEATURE_CATEGORY_MONITOR_OR_AMPLIFIER, NULL, NULL);
    sdp_register_service(sdp_tg);
}
