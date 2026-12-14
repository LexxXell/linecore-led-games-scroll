# LineCore LED Games

Build one-dimensional games in C++17, preview the strip on a desktop, and
run the same game code on a classic ESP32. LineCore includes a fixed-step
engine, five reference games, a graphical and headless simulator, and a
FreeRTOS console with Bluetooth gamepads and optional A2DP audio.

![Game input flows through a 120 Hz engine into a strip and optional audio](assets/cover.svg)

## Use with an agent

Once approved and published, open the [LineCore LED Games Scroll](https://patternity.github.io/engiscrolls/scroll/49353940/linecore-led-games-scroll/),
choose **Copy for Agent**, paste into your agent, and describe the game or
hardware test. **Copy Link** shares the approved release. **Download Package**
and **View Source** are optional ways to inspect it. During local review,
point your agent at [SKILL.md](SKILL.md).

## Reproduce the bench

Start with [the workflow](SCROLL.md) and [the firmware guide](references/FIRMWARE.md).
The owner assembled the prototype and played Pong using a DualShock 4 and a
strip on GPIO23. The [validation notes](references/VALIDATION.md) distinguish
that result from the assumptions used for the 60-slot frame and from audio
underruns during the combined run. The [game development guide](references/GAMES.md)
explains how to extend the same code and verify new mechanics before flashing.

This local review draft includes source and sanitized text evidence.
