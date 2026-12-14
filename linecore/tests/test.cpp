#include "linecore/core.hpp"
#include "linecore/board.hpp"
#include "linecore/audio.hpp"
#include "linecore/runtime.hpp"
#include <iostream>
#include <cstdlib>
#include <vector>
#include <cmath>
using namespace lc;
static unsigned checks=0;
#define CHECK(x) do { ++checks; if(!(x)) { std::cerr << __FILE__ << ':' << __LINE__ << " FAILED: " << #x << '\n'; std::exit(1); } } while(false)
static bool near(float a,float b,float tolerance=.001f){return std::fabs(a-b)<tolerance;}
void handles(){Engine e;auto s=e.space(100);CHECK(s);auto a=e.point(s,10);CHECK(a);CHECK(e.destroy(a));auto b=e.point(s,20);CHECK(b.index==a.index&&b!=a);CHECK(!e.get(a));CHECK(!e.point(s,-1));for(unsigned i=1;i<MaxEntities;++i)CHECK(e.point(s,1));CHECK(!e.point(s,1));CHECK(e.diagnostics().resourceFailures==1);e.reset();CHECK(!e.get(b));CHECK(!e.get(s));}
void movement(){Engine e(10);auto s=e.space(100);auto a=e.point(s,50,White,20);e.step();CHECK(near(e.get(a)->position,52));e.get(a)->acceleration=10;e.step();CHECK(near(e.get(a)->velocity,21));CHECK(near(e.get(a)->position,54.1f));e.get(s)->policy=SpacePolicy::Paused;e.step();CHECK(near(e.get(a)->position,54.1f));}
void boundaries(){Engine e(10);auto s=e.space(10);auto a=e.point(s,9,White,30);e.get(a)->boundary=Boundary::Bounce;unsigned hits=0;e.on(EventKind::Boundary,a,[&](Engine&,const Event& ev){CHECK(ev.side==1);CHECK(near(ev.fraction,1.0f/3));++hits;});e.step();CHECK(hits==1);CHECK(near(e.get(a)->position,8));CHECK(near(e.get(a)->velocity,-30));e.reset();s=e.space(10);a=e.point(s,9,White,30);e.get(a)->boundary=Boundary::Wrap;e.step();CHECK(near(e.get(a)->position,2));e.get(a)->boundary=Boundary::Destroy;e.get(a)->velocity=-30;e.step();CHECK(!e.get(a));}
void swept(){Engine e(10);auto s=e.space(100);auto a=e.point(s,0,White,1000);auto z=e.zone(Zone{s,50,0.5f});unsigned entered=0,exited=0;e.on(EventKind::Enter,z,[&](Engine&,const Event& ev){CHECK(ev.entity==a);CHECK(near(ev.fraction,.495f));++entered;});e.on(EventKind::Exit,z,[&](Engine&,const Event& ev){CHECK(near(ev.fraction,.505f));++exited;});auto b=e.point(s,80,Red,-200);e.get(a)->collisionMask=1;unsigned collisions=0;e.on(EventKind::Collision,a,[&](Engine&,const Event& ev){CHECK(ev.other==b);CHECK(near(ev.fraction,2.0f/3));++collisions;});e.step();CHECK(entered==1&&exited==1&&collisions==1);}
void fields(){Engine e(100);auto s=e.space(100);auto a=e.point(s,20);auto b=e.point(s,80);auto z=e.field(s,50,40,Force::Attract,100);CHECK(z);e.step();CHECK(near(e.get(a)->velocity,1));CHECK(near(e.get(b)->velocity,-1));e.get(z)->force=Force::Repel;e.step();CHECK(near(e.get(a)->velocity,0));CHECK(near(e.get(b)->velocity,0));e.get(z)->force=Force::Directional;e.get(z)->strength=100;e.get(z)->falloff=Falloff::Linear;e.step();CHECK(near(e.get(a)->velocity,.25f,.002f));e.get(z)->force=Force::Drag;e.get(z)->strength=1000;e.get(z)->falloff=Falloff::Constant;e.get(a)->velocity=10;e.get(a)->forceScale=2;e.step();CHECK(near(e.get(a)->velocity,0));e.get(z)->force=Force::Attract;e.get(z)->falloff=Falloff::InverseSquare;e.get(z)->strength=10000;e.get(z)->maxAcceleration=25;e.get(a)->position=49.99f;e.step();CHECK(near(e.get(a)->velocity,.5f));}
void portals(){Engine e(10);auto a=e.space(100),b=e.space(1000);auto player=e.point(a,1,White,300);auto l=e.link(Link{a,b,20,900,true,true,true});auto z=e.portal(a,20,1,Activation::Enter,l);auto landing=e.portal(b,900,2,Activation::Enter,e.link(Link{b,a,900,20}));CHECK(landing);unsigned count=0;e.on(EventKind::Portal,z,[&](Engine& w,const Event& ev){CHECK(ev.entity==player);CHECK(w.get(player)->space==b);++count;});e.step();CHECK(count==1);CHECK(e.get(player)->space==b);CHECK(near(e.get(player)->position,900));CHECK(near(e.get(player)->velocity,-300));auto view=e.follow(player,100);CHECK(view.space==b&&near(view.start,850));e.step();CHECK(e.get(player)->space==b);}
void sameSpacePortal(){Engine e(10);auto s=e.space(100);auto a=e.point(s,0,White,1000);auto l=e.link(Link{s,s,10,90,false,true,true});e.portal(s,10,1,Activation::Enter,l);auto obstacle=e.point(s,95,Red);e.get(a)->collisionMask=1;unsigned c=0;e.on(EventKind::Collision,[&](Engine&,const Event&){++c;});e.step();CHECK(near(e.get(a)->position,90));CHECK(c==0);CHECK(e.get(obstacle));}
void manual(){Engine e(10);auto a=e.space(100),b=e.space(100);Entity p{};p.space=a;p.position=20;p.player=1;auto id=e.entity(p);auto l=e.link(Link{a,b,20,70});Zone z{};z.space=a;z.center=20;z.radius=1;z.activation=Activation::Press;z.buttons=buttonMask(Button::A)|buttonMask(Button::B);z.link=l;z.once=true;auto gate=e.zone(z);e.setButton(0,Button::A,true);e.setButton(0,Button::B,true);e.step();CHECK(e.get(id)->space==a);e.setButton(1,Button::A,true);e.step();CHECK(e.get(id)->space==a);e.setButton(1,Button::B,true);e.step();CHECK(e.get(id)->space==b);CHECK(!e.get(gate)->enabled);CHECK(e.held(1,Button::B));e.setButton(1,Button::B,false);CHECK(!e.held(1,Button::B));}
void timers(){Engine e(10);auto one=e.after(2),repeat=e.every(1),cancelled=e.after(1);unsigned n=0,r=0;e.on(EventKind::Timer,[&](Engine& w,const Event& x){if(x.timer==one)++n;else if(x.timer==repeat){++r;w.cancel(cancelled);if(r==3)w.cancel(repeat);}else CHECK(false);});e.step();e.step();e.step();e.step();CHECK(n==1&&r==3);}
void rendering(){Engine e;auto s=e.space(100);e.point(s,50,Red);e.segment(s,20,20,Blue);Color out[10]{};uint16_t map[10]={9,8,7,6,5,4,3,2,1,0};CHECK(render(e,{s,0,100},out,10,10,map));CHECK(out[4].r==255&&out[7].b==255&&out[8].b==255);Meter m{};m.start=.7f;m.end=1;m.maximum=3;m.value=2;m.reverse=true;CHECK(render(e,{s,0,100},out,10,10,nullptr,&m,1,.5f));CHECK(out[9].g==128&&out[8].g==128&&out[7].g==0);map[1]=map[0];CHECK(!render(e,{s,0,100},out,10,10,map));}
void board(){Board b;auto a=b.add(10,2),x=b.add(2,1),y=b.add(8,1),z=b.add();CHECK(b.connect(a,x));CHECK(b.connect(x,z,false));CHECK(b.connect(a,y));CHECK(b.connect(y,z));CHECK(!b.adjacent(z,x));uint8_t route[8]{};CHECK(b.route(a,z,route,8)==3);CHECK(route[1]==x);CHECK(b.disconnect(x,z,false));CHECK(b.route(a,z,route,8)==3&&route[1]==y);Color p[20]{};CHECK(b.paint(a,Red,p,20));CHECK(p[10].r==255&&p[11].r==255);}
void sound(){using namespace lc::audio;Synth s(22050);std::vector<int16_t> pcm(22050*2);s.play(Effect::Impact);CHECK(s.active()==3);s.render(pcm.data(),22050);CHECK(s.active()==0);unsigned peak=0;for(auto v:pcm)peak=std::max(peak,static_cast<unsigned>(std::abs(static_cast<int>(v))));CHECK(peak>2000&&peak<32767);CHECK(pcm.back()==0);VoiceSpec v{};v.duration=1;v.priority=5;for(unsigned i=0;i<Synth::MaxVoices;++i)CHECK(s.play(v));v.priority=1;CHECK(!s.play(v));s.stop();CHECK(s.active()==0);Sequencer seq(s);const Note notes[]={{440,.25f},{0,.25f},{660,.25f}};CHECK(seq.track(0,notes,3,v,false));seq.render(pcm.data(),22050);CHECK(s.active()==0);}
void deterministic(){Engine a,b;a.seed(42);b.seed(42);for(unsigned i=0;i<1000;++i)CHECK(a.random()==b.random());auto s=a.space(100);auto p=a.point(s,25,White,35);a.get(p)->boundary=Boundary::Bounce;for(unsigned i=0;i<10000;++i)a.step();CHECK(a.get(p)->position>=0&&a.get(p)->position<=100);CHECK(a.diagnostics().droppedEvents==0&&a.diagnostics().trajectoryLimits==0);}
void timedInput() {
    Engine engine(10);
    auto hall = engine.space(100);
    auto room = engine.space(100);
    auto player = engine.point(hall, 10, White, 100);
    engine.get(player)->player = 0;
    auto door = engine.portal(hall, 15, 1, Activation::Press,
                              engine.link(Link{hall, room, 15, 20}));
    unsigned presses = 0;
    engine.on(EventKind::Press, [&](Engine& world, const Event& event) {
        ++presses;
        CHECK(world.containsAt(door, player, event.fraction) == (presses == 2));
    });
    CHECK(engine.setButton(0, Button::A, true, .1f));
    CHECK(engine.setButton(0, Button::A, false, .2f));
    CHECK(engine.setButton(0, Button::A, true, .5f));
    CHECK(!engine.setButton(0, Button::A, false, .4f));
    engine.step();
    CHECK(presses == 2);
    CHECK(engine.get(player)->space == room);
}
void runtime() {
    FixedClock clock;
    unsigned steps = 0;
    auto step = [&] { ++steps; };
    CHECK(!clock.advance(0, step));
    CHECK(clock.advance(8334, step) == 1);
    CHECK(clock.advance(508334, step) == 4);
    CHECK(steps == 5 && clock.skippedTicks() == 8 && clock.discardedUs() == 400000);

    Color pixels[] = {White, White};
    DisplayLimit limit{255, 62, 1, 20, false};
    CHECK(limitDisplay(pixels, 2, limit));
    CHECK(pixels[0].r == 127 && pixels[1].b == 127);
    limit.blackout = true;
    CHECK(limitDisplay(pixels, 2, limit));
    CHECK(pixels[0].r == 0 && pixels[1].b == 0);
    limit.budgetMilliAmps = 2;
    CHECK(!limitDisplay(pixels, 2, limit));

    ColorCalibration calibration;
    CHECK(calibration.configure(2.f, {255, 128, 255}));
    Color pixels2[] = {{128, 255, 0}};
    calibration.apply(pixels2, 1);
    CHECK(pixels2[0].r == 64 && pixels2[0].g == 128);
    Color history[] = {Red};
    compositeTrail(pixels2, history, 1, 128);
    CHECK(pixels2[0].r == 128 && history[0].g == 128);
}

void sweptField() {
    Engine engine(10);
    auto space = engine.space(100);
    auto field = engine.field(space, 25, 5, Force::Directional, -200);
    auto point = engine.point(space, 0, White, 500);
    engine.get(field)->swept = true;
    engine.step();
    CHECK(near(engine.get(point)->velocity, 496));
}

void stolenVoice() {
    using namespace audio;
    Synth synth(48000);
    VoiceSpec first{};
    first.wave = Wave::Triangle;
    first.frequency = first.endFrequency = 0;
    first.attack = first.decay = 0;
    first.duration = 1;
    first.volume = .2f;
    for (unsigned i = 0; i < Synth::MaxVoices; ++i) CHECK(synth.play(first));
    std::array<int16_t, 64> pcm{};
    synth.render(pcm.data(), 32);
    const auto left = pcm[62];
    first.priority += 1;
    CHECK(synth.play(first));
    synth.render(pcm.data(), 1);
    CHECK(pcm[0] == left);
    synth.stop();
    synth.busGain(Bus::Music, 0);
    first.bus = Bus::Music;
    CHECK(synth.play(first));
    synth.render(pcm.data(), 32);
    CHECK(pcm[62] == 0 && pcm[63] == 0);
}
void animatedRendering() {
    Engine engine;
    auto space = engine.space(100);
    auto segment = engine.segment(space, 50, 100, Red);
    auto& visual = engine.get(segment)->visual;
    visual.animation = Animation::Blink;
    visual.period = 2;
    visual.gradient = true;
    visual.alternate = Blue;
    Color pixels[4]{};
    CHECK(render(engine, {space, 0, 100}, pixels, 4, 4));
    CHECK(pixels[0].r > pixels[0].b && pixels[3].b > pixels[3].r);
    engine.step();
    CHECK(render(engine, {space, 0, 100}, pixels, 4, 4));
    CHECK(pixels[0].r == 0 && pixels[3].b == 0);
}

void controllerState() {
    Engine engine;
    float axis = 0;
    CHECK(engine.setAxis(0, Axis::LeftX, 2));
    CHECK(engine.axis(0, Axis::LeftX, axis) && near(axis, 0));
    CHECK(engine.setButton(0, Button::A, true));
    engine.step();
    CHECK(engine.axis(0, Axis::LeftX, axis) && near(axis, 1));
    CHECK(engine.heldTicks(0, Button::A) == 1);
    engine.step();
    CHECK(engine.heldTicks(0, Button::A) == 2);
    CHECK(engine.setButton(0, Button::A, false, .1f));
    CHECK(engine.setButton(0, Button::A, true, .5f));
    engine.step();
    CHECK(engine.heldTicks(0, Button::A) == 1);
    engine.reset();
    CHECK(engine.heldTicks(0, Button::A) == 0);
    CHECK(engine.axis(0, Axis::LeftX, axis) && near(axis, 0));
}
int main(){handles();movement();boundaries();swept();fields();portals();sameSpacePortal();manual();timedInput();controllerState();animatedRendering();sweptField();runtime();stolenVoice();timers();rendering();board();sound();deterministic();std::cout<<"PASS: "<<checks<<" checks across 19 test groups; Engine sizeof="<<sizeof(Engine)<<" bytes; Synth sizeof="<<sizeof(audio::Synth)<<" bytes\n";}
