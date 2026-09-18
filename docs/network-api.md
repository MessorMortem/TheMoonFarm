# TheMoonFarm Network API (WebSocket)

This is the real control/telemetry interface for TheMoonFarm — consumed by a separate companion application
(Electron or web), not the device itself. It runs alongside, not instead of, the on-device LCD/button UI: both
surfaces read and write the same shared state, so a change made through one shows up on the other (see "Concurrent
Control Surfaces" in `AGENTS.md`).

## 1. Transport

- Wi-Fi station connection, provisioned via `WifiProvisioning` (captive portal on first boot / when unconfigured;
  resettable from the on-device `WifiSettingsScreen`).
- WebSocket endpoint: `ws://<device-ip-or-hostname>/ws` on port `80`.
- Hostname (also the router-visible device name) is `MoonController-<XXXXXX>`, derived from the chip's MAC address.
- Messages: one JSON object per text frame, in both directions. Binary frames are not used.

## 2. Message Envelope

Every message, in both directions, is a single JSON object with a `"type"` field that selects the rest of the shape.

## 3. Server → Client Messages

### 3.1 `state`

Sent once to a client immediately on connect, and then broadcast to **all** connected clients roughly every
`1000 ms`. Clients don't need to request it — this is push telemetry, not request/response.

```json
{
  "type": "state",
  "settings": { "...": "see 3.1.1" },
  "sensors": { "...": "see 3.1.2" },
  "actuators": { "...": "see 3.1.3" },
  "errors": { "...": "see 3.1.4" }
}
```

#### 3.1.1 `settings`

```json
{
  "light": { "start_min": 0, "end_min": 0 },
  "humidity": { "ctrl": false, "min": 55, "max": 65 },
  "temperature": { "ctrl": false, "min_c": 22, "max_c": 26 },
  "watering": { "enabled": false, "interval_min": 150, "duration_s": 3 },
  "soil": { "interval_s": 30, "threshold_raw": 3000, "delay_s": 300 },
  "manual_fan": { "intake_duty": 30, "exhaust_duty": 30 }
}
```

`*_min`/`*_min_c`/`*_max_c` are user-configured targets; `light.*_min` are minutes-of-day (`0..1439`).

#### 3.1.2 `sensors`

```json
{
  "intake": { "valid": true, "temp_c": 23.45, "humidity_pct": 56.70, "last_read_ms": 12345, "last_ok_ms": 12345 },
  "plant": { "valid": true, "temp_c": 22.10, "humidity_pct": 60.20, "last_read_ms": 12345, "last_ok_ms": 12345 },
  "soil": { "valid": true, "raw": 1234, "moisture_pct": 45.60, "last_read_ms": 12345, "last_ok_ms": 12345 }
}
```

`last_read_ms`/`last_ok_ms` are device uptime (`millis()`), not wall-clock time.

#### 3.1.3 `actuators`

```json
{
  "testing_mode": false,
  "relay": {
    "target": { "pump": false, "humidifier": false, "lamp": false },
    "active": { "pump": false, "humidifier": false, "lamp": false }
  },
  "fan": {
    "target": { "intake_duty": 30, "exhaust_duty": 30 },
    "active": { "intake_duty": 30, "exhaust_duty": 30 },
    "rpm": { "intake": 0, "exhaust": 0 }
  }
}
```

`target` is the requested algorithmic/testing-mode value. `active` is what's actually applied to hardware after
testing-mode override and the humidifier safety interlock (humidifier is forced off outside testing mode when
humidity control is disabled or a blocking diagnostic error is present) — see `FarmController::activeRelays()` /
`activeIntakeDuty()` / `activeExhaustDuty()` in `AGENTS.md`.

#### 3.1.4 `errors`

```json
{
  "count": 1,
  "entries": [
    { "code": 5, "present": true, "last_seen_unix": 1731600000, "text": "HUMIDIFIER PERFORMANCE INSUFFICIENT" }
  ]
}
```

`last_seen_unix` is the first-detected timestamp for that error code, in Unix epoch seconds from the device's
real-time clock — not overwritten when `present` toggles back to `true`. If the RTC was never set, it's a
monotonically increasing value from an arbitrary start, not a meaningful calendar date.

### 3.2 `write_setting_result`

Reply to a `write_setting` request (§4.1), unicast to the requesting client only.

```json
{ "type": "write_setting_result", "ok": true }
{ "type": "write_setting_result", "ok": false, "error": "invalid_setting_or_value" }
```

### 3.3 `clear_errors_result`

Reply to a `clear_errors` request (§4.2), unicast only.

```json
{ "type": "clear_errors_result", "ok": true }
{ "type": "clear_errors_result", "ok": false, "error": "invalid_error_code" }
```

### 3.4 `pong`

Reply to `{"type":"ping"}`.

```json
{ "type": "pong" }
```

### 3.5 `error`

Malformed JSON, or an unrecognized `"type"`.

```json
{ "type": "error", "message": "invalid_json" }
{ "type": "error", "message": "unknown_type" }
```

## 4. Client → Server Messages

### 4.1 `write_setting`

```json
{ "type": "write_setting", "key": "manual_fan.intake_duty", "value": 45 }
```

`value` may be a JSON number, boolean, or string — it's converted to text server-side and validated the same way
regardless. Writable keys and their ranges:

| Key                        | Type          | Range                    |
|----------------------------|---------------|--------------------------|
| `light.start_min`          | uint16        | `0..1439`                |
| `light.end_min`            | uint16        | `0..1439`                |
| `humidity.ctrl`            | bool          | —                        |
| `humidity.min`             | uint8         | `0..100`                 |
| `humidity.max`             | uint8         | `0..100`                 |
| `temperature.ctrl`         | bool          | —                        |
| `temperature.min_c`        | uint8         | `0..99`                  |
| `temperature.max_c`        | uint8         | `0..99`                  |
| `watering.enabled`         | bool          | —                        |
| `watering.interval_min`    | uint16        | `0..14399`               |
| `watering.duration_s`      | uint16        | `0..99`                  |
| `soil.interval_s`          | uint16        | `0..65535` (`0` disables)|
| `soil.threshold_raw`       | uint16        | `0..4095`                |
| `soil.delay_s`             | uint16        | `0..65535`               |
| `manual_fan.intake_duty`   | uint8         | `0..100`                 |
| `manual_fan.exhaust_duty`  | uint8         | `0..100`                 |

`humidity.min`/`humidity.max` and `temperature.min_c`/`temperature.max_c` auto-normalize: raising `min` above the
current `max` also raises `max` to match (and the reverse for lowering `max` below `min`).

Errors: `invalid_write_syntax` (missing `key`/`value`), `invalid_setting_or_value` (unknown key or out-of-range
value).

### 4.2 `clear_errors`

```json
{ "type": "clear_errors", "action": "all" }
{ "type": "clear_errors", "action": "present" }
{ "type": "clear_errors", "action": "code", "code": 8 }
```

- `"all"`: clears the entire error log (history and all entries).
- `"present"`: sets `present=false` on every existing entry, keeps history.
- `"code"`: sets `present=false` on one entry, by `ErrorCode` number (`1..11`; `0`/`None` is invalid). Errors:
  `invalid_error_code`, `error_code_not_found`, or `unknown_action` for an unrecognized `action`.

Valid codes: `1` DhtIntakeReadFailed, `2` DhtPlantReadFailed, `3` DhtIntakeImplausible, `4` DhtPlantImplausible,
`5` HumidifierUnderperformance, `6` TemperatureLowOutOfRangePersistent, `7` TemperatureHighOutOfRangePersistent,
`8` FanIntakeCannotStop, `9` FanExhaustCannotStop, `10` NtpSyncFailed, `11` WateringPumpOverrun.

### 4.3 `ping`

```json
{ "type": "ping" }
```

## 5. Client Implementation Notes

- Don't poll for state — connect once, read the immediate snapshot, then keep consuming the periodic broadcasts.
- `write_setting`/`clear_errors` replies are unicast to the sender; they don't show up as a broadcast, so match them
  by request/response ordering on your own connection if you need to correlate them (there's no request ID — only
  one in flight per client is assumed for now).
- A changed setting is reflected in the *next* broadcast, not synchronously in the write's reply — the reply only
  confirms whether the write was accepted.
