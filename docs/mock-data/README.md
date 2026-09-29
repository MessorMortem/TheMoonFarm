# Mock data for frontend development

Fixtures for building the companion app UI against, without needing a live device. Message shapes match
`docs/network-api.md` — read that first for field meanings.

## Real, captured from a live device (`tools/capture_mock_state.py`)

- `state-sample.json` — one raw `state` snapshot, exactly as received.
- `state-stream.jsonl` — ~60s of real periodic `state` broadcasts, one JSON object per line
  (`{"captured_at": <unix ts>, "message": <state>}`), for testing how values actually drift/update live.
- `pong-sample.json` — the `pong` reply to `ping`.

Captured 2026-09-22 from a device with both DHT sensors disconnected and the soil sensor unplugged — that's
why `state-sample.json`/`state-stream.jsonl` show `intake`/`plant` as `valid: false` and errors 1/2 present.
Re-run `uv run tools/capture_mock_state.py --host <device>` any time to refresh these against real hardware.

## Synthetic, hand-built to match the documented schema (`scenarios/`)

The live device only ever shows you the one state it happens to be in — these fill in cases that are
inconvenient, slow, or unsafe to reproduce on demand:

- `scenarios/healthy.json` — everything nominal: sensors valid, control loops on, no errors.
- `scenarios/all-errors-active.json` — all 11 documented error codes present at once, to stress-test list
  rendering/scrolling. Not physically realistic (codes 6 and 7 can't both be true), it's a rendering
  stress case, not a real device state.
- `scenarios/errors-mixed-history.json` — `errors.count` (4, total logged) deliberately differs from the
  number of `present: true` entries (1) — the same active-vs-logged distinction that tripped up
  `tools/ws_test_client.py` early on. Use this to check the UI computes an "active" badge from
  `entries[].present`, not from `count`.
- `scenarios/testing-mode.json` — `testing_mode: true`, relay/fan `active` mirrors `target` exactly
  (testing mode bypasses the humidifier safety interlock).
- `scenarios/watering-active.json` — a watering pulse in progress (`pump` on) with dry-ish soil.
- `scenarios/boundary-settings.json` — every setting pushed to its documented min/max from the table in
  `docs/network-api.md` §5.1, plus sensor values at their display extremes — for number formatting/width
  checks, not a realistic device state.

**Note:** `scenarios/*.json` were updated for the newest firmware (`settings.fan`, `sensors.plant.temp_range`/
`humidity_range`, top-level `history`, error codes 12/13). `state-sample.json`/`state-stream.jsonl` are real captures
from before those fields existed, so they lack them — treat the new fields as optional when reading those.

## History log (`history-sample.json`)

Synthetic `history` reply (`docs/network-api.md` §4.6) covering one 24 h window with a heat excursion: `temp_range`
events, a delayed `error_raised` 7 and its `error_cleared`, watering pulses, and relay/lamp flag changes. Packed into a
single page for convenience — real replies are at most 64 records, paged via `next`/`more`. Values are tenths.

## Non-`state` message shapes (`protocol-responses.json`)

`write_setting_result`/`clear_errors_result`/`error` replies and their documented error strings, transcribed
from `docs/network-api.md` rather than captured live — triggering the failure paths for real would mean
sending bad writes to actual hardware, which this mock set intentionally avoids.
