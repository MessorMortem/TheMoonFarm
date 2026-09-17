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

The current control surface is a request/response serial protocol (see `docs/serial-api.md`), implemented by
`SerialCommandController`. **This protocol is deprecated** — it exists only for manual/debug use. The intended
long-term interface is a network API exposed by the ESP32 for a future companion application; that network API does
not exist yet and is planned future work. See "Serial API Status (Deprecated)" below for what this means for ongoing
tasks.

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
`docs/serial-api.md`) aligned with the current implementation so future agents and tools can rely on them.

**Pin/wiring changes are part of this rule.** `src/app/BoardConfig.h` and the KiCad hardware project
(`hardware/TheMoonFarm-KiCad/`) are separate artifacts and must be kept in sync. Any change to a `BoardConfig.h` pin
constant or to a schematic net's GPIO assignment must be cross-checked against the other side and reflected in
`docs/pinout.md` in the same task.

## Directory Map

- `src/main.cpp`: global object wiring, Arduino `setup()` and `loop()`.
- `src/app/`: application state, board pin/config constants (`BoardConfig.h`, see `docs/pinout.md` for the
  cross-checked pin table), EEPROM persistence, error codes/log helpers, and the deprecated `SerialCommandController`
  debug interface (see "Serial API Status (Deprecated)").
- `src/domain/`: hardware-facing controller (`FarmController`).
- `src/core/`: button handling and adjustment repeat helpers.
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

## Runtime Flow

`main.cpp` constructs global state and services:

1. `AppState appState`
2. `EepromStorage eepromStorage(appState.farm)`
3. `SerialCommandController serialController(appState.farm)` (deprecated debug interface)
4. `FarmController farmController(appState.farm)`
5. `ScreenRenderer renderer(lcd)`
6. all screen instances
7. `UI ui(...)`

Startup order matters:

1. initialize serial / I2C / LCD,
2. a short startup clock probe attempts to read the external RTC and, when valid, seeds `TimeLib` system time,
3. `eepromStorage.init()` loads persisted settings and error memory into `appState.farm`,
4. `farmController.init()` initializes sensors/relays/fans from loaded state,
5. `serialController.init()` (deprecated debug interface, currently a no-op),
6. buttons are bound,
7. `ui.init()` starts the screen lifecycle.

Main loop:

```cpp
serialController.tick();
btn.pullEvents();
farmController.loop();
ui.loop();
eepromStorage.sync();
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

Humidifier safety interlock:

- Outside testing mode, humidifier output is forcibly blocked when humidity control is disabled, or when any blocking
  diagnostic is present **with `present=true`** (`DHT read failed`, `DHT implausible`, `HumidifierUnderperformance`).
  Historical entries with `present=false` must not block startup.
- Testing mode bypasses this block by design (operator responsibility).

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
- `hasBlockingHumidifierError(...)`: the shared 5-way error check used by both `FarmController`'s actual relay
  application and `SerialCommandController`'s debug echo — keep both call sites going through this helper rather than
  re-deriving the condition.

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
  call these itself. `init()` always runs them unconditionally (even if the display already acks), because acking
  now doesn't prove an *earlier* init attempt actually landed - don't reintroduce a redundant call elsewhere and
  assume presence at that point means "already correctly initialized".
- `ScreenRenderer::pollDisplayHealth(now)` probes I2C ack on `BoardConfig::lcdAddress` roughly every
  `DISPLAY_HEALTH_CHECK_INTERVAL_MS` (1s default). `UI::loop()` calls it every tick. On an absent-to-present
  transition it does **not** trust a single ack: on this board the display sits behind a level shifter
  (`hardware/TheMoonFarm-KiCad/level_shifter_5_3_3.kicad_sch`) whose own rail is also ramping up when external power
  is applied, so the I2C expander (PCF8574) can start acking - or ack intermittently - before the HD44780 controller
  behind it is actually able to receive commands reliably. Isolated nacks are tolerated
  (`DISPLAY_ABSENT_DEBOUNCE_COUNT` consecutive nacks before the settle window resets).
- On the first ack seen (past that nack-debounce), it runs `lcd.begin()/display()/backlight()` **exactly once**, not
  repeatedly - confirmed on real hardware that a single (re)init already lands correctly once ack is genuinely
  regained, and `lcd.begin()` physically clears the display each time it runs, so repeating it on every poll for the
  whole settle window was visibly disruptive (a blink per second) for no benefit. After that one init, it just waits
  for ack to hold continuously for `DISPLAY_SETTLE_MS` (5s default) without touching the display again, then
  invalidates the render buffer (custom chars in CGRAM and all DDRAM content are lost when the display loses power,
  so a plain redraw of unchanged-looking content would otherwise be silently skipped by the diffing buffer) and
  reports success. The caller (`UI::loop()`) must then call `loadSymbols()` and force a re-render on the current
  screen - `pollDisplayHealth` returning `true` is the signal to do that.
- This state machine logs to `Serial` (`DISPLAY lost ack` / `DISPLAY ack regained, re-initialized once, confirming
  stability` / `DISPLAY recovery confirmed, forcing redraw`). Real-hardware testing (see git history) found and fixed
  two related bugs this way: `ScreenRenderer::init()` used to trust its own one-shot post-init probe, which could
  mark the display "confirmed" on a false-positive ack and permanently skip this whole mechanism for that boot; and
  the original "re-init on every poll" design caused needless repeated blinking. If recovery still looks wrong, check
  the serial log first instead of guessing at new timing constants - the constants here are informed by one round of
  real testing, not a full characterization of the hardware's power-up timing.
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

## Serial API Status (Deprecated)

`SerialCommandController` (`src/app/SerialCommandController.*`) and `docs/serial-api.md` implement the text-based
request/response serial protocol described there. **This protocol is deprecated.**

- It exists only as a manual/debug interface, not a product-facing control surface.
- The intended long-term control interface is a **network API** exposed by the ESP32 over Wi-Fi — REST or, preferably,
  a socket-based protocol (e.g. WebSocket) for the always-on control/telemetry link. This network API does not exist
  yet and is planned future work; process and test coverage for it are also expected to be introduced later.
- The control UI for this API is a separate client application (e.g. an Electron app or a web app) that talks to the
  ESP32 over the local network — it does not run on the device itself. This is in addition to, not a replacement for,
  the on-device LCD/button UI (`src/ui/`). See "Concurrent Control Surfaces" above for how the two coexist.
- **The command/response protocol (`READ`/`WRITE ...`) is being cut entirely, not migrated.** Do not extend it: no new
  commands, scopes, or setting keys. Once the network API exists, `SerialCommandController`'s parsing/command logic
  should be removed rather than kept as a fallback.
- Serial's remaining long-term role, if any, is a **read-only diagnostic log stream** (plain `Serial.println`-style
  output, like the existing RTC-probe and soil-sensor debug prints in `main.cpp`/`FarmController`) — not a
  request/response protocol with its own parser and grammar to maintain. Don't build read/write command handling into
  that log output.
- When the network API is designed and implemented, fully removing the command/response protocol must be an explicit,
  tracked step of that work: delete `SerialCommandController.{h,cpp}`, remove `serialController` wiring from
  `main.cpp`, and delete `docs/serial-api.md`. Do not let it linger as unused code once the network API replaces it.

## Current Domain Design Intent

Fan control has two modes, selected by `ClimateTargets::temperatureControlEnabled` (`updateFanControlMode_()` in
`FarmController`):

- disabled (current default): fan duty follows `ManualFanSettings` — a static, user-set duty per fan, no automatic
  adjustment.
- enabled: algorithmic fan duty should be adjusted to keep temperature in target range. **Not implemented yet** —
  `updateFanControlMode_()` currently leaves `farm.fanStatus.*Duty` untouched in this mode.

Testing mode overrides whichever of these (manual or algorithmic) is currently in effect, the same as it overrides
relays — see "Testing Mode Override".

Future control logic, not yet implemented:

- lamp follows schedule,
- pump follows watering schedule,
- humidifier follows humidity control targets.

Testing mode must remain higher priority than all algorithmic outputs at hardware-application time, without stopping the
algorithm from updating normal state.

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
