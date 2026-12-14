#pragma once
#include "linecore/audio.hpp"

namespace lc {
inline void startSoundtrack(audio::Sequencer& sequence) {
    constexpr static audio::Note bass[] = {
        {110, .5f}, {0, .25f}, {110, .25f}, {164.81f, .5f}, {0, .5f},
        {130.81f, .5f}, {130.81f, .5f}, {98, .5f}, {0, .5f},
    };
    constexpr static audio::Note lead[] = {
        {440, .5f}, {0, .5f}, {523.25f, .25f}, {659.25f, .25f},
        {587.33f, .25f}, {523.25f, .25f}, {392, .5f}, {440, .5f},
        {349.23f, .5f}, {0, .5f},
    };
    audio::VoiceSpec instrument{};
    instrument.wave = audio::Wave::Triangle;
    instrument.volume = .18f;
    instrument.priority = 0;
    instrument.pan = -.2f;
    sequence.track(0, bass, sizeof(bass) / sizeof(*bass), instrument);
    instrument.wave = audio::Wave::Pulse;
    instrument.pulseWidth = .32f;
    instrument.volume = .09f;
    instrument.pan = .25f;
    sequence.track(1, lead, sizeof(lead) / sizeof(*lead), instrument);
    sequence.tempo(120);
}

inline void soundtrackEnabled(audio::Sequencer& sequence, bool enabled) {
    sequence.enable(0, enabled);
    sequence.enable(1, enabled);
}
} // namespace lc
