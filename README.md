# TheMoonFarm

Firmware + hardware for a self-built controlled grow-box: an ESP32 board driving a 16x2 LCD menu, DHT22 climate
sensors, PWM intake/exhaust fans with tach feedback, pump/humidifier/lamp relays, a powered soil moisture sensor, and
an external DS1302 real-time clock.

The project used to target an Arduino Mega with a planned Mega↔ESP32 serial split; it's now ESP32-only. A serial
text protocol survives as a **deprecated** debug interface — the planned long-term control surface is a network API
the ESP32 will expose for a future companion app (not built yet).

## Repo layout

- [`src/`](src/) — the firmware (C++ / Arduino framework, PlatformIO). Start at [`src/main.cpp`](src/main.cpp).
- [`hardware/TheMoonFarm-KiCad/`](hardware/TheMoonFarm-KiCad/) — the board's KiCad project (schematic, PCB,
  footprints, 3D models).
- [`docs/pinout.md`](docs/pinout.md) — ESP32 GPIO assignments, cross-checked between firmware and schematic. **Read
  this before touching a pin on either side** — some rows are still marked open, pending a physical check.
- [`docs/serial-api.md`](docs/serial-api.md) — the deprecated serial debug protocol.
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
- A few pin/wiring facts in `docs/pinout.md` are still open (relay active level, button role mapping, DHT sensor
  physical placement) — resolve those before assuming the docs are gospel on those specific points.
- Keep `docs/pinout.md` and `AGENTS.md` updated whenever behavior, state shape, or pin assignments change — they're
  living documents, not one-time notes.
