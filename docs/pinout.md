# TheMoonFarm Pinout

Single source of truth for ESP32 GPIO assignments. This file exists because firmware (`src/app/BoardConfig.h`) and
hardware (`hardware/TheMoonFarm-KiCad/`) are separate artifacts that can silently drift apart — that already happened
once (`CLOCK_RST` was wired to the wrong GPIO in the schematic; see git history for the fix). Whenever a pin changes
on either side, update this file **and** resolve the other side in the same task. Don't leave "✅ verified" rows stale.

Status legend:
- ✅ verified — GPIO number cross-checked between `BoardConfig.h` and the KiCad schematic net it lands on.
- ⚠️ open — cross-checked as far as tooling allows, but something (active level, physical role, sensor placement)
  still needs a human to confirm against the real board.

## Display (I2C, level-shifted 5V side via `hardware/TheMoonFarm-KiCad/level_shifter_5_3_3.kicad_sch`)

| GPIO | `BoardConfig` constant | Schematic net (ESP32 side) | Status |
|------|-------------------------|------------------------------|--------|
| 21   | `displaySdaPin`         | `DISPLAY_I2C_SDA_LV`         | ✅ |
| 22   | `displaySclPin`         | `DISPLAY_I2C_SCL_LV`         | ✅ |

## Relays (`hardware/TheMoonFarm-KiCad/relay_control.kicad_sch`)

| GPIO | `BoardConfig` constant | Schematic net | Status |
|------|-------------------------|----------------|--------|
| 18   | `pumpRelayPin`          | `PUMP_RELAY_CONTROL`   | ✅ GPIO verified |
| 19   | `lampRelayPin`          | `LAMP_RELAY_CONTROL`   | ✅ GPIO verified |
| 23   | `humidifierRelayPin`    | `HUMID_RELAY_CONTROL`  | ✅ GPIO verified |

⚠️ **Open: active level.** `BoardConfig::relayOnLevel = HIGH` / `relayOffLevel = LOW`, but `AGENTS.md`'s Hardware
Control section currently says the opposite (`relayLevel_(true)` returns `LOW`). One of the two is stale. Needs a
physical check (e.g. via the Testing screen: does the relay actually energize when a channel is commanded on?)
before either side is "corrected." Until resolved, don't trust either description blindly — check the live
`BoardConfig.h` value and verify on hardware.

## Fans (`hardware/TheMoonFarm-KiCad/fan-controller.kicad_sch`)

| GPIO | `BoardConfig` constant | Schematic net | Status |
|------|-------------------------|----------------|--------|
| 4    | `fanIntakePwmPin`   | `ESP32_PWM_FAN_1_INTAKE`   | ✅ |
| 13   | `fanIntakeTachPin`  | `ESP32_TACHO_FAN_1_INTAKE` | ✅ |
| 27   | `fanExhaustPwmPin`  | `ESP32_PWM_FAN_2_EXHAUST`  | ✅ |
| 14   | `fanExhaustTachPin` | `ESP32_TACHO_FAN_2_EXHAUST`| ✅ |

Fixed: the `FAN_1` tach net and the `FAN_2` PWM net previously had inconsistent intake/exhaust text (self-contradicting
the other net on the same physical connector) even though the GPIO wiring was already correct and functionally
verified. Net label text corrected to match; no GPIO/wiring change was needed.

## DHT sensors

| GPIO | `BoardConfig` constant | Schematic net | Status |
|------|-------------------------|----------------|--------|
| 25   | `dhtPlantPin`   | `DHT_2` | ✅ |
| 26   | `dhtIntakePin`  | `DHT_1` | ✅ |

Confirmed working as-is on the current board/firmware (project owner confirmation), i.e. the DHT wired to GPIO26 is
physically in the intake duct and the one on GPIO25 is in the plant zone.

## Soil moisture sensor (`hardware/TheMoonFarm-KiCad/soil_sensor_power_control.kicad_sch`)

| GPIO | `BoardConfig` constant | Schematic net | Status |
|------|-------------------------|----------------|--------|
| 32   | `soilSensorPowerEnablePin` | `SOIL_SENSOR_PWR_EN` | ✅ |
| 33   | `soilSensorAnalogPin`      | `SOIL_SENSOR_A0`     | ✅ |

## External RTC — DS1302, 3-wire

| GPIO | `BoardConfig` constant | Schematic net | Status |
|------|-------------------------|----------------|--------|
| 5    | `clockResetPin` | `CLOCK_RST`   | ✅ Fixed — was wired to GPIO2 (an ESP32 boot-strapping pin) until corrected. |
| 16   | `clockSclkPin`  | `CLOCK_SCLK`  | ✅ |
| 17   | `clockIoPin`    | `CLOCK_IO`    | ✅ |

## Buttons

| GPIO | `BoardConfig` constant | Schematic net | Status |
|------|-------------------------|----------------|--------|
| 34   | `btnConfirmPin` | `BTN_2` | ✅ |
| 35   | `btnCancelPin`  | `BTN_4` | ✅ |
| 36   | `btnDownPin`    | `BTN_3` | ✅ |
| 39   | `btnUpPin`      | `BTN_1` | ✅ |

Confirmed working as-is on the current board/firmware (project owner confirmation) — the schematic's own `BTN_1`..
`BTN_4` numbering lines up correctly with `BoardConfig.h`'s role assignment.

## Not GPIO pins (board-level constants, not part of this cross-check)

- `lcdAddress = 0x27` — I2C address, not a pin.
- `i2cClockHz`, `fanPwmFrequencyHz`, `fanPwmResolutionBits`, `intakeFanPwmChannel`, `exhaustFanPwmChannel`,
  `fanPulsesPerRevolution` — timing/config constants in `BoardConfig.h`, no schematic net to cross-check.
