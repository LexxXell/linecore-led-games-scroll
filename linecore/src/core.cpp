#include "linecore/core.hpp"
#include <utility>
#include <limits>

namespace lc {
namespace {
bool finite(float x) { return std::isfinite(x); }
bool overlaps(float p,float center,float radius) { return std::fabs(p-center)<=radius; }
float clamp(float x,float low,float high) { return std::max(low,std::min(high,x)); }
// Intersection of a line segment with a closed interval, in local [0,1] time.
bool interval(float a,float b,float lo,float hi,float& enter,float& exit) {
    if(a==b) { enter=0;exit=1;return a>=lo&&a<=hi; }
    float x=(lo-a)/(b-a), y=(hi-a)/(b-a); if(x>y)std::swap(x,y);
    enter=std::max(0.0f,x); exit=std::min(1.0f,y); return enter<=exit;
}
}
Engine::Engine(unsigned hz):rate_(hz?hz:120),dt_(1.0f/rate_) {}
SpaceId Engine::space(Scalar length) {
    if(!finite(length)||length<=Epsilon)return {};
    auto h=spaces_.add({length,SpacePolicy::Active}); if(!h)++diagnostics_.resourceFailures; return h;
}
EntityId Engine::entity(const Entity& s) {
    const auto* sp=get(s.space);
    if(!sp||!finite(s.position)||s.position<0||s.position>sp->length||!finite(s.velocity)||!finite(s.acceleration)||!finite(s.halfWidth)||s.halfWidth<0||!finite(s.maxSpeed)||s.maxSpeed<0||!finite(s.forceScale)||s.forceScale<0||s.spriteSize>MaxSprite||s.layer>=MaxLayers||s.player<-1||s.player>=static_cast<int>(MaxPlayers))return {};
    auto h=entities_.add(s); if(!h)++diagnostics_.resourceFailures; return h;
}
ZoneId Engine::zone(const Zone& z) {
    const auto* sp=get(z.space);
    if(!sp||!finite(z.center)||z.center<0||z.center>sp->length||!finite(z.radius)||z.radius<0||!finite(z.strength)||!finite(z.softening)||z.softening<=0||!finite(z.maxAcceleration)||z.maxAcceleration<0||z.layer>=MaxLayers||(z.link&&!get(z.link)))return {};
    auto h=zones_.add(z); if(!h)++diagnostics_.resourceFailures; return h;
}
EntityId Engine::point(SpaceId s,Scalar p,Color c,Scalar v){Entity e{};e.space=s;e.position=p;e.color=c;e.velocity=v;return entity(e);}
EntityId Engine::segment(SpaceId s,Scalar p,Scalar length,Color c){Entity e{};e.space=s;e.position=p;e.halfWidth=length/2;e.color=c;return entity(e);}
ZoneId Engine::field(SpaceId s,Scalar p,Scalar r,Force f,Scalar strength,Falloff falloff){Zone z{};z.space=s;z.center=p;z.radius=r;z.force=f;z.strength=strength;z.falloff=falloff;return zone(z);}
ZoneId Engine::portal(SpaceId s,Scalar p,Scalar r,Activation a,LinkId l,Color c){Zone z{};z.space=s;z.center=p;z.radius=r;z.activation=a;z.link=l;z.color=c;return zone(z);}
LinkId Engine::link(const Link& l) {
    const auto* a=get(l.from); const auto* b=get(l.to);
    if(!a||!b||!finite(l.source)||!finite(l.destination)||l.source<0||l.source>a->length||l.destination<0||l.destination>b->length)return {};
    auto h=links_.add(l); if(!h)++diagnostics_.resourceFailures; return h;
}
TimerId Engine::after(uint32_t ticks) { auto h=timers_.add({tick_+std::max<uint32_t>(1,ticks),0}); if(!h)++diagnostics_.resourceFailures;return h; }
TimerId Engine::every(uint32_t ticks) { if(!ticks)return {};auto h=timers_.add({tick_+ticks,ticks});if(!h)++diagnostics_.resourceFailures;return h; }
bool Engine::subscribe(EventKind k,ZoneId z,EntityId e,Handler h) {
    if(stepping_||!h||subscriptionCount_==MaxSubscriptions) { ++diagnostics_.resourceFailures;return false; }
    subscriptions_[subscriptionCount_++]={k,z,e,std::move(h)};return true;
}
bool Engine::on(EventKind k,Handler h) {return subscribe(k,{},{},std::move(h));}
bool Engine::on(EventKind k,ZoneId z,Handler h) {return get(z)&&subscribe(k,z,{},std::move(h));}
bool Engine::on(EventKind k,EntityId e,Handler h) {return get(e)&&subscribe(k,{},e,std::move(h));}
bool Engine::travel(EntityId h,SpaceId s,Scalar p,bool reverse) {
    auto* e=get(h); const auto* sp=get(s);
    if(!e||!sp||!finite(p)||p<0||p>sp->length)return false;
    if(stepping_&&transported_[h.index])return false;
    e->space=s;e->position=p;if(reverse)e->velocity=-e->velocity;
    if(stepping_)transported_[h.index]=true;
    return true;
}
bool Engine::transport(EntityId h,LinkId id) {
    const auto* l=get(id);const auto* e=get(h);if(!l||!l->enabled||!e)return false;
    if(e->space==l->from && (l->from!=l->to||!l->bidirectional||std::fabs(e->position-l->source)<=std::fabs(e->position-l->destination)))return travel(h,l->to,l->destination,l->reverse);
    if(l->bidirectional&&e->space==l->to)return travel(h,l->from,l->source,l->reverse);
    return false;
}
bool Engine::contains(ZoneId z,EntityId e) const { const auto* a=get(z);const auto* b=get(e);return a&&b&&a->enabled&&a->space==b->space&&overlaps(b->position,a->center,a->radius+b->halfWidth)&&(a->mask&b->category); }
const Engine::Leg* Engine::legAt(EntityId id, float fraction) const {
    if (!stepping_ || !get(id) || !finite(fraction) || fraction < 0 || fraction > 1)
        return nullptr;
    const auto& motion = motions_[id.index];
    if (motion.id != id) return nullptr;
    for (unsigned i = 0; i < motion.count; ++i) {
        const auto& leg = motion.legs[i];
        if (fraction >= leg.t0 && fraction <= leg.t1) return &leg;
    }
    return nullptr;
}
bool Engine::positionAt(EntityId id, float fraction, Scalar& position, SpaceId& space) const {
    const auto* leg = legAt(id, fraction);
    if (!leg) return false;
    position = leg->t1 == leg->t0 ? leg->to :
        leg->from + (leg->to - leg->from) * (fraction - leg->t0) / (leg->t1 - leg->t0);
    space = motions_[id.index].space;
    return true;
}
bool Engine::velocityAt(EntityId id, float fraction, Scalar& velocity) const {
    const auto* leg = legAt(id, fraction);
    if (!leg) return false;
    velocity = leg->t1 == leg->t0 ? 0 : (leg->to - leg->from) / ((leg->t1 - leg->t0) * dt_);
    return true;
}
bool Engine::containsAt(ZoneId z,EntityId id,float fraction) const {
    const auto* zone=get(z);const auto* ent=get(id);Scalar p;SpaceId s;
    return zone&&ent&&zone->enabled&&(zone->mask&ent->category)&&positionAt(id,fraction,p,s)&&s==zone->space&&overlaps(p,zone->center,zone->radius+ent->halfWidth);
}
bool Engine::setButton(unsigned p,Button b,bool down) {
    return setButton(p,b,down,inputCount_?inputs_[inputCount_-1].fraction:0);
}
bool Engine::setButton(unsigned p,Button b,bool down,float fraction) {
    if(!finite(fraction)||fraction<0||fraction>1||
       (inputCount_&&fraction<inputs_[inputCount_-1].fraction))return false;
    if(p>=MaxPlayers||static_cast<unsigned>(b)>static_cast<unsigned>(Button::Select))return false;
    const auto mask=buttonMask(b);if(bool(held_[p]&mask)==down)return true;
    if(inputCount_==inputs_.size()){++diagnostics_.droppedInputs;return false;}
    if(down)held_[p]|=mask;else held_[p]&=~mask;
    Event e{};e.kind=down?EventKind::Press:EventKind::Release;e.player=static_cast<int8_t>(p);e.button=b;e.fraction=fraction;inputs_[inputCount_++]=e;return true;
}
bool Engine::held(unsigned p,Button b) const {return p<MaxPlayers&&static_cast<unsigned>(b)<=static_cast<unsigned>(Button::Select)&&bool(held_[p]&buttonMask(b));}
uint64_t Engine::heldTicks(unsigned player, Button button) const {
    const auto index = static_cast<unsigned>(button);
    if (player >= MaxPlayers || index >= ButtonCount || !(processedHeld_[player] & buttonMask(button)))
        return 0;
    return tick_ - pressedTick_[player][index] + 1;
}
bool Engine::setAxis(unsigned player, Axis axis, float value) {
    const auto index = static_cast<unsigned>(axis);
    if (player >= MaxPlayers || index >= AxisCount || !finite(value)) return false;
    const auto minimum = index >= static_cast<unsigned>(Axis::LeftTrigger) ? 0.f : -1.f;
    pendingAxes_[player][index] = clamp(value, minimum, 1.f);
    return true;
}
bool Engine::axis(unsigned player, Axis axis, float& value) const {
    const auto index = static_cast<unsigned>(axis);
    if (player >= MaxPlayers || index >= AxisCount) return false;
    value = axes_[player][index];
    return true;
}
void Engine::push(Event e) {if(eventCount_==events_.size()){++diagnostics_.droppedEvents;return;}events_[eventCount_++]=e;}
float Engine::force(const Zone& z,const Entity& e, float length) const {
    if(!z.enabled||z.space!=e.space||!(z.mask&e.category)||z.force==Force::None)return 0;
    float position = e.position;
    float duration = 1;
    if (z.swept) {
        const float target = clamp(position + clamp(e.velocity, -e.maxSpeed, e.maxSpeed) * dt_, 0, length);
        float enter, exit;
        if (!interval(position, target, z.center - z.radius, z.center + z.radius, enter, exit)) return 0;
        duration = exit - enter;
        position += (target - position) * ((enter + exit) * .5f);
    }
    const float d=z.center-position, distance=std::fabs(d);
    if(distance>z.radius)return 0;
    float f=1;
    if(z.falloff==Falloff::Linear) f=z.radius>0?std::max(0.0f,1-distance/z.radius):1;
    if(z.falloff==Falloff::InverseSquare) f=1/(distance*distance+z.softening*z.softening);
    float a=0;
    switch(z.force){
        case Force::Attract:a=(d>0?1.0f:d<0?-1.0f:0.0f)*std::fabs(z.strength)*f;break;
        case Force::Repel:a=-(d>0?1.0f:d<0?-1.0f:0.0f)*std::fabs(z.strength)*f;break;
        case Force::Directional:a=z.strength*f;break;
        case Force::Drag:a=-e.velocity*std::fabs(z.strength)*f; a=clamp(a,-std::fabs(e.velocity)/dt_,std::fabs(e.velocity)/dt_);break;
        default:break;
    }
    return duration * clamp(a,-z.maxAcceleration,z.maxAcceleration);
}
void Engine::move(EntityId h,Entity& e,Motion& m) {
    m={};m.id=h;m.space=e.space;const auto* sp=get(e.space);if(!sp)return;
    const float length=sp->length;
    if(sp->policy==SpacePolicy::Paused){m.legs[m.count++]={e.position,e.position,0,1};return;}
    float a=e.acceleration, drag=0;
    for(unsigned i=0;i<MaxZones;++i)if(const auto* z=get(zones_.id(i))) {const float v=force(*z,e,length);if(z->force==Force::Drag)drag+=v;else a+=v;}
    const float damp=clamp(drag*dt_*e.forceScale,-std::fabs(e.velocity),std::fabs(e.velocity));
    e.velocity=clamp(e.velocity+damp+a*dt_*e.forceScale,-e.maxSpeed,e.maxSpeed);
    float t=0,p=clamp(e.position,0,length),v=e.velocity*dt_;
    while(t<1 && m.count<MaxLegs){
        const float q=p+v*(1-t);
        if(v==0|| (q>0&&q<length)) {m.legs[m.count++]={p,q,t,1};p=q;t=1;break;}
        const bool right=v>0;const float edge=right?length:0;
        const float hit=clamp(t+(edge-p)/v,t,1);
        m.legs[m.count++]={p,edge,t,hit};p=edge;t=hit;
        Event ev{};ev.kind=EventKind::Boundary;ev.entity=h;ev.fraction=t;ev.side=right?1:-1;push(ev);
        switch(e.boundary){
            case Boundary::Bounce:v=-v;e.velocity=-e.velocity;break;
            case Boundary::Wrap:p=right?0:length;break;
            case Boundary::Destroy:m.destroy=true;t=1;break;
            case Boundary::Stop:case Boundary::Notify:v=0;e.velocity=0;break;
        }
        if(t==1&&e.boundary==Boundary::Wrap&&m.count<MaxLegs)m.legs[m.count++]={p,p,1,1};
    }
    if(t<1)++diagnostics_.trajectoryLimits;
    e.position=p;
}
void Engine::detectZones(const Motion& m) {
    const auto* e=get(m.id);const auto* sp=get(m.space);if(!e||!m.count||!sp||sp->policy==SpacePolicy::Paused)return;
    for(unsigned i=0;i<MaxZones;++i){auto zid=zones_.id(i);const auto* z=get(zid);if(!z||!z->enabled||z->space!=m.space||!(z->mask&e->category))continue;
        const float r=z->radius+e->halfWidth,lo=z->center-r,hi=z->center+r;
        auto emit=[&](EventKind k,float time){Event ev{};ev.kind=k;ev.entity=m.id;ev.zone=zid;ev.fraction=time;push(ev);if((k==EventKind::Enter&&z->activation==Activation::Enter)||(k==EventKind::Exit&&z->activation==Activation::Exit)){ev.kind=EventKind::Portal;push(ev);}};
        bool inside=overlaps(m.legs[0].from,z->center,r);
        for(unsigned j=0;j<m.count;++j){const auto& l=m.legs[j];const bool start=overlaps(l.from,z->center,r),end=overlaps(l.to,z->center,r);
            if(start!=inside){emit(start?EventKind::Enter:EventKind::Exit,l.t0);inside=start;}
            float a,b; if(interval(l.from,l.to,lo,hi,a,b)){
                if(!inside)emit(EventKind::Enter,l.t0+(l.t1-l.t0)*a);
                if(!end)emit(EventKind::Exit,l.t0+(l.t1-l.t0)*b);
            } inside=end;
        }
    }
}
void Engine::detectCollisions(){
    for(unsigned i=0;i<MaxEntities;++i){const auto& a=motions_[i];const auto* ea=get(a.id);if(!ea||!a.count)continue;
        const auto* sp=get(a.space);if(!sp||sp->policy==SpacePolicy::Paused)continue;
        for(unsigned j=i+1;j<MaxEntities;++j){const auto& b=motions_[j];const auto* eb=get(b.id);
            if(!eb||!b.count||a.space!=b.space||!((ea->collisionMask&eb->category)||(eb->collisionMask&ea->category)))continue;
            const float radius=ea->halfWidth+eb->halfWidth;
            if(std::fabs(a.legs[0].from-b.legs[0].from)<=radius)continue; // Entry-only contact.
            float first=2;
            for(unsigned x=0;x<a.count;++x)for(unsigned y=0;y<b.count;++y){const auto& la=a.legs[x];const auto& lb=b.legs[y];float t0=std::max(la.t0,lb.t0),t1=std::min(la.t1,lb.t1);if(t0>t1)continue;
                auto pos=[](const Leg& l,float t){return l.t1==l.t0?l.to:l.from+(l.to-l.from)*(t-l.t0)/(l.t1-l.t0);};
                float en,ex;if(interval(pos(la,t0)-pos(lb,t0),pos(la,t1)-pos(lb,t1),-radius,radius,en,ex))first=std::min(first,t0+(t1-t0)*en);
            }
            if(first<=1){Event ev{};ev.kind=EventKind::Collision;ev.entity=a.id;ev.other=b.id;ev.fraction=first;push(ev);}
        }
    }
}
void Engine::dispatch(){
    // Input and its manual activations keep priority at equal times.
    auto comesBefore = [](const Event& a, const Event& b) {
        if (a.fraction != b.fraction) return a.fraction < b.fraction;
        return a.player >= 0 && b.player < 0;
    };
    for(unsigned i=1;i<eventCount_;++i){auto e=events_[i];unsigned j=i;while(j&&comesBefore(e,events_[j-1])){events_[j]=events_[j-1];--j;}events_[j]=e;}
    for(unsigned i=0;i<eventCount_;++i){const Event e=events_[i];
        if(e.entity&&(!get(e.entity)||transported_[e.entity.index]))continue;
        if(e.other&&(!get(e.other)||transported_[e.other.index]))continue;
        if(e.zone&&!get(e.zone))continue;
        if(e.kind==EventKind::Timer){auto* t=timers_.get(e.timer);if(!t)continue;if(t->period)t->due+=t->period;else timers_.erase(e.timer);}
        if(e.kind==EventKind::Portal){auto* z=get(e.zone);if(!z||!z->enabled||tick_<z->nextActivation||(z->predicate&&!z->predicate(*this,e)))continue;
            if(z->link){const auto* l=get(z->link);if(!l||!l->enabled)continue;
                bool reverse=l->bidirectional&&z->space==l->to&&(l->from!=l->to||std::fabs(z->center-l->destination)<std::fabs(z->center-l->source));
                if(reverse){if(!travel(e.entity,l->from,l->source,l->reverse))continue;}
                else if(z->space!=l->from||!travel(e.entity,l->to,l->destination,l->reverse))continue;
            }
            z->nextActivation=tick_+z->cooldownTicks;if(z->once)z->enabled=false;
        }
        for(unsigned j=0;j<subscriptionCount_;++j){const auto& s=subscriptions_[j];if(s.kind==e.kind&&(!s.zone||s.zone==e.zone)&&(!s.entity||s.entity==e.entity||s.entity==e.other))s.callback(*this,e);}
    }
}
void Engine::step(){
    if(stepping_)return;
    stepping_=true;++tick_;axes_=pendingAxes_;eventCount_=0;transported_.fill(false);
    for(unsigned i=0;i<MaxEntities;++i){auto h=entities_.id(i);auto* e=get(h);motions_[i]={};if(e)move(h,*e,motions_[i]);}
    // Evaluate ordered edges against the motion snapshot.
    const unsigned pending=inputCount_;inputCount_=0;
    for(unsigned i=0;i<pending;++i){Event e=inputs_[i];const auto p=static_cast<unsigned>(e.player);const auto mask=buttonMask(e.button);
        if(e.kind==EventKind::Press) {
            processedHeld_[p]|=mask;
            pressedTick_[p][static_cast<unsigned>(e.button)] = tick_;
        } else processedHeld_[p]&=~mask;
        e.buttons=processedHeld_[p];push(e);
        if(e.kind!=EventKind::Press)continue;
        for(unsigned z=0;z<MaxZones;++z){const auto zid=zones_.id(z);const auto* zone=get(zid);if(!zone||zone->activation!=Activation::Press||!(zone->buttons&mask)||(processedHeld_[p]&zone->buttons)!=zone->buttons)continue;
            const auto* sp=get(zone->space);if(!sp||sp->policy==SpacePolicy::Paused)continue;
            for(unsigned n=0;n<MaxEntities;++n){const auto id=entities_.id(n);const auto* ent=get(id);if(ent&&ent->player==e.player&&containsAt(zid,id,e.fraction)){Event ev{};ev.kind=EventKind::Portal;ev.entity=id;ev.zone=zid;ev.player=e.player;ev.button=e.button;ev.buttons=e.buttons;ev.fraction=e.fraction;push(ev);}}
        }
    }
    for(const auto& m:motions_)if(m.id)detectZones(m);
    detectCollisions();
    for(unsigned i=0;i<MaxTimers;++i){auto h=timers_.id(i);auto* t=timers_.get(h);if(!t||t->due>tick_)continue;Event e{};e.kind=EventKind::Timer;e.timer=h;e.fraction=1;push(e);}
    dispatch();
    for(const auto& m:motions_)if(m.destroy&&m.id&&!transported_[m.id.index])destroy(m.id);
    stepping_=false;
}
void Engine::reset(){if(stepping_)return;spaces_.clear();entities_.clear();zones_.clear();links_.clear();timers_.clear();for(auto& s:subscriptions_)s={};subscriptionCount_=eventCount_=inputCount_=0;held_.fill(0);processedHeld_.fill(0);pressedTick_={};axes_={};pendingAxes_={};tick_=0;diagnostics_={};}
uint32_t Engine::random(){rng_^=rng_<<13;rng_^=rng_>>17;rng_^=rng_<<5;return rng_;}
Viewport Engine::follow(EntityId h,Scalar width) const {const auto* e=get(h);if(!e||!finite(width)||width<=0)return {};const auto* s=get(e->space);if(!s)return {};width=std::min(width,s->length);return {e->space,clamp(e->position-width/2,0,s->length-width),width};}
namespace {
Color interpolate(Color a, Color b, float t) {
    auto c = [&](uint8_t x, uint8_t y) {
        return static_cast<uint8_t>(std::lround(x + (static_cast<float>(y) - x) * t));
    };
    return {c(a.r, b.r), c(a.g, b.g), c(a.b, b.b), c(a.a, b.a)};
}
Color animate(Color color, const Visual& visual, uint64_t tick) {
    if (!visual.period || visual.animation == Animation::None) return color;
    const auto age = tick >= visual.startTick ? tick - visual.startTick : 0;
    float alpha = 1;
    switch (visual.animation) {
    case Animation::Blink: alpha = age % visual.period < (uint64_t(visual.period) + 1) / 2; break;
    case Animation::Fade: alpha = 1 - float(std::min<uint64_t>(age, visual.period)) / visual.period; break;
    case Animation::Pulse: alpha = 1 - std::fabs(2 * float(age % visual.period) / visual.period - 1); break;
    case Animation::Flash: alpha = tick >= visual.startTick && age < visual.period; break;
    case Animation::None: break;
    }
    color.a = static_cast<uint8_t>(std::lround(color.a * alpha));
    return color;
}
Color blend(Color a,Color b,float coverage=1){float t=b.a/255.0f*clamp(coverage,0,1);auto c=[&](uint8_t x,uint8_t y){return static_cast<uint8_t>(std::lround(x+(static_cast<float>(y)-x)*t));};return {c(a.r,b.r),c(a.g,b.g),c(a.b,b.b),255};}
float coverage(float lo,float hi,float x,float y){return std::max(0.0f,std::min(hi,y)-std::max(lo,x))/(hi-lo);}
}
bool render(const Engine& e,Viewport v,Color* out,unsigned pc,unsigned lc,const uint16_t* map,const Meter* meters,unsigned meterCount,float brightness){
    const auto* sp=e.get(v.space);if(!out||!pc||pc>MaxPixels||!lc||lc>pc||!sp||!finite(v.start)||!finite(v.length)||v.length<=0||v.start<0||v.start+v.length>sp->length+Epsilon||!finite(brightness)||(meterCount&&!meters))return false;
    std::array<bool,MaxPixels> used{};for(unsigned i=0;i<lc;++i){unsigned p=map?map[i]:i;if(p>=pc||used[p])return false;used[p]=true;}
    std::fill(out,out+pc,Black);const float unit=v.length/lc;
    if(unit<=0||v.start+unit==v.start)return false;
    auto pixel=[&](unsigned i)->Color& {return out[map?map[i]:i];};
    auto intervalPaint=[&](float x,float y,Color color,const Color* endColor=nullptr){
        if(!finite(x)||!finite(y)||x>=y||y<=v.start||x>=v.start+v.length||(!color.a&&(!endColor||!endColor->a)))return;
        unsigned begin=static_cast<unsigned>(std::floor(clamp((x-v.start)/unit,0,static_cast<float>(lc))));
        unsigned end=static_cast<unsigned>(std::ceil(clamp((y-v.start)/unit,0,static_cast<float>(lc))));
        for(unsigned i=begin;i<end&&i<lc;++i){const float lo=v.start+i*unit,hi=v.start+(i+1)*unit;const auto shaded = endColor ? interpolate(color, *endColor,
                clamp(((lo + hi) * .5f - x) / (y - x), 0, 1)) : color;
            pixel(i)=blend(pixel(i),shaded,coverage(lo,hi,x,y));}
    };
    for(unsigned layer=0;layer<MaxLayers;++layer){
        auto visualPaint = [&](float from, float to, Color color, const Visual& visual) {
            const auto start = animate(color, visual, e.tick());
            const auto end = animate(visual.alternate, visual, e.tick());
            intervalPaint(from, to, start, visual.gradient ? &end : nullptr);
        };
        for(unsigned j=0;j<MaxZones;++j) {
            const auto* z=e.get(e.zoneAt(j));
            if(z&&z->enabled&&z->space==v.space&&z->layer==layer)
                visualPaint(z->center-z->radius,z->center+z->radius,z->color,z->visual);
        }
        for(unsigned j=0;j<MaxEntities;++j){const auto* a=e.get(e.entityAt(j));if(!a||!a->visible||a->space!=v.space||a->layer!=layer)continue;
            if(a->halfWidth==0){if(finite(a->position)&&a->position>=v.start&&a->position<=v.start+v.length){unsigned i=std::min(lc-1,static_cast<unsigned>((a->position-v.start)/unit));pixel(i)=blend(pixel(i),animate(a->color,a->visual,e.tick()));}}
            else if(a->spriteSize){const float w=2*a->halfWidth/a->spriteSize;for(unsigned k=0;k<a->spriteSize;++k)intervalPaint(a->position-a->halfWidth+k*w,a->position-a->halfWidth+(k+1)*w,animate(a->sprite[k],a->visual,e.tick()));}
            else visualPaint(a->position-a->halfWidth,a->position+a->halfWidth,a->color,a->visual);
        }
    }
    for(unsigned j=0;j<meterCount;++j){const auto& m=meters[j];if(!finite(m.start)||!finite(m.end)||!finite(m.value)||!finite(m.maximum)||m.end<=m.start||m.maximum<=0)continue;const float f=clamp(m.value/m.maximum,0,1),mid=m.reverse?m.end-(m.end-m.start)*f:m.start+(m.end-m.start)*f;
        intervalPaint(v.start+m.start*v.length,v.start+m.end*v.length,m.empty);
        intervalPaint(v.start+(m.reverse?mid:m.start)*v.length,v.start+(m.reverse?m.end:mid)*v.length,m.fill);
    }
    const float b=clamp(brightness,0,1);for(unsigned i=0;i<pc;++i){auto& c=out[i];c.r=static_cast<uint8_t>(std::lround(c.r*b));c.g=static_cast<uint8_t>(std::lround(c.g*b));c.b=static_cast<uint8_t>(std::lround(c.b*b));}return true;
}
} // namespace lc
