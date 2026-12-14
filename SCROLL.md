# Develop one-dimensional LED games with LineCore

## Goal and scope

Reproduce the owner-validated LineCore Pong bench or develop another game
with the same portable C++17 engine. Inputs are a game objective, a local
source and build location, and the intended verification target. Physical
tests additionally need confirmed wiring, strip timing and power limits,
a verified programmer port, and permission to flash. See [requirements](requirements.json).

The display has one dimension. The world can include sparse intervals,
connected spaces and graphs. Keep input, simulation, view mapping and physical
drivers separate so the same rules run in the native simulator and firmware.

## Procedure

1. **Establish a native baseline.** Build from [linecore/CMakeLists.txt](linecore/CMakeLists.txt)
   and run the four CTest targets. Run the headless simulator or select a
   reference game in the X11 frontend. Use [Game development](references/GAMES.md)
   to choose a mechanics and rendering regression before changing code.
2. **Implement game rules.** Represent motion in world units, attach behavior
   to generational handles, use event snapshots for timing, and render
   into a caller-owned frame. Keep board adjacency separate from LED
   order. Use the same game service in both adapters. See
   [Engine semantics](references/ENGINE.md).
3. **Compile the firmware.** Use the pinned ESP-IDF, Bluepad32, BTstack and
   LED driver in [Firmware](references/FIRMWARE.md). Build an initially
   dark, silent image and confirm the target is classic ESP32 before
   flashing. Exercise a controller and check normalized inputs and
   queue health. Prefer separate build directories per test configuration.
4. **Bring up the strip.** Match the actual strip protocol, power and
   data direction. Verify the wiring and receiver logic levels before
   enabling output. Confirm a dim first pixel and black frame before
   playing Pong. Use the independent driver task and validate frame
   timing with the chosen RMT or SPI backend.
5. **Add audio separately.** Confirm a known A2DP sink and the test tones
   with the strip dark. Enable the strip only after the individual
   paths work. Observe queue underruns, task stack watermarks and free heap
   during sustained game activity. Treat zero driver errors as sender
   evidence. Confirm visible and audible behavior with the operator.
6. **Record acceptance.** Include build commands, exact configuration,
   what was seen or heard, metrics and omissions. For a mechanics task,
   require a native regression. For a reproduction task, require observed
   controller-to-strip interaction and record playback independently.
   Classify each claim against [the evidence notes](references/VALIDATION.md).

## Recovery

If a controller pairs but reports never arrive, inspect the Bluepad32 callback
and ownership path. If an LED frame is invisible, return to a dim one-pixel
test and check data direction, protocol and logic levels. If A2DP negotiates
without PCM playback, inspect RTP and non-silent block counters. If it
underruns when LEDs run, record the workload, task priorities and the
peripheral backend before changing either. Check that black frames reach
the strip before switching firmware variants.

## Limits

The included source is a reproducible engine and stock console. The
historical experimental play image was built from temporary bench
adaptations. [Validation](references/VALIDATION.md) records their behavior
and what the stock reproduction procedure changes. The bench run does not
establish strip capacity, stable simultaneous audio, guaranteed end-to-end
latency, or support for every controller and soundbar.
