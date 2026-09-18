# TheMoonFarm Network API (WebSocket)

This is the real control/telemetry interface for TheMoonFarm — consumed by a separate companion application
(Electron or web), not the device itself. It runs alongside, not instead of, the on-device LCD/button UI: both
surfaces read and write the same shared state, so a change made through one shows up on the other (see "Concurrent
Control Surfaces" in `AGENTS.md`).

## 1. Transport

- Wi-Fi station connection, provisioned via `WifiProvisioning` (captive portal on first boot / when unconfigured;
  resettable from the on-device `WifiSettingsScreen`).
- WebSocket endpoint: `ws://<device-ip-or-hostname>/ws` on port `80` (plain `ws://`, not `wss://` — the channel is
  encrypted at the application layer, see §2, not via TLS).
- Hostname (also the router-visible device name) is `MoonController-<XXXXXX>`, derived from the chip's MAC address.
- Every connection starts with one plaintext JSON handshake exchange (§2), then **all** further messages in both
  directions are binary WebSocket frames — no plaintext JSON travels over the wire after the handshake, including
  the very first state snapshot.

## 2. Secure Channel

Not TLS — see AGENTS.md "Secure Channel" for why. A per-connection session key is derived from a pre-shared secret
that every trusted client must be configured with out of band (ask the device owner for it; it is never sent over
the network in any form). After the handshake, every message is individually AES-256-GCM sealed, giving real
confidentiality and integrity per message.

**Handshake** (the only plaintext exchange, and it never carries the secret itself):

1. Client connects, then sends a text frame: `{"type":"hello","client_nonce":"<32 hex chars, 16 random bytes>"}`.
2. Server replies with a text frame: `{"type":"hello_ack","server_nonce":"<32 hex chars, 16 random bytes>"}`, or
   closes the connection if the `hello` was malformed.
3. Both sides derive the same 32-byte session key: `HKDF-SHA256(salt = client_nonce || server_nonce, ikm = PSK,
   info = "themoonfarm-network-api-session-v1", L = 32)` — RFC 5869, one expand iteration since the output is
   exactly one SHA-256 block.
4. From here on, every message (starting with the server's initial `state` snapshot — see §4.1) is a **binary**
   frame shaped `counter(8 bytes, big-endian) || ciphertext || tag(16 bytes)`, AES-256-GCM, key = the derived
   session key. The 12-byte GCM nonce is reconstructed on each side, never sent on the wire: `direction(1 byte: 0x00
   server→client, 0x01 client→server) || 0x00 0x00 0x00 || counter(8 bytes, big-endian)`. Each direction keeps its
   own counter starting at `0`, incrementing by exactly `1` per message; a received counter that doesn't exactly
   match the expected next value is rejected (out of order, replayed, or corrupt — the underlying WS/TCP stream is
   already ordered, so this is never legitimate).
5. A failed handshake, or any frame that fails AEAD verification (wrong key, replayed/skipped counter, corrupted
   ciphertext) after the handshake, closes the connection immediately. There is no partial trust or retry within a
   connection — reconnect and redo the handshake.
6. A connection that doesn't complete the handshake within `5s` of connecting is closed.

Every JSON message described in §3–§5 below is exchanged exactly as before — the envelope and every field are
unchanged — only the wire framing around it (plaintext text frame vs. sealed binary frame) differs before vs. after
the handshake completes.

## 3. Message Envelope

Every message, in both directions, is a single JSON object with a `"type"` field that selects the rest of the shape.
This is the plaintext that gets sealed into (or recovered from) the binary frames described in §2 once the
handshake completes; `hello`/`hello_ack` (§2 step 1–2) are the only messages exempt, since no key exists yet.

## 4. Server → Client Messages

### 4.1 `state`

Sent once to a client as soon as its handshake completes, and then broadcast to **all** clients with a completed
handshake roughly every `1000 ms`. Clients don't need to request it — this is push telemetry, not request/response.

```json
{
  "type": "state",
  "settings": { "...": "see 4.1.1" },
  "sensors": { "...": "see 4.1.2" },
  "actuators": { "...": "see 4.1.3" },
  "errors": { "...": "see 4.1.4" }
}
```

#### 4.1.1 `settings`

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

#### 4.1.2 `sensors`

```json
{
  "intake": { "valid": true, "temp_c": 23.45, "humidity_pct": 56.70, "last_read_ms": 12345, "last_ok_ms": 12345 },
  "plant": { "valid": true, "temp_c": 22.10, "humidity_pct": 60.20, "last_read_ms": 12345, "last_ok_ms": 12345 },
  "soil": { "valid": true, "raw": 1234, "moisture_pct": 45.60, "last_read_ms": 12345, "last_ok_ms": 12345 }
}
```

`last_read_ms`/`last_ok_ms` are device uptime (`millis()`), not wall-clock time.

#### 4.1.3 `actuators`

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

#### 4.1.4 `errors`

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

### 4.2 `write_setting_result`

Reply to a `write_setting` request (§5.1), unicast to the requesting client only.

```json
{ "type": "write_setting_result", "ok": true }
{ "type": "write_setting_result", "ok": false, "error": "invalid_setting_or_value" }
```

### 4.3 `clear_errors_result`

Reply to a `clear_errors` request (§5.2), unicast only.

```json
{ "type": "clear_errors_result", "ok": true }
{ "type": "clear_errors_result", "ok": false, "error": "invalid_error_code" }
```

### 4.4 `pong`

Reply to `{"type":"ping"}`.

```json
{ "type": "pong" }
```

### 4.5 `error`

Malformed JSON, or an unrecognized `"type"` — this is a §3-envelope error, distinct from the handshake-only
`{"type":"error","message":"handshake_failed"}` (§2), which is the one message the server ever sends unencrypted.

```json
{ "type": "error", "message": "invalid_json" }
{ "type": "error", "message": "unknown_type" }
```

## 5. Client → Server Messages

### 5.1 `write_setting`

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

### 5.2 `clear_errors`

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

### 5.3 `ping`

```json
{ "type": "ping" }
```

## 6. Client Implementation Notes

- Don't poll for state — connect once, complete the handshake (§2), read the immediate snapshot, then keep consuming
  the periodic broadcasts.
- `write_setting`/`clear_errors` replies are unicast to the sender; they don't show up as a broadcast, so match them
  by request/response ordering on your own connection if you need to correlate them (there's no request ID — only
  one in flight per client is assumed for now).
- A changed setting is reflected in the *next* broadcast, not synchronously in the write's reply — the reply only
  confirms whether the write was accepted.
- Any AEAD decryption failure, and any handshake failure, means the server has already closed (or is about to
  close) the connection — don't retry on the same connection, reconnect and redo the handshake from scratch.
