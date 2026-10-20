import { HistoryFlag, type Settings, type HistoryEventRecord, type HistoryRecord, type HistorySampleRecord } from '../api/types';
import { resetReasonText } from './resetReason';
import { deviceSecondsToMs } from '../utils/deviceTime';

const soilAdcMax = 4095;

// The firmware's own plausibility bounds for a DHT reading (FarmController diagnostics): a value outside them is a
// sensor glitch, not weather, so it is dropped from the chart instead of wrecking the axis scale.
const tempMinC = -10;
const tempMaxC = 60;

function plausible(value: number, min: number, max: number): number | null {
  return value >= min && value <= max ? value : null;
}

function soilPercentFromRaw(raw: number): number {
  const pct = 100 - (raw / soilAdcMax) * 100;
  return Math.min(100, Math.max(0, pct));
}

export interface ChartSamplePoint {
  t: number; // ms
  intakeTemp: number | null;
  intakeHumidity: number | null;
  plantTemp: number | null;
  plantHumidity: number | null;
  soilPct: number | null;
  intakeDuty: number;
  exhaustDuty: number;
  intakeRpm: number | null;
  exhaustRpm: number | null;
  pump: boolean;
  humidifier: boolean;
  lamp: boolean;
  testingMode: boolean;
  errorPresent: boolean;
}

function isSample(r: HistoryRecord): r is HistorySampleRecord {
  return r.k === 's';
}

function isEvent(r: HistoryRecord): r is HistoryEventRecord {
  return r.k === 'e';
}

// Builds the flat point series the main chart's <Line>s read from directly (recharts draws the
// sample-and-hold step itself via type="stepAfter" - records are already the real device sample
// spacing, not resampled to a fixed interval, see docs/network-api.md §4.6).
export function buildSamplePoints(records: HistoryRecord[]): ChartSamplePoint[] {
  const points: ChartSamplePoint[] = [];
  let previousWasBoot = false;

  for (const record of records) {
    if (isEvent(record)) {
      previousWasBoot = record.e === 'boot';
      continue;
    }
    if (!isSample(record)) continue;

    const f = record.f;
    const intakeValid = (f & HistoryFlag.IntakeDhtValid) !== 0;
    const plantValid = (f & HistoryFlag.PlantDhtValid) !== 0;
    const soilValid = (f & HistoryFlag.SoilValid) !== 0;

    points.push({
      t: deviceSecondsToMs(record.t),
      intakeTemp: intakeValid ? plausible(record.it / 10, tempMinC, tempMaxC) : null,
      intakeHumidity: intakeValid ? plausible(record.ih / 10, 0, 100) : null,
      plantTemp: plantValid ? plausible(record.pt / 10, tempMinC, tempMaxC) : null,
      plantHumidity: plantValid ? plausible(record.ph / 10, 0, 100) : null,
      soilPct: soilValid ? soilPercentFromRaw(record.sr) : null,
      intakeDuty: record.id,
      exhaustDuty: record.ed,
      // The sample taken right after a boot event reports a firmware RPM-capture artifact (spurious
      // high value) - drop it rather than plot a fake spike (see history handoff notes).
      intakeRpm: previousWasBoot ? null : record.ir,
      exhaustRpm: previousWasBoot ? null : record.er,
      pump: (f & HistoryFlag.Pump) !== 0,
      humidifier: (f & HistoryFlag.Humidifier) !== 0,
      lamp: (f & HistoryFlag.Lamp) !== 0,
      testingMode: (f & HistoryFlag.TestingMode) !== 0,
      errorPresent: (f & HistoryFlag.ErrorPresent) !== 0,
    });
    previousWasBoot = false;
  }

  return points;
}

export interface ConfigEpoch {
  start: number; // ms
  end: number; // ms
  tempCtrl: boolean;
  tempMinC: number;
  tempMaxC: number;
  humCtrl: boolean;
  humMin: number;
  humMax: number;
  fanLayout: number;
}

// `config` events are only written at boot and when a control target changes, so a loaded window frequently holds none
// (or the first one lies well after its start) even though the bands were in force the whole time. Those stretches are
// filled in rather than left blank: with no event at all from the device's current settings, and before the first
// event from that event's own config (the best available guess - the common case is a boot event, which re-states
// unchanged settings).
export function buildConfigEpochs(
  records: HistoryRecord[],
  windowStartMs: number,
  windowEndMs: number,
  current?: Settings,
): ConfigEpoch[] {
  const configEvents = records.filter((r): r is HistoryEventRecord => isEvent(r) && r.e === 'config' && !!r.cfg);
  const epochs: ConfigEpoch[] = [];

  for (let i = 0; i < configEvents.length; i++) {
    const event = configEvents[i];
    const [tempCtrl, tempMin, tempMax, humCtrl, humMin, humMax, fanLayout] = event.cfg!;
    const end = i + 1 < configEvents.length ? deviceSecondsToMs(configEvents[i + 1].t) : windowEndMs;
    epochs.push({
      start: deviceSecondsToMs(event.t),
      end,
      tempCtrl: tempCtrl !== 0,
      tempMinC: tempMin,
      tempMaxC: tempMax,
      humCtrl: humCtrl !== 0,
      humMin,
      humMax,
      fanLayout,
    });
  }

  if (epochs.length > 0) {
    if (epochs[0].start > windowStartMs) epochs.unshift({ ...epochs[0], start: windowStartMs, end: epochs[0].start });
  } else if (current && windowEndMs > windowStartMs) {
    epochs.push({
      start: windowStartMs,
      end: windowEndMs,
      tempCtrl: current.temperature.ctrl,
      tempMinC: current.temperature.min_c,
      tempMaxC: current.temperature.max_c,
      humCtrl: current.humidity.ctrl,
      humMin: current.humidity.min,
      humMax: current.humidity.max,
      fanLayout: current.fan?.climate_fans === 'intake' ? 1 : current.fan?.climate_fans === 'exhaust' ? 2 : 0,
    });
  }

  return epochs;
}

export type RangeDirection = 'low' | 'high';

export interface RangeWindow {
  start: number; // ms
  end: number; // ms
  direction: RangeDirection;
  peakValue: number | null; // tenths-derived real value at entry, for labeling
}

// Pairs "entered range" events (a: 1 below min / 2 above max) with the next "back in range" (a: 0) of the
// same kind. An entry with no exit in the loaded window is left open to windowEndMs; an exit with no
// matching entry in the loaded window (the excursion started before our data begins) is opened back to
// windowStartMs - see the history handoff notes ("окно тянуть до края графика").
export function buildRangeWindows(
  records: HistoryRecord[],
  eventKind: 'temp_range' | 'humidity_range',
  windowStartMs: number,
  windowEndMs: number,
): RangeWindow[] {
  const events = records.filter((r): r is HistoryEventRecord => isEvent(r) && r.e === eventKind);
  const windows: RangeWindow[] = [];
  let open: { start: number; direction: RangeDirection; peakValue: number | null } | null = null;

  for (const event of events) {
    if (event.a === 0) {
      if (open) {
        windows.push({ start: open.start, end: deviceSecondsToMs(event.t), direction: open.direction, peakValue: open.peakValue });
        open = null;
      }
      continue;
    }

    const direction: RangeDirection = event.a === 1 ? 'low' : 'high';
    if (open) {
      // Direction flipped without an intervening "back in range" - close the previous window here and
      // open a new one; shouldn't normally happen, but keeps the window list well-formed if it does.
      windows.push({ start: open.start, end: deviceSecondsToMs(event.t), direction: open.direction, peakValue: open.peakValue });
    }
    open = { start: deviceSecondsToMs(event.t), direction, peakValue: event.v !== undefined ? event.v / 10 : null };
  }

  if (open) {
    windows.push({ start: open.start, end: windowEndMs, direction: open.direction, peakValue: open.peakValue });
  }

  // If the very first window's direction implies it was already active when our data starts (inferred by
  // it being an "exit"-only window with no paired entry, i.e. one that begins exactly at windowStartMs
  // because there was nothing earlier to anchor it to), the loop above already used the exit event's own
  // timestamp as a same-point start - stretch it back to the left edge instead.
  if (windows.length > 0 && windows[0].start > windowStartMs && events.length > 0 && events[0].a === 0) {
    windows[0] = { ...windows[0], start: windowStartMs };
  }

  return windows;
}

export interface OfflineGap {
  start: number; // ms
  end: number; // ms
  resetReason: string | null;
  activeErrorMask: number | null;
}

const OFFLINE_GAP_THRESHOLD_MS = 15 * 60 * 1000; // ~3x the calm-period heartbeat (5 min)

// A gap between two consecutive loaded records (any kind) bigger than a normal heartbeat means nothing
// was logged for that stretch - the device was off, crashed, or the history partition was unavailable.
// Labeled with the reset reason when the record right after the gap is a `boot` event.
export function buildOfflineGaps(records: HistoryRecord[]): OfflineGap[] {
  const gaps: OfflineGap[] = [];

  for (let i = 1; i < records.length; i++) {
    const prev = records[i - 1];
    const curr = records[i];
    const gapMs = (curr.t - prev.t) * 1000; // a difference, unaffected by the device offset
    if (gapMs <= OFFLINE_GAP_THRESHOLD_MS) continue;

    const isBootBoundary = isEvent(curr) && curr.e === 'boot';
    gaps.push({
      start: deviceSecondsToMs(prev.t),
      end: deviceSecondsToMs(curr.t),
      resetReason: isBootBoundary ? resetReasonText(curr.a ?? -1) : null,
      activeErrorMask: isBootBoundary ? (curr.m ?? 0) : null,
    });
  }

  return gaps;
}

const SMOOTHED_KEYS = ['intakeTemp', 'intakeHumidity', 'plantTemp', 'plantHumidity', 'soilPct', 'intakeRpm', 'exhaustRpm'] as const;

// Time-weighted moving average of the measured series (duty stays as commanded). Samples are an irregular
// sample-and-hold record, so each reading counts for as long as it was held, not once per record - otherwise the dense
// bursts logged while something is changing (e.g. right after watering) would dominate the average. The window is
// centred on each sample and only valid (non-null) time contributes; a sample that was null stays null so sensor
// dropouts still break the line.
export function smoothPoints(points: ChartSamplePoint[], windowMs: number, endMs: number): ChartSamplePoint[] {
  if (points.length < 2 || windowMs <= 0) return points;
  const half = windowMs / 2;
  const n = points.length;
  const times = points.map((p) => p.t);
  const result = points.map((p) => ({ ...p }));

  for (const key of SMOOTHED_KEYS) {
    // Prefix sums at every record time: integral of value*dt and total valid dt, over the held intervals.
    const integral = new Float64Array(n + 1);
    const valid = new Float64Array(n + 1);
    for (let i = 0; i < n; i++) {
      const v = points[i][key];
      const dt = Math.max(0, (i + 1 < n ? times[i + 1] : Math.max(endMs, times[i])) - times[i]);
      integral[i + 1] = integral[i] + (v === null ? 0 : v * dt);
      valid[i + 1] = valid[i] + (v === null ? 0 : dt);
    }
    // Cumulative value at an arbitrary time (the partial interval is added in proportion).
    const cumulative = (arr: Float64Array, t: number, perUnit: (i: number) => number): number => {
      if (t <= times[0]) return 0;
      let lo = 0;
      let hi = n - 1;
      while (lo < hi) {
        const mid = (lo + hi + 1) >> 1;
        if (times[mid] <= t) lo = mid;
        else hi = mid - 1;
      }
      const end = lo + 1 < n ? times[lo + 1] : Math.max(endMs, times[lo]);
      return arr[lo] + perUnit(lo) * Math.max(0, Math.min(t, end) - times[lo]);
    };
    const integralAt = (t: number) => cumulative(integral, t, (i) => points[i][key] ?? 0);
    const validAt = (t: number) => cumulative(valid, t, (i) => (points[i][key] === null ? 0 : 1));

    for (let i = 0; i < n; i++) {
      if (points[i][key] === null) continue;
      const a = times[i] - half;
      const b = times[i] + half;
      const dv = validAt(b) - validAt(a);
      if (dv > 0) (result[i][key] as number | null) = (integralAt(b) - integralAt(a)) / dv;
    }
  }
  return result;
}
