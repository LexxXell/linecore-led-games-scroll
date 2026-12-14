#include "speaker.h"
#include "sdkconfig.h"

#ifdef CONFIG_LINECORE_A2DP
#include "../../games/soundtrack.hpp"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cinttypes>
#include <optional>
#include <new>

namespace {
constexpr unsigned Depth = 6;
struct Block {
    uint32_t session;
    std::array<int16_t, LINECORE_PCM_FRAMES * 2> pcm;
};
using lc::audio::Effect;
struct Command { uint32_t session; Effect effect; };
QueueHandle_t blocks, effects;
TaskHandle_t owner;
std::atomic<uint32_t> stream{0}, underruns{0}, lostEffects{0}, maxUs{0};
std::optional<lc::audio::Synth>* synth;
std::optional<lc::audio::Sequencer> sequence;
std::atomic<bool> music{false};


void renderAudio(void*) {
    static Block block{};
    uint32_t previous = 0;
#ifdef CONFIG_LINECORE_AUDIO_PROBE
    unsigned probeIndex = 0, producedFrames = 0;
#endif
    for (;;) {
        const auto state = stream.load();
        const auto rate = state & 0xffffu;
        if (previous != state) {
            sequence.reset();
            synth->reset();
            if (rate) {
                synth->emplace(rate);
                sequence.emplace(**synth);
                lc::startSoundtrack(*sequence);
            }
#ifdef CONFIG_LINECORE_AUDIO_PROBE
            probeIndex = producedFrames = 0;
#endif
            previous = state;
        }
        if (!rate || uxQueueSpacesAvailable(blocks) == 0) {
            vTaskDelay(pdMS_TO_TICKS(1));
            continue;
        }
        const auto start = esp_timer_get_time();
        Command command{};
        for (unsigned i = 0; i < 16 && xQueueReceive(effects, &command, 0); ++i)
            if (command.session == state) (*synth)->play(command.effect);
#ifdef CONFIG_LINECORE_AUDIO_PROBE
        if (probeIndex < 3 && producedFrames >= rate * (3 + 4 * probeIndex) / 4) {
            lc::audio::VoiceSpec tone{};
            tone.wave = lc::audio::Wave::Sine;
            tone.frequency = tone.endFrequency = 440.f + 110.f * probeIndex++;
            tone.attack = .02f;
            tone.duration = .35f;
            tone.volume = .18f;
            (*synth)->play(tone);
        }
        producedFrames += LINECORE_PCM_FRAMES;
#endif
        block.session = state;
        lc::soundtrackEnabled(*sequence, music.load());
        sequence->render(block.pcm.data(), LINECORE_PCM_FRAMES);
        xQueueSend(blocks, &block, 0);
        const auto elapsed = static_cast<uint32_t>(esp_timer_get_time() - start);
        maxUs.store(std::max(elapsed, maxUs.load()));
    }
}
} // namespace

extern "C" bool linecore_pcm_available() { return owner != nullptr; }
extern "C" void linecore_pcm_init() {
    blocks = xQueueCreate(Depth, sizeof(Block));
    effects = xQueueCreate(16, sizeof(Command));
    synth = new (std::nothrow) std::optional<lc::audio::Synth>;
    if (blocks && effects && synth &&
        xTaskCreatePinnedToCore(renderAudio, "PCM", 4096, nullptr, 3, &owner, 1) == pdPASS)
        return;
    if (blocks) vQueueDelete(blocks);
    if (effects) vQueueDelete(effects);
    delete synth;
    ESP_LOGW("linecore_pcm", "PCM allocation failed. Audio disabled.");
}
extern "C" void linecore_pcm_rate(unsigned rate) {
    stream.store(((stream.load() + 0x10000u) & 0xffff0000u) | rate);
}
extern "C" bool linecore_pcm_read(int16_t* stereo) {
    Block block;
    const auto state = stream.load();
    for (unsigned i = 0; owner && i < Depth && xQueueReceive(blocks, &block, 0); ++i) {
        if (block.session != state) continue;
        std::copy(block.pcm.begin(), block.pcm.end(), stereo);
        return true;
    }
    std::fill_n(stereo, LINECORE_PCM_FRAMES * 2, 0);
    ++underruns;
    return false;
}
extern "C" void linecore_pcm_effect(uint8_t effect) {
    const auto state = stream.load();
    if (!owner || !(state & 0xffffu)) return;
    const Command request{state, static_cast<Effect>(effect)};
    if (!xQueueSend(effects, &request, 0)) ++lostEffects;
}
extern "C" void linecore_pcm_music(bool enabled) { music.store(enabled); }
extern "C" void linecore_pcm_report() {
    ESP_LOGI("linecore_pcm", "pcm_block_max_us=%" PRIu32 " underruns=%" PRIu32
        " effect_overflow=%" PRIu32 " audio_stack=%u", maxUs.load(),
        underruns.load(), lostEffects.load(), unsigned(owner ? uxTaskGetStackHighWaterMark(owner) : 0));
}
#else
extern "C" bool linecore_pcm_available() { return false; }
extern "C" void linecore_pcm_init() {}
extern "C" void linecore_pcm_rate(unsigned) {}
extern "C" bool linecore_pcm_read(int16_t*) { return false; }
extern "C" void linecore_pcm_effect(uint8_t) {}
extern "C" void linecore_pcm_report() {}
extern "C" void linecore_pcm_music(bool) {}
#endif
