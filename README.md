# TheMoonFarm

Firmware + hardware for a self-built controlled grow-box: an ESP32 board driving a 16x2 LCD menu, DHT22 climate
sensors, PWM intake/exhaust fans with tach feedback, pump/humidifier/lamp relays, a powered soil moisture sensor, and
an external DS1302 real-time clock.

The control surface is a JSON WebSocket network API over Wi-Fi, for a separate companion app (Electron or web) not
hosted on the device itself — alongside, not replacing, the on-device LCD/button UI. Wi-Fi provisioning (captive
portal, resettable from the device UI) and the full control/telemetry protocol are implemented. Serial is a
plain read-only debug log stream, not a control interface.

## Repo layout

- [`src/`](src/) — the firmware (C++ / Arduino framework, PlatformIO). Start at [`src/main.cpp`](src/main.cpp).
- [`hardware/TheMoonFarm-KiCad/`](hardware/TheMoonFarm-KiCad/) — the board's KiCad project (schematic, PCB,
  footprints, 3D models).
- [`docs/pinout.md`](docs/pinout.md) — ESP32 GPIO assignments, matched between firmware and schematic. **Read this
  before touching a pin on either side.**
- [`docs/network-api.md`](docs/network-api.md) — the WebSocket control/telemetry protocol.
- [`AGENTS.md`](AGENTS.md) — detailed guide for coding agents working on this repo: architecture, state model,
  conventions, and rules for keeping docs in sync. Worth a skim for humans too if you want the full picture.

## Building

Requires [PlatformIO](https://platformio.org/) (`brew install platformio` on macOS).

```bash
pio run
```

Target is `esp32dev`, defined in [`platformio.ini`](platformio.ini). To flash, set `upload_port` there to your
board's serial port (varies by OS/USB-UART chip — e.g. `/dev/cu.usbserial-*` or `/dev/cu.SLAB_USBtoUART` on macOS,
`/dev/ttyUSB*` on Linux), then:

```bash
pio run -t upload
```

## Current status / caveats

- Temperature-driven fan control, schedule-driven lamp/pump control, and soil-moisture-driven watering are not
  implemented yet — see "Current Domain Design Intent" in `AGENTS.md`. The soil sensor currently only reads and logs.
- Keep `docs/pinout.md` and `AGENTS.md` updated whenever behavior, state shape, or pin assignments change — they're
  living documents, not one-time notes.
