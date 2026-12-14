#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
#include <functional>
#include <cmath>
#include <algorithm>

namespace lc {
using Scalar = float;
constexpr unsigned MaxSpaces=24, MaxEntities=64, MaxZones=48, MaxLinks=48,
    MaxTimers=32, MaxEvents=256, MaxSubscriptions=32, MaxPlayers=4, MaxLegs=8;
constexpr unsigned MaxPixels=600, MaxSprite=16, MaxLayers=8;
constexpr float Epsilon=1e-5f;

template<class Tag> struct Id {
    uint16_t index=UINT16_MAX; uint32_t generation=0;
    explicit operator bool() const { return index!=UINT16_MAX; }
    friend bool operator==(Id a, Id b) { return a.index==b.index && a.generation==b.generation; }
    friend bool operator!=(Id a, Id b) { return !(a==b); }
};
struct SpaceTag; struct EntityTag; struct ZoneTag; struct LinkTag; struct TimerTag;
using SpaceId=Id<SpaceTag>; using EntityId=Id<EntityTag>; using ZoneId=Id<ZoneTag>;
using LinkId=Id<LinkTag>; using TimerId=Id<TimerTag>;

template<class T, class H, unsigned N> class Pool {
    struct Slot { T value{}; uint32_t generation=1; bool used=false; };
    std::array<Slot,N> slots_{};
public:
    H add(const T& value) {
        for(unsigned i=0;i<N;++i) if(!slots_[i].used) {
            auto& s=slots_[i]; s.value=value; s.used=true;
            return {static_cast<uint16_t>(i),s.generation};
        } return {};
    }
    T* get(H h) { return h.index<N && slots_[h.index].used && slots_[h.index].generation==h.generation ? &slots_[h.index].value : nullptr; }
    const T* get(H h) const { return const_cast<Pool*>(this)->get(h); }
    H id(unsigned i) const { return i<N && slots_[i].used ? H{static_cast<uint16_t>(i),slots_[i].generation}:H{}; }
    bool erase(H h) { if(!get(h))return false; auto& s=slots_[h.index]; s.used=false; s.value=T{}; if(++s.generation==0)++s.generation; return true; }
    void clear() { for(unsigned i=0;i<N;++i) if(auto h=id(i))erase(h); }
};

struct Color { uint8_t r=0,g=0,b=0,a=255; };
constexpr Color Black{0,0,0}, White{255,255,255}, Red{255,0,0}, Green{0,255,0}, Blue{0,0,255}, Purple{180,0,255}, Gold{255,180,0};
enum class Animation { None, Blink, Fade, Pulse, Flash };
struct Visual {
    Animation animation = Animation::None;
    uint32_t period = 0;
    uint64_t startTick = 0;
    Color alternate{};
    bool gradient = false;
};
enum class Boundary { Stop, Bounce, Wrap, Destroy, Notify };
enum class SpacePolicy { Active, Paused };
enum class Button : uint8_t { A,B,X,Y,LB,RB,LT,RT,Up,Down,Left,Right,Start,Select };
enum class Axis : uint8_t { LeftX, LeftY, RightX, RightY, LeftTrigger, RightTrigger, Count };
constexpr uint32_t buttonMask(Button b) { return 1u << static_cast<unsigned>(b); }
enum class Force { None, Attract, Repel, Directional, Drag };
enum class Falloff { Constant, Linear, InverseSquare };
enum class Activation { None, Enter, Exit, Press };
enum class EventKind { Enter, Exit, Collision, Boundary, Portal, Press, Release, Timer };
struct Space { Scalar length=100; SpacePolicy policy=SpacePolicy::Active; };
struct Entity {
    SpaceId space{}; Scalar position=0, velocity=0, acceleration=0, halfWidth=0;
    Scalar maxSpeed=10000, forceScale=1;
    Color color=White; uint32_t category=1, collisionMask=0;
    uint32_t tag=0, user=0; int8_t player=-1; uint8_t layer=3;
    Boundary boundary=Boundary::Stop; bool visible=true;
    std::array<Color,MaxSprite> sprite{}; uint8_t spriteSize=0;
    Visual visual{};
};
struct Link {
    SpaceId from{}, to{}; Scalar source=0, destination=0;
    bool reverse=false, bidirectional=false, enabled=true;
};
struct Zone {
    SpaceId space{}; Scalar center=0, radius=1;
    Force force=Force::None; Falloff falloff=Falloff::Constant;
    Scalar strength=0, softening=1, maxAcceleration=1000;
    uint32_t mask=UINT32_MAX; Color color{0,0,0,0}; uint8_t layer=1;
    bool enabled=true, once=false; Activation activation=Activation::None;
    uint32_t buttons=buttonMask(Button::A); LinkId link{};
    uint32_t cooldownTicks=0; uint64_t nextActivation=0;
    bool swept=false;
    using Predicate = bool (*)(const class Engine&, const struct Event&);
    Predicate predicate=nullptr;
    Visual visual{};
    // Input ownership is determined by the entity's player index.
};
struct Timer { uint64_t due=0; uint32_t period=0; };
struct Event {
    EventKind kind=EventKind::Enter; EntityId entity{}, other{}; ZoneId zone{}; TimerId timer{};
    float fraction=0; int8_t player=-1; Button button=Button::A; int8_t side=0; uint32_t buttons=0;
};
struct Diagnostics { uint32_t droppedEvents=0, droppedInputs=0, trajectoryLimits=0, resourceFailures=0; };
struct Viewport { SpaceId space{}; Scalar start=0, length=100; };
struct Meter { float start=0, end=0.1f, value=1, maximum=1; Color fill=Green, empty={25,0,0}; bool reverse=false; };

class Engine {
public:
    using Handler=std::function<void(Engine&, const Event&)>;
    explicit Engine(unsigned ticksPerSecond=120);
    Engine(const Engine&)=delete; Engine& operator=(const Engine&)=delete;
    SpaceId space(Scalar length);
    EntityId entity(const Entity& spec);
    ZoneId zone(const Zone& spec);
    EntityId point(SpaceId space, Scalar position, Color color=White, Scalar velocity=0);
    EntityId segment(SpaceId space, Scalar position, Scalar length, Color color=White);
    ZoneId field(SpaceId space, Scalar center, Scalar radius, Force type, Scalar strength, Falloff falloff=Falloff::Constant);
    ZoneId portal(SpaceId space, Scalar center, Scalar radius, Activation activation, LinkId link={}, Color color=Purple);
    LinkId link(const Link& spec);
    TimerId after(uint32_t ticks); TimerId every(uint32_t ticks);
    bool cancel(TimerId h) { return timers_.erase(h); }
    bool destroy(EntityId h) { return entities_.erase(h); }
    bool remove(ZoneId h) { return zones_.erase(h); }
    bool remove(LinkId h) { return links_.erase(h); }
    Space* get(SpaceId h) { return spaces_.get(h); }
    Entity* get(EntityId h) { return entities_.get(h); }
    Zone* get(ZoneId h) { return zones_.get(h); }
    Link* get(LinkId h) { return links_.get(h); }
    const Space* get(SpaceId h) const { return spaces_.get(h); }
    const Entity* get(EntityId h) const { return entities_.get(h); }
    const Zone* get(ZoneId h) const { return zones_.get(h); }
    const Link* get(LinkId h) const { return links_.get(h); }
    EntityId entityAt(unsigned i) const { return entities_.id(i); }
    ZoneId zoneAt(unsigned i) const { return zones_.id(i); }
    bool on(EventKind kind, Handler handler);
    bool on(EventKind kind, ZoneId zone, Handler handler);
    bool on(EventKind kind, EntityId entity, Handler handler);
    bool travel(EntityId h, SpaceId space, Scalar position, bool reverse=false);
    bool transport(EntityId h, LinkId link);
    bool contains(ZoneId z, EntityId e) const;
    bool positionAt(EntityId e, float fraction, Scalar& position, SpaceId& space) const;
    bool velocityAt(EntityId entity, float fraction, Scalar& velocity) const;
    bool containsAt(ZoneId z, EntityId e, float fraction) const;
    // Explicit fractions must arrive in nondecreasing order within a tick.
    bool setButton(unsigned player, Button button, bool pressed, float fraction);
    bool setButton(unsigned player, Button button, bool pressed);
    bool held(unsigned player, Button button) const;
    uint64_t heldTicks(unsigned player, Button button) const;
    bool setAxis(unsigned player, Axis axis, float value);
    bool axis(unsigned player, Axis axis, float& value) const;
    void step();
    void reset(); // Only outside step; invalidates all handles and subscriptions.
    uint64_t tick() const { return tick_; }
    unsigned rate() const { return rate_; }
    const Diagnostics& diagnostics() const { return diagnostics_; }
    uint32_t random(); void seed(uint32_t s) { rng_=s?s:1; }
    Viewport follow(EntityId h, Scalar width) const;
private:
    struct Leg { float from=0,to=0,t0=0,t1=0; };
    struct Motion { EntityId id{}; SpaceId space{}; std::array<Leg,MaxLegs> legs{}; uint8_t count=0; bool destroy=false; };
    struct Subscription { EventKind kind{}; ZoneId zone{}; EntityId entity{}; Handler callback{}; };
    Pool<Space,SpaceId,MaxSpaces> spaces_; Pool<Entity,EntityId,MaxEntities> entities_;
    Pool<Zone,ZoneId,MaxZones> zones_; Pool<Link,LinkId,MaxLinks> links_; Pool<Timer,TimerId,MaxTimers> timers_;
    std::array<Motion,MaxEntities> motions_{};
    std::array<Event,MaxEvents> events_{}; unsigned eventCount_=0;
    std::array<Event,64> inputs_{}; unsigned inputCount_=0;
    std::array<uint32_t,MaxPlayers> held_{}, processedHeld_{};
    static constexpr unsigned ButtonCount = static_cast<unsigned>(Button::Select) + 1;
    static constexpr unsigned AxisCount = static_cast<unsigned>(Axis::Count);
    std::array<std::array<uint64_t, ButtonCount>, MaxPlayers> pressedTick_{};
    std::array<std::array<float, AxisCount>, MaxPlayers> axes_{}, pendingAxes_{};
    std::array<Subscription,MaxSubscriptions> subscriptions_{}; unsigned subscriptionCount_=0;
    std::array<bool,MaxEntities> transported_{};
    unsigned rate_; float dt_; uint64_t tick_=0; uint32_t rng_=1; bool stepping_=false;
    Diagnostics diagnostics_{};
    const Leg* legAt(EntityId entity, float fraction) const;
    void push(Event e);
    void move(EntityId id, Entity& e, Motion& m);
    void detectZones(const Motion& m);
    void detectCollisions();
    void dispatch();
    float force(const Zone& z,const Entity& e, float spaceLength) const;
    bool subscribe(EventKind,ZoneId,EntityId,Handler);
};

// The caller owns the buffers. Map logical indices to unique physical indices.
bool render(const Engine& engine, Viewport view, Color* out, unsigned physicalCount,
            unsigned logicalCount, const uint16_t* map=nullptr,
            const Meter* meters=nullptr, unsigned meterCount=0, float brightness=1);
} // namespace lc
