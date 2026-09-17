# TheMoonFarm Pinout

ESP32 GPIO assignments, matched between `src/app/BoardConfig.h` and the KiCad schematic
(`hardware/TheMoonFarm-KiCad/`). Update this table whenever a pin assignment changes on either side, and check both
before marking a change done.

## Display (I2C, level-shifted to 5V via `level_shifter_5_3_3.kicad_sch`)

| GPIO | `BoardConfig` constant | Schematic net |
|------|-------------------------|----------------|
| 21   | `displaySdaPin`         | `DISPLAY_I2C_SDA_LV` |
| 22   | `displaySclPin`         | `DISPLAY_I2C_SCL_LV` |

## Relays (`relay_control.kicad_sch`)

| GPIO | `BoardConfig` constant | Schematic net |
|------|-------------------------|----------------|
| 18   | `pumpRelayPin`          | `PUMP_RELAY_CONTROL`  |
| 19   | `lampRelayPin`          | `LAMP_RELAY_CONTROL`  |
| 23   | `humidifierRelayPin`    | `HUMID_RELAY_CONTROL` |

Active level: `relayOnLevel = HIGH` energizes the relay, `relayOffLevel = LOW` de-energizes it.

## Fans (`fan-controller.kicad_sch`)

| GPIO | `BoardConfig` constant | Schematic net |
|------|-------------------------|----------------|
| 4    | `fanIntakePwmPin`   | `ESP32_PWM_FAN_1_INTAKE`   |
| 13   | `fanIntakeTachPin`  | `ESP32_TACHO_FAN_1_INTAKE` |
| 27   | `fanExhaustPwmPin`  | `ESP32_PWM_FAN_2_EXHAUST`  |
| 14   | `fanExhaustTachPin` | `ESP32_TACHO_FAN_2_EXHAUST`|

## DHT sensors

| GPIO | `BoardConfig` constant | Schematic net | Location |
|------|-------------------------|----------------|----------|
| 25   | `dhtPlantPin`   | `DHT_2` | plant zone |
| 26   | `dhtIntakePin`  | `DHT_1` | intake duct |

## Soil moisture sensor (`soil_sensor_power_control.kicad_sch`)

| GPIO | `BoardConfig` constant | Schematic net |
|------|-------------------------|----------------|
| 32   | `soilSensorPowerEnablePin` | `SOIL_SENSOR_PWR_EN` |
| 33   | `soilSensorAnalogPin`      | `SOIL_SENSOR_A0`     |

## External RTC — DS1302, 3-wire

| GPIO | `BoardConfig` constant | Schematic net |
|------|-------------------------|----------------|
| 5    | `clockResetPin` | `CLOCK_RST`  |
| 16   | `clockSclkPin`  | `CLOCK_SCLK` |
| 17   | `clockIoPin`    | `CLOCK_IO`   |

GPIO0 and GPIO2 (ESP32 boot-strapping pins) are intentionally left unused by design.

## Buttons

| GPIO | `BoardConfig` constant | Schematic net |
|------|-------------------------|----------------|
| 34   | `btnConfirmPin` | `BTN_2` |
| 35   | `btnCancelPin`  | `BTN_4` |
| 36   | `btnDownPin`    | `BTN_3` |
| 39   | `btnUpPin`      | `BTN_1` |

Input-only ESP32 pins with no internal pull-up; firmware configures them as plain `INPUT` and expects external
pull-ups with active-low buttons.

## Not GPIO pins

- `lcdAddress = 0x27` — I2C address, not a pin.
- `i2cClockHz`, `fanPwmFrequencyHz`, `fanPwmResolutionBits`, `intakeFanPwmChannel`, `exhaustFanPwmChannel`,
  `fanPulsesPerRevolution` — timing/config constants in `BoardConfig.h`, no schematic net to cross-check.
