#include "bt_sink.h"
#include "bt_uart.h"
#include "btstack.h"
#include "btstack_run_loop_posix.h"
#include "btstack_tlv_posix.h"
#include "classic/btstack_link_key_db_tlv.h"
#include "hci_dump_posix_fs.h"
#include "hci_dump_posix_stdout.h"
#include "hci_transport_h4.h"
#include <arpa/inet.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>

static const bt_sink_options *opt;
static int exit_code = 2;

// ---- decoded audio -> app ----
static int pcm = -1;
static bool playing;
static uint32_t rate;
static float gain = 1.f;
static uint64_t frames_decoded, frames_dropped;
static uint32_t packets, packets_lost;
static uint8_t tail[4]; static size_t tail_len;      // rest of a frame the socket cut in half

// The app reports its own state once a second; keep the newest line for our log.
static char app_status[512];
static void pcm_read_status(void) {
    char b[1024]; ssize_t n;
    while (pcm >= 0 && (n = recv(pcm, b, sizeof b - 1, MSG_DONTWAIT)) > 0) {
        b[n] = 0;
        char *open_ = strrchr(b, '{'), *end = open_ ? strchr(open_, '}') : NULL;
        if (end) { end[1] = 0; snprintf(app_status, sizeof app_status, "%s", open_); }
    }
}
static void pcm_close(void) { if (pcm >= 0) close(pcm); pcm = -1; tail_len = 0; }
static void pcm_open(void) {
    pcm_close();
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(7790), .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    struct { char magic[4]; uint32_t rate, flags; } h = { { 'P', 'R', 'P', '1' }, rate, 1 };   // flag 1: live source
    int on = 1, size = 65536;
    pcm = socket(AF_INET, SOCK_STREAM, 0);
    setsockopt(pcm, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
    setsockopt(pcm, SOL_SOCKET, SO_SNDBUF, &size, sizeof size);
    if (connect(pcm, (struct sockaddr *)&a, sizeof a) || send(pcm, &h, sizeof h, 0) != sizeof h) {
        printf("audio: app is not running (%s)\n", strerror(errno));
        pcm_close();
    } else printf("audio: connected to app, %u Hz\n", (unsigned)rate);
}
static void on_pcm(int16_t *s, int frames, int channels, int sample_rate, void *ctx) {
    (void)sample_rate; (void)ctx;
    int16_t out[256 * 2];
    frames_decoded += (uint64_t)frames;
    if (pcm < 0 || frames > 256) { frames_dropped += (uint64_t)frames; return; }
    for (int i = 0; i < frames; i++) {
        out[2 * i]     = (int16_t)((float)s[channels * i] * gain);
        out[2 * i + 1] = (int16_t)((float)s[channels * i + channels - 1] * gain);
    }
    // Never block the Bluetooth thread. If the app stalls, drop whole frames.
    while (tail_len) {
        ssize_t w = send(pcm, tail, tail_len, MSG_DONTWAIT);
        if (w <= 0) { frames_dropped += (uint64_t)frames; if (w < 0 && errno != EAGAIN) pcm_close(); return; }
        tail_len -= (size_t)w; memmove(tail, tail + w, tail_len);
    }
    size_t n = (size_t)frames * 4;
    ssize_t w = send(pcm, out, n, MSG_DONTWAIT);
    if (w < 0) {
        frames_dropped += (uint64_t)frames;
        if (errno != EAGAIN) { printf("audio: app went away (%s)\n", strerror(errno)); pcm_close(); }
        return;
    }
    size_t cut = (size_t)w % 4;
    if (cut) { tail_len = 4 - cut; memcpy(tail, (uint8_t *)out + w, tail_len); }
    frames_dropped += (n - (size_t)w) / 4;
}

// ---- A2DP ----
static btstack_sbc_decoder_bluedroid_t sbc_state;
static const btstack_sbc_decoder_t *sbc;
static uint8_t sbc_caps[] = { 0xFF, 0xFF, 2, 53 }, sbc_config[4];
static uint16_t next_seq; static bool have_seq;

static void on_media(uint8_t seid, uint8_t *p, uint16_t n) {
    (void)seid;
    if (n < 13 || !sbc) return;
    int head = 12 + 4 * (p[0] & 0x0F);                     // RTP header and CSRC list
    if (n < head + 2) return;
    uint16_t seq = big_endian_read_16(p, 2);
    if (have_seq && seq != next_seq) packets_lost += (uint16_t)(seq - next_seq);
    next_seq = (uint16_t)(seq + 1); have_seq = true; packets++;
    if (p[head] & 0x80) return;                            // fragmented SBC: not seen in practice
    if (playing && pcm < 0 && packets % 256 == 0) pcm_open();   // app started late
    sbc->decode_signed_16(&sbc_state, 0, p + head + 1, (uint16_t)(n - head - 1));
}
static void stream_stop(void) {
    if (playing) printf("stream stopped: %llu frames, %llu dropped, %u packets lost\n", frames_decoded, frames_dropped, (unsigned)packets_lost);
    playing = false; pcm_close();
}
static void on_a2dp(uint8_t type, uint16_t ch, uint8_t *p, uint16_t n) {
    (void)ch; (void)n;
    if (type != HCI_EVENT_PACKET || hci_event_packet_get_type(p) != HCI_EVENT_A2DP_META) return;
    switch (p[2]) {
        case A2DP_SUBEVENT_SIGNALING_MEDIA_CODEC_SBC_CONFIGURATION:
            rate = a2dp_subevent_signaling_media_codec_sbc_configuration_get_sampling_frequency(p);
            printf("codec: SBC %u Hz, channel mode %u, max bitpool %u\n", (unsigned)rate,
                a2dp_subevent_signaling_media_codec_sbc_configuration_get_channel_mode(p),
                a2dp_subevent_signaling_media_codec_sbc_configuration_get_max_bitpool_value(p));
            break;
        case A2DP_SUBEVENT_STREAM_ESTABLISHED:
            printf("A2DP connection: status 0x%02x\n", a2dp_subevent_stream_established_get_status(p));
            break;
        case A2DP_SUBEVENT_STREAM_STARTED:
            printf("stream started\n");
            sbc = btstack_sbc_decoder_bluedroid_init_instance(&sbc_state);
            sbc->configure(&sbc_state, SBC_MODE_STANDARD, on_pcm, NULL);
            have_seq = false; packets = packets_lost = 0; frames_decoded = frames_dropped = 0; playing = true;
            pcm_open();
            break;
        case A2DP_SUBEVENT_STREAM_SUSPENDED:
        case A2DP_SUBEVENT_STREAM_RELEASED:
            stream_stop();
            break;
        case A2DP_SUBEVENT_SIGNALING_CONNECTION_RELEASED:
            stream_stop();
            printf("A2DP disconnected\n");
            break;
        default: break;
    }
}

// ---- AVRCP: the source's volume slider ----
static void on_avrcp(uint8_t type, uint16_t ch, uint8_t *p, uint16_t n) {
    (void)ch; (void)n;
    if (type != HCI_EVENT_PACKET || hci_event_packet_get_type(p) != HCI_EVENT_AVRCP_META) return;
    if (p[2] == AVRCP_SUBEVENT_CONNECTION_ESTABLISHED && avrcp_subevent_connection_established_get_status(p) == 0) {
        avrcp_target_support_event(avrcp_subevent_connection_established_get_avrcp_cid(p), AVRCP_NOTIFICATION_EVENT_VOLUME_CHANGED);
        printf("AVRCP connected\n");
    } else if (p[2] == AVRCP_SUBEVENT_NOTIFICATION_VOLUME_CHANGED) {
        float v = avrcp_subevent_notification_volume_changed_get_absolute_volume(p) / 127.f;
        gain = v * v;                                      // roughly even loudness steps
        printf("volume %d%%\n", (int)(v * 100));
    }
}
static void on_ignored(uint8_t type, uint16_t ch, uint8_t *p, uint16_t n) { (void)type; (void)ch; (void)p; (void)n; }

// ---- stack ----
static btstack_packet_callback_registration_t hci_events;
static btstack_tlv_posix_t tlv_state;
static btstack_timer_source_t ticker, watchdog;

static void on_tick(btstack_timer_source_t *t) {
    uint64_t in, out; bt_uart_counters(&in, &out);
    pcm_read_status();
    if (playing) printf("app: %s\n", app_status);
    if (playing) printf("playing: packets %u lost %u, frames %llu dropped %llu, uart in %llu out %llu\n",
        (unsigned)packets, (unsigned)packets_lost, frames_decoded, frames_dropped, in, out);
    btstack_run_loop_set_timer(t, 5000);
    btstack_run_loop_add_timer(t);
}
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
                else printf("discoverable as \"%s\"\n", opt->name);
            } else if (btstack_event_state_get_state(p) == HCI_STATE_OFF) btstack_run_loop_trigger_exit();
            break;
        case BTSTACK_EVENT_POWERON_FAILED: printf("could not open the UART\n"); exit_code = 3; btstack_run_loop_trigger_exit(); break;
        case HCI_EVENT_COMMAND_COMPLETE:
            if (hci_event_command_complete_get_command_opcode(p) == HCI_OPCODE_HCI_READ_LOCAL_VERSION_INFORMATION)
                printf("chip: HCI %u rev 0x%04x, LMP %u sub 0x%04x, maker 0x%04x\n", p[6], little_endian_read_16(p, 7),
                    p[9], little_endian_read_16(p, 12), little_endian_read_16(p, 10));
            break;
        case HCI_EVENT_CONNECTION_COMPLETE: printf("connection: status 0x%02x\n", hci_event_connection_complete_get_status(p)); break;
        case HCI_EVENT_SIMPLE_PAIRING_COMPLETE: printf("pairing: status 0x%02x\n", hci_event_simple_pairing_complete_get_status(p)); break;
        case HCI_EVENT_DISCONNECTION_COMPLETE: printf("disconnected: reason 0x%02x\n", hci_event_disconnection_complete_get_reason(p)); break;
        default: break;
    }
}
static void stop_on_main(void *ctx) { (void)ctx; hci_power_control(HCI_POWER_OFF); }
static btstack_context_callback_registration_t stop_call = { .callback = stop_on_main };
static void on_signal(int s) { (void)s; btstack_run_loop_execute_on_main_thread(&stop_call); alarm(5); }

static void profiles_init(void) {
    static uint8_t sdp_sink[150], sdp_ct[200], sdp_tg[150];
    l2cap_init();
    sdp_init();
    a2dp_sink_init();
    a2dp_sink_register_packet_handler(on_a2dp);
    a2dp_sink_register_media_handler(on_media);
    a2dp_sink_create_stream_endpoint(AVDTP_AUDIO, AVDTP_CODEC_SBC, sbc_caps, sizeof sbc_caps, sbc_config, sizeof sbc_config);
    avrcp_init(); avrcp_controller_init(); avrcp_target_init();
    avrcp_register_packet_handler(on_avrcp);
    avrcp_controller_register_packet_handler(on_ignored);
    avrcp_target_register_packet_handler(on_avrcp);
    a2dp_sink_create_sdp_record(sdp_sink, sdp_create_service_record_handle(), AVDTP_SINK_FEATURE_MASK_HEADPHONE, NULL, NULL);
    sdp_register_service(sdp_sink);
    avrcp_controller_create_sdp_record(sdp_ct, sdp_create_service_record_handle(), 1 << AVRCP_CONTROLLER_SUPPORTED_FEATURE_CATEGORY_PLAYER_OR_RECORDER, NULL, NULL);
    sdp_register_service(sdp_ct);
    avrcp_target_create_sdp_record(sdp_tg, sdp_create_service_record_handle(), 1 << AVRCP_TARGET_SUPPORTED_FEATURE_CATEGORY_MONITOR_OR_AMPLIFIER, NULL, NULL);
    sdp_register_service(sdp_tg);
    gap_set_local_name(opt->name);
    gap_set_class_of_device(0x240418);                     // audio, rendering; headphones
    gap_set_default_link_policy_settings(LM_LINK_POLICY_ENABLE_ROLE_SWITCH | LM_LINK_POLICY_ENABLE_SNIFF_MODE);
    gap_set_allow_role_switch(true);
    gap_ssp_set_io_capability(SSP_IO_CAPABILITY_NO_INPUT_NO_OUTPUT);
    gap_ssp_set_auto_accept(1);                            // like any speaker: no prompt on this side
    gap_discoverable_control(1);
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
    } else {
        hci_dump_init(hci_dump_posix_stdout_get_instance());
        hci_dump_enable_packet_log(false);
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
    btstack_run_loop_set_timer_handler(&ticker, on_tick);
    btstack_run_loop_set_timer(&ticker, 5000);
    btstack_run_loop_add_timer(&ticker);
    hci_power_control(HCI_POWER_ON);
    btstack_run_loop_execute();
    pcm_close();
    return exit_code;
}
