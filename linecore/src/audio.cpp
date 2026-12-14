#include "linecore/audio.hpp"
#include <cmath>
#include <algorithm>
namespace lc::audio {
namespace {
constexpr float Pi=3.14159265358979323846f;
float clip(float x,float l,float h){return std::max(l,std::min(h,x));}
float blep(float t,float dt){if(dt<=0)return 0;if(t<dt){t/=dt;return t+t-t*t-1;}if(t>1-dt){t=(t-1)/dt;return t*t+t+t+1;}return 0;}
float wrap(float t){return t-std::floor(t);}
bool finite(float x){return std::isfinite(x);}
}
Synth::Synth(unsigned sr):rate_(sr>=8000&&sr<=96000?sr:44100){for(unsigned i=0;i<sine_.size();++i)sine_[i]=std::sin(2*Pi*i/1024);}
float Synth::sinTable(float phase)const{float p=wrap(phase)*1024;unsigned i=static_cast<unsigned>(p);if(i>=1024)return sine_[1024];return sine_[i]+(sine_[i+1]-sine_[i])*(p-i);}
void Synth::gain(float v){if(finite(v))gain_=clip(v,0,1);}
void Synth::busGain(Bus bus, float value) {
    if (finite(value)) (bus == Bus::Music ? musicGain_ : effectsGain_) = clip(value, 0, 1);
}
unsigned Synth::active()const{unsigned n=0;for(const auto& v:voices_)n+=v.active;return n;}
void Synth::stop(){for(auto& v:voices_)v={};}
bool Synth::play(const VoiceSpec& s){
    const float vals[]={s.frequency,s.endFrequency,s.duration,s.attack,s.decay,s.sustain,s.release,s.volume,s.pan,s.pulseWidth,s.vibratoHz,s.vibratoDepth,s.cutoff};for(float x:vals)if(!finite(x))return false;
    if(s.frequency<0||s.endFrequency<0||s.duration<=0||s.duration>120||s.attack<0||s.attack>120||s.decay<0||s.decay>120||s.release<0||s.release>10||s.sustain<0||s.sustain>1||s.volume<0||s.volume>1||s.pulseWidth<=0||s.pulseWidth>=1||s.vibratoHz<0||s.vibratoHz>100||s.cutoff<0)return false;
    Voice* target=nullptr;for(auto& v:voices_)if(!v.active){target=&v;break;}
    // Do not steal a more important voice; prefer a quiet voice of equal priority.
    if(!target){for(auto& v:voices_)if(v.s.priority<=s.priority&&(!target||v.s.priority<target->s.priority||(v.s.priority==target->s.priority&&envelope(v,v.age)*v.s.volume<envelope(*target,target->age)*target->s.volume)))target=&v;}
    if(!target)return false;
    const bool fade = target->active || target->fade;
    const auto left = fade ? target->lastL : 0;
    const auto right = fade ? target->lastR : 0;
    rng_^=rng_<<13;rng_^=rng_>>17;rng_^=rng_<<5;
    *target={};
    target->tailL = left;
    target->tailR = right;
    target->fade = fade ? std::max(1u, rate_ / 500) : 0;
    target->s=s;target->active=true;target->gate=std::max<uint32_t>(1,static_cast<uint32_t>(s.duration*rate_));target->tail=std::max<uint32_t>(1,static_cast<uint32_t>(s.release*rate_));target->noise=rng_?rng_:1;return true;
}
float Synth::envelope(const Voice& v,uint32_t age)const{
    const float a=std::max(1.0f,v.s.attack*rate_),d=std::max(1.0f,v.s.decay*rate_);
    auto held=[&](float t){if(t<a)return t/a;if(t<a+d)return 1+(v.s.sustain-1)*(t-a)/d;return v.s.sustain;};
    if(age<v.gate)return held(static_cast<float>(age));
    return held(static_cast<float>(v.gate))*clip(1-static_cast<float>(age-v.gate)/v.tail,0,1);
}
float Synth::sample(Voice& v){
    float progress=clip(static_cast<float>(v.age)/v.gate,0,1),hz=v.s.frequency+(v.s.endFrequency-v.s.frequency)*progress;
    hz+=v.s.vibratoDepth*sinTable(v.lfo);const float dt=clip(hz/rate_,0,0.45f);float p=v.phase,x=0;
    switch(v.s.wave){case Wave::Sine:x=sinTable(p);break;
    case Wave::Pulse:x=(p<v.s.pulseWidth?1.0f:-1.0f)+blep(p,dt)-blep(wrap(p-v.s.pulseWidth),dt);break;
    case Wave::Triangle:x=1-4*std::fabs(p-0.5f);break;
    case Wave::Saw:x=2*p-1-blep(p,dt);break;
    case Wave::Noise:v.noise^=v.noise<<13;v.noise^=v.noise>>17;v.noise^=v.noise<<5;x=static_cast<float>(v.noise>>8)/8388608.0f-1;break;}
    v.phase=wrap(p+dt);v.lfo=wrap(v.lfo+v.s.vibratoHz/rate_);
    if(v.s.cutoff>0){const float k=clip(2*Pi*v.s.cutoff/rate_,0,1);v.filter+=k*(x-v.filter);x=v.filter;}
    x*=envelope(v,v.age)*v.s.volume;if(++v.age>=v.gate+v.tail)v.active=false;return x;
}
void Synth::render(int16_t* stereo, unsigned frames) {
    if (!stereo) return;
    const auto fadeFrames = std::max(1u, rate_ / 500);
    for (unsigned i = 0; i < frames; ++i) {
        float left = 0, right = 0;
        for (auto& voice : voices_) {
            if (!voice.active && !voice.fade) continue;
            const float bus = voice.s.bus == Bus::Music ? musicGain_ : effectsGain_;
            const float x = voice.active ? sample(voice) * bus : 0;
            const float pan = clip(voice.s.pan, -1, 1);
            const float tail = static_cast<float>(voice.fade) / fadeFrames;
            if (voice.fade) --voice.fade;
            voice.lastL = x * (1 - std::max(0.0f, pan)) + tail * voice.tailL;
            voice.lastR = x * (1 + std::min(0.0f, pan)) + tail * voice.tailR;
            left += voice.lastL;
            right += voice.lastR;
        }
        auto pcm = [&](float x) {
            x *= gain_;
            return static_cast<int16_t>(std::lround(x / (1 + std::fabs(x)) * 32767));
        };
        stereo[i * 2] = pcm(left);
        stereo[i * 2 + 1] = pcm(right);
    }
}
void Synth::play(Effect e){
    VoiceSpec a,b,c;a.priority=b.priority=c.priority=3;
    switch(e){
    case Effect::Impact:a.wave=Wave::Pulse;a.frequency=650;a.endFrequency=270;a.duration=.065f;a.volume=.35f;b.wave=Wave::Sine;b.frequency=115;b.endFrequency=48;b.duration=.09f;b.volume=.45f;c.wave=Wave::Noise;c.duration=.025f;c.volume=.22f;c.cutoff=4000;play(a);play(b);play(c);break;
    case Effect::Damage:a.wave=Wave::Saw;a.frequency=220;a.endFrequency=53;a.duration=.2f;a.volume=.35f;b.wave=Wave::Noise;b.duration=.13f;b.volume=.3f;b.cutoff=2200;play(a);play(b);break;
    case Effect::Portal:a.wave=Wave::Triangle;a.frequency=110;a.endFrequency=1100;a.duration=.3f;a.vibratoHz=13;a.vibratoDepth=35;b=a;b.wave=Wave::Pulse;b.frequency=220;b.endFrequency=1650;b.pan=.6f;b.volume=.18f;a.pan=-.6f;play(a);play(b);break;
    case Effect::Victory:a.wave=Wave::Triangle;a.frequency=392;a.endFrequency=784;a.duration=.32f;a.pan=-.3f;
        b=a;b.wave=Wave::Pulse;b.frequency=523.25f;b.endFrequency=1046.5f;b.pan=.4f;b.volume=.15f;
        c.wave=Wave::Sine;c.frequency=131;c.endFrequency=65.5f;c.duration=.21f;
        play(a);play(b);play(c);break;
    case Effect::Treasure:a.wave=Wave::Pulse;a.frequency=a.endFrequency=261.626f;a.duration=.35f;a.volume=.22f;b=a;b.frequency=b.endFrequency=329.628f;b.pan=-.4f;c=a;c.wave=Wave::Triangle;c.frequency=c.endFrequency=391.995f;c.pan=.4f;play(a);play(b);play(c);break;
    case Effect::Beat:a.wave=Wave::Sine;a.frequency=880;a.endFrequency=660;a.duration=.045f;
        a.volume=.22f;a.bus=Bus::Music;play(a);break;
    case Effect::Laser:a.wave=Wave::Saw;a.frequency=1700;a.endFrequency=120;a.duration=.12f;a.volume=.26f;play(a);break;
    }
}
bool Sequencer::track(unsigned i,const Note* n,unsigned count,VoiceSpec instrument,bool loop){if(i>=MaxTracks||!n||!count||count>4096)return false;for(unsigned j=0;j<count;++j)if(!finite(n[j].frequency)||n[j].frequency<0||!finite(n[j].beats)||n[j].beats<=0||n[j].beats>32)return false;tracks_[i]={n,count,0,0,instrument,loop,true,false};return true;}
void Sequencer::tempo(float bpm){if(finite(bpm)&&bpm>=20&&bpm<=400)bpm_=bpm;}
void Sequencer::enable(unsigned i,bool on){if(i<MaxTracks)tracks_[i].enabled=on;}
void Sequencer::restart(){for(auto& t:tracks_){t.index=0;t.remaining=0;t.finished=false;}}
void Sequencer::render(int16_t* stereo,unsigned frames){if(!stereo)return;unsigned written=0;while(written<frames){unsigned block=frames-written;for(auto& t:tracks_){if(!t.notes||t.finished)continue;if(t.remaining<=0){const auto& n=t.notes[t.index++];const double seconds=n.beats*60.0/bpm_;t.remaining+=std::max(1.0,seconds*synth_.sampleRate());if(t.enabled&&n.frequency>0){auto s=t.instrument;s.bus=Bus::Music;s.frequency=s.endFrequency=n.frequency;s.duration=static_cast<float>(seconds*.85);synth_.play(s);}if(t.index==t.count){if(t.loop)t.index=0;else{t.finished=true;continue;}}}block=std::min(block,std::max(1u,static_cast<unsigned>(std::ceil(t.remaining))));}synth_.render(stereo+written*2,block);written+=block;for(auto& t:tracks_)if(t.notes&&!t.finished)t.remaining-=block;}}
} // namespace lc::audio
