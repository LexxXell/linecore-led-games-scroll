#include "linecore/audio.hpp"
#include <array>
#include <fstream>
#include <iostream>
using namespace lc::audio;
static void u16(std::ostream& f,uint16_t v){f.put(static_cast<char>(v));f.put(static_cast<char>(v>>8));}
static void u32(std::ostream& f,uint32_t v){u16(f,static_cast<uint16_t>(v));u16(f,static_cast<uint16_t>(v>>16));}
int main(int argc,char** argv){
    const char* path=argc>1?argv[1]:"linecore_preview.wav";
    std::ofstream out(path,std::ios::binary);if(!out)return 1;
    constexpr unsigned rate=44100, seconds=9, total=rate*seconds;
    out.write("RIFF",4);u32(out,36+total*4);out.write("WAVEfmt ",8);u32(out,16);u16(out,1);u16(out,2);u32(out,rate);u32(out,rate*4);u16(out,4);u16(out,16);out.write("data",4);u32(out,total*4);
    Synth synth(rate);Sequencer seq(synth);seq.tempo(132);
    const Note bass[]={{110,.5f},{110,.5f},{0,.5f},{110,.5f},{82.407,.5f},{82.407,.5f},{98,.5f},{0,.5f}};
    const Note melody[]={{440,.25f},{523.251,.25f},{659.255,.5f},{587.33,.25f},{523.251,.25f},{440,.5f},{392,.5f},{493.883,.25f},{587.33,.25f},{659.255,.5f},{0,.5f}};
    VoiceSpec a;a.wave=Wave::Triangle;a.volume=.32f;a.cutoff=1800;a.attack=.003f;a.decay=.1f;a.sustain=.7f;
    VoiceSpec b;b.wave=Wave::Pulse;b.volume=.17f;b.pulseWidth=.28f;b.pan=.2f;b.vibratoHz=5;b.vibratoDepth=3;b.release=.055f;b.cutoff=5500;
    seq.track(0,bass,sizeof(bass)/sizeof(*bass),a);seq.track(1,melody,sizeof(melody)/sizeof(*melody),b);
    constexpr unsigned block=128;std::array<int16_t,block*2> pcm{};
    const unsigned impactAt=rate*2,portalAt=rate*4,damageAt=rate*6,victoryAt=rate*8;
    for(unsigned i=0;i<total;){unsigned n=std::min(block,total-i);
        if(i==impactAt)synth.play(Effect::Impact);if(i==portalAt)synth.play(Effect::Portal);if(i==damageAt)synth.play(Effect::Damage);if(i==victoryAt){seq.enable(0,false);seq.enable(1,false);synth.play(Effect::Victory);}
        for(unsigned at:{impactAt,portalAt,damageAt,victoryAt})if(at>i&&at<i+n)n=at-i;
        seq.render(pcm.data(),n);for(unsigned j=0;j<n*2;++j)u16(out,static_cast<uint16_t>(pcm[j]));i+=n;
    }
    std::cout<<"Wrote "<<path<<'\n';return out?0:1;
}
