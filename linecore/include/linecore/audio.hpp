#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
namespace lc::audio {
class Output {
public:
    virtual ~Output() = default;
    // Return false when the transport has failed. Buffer ownership stays with the caller.
    virtual bool write(const int16_t* stereo, unsigned frames) = 0;
};
class NullOutput final : public Output {
public:
    bool write(const int16_t*, unsigned) override { return true; }
};

enum class Wave { Sine, Pulse, Triangle, Saw, Noise };
enum class Bus { Effects, Music };
struct VoiceSpec {
    Wave wave=Wave::Pulse;float frequency=440,endFrequency=440,duration=0.15f;
    float attack=0.002f,decay=0.04f,sustain=0.6f,release=0.04f;
    float volume=0.25f,pan=0,pulseWidth=0.5f,vibratoHz=0,vibratoDepth=0,cutoff=0;
    uint8_t priority=1; Bus bus=Bus::Effects;
};
enum class Effect { Impact, Damage, Portal, Treasure, Victory, Laser, Beat };
class Synth {
public:
    static constexpr unsigned MaxVoices=8;
    explicit Synth(unsigned sampleRate=44100);
    bool play(const VoiceSpec& spec);
    void play(Effect effect);
    void render(int16_t* stereo,unsigned frames);
    void stop();
    void gain(float value);
    void busGain(Bus bus, float value);
    unsigned active()const;
    unsigned sampleRate()const{return rate_;}
private:
    struct Voice { VoiceSpec s{};bool active=false;float phase=0,filter=0,lfo=0;uint32_t age=0,gate=0,tail=0,noise=1; float lastL=0,lastR=0,tailL=0,tailR=0; unsigned fade=0; };
    unsigned rate_;float gain_=0.8f, musicGain_=1, effectsGain_=1;uint32_t rng_=0x12345678;
    std::array<Voice,MaxVoices> voices_{};std::array<float,1025> sine_{};
    float sinTable(float phase)const;float envelope(const Voice& v,uint32_t age)const;
    float sample(Voice& v);
};
// Notes are static caller-owned data. Sequencer runs on the audio owner thread.
struct Note { float frequency=0,beats=1; };
class Sequencer {
public:
    static constexpr unsigned MaxTracks=4;
    explicit Sequencer(Synth& synth):synth_(synth){}
    bool track(unsigned index,const Note* notes,unsigned count,VoiceSpec instrument,bool loop=true);
    void tempo(float bpm);
    void enable(unsigned index,bool enabled);
    void restart();
    void render(int16_t* stereo,unsigned frames);
private:
    struct Track { const Note* notes=nullptr;unsigned count=0,index=0;double remaining=0;VoiceSpec instrument{};bool loop=true,enabled=true,finished=false; };
    Synth& synth_;std::array<Track,MaxTracks> tracks_{};float bpm_=120;
};
} // namespace lc::audio
