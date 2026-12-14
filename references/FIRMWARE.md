# Original ESP32 firmware

## Reproduce the build

Use Espressif ESP-IDF **v5.4.2**, release commit
`f5c3654a1c2d2a01f7f67def7a0dc48e691f63c0`. Bluepad32 **4.2.0** uses commit
`6efa7123fe8badf5a40ad1205743a80b31c00ea4` and vendors BTstack **1.6.2** at
`5d4d8cc7b1d35a90bbd6d5ffd2d3050b2bfc861c`. Apply the patch carried by this
Bluepad32 tag. The IDF component manager locks Espressif `led_strip` to **3.0.3**.
The firmware uses the ESP32 VHCI controller with BTstack as its only host stack.
[ESP-IDF setup](https://docs.espressif.com/projects/esp-idf/en/v5.4.2/esp32/get-started/index.html)
[Bluepad32 release](https://github.com/ricardoquesada/bluepad32/releases/tag/4.2.0)
[LED component](https://components.espressif.com/components/espressif/led_strip/versions/3.0.3/readme)

From a clean environment with CMake 3.x, Git and Python, set the paths for your checkout:

```sh
git clone --branch v5.4.2 --recursive https://github.com/espressif/esp-idf.git "$IDF_CHECKOUT"
git clone --branch 4.2.0 --recursive https://github.com/ricardoquesada/bluepad32.git "$BLUEPAD32_ROOT"
export BLUEPAD32_ROOT
(cd "$IDF_CHECKOUT" && ./install.sh esp32)
. "$IDF_CHECKOUT/export.sh"
(
  cd "$BLUEPAD32_ROOT/external/btstack"
  git apply ../patches/*.patch
  cd port/esp32
  IDF_PATH="$BLUEPAD32_ROOT/src" python3 integrate_btstack.py
)
BUILD_ROOT="$(mktemp -d)"
cp -R "$LINECORE_CHECKOUT" "$BUILD_ROOT/linecore"
cd "$BUILD_RO../linecore/firmware"
idf.py -B "$BUILD_ROOT/build" -D "SDKCONFIG=$BUILD_ROOT/sdkconfig" set-target esp32
idf.py -B "$BUILD_ROOT/build" build
idf.py -B "$BUILD_ROOT/build" size
```

`IDF_CHECKOUT` and `BLUEPAD32_ROOT` are absolute paths to fresh dependency
checkouts. `LINECORE_CHECKOUT` points to the directory containing the portable
`CMakeLists.txt` and `firmware/`. In this Scroll, set it to the absolute path
of the [engine directory](../linecore/CMakeLists.txt). The default image leaves LED and A2DP output
disabled. Confirm the adapter and board before using the following commands.
Use the serial-by-ID path for your verified board as `PORT`.

```sh
esptool.py --chip esp32 --port "$PORT" flash_id
idf.py -B "$BUILD_ROOT/build" -p "$PORT" flash
idf.py -B "$BUILD_ROOT/build" -p "$PORT" monitor
```

## Controller and console

Put a supported controller in pairing mode. The firmware retains pairing keys
and keeps a controller's preferred seat by Bluetooth address while the firmware
is running and the seat is available. Connect the second controller to fill the second seat. Presence of
the rumble callback enables a short connection pulse. The primary controller's
system button toggles discovery when the controller and parser expose it.
Incoming connections remain enabled. The adapter timestamps normalized reports
and releases controls on disconnect. The report queue carries at most 32 reports.
Overflow discards queued samples, releases both seats, then applies the latest
report. The USB debug console is disabled; the serial port still emits logs.

Left/Right select a game in the menu. A launches it. Up/Down adjust brightness.
X toggles the Pong AI opponent. Y toggles a shared pad. In shared mode, RB acts
as player two's A button and the right stick moves player two. Start pauses or
resumes. A restarts from pause and B returns to the menu. Select toggles blackout.
Brightness is saved to NVS after a delay and clamped to 8/255 at boot.

## Confirm the strip before enabling output

Record the manufacturer's model and timing, voltage, LED count, RGB byte order,
ESP32 output GPIO, wiring, strip current and power supply rating. Leave output
disabled until all values are confirmed. The present driver supports RGB
WS2812 and SK6812 timing with RGB or GRB order. It excludes GPIOs 6–11, which
are commonly connected to flash. Check your board pinout for other reserved and
strapping pins. Select the backend and enter the confirmed settings in
`idf.py menuconfig` under **LineCore confirmed strip configuration**.

Use a suitable external strip supply, size its wiring and protection for the
installation, and tie the controller, level shifter and strip grounds together.
Use a suitable logic-level shifter when the strip's data input requires it.
Follow the strip supplier's decoupling and data-line recommendations. Fuse or
current-limit the power feed for the wire and supply rating. Check polarity and
prevent backfeeding before connecting power. Begin with a short, verified strip
and a current-limited supply. The firmware’s current model scales RGB values
using confirmed idle and per-channel estimates. Blackout sends zero RGB
values, and the strip still draws idle current. A failed transfer can leave the
previous frame displayed. Electrical protection and a physical power disconnect
remain necessary. [Espressif LED driver and timing notes](https://components.espressif.com/components/espressif/led_strip/versions/3.0.3/readme) [Adafruit wiring and power practices](https://learn.adafruit.com/adafruit-neopixel-uberguide/best-practices)

The LED task owns the device and transmits a black frame on initialization. The
game task offers a newest-frame mailbox at up to 30 FPS, with a frame requested
on blackout changes. Classic ESP32 RMT uses non-DMA transfers and can suffer
from interrupt contention. SPI mode uses a dedicated SPI2 bus with DMA for
compatible clockless strips. Measure the actual transmission duration before
raising the output rate. [Espressif RMT FAQ](https://docs.espressif.com/projects/esp-faq/en/latest/software-framework/peripherals/rmt.html)

## Experimental Bluetooth audio

Enable **LineCore Bluetooth audio** and supply the confirmed Classic Bluetooth
address of the A2DP sink. With the sink in pairing mode, press LB+RB together
on player one's controller to connect or disconnect. A sink must negotiate SBC
at 44.1 or 48 kHz with the advertised stereo mode. The PCM owner emits 128-frame
blocks into a six-block queue. BTstack encodes SBC on its own run loop and
inserts silence on underrun. Games post bounded audio effect commands. In the
menu, individual LB/RB presses adjust Hero's timing offset in 1/120-second
steps across ±500 ms. For a delayed sink, reduce the offset to move the visual
hit window later. Offset persistence and automatic calibration are pending.
A2DP discovery, AVRCP, automatic speaker reconnect and gameplay-triggered rumble
are pending. For an audible connection check, enable **Play quiet test tones after A2DP
connects**. It plays three short tones independently of the current game,
starting roughly 0.75 seconds into the stream. The serial log reports SBC
sample rate, accepted RTP submissions, transport errors, and the number of
encoded blocks containing a PCM signal. These counters measure the ESP32
sender. Confirm playback at the sink separately.

## Bench verification

1. Monitor the default image with LED output disabled. Pair, disconnect and
   reconnect each controller. Check both player seats, simultaneous input and
   shared-pad mapping.
2. With the confirmed wiring and electrical limits, test a short strip at boot
   brightness and check RGB order. Check blackout from idle and during motion.
   Time the line with a logic analyzer. Repeat with the RMT and dedicated SPI
   backends before extending the strip.
3. Enable optional A2DP. Connect the sink, engage two gamepads and exercise game
   effects, rhythm cues and reconnection while updating LEDs. Compare frame
   errors, audio underruns, input-queue wait, task stack watermarks and free and
   largest internal heap over a sustained session. For end-to-end latency,
   record a controller input marker and the LED or speaker output on a common
   acquisition clock. Queue wait alone measures one portion of that path.
4. Save the firmware revision, sdkconfig, serial log, board, strip, controllers,
   speaker and run length with each result. See [validation](VALIDATION.md).

## Licensing

ESP-IDF, Bluepad32 and espressif/led_strip have Apache-2.0 project licenses.
Retain applicable dependency notices and review embedded third-party material.
BTstack's pinned license grants rights for personal, non-commercial benefit
subject to its terms. Contact BlueKitchen for commercial licensing before
planning commercial use or distribution. The owner retains the decision on
LineCore's distribution license. [BTstack license at the pinned revision](https://github.com/bluekitchen/btstack/blob/5d4d8cc7b1d35a90bbd6d5ffd2d3050b2bfc861c/LICENSE)

## Reproduce the bench configuration

| Connection or setting | Recorded bench value |
| --- | --- |
| Board | ESP32 DevKit V1, ESP32-D0WD-V3 rev. 3.1, dual core, 4 MB |
| Strip | Addressable RGB strip on an ARGB-style 3-pin connector, exact part unknown |
| Signal | GPIO23 to strip DATA, common ground with the external 5 V strip supply, as confirmed by the operator |
| Initial visible probe | RMT, WS2812 timing, 60 slots sent, first slot RGB 2/2/2 for eight seconds |
| Combined game build | SPI2 DMA, WS2812 timing, experimental GRB and 60 slots, RGB channels capped at 8/255 |
| Input | Sony DualShock 4, player one; Pong AI on the opposite side |
| Audio | Samsung Soundbar A6-Series, Classic Bluetooth A2DP Sink, SBC stereo at 48 kHz |

`60` was the transmitted frame length. Actual strip length, verified RGB order,
available current and presence of a level shifter were not recorded. Select
your own verified `GPIO`, `PIXELS`, `MODEL`, `ORDER`, `BUDGET_MA`, `IDLE_MA`
and `CHANNEL_MA` using [Kconfig](../linecore/firmware/main/Kconfig.projbuild).
Use the ESP-IDF menu **LineCore confirmed strip configuration**. The stock
driver refuses an incomplete configuration. Choose SPI2 only when dedicated
to the strip. Use the strip manufacturer's data to set the current model.

For a functional reproduction, first pair the DualShock 4 in the controller
build, then enable LED output on the verified strip and start Pong with the
cross button. Hit the cross button in the left response zone. Press Options,
then cross, to restart. Press Share to toggle blackout. Confirm sound with
the LED output dark, then repeat with the strip active. Enter the local
soundbar address through menuconfig. Use L1+R1 to request the stream. The
bench play image added automatic connection on player-one arrival, a
cross-button launch gate, an 8/255 channel ceiling and ten-minute blackout.
Those temporary conveniences are not in the stock source. The stock build
offers manual connection, manual blackout and estimated-current limiting.
