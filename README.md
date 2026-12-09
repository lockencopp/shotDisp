# shotDisp

`shotDisp` is a Bluetooth Low Energy shot-timer display for an Adafruit
MatrixPortal S3 and a 64 x 32 HUB75 RGB LED matrix. It reconnects to its last
supported timer at startup, or scans for a timer when requested, then displays
shot count and elapsed time on the matrix.

Supported timers:

- SpecialPie SP M1A2, advertised as `SP M1A2...`
- Shooters Global timers, advertised as `SG-SST...`
- Double Alpha Academy EDGE timers, advertised as `EDGE` plus six digits
- AMG Lab Commander, advertised as `AMG Lab...` (custom PCB firmware only)

The project uses PlatformIO, Arduino, Adafruit Protomatter, and NimBLE-Arduino.
A user manual is in [docs/user_manual.html](docs/user_manual.html) (German:
[docs/user_manual_de.html](docs/user_manual_de.html)); export it to
PDF with `docs\export_pdf.bat` (requires [WeasyPrint](https://doc.courtbouillon.org/weasyprint/stable/first_steps.html#installation)
and its native dependencies). To export the German version, run
`docs\export_pdf.bat docs\user_manual_de.html docs\user_manual_de.pdf`.
The PDF export adds page numbers to the table of contents and page footers.
On Windows, if WeasyPrint cannot find its native libraries, set
`WEASYPRINT_DLL_DIRECTORIES` to the directory containing the Pango DLLs, for example
`set "WEASYPRINT_DLL_DIRECTORIES=C:\Program Files\Inkscape\bin"` in Command Prompt
if Inkscape is installed there.

## Features

- Scan for supported BLE shot timers with the MatrixPortal S3 `UP` button.
- Save the last successful timer address and try it for 3 seconds at startup.
- On the custom PCB, reconnect to the last timer after a runtime disconnect.
- Display connection, scan, failure, running, and stopped states.
- Display shot count in a small 5-column font and elapsed time in a 9-column
  font with a slashed zero (custom PCB firmware; see [Fonts](#fonts)).
- Configure a static SpecialPie or EDGE countdown with MatrixPortal `UP` and `DOWN`.
- Flash elapsed time red for 200 ms after each detected shot.
- Show a red border around the final result when timer stops.
- Decode Shooters Global armed/countdown packets and show remaining countdown.
- Subscribe to Shooters Global rich event stream when available, which provides
  timer shot count directly.
- Initialize Double Alpha EDGE event streaming with its required hello and
   periodic status poll.
- Decode AMG Lab Commander start, shot, and stop notifications (custom PCB
  firmware only; needs BLE push enabled on the timer).

## Hardware

Required hardware:

- Adafruit MatrixPortal S3.
- 64 x 32 HUB75 RGB LED matrix, 1/16 scan (default) or 1/8 scan (see
  [Panel configuration](#panel-configuration)).
- USB cable for power, upload, and serial monitoring.
- Supported Bluetooth LE shot timer.

Firmware uses MatrixPortal S3's built-in `UP` button for scanning and its
`UP` and `DOWN` buttons to configure a connected SpecialPie or EDGE countdown. The
matrix pin assignments are defined in [src/main.cpp](src/main.cpp) and match
the MatrixPortal S3 wiring:

```cpp
uint8_t rgbPins[]  = {42, 41, 40, 38, 39, 37};
uint8_t addrPins[] = {45, 36, 48, 35, 21};
uint8_t clockPin   = 2;
uint8_t latchPin   = 47;
uint8_t oePin      = 14;
```

Use a stable 5 V supply sized for the connected LED matrix. Matrix current can
exceed USB power capability at high brightness or bright full-screen content.

On the custom PCB, powering from a USB port made the display sluggish or
unreliable, while a wall supply worked. A brownout was confirmed in the font
test at full brightness. Use an external 5 V supply for normal operation.
The supply must be rated for at least 1 A; a weaker supply makes the display
flicker or react sluggishly.

## Setup

1. Install [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html)
   or PlatformIO IDE for VS Code.
2. Open this project folder in PlatformIO.
3. Connect the MatrixPortal S3 through USB.
4. Build firmware:

   ```powershell
   platformio run
   ```

5. Upload firmware:

   ```powershell
   platformio run --target upload
   ```

6. Open serial monitor at 115200 baud:

   ```powershell
   platformio device monitor
   ```

`platformio.ini` defines the Arduino environments and required libraries. It
pins pioarduino's Espressif32 platform to 55.03.311 (Arduino 3 / ESP-IDF 5):
Protomatter 1.7.1 does not build with the ESP-IDF 6 headers in newer releases.

| Environment | Hardware | Source |
|---|---|---|
| `adafruit_matrixportal_esp32s3` | Adafruit MatrixPortal S3 | [src/main.cpp](src/main.cpp) |
| `custom_pcb_s3_n16r8` | Custom PCB, ESP32-S3-WROOM-1U-N16R8 | [src/main_custom.cpp](src/main_custom.cpp) |

Select one with `-e`, for example `platformio run -e custom_pcb_s3_n16r8`.
Each environment uses `build_src_filter` to exclude the other environment's
`main` file.

## Custom PCB

[MatrixPortalS3_custom.net](MatrixPortalS3_custom.net) is the KiCad netlist of
the custom board. Pin assignments in [src/main_custom.cpp](src/main_custom.cpp)
are verified against it:

```cpp
uint8_t rgbPins[]  = {42, 41, 40, 38, 39, 37};  // R1, G1, B1, R2, G2, B2
uint8_t addrPins[] = {36, 35, 45, 48, 21};      // A, B, C, D, E
uint8_t clockPin   = 2;
uint8_t latchPin   = 47;
uint8_t oePin      = 14;
// BTN_UP = GPIO6, BTN_DOWN = GPIO7
```

Notes:

- GPIO35, 36 and 37 are octal PSRAM lines on the N16R8 module. The custom
  board uses them for matrix signals, so PSRAM must stay disabled. The
  environment sets `board_build.arduino.memory_type = qio_qspi` and does not
  define `BOARD_HAS_PSRAM`. Firmware does not use PSRAM.
- The environment sets 16 MB flash, `default_16MB.csv` partitions, and USB CDC
  on boot (`ARDUINO_USB_MODE=1`, `ARDUINO_USB_CDC_ON_BOOT=1`).
- `PIN_BUTTON_UP=6` and `PIN_BUTTON_DOWN=7` are passed as build flags.
- GPIO45 is a strapping pin. It connects through level shifter U4.
- `main_custom.cpp` has custom pin assignments and behavior that differs from
  `main.cpp`, including automatic reconnection after a runtime disconnect.

## Use

1. Power MatrixPortal and timer.
2. If a timer was connected before, MatrixPortal shows `SCAN` and tries its
   saved address for 3 seconds.
3. On successful connection, matrix shows `CONN`.
4. If no saved timer exists, matrix shows `IDLE`. If saved connection fails,
   matrix shows `FAIL`.
5. Press MatrixPortal `UP` to scan for a supported timer for up to 10 seconds.
6. Start timer normally. Matrix switches to run display when timer starts.

With a connected SpecialPie or EDGE timer, press `UP` or `DOWN` to change the
static countdown in one-second increments. The display shows `READY` and
configured time. When the timer reports start (SpecialPie start message, EDGE
ARMED event), the display starts the configured local countdown. EDGE switches
to the run display at its GO event. At `0` the `READY` line disappears and only
`0.0` remains; no countdown is shown when the configured value is `0`. This
`READY` behavior is currently in `main_custom.cpp` only.

During a run, display has two lines:

- Top: shot number, for example `#3`.
- Bottom: elapsed shot time, for example `12.45`. Its decimal point stays in
   a fixed column; values support up to `999.99`.

Elapsed time is device-reported. Firmware does not generate a local timer,
which prevents drift from timer's real timing.

When timer stops, final shot/time remain visible with a red border. On BLE
disconnect, matrix returns to `IDLE`.

On the custom PCB, after a successful connection during the current runtime,
the display automatically tries to reconnect to that timer while in `IDLE`.
The first attempt may start immediately. After a failed attempt, the display
waits 10 seconds before trying again. Each BLE connection attempt uses a
3-second timeout; pairing and service discovery may take longer. If the
startup connection fails before any successful connection in the current
runtime, press `UP` to scan.

### Display states

| Screen | Color | Meaning |
| --- | --- | --- |
| `IDLE` | Blue | Ready to scan. |
| `SCAN` | Yellow | Searching for a supported timer or reconnecting on the custom PCB. |
| `CONN` | Green | Connected; waiting for timer event. |
| `READY` plus time | Yellow | Shooters Global countdown active or configured SpecialPie or EDGE countdown. `READY` disappears at `0.0`. |
| Shot/time | Green | Timer running. |
| Shot/time | Red flash | New shot received. |
| Red border | Red | Timer stopped. On EDGE (custom PCB), also shown while the timer is muted and removed on unmute. |
| `FAIL` | Red | Connection, pairing, service, or subscription failed. |

## Timer support

### SpecialPie SP M1A2

Firmware scans for device names containing `SP M1A2`. It subscribes to:

| Service | Characteristic | Purpose |
| --- | --- | --- |
| `0000fff0-0000-1000-8000-00805f9b34fb` | `0000fff1-0000-1000-8000-00805f9b34fb` | Timer events |

Decoded events:

| Type | Meaning | Display action |
| --- | --- | --- |
| `0x34` | Timer start | Reset shots/time; show run display. |
| `0x36` | Shot detected | Update count and elapsed time. |
| `0x18` | Timer stop | Preserve result; draw red border. |

The firmware also attempts to read and print firmware version from the timer's
information service when available.

### Shooters Global SG-SST

Firmware scans for device names beginning with `SG-SST`. These timers require
BLE security pairing/bonding. The display initiates pairing after BLE
connection with `secureConnection(60000)` and enables bonding in NimBLE.

Confirm pairing on timer display when it requests confirmation. A failed or
unconfirmed pairing produces `FAIL`.

Firmware subscribes to primary event stream:

| Service | Characteristic | Purpose |
| --- | --- | --- |
| `0000ffe0-0000-1000-8000-00805f9b34fb` | `0000ffe1-0000-1000-8000-00805f9b34fb` | Countdown, start, shot, stop events |

It also tries to subscribe to optional rich shot stream:

| Service | Characteristic | Purpose |
| --- | --- | --- |
| `7520ffff-14d2-4cda-8b6b-697c554c9311` | `75200001-14d2-4cda-8b6b-697c554c9311` | Shot count and elapsed time |

Decoded primary events:

| Type | Meaning | Display action |
| --- | --- | --- |
| `0x00` | Armed/countdown | Read delay byte at offset 8 as deciseconds; show `READY` and remaining time. |
| `0x24` | GO/start signal | Reset shots/time; show run display. |
| `0x04` | Shot detected | Update elapsed time; increment local count only when rich stream unavailable. |
| `0x01` | Stop | Preserve result; draw red border. |

Rich `0x04` events provide 1-based shot count and elapsed milliseconds.

### Double Alpha Academy EDGE

Firmware scans for advertised names beginning with `EDGE`; the timer does not
require pairing. It requests BLE MTU 517 before connection, subscribes with
indications enabled, sends the required hello, and polls timer status every
1.5 seconds. Although the characteristic advertises indications, EDGE sends
event data as notifications; NimBLE receives these through the indication
subscription.

| Service | Characteristic | Purpose |
| --- | --- | --- |
| `0x8018` | `0x8022` | CRC-protected requests, replies, and event stream |

All outgoing requests use CRC-16/XMODEM, with low CRC byte first. Firmware
sends `20 70 01 0b` as the hello request and `15` for status polls. It does
not send remote control commands or settings writes.

Decoded unsolicited `0x1f` events:

| Event | Meaning | Display action |
| --- | --- | --- |
| ARMED (`0x01`) | Timer starts its delay | Start configured local countdown, as for SpecialPie. Ignored within 1 s after STOP, when the timer sends ARMED for the next string. |
| GO (`0x02`) | Start beep | Reset shots/time; show run display. |
| STOP (`0x05`) | String ended | Preserve result; draw red border. |
| Shot time (`0x05` TLV) | Centiseconds since GO | Update shot count and elapsed time. |

EDGE does not transmit selected delay before GO. Like SpecialPie, set the
countdown manually with `UP` and `DOWN` to match the timer's delay. GO always
ends the countdown and starts the running display.

The following EDGE behavior is in `main_custom.cpp` only:

- After the hello, firmware waits 100 ms and sends a stop command
  (`17 0f 01 03`), which may enable event streaming.
- The timer button can mute instead of stop. MUTE (`0x03`) draws the red
  border like STOP; UNMUTE (`0x04`) removes it and returns to the run display.

**Connect the timer to the official Double Alpha app once before first use.**
Some units send no events until the app has connected at least once, and a
freshly reset unit may ignore the hello. Disconnect the app before connecting
the display, because the timer accepts one connection at a time.

### AMG Lab Commander

Supported in `main_custom.cpp` only. Firmware scans for names beginning with
`AMG Lab`. The timer does not require pairing and uses the Nordic UART service;
firmware only subscribes and never writes.

| Service | Characteristic | Purpose |
| --- | --- | --- |
| `6e400001-b5a3-f393-e0a9-e50e24dcca9e` | `6e400003-b5a3-f393-e0a9-e50e24dcca9e` | UART TX notifications |

**Enable BLE push on the timer.** It is off by default and the timer sends no
events without it. Turn the timer on while holding `M` to reach the advanced
menu, then enable BLE push.

Decoded 14-byte notifications:

| Bytes | Meaning | Display action |
| --- | --- | --- |
| `01 05` | Start, sent at the beep | Reset shots/time; show run display. |
| `01 03` | Shot | Byte 2 is the shot number; bytes 4-5 are big-endian centiseconds. Update count and elapsed time. |
| `01 08` | Stop | Preserve result; draw red border. |

The start message arrives at the beep and no delay is reported, so AMG has no
countdown, and `UP` and `DOWN` do nothing while it is connected.

## Serial diagnostics

All BLE events are printed to serial at 115200 baud. Expected messages include:

```text
[BTN] Up pressed, starting BLE scan
[BLE] found timer: SG-SST...
[BLE] connect() succeeded
[BLE] rich shot stream subscribed
[BLE] COUNTDOWN 4.0s
[BLE] TIMER START
[BLE] SHOT #1  3.37s
[BLE] TIMER STOP
```

Raw notification bytes are also logged. Use these logs when validating a new
timer firmware version or investigating malformed frames.

## Panel configuration

Panels differ in scan type and color channel order. Set these defines in
`build_flags` in `platformio.ini`:

| Define | Default | Values |
| --- | --- | --- |
| `PANEL_MAPPING` | `0` | `0` = 1/16 scan. `1`-`4` = 1/8 scan group layouts. |
| `PANEL_MIRROR_X` | `0` | `1` mirrors x inside each 64 px group (1/8 scan only). |
| `PANEL_COLOR_ORDER` | `1` | Channel order the panel expects: `0` RGB, `1` RBG, `2` GRB, `3` GBR, `4` BRG, `5` BGR. |

A 1/8 scan panel is driven as a 128 x 16 panel with 3 address lines, and a
wrapper remaps the 64 x 32 image onto it. The E address jumper on the
MatrixPortal S3 does not matter for 1/8 scan. If text is scrambled, try
`PANEL_MAPPING` 1 to 4, then repeat with `PANEL_MIRROR_X=1`. If colors are
wrong, try other `PANEL_COLOR_ORDER` values.

Example for a 1/8 scan panel with RGB order:

```ini
build_flags =
	-DPANEL_MAPPING=1
	-DPANEL_MIRROR_X=0
	-DPANEL_COLOR_ORDER=0
```

## Fonts

`src/main_custom.cpp` draws numbers with two bitmap fonts. `src/main.cpp` still
uses the earlier single font.

| Font | Glyph | Draw scale | Used for |
| --- | --- | --- | --- |
| `FONT1` | 5 columns x 7 rows | 1 px x 1 px per bit | Shot counter, including `#` |
| `FONT2` | 9 columns x 7 rows, 2 px strokes, slashed zero | 1 px wide x 2 px tall per bit | Timer and countdown |

Each glyph is 7 rows of bits with the most significant bit leftmost, stored in
`font1Digits` and `font2Digits`. For example `0x0E` is `01110`, which lights
the middle three of five columns. Entry 10 of `font1Digits` is `#`.

`FONT2` advances 11 px per digit, so right-aligned times keep the decimal point
in a fixed column. The countdown is aligned to the same decimal column.

### Font test

[src/fonts.h](src/fonts.h) holds the same glyphs as readable `X` and `.`
pictures. The `font_width_test` environment shows `FONT1` at 2 x 2 scale (top,
green) above `FONT2` (bottom, yellow):

```powershell
platformio run -e font_width_test --target upload
```

`UP` and `DOWN` switch test patterns. The test runs at half brightness because
dense patterns such as `000.00` browned out on USB power. The hex tables in
`main_custom.cpp` are not generated from `fonts.h`; update both when changing a
glyph.

## Troubleshooting

### No timer found

- After `FAIL`, press `UP` to scan for a new timer.
- Ensure timer is powered on and Bluetooth advertising is active.
- Check advertised name starts with `SP M1A2`, `SG-SST`, or `AMG Lab`.
- Check advertised name starts with `EDGE` plus six digits for Double Alpha.
- Keep timer close to MatrixPortal during scan.
- Watch serial output to verify scan starts and device is discovered.

### Shooters Global pairing fails

- Confirm pairing code on timer display before 60-second security timeout.
- Remove any previous pairing on the timer if it remains associated with a
  different central device.
- Reboot MatrixPortal and timer, then scan again.
- Check serial output for `[BLE] pairing failed`.

### Matrix shows `FAIL`

Connection succeeded only when expected BLE service and notification
characteristic exist. `FAIL` can indicate unsupported timer firmware, pairing
failure, unavailable event service, or notification subscription failure.

### Build fails

Run build from project root, where [platformio.ini](platformio.ini) exists:

```powershell
platformio run
```

PlatformIO downloads board platform and declared libraries during first build.
Internet access is required for initial dependency installation.

## Project layout

```text
shotDisp/
├── platformio.ini       PlatformIO environments, framework, libraries, monitor settings
├── MatrixPortalS3_custom.net  KiCad netlist of custom PCB
├── src/
│   ├── main.cpp         MatrixPortal S3: matrix rendering, BLE scan, connection, protocol decoding
│   ├── main_custom.cpp  Custom PCB variant with its own pinout and the font1/font2 bitmap fonts
│   ├── fonts.h          font1/font2 as readable X/. pictures (font test only)
│   └── font_width_test.cpp  Font comparison firmware for the `font_width_test` environment
├── include/             Optional project headers
├── docs/
│   ├── user_manual.html User manual
│   ├── user_manual_de.html German user manual
│   ├── manual_pdf.css   PDF table of contents and page numbering
│   └── export_pdf.bat   Exports the manual to PDF with WeasyPrint
├── lib/                 Optional private libraries
└── test/                PlatformIO unit tests
```

## Limitations

- Scan stops after first matching advertised timer.
- Only one timer can be connected at once.
- SpecialPie countdown is locally timed from its timer-start notification,
   because SpecialPie does not transmit countdown events.
- Double Alpha EDGE does not report its selected delay before GO. Set the
  countdown manually; for random delay it cannot be exact.
- AMG Lab Commander sends its start message at the beep, so it has no
  countdown.
- Countdown reflects receipt time of armed packet; BLE transport latency can
  cause a small visual offset from timer's physical countdown.
- No timer settings are configured over BLE.
- Firmware does not currently validate Shooters Global CRC16 fields.
- The MatrixPortal S3 firmware does not automatically reconnect after a timer
  disconnects; press `UP` to scan again.

## Development

Run a clean build when changing library versions or board configuration:

```powershell
platformio run --target clean
platformio run
```

Keep protocol decoding changes isolated in `handleSpecialPieFrame`,
`handleShootersGlobalFrame`, `handleShootersGlobalRichFrame`,
`handleDoubleAlphaFrame`, and `handleAmgFrame` in
[src/main.cpp](src/main.cpp). Build firmware before upload.