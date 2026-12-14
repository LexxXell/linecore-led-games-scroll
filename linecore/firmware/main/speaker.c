#include "sdkconfig.h"
#include "speaker.h"

#ifdef CONFIG_LINECORE_A2DP
#include "btstack.h"
#include "esp_log.h"
#include <inttypes.h>
#include <string.h>

static const char* const tag = "linecore_speaker";
static const btstack_sbc_encoder_t* encoder;
static btstack_sbc_encoder_bluedroid_t sbc;
static btstack_timer_source_t timer;
static uint8_t seid;
static uint16_t cid;
static bool streaming, requested;
static uint32_t rate, epoch_ms, sent_frames;
static uint32_t packets, send_errors, signal_blocks, last_report_ms;
static bd_addr_t sink;
static uint8_t record[160], configuration[4];
// Scratch storage belongs exclusively to the BTstack run loop.
static uint8_t payload[640];
static int16_t pcm[LINECORE_PCM_FRAMES * 2];
static uint8_t capabilities[] = {
    ((AVDTP_SBC_44100 | AVDTP_SBC_48000) << 4) |
        AVDTP_SBC_JOINT_STEREO | AVDTP_SBC_STEREO,
    (AVDTP_SBC_BLOCK_LENGTH_16 << 4) | (AVDTP_SBC_SUBBANDS_8 << 2) |
        AVDTP_SBC_ALLOCATION_METHOD_LOUDNESS,
    2, 45
};

static uint32_t due_frames(void) {
    uint32_t elapsed = btstack_run_loop_get_time_ms() - epoch_ms;
    return (uint32_t)((uint64_t)elapsed * rate / 1000) - sent_frames;
}

static void pump(btstack_timer_source_t* source) {
    if (!streaming) return;
    const uint32_t now = btstack_run_loop_get_time_ms();
    if (now - last_report_ms >= 5000) {
        ESP_LOGI(tag, "RTP packets=%" PRIu32 " errors=%" PRIu32
                 " non_silent_blocks=%" PRIu32, packets, send_errors, signal_blocks);
        last_report_ms = now;
    }
    if (!requested && due_frames() >= LINECORE_PCM_FRAMES) {
        requested = true;
        a2dp_source_stream_endpoint_request_can_send_now(cid, seid);
    }
    if (!streaming) return;
    btstack_run_loop_set_timer(source, 5);
    btstack_run_loop_add_timer(source);
}

static void stop(void) {
    streaming = false;
    requested = false;
    btstack_run_loop_remove_timer(&timer);
    linecore_pcm_rate(0);
}

static void send_pcm(void) {
    if (!streaming) return;
    requested = false;
    payload[0] = 0;
    const int frame_size = encoder->sbc_buffer_length(&sbc);
    const int mtu = a2dp_max_media_payload_size(cid, seid);
    if (frame_size <= 0 || mtu <= frame_size) return;
    uint32_t due = due_frames() / LINECORE_PCM_FRAMES;
    if (due > 8) {
        sent_frames += (due - 8) * LINECORE_PCM_FRAMES;
        due = 8;
    }
    unsigned bytes = 1;
    while (due-- && payload[0] < 4 && bytes + frame_size <= sizeof(payload) &&
           bytes + frame_size <= (unsigned)mtu) {
        linecore_pcm_read(pcm);
        for (unsigned i = 0; i < LINECORE_PCM_FRAMES * 2; ++i) {
            if (pcm[i] != 0) {
                ++signal_blocks;
                break;
            }
        }
        encoder->encode_signed_16(&sbc, pcm, payload + bytes);
        ++payload[0];
        bytes += frame_size;
    }
    if (payload[0]) {
        const uint8_t status = a2dp_source_stream_send_media_payload_rtp(
            cid, seid, 0, sent_frames, payload, bytes);
        if (status == ERROR_CODE_SUCCESS) ++packets;
        else ++send_errors;
        sent_frames += payload[0] * LINECORE_PCM_FRAMES;
    }
}

static void events(uint8_t type, uint16_t channel, uint8_t* event, uint16_t size) {
    (void)channel;
    if (type != HCI_EVENT_PACKET || size < 3 || hci_event_packet_get_type(event) != HCI_EVENT_A2DP_META)
        return;

    switch (hci_event_a2dp_meta_get_subevent_code(event)) {
    case A2DP_SUBEVENT_SIGNALING_MEDIA_CODEC_SBC_CONFIGURATION: {
        const uint8_t mode = a2dp_subevent_signaling_media_codec_sbc_configuration_get_channel_mode(event);
        rate = a2dp_subevent_signaling_media_codec_sbc_configuration_get_sampling_frequency(event);
        if ((mode != AVDTP_CHANNEL_MODE_JOINT_STEREO && mode != AVDTP_CHANNEL_MODE_STEREO) ||
            (rate != 44100 && rate != 48000)) {
            rate = 0;
            break;
        }
        encoder = btstack_sbc_encoder_bluedroid_init_instance(&sbc);
        const uint8_t configured = encoder->configure(&sbc, SBC_MODE_STANDARD, 16, 8, SBC_ALLOCATION_METHOD_LOUDNESS,
            rate, a2dp_subevent_signaling_media_codec_sbc_configuration_get_max_bitpool_value(event),
            mode == AVDTP_CHANNEL_MODE_JOINT_STEREO ? SBC_CHANNEL_MODE_JOINT_STEREO : SBC_CHANNEL_MODE_STEREO);
        if (configured != ERROR_CODE_SUCCESS ||
            encoder->num_audio_frames(&sbc) != LINECORE_PCM_FRAMES) {
            rate = 0;
            break;
        }
        // Bluedroid sets the encoded frame size only after packing its first frame.
        memset(pcm, 0, sizeof(pcm));
        if (encoder->encode_signed_16(&sbc, pcm, payload) != ERROR_CODE_SUCCESS ||
            !encoder->sbc_buffer_length(&sbc))
            rate = 0;
        break;
    }
    case A2DP_SUBEVENT_STREAM_ESTABLISHED: {
        const uint8_t status = a2dp_subevent_stream_established_get_status(event);
        if (status != ERROR_CODE_SUCCESS) {
            ESP_LOGW(tag, "Stream setup failed (%u)", status);
            stop();
            cid = 0;
            break;
        }
        cid = a2dp_subevent_stream_established_get_a2dp_cid(event);
        if (rate) a2dp_source_start_stream(cid, seid);
        else a2dp_source_disconnect(cid);
        break;
    }
    case A2DP_SUBEVENT_STREAM_STARTED:
        if (a2dp_subevent_stream_started_get_a2dp_cid(event) != cid || !rate) break;
        stop();
        streaming = true;
        epoch_ms = btstack_run_loop_get_time_ms();
        sent_frames = packets = send_errors = signal_blocks = 0;
        last_report_ms = epoch_ms;
        linecore_pcm_rate(rate);
        pump(&timer);
        ESP_LOGI(tag, "SBC stream started at %" PRIu32 " Hz", rate);
        break;
    case A2DP_SUBEVENT_STREAMING_CAN_SEND_MEDIA_PACKET_NOW:
        if (a2dp_subevent_streaming_can_send_media_packet_now_get_a2dp_cid(event) == cid)
            send_pcm();
        break;
    case A2DP_SUBEVENT_STREAM_SUSPENDED:
    case A2DP_SUBEVENT_STREAM_RELEASED:
        stop();
        break;
    case A2DP_SUBEVENT_SIGNALING_CONNECTION_RELEASED:
        if (a2dp_subevent_signaling_connection_released_get_a2dp_cid(event) == cid) {
            stop();
            cid = 0;
        }
        break;
    default:
        break;
    }
}

void linecore_speaker_init(void) {
    if (!linecore_pcm_available()) return;
    if (!sscanf_bd_addr(CONFIG_LINECORE_SPEAKER, sink)) {
        ESP_LOGW(tag, "A2DP address missing or invalid");
        return;
    }
    a2dp_source_init();
    a2dp_source_register_packet_handler(events);
    avdtp_stream_endpoint_t* endpoint = a2dp_source_create_stream_endpoint(
        AVDTP_AUDIO, AVDTP_CODEC_SBC, capabilities, sizeof(capabilities),
        configuration, sizeof(configuration));
    if (!endpoint) return;
    seid = avdtp_local_seid(endpoint);
    avdtp_set_preferred_sampling_frequency(endpoint, 48000);
    a2dp_source_create_sdp_record(record, sdp_create_service_record_handle(),
        AVDTP_SOURCE_FEATURE_MASK_PLAYER, "LineCore", NULL);
    sdp_register_service(record);
    btstack_run_loop_set_timer_handler(&timer, pump);
}

bool linecore_speaker_toggle(void) {
    if (!seid) return false;
    if (cid) {
        stop();
        a2dp_source_disconnect(cid);
    } else {
        uint8_t status = a2dp_source_establish_stream(sink, &cid);
        if (status != ERROR_CODE_SUCCESS) {
            cid = 0;
            ESP_LOGW(tag, "Could not start A2DP connection (%u)", status);
        }
    }
    return true;
}
#else
void linecore_speaker_init(void) {}
bool linecore_speaker_toggle(void) { return false; }
#endif
