# Evidence and reproduction status

The owner assembled the real ESP32 prototype, launched Pong and saw the ball
move on the physical strip after starting it from a DualShock 4. This is
confirmed owner-reported hardware validation. No new hardware run was
performed while preparing this Scroll.

| Result | Evidence class | Observed outcome |
| --- | --- | --- |
| Controller only | Hardware serial and owner interaction | DualShock 4 paired, inputs were received, and it returned to player 1 after reconnecting. Input queue and skipped ticks reported zero overflows in the short run. Peak dequeue wait 15,623 µs. |
| Single pixel and Pong over RMT | Owner-reported and historical summarized UART | GPIO23 drove a dim first pixel, then game frames. The owner saw the first pixel light and the Pong point move. |
| A2DP with LED output disabled | Hardware serial and owner-reported playback | Samsung A6-Series produced three audible tones. At 15 seconds, 1,555 accepted RTP submissions, zero send errors and 441 non-silent blocks. Five PCM underruns by disconnect. |
| SPI LEDs, gamepad and A2DP | Historical summarized UART and owner-confirmed play on the prototype | Pong ran and LED frames were submitted with zero reported LED driver errors. After a retry, SBC negotiated at 48 kHz and the sender reported 525 submissions without send errors in the first five seconds. Peak LED transfer 5,228 µs, 92 PCM underruns. Audible quality in this combined run was not independently established. |
| Native engine | Automated tests and simulation | See [fresh native results](../evidence/native.txt). The five-game checksum run is an integration smoke test. |
| Portability | Inspection | The portable component and native simulator share engine and game sources. Historical target builds included controller-only, RMT+A2DP and SPI+A2DP variants. |

The retained [controller](../evidence/controller.txt) and
[A2DP](../evidence/a2dp.txt) captures are sanitized text. The original workspace
report summarized the GPIO23 and combined-play logs, but those temporary logs
and exact play-build overlay were unavailable during packaging. The bundled
stock source and reproduction steps preserve the implemented mechanics and
drivers. They do not reconstruct an identical historical image byte for byte.

## Failure analysis

Bluedroid only computes the SBC frame length on its first encode. Before
priming, A2DP displayed a connected stream without any RTP packets. Priming
with silence let the sender start. Encoding then revealed a main task stack
overflow. The stock firmware now uses an 8 KiB main stack and BTstack-owned
scratch buffers. During the LED-disabled audible run, peak stereo PCM block
generation time was 1,468 µs, minimum internal heap was 83,656 bytes, and the
minimum remaining Bluetooth and PCM task stacks were 4,808 and 3,128 bytes.

## Outstanding verification

Physical strip length, GRB order, electrical current draw, long-run stability,
smooth combined audio, two physical controllers, 44.1 kHz negotiation,
and end-to-end input-to-light and audio latency remain unverified. The
other four titles ran in native smoke tests. They have no recorded
physical play session. Queue wait and accepted packet counts measure local
paths, while visible and audible observations establish what the operator
actually experienced.

## Local ESP32 compile during Scroll preparation

On 2026-12-14 the stock controller image and the SPI+A2DP compile-only image
built successfully from the packaged source using ESP-IDF 5.4.2, Bluepad32
4.2.0, its patched BTstack pin and espressif/led_strip 3.0.3. The app images
were 681,952 and 769,632 bytes respectively in a 1,536,000-byte factory
partition. The feature build enabled SPI, WS2812 timing, GRB and A2DP while
leaving the GPIO, pixel count and sink address unset. No image from these
two builds was flashed. The build outputs are outside this source package.
