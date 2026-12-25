#include "bt_pair.h"
#include "bt_ctl.h"
#include "bt_media.h"
#include "bt_sink.h"
#include "btstack.h"
#include <stdio.h>
#include <string.h>

#define MAX_DEVICES 8
#define WINDOW_S    120
typedef struct { bd_addr_t a; char name[64]; } device;
static device dev[MAX_DEVICES]; static int ndev;          // most recent first
static char path[512];

static hci_con_handle_t acl = HCI_CON_HANDLE_INVALID;
static bd_addr_t peer, wanted, asking;
static char peer_name[64];
static bool window, audio, ask, have_wanted, stay_down, dialing;
static uint32_t ask_code;
static uint16_t a2dp;
static int tries, rssi;
static btstack_timer_source_t window_timer, retry_timer;
// A known device calling while another is connected. It takes over once its link is encrypted, which
// proves it holds the key from pairing: an address alone can be faked.
static hci_con_handle_t caller = HCI_CON_HANDLE_INVALID; static bd_addr_t caller_addr;
static btstack_timer_source_t caller_timer;
static bd_addr_t cut_addr; static uint32_t cut_at; static bool cut;     // may not take over straight back
#define CUT_MS 5000

// ---- known devices ----
static int find(const bd_addr_t a) { for (int i = 0; i < ndev; i++) if (!bd_addr_cmp(dev[i].a, a)) return i; return -1; }
static bool known(const bd_addr_t a) {
    link_key_t k; link_key_type_t t; bd_addr_t c; bd_addr_copy(c, a);
    return gap_get_link_key_for_bd_addr(c, k, &t);
}
static void save(void) {
    FILE *f = fopen(path, "w");
    if (!f) return;
    for (int i = 0; i < ndev; i++) fprintf(f, "%s\t%s\n", bd_addr_to_str(dev[i].a), dev[i].name);
    fclose(f);
}
static void publish_devices(void) {
    char b[3000], q[600]; int n = 0;
    for (int i = 0; i < ndev; i++)
        n += snprintf(b + n, sizeof b - (size_t)n, "%s{\"a\":\"%s\",\"n\":%.200s,\"on\":%s}", i ? "," : "", bd_addr_to_str(dev[i].a),
            ctl_quote(q, dev[i].name), audio && !bd_addr_cmp(dev[i].a, peer) ? "true" : "false");
    ctl_send("{\"t\":\"devices\",\"list\":[%s]}", n ? b : "");
}
static void remember(const bd_addr_t a, const char *name) {       // moves it to the front
    int i = find(a); device d; memset(&d, 0, sizeof d);
    if (i >= 0) d = dev[i]; else { bd_addr_copy(d.a, a); i = ndev < MAX_DEVICES ? ndev++ : MAX_DEVICES - 1; }
    if (name && *name) snprintf(d.name, sizeof d.name, "%s", name);
    memmove(dev + 1, dev, (size_t)i * sizeof *dev);
    dev[0] = d;
    save(); publish_devices();
}
static void load(void) {
    FILE *f = fopen(path, "r"); char line[200]; ndev = 0;
    while (f && ndev < MAX_DEVICES && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\n")] = 0;
        char *tab = strchr(line, '\t'); if (!tab) continue;
        *tab = 0;
        if (!sscanf_bd_addr(line, dev[ndev].a) || !known(dev[ndev].a)) continue;
        snprintf(dev[ndev].name, sizeof dev[0].name, "%s", tab + 1); ndev++;
    }
    if (f) fclose(f);
    btstack_link_key_iterator_t it; bd_addr_t a; link_key_t k; link_key_type_t t;
    if (!gap_link_key_iterator_init(&it)) return;
    while (gap_link_key_iterator_get_next(&it, a, k, &t)) if (find(a) < 0 && ndev < MAX_DEVICES) bd_addr_copy(dev[ndev++].a, a);
    gap_link_key_iterator_done(&it);
}

// ---- status ----
static void publish_link(void) {
    char q[600]; int i = find(peer);
    const char *n = *peer_name ? peer_name : i >= 0 ? dev[i].name : "";
    ctl_send("{\"t\":\"link\",\"v\":\"%s\",\"name\":%s}", audio ? "connected" : acl != HCI_CON_HANDLE_INVALID || dialing ? "connecting" : "idle",
        ctl_quote(q, dialing && !audio && acl == HCI_CON_HANDLE_INVALID && find(wanted) >= 0 ? dev[find(wanted)].name : n));
}
static void publish_ask(void) {
    char q[600]; int i = find(asking);
    if (ask) ctl_send("{\"t\":\"pairreq\",\"name\":%s,\"code\":\"%06u\"}", ctl_quote(q, !bd_addr_cmp(asking, peer) && *peer_name ? peer_name : i >= 0 ? dev[i].name : ""), (unsigned)ask_code);
    else ctl_send("{\"t\":\"pairreq\"}");
}
static void answer(bool yes) {
    if (!ask) return;
    ask = false;
    if (yes) gap_ssp_confirmation_response(asking); else gap_ssp_confirmation_negative(asking);
    publish_ask();
}
static void reachable(void) {                             // stays on while connected, so another device can take over
    gap_connectable_control(ndev > 0 || window);
    gap_discoverable_control(window);
}

// ---- connecting out ----
static void dial(void) {
    if (!have_wanted || audio || dialing || window || acl != HCI_CON_HANDLE_INVALID) return;
    dialing = a2dp_sink_establish_stream(wanted, &a2dp) == ERROR_CODE_SUCCESS;
    publish_link();
}
static void on_retry(btstack_timer_source_t *t) { (void)t; dial(); }
static void retry_in(uint32_t ms) {
    btstack_run_loop_remove_timer(&retry_timer);
    btstack_run_loop_set_timer_handler(&retry_timer, on_retry);
    btstack_run_loop_set_timer(&retry_timer, ms);
    btstack_run_loop_add_timer(&retry_timer);
}
static void retry_later(void) {
    static const uint32_t wait[] = { 2, 5, 10, 20, 40, 60 };       // then wait to be called
    if (stay_down || !have_wanted || tries >= 6) return;
    retry_in(wait[tries++] * 1000);
}
static void hang_up(void) {
    btstack_run_loop_remove_timer(&retry_timer);
    if (caller != HCI_CON_HANDLE_INVALID) gap_disconnect(caller);
    if (acl != HCI_CON_HANDLE_INVALID) gap_disconnect(acl);
}

// ---- pairing window ----
static void set_window(bool on) {
    btstack_run_loop_remove_timer(&window_timer);
    if (on == window) return;
    window = on;
    if (!on) answer(false);
    gap_set_bondable_mode(on);
    reachable();
    ctl_send("{\"t\":\"pair\",\"v\":%s,\"left\":%d}", on ? "true" : "false", on ? WINDOW_S : 0);
}
static void on_window_end(btstack_timer_source_t *t) { (void)t; set_window(false); tries = 0; retry_in(500); }
static void window_for(uint32_t s) {
    btstack_run_loop_remove_timer(&window_timer);
    btstack_run_loop_set_timer_handler(&window_timer, on_window_end);
    btstack_run_loop_set_timer(&window_timer, s * 1000);
    btstack_run_loop_add_timer(&window_timer);
}
static int may_connect(bd_addr_t a, hci_link_type_t type) {
    if (type != HCI_LINK_TYPE_ACL || caller != HCI_CON_HANDLE_INVALID) return false;
    if (cut && btstack_run_loop_get_time_ms() - cut_at > CUT_MS) cut = false;
    if (cut && !bd_addr_cmp(a, cut_addr)) return false;
    return known(a) || (window && acl == HCI_CON_HANDLE_INVALID);
}

// ---- switching to a device that calls ----
static void on_caller_idle(btstack_timer_source_t *t) { (void)t; if (caller != HCI_CON_HANDLE_INVALID) gap_disconnect(caller); }
static void caller_gone(void) { btstack_run_loop_remove_timer(&caller_timer); caller = HCI_CON_HANDLE_INVALID; }
static void take_over(void) {
    hci_con_handle_t old = acl;
    printf("switching to another device\n");
    bd_addr_copy(cut_addr, peer); cut_at = btstack_run_loop_get_time_ms(); cut = true;
    btstack_run_loop_remove_timer(&retry_timer);
    sink_drop();                                          // before peer changes: late events of the old link are ignored
    acl = caller; bd_addr_copy(peer, caller_addr); caller_gone();
    bd_addr_copy(wanted, peer); have_wanted = true;
    audio = dialing = false; rssi = 0; *peer_name = 0;
    gap_disconnect(old);
    publish_link(); publish_devices();
}

void pair_init(const char *dir) {
    snprintf(path, sizeof path, "%s/devices", dir);
    gap_set_bondable_mode(0);
    gap_register_classic_connection_filter(may_connect);
    gap_ssp_set_io_capability(SSP_IO_CAPABILITY_DISPLAY_YES_NO);
    gap_ssp_set_authentication_requirement(SSP_IO_AUTHREQ_MITM_PROTECTION_NOT_REQUIRED_GENERAL_BONDING);
    gap_ssp_set_auto_accept(0);
}
void pair_ready(void) {
    load(); publish_devices(); publish_link(); reachable();
    if (ndev) { bd_addr_copy(wanted, dev[0].a); have_wanted = true; retry_in(300); }
}

void pair_hci_event(uint8_t *p) {
    bd_addr_t a;
    switch (hci_event_packet_get_type(p)) {
        case HCI_EVENT_CONNECTION_COMPLETE:
            hci_event_connection_complete_get_bd_addr(p, a);
            printf("connection: status 0x%02x\n", hci_event_connection_complete_get_status(p));
            if (hci_event_connection_complete_get_status(p)) break;     // a failed call is reported by A2DP
            if (acl != HCI_CON_HANDLE_INVALID) {
                hci_con_handle_t h = hci_event_connection_complete_get_connection_handle(p);
                // Our own call to the last device was answered late: whoever got here first stays.
                if (caller != HCI_CON_HANDLE_INVALID || (dialing && !bd_addr_cmp(a, wanted))) { gap_disconnect(h); break; }
                caller = h; bd_addr_copy(caller_addr, a);
                btstack_run_loop_remove_timer(&caller_timer);
                btstack_run_loop_set_timer_handler(&caller_timer, on_caller_idle);
                btstack_run_loop_set_timer(&caller_timer, 10000);
                btstack_run_loop_add_timer(&caller_timer);
                break;
            }
            acl = hci_event_connection_complete_get_connection_handle(p);
            bd_addr_copy(peer, a); *peer_name = 0;
            gap_remote_name_request(a, 1, 0);
            publish_link();
            break;
        case HCI_EVENT_ENCRYPTION_CHANGE:
            if (caller != HCI_CON_HANDLE_INVALID && hci_event_encryption_change_get_connection_handle(p) == caller &&
                !hci_event_encryption_change_get_status(p) && hci_event_encryption_change_get_encryption_enabled(p)) take_over();
            break;
        case HCI_EVENT_REMOTE_NAME_REQUEST_COMPLETE:
            hci_event_remote_name_request_complete_get_bd_addr(p, a);
            if (hci_event_remote_name_request_complete_get_status(p) || bd_addr_cmp(a, peer)) break;
            snprintf(peer_name, sizeof peer_name, "%s", hci_event_remote_name_request_complete_get_remote_name(p));
            if (audio) remember(a, peer_name);
            if (ask) publish_ask();
            publish_link();
            break;
        case HCI_EVENT_USER_CONFIRMATION_REQUEST:
            hci_event_user_confirmation_request_get_bd_addr(p, asking);
            ask = true; ask_code = hci_event_user_confirmation_request_get_numeric_value(p);
            if (!window) { printf("pairing refused: not in pairing mode\n"); answer(false); break; }
            window_for(60);
            publish_ask();
            break;
        case HCI_EVENT_USER_PASSKEY_REQUEST: gap_ssp_passkey_negative(peer); break;
        case HCI_EVENT_PIN_CODE_REQUEST: hci_event_pin_code_request_get_bd_addr(p, a); gap_pin_code_negative(a); break;
        case HCI_EVENT_SIMPLE_PAIRING_COMPLETE: {
            uint8_t st = hci_event_simple_pairing_complete_get_status(p);
            printf("pairing: status 0x%02x\n", st);
            ask = false; publish_ask();
            ctl_send("{\"t\":\"paired\",\"ok\":%s}", st ? "false" : "true");
            if (!st) { stay_down = false; window_for(15); }             // closes once audio connects
            break;
        }
        case HCI_EVENT_DISCONNECTION_COMPLETE: {
            uint8_t why = hci_event_disconnection_complete_get_reason(p);
            if (hci_event_disconnection_complete_get_connection_handle(p) == caller) { printf("caller left: reason 0x%02x\n", why); caller_gone(); break; }
            if (hci_event_disconnection_complete_get_connection_handle(p) != acl) break;
            printf("disconnected: reason 0x%02x\n", why);
            acl = HCI_CON_HANDLE_INVALID; audio = dialing = false; rssi = 0; *peer_name = 0;
            if (caller != HCI_CON_HANDLE_INVALID) {        // the line is free: the caller is simply next
                acl = caller; bd_addr_copy(peer, caller_addr); caller_gone();
                if (ask) { ask = false; publish_ask(); }
                publish_link(); publish_devices();
                break;
            }
            if (ask) { ask = false; publish_ask(); }
            reachable(); publish_link(); publish_devices();
            // Out of range: keep trying for a while. Ended by the other side: leave it alone.
            if (why == ERROR_CODE_CONNECTION_TIMEOUT || why == 0x22) { tries = 0; retry_later(); }
            else if (have_wanted && !stay_down && bd_addr_cmp(wanted, peer)) retry_in(300);     // switching device
            break;
        }
        case GAP_EVENT_RSSI_MEASUREMENT: rssi = (int8_t)gap_event_rssi_measurement_get_rssi(p); break;
        default: break;
    }
}

void pair_audio_up(const uint8_t a[6], uint16_t cid) {
    a2dp = cid; audio = true; dialing = false; tries = 0; stay_down = false;
    btstack_run_loop_remove_timer(&retry_timer);
    bd_addr_copy(peer, a); bd_addr_copy(wanted, a); have_wanted = true;
    if (window) set_window(false);
    remember(a, peer_name); reachable(); publish_link();
    if (!*peer_name) gap_remote_name_request(peer, 1, 0);
}
void pair_audio_failed(uint8_t status) {
    printf("A2DP failed: 0x%02x\n", status);
    dialing = false; publish_link();
    if (acl == HCI_CON_HANDLE_INVALID) retry_later();
}
void pair_audio_down(void) { if (audio) { audio = false; reachable(); publish_link(); publish_devices(); } }
const uint8_t *pair_peer(void) { return peer; }
void pair_poll_signal(void) { if (audio) gap_read_rssi(acl); }
int  pair_signal(void) { return rssi; }

bool pair_command(const char *cmd, const char *arg) {
    bd_addr_t a;
    if (!strcmp(cmd, "pair")) {
        if (atoi(arg)) { stay_down = true; hang_up(); set_window(true); window_for(WINDOW_S); stay_down = false; }
        else if (window) on_window_end(NULL);
    } else if (!strcmp(cmd, "accept")) answer(true);
    else if (!strcmp(cmd, "reject")) answer(false);
    else if (!strcmp(cmd, "disconnect")) { stay_down = true; hang_up(); }
    else if (!strcmp(cmd, "connect")) {
        if (!sscanf_bd_addr(arg, a)) return true;
        if (audio && !bd_addr_cmp(a, peer)) return true;
        bd_addr_copy(wanted, a); have_wanted = true; stay_down = false; tries = 0;
        if (window) set_window(false);
        if (acl != HCI_CON_HANDLE_INVALID) hang_up(); else retry_in(10);
    } else if (!strcmp(cmd, "forget")) {
        int i; if (!sscanf_bd_addr(arg, a) || (i = find(a)) < 0) return true;
        if (have_wanted && !bd_addr_cmp(a, wanted)) { have_wanted = false; btstack_run_loop_remove_timer(&retry_timer); }
        if (acl != HCI_CON_HANDLE_INVALID && !bd_addr_cmp(a, peer)) hang_up();
        gap_drop_link_key_for_bd_addr(a);
        memmove(dev + i, dev + i + 1, (size_t)(--ndev - i) * sizeof *dev);
        save(); publish_devices(); reachable();
    } else return false;
    return true;
}
