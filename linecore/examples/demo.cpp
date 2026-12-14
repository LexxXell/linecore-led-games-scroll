#include "linecore/core.hpp"
#include "linecore/audio.hpp"
#include <iostream>
#include <array>
using namespace lc;
int main(){
    // Allocate engine storage statically on embedded targets, not on a task stack.
    static Engine engine;
    static audio::Synth synth;
    const auto hall=engine.space(100), cave=engine.space(500);
    auto player=engine.point(hall,10,White,25);
    engine.get(player)->player=0;
    engine.get(player)->maxSpeed=50;
    const auto link=engine.link(Link{hall,cave,70,200});
    const auto gravity=engine.field(hall,70,45,Force::Attract,30,Falloff::Linear);
    engine.get(gravity)->color={80,0,140,80};
    const auto portal=engine.portal(hall,70,2,Activation::Enter,link);
    engine.on(EventKind::Portal,portal,[&](Engine&,const Event&){synth.play(audio::Effect::Portal);std::cout<<"Portal activated: entering the cave\n";});
    engine.get(player)->boundary=Boundary::Bounce;
    std::array<Color,50> pixels{};
    std::array<int16_t,736> pcm{};
    for(unsigned t=0;t<480;++t){
        engine.step();synth.render(pcm.data(),367+(t%2));
        if(t%30==0){render(engine,engine.follow(player,100),pixels.data(),pixels.size(),pixels.size());std::cout<<(engine.get(player)->space==hall?"Hall ":"Cave ")<<'|';for(auto p:pixels)std::cout<<(p.r>200&&p.g>200?'@':p.b>100?'P':p.b>0?'.':' ');std::cout<<"| x="<<engine.get(player)->position<<'\n';}
    }
    std::cout<<"Engine bytes: "<<sizeof(Engine)<<"; dropped events: "<<engine.diagnostics().droppedEvents<<'\n';
    return engine.diagnostics().droppedEvents||engine.get(player)->space!=cave?1:0;
}
