# Game development

Build the engine in an external directory. CMake discovers X11 when
available. The headless tests do not require a display or audio device.

```sh
cmake -S linecore -B /tmp/linecore-native -DCMAKE_BUILD_TYPE=Debug
cmake --build /tmp/linecore-native --parallel
ctest --test-dir /tmp/linecore-native --output-on-failure
/tmp/linecore-native/linecore_sim --headless
/tmp/linecore-native/linecore_audio_preview /tmp/linecore-preview.wav
```

With X11 present, run `/tmp/linecore-native/linecore_sim`. Add `--audio`
for Linux `aplay` output. Arrow keys navigate, A/S/D/F map the face
buttons, Enter pauses and Backspace blacks out the display. H/J/L control
player two. Brackets calibrate the Hero timing offset. Build a separate
native directory with `-DLINECORE_SANITIZERS=ON` for AddressSanitizer and UBSan.

## Choose a reference

| Game | Reusable technique | Regression to add when modifying |
| --- | --- | --- |
| [Pong](../linecore/games/pong.hpp) | Fixed-step motion, timed contact, AI opponent, independent five-point HUD | Advance with a scripted hit at a known event fraction, verify reversal and missed-hit damage |
| [LED Hero](../linecore/games/console.cpp) | Four button lanes, chord windows, holds and offset calibration | Test both edges of a window and release before the hold ends |
| [Virtual Labyrinth](../linecore/games/console.cpp) | A connected graph with key and door; a row viewport over 64 logical cells | Verify generated path and key reachability, then pause and resume |
| [Portal Snake](../linecore/games/console.cpp) | Two rings, expiring links, simultaneous movement and retained body positions | Verify head swaps, vacating tails and body collision across links |
| [Board Demo](../linecore/games/console.cpp) | Directed adjacency and dice-limited moves with separate physical order | Drive both turns through a branch and verify movement and pixel mapping |

## Implement a game

1. Give the game its own state and initialize it from the shared console.
   For an integrated title, update the game enum, menu colors, selection,
   tick and draw dispatch together. Keep the hardware adapter unaware of
   the new rules. Use the same code in the simulator and firmware.
2. Feed ordered input into the owner thread. For a timing-sensitive game,
   use input timestamps and event fractions. Treat the engine hit snapshot
   as a view of the tick's original motion. Portal traversal and collision
   correction can invalidate pending events for the transported entity.
3. Use a fixed seed and a scripted input sequence in the regression. Test
   both normal behavior and a boundary. A frame checksum detects changes
   in output. Assert the mechanic directly as well.
4. Render the scene and HUD into caller-owned storage. Explore the game at
   different LED counts. Keep important hit cues visible in the smallest
   supported display. Map world to view before mapping logical to physical
   pixels. Apply color calibration before current limiting.
5. Emit short audio effect commands to the PCM owner. The [synth and
   sequencer](../linecore/include/linecore/audio.hpp) share eight voices with
   independent music and effect buses. Trigger hit lights locally and
   calibrate the audio delay separately. Keep the game playable on a
   silent backend.

[Engine semantics](ENGINE.md) covers bounded topology, swept physics,
event ordering, generation handles, blending, animation and ownership.
[Runtime helpers](../linecore/include/linecore/runtime.hpp) provide the
fixed clock, gamma, trails and current-limit calculation.

## Locate the integration boundary

| Layer | Owns | Entry point |
| --- | --- | --- |
| Rules | Handles, deterministic ticks, snapshot events and views | [Core](../linecore/src/core.cpp) |
| Shared game lifecycle | Menu, action mapping, pause, restart and frame composition | [Console](../linecore/games/console.cpp) |
| Native host | X11 events, headless script and desktop PCM | [Simulator](../linecore/examples/simulator.cpp) |
| ESP32 game and LEDs | Clock, bounded input queue, latest frame and output driver | [Firmware tasks](../linecore/firmware/main/main.cpp) |
| Bluetooth input | Device callbacks, seat assignment and timestamped reports | [Pads](../linecore/firmware/main/pads.c) |
| Bluetooth audio | PCM/synth task and separate BTstack SBC sender | [PCM](../linecore/firmware/main/pcm.cpp), [A2DP](../linecore/firmware/main/speaker.c) |
