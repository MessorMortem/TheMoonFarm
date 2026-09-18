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
  cross-checked pin table), EEPROM persistence, error codes/log helpers, `SettingsWriter` (shared
  setting validation/apply logic used by the network API), and `RuntimeSecrets` (loads the Network API's
  pre-shared key from its own NVS partition — see "Secure Channel").
- `src/domain/`: hardware-facing controller (`FarmController`).
- `src/core/`: button handling and adjustment repeat helpers.
- `src/net/`: Wi-Fi provisioning, the network API server, and `SecureChannel` (see "Network API" / "Secure
  Channel").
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
  partition. See "Secure Channel".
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
5. `loadNetworkSecrets()` reads the Network API's pre-shared key from its NVS partition and configures
   `SecureChannel` with it (see "Secure Channel") — must happen before anything can accept a WS connection,
6. `wifiProvisioning.init()` starts non-blocking Wi-Fi connect/portal (see "Network API"),
7. buttons are bound,
8. `ui.init()` starts the screen lifecycle.

Main loop:

```cpp
btn.pullEvents();
farmController.loop();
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
- `ErrorLogState`

Runtime/non-persistent state:

- `FanStatus` RPM and current algorithmic duty
- `ClimateState` sensor readings
- `SoilMoistureState` latest ADC reading / derived percentage
- `RelayState` algorithmic relay outputs
- `TestingControlState` temporary hardware override state
- `UiState` navigation state

When adding new state, decide explicitly whether it should be persisted by `EepromStorage`.

## Hardware Control

`FarmController` is the only layer that should directly apply values to hardware pins/peripherals.

Current behavior:

- reads DHT sensors alternately,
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
- future watering automation inputs already exist in state: `dryThresholdRaw` and `dryTriggerDelaySeconds`,
- current implementation reads and stores values only; it does not trigger watering yet.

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
- `TemperatureLowOutOfRangePersistent` / `TemperatureHighOutOfRangePersistent`: active after plant temperature remains
  below/above target bounds continuously for `1 hour` while temperature control is enabled and plant DHT is
  valid/plausible.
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
a plain interval/duration pulse timer, not sensor-driven. When `watering.enabled`, fires an immediate first pulse (same
"run on the first opportunity" convention as the soil-sensor poll), then waits `interval_min` between pulses, each
`duration_s` long. When disabled, `farm.relays.pumpEnabled` is forced to `false` and any in-progress pulse is
abandoned — this actuator never runs unattended by schedule if the owner hasn't opted in. A `duration_s` of `0` never
starts a pulse at all.

Watering pump safety interlock:

- Outside testing mode, pump output is forcibly blocked while `WateringPumpOverrun` is present (see diagnostics
  above) — same shape as the humidifier interlock, applied in `activeRelays()`.
- Testing mode bypasses both the overrun watchdog and this block by design (operator responsibility), same as the
  humidifier.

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
- error log.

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

## Serial API Status

Serial is a **plain read-only debug log stream** — `Serial.println`-style output only (RTC-probe status in
`main.cpp`, display-health transitions in `ScreenRenderer`, soil-sensor readings in `FarmController`). It has no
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
- `NetworkApiServer` wraps `ESPAsyncWebServer` + `AsyncWebSocket` on `/ws`, started once `WifiProvisioning` reports a
  station-mode connection (not served during AP/portal mode). It holds a `FarmState&` — same shared state the LCD UI
  reads/writes, per "Concurrent Control Surfaces" above, no separate state model.
  - On `WS_EVT_CONNECT`, allocates a `ClientSession` (see "Secure Channel" below) and waits for that client's
    handshake — no state is sent until the handshake completes.
  - Once a client's handshake completes, sends it a full `"state"` snapshot. Every `loop()` tick (1000 ms cadence,
    same as `AsyncWebSocket::cleanupClients()`), broadcasts a fresh `"state"` snapshot to every client with a
    completed handshake — each client gets its own AES-GCM-sealed copy (different session key/counter per
    connection), not a single shared `socket_.textAll(...)` — skipped entirely when `socket_.count() == 0`.
  - `WS_EVT_DATA`: before a client's handshake completes, only a `hello` text frame is accepted (see "Secure
    Channel"); after, incoming binary frames are decrypted first, and only the recovered plaintext is parsed as JSON
    and dispatched by `"type"`: `write_setting` goes through `applySettingByKeyValue()` (`src/app/SettingsWriter.*`,
    the same validation/range logic serial used to have, now transport-agnostic); `clear_errors` calls the existing
    `ErrorLog.h` helpers directly; `ping` gets `pong`. Replies to writes/ping are unicast (encrypted) to the
    requesting client, never broadcast.
  - The event handler is a lambda capturing `this` (not a `static` function like the milestone-1 version) so it can
    reach `farm_` — `AsyncWebSocket::onEvent` takes a `std::function`, no extra dependency needed for this.
- `main.cpp`'s `serviceNetwork()` ties the two together: pumps `wifiProvisioning.process()` every loop, and starts
  `networkApiServer` exactly once on the absent-to-connected transition (tracked via a local `wasConnected` flag).

### Secure Channel

`src/net/SecureChannel.*` seals every Network API message after the initial handshake in AES-256-GCM, keyed per
connection from a pre-shared secret. Full wire protocol: `docs/network-api.md` §2.

**Key provisioning.** The PSK deliberately never lives in the compiled firmware binary — it's read at boot from its
own small NVS partition (`secrets`, see `partitions.csv`) via `RuntimeSecrets::loadNetworkApiPsk()`
(`src/app/RuntimeSecrets.*`, using `Preferences` with an explicit `partition_label` the same way `EepromStorage`
uses the default one for farm settings), then handed to `SecureChannel::configurePresharedKey()` once in `setup()`
before anything network-related starts. `tools/generate_secrets_partition.py` generates a fresh random key and the
matching NVS partition image (via the `esp-idf-nvs-partition-gen` PyPI package — official Espressif tooling, not a
hand-rolled binary format) — flash that partition on its own with `esptool.py ... write_flash 0x290000
secrets_partition.bin`, completely independent of reflashing the application. This means: the key never appears in
a build artifact you might share/back up; rotating it is a ~1-second partition reflash, not a full rebuild; and
`partitions.csv` was hand-edited to carve the `secrets` partition out of the (otherwise unused — this firmware has
no filesystem) `spiffs` partition, leaving the farm's own `nvs` settings/error-log partition and the `app0`/`app1`
offsets completely untouched, so key rotation can never disturb saved farm state. Every trusted client needs the
exact same key from `secrets_key.hex` (gitignored, printed once by the generator script), distributed out of band —
it is never sent over the network in any form, not even during the handshake.

**Why not TLS.** ESP32's Arduino framework has no mature story for *server-side* TLS — `WiFiClientSecure` is built
for outbound/client connections, and `wss://` server support is an open gap in `arduino-esp32` itself (see the
project's git history / commit message for the sourced GitHub issue). Rather than fight that, or stand up a
broker/proxy the device doesn't need yet (see "single controller" framing below), the device seals each WS message
individually with AES-256-GCM using a session key derived (HKDF-SHA256) from a pre-shared secret and a fresh nonce
exchanged per connection. This is not a generic TLS replacement — no X.509, no cipher-suite negotiation — but it
gives real confidentiality and per-message integrity against the actual threat model (other, less-trusted devices on
the same Wi-Fi segment), for a fraction of the flash cost: measured delta from adding this was **~5 KB** flash (the
implementation reuses primitives already present rather than pulling in generic mbedTLS SSL/X.509 machinery).

**Implementation notes for future work here:**
- The precompiled mbedTLS shipped with this framework build has `MBEDTLS_HKDF_C` and the software `mbedtls_gcm_*`
  API compiled out of `libmbedcrypto.a` (verified by inspecting the archive's symbols directly — only
  `mbedtls_gcm_self_test` survives). Two workarounds, both already applied in `SecureChannel.cpp`: GCM uses the
  hardware-accelerated `esp_aes_gcm_*` API (`aes/esp_aes_gcm.h`, same call shape as `mbedtls_gcm_*` — and faster,
  since it runs on the AES peripheral) instead of the missing software one; HKDF is hand-rolled from
  `mbedtls_md_hmac` (RFC 5869, simplified to a single expand iteration since the app only ever derives one
  SHA-256-length key) instead of the missing `mbedtls_hkdf`. If a future mbedTLS/framework upgrade re-enables these,
  there's no correctness reason to switch back — the hardware path is strictly better.
- One `ClientSession` slot per connection (`NetworkApiServer::sessions_`, fixed capacity `maxClientSessions = 4`) —
  a small, fixed-size table matching this codebase's "prefer fixed buffers" convention and the realistic number of
  concurrent trusted clients (personal devices, not a public service). A connection whose handshake doesn't complete
  within `handshakeTimeoutMs` (5 s) is closed and its slot freed.
- Any AEAD failure (bad tag, out-of-order/replayed counter) closes the connection immediately rather than trying to
  resync or skip the bad frame — cheap and unambiguous, and consistent with "Fault Handling Policy" below: a channel
  that can't currently be trusted gets shut, not silently tolerated.
- **Current framing choice**: single pre-shared key, one controller, multiple trusted clients (see the "smart
  garden" note in project memory / past chat for the multi-controller future this deliberately defers). If the
  project moves to multiple controllers, revisit whether a central broker (so clients authenticate once, not once
  per device) is worth the added moving part, rather than extending this per-device scheme outward.

## Current Domain Design Intent

Fan control has two modes, selected by `ClimateTargets::temperatureControlEnabled` (`updateFanControlMode_()` in
`FarmController`):

- disabled (current default): fan duty follows `ManualFanSettings` — a static, user-set duty per fan, no automatic
  adjustment.
- enabled: algorithmic fan duty should be adjusted to keep temperature in target range. **Not implemented yet** —
  `updateFanControlMode_()` currently applies a fixed `safeVentilationDutyPercent` (30%) to both fans in this mode
  instead of a real algorithm, so enabling temperature control still guarantees airflow rather than leaving duty
  frozen at whatever it was before (see "Fault Handling Policy" below).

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
  stale or zero duty when temperature-driven control is enabled but has no real algorithm (and, in the future, when
  its sensor inputs are invalid).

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
