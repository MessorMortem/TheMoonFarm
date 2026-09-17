# TheMoonFarm Serial API (Arduino <-> Host)

> **DEPRECATED.** This protocol is a legacy debug/bring-up interface only. The long-term control interface is a
> network API the ESP32 will expose for a future companion application (not implemented yet). Do not extend this
> protocol with new commands, scopes, or setting keys — bug fixes to keep it working for debugging are fine. When the
> network API lands, this file and `SerialCommandController` must be removed entirely as part of that work. See
> "Serial API Status (Deprecated)" in `AGENTS.md` for details.

## 1. Transport

- Physical layer: UART (`Serial`)
- Baud rate: `115200`
- Data framing: default Arduino serial config (`8N1`)
- Direction: full-duplex, request/response

The controller is **not silent during boot**. Current firmware prints RTC probe status and debug soil moisture readings to
`Serial`. After boot, command handling remains request/response based.

## 2. Message Framing

## 2.1 Request Frame

- One command per line
- Command ends with `\n` (or `\r\n`)
- Tokens are separated by whitespace
- Commands are case-insensitive (`read`, `READ`, `ReAd` are equivalent)

Example:

```text
READ SENSORS
```

## 2.2 Response Frame

Every response always ends with:

```text
END
```

So a client reads line-by-line until `END`.

Successful responses start with `OK ...` and may include `DATA ...` blocks.  
Error responses start with `ERR ...`.

## 3. Parser Behavior and Limits

- Streaming token parser (no full-line command buffer dependency)
- Token max length: `23` chars (24-byte buffer including null terminator)
- If token is too long:
  - response: `ERR token_too_long`
  - then `END`
  - remaining bytes in current line are discarded until newline

Unknown/invalid command branches also return `ERR ...` + `END`.

## 4. Supported Commands

## 4.1 Utility

### `PING`

Response:

```text
OK PONG
END
```

### `HELP`

Response lists supported command patterns:

```text
OK HELP
CMD PING
CMD HELP
CMD READ ALL
CMD READ SETTINGS
CMD READ SENSORS
CMD READ ACTUATORS
CMD READ ERRORS
CMD WRITE SETTINGS <key> <value>
CMD WRITE ERRORS CLEAR_ALL
CMD WRITE ERRORS CLEAR_PRESENT
CMD WRITE ERRORS CLEAR_CODE <code>
END
```

## 4.2 READ

### `READ`
Equivalent to `READ ALL`.

### `READ ALL`
Returns all sections in one frame:

- `DATA SETTINGS`
- `DATA SENSORS`
- `DATA ACTUATORS`
- `DATA ERRORS`

Starts with `OK READ ALL`, ends with `END`.

### `READ SETTINGS`
Starts with `OK READ SETTINGS`, then:

- `light.start_min=<uint16>` (`0..1439`)
- `light.end_min=<uint16>` (`0..1439`)
- `humidity.ctrl=<bool01>` (`0|1`)
- `humidity.min=<uint8>` (`0..100`)
- `humidity.max=<uint8>` (`0..100`)
- `temperature.ctrl=<bool01>` (`0|1`)
- `temperature.min_c=<uint8>` (`0..99`)
- `temperature.max_c=<uint8>` (`0..99`)
- `watering.enabled=<bool01>` (`0|1`)
- `watering.interval_min=<uint16>` (`0..14399`)
- `watering.duration_s=<uint16>` (`0..99`)
- `soil.interval_s=<uint16>` (`0..65535`, `0` disables soil polling)
- `soil.threshold_raw=<uint16>` (`0..4095`)
- `soil.delay_s=<uint16>` (`0..65535`)
- `manual_fan.intake_duty=<uint8>` (`0..100`)
- `manual_fan.exhaust_duty=<uint8>` (`0..100`)

### `READ SENSORS`
Starts with `OK READ SENSORS`, then:

- `intake.valid=<bool01>` (`0|1`)
- `intake.temp_c=<float2>` (2 decimals, e.g. `23.45`)
- `intake.humidity_pct=<float2>` (2 decimals, e.g. `56.70`)
- `intake.last_read_ms=<uint32>`
- `intake.last_ok_ms=<uint32>`
- `plant.valid=<bool01>` (`0|1`)
- `plant.temp_c=<float2>` (2 decimals)
- `plant.humidity_pct=<float2>` (2 decimals)
- `plant.last_read_ms=<uint32>`
- `plant.last_ok_ms=<uint32>`
- `soil.valid=<bool01>` (`0|1`)
- `soil.raw=<uint16>` (`0..4095`)
- `soil.moisture_pct=<float2>` (derived debug percentage)
- `soil.last_read_ms=<uint32>`
- `soil.last_ok_ms=<uint32>`

### `READ ACTUATORS`
Starts with `OK READ ACTUATORS`, then:

- `testing.mode=<bool01>` (`0|1`)
- `relay.target.pump=<bool01>` (`0|1`)
- `relay.target.humidifier=<bool01>` (`0|1`)
- `relay.target.lamp=<bool01>` (`0|1`)
- `relay.active.pump=<bool01>` (`0|1`)
- `relay.active.humidifier=<bool01>` (`0|1`)
- `relay.active.lamp=<bool01>` (`0|1`)
- `fan.target.intake_duty=<uint8>` (`0..100`)
- `fan.target.exhaust_duty=<uint8>` (`0..100`)
- `fan.active.intake_duty=<uint8>` (`0..100`)
- `fan.active.exhaust_duty=<uint8>` (`0..100`)
- `fan.rpm.intake=<uint16>` (`0..65535`)
- `fan.rpm.exhaust=<uint16>` (`0..65535`)

`relay.target.*` are requested algorithm/testing values.  
`relay.active.*` are values actually applied by controller after safety logic (for example humidifier may be forced OFF outside testing mode when humidity control is disabled or blocking diagnostic errors are present).

### `READ ERRORS`
Starts with `OK READ ERRORS`, then:

- `errors.count=<uint8>` (`0..12`)
- for each `i in [0..N-1]`:
  - `error[i].code=<uint8>` (`1..9` currently, `0` is reserved for `None`)
  - `error[i].present=<bool01>` (`0|1`)
  - `error[i].last_seen_unix=<uint32>` (Unix epoch seconds, from the device's real-time clock)
  - `error[i].text=<ascii_string>` (human-readable, may contain spaces)

`last_seen_unix` is the first-detected timestamp for that error code entry; it is not overwritten when `present`
toggles back to `1`. It reflects wall-clock time (seeded from the external RTC at boot, or by `WRITE SETTINGS`/the
TimeSet screen), not device uptime — if the clock was never set, it falls back to counting up from an arbitrary
starting point and should not be treated as a real date.

Ends with `END`.

## 4.3 WRITE

## 4.3.1 `WRITE SETTINGS <key> <value>`

On success:

```text
OK WRITE SETTINGS
END
```

On failure:

```text
ERR invalid_setting_or_value
END
```

### Writable keys and ranges

- `light.start_min`: `0..1439`
- `light.end_min`: `0..1439`
- `humidity.ctrl`: `0|1|on|off|true|false`
- `humidity.min`: `0..100`
- `humidity.max`: `0..100`
- `temperature.ctrl`: `0|1|on|off|true|false`
- `temperature.min_c`: `0..99`
- `temperature.max_c`: `0..99`
- `watering.enabled`: `0|1|on|off|true|false`
- `watering.interval_min`: `0..14399`
- `watering.duration_s`: `0..99`
- `soil.interval_s`: `0..65535`
- `soil.threshold_raw`: `0..4095`
- `soil.delay_s`: `0..65535`
- `manual_fan.intake_duty`: `0..100`
- `manual_fan.exhaust_duty`: `0..100`

### Range invariants

Humidity/temperature min/max are auto-normalized:

- setting `humidity.min` above current `humidity.max` raises `humidity.max` to the same value
- setting `humidity.max` below current `humidity.min` lowers `humidity.min` to the same value
- same logic for temperature min/max

## 4.3.2 Error log write commands

### `WRITE ERRORS CLEAR_ALL`
Clears full error log.

Success:

```text
OK WRITE ERRORS CLEAR_ALL
END
```

### `WRITE ERRORS CLEAR_PRESENT`
Sets `present=0` for all existing entries, keeps entries/history.

Success:

```text
OK WRITE ERRORS CLEAR_PRESENT
END
```

### `WRITE ERRORS CLEAR_CODE <code>`
Sets `present=0` for a specific error code entry.

Possible responses:

- success:
  - `OK WRITE ERRORS CLEAR_CODE`
- invalid code:
  - `ERR invalid_error_code`
- code not currently stored in log:
  - `ERR error_code_not_found`

All end with `END`.

Valid clearable codes:

- `1` DhtIntakeReadFailed
- `2` DhtPlantReadFailed
- `3` DhtIntakeImplausible
- `4` DhtPlantImplausible
- `5` HumidifierUnderperformance
- `6` TemperatureLowOutOfRangePersistent
- `7` TemperatureHighOutOfRangePersistent
- `8` FanIntakeCannotStop
- `9` FanExhaustCannotStop

Code `0` (`None`) is invalid for `CLEAR_CODE`.

## 5. Error Responses

Common protocol errors:

- `ERR unknown_command`
- `ERR token_too_long`
- `ERR unknown_read_scope`
- `ERR unknown_write_scope`
- `ERR invalid_write_syntax`
- `ERR invalid_setting_or_value`
- `ERR unknown_error_action`
- `ERR invalid_error_code`
- `ERR error_code_not_found`

All responses always terminate with `END`.

## 5.1 Primitive Type Legend

- `bool01`: ASCII `0` or `1`
- `uint8`: unsigned decimal integer (`0..255`)
- `uint16`: unsigned decimal integer (`0..65535`)
- `uint32`: unsigned decimal integer (`0..4294967295`)
- `float2`: decimal float with 2 fractional digits
- `ascii_string`: plain text line payload (no binary framing)

## 6. Client Implementation Notes

- Always read until `END` for each request.
- Do not assume fixed line count for `READ ERRORS` (`errors.count` is dynamic).
- Keep tokens short (<24 bytes), especially setting keys and values.
- Prefer one request at a time over pipelining while initial client is being developed.
- If an `ERR token_too_long` is received, discard current request context and send next command cleanly on a new line.

## 7. Example Sessions

## Read sensors

Request:

```text
READ SENSORS
```

Response shape:

```text
OK READ SENSORS
DATA SENSORS
intake.valid=1
...
plant.last_ok_ms=123456
END
```

## Update manual fan intake duty

Request:

```text
WRITE SETTINGS manual_fan.intake_duty 45
```

Response:

```text
OK WRITE SETTINGS
END
```

## Clear current flag of one error code

Request:

```text
WRITE ERRORS CLEAR_CODE 8
```

Response:

```text
OK WRITE ERRORS CLEAR_CODE
END
```
