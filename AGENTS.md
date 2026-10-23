# TheMoonFarm Agent Guide

This file is written for future coding agents working on this repository. Keep all project code, identifiers, comments,
UI text, commit messages, and documentation in English. Russian is acceptable only in chat with the project owner.

## Project Overview

TheMoonFarm is an ESP32 / PlatformIO firmware project for a small controlled farming box. It drives:

- a 16x2 I2C LCD,
- four navigation buttons,
- DHT22 sensors for intake airflow and plant area climate,
- pump / humidifier / lamp relays,
- intake and exhaust PWM fans with tachometer RPM feedback (fans won't turn off on 0% duty, they will keep the lowest
  rpm in that case),
- ESP32 NVS-backed persistent settings and error memory via the `EepromStorage` abstraction,
- a powered analog soil moisture sensor input (`GPIO32` power enable + `GPIO33` ADC),
- a DS1302-style 3-wire external clock module interface (`GPIO5`, `GPIO17`, `GPIO16`).

The code is C++ for Arduino on ESP32. RAM is still a constrained embedded resource. Prefer small fixed-size structs,
`uint8_t`/`uint16_t` where appropriate, `PROGMEM` for static display text where it helps, and avoid heap allocation in
hot paths.

The control surface is a JSON WebSocket network API exposed by the ESP32 over Wi-Fi (see `docs/network-api.md` and
"Network API" below), consumed by a separate companion application (e.g. an Electron or web app), running alongside
the on-device LCD/button UI — not replacing it. Serial is a plain read-only debug log stream (boot/RTC status,
display-health transitions, soil-sensor readings); it has no command parser. See "Serial API Status" below.

## Build And Verify

Use PlatformIO:

```sh
pio run
```

The project target is configured in `platformio.ini` for `esp32dev`.

If PlatformIO needs access to `~/.platformio`, sandboxed runs may fail. Re-run with approval/escalation when needed.

## Documentation Discipline

When a change affects behavior, architecture, state shape, protocol contracts, limits, or operational workflows, update
the relevant documentation in the same task. Keep `AGENTS.md` and feature-specific docs (for example
`docs/network-api.md`) aligned with the current implementation so future agents and tools can rely on them.

**Pin/wiring changes are part of this rule.** `src/app/BoardConfig.h` and the KiCad hardware project
(`hardware/TheMoonFarm-KiCad/`) are separate artifacts and must be kept in sync. Any change to a `BoardConfig.h` pin
constant or to a schematic net's GPIO assignment must be cross-checked against the other side and reflected in
`docs/pinout.md` in the same task.

## Directory Map

- `src/main.cpp`: global object wiring, Arduino `setup()` and `loop()`.
- `src/app/`: application state, board pin/config constants (`BoardConfig.h`, see `docs/pinout.md` for the
  cross-checked pin table), EEPROM persistence, the flash history log (`HistoryStore`/`HistoryRecorder`, see
  "History Log"), error codes/log helpers, `SettingsWriter` (shared
  setting validation/apply logic used by the network API), and `RuntimeSecrets` (loads the Network API's TLS
  cert/key and auth token from their own NVS partition — see "Secure Channel").
- `src/domain/`: hardware-facing controller (`FarmController`).
- `src/core/`: button handling and adjustment repeat helpers.
- `src/net/`: Wi-Fi provisioning and the network API server (see "Network API" / "Secure Channel").
- `src/ui/`: screen base class, LCD renderer, UI navigation/router, icons.
- `src/ui/screens/`: concrete UI screens.
- `lib/`: PlatformIO's project-local library slot, currently empty (just the default README). Actual library
  dependencies are declared in `platformio.ini` under `lib_deps` and fetched by PlatformIO into `.pio/libdeps/`
  (build cache, not source-controlled). Do not vendor library source into this repo.
- `hardware/TheMoonFarm-KiCad/`: the board's KiCad schematic/PCB/footprints/3D models. See its own `.gitignore` for
  what's intentionally excluded (KiCad's own backup/history mechanisms, editor cache files, per-user project-local
  settings).
- `docs/pinout.md`: single source of truth for ESP32 GPIO assignments, matched between `BoardConfig.h` and the
  KiCad schematic.
- `partitions.csv`: custom flash partition table (referenced via `board_build.partitions` in `platformio.ini`) — a
  copy of the espressif32 platform's default with a small `secrets` NVS partition carved out of the unused `spiffs`
  partition, and the rest of that area (~1.4 MB) turned into the raw `history` log partition (custom data subtype
  `0x40`) plus a 64 KB `coredump` partition at the end (see "Crash Diagnostics"). See "Secure Channel" and
  "History Log". The partition table is flashed by a normal `pio run -t upload`.
- `tools/generate_secrets_partition.py`: generates a fresh Network API pre-shared key and its flashable NVS
  partition image. See "Secure Channel".

## Runtime Flow

`main.cpp` constructs global state and services:

1. `AppState appState`
2. `EepromStorage eepromStorage(appState.farm)`
3. `FarmController farmController(appState.farm)`
4. `ScreenRenderer renderer(lcd)`
5. all screen instances
6. `WifiProvisioning wifiProvisioning`, `NetworkApiServer networkApiServer(appState.farm)`
7. `UI ui(...)`

Startup order matters:

1. initialize serial / I2C / LCD,
2. a short startup clock probe attempts to read the external RTC and, when valid, seeds `TimeLib` system time,
3. `eepromStorage.init()` loads persisted settings and error memory into `appState.farm`,
4. `farmController.init()` initializes sensors/relays/fans from loaded state,
5. `historyStore.init()` opens the history partition and `historyRecorder.init(resetReason)` snapshots the loaded
   state as its baseline (settings must already be loaded; see "History Log"),
6. `wifiProvisioning.init()` starts non-blocking Wi-Fi connect/portal (see "Network API") — `networkApiServer.init()`
   itself (which loads the TLS cert/key and auth token from NVS, see "Secure Channel") only runs later, from
   `serviceNetwork()` on the absent-to-connected transition, not here,
7. buttons are bound,
8. `ui.init()` starts the screen lifecycle.

Main loop:

```cpp
btn.pullEvents();
farmController.loop();
historyRecorder.loop();
ui.loop();
eepromStorage.sync();
serviceNetwork();
```

Do not move persisted-state loading after controller initialization.

## AppState Model

Core state lives in `src/app/AppState.h`.

Persistent farm configuration:

- `LightSchedule`
- `ClimateTargets`
- `WateringSettings`
- `SoilMoistureSettings`
- `ManualFanSettings`
- `FanControlSettings` (which fans temperature control may command, see "Current Domain Design Intent")
- `ErrorLogState`

Runtime/non-persistent state:

- `FanStatus` RPM and current algorithmic duty
- `ClimateState` sensor readings
- `SoilMoistureState` latest ADC reading / derived percentage
- `RelayState` algorithmic relay outputs
- `ClimateRangeStatus` immediate plant temperature/humidity position vs. the control bounds (see below)
- `WateringTrigger` what started the current/last pump pulse (schedule vs. soil-dry)
- `TestingControlState` temporary hardware override state
- `UiState` navigation state

When adding new state, decide explicitly whether it should be persisted by `EepromStorage`.

## Hardware Control

`FarmController` is the only layer that should directly apply values to hardware pins/peripherals.

Current behavior:

- reads DHT sensors alternately through `Dht22` (`src/domain/Dht22.*`, see "DHT22 driver" below),
- polls the powered soil moisture ADC input (`GPIO32` power enable, `GPIO33` ADC) through a non-blocking state machine
  and prints each completed reading to `Serial` for debug,
- updates relay pins,
- updates fan PWM duty,
- samples fan tachometer interrupts into RPM values.

Important relay detail:

- `relayLevel_(true)` returns `HIGH`,
- `relayLevel_(false)` returns `LOW`.

Fan PWM:

- ESP32 LEDC PWM is used on two channels,
- duty is inverted in `pwmTicksFromDuty_()`,
- `setIntakeFanDuty_()` and `setExhaustFanDuty_()` write LEDC duty values.

Fan tachometer interrupts:

- `handleIntakeTachInterrupt_()`/`handleExhaustTachInterrupt_()` are attached via `attachInterrupt(...)` and marked
  `IRAM_ATTR` — required on ESP32 so the handler stays valid when the SPI flash cache is briefly disabled during a
  flash/NVS write (e.g. `EepromStorage::sync()`).
- the pulse counters they increment are protected by a `portMUX_TYPE` spinlock (`portENTER_CRITICAL`/`_ISR`), not
  `noInterrupts()/interrupts()` — on ESP32's dual-core Arduino core those only mask the currently executing core, not
  the other one the ISR might be serviced on. Any new interrupt-shared state should follow the same pattern.

Soil moisture sensor:

- powered analog sensor board is enabled only for a measurement cycle, then powered back off to reduce corrosion,
- polling interval is configured by `SoilMoistureSettings::pollIntervalSeconds`,
- drives a reactive watering trigger (`FarmController::shouldStartSoilTriggeredWatering_()`) - see "Watering
  control" below.

Buttons:

- current button mapping uses `GPIO34/35/36/39`,
- these ESP32 pins are input-only and do not provide internal pull-ups,
- firmware configures them as plain `INPUT` and expects external pull-ups with active-low buttons.

## Diagnostics And Error State

Diagnostics are implemented in `FarmController` and evaluated every loop tick after sensor/fan updates. Error log writes
are edge-triggered to minimize EEPROM churn: entries are updated when an error transitions inactive->active or active->
inactive, not repeatedly on every tick.

Current diagnostic rules:

- `DhtIntakeReadFailed` / `DhtPlantReadFailed`: active when corresponding `ClimateState::isValid == false` (failed DHT
  read, `isnan(...)` path).
- `DhtIntakeImplausible` / `DhtPlantImplausible`: active when a valid reading is outside plausible bounds (
  `humidity < 0 || > 100`, `temperature < -10C || > 60C`).
- `HumidifierUnderperformance`: evaluated only when humidity control is enabled, both DHT sensors are valid/plausible,
  humidifier is commanded ON, and intake humidity is below the skip threshold (`< 95%`). After warmup (`90s`) +
  observation window (`8 min`), if intake humidity did not rise by at least `1.5%`, the error becomes present.
  Additional fast-fail: after warmup, a drop of at least `1.0%` from baseline while humidifier is ON is treated as
  immediate underperformance.
- `TemperatureLowOutOfRangePersistent` / `TemperatureHighOutOfRangePersistent` and
  `HumidityLowOutOfRangePersistent` / `HumidityHighOutOfRangePersistent`: active after the plant-area temperature /
  humidity remains below/above its control bounds continuously for `1 hour` while the matching control loop
  (`temperatureControlEnabled` / `humidityControlEnabled`) is enabled and the plant reading is usable. Both pairs run
  through one helper (`updateRangeDiagnostic_()`), driven by `ClimateRangeStatus` (below), not by raw comparisons.
  They only ever *raise* while still out of range (so an error latched before a reboot isn't cleared and then made to
  wait out the hour again) and clear as soon as the value is back in range or control is disabled.

Plant reading usability (`plantReadingUsable_()`): the plant DHT's last good reading stays usable for `60 s` after a
failed read (DHT22 occasionally drops a single read). Temperature/humidity control, the fan algorithm, the range
status and the range diagnostics all use it instead of the raw `isValid` flag — before this, one failed read reset the
1-hour timers and flipped fans/humidifier to their fallbacks, so a real persistent excursion could go unreported behind
a merely flaky sensor. A sensor that stays down longer than `60 s` behaves as before (fallback duty, humidifier off,
range errors cleared; the `Dht*ReadFailed` error covers it).

`ClimateRangeStatus` (`updateClimateRange_()`, every loop after sensors): the *immediate* position of plant temperature
and humidity against the configured bounds (`-1` below min, `0` fine / control disabled / reading unusable, `+1` above
max), so the history log and charts can show every excursion, not just hour-long ones. Temperature flags the moment it
crosses a bound and releases `0.3C` inside it. Humidity flags only `2%` beyond a bound (the humidifier's hysteresis
routinely dips a little past `min` before reacting; that's normal operation) and releases at the bound. Shared
`rangeStatus_()` implements both via `enterMargin`/`exitHysteresis`.
- `FanIntakeCannotStop` / `FanExhaustCannotStop`: treated as tach/fan failure. Active when RPM stays `0` for at least
  `12s` regardless of duty, because this hardware still reports idle RPM even at `0%` duty.
- `WateringPumpOverrun`: independent watchdog on top of the watering pulse's own `duration_s` cutoff — active when
  the pump relay is continuously commanded on (outside testing mode) for longer than `duration_s + 10s`. Catches a
  stuck relay or state-machine bug the primary timer itself would otherwise miss; flooding is a real hazard, so this
  is not something to self-clear.

Humidity control (`updateHumidityControl_()` in `FarmController`, runs every `loop()` before `updateActuators_()`):
targets **plant-area** humidity (`farm.plantClimate`), not intake — intake is only the sensor the underperformance
diagnostic above uses to confirm the humidifier is having an effect, not the thing the target is meant to keep
comfortable. Hysteresis against `humidityMinPercent`/`humidityMaxPercent`, using the last commanded state as memory
(turn on below `min`, off above `max`, hold in between so it doesn't chatter at either threshold). If the plant DHT
is invalid or implausible, or humidity control is disabled, `farm.relays.humidifierEnabled` is forced to `false` —
without valid feedback there's no way to confirm the target is met, and this is the one actuator "Fault Handling
Policy" already treats as dangerous to run unsupervised.

Humidifier safety interlock:

- Outside testing mode, humidifier output is forcibly blocked when humidity control is disabled, or when any blocking
  diagnostic is present **with `present=true`** (`DHT read failed`, `DHT implausible`, `HumidifierUnderperformance`).
  Historical entries with `present=false` must not block startup.
- Testing mode bypasses this block by design (operator responsibility).

Watering control (`updateWateringControl_()` in `FarmController`, runs every `loop()` after `updateHumidityControl_()`):
an interval/duration pulse timer, plus a reactive soil-moisture trigger layered on top. When `watering.enabled`,
fires an immediate first pulse (same "run on the first opportunity" convention as the soil-sensor poll), then waits
`interval_min` between pulses, each `duration_s` long. When disabled, `farm.relays.pumpEnabled` is forced to `false`
and any in-progress pulse is abandoned — this actuator never runs unattended by schedule if the owner hasn't opted
in. A `duration_s` of `0` never starts a pulse at all.

`shouldStartSoilTriggeredWatering_()` can start a pulse **independently of `interval_min`** — deliberately not gated
by the schedule timer, since it's a reactive safety response ("drier than expected before the next scheduled
watering"), not a second schedule. Triggers when `farm.soilMoisture.raw >= soilMoistureSettings.dryThresholdRaw`
continuously for `dryTriggerDelaySeconds` (debounces one noisy reading — see `soilSensorDryTriggerDelayMs_()`, which
existed unused for a while before this was wired up). After it fires, the dry-streak timer resets, so it needs a
full fresh `dryTriggerDelaySeconds` of continued dryness to fire again — self-limiting without an extra cooldown
constant. If the soil sensor is disabled (`pollIntervalSeconds == 0`) or invalid, this path never fires and behavior
is identical to the pre-existing pure-schedule watering.

Watering pump safety interlock:

- Outside testing mode, pump output is forcibly blocked while `WateringPumpOverrun` is present (see diagnostics
  above) — same shape as the humidifier interlock, applied in `activeRelays()`.
- Testing mode bypasses both the overrun watchdog and this block by design (operator responsibility), same as the
  humidifier.

Adding an error code also means: `ErrorLogState::capacity` must stay ≥ the number of distinct codes (it is `16`; `addError`
evicts the oldest entry when full, which would silently drop history for a code), and `HistoryRecorder` tracks presence
in a `uint16_t` bitmask indexed by code, so codes must stay `< 16`.

Error timestamp semantics:

- `ErrorLogState::Entry::lastSeenAt` is the **first-detected timestamp** for a given code, in Unix epoch seconds from
  `TimeLib`'s `now()` (wall-clock time, seeded from the external RTC at boot or via the TimeSet screen) — not
  `millis()`/device uptime. `setDiagnosticErrorState_()` reads `now()` directly when it creates a new entry; the
  `now` (millis) passed around `FarmController`'s diagnostic methods is only for the internal elapsed-time state
  machines (warmup/observation windows, out-of-range delays, no-RPM delay) and never flows into `lastSeenAt`.
- Re-activating an existing error (`present: false -> true`) does not overwrite this timestamp.
- If the RTC was never synced (no RTC present, or the user never set the time), `now()` still returns a monotonically
  increasing value from an arbitrary starting point, so ordering/"oldest entry" logic keeps working, but the value is
  not a meaningful real-world date until the clock is actually set.

## Real-Time Clock (RTC)

**Time zone rule.** Everything inside the firmware runs on *local* wall time (`NtpSync` seeds `TimeLib` with a fixed
UTC+3 offset, `src/app/TimeZone.h`): `now()`, the RTC, the LCD, `ErrorLogState` and the flash history. The network API
promises real UTC, so `NetworkApiServer` converts with `TimeZone::localToUtc()` / `utcToLocal()` at the boundary and
announces it with `clock.epoch: "utc"` in `state`. Never convert inside the domain/UI code, and never put a new
timestamp on the wire without going through those helpers. (Before this was introduced the API leaked local time as
"Unix" time, 3 h ahead; the web frontend still tolerates that for old firmware, see `docs/network-api.md` §4.1.)

`ClockModule` (`src/app/ClockModule.*`) is the only code that talks to the physical DS1302 module.
`ClockModule::setDateTime(...)` is the single place that applies a new wall-clock time: it writes to the RTC **and**
seeds `TimeLib` in the same call, so every caller (`TimeSetScreen::save_()`, `NtpSync`) updates both stores together
and can't accidentally do one without the other. Calling `TimeLib`'s bare `setTime()` instead only updates the
ESP32's in-RAM software clock and is lost on the next reboot — this was a real bug once (`TimeSetScreen` used to call
only `setTime()`, silently discarding any time set through the LCD as soon as the device rebooted), not a
hypothetical, so don't reintroduce it in a new call site.

`ClockModule::probe()` (called once from `main.cpp`'s `runClockStartupProbe()` at boot) seeds `TimeLib` from the RTC,
and force-writes the firmware's compile time (`__DATE__ __TIME__`) back to the RTC **only** when the RTC reports its
stored date/time as invalid (blank/corrupted chip — first boot ever, or a dead backup battery). This is a stopgap for
that one case, not a general accuracy mechanism — it does **not** re-fire on every reflash (that was tried and
reverted: build time is stale by however long upload+boot takes, which added up to real, visible skew). Real ongoing
accuracy comes from `NtpSync` below; the build-time fallback only matters before the device has ever reached the
network for the first time.

`NtpSync` (`src/net/NtpSync.*`) is the real accuracy mechanism, and lives under `src/net/` (not `src/app/`) because it
depends entirely on Wi-Fi being connected. Non-blocking state machine, same style as `WifiProvisioning`/
`NetworkApiServer` (poll from `loop()`, no blocking calls):

- `main.cpp`'s `serviceNetwork()` calls `notifyConnected()` on the same absent-to-connected transition that starts
  `NetworkApiServer`, kicking off a sync attempt (`configTime()` against `pool.ntp.org` + two fallback servers, fixed
  UTC+3 offset, no DST — hardcoded for this device's fixed location, not configurable).
- `loop()` polls `sntp_get_sync_status()` for completion. Note this status is **consumed on read** (IDF resets it to
  `SNTP_SYNC_STATUS_RESET` right after returning `SNTP_SYNC_STATUS_COMPLETED` once) — this only works because
  `loop()` runs every Arduino main-loop tick with nothing blocking in between, so the transient value can't be missed
  in practice. Don't add a blocking call anywhere in `loop()`'s call chain without re-checking this.
- On success: applies the result via `ClockModule::setDateTime(...)`, clears `ErrorCode::NtpSyncFailed` if it was
  raised, and schedules the next sync 24h later (periodic re-sync, since long-running `millis()`-based software time
  between syncs can itself drift).
- On a timed-out attempt: retries with linear backoff (`5s * attempt number`) up to 5 attempts per cycle. If the
  whole cycle is exhausted without success, raises `ErrorCode::NtpSyncFailed` in the error log (visible on
  `ErrorLogScreen` and in the network API's `errors` telemetry) and waits 1h before starting a fresh cycle.
- A Wi-Fi reconnect (e.g. after a drop) re-triggers `notifyConnected()` and restarts a fresh cycle immediately,
  interrupting whatever cooldown was in progress — reconnecting is always a good opportunity to resync.

## Testing Mode Override

Testing screens must not modify the main algorithmic outputs directly.

`FarmState::testingControl` is an isolated override state:

- `modeEnabled`
- override `relays`
- override `intakeDuty`
- override `exhaustDuty`

`UI` enables testing mode when entering `ScreenId::Testing` or `ScreenId::FanTesting`, and disables it when leaving both
screens. On entry, override values are initialized from current algorithmic state.

`FarmController` applies hardware values from:

- `testingControl` while `modeEnabled == true`,
- normal algorithmic `farm.relays` / `farm.fanStatus.*Duty` otherwise.

This target-vs-active derivation (including the humidifier safety interlock from "Diagnostics And Error State") is
implemented once as `FarmController::activeRelays(const FarmState&)` / `activeIntakeDuty(...)` /
`activeExhaustDuty(...)` — static methods, callable without a `FarmController` instance. `updateActuators_()` and
`runDiagnostics_()` use them internally, and `NetworkApiServer` uses them for the `actuators.relay.active`/
`actuators.fan.active` telemetry fields. Route any new "what's actually applied right now" consumer through these
rather than re-deriving the ternary.

Future control algorithms should keep writing normal algorithmic state even during testing mode. Testing mode only
changes what is applied to hardware.

## Concurrent Control Surfaces

The on-device LCD/button UI and the future network API are both control surfaces for the same device and must be
able to operate concurrently without interfering with each other. There is no separate synchronization layer for
this: both surfaces read and write the same shared `AppState`/`FarmState`, the same way `TestingControlState`
already isolates override behavior from algorithmic state without duplicating it (see "Testing Mode Override" above).
When the network API is built, it should follow this same pattern — mutate the existing state fields directly rather
than introducing a parallel state model — so a setting changed remotely shows up on the LCD (and vice versa) without
extra plumbing.

## Persistence

Persistence is centralized in `src/app/EepromStorage.*`.

The stored blob contains:

- magic marker,
- version,
- payload,
- checksum.

If magic/version/checksum is invalid, storage is formatted by writing current defaults.

Persisted payload:

- light schedule,
- climate targets,
- watering settings,
- soil moisture settings,
- manual fan settings,
- fan control settings (`FanControlSettings`),
- error log (16 entries).

Not persisted:

- UI navigation,
- DHT readings,
- RPM telemetry,
- testing override state.

On ESP32 the implementation uses `Preferences` / NVS under the existing `EepromStorage` class name.

`sync()` is designed for use in `loop()`:

- compares current snapshot with last synced payload,
- uses debounce (`300ms`) and minimum write interval (`1000ms`),
- writes the full blob only after a debounced change; NVS wear-leveling handles flash persistence details.

Use `flush()` only for explicit forced persistence.

When changing persisted structs, update the EEPROM payload layout and bump `version_` in `EepromStorage`.

The current layout is version `3`. A device still holding a version-`2` blob (no `fanControl`, 12-entry error log) is
**migrated** rather than reset (`migrateFromV2_()` reads the frozen `LegacyV2*` structs in `EepromStorage.h`, keeps all
settings and error memory, defaults the new fields, then rewrites as v3) — so a reflash during long-running tests
doesn't wipe the error history. Never edit the `LegacyV2*` structs; when bumping to v4, add a `LegacyV3*` copy of the
then-current layout the same way instead of dropping migration. Any other magic/version/checksum mismatch still
formats to defaults.

## Error Memory

Error code definitions live in `src/app/ErrorCodes.h`.

Rules:

- Store only `ErrorCode` values in RAM/EEPROM.
- Error text must live in flash using `static const char ... PROGMEM`.
- Convert error code to display text with `errorCodeToText(...)`.
- Do not add errors that cannot be diagnosed in firmware.

`ErrorLogState::Entry` stores:

- `code`,
- `present`,
- `lastSeenAt`.

Use helpers in `src/app/ErrorLog.h`:

- `addError(...)`: deduplicates by code; if code exists, updates `present` only — `lastSeenAt` is set once, when the
  entry is first created, and is never overwritten afterward. This is what keeps `lastSeenAt` a first-detected
  timestamp (see "Error timestamp semantics" below).
- `upsertError(...)`: add or update, same `lastSeenAt` behavior as `addError`.
- `raiseError(...)`: present=true; same `lastSeenAt` behavior — use `setErrorLastSeenByCode(...)` if you actually need
  to change an existing entry's timestamp.
- `setErrorPresentByCode(...)`
- `setErrorLastSeenByCode(...)`
- `clearErrorPresentFlag(...)`
- `clearAllErrors(...)`
- `hasBlockingHumidifierError(...)`: the shared 5-way error check used by `FarmController::activeRelays()` — keep any
  new consumer going through that method (or this helper directly) rather than re-deriving the condition.

The error log intentionally behaves like an automotive diagnostic memory: an error can be not present but still
remembered with its last seen timestamp.

## UI Architecture

Screens inherit from `Screen` in `src/ui/Screen.h`.

Lifecycle:

- `init()`: one-time setup.
- `loadSymbols()`: load custom LCD characters for the screen.
- `enter()`: initialize screen-local state.
- `tick()`: repeated logic, button repeat, scrolling, etc.
- `render()`: write desired frame to `ScreenRenderer`.
- `leave()`: optional cleanup.

Navigation:

- screens request navigation through `requestScreen(ScreenId::...)`,
- `UI` applies pending screen requests,
- do not directly mutate `uiState.navigation.currentScreen`.

Button callbacks:

- press/release/click/long press are dispatched to the current screen.
- `Confirm` usually advances selected field.
- `ConfirmLongPress` commonly saves settings.
- `Cancel` returns to parent screen without saving unless explicitly designed otherwise.

## LCD Renderer Conventions

Use `ScreenRenderer`; do not write directly to LCD from screens except very early boot messages in `main.cpp`.

Renderer capabilities:

- buffered writes to avoid unnecessary LCD updates,
- `print(...)` with `printf` formatting,
- aligned and centered text,
- blinking ranges relative to the formatted string before alignment,
- marquee scrolling,
- display power-loss recovery (see below).

Display power-loss recovery:

- The LCD can be on a separate power rail from the ESP32 (e.g. ESP32 running on USB while the board's external PSU is
  off) and may not be powered when the display gets initialized. Sending init commands to an unpowered display
  doesn't fail loudly - the I2C writes are simply not acked - so it stays uninitialized until it later gets power, at
  which point it powers up in the HD44780 controller's own reset state, never having received the init sequence.
- `ScreenRenderer::init()` is the single place that runs `lcd.begin()/display()/backlight()`; `main.cpp` does not
  call these itself. It then confirms presence **synchronously, right there in `setup()`**, before any screen
  content is drawn: it probes ack, and if present, blocks (`delay(DISPLAY_HEALTH_CHECK_INTERVAL_MS)`) and probes
  again, repeated for `DISPLAY_PRESENT_CONFIRM_COUNT` (2 default) consecutive successes - the same confidence check
  `pollDisplayHealth()` uses at runtime, just done inline before anything is rendered. This means the common case
  (display was actually fine at boot) never needs a later, visible re-clear once real content is already showing.
  If any probe in that loop nacks, it stops early and leaves `displayPresent_ = false` - genuinely absent, no point
  waiting further here - and `pollDisplayHealth()` picks it up later in `UI::loop()` whenever it actually appears.
- `ScreenRenderer::pollDisplayHealth(now)` runs the same kind of check on an ongoing basis: it probes I2C ack on
  `BoardConfig::lcdAddress` roughly every `DISPLAY_HEALTH_CHECK_INTERVAL_MS`, called every `UI::loop()` tick. On an
  absent-to-present transition it does **not** trust a single ack: on this board the display sits behind a level
  shifter (`hardware/TheMoonFarm-KiCad/level_shifter_5_3_3.kicad_sch`) whose own rail is also ramping up when
  external power is applied, so the I2C expander (PCF8574) can start acking - or ack intermittently - before the
  HD44780 controller behind it is actually able to receive commands reliably. It requires the same
  `DISPLAY_PRESENT_CONFIRM_COUNT` consecutive successful polls before trusting it; any nack in between resets that
  streak to zero.
- Once that streak is met, it re-runs `lcd.begin()/display()/backlight()` and invalidates the render buffer (custom
  chars in CGRAM and all DDRAM content are lost when the display loses power, so a plain redraw of unchanged-looking
  content would otherwise be silently skipped by the diffing buffer) **in the same step**, then reports success.
  Confirmed on real hardware that a single init attempt reliably lands correctly once ack is genuinely stable, so
  there's no separate "init once, then wait longer before trusting it" phase - that was tried and just added latency
  with no benefit. The caller (`UI::loop()`) must then call `loadSymbols()` and force a re-render on the current
  screen - `pollDisplayHealth` returning `true` is the signal to do that.
- This state machine logs to `Serial` (`DISPLAY INIT, confirmed present=<0|1>` / `DISPLAY lost ack` / `DISPLAY
  recovery confirmed, forcing redraw`). Real hardware testing (see git history) drove this design through a few
  iterations - a one-shot probe in `init()` that could falsely mark the display confirmed and skip recovery
  entirely, a "re-init on every poll while waiting" runtime version that caused needless repeated blinking, and an
  earlier version of this same synchronous boot-time check that deferred confirmation to the async poll loop and
  caused a needless second visible redraw a couple seconds into every single boot, even when nothing was wrong -
  before landing on this version. If recovery still looks wrong, check the serial log first instead of guessing at
  new timing constants.
- This only covers a clean "was unpowered, now powered" transition via I2C ack/nack. It does not attempt I2C bus
  lockup recovery (e.g. a slave left mid-transaction with SDA held low), which would need a manual clock-out sequence
  and is a separate, harder problem.

Blinking:

```cpp
const ScreenRenderer::Blinking blink = ScreenRenderer::createBlinking(start, length);
renderer.printCentered(0, 1, 16, blink, "%02u:%02u", hour_, minute_);
```

Blink ranges are indexes in the formatted text, not LCD coordinates after centering. If formatting uses fixed-width
fields, prefer fixed blink indexes. If the value length varies, compute the range from actual formatted structure.

Marquee:

- keep `ScreenRenderer::Marquee` as screen state,
- call `ScreenRenderer::tickMarquee(...)` from `tick()`,
- call `renderer.printMarquee(...)` from `render()`,
- call `ScreenRenderer::resetMarquee(...)` when the displayed text changes.

For slow 16x2 LCDs, use conservative marquee timing. `ErrorLogScreen` uses a slower step and larger gap for readability.

## Custom LCD Symbols

HD44780-style LCDs have only 8 custom character slots. This project sometimes reuses slots per screen or per page.

Guidelines:

- implement `loadSymbols()` on screens that use custom chars,
- `UI::showScreen()` calls `loadSymbols()` before `enter()`,
- `MainScreen` intentionally reloads symbols when changing pages because it needs different icon sets,
- use character code `8` where the LCD library maps it to custom slot `0`; some existing strings rely on this (usage of
  0 will terminate string and add overcomplication for custom symbol printing, that's why such aproach is being used).

**Be careful when touching the LCD UI (`src/ui/`).** Its layout, icons, and screen flow are deliberately designed and
already work well — don't simplify or drop visual elements as a side effect of an unrelated refactor. The 8-slot
limit in particular has already produced non-obvious, intentional workarounds (per-page symbol reloads, slot reuse,
the character-8 trick above); treat that kind of code as a deliberate constraint workaround, not accidental
complexity to "clean up," and re-verify on real hardware (or at minimum reason through the slot budget per screen)
before changing icon/symbol logic.

## Screen-Specific Notes

`MainScreen`:

- pages: time/light, fan, DHT.
- reloads symbols on page changes.

`SettingsScreen`:

- menu entry order must match `onConfirmClick()` routing.
- menu text is stored in `PROGMEM`.

`TestingScreen` and `FanTestingScreen`:

- modify only `farm.testingControl`, never main algorithmic outputs.
- testing mode is enabled/disabled by `UI`.

`ErrorLogScreen`:

- line 1: present/not-present status and the first-detected time of day + date (`HH:MM DD.MM`, decoded from
  `lastSeenAt` via `breakTime()`) — title ("ERROR MEMORY") only shows in the empty-log state, since line 1 is needed
  for status/time whenever an entry exists.
- line 2: marquee text from `ErrorCode`.
- long confirm clears all errors.

## History Log

The device keeps its own long-term record of what happened, independent of any client being connected, so the
companion app can chart the past instead of only the live `state` stream. `src/app/HistoryStore.*` persists,
`src/app/HistoryRecorder.*` decides what to record; wire format: `docs/network-api.md` §4.6 / §5.4.

**Storage (`HistoryStore`).** Raw flash ring on the `history` partition (`0x293000`, ~1.4 MB = 349 sectors ×
170 records), accessed through `esp_partition_*` — no filesystem, no RAM buffer. Each 4 KB sector = 16-byte header
(magic, sequence number, first timestamp, check) + 170 fixed 24-byte records (CRC-8 each: a `SampleRecord` or an
`EventRecord`, `History::Record` union). Records are appended in place (flash only clears bits, so a blank slot is all
`0xFF`); a sector is erased only when the ring advances into it (one ~50 ms erase per 170 records; total wear per
sector is a few hundred cycles per decade at the fastest sample rate). Boot recovery scans sector headers for the
newest sequence and the first free slot of that sector; torn writes are skipped, never overwritten. Positions are
opaque cursors `(sector seq << 8 | slot)`, monotonic in write order. The store is mutex-protected: the main loop
appends, the network task reads. If the partition is missing (`history.ready == false`), everything else still works.
Logic was verified with a host-side simulation (append/wrap/reboot-recovery/torn-write); it has *not* yet been run on
real flash — first hardware check should be the `HISTORY READY ...` serial line and a `get_history` round trip.

**Recording (`HistoryRecorder`).** Read-only observer of `FarmState`, ticks once per second, and logs nothing until
the wall clock is valid (`History::minValidUnixTime`) so timestamps are never bogus.

- *Events* are found by diffing state each tick (error present-bitmask, testing mode, algorithmic pump target with
  its `WateringTrigger`, `ClimateRangeStatus`, control-target config), so changes from the LCD, network API, NTP and
  the controller are all caught identically without hooking each writer. Boot writes a `boot` event (reset reason +
  errors present) and a `config` event. Config events make historical threshold bands reconstructible.
- *Samples* use an **adaptive rate** (constants in `HistoryRecorder.h`): written when a discrete flag flips (relay,
  sensor validity, range flag, testing mode; ≥2 s apart), when an analog value moves since the last sample
  (0.5 °C, 2 %RH, 50 soil counts, 5 duty points; ≥30 s apart), or as a heartbeat (5 min). While anything is out of
  range or an error is present, gaps tighten to 10 s / 60 s. A steady box therefore costs ~300 records/day
  (~6 months of history in the ring), and an incident is captured in detail.
- Invalid sensors are logged as `0` with the validity flag cleared, never as their stale last value.
- Don't add hooks that write history from `FarmController`; if a new fact needs recording, expose it on `FarmState`
  and diff it in `HistoryRecorder::detectEvents_()` / `buildSample_()` (keeping the 24-byte record size; add a new
  `EventKind` rather than growing samples, and update `docs/network-api.md`).
- Not implemented: clearing the log from a client (erasing ~1.4 MB would block the loop for seconds; the ring
  overwrites itself) — reflash the partition or erase it with `esptool.py erase_region 0x293000 0x15D000` for a reset.

## DHT22 driver

Sensors are read with our own `Dht22` class, **not** the Adafruit DHT library (removed from `lib_deps`). The library's
40-bit loop has no early exit: if the data line stalls mid-frame (loose connector, floating line) it waits for ~80
pulse timeouts, each 240 000 `digitalRead` iterations (tens of ms on ESP32), **with interrupts disabled** — which trips
the interrupt watchdog and reboots the device. This was the real root cause of the `ESP_RST_INT_WDT` resets (core
dump: `loopTask` in `DHT::read` → `expectPulse`, plant sensor on `GPIO25`, after a connector started dropping out).
`Dht22::read()` uses a 150 us timeout per pulse and aborts on the first miss, so interrupts are off for at most one
legitimate frame (~5 ms). Failure kind is kept (`Dht22::lastResult()`: no response / lost mid-frame / checksum) and
logged to `Serial` on state changes only (`DHT pin N: read failed - ...` / `recovered after N failed reads`) —
"no response" points at wiring or power, "lost mid-frame" at noise or a marginal contact. After a failed read the
driver also samples the idle line: with nothing driving it the pull-up keeps it high, so a **low** line means the
sensor itself is holding it (`Result::StuckLow`, "latched, needs power cycle") — typically its internal MCU knocked off
course by a supply glitch such as a relay switching mains. Firmware cannot clear that; only unplugging/re-powering the
sensor does. To still catch the milder case, every 3rd consecutive failed read (`recoverAfterFails`) uses a much longer
start pulse (20 ms low, 20 ms settle instead of ~1.1 ms / 1 ms), which sometimes re-syncs a confused sensor. These long
delays happen before interrupts are disabled, but make that one `read()` take up to ~40 ms. Do not reintroduce a
blocking, interrupt-disabled wait without a hard upper bound; anything that disables interrupts must stay well under
the 300 ms interrupt-watchdog limit.

## Crash Diagnostics

- **Core dump to flash** is enabled in the Arduino SDK build; a panic or watchdog reset writes an ELF dump to the
  `coredump` partition (`0x3F0000`, 64 KB). It survives reboots and is overwritten by the next panic. Read it:
  `esptool.py --chip esp32 -p <port> read_flash 0x3F0000 0x10000 coredump.bin`, then
  `esp-coredump --chip esp32 info_corefile --core coredump.bin --core-format raw --gdb
  ~/.platformio/packages/toolchain-xtensa-esp32/bin/xtensa-esp32-elf-gdb .pio/build/esp32dev/firmware.elf`.
  The ELF must be the exact build that was running (the tool checks the app SHA256; symbol addresses only match if
  the code is identical — keep the `firmware.elf` of any build you flash to a field device).
- The history log's `boot` event (`a` = `esp_reset_reason()`) is the fast way to see whether/when a reset happened.
- `main.cpp` prints a `HEALTH` line to `Serial` every 60 s: uptime, free/min-free/largest heap block, loop-task stack
  headroom and the worst per-stage `loop()` time in that window (buttons, farm, history, ui, eeprom, network). A
  `loopMax` far above ~50 ms means something is starving the main loop (this is how the TLS-handshake stall below
  was found).
- Opening the serial port resets the board (CP2102 DTR/RTS auto-reset) — a reset right after connecting a monitor
  is not a crash.

## Serial API Status

Serial is a **plain read-only debug log stream** — `Serial.println`-style output only (RTC-probe status in
`main.cpp`, display-health transitions in `ScreenRenderer`, soil-sensor readings in `FarmController`, DHT failures in `Dht22`, the periodic `HEALTH` line in `main.cpp`). It has no
command parser and is not a control surface. There used to be a text-based request/response protocol here
(`SerialCommandController` / `docs/serial-api.md`); it has been removed now that the network API (below) is the real
control/telemetry surface. Do not add command/response handling back into serial output — if a debug interface needs
request/response semantics, it belongs in the network API instead.

## Network API

`src/net/` is the real control/telemetry surface: a JSON WebSocket API (`/ws`) consumed by a separate companion
application (e.g. Electron or web), running alongside — not replacing — the on-device LCD/button UI. See
`docs/network-api.md` for the full message shapes; this section covers implementation details worth knowing before
touching the code.

- `WifiProvisioning` wraps `WiFiManager` for credential storage and captive-portal setup. **It must be run in
  non-blocking mode** (`setConfigPortalBlocking(false)` + calling `wifiManager_.process()` every `loop()` tick, via
  `WifiProvisioning::process()`). `WiFiManager`'s default `autoConnect()` blocks the whole sketch while its portal is
  up, which would stop `FarmController`/`UI` — relays, fans, climate diagnostics — for as long as Wi-Fi is
  unconfigured. That is unacceptable for a physical grow-box controller: local operation must never depend on Wi-Fi
  being set up, matching "Concurrent Control Surfaces" above. Do not switch this back to blocking mode.
  - Station hostname and the setup AP's SSID are both derived from the chip's MAC address
    (`MoonController-<last 3 MAC bytes>` / `MoonController-<...>-Setup`), not the ESP32 default — gives every
    physical device a stable, unique network identity with no extra storage.
  - `resetAndRestart()` clears saved credentials and restarts the device, so it comes back up in portal mode. This is
    wired to `WifiSettingsScreen`'s long-press-confirm (`src/ui/screens/settings/WifiSettingsScreen.*`), following the
    same "view state + one destructive long-press action" shape as `ErrorLogScreen`.
  - No credentials or connection state are persisted through `EepromStorage`/`AppState` — `WiFiManager` manages its
    own storage. `WifiSettingsScreen` reads status directly from a `WifiProvisioning&` reference passed into its
    constructor (the first screen with a dependency beyond `FarmState`/`UiState`) rather than through `AppState`,
    since no other screen needs Wi-Fi status yet.
- `NetworkApiServer` wraps `esp_https_server`/`esp_http_server` (ESP-IDF's native HTTP(S) server component, called
  directly — not `ESPAsyncWebServer`, which has no mature TLS-server story, see "Secure Channel" below) with a real
  `wss://` listener on `/ws`, started once `WifiProvisioning` reports a station-mode connection (not served during
  AP/portal mode). It holds a `FarmState&` — same shared state the LCD UI reads/writes, per "Concurrent Control
  Surfaces" above, no separate state model.
  - The HTTPS server task is pinned to core 0 (`config.httpd.core_id = 0` in `NetworkApiServer::init()`); `loop()`
    runs on core 1. Unpinned, the TLS handshake (software ECC, ~0.8 s of CPU) preempted `loop()` for its whole
    duration (the server task outranks the loop task) — every browser connection attempt froze fan/relay control and
    diagnostics for almost a second. Keep any long crypto/network work off core 1.
  - `init()` loads the TLS cert/key and the auth token from the `secrets` NVS partition (see "Secure Channel") and
    refuses to start the server at all if any of them are missing — no insecure fallback mode.
  - Per-connection state (`ClientSession`: socket fd, whether it's authenticated, when it connected) lives in a
    fixed-size table (`sessions_`, capacity `maxClientSessions = 4`), keyed by `httpd_req_to_sockfd()`/
    `httpd_get_client_list()` — **not** `esp_http_server`'s own `open_fn`/`close_fn` hooks, which `httpd_ssl_start()`
    likely wires up internally to drive the TLS handshake itself; overriding them risked breaking that silently
    (untested, so left alone). `loop()` reconciles the table against `httpd_get_client_list()` every tick — any
    tracked fd no longer in that list is released, which is also how a plain (non-WS-close-frame) disconnect is
    detected, since there's no close callback to rely on.
  - The `/ws` URI handler (`handleWsRequest_`, static — `esp_http_server` handler pointers are plain C function
    pointers, not `std::function`, so `this` travels via `httpd_uri_t::user_ctx`) is invoked once per WS upgrade
    (`req->method == HTTP_GET`, just claims a session slot) and once per subsequent data frame. An unauthenticated
    session accepts exactly one message type, `auth`; everything else - wrong token, wrong type, malformed JSON -
    returns `ESP_FAIL` from the handler, which `esp_http_server` treats as "close this socket" (see "Secure
    Channel").
  - Session-table robustness (all of it exists because of real "can't reconnect after restarting the app" failures):
    every WS upgrade claims a *fresh* slot (`allocateSession_()` first forgets any entry with the same fd — the OS
    reuses fd numbers at once, and a leftover `authenticated=true` entry used to answer the new client's `auth` with
    `unknown_type` and never send a state); a full table evicts the oldest entry instead of refusing the new client;
    `lru_purge_enable` + `send_wait_timeout = 2` keep half-open sockets of vanished clients from filling the 4 slots
    or stalling the single server task; the 1 s reconcile + broadcast runs *on the server task* via one queued work
    item (`maintenanceWork_`, at most one in flight), so `sessions_` is only ever touched from that task; the
    broadcast only sends to sockets `httpd_ws_get_fd_info()` reports as an *established* WebSocket and drops stale
    entries otherwise (a closed client's entry keeps `authenticated=true` and the OS reuses its fd at once — without
    this check the broadcast injected a frame into the *next* connection's TLS/upgrade, so every second rapid
    reconnect failed with "did not receive a valid HTTP response"); a failed broadcast send only releases the entry,
    never `httpd_sess_trigger_close(fd)` (a late close by fd number kills whoever got that fd next). `init()` is idempotent (the Wi-Fi reconnect path calls it again — it used to
    restart the server on the already-bound port and kill it for good) and `loop()` retries a failed start every 10 s.
  - `WifiProvisioning::process()` disables Wi-Fi modem sleep (latency/dropped mDNS) on every (re)connect, closes the
    setup portal if the station connects on its own, and retries the saved network every 30 s while disconnected and
    nobody is using the portal (otherwise a boot while the router is still down leaves the device in portal mode
    until reboot).
  - Once authenticated, sends the initial `"state"` snapshot, then dispatches `write_setting`/`clear_errors`/`ping`/
    `get_history` the same as before (`get_history` is paged, at most 64 records per reply, so its JSON never needs
    more than a few tens of KB of heap; see "History Log") (`applySettingByKeyValue()` in `src/app/SettingsWriter.*`, `ErrorLog.h` helpers). Replies use
    `httpd_ws_send_frame()` (synchronous, only valid from within the handler that owns `req`).
  - Periodic broadcast (`loop()`, 1000 ms cadence) can't reuse `httpd_ws_send_frame()` since it's not running inside
    a request handler for any of the target connections - it queues a callback via `httpd_queue_work()` (the
    documented pattern for pushing data from outside a handler's own request context), which then sends to every
    authenticated session's fd with `httpd_ws_send_frame_async()`.
  - Once the WSS server starts successfully, also starts mDNS (`ESPmDNS`, part of the Arduino core, no `lib_deps`
    entry needed) advertising the device's existing station hostname (`WifiProvisioning::deviceName()`, passed into
    `init(hostname)`) and a `_wss._tcp` service on port `443` — lets a trusted client reach the device as
    `<hostname>.local` instead of needing to know its IP. Purely a convenience; nothing else depends on it working
    (a client that already knows the IP is unaffected if mDNS resolution fails on its network/OS).
- `main.cpp`'s `serviceNetwork()` ties Wi-Fi and the API server together: pumps `wifiProvisioning.process()` every
  loop, and starts `networkApiServer` exactly once on the absent-to-connected transition (tracked via a local
  `wasConnected` flag).

### Secure Channel

Real TLS (`wss://`), terminated by `esp_https_server`, with a single pre-shared token authenticating the client once
per connection. Full wire protocol: `docs/network-api.md` §1–§2.

**Why not `ESPAsyncWebServer`.** It has no mature *server-side* TLS story on this platform - `WiFiClientSecure` is
built for outbound/client connections, and `wss://` server support is an open gap in `arduino-esp32` itself (see
this project's git history for the sourced GitHub issue). An earlier revision of this API worked around that by
staying on plain `ws://` and sealing each message itself with app-layer AES-256-GCM (HKDF-derived per-connection
key, PSK-based) - real confidentiality/integrity, but not real TLS, which matters because browsers hard-block
`ws://` connections from an `https://` page (mixed content) with no override on non-Chromium browsers. That's what
forced the move to real TLS: `esp_https_server` is a native ESP-IDF component (not an Arduino-ecosystem library),
sitting *underneath* the Arduino framework rather than exposed as a convenient Arduino class - callable directly
from C++ (`#include "esp_https_server.h"`, an `extern "C"` API) once you know it's there. It has native WebSocket
support (`httpd_ws_*` functions) and even a `client_verify_cert_pem` field for full mTLS if ever needed, though this
app doesn't use it. With app-layer AES-GCM now redundant (TLS already covers confidentiality/integrity for the whole
connection), authentication simplified from a full HKDF handshake down to a single compared token - see §2 above.
(Flash budget note: after the history log and range diagnostics the app is at ~87% of its 1.25 MB partition.)
Measured flash delta of the whole swap (`esp_https_server` in, `ESPAsyncWebServer`/`AsyncTCP`/the old AES-GCM module
out): **+70.7 KB** (78.6% → 84.2% of the app partition) - a real cost, unlike the ~5 KB the app-layer-crypto version
cost, but the platform's own X.509/TLS machinery wasn't linked in at all before this, so it was never going to be
free. If flash ever gets tight: `app1` (the second OTA slot - unused, this project reflashes over USB, not OTA) and
most of `spiffs` (unused - no filesystem storage in this firmware) are ~2.7 MB of dead weight in the default
partition table; switching to a single-app partition scheme is the first lever to pull, not a design change.

**Key/cert provisioning.** Same NVS-partition approach as before, extended to three entries instead of one - none of
them ever live in the compiled firmware binary. Namespace `secrets`, partition `secrets` (`partitions.csv`, offset
`0x290000`, carved out of the otherwise-unused `spiffs` partition - the farm's own `nvs` settings/error-log
partition and the `app0`/`app1` offsets are untouched, so provisioning can never disturb saved farm state):
- `token` (32 raw bytes) - compared, not used for key derivation anymore.
- `cert` / `privkey` (PEM, NUL-terminated by `RuntimeSecrets` at load time - `mbedtls_x509_crt_parse` requires the
  NUL to be included in the reported length for a PEM buffer) - a self-signed EC (prime256v1) cert/key pair. EC over
  RSA specifically for size: ~810 bytes combined vs. ~2.8 KB for an equivalent RSA-2048 pair, and it's faster on
  ESP32's AES/ECC-accelerated hardware path anyway.

All three are read at boot in `NetworkApiServer::init()` via `RuntimeSecrets::loadNetworkApiAuthToken()` /
`loadNetworkApiCert()` / `loadNetworkApiPrivateKey()` (`src/app/RuntimeSecrets.*`, `Preferences` with an explicit
`partition_label`, same idiom `EepromStorage` uses for the default NVS partition) - if any are missing, the server
simply doesn't start (logged to serial), no insecure fallback. `cert`/`privkey` are copied into long-lived
`NetworkApiServer` member buffers rather than kept as `init()`-local stack variables: `httpd_ssl_config_t`'s
documented "the config doesn't have to stay valid after the call" only unambiguously covers the top-level struct,
not the PEM buffers it points to, and that ambiguity wasn't worth gambling a use-after-free on.

`tools/generate_secrets_partition.py` generates all three (token via Python's `secrets` module, cert/key via
`openssl`) and the matching NVS partition image (via the `esp-idf-nvs-partition-gen` PyPI package - official
Espressif tooling, not a hand-rolled binary format) - flash that partition on its own with `esptool.py ...
write_flash 0x290000 secrets_partition.bin`, completely independent of reflashing the application. Rotating any of
the three is a ~1-second partition reflash, not a full rebuild. Distribute `secrets_token.hex` and `secrets_cert.pem`
(both gitignored, written by the script) to every trusted client out of band; `secrets_key.pem` (the TLS private
key) never leaves this machine/the partition image.

**Auth flow implementation notes:**
- `ClientSession::authenticated` starts `false` on every new connection; `handleWsRequest_`/`handleFrame_`/
  `handleAuth_` treat any pre-auth message that isn't a valid `{"type":"auth","token":"..."}` (wrong token, wrong
  type, unparseable JSON) as fatal for that connection - handled uniformly by returning `false` up to
  `handleWsRequest_`, which maps it to `ESP_FAIL` (closes the socket).
- A connection that never sends a valid `auth` within `authTimeoutMs` (5 s) is closed proactively from `loop()`
  (`expireStaleAuth_()`, the same pass that reconciles the session table against `httpd_get_client_list()`) via
  `httpd_sess_trigger_close()`, since there's no per-handler timeout mechanism to hook into.
- Token comparison is constant-time (`tokenMatches_()`, XOR-accumulate over all 32 bytes rather than an early-exit
  loop) - still worth doing even though the channel itself is TLS-encrypted now, since a comparison-timing
  side-channel doesn't depend on the transport being observable.
- **Current framing choice**: single pre-shared token, one controller, multiple trusted clients (see the "smart
  garden" note in project memory / past chat for the multi-controller future this deliberately defers). If the
  project moves to multiple controllers, revisit whether a central broker (so clients authenticate once, not once
  per device) is worth the added moving part, rather than extending this per-device scheme outward.

## Current Domain Design Intent

Fan control has two modes, selected by `ClimateTargets::temperatureControlEnabled` (`updateFanControlMode_()` in
`FarmController`):

- disabled (current default): fan duty follows `ManualFanSettings` — a static, user-set duty per fan, no automatic
  adjustment.
- enabled: `computeTemperatureDrivenFanDuty_()` drives both fans off `farm.plantClimate.temperature` vs.
  `climateTargets.temperatureMinC/MaxC` — simple proportional response, not a PID: within the target band, duty is
  the `safeVentilationDutyPercent` baseline (30%); above `maxC`, duty increases by `fanDutyPercentPerDegreeAboveMax`
  (15) per °C of excess, clamped to `fanMaxDutyPercent` (100); below `minC`, duty decreases by
  `fanDutyPercentPerDegreeBelowMin` (10) per °C of deficit, clamped to `fanMinDutyPercent` (10 — never fully off,
  matching the hardware's own floor and the "never let airflow fully stop" stance from "Fault Handling Policy"). If
  the plant sensor is invalid/implausible, falls back to the flat `safeVentilationDutyPercent` baseline instead of
  attempting the calculation — same "not dangerous, degrade to a safe default" bucket as before, this just replaces
  what used to be the *only* behavior in this mode with the *fallback* behavior for when real data isn't available.

Single-fan / circulation-fan layout (`FanControlSettings::climateFans`, network key `fan.climate_fans`):

- `Both` (default): as above, both fans follow the algorithm when temperature control is enabled.
- `IntakeOnly` / `ExhaustOnly`: only that fan is a climate fan (the one that pushes air in / out). The other is a
  *circulation* fan aimed at the plant: it is never driven by temperature control and always follows its
  `ManualFanSettings` duty, so the owner sets it by hand (LCD `ManualFanSetScreen` or `manual_fan.*_duty`).
- Only matters while `temperatureControlEnabled`; with it off both fans are manual regardless of layout.
- `updateFanControlMode_()` starts from the manual duties for both fans and then overrides just the fan(s) the layout
  hands to the algorithm. Fan RPM diagnostics still apply to both fans (a circulation fan that stops is still a fault).
- The layout is exposed only through the network API today; there is deliberately no LCD screen for it yet (the LCD UI
  is constrained, see "LCD Renderer Conventions"). It is included in the history `config` event.
- Caveat: `HumidifierUnderperformance` watches the *intake* DHT as its reference for "is the humidifier raising
  humidity"; that assumption is weakest when the intake fan is the circulation fan.

Testing mode overrides whichever of these (manual or algorithmic) is currently in effect, the same as it overrides
relays — see "Testing Mode Override".

The lamp now follows `LightSchedule` unconditionally (`updateLampSchedule_()` in `FarmController`, called every
`loop()` before `updateActuators_()`): `farm.relays.lampEnabled` is derived purely from the current time of day vs.
`startMinuteOfDay`/`endMinuteOfDay` (handles overnight spans that wrap past midnight; `start == end` means no
schedule configured, lamp stays off). This is deliberately independent of sensor validity or any diagnostic error
state — see "Fault Handling Policy".

All relays now have real control logic (lamp: schedule, humidifier: humidity target + safety interlock, pump:
watering pulse timer + overrun interlock) — none are dead/manual-only outside testing mode anymore.

Testing mode must remain higher priority than all algorithmic outputs at hardware-application time, without stopping the
algorithm from updating normal state.

### Fault Handling Policy

No new sensors are planned, so every failure (sensor read failure/implausible reading, an actuator not producing its
expected effect) is detected indirectly — by timeout or trend, the same way `HumidifierUnderperformance` already
works. When a failure is detected, the response depends on whether continuing without that input is dangerous:

- **Dangerous** — actively guard against it by forcing the actuator off. Examples: the humidifier is not backed by a
  water-level sensor, so "on but humidity isn't rising" is treated as a proxy for "out of water," which is
  potentially unsafe to leave running (`activeRelays()` forces `humidifierEnabled = false` while
  `ErrorCode::HumidifierUnderperformance` is present, regardless of the commanded target); the watering pump is
  220V-relay-switched with no independent flow/level sensing either, and a stuck-on pump is a flooding risk, so it's
  watched by an overrun timer on top of its own pulse duration (`ErrorCode::WateringPumpOverrun`, see "Watering pump
  safety interlock") rather than trusting the primary schedule timer alone.
- **Not dangerous** — degrade to a safe default and log the error, but don't block the function entirely. Examples:
  the lamp keeps following its schedule regardless of any sensor/diagnostic error state (it has no dependency on
  climate sensors to begin with); the fans fall back to a fixed `safeVentilationDutyPercent` instead of freezing at a
  stale or zero duty when the plant sensor feeding the temperature-driven algorithm is invalid/implausible (see
  "Current Domain Design Intent").

When adding a new diagnostic or actuator-control path, decide which bucket it falls into before writing the code —
don't default to either blocking everything or ignoring the failure silently.

## Style And Constraints

- Project language is English only for code, UI strings, comments, and documentation.
- Keep code compact and AVR-friendly.
- Avoid dynamic allocation.
- Prefer fixed-size buffers.
- Use `PROGMEM` for static UI/error strings when they are not expected to change at runtime.
- Do not vendor library source into the repo. Declare dependencies via `lib_deps` in `platformio.ini` instead (see
  "Directory Map" note on `lib/`).
- Keep screen rendering deterministic: stable string widths where possible, explicit blink ranges, no accidental text
  overflow.
- Preserve existing user changes in a dirty worktree.

## Common Tasks

Add a new settings screen:

1. Add `ScreenId`.
2. Add screen class under `src/ui/screens/settings/`.
3. Instantiate it in `main.cpp`.
4. Add it to `UI` constructor, members, `init()`, and `getScreenById()`.
5. Add a settings menu item and route in `SettingsScreen`.
6. Add persisted state to `EepromStorage` only if needed.

Add a new error:

1. Add `ErrorCode`.
2. Add `static const char ... PROGMEM` text in `errorCodeToText`.
3. Add switch case.
4. Raise/clear it using helpers in `ErrorLog.h`.
5. Persisted error memory will include it automatically as a code.

Add persisted setting:

1. Add field to `AppState`.
2. Add it to `EepromStorage::PersistedSettings` or payload.
3. Update `snapshotFromFarm_()` and `applyPayload_()`.
4. Bump `EepromStorage::version_`.
5. Consider defaults for first format after version bump.
