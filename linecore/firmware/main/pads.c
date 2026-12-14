#include "pads.h"
#include "speaker.h"
#include "btstack_port_esp32.h"
#include "btstack_run_loop.h"
#include "esp_timer.h"
#include "uni.h"
#include "esp_log.h"
#include <string.h>

static uni_hid_device_t* players[2];
static bool speaker_chord;
static bd_addr_t identities[2];
static uint8_t seen;

static int seat(const uni_hid_device_t* device) {
    for (int i = 0; i < 2; ++i)
        if (players[i] == device) return i;
    return -1;
}

static void init(int argc, const char** argv) {
    (void)argc;
    (void)argv;
}

static void initialized(void) {
    linecore_speaker_init();
    uni_bt_allow_incoming_connections(true);
    uni_bt_start_scanning_and_autoconnect_unsafe();
}

static uni_error_t ready(uni_hid_device_t* device) {
    bd_addr_t address;
    uni_bt_conn_get_address(&device->conn, address);
    int assigned = -1;
    for (int i = 0; i < 2; ++i) {
        if (players[i]) continue;
        if ((seen & (1u << i)) && !memcmp(identities[i], address, sizeof(address))) {
            assigned = i;
            break;
        }
        if (assigned < 0 || ((seen & (1u << assigned)) && !(seen & (1u << i)))) assigned = i;
    }
    if (assigned < 0) return UNI_ERROR_IGNORE_DEVICE;
    players[assigned] = device;
    seen |= 1u << assigned;
    memcpy(identities[assigned], address, sizeof(address));
    if (device->report_parser.set_player_leds)
        device->report_parser.set_player_leds(device, 1 << assigned);
    const bool rumble = device->report_parser.play_dual_rumble != NULL;
    if (rumble) device->report_parser.play_dual_rumble(device, 0, 100, 48, 24);
    ESP_LOGI("linecore_pads", "Player %d connected, rumble=%d", assigned + 1, rumble);
    return UNI_ERROR_SUCCESS;
}

static void connected(uni_hid_device_t* device) {
    // Bluepad32 calls this before HID setup; seat assignment happens in ready().
    (void)device;
}

static void disconnected(uni_hid_device_t* device) {
    const int player = seat(device);
    if (player < 0) return;
    players[player] = NULL;
    ESP_LOGI("linecore_pads", "Player %d disconnected", player + 1);
    if (player == 0) speaker_chord = false;
    const pad_report_t released = {.timestamp_us = esp_timer_get_time(), .player = player};
    linecore_submit_pad(&released);
}

static int clamp(int value, int lo, int hi) {
    return value < lo ? lo : value > hi ? hi : value;
}

static void report(uni_hid_device_t* device, uni_controller_t* controller) {
    const int player = seat(device);
    if (player < 0 || controller->klass != UNI_CONTROLLER_CLASS_GAMEPAD) return;
    const uni_gamepad_t* g = &controller->gamepad;
    pad_report_t out = {
        .timestamp_us = esp_timer_get_time(), .player = player,
        .x = clamp(g->axis_x, -512, 512), .y = clamp(g->axis_y, -512, 512),
        .rx = clamp(g->axis_rx, -512, 512), .ry = clamp(g->axis_ry, -512, 512),
        .lt = clamp(g->brake, 0, 1023), .rt = clamp(g->throttle, 0, 1023),
    };
    if (g->buttons & BUTTON_A) out.buttons |= PAD_A;
    if (g->buttons & BUTTON_B) out.buttons |= PAD_B;
    if (g->buttons & BUTTON_X) out.buttons |= PAD_X;
    if (g->buttons & BUTTON_Y) out.buttons |= PAD_Y;
    if (g->buttons & BUTTON_SHOULDER_L) out.buttons |= PAD_LB;
    if (g->buttons & BUTTON_SHOULDER_R) out.buttons |= PAD_RB;
    if (out.lt > 512 || (g->buttons & BUTTON_TRIGGER_L)) out.buttons |= PAD_LT;
    if (out.rt > 512 || (g->buttons & BUTTON_TRIGGER_R)) out.buttons |= PAD_RT;
    if (g->dpad & DPAD_UP) out.buttons |= PAD_UP;
    if (g->dpad & DPAD_DOWN) out.buttons |= PAD_DOWN;
    if (g->dpad & DPAD_LEFT) out.buttons |= PAD_LEFT;
    if (g->dpad & DPAD_RIGHT) out.buttons |= PAD_RIGHT;
    if (g->misc_buttons & MISC_BUTTON_START) out.buttons |= PAD_START;
    if (g->misc_buttons & MISC_BUTTON_SELECT) out.buttons |= PAD_SELECT;
    if (player == 0) {
        const bool chord = (out.buttons & (PAD_LB | PAD_RB)) == (PAD_LB | PAD_RB);
        if (chord && !speaker_chord && linecore_speaker_toggle()) out.buttons &= ~(PAD_LB | PAD_RB);
        if (chord) out.buttons &= ~(PAD_LB | PAD_RB);
        speaker_chord = chord;
    }
    linecore_submit_pad(&out);
}

static void out_of_band(uni_platform_oob_event_t event, void* data) {
    if (event != UNI_PLATFORM_OOB_GAMEPAD_SYSTEM_BUTTON || !data || seat(data) != 0) return;
    if (uni_bt_is_scanning()) uni_bt_stop_scanning_unsafe();
    else uni_bt_start_scanning_and_autoconnect_unsafe();
}

static const uni_property_t* property(uni_property_idx_t index) {
    (void)index;
    return NULL;
}

void linecore_start_bluetooth(void) {
    static struct uni_platform platform = {
        .name = "LineCore",
        .init = init,
        .on_init_complete = initialized,
        .on_device_connected = connected,
        .on_device_disconnected = disconnected,
        .on_device_ready = ready,
        .on_controller_data = report,
        .on_oob_event = out_of_band,
        .get_property = property,
    };
    btstack_init();
    uni_platform_set_custom(&platform);
    uni_init(0, NULL);
    btstack_run_loop_execute();
}
