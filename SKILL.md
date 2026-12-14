---
name: linecore-led-games-scroll
description: Reproduce the LineCore ESP32 LED game bench or build and test new one-dimensional games with the C++17 SDK, simulator, Bluetooth controller input, and optional SBC audio.
---

# LineCore LED games

Read [AGENTS.md](AGENTS.md), [requirements.json](requirements.json) and
[SCROLL.md](SCROLL.md). Ask for the intended acceptance test and verified bench
wiring if physical output is in scope. Start in the native simulator for
mechanics or rendering work. Use [Game development](references/GAMES.md) for a
new title, [Engine semantics](references/ENGINE.md) for tick behavior and
[Firmware](references/FIRMWARE.md) for ESP32 setup and bench bring-up.
Compare new results with [Evidence](references/VALIDATION.md).

Deliver changes and reproducible checks. Identify which features ran in
simulation, which compiled for ESP32, and which an operator observed on a
physical bench. Flash only the authorized identified board. Keep compiled
outputs local. Publication requires separate operator approval.
