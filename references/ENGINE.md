# Engine semantics and mathematical model

## Composition

`Zone` is a spatial interval and behavior container. A field adds a continuous force; an event portal adds activation and an optional link. A zone can do both, and can render a color. A link is data describing a connection, not a visual object. A space is a sparse local coordinate system; a viewport maps an interval of a chosen space onto display pixels. The board graph is a separate discrete topology utility, not a dense 2D world.

## Coordinates, dynamics and fields

Units are virtual position units and seconds. `Engine(rate)` selects a fixed timestep `dt = 1/rate`. Default rate: 120 Hz. The core does not measure wall-clock time; the platform must implement bounded catch-up and timestamp input. Floating-point results are deterministic for the same executable, configuration, seed and input sequence, not guaranteed bit-identical across architectures. Avoid extremely large coordinates and velocities; float precision and the bounded trajectory budget limit resolution.

For a center `c`, entity center `x`, field radius `R`, `d = c - x`. Fields apply only when `abs(d) <= R`, the entity category intersects the field mask, and the space is active. The following falloff functions are available:

- Constant: `f = 1`.
- Linear: `f = max(0, 1 - abs(d)/R)`; zero radius has a special center-only case.
- Inverse square (softened): `f = 1 / (d*d + softening*softening)`.

Attraction uses `sign(d)*abs(strength)*f`, repulsion negates it, directional acceleration uses `strength*f`, drag uses `-velocity*abs(strength)*f`. Each field caps its acceleration at `maxAcceleration`. Attraction/repulsion is zero exactly at the center. Fields sample the entity center once per tick by default. A zone with `swept` enabled predicts the velocity-only straight segment, clamps its end to the space, and weights the midpoint force by the fraction in the field. This approximation excludes bounce and wrap legs and can miss effects along the actual accelerated path. This is intentionally a game physics model, not an astrophysics simulation. Entity acceleration and additive fields are scaled by `forceScale`; summed drag is separately clamped to avoid reversing velocity by drag alone. The entity's velocity is clamped by `maxSpeed`.

Semi-implicit Euler: update velocity first, then advance position using the new velocity. Each movement is split into at most eight trajectory legs when a boundary bounces or wraps. If exhausted, movement is truncated and `trajectoryLimits` increments. `Notify` currently behaves like `Stop` while emitting the boundary event. Bounds constrain the center, not the entire sprite. Entity contact emits events but does not automatically resolve penetration or transfer momentum. Contact is entry-only; initial overlaps and separation/re-entry within the same tick are not reported as distinct contact events.

Swept zone detection computes the intersection of each trajectory leg with the zone interval expanded by the entity half-width. Collision detection computes relative motion for overlapping time intervals of two trajectories, then intersects that relative motion with the sum of their half-widths. Portals do not generate a swept path between source and destination.

## Events and transitions

The runtime snapshots input edges at the beginning of each step, advances all entities, collects events, sorts by fractional tick time (stable discovery order for ties), then dispatches. Callback mutations take effect for subsequent state and ticks. This is a snapshot/event model: ordinary position or velocity changes do not retroactively re-integrate the already computed tick. Destroyed entities and pre-transition events after a successful travel are skipped. The remaining movement time is discarded when a portal transfers an entity. Generic callbacks can use `positionAt()` or `containsAt()` during event dispatch to access the original swept snapshot; `get()` exposes the latest state. At a wrap discontinuity the earlier trajectory leg wins exact-boundary sampling. Input callbacks should use `containsAt()` rather than post-step `contains()` for hit windows. An input producer can submit ordered sub-tick fractions through the four-argument `setButton` overload. The legacy overload uses the most recently queued fraction, or zero when the input queue is empty. Press and release events expose the post-edge button mask in `Event::buttons`. `velocityAt` samples the signed slope of the captured motion leg. The analog snapshot latches at tick start, with sticks clamped to −1…1 and triggers to 0…1. `heldTicks` reports the number of completed input snapshots since a button press, including the current snapshot during dispatch. Automatic event re-integration and threshold-triggered hold events remain future work.

An enter portal activates on a crossing, not when an entity is created already inside it. Manual activation checks zone overlap at the input fraction, plus the entity's player index and all configured button bits; it fires when the final chord button is pressed. Activation with a link performs the transition before calling `Portal` handlers. A portal without a link invokes the event handler for arbitrary effects. One-shot portals are disabled on successful activation. A zone predicate can reject activation before the link, one-shot or cooldown changes. Cooldown is in ticks and is shared by all entities using that zone. Each entity may travel at most once in a tick. The destination is not treated as an immediate enter crossing, preventing same-tick recursive transitions. For same-space bidirectional portals, the portal's center selects the nearer link endpoint. Direct `transport()` is an explicit action and does not check proximity; use a portal or `contains()` to enforce it.

`after(ticks)` / `every(ticks)` return timer handles; subscribe to `EventKind::Timer` and compare the event handle. Periodic timers can be canceled inside their callback. One-shot handles expire before their callback. `reset()` invalidates all handles, timers, subscriptions and inputs; it is only valid outside `step()`. Subscriptions are setup-time and may not be registered during dispatch. Capture IDs by value or use a game object that outlives its subscriptions. Do not retain raw pool pointers after destroying an entity. Callback exceptions are not part of the embedded API contract. `get()` is deliberately mutable for lightweight gameplay; callers must preserve valid coordinates, handles, finite numerical values and configured ranges.

A paused space does not move entities or dispatch its zone/collision events; global timers continue. A complete scene manager, per-space scheduler, scoped subscriptions, hold events, deferred scene transitions, link pathfinding for continuous spaces and entity collision response are future work.

## Rendering

`render(engine, viewport, pixels, physicalCount, logicalCount, map, meters, meterCount, brightness)` clears the physical frame and rasterizes intervals with fractional coverage. Point positions select a single logical pixel. A segment's center and half-width define its extent. Sprites have up to 16 colors laid across a segment. Layers are composited in ascending order, zones before entities within each layer, then HUD overlays. The optional mapping array must assign unique physical indices to each logical pixel. Unmapped pixels stay black. Meter coordinates are normalized display coordinates; `reverse` fills from the right. Brightness scales the final RGB values; this is not an electrical current limiter. Entity and zone visuals support tick-based blink, fade, pulse and flash. Interval solids and zones can interpolate between two colors. The runtime header provides caller-owned physical frame history for trails, plus optional gamma and per-channel white balance. Apply calibration before estimated current limiting and clear trail history on blackout or remapping. Additive blending remains pending.

## Audio

`Synth` outputs signed 16-bit interleaved stereo PCM, with a default rate of 44.1 kHz. No files are needed for runtime synthesis. Pulse and saw use a simple polyBLEP correction; the other oscillators have basic waveforms. Voice envelopes have attack, decay, sustain and release. Important effects combine different oscillators and noise. The master uses soft saturation. Voice stealing is bounded and prioritizes existing higher-priority sounds; a voice steal decays the last stereo contribution over two milliseconds while the replacement starts its envelope. `Sequencer` schedules note changes in sample-frame time and supports up to four tracks. Track mute suppresses future notes, not an already sounding voice. Tempo changes affect newly scheduled notes, not the remaining current note. Note data is caller-owned and must outlive playback. DSP is floating-point, unprofiled on ESP32. The runtime schedules game audio cues on fixed ticks and the PCM players maintain their own sample clocks. Hero supports a manual timing offset. End-to-end synchronization across the Bluetooth sink remains unverified. Keep synth and sequencer on one audio owner task; forward commands through a bounded queue. No existing copyrighted music is included.

## Capacity and behavior

Default compile-time limits: 24 spaces, 64 entities, 48 zones, 48 links, 32 timers, 256 events/tick, 64 queued input edges, 32 subscriptions, four players, eight motion legs, 600 pixels, eight render layers. Board: 64 cells, eight outgoing neighbors per cell. Synth: eight voices. Resource exhaustion returns an invalid handle or false; event/input overflow increments diagnostic counters. A runtime adapter must monitor and respond to these counters; the current core does not automatically stop a game on overflow. `std::function` may allocate on handler registration; engine loops use preallocated storage. The engine is not thread-safe. Use one runtime owner and explicit queues at the platform boundary.

## Console scene lifecycle

The shared console switches games between ticks. Starting or restarting a game
resets engine state, subscriptions, timers and pending game actions, then
constructs the selected game. Pausing the console freezes game ticks and keeps
the current game state. Game owners can use the existing handle and zone
subscriptions to keep handlers local to the game. Per-space timer ownership
and independently unloadable scene scopes are pending. To respond to a swept
contact, a game may sample the original position and velocity and call
`travel` to commit a correction and suppress later stale events for that body.
Pong uses this pattern for a timed paddle return.
