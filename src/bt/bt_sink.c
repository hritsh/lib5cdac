#include "bt_sink.h"
#include "../core/pr_eq.h"
#include "bt_audio.h"
#include "bt_ctl.h"
#include "bt_media.h"
#include "bt_nowplaying.h"
#include "bt_pair.h"
#include "bt_uart.h"
#include "btstack.h"
#include "btstack_run_loop_posix.h"
#include "btstack_tlv_posix.h"
#include "classic/btstack_link_key_db_tlv.h"
#include "hci_dump_posix_fs.h"
#include "hci_transport_h4.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <unistd.h>

static const bt_sink_options *opt;
static int exit_code = 2;

// ---- decoded audio ----
static bool playing;
static uint32_t rate = 44100;
static uint32_t packets_lost, media_bytes, quiet; static bool resting;
static pr_eq eq;
static pr_eq_band bands[PR_EQ_BANDS]; static int nbands;

static void on_pcm(int16_t *s, int frames, int channels, int sample_rate, void *ctx) {
    (void)sample_rate; (void)ctx;
    int16_t out[256 * 2];
    if (frames > 256) return;
    // Sources keep sending silence for a while after a pause. Rest the audio hardware meanwhile.
    bool silent = true;
    for (int i = 0; silent && i < frames * channels; i++) silent = s[i] == 0;
    quiet = silent ? quiet + (uint32_t)frames : 0;
    if (quiet > rate * 5) { if (!resting) { resting = true; bt_audio_stop(); } return; }
    if (resting) { resting = false; bt_audio_start(rate); }
    pr_eq_run(&eq, s, channels, frames, media_gain(), out);
    bt_audio_push(out, (uint32_t)frames);
}
static void set_eq(const char *p) {                        // "31:3.0:1.41 62:-2:1.41 ..."; empty is flat
    int n = 0, used;
    while (n < PR_EQ_BANDS && sscanf(p, " %f:%f:%f%n", &bands[n].hz, &bands[n].db, &bands[n].q, &used) == 3) { p += used; n++; }
    nbands = n;
    pr_eq_set(&eq, bands, n, rate);
}

// ---- A2DP ----
static btstack_sbc_decoder_bluedroid_t sbc_state;
static const btstack_sbc_decoder_t *sbc;
static uint8_t sbc_caps[] = { 0xFF, 0xFF, 2, 53 }, sbc_config[2][4];
static int seid_now = -1;                                 // the slot whose audio we play
static uint16_t next_seq; static bool have_seq;

static void on_media(uint8_t seid, uint8_t *p, uint16_t n) {
    if (seid != seid_now || n < 13 || !sbc || !playing) return;
    int head = 12 + 4 * (p[0] & 0x0F);                     // RTP header and CSRC list
    if (n < head + 2) return;
    uint16_t seq = big_endian_read_16(p, 2);
    if (have_seq && seq != next_seq) packets_lost += (uint16_t)(seq - next_seq);
    next_seq = (uint16_t)(seq + 1); have_seq = true; media_bytes += n;
    if (p[head] & 0x80) return;                            // fragmented SBC: not seen in practice
    sbc->decode_signed_16(&sbc_state, 0, p + head + 1, (uint16_t)(n - head - 1));
}
static void vu_update(void);
static void stream(bool on) {
    if (on) {
        sbc = btstack_sbc_decoder_bluedroid_init_instance(&sbc_state);
        sbc->configure(&sbc_state, SBC_MODE_STANDARD, on_pcm, NULL);
        have_seq = resting = false; packets_lost = quiet = 0;
        pr_eq_set(&eq, bands, nbands, rate);
        bt_audio_start(rate);
    } else if (playing) bt_audio_stop();
    if (on != playing) printf("stream %s\n", on ? "started" : "stopped");
    playing = on; media_streaming(on); vu_update();
}
static void on_codec(uint8_t *p) {
    int mode = a2dp_subevent_signaling_media_codec_sbc_configuration_get_channel_mode(p), pool = a2dp_subevent_signaling_media_codec_sbc_configuration_get_max_bitpool_value(p);
    int ch = a2dp_subevent_signaling_media_codec_sbc_configuration_get_num_channels(p), bl = a2dp_subevent_signaling_media_codec_sbc_configuration_get_block_length(p);
    int sub = a2dp_subevent_signaling_media_codec_sbc_configuration_get_subbands(p);
    rate = a2dp_subevent_signaling_media_codec_sbc_configuration_get_sampling_frequency(p);
    bool joint = mode == AVDTP_CHANNEL_MODE_JOINT_STEREO, shared = joint || mode == AVDTP_CHANNEL_MODE_STEREO;
    int bits = (shared ? bl * pool : bl * pool * ch) + (joint ? sub : 0), frame = 4 + sub * ch / 2 + (bits + 7) / 8;
    int kbps = bl && sub ? (int)(8.0 * frame * rate / (bl * sub) / 1000 + 0.5) : 0;
    ctl_send("{\"t\":\"codec\",\"name\":\"SBC\",\"rate\":%u,\"mode\":\"%s\",\"kbps\":%d}", (unsigned)rate, joint ? "JOINT" : ch == 2 ? "STEREO" : "MONO", kbps);
}
static uint16_t source;                                   // A2DP connection we listen to
void sink_drop(void) { source = 0; seid_now = -1; stream(false); media_link_down(); }
static void on_a2dp(uint8_t type, uint16_t ch, uint8_t *p, uint16_t n) {
    (void)ch; (void)n;
    if (type != HCI_EVENT_PACKET || hci_event_packet_get_type(p) != HCI_EVENT_A2DP_META) return;
    bd_addr_t a;
    if (p[2] != A2DP_SUBEVENT_SIGNALING_CONNECTION_ESTABLISHED && little_endian_read_16(p, 3) != source) return;
    switch (p[2]) {
        case A2DP_SUBEVENT_SIGNALING_CONNECTION_ESTABLISHED:
            if (a2dp_subevent_signaling_connection_established_get_status(p)) { pair_audio_failed(a2dp_subevent_signaling_connection_established_get_status(p)); break; }
            a2dp_subevent_signaling_connection_established_get_bd_addr(p, a);
            if (bd_addr_cmp(a, pair_peer())) break;        // not the device we switched to
            source = a2dp_subevent_signaling_connection_established_get_a2dp_cid(p);
            pair_audio_up(a, a2dp_subevent_signaling_connection_established_get_a2dp_cid(p));
            media_link_up(a);
            break;
        case A2DP_SUBEVENT_SIGNALING_MEDIA_CODEC_SBC_CONFIGURATION: on_codec(p); break;
        case A2DP_SUBEVENT_STREAM_ESTABLISHED:
            if (!a2dp_subevent_stream_established_get_status(p)) seid_now = a2dp_subevent_stream_established_get_local_seid(p);
            printf("A2DP stream: status 0x%02x\n", a2dp_subevent_stream_established_get_status(p)); break;
        case A2DP_SUBEVENT_STREAM_STARTED: stream(true); break;
        case A2DP_SUBEVENT_STREAM_SUSPENDED:
        case A2DP_SUBEVENT_STREAM_RELEASED: stream(false); break;
        case A2DP_SUBEVENT_SIGNALING_CONNECTION_RELEASED:
            sink_drop(); pair_audio_down();
            break;
        default: break;
    }
}

// ---- reports, only while someone is looking ----
static int watchers; static bool want_vu;
static btstack_timer_source_t stats_timer, vu_timer;

static void on_vu(btstack_timer_source_t *t) {
    int l, r; bt_audio_peaks(&l, &r);
    ctl_send("{\"t\":\"vu\",\"l\":%d,\"r\":%d}", l, r);
    btstack_run_loop_set_timer(t, 80); btstack_run_loop_add_timer(t);
}
static void vu_update(void) {
    btstack_run_loop_remove_timer(&vu_timer);
    if (watchers && want_vu && playing) on_vu(&vu_timer);
    else if (watchers && want_vu) ctl_send("{\"t\":\"vu\",\"l\":0,\"r\":0}");
}
static void on_stats(btstack_timer_source_t *t) {
    char audio[300]; bt_audio_status(audio, sizeof audio);
    ctl_send("{\"t\":\"stats\",\"kbps\":%u,\"lost\":%u,\"rssi\":%d,%s}", (unsigned)(media_bytes * 8 / 2000), (unsigned)packets_lost, pair_signal(), audio);
    media_bytes = 0; pair_poll_signal();
    btstack_run_loop_set_timer(t, 2000); btstack_run_loop_add_timer(t);
}
static void on_command(char *line) {
    char *arg = strchr(line, ' ');
    if (arg) *arg++ = 0; else arg = line + strlen(line);
    static const char *const keys[] = { "play", "pause", "toggle", "next", "prev" };    // order of MEDIA_*
    for (int i = 0; i < 5; i++) if (!strcmp(line, keys[i])) { media_button(i); return; }
    if (!strcmp(line, "eq")) set_eq(arg);
    else if (!strcmp(line, "vu")) { want_vu = atoi(arg); vu_update(); }
    else if (!strcmp(line, "watchers")) {
        watchers = atoi(arg); btstack_run_loop_remove_timer(&stats_timer); media_bytes = 0;
        if (!watchers) want_vu = false;
        if (watchers) { media_refresh(); btstack_run_loop_set_timer(&stats_timer, 2000); btstack_run_loop_add_timer(&stats_timer); }
        vu_update();
    } else if (!strcmp(line, "refresh")) media_refresh();
    else if (!strcmp(line, "quit")) hci_power_control(HCI_POWER_OFF);
    else if (!pair_command(line, arg)) printf("unknown command %s\n", line);
}

// ---- stack ----
static btstack_packet_callback_registration_t hci_events;
static btstack_tlv_posix_t tlv_state;
static btstack_timer_source_t watchdog;

static void on_no_start(btstack_timer_source_t *t) {
    (void)t;
    uint64_t in, out; bt_uart_counters(&in, &out);
    printf("chip did not start in 15 s: sent %llu bytes, received %llu\n", out, in);
    fflush(NULL); _exit(4);
}
static void on_hci(uint8_t type, uint16_t ch, uint8_t *p, uint16_t n) {
    (void)ch; (void)n;
    if (type != HCI_EVENT_PACKET) return;
    switch (hci_event_packet_get_type(p)) {
        case BTSTACK_EVENT_STATE:
            if (btstack_event_state_get_state(p) == HCI_STATE_WORKING) {
                btstack_run_loop_remove_timer(&watchdog);
                exit_code = 0;
                printf("CHIP UP\n");
                if (opt->probe_only) hci_power_control(HCI_POWER_OFF);
                else { ctl_send("{\"t\":\"ready\"}"); pair_ready(); }
            } else if (btstack_event_state_get_state(p) == HCI_STATE_OFF) btstack_run_loop_trigger_exit();
            break;
        case BTSTACK_EVENT_POWERON_FAILED: printf("could not open the UART\n"); exit_code = 3; btstack_run_loop_trigger_exit(); break;
        case HCI_EVENT_COMMAND_COMPLETE:
            if (hci_event_command_complete_get_command_opcode(p) == HCI_OPCODE_HCI_READ_LOCAL_VERSION_INFORMATION)
                printf("chip: HCI %u rev 0x%04x, LMP %u sub 0x%04x, maker 0x%04x\n", p[6], little_endian_read_16(p, 7),
                    p[9], little_endian_read_16(p, 12), little_endian_read_16(p, 10));
            break;
        default: break;
    }
    if (!opt->probe_only) pair_hci_event(p);
}
static void stop_on_main(void *ctx) { (void)ctx; hci_power_control(HCI_POWER_OFF); }
static btstack_context_callback_registration_t stop_call = { .callback = stop_on_main };
static void on_signal(int s) { (void)s; btstack_run_loop_execute_on_main_thread(&stop_call); alarm(5); }

static void profiles_init(void) {
    static uint8_t sdp_sink[150];
    l2cap_init();
    sdp_init();
    rfcomm_init();                                         // the cover art client expects it
    a2dp_sink_init();
    a2dp_sink_register_packet_handler(on_a2dp);
    a2dp_sink_register_media_handler(on_media);
    // Two slots: a device that takes over asks for a free one before the old device has let go of its own.
    for (int i = 0; i < 2; i++) a2dp_sink_create_stream_endpoint(AVDTP_AUDIO, AVDTP_CODEC_SBC, sbc_caps, sizeof sbc_caps, sbc_config[i], sizeof sbc_config[i]);
    media_init();
    a2dp_sink_create_sdp_record(sdp_sink, sdp_create_service_record_handle(), AVDTP_SINK_FEATURE_MASK_HEADPHONE, NULL, NULL);
    sdp_register_service(sdp_sink);
    gap_set_local_name(opt->name);
    gap_set_class_of_device(0x240418);                     // audio, rendering; headphones
    gap_set_default_link_policy_settings(LM_LINK_POLICY_ENABLE_ROLE_SWITCH | LM_LINK_POLICY_ENABLE_SNIFF_MODE);
    gap_set_allow_role_switch(true);
    pair_init(opt->state_dir);
}

int bt_sink_run(const bt_sink_options *o) {
    opt = o;
    static char path[512];
    static hci_transport_config_uart_t uart = { .type = HCI_TRANSPORT_CONFIG_UART, .flowcontrol = 1 };
    btstack_memory_init();
    btstack_run_loop_init(btstack_run_loop_posix_get_instance());
    if (o->packet_log) {
        snprintf(path, sizeof path, "%s/hci.pklg", o->state_dir);
        hci_dump_posix_fs_open(path, HCI_DUMP_PACKETLOGGER);
        hci_dump_init(hci_dump_posix_fs_get_instance());
    }
    uart.baudrate_init = o->baud;
    uart.device_name = o->uart;
    hci_init(hci_transport_h4_instance_for_uart(bt_uart_instance()), &uart);
    snprintf(path, sizeof path, "%s/pairings.tlv", o->state_dir);
    const btstack_tlv_t *tlv = btstack_tlv_posix_init_instance(&tlv_state, path);
    btstack_tlv_set_instance(tlv, &tlv_state);
    hci_set_link_key_db(btstack_link_key_db_tlv_get_instance(tlv, &tlv_state));
    hci_events.callback = on_hci;
    hci_add_event_handler(&hci_events);
    if (!o->probe_only) profiles_init();
    signal(SIGINT, on_signal); signal(SIGTERM, on_signal); signal(SIGHUP, on_signal); signal(SIGPIPE, SIG_IGN);
    btstack_run_loop_set_timer_handler(&watchdog, on_no_start);
    btstack_run_loop_set_timer(&watchdog, 15000);
    btstack_run_loop_add_timer(&watchdog);
    btstack_run_loop_set_timer_handler(&stats_timer, on_stats);
    btstack_run_loop_set_timer_handler(&vu_timer, on_vu);
    if (!o->probe_only) ctl_open(o->control_fd, on_command);
    hci_power_control(HCI_POWER_ON);
    btstack_run_loop_execute();
    bt_audio_stop();
    return exit_code;
}
