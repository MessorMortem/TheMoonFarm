import { HistoryFlag, type HistoryEventRecord, type HistoryRecord, type HistorySampleRecord } from '../api/types';
import { resetReasonText } from './resetReason';

const soilAdcMax = 4095;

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
      t: record.t * 1000,
      intakeTemp: intakeValid ? record.it / 10 : null,
      intakeHumidity: intakeValid ? record.ih / 10 : null,
      plantTemp: plantValid ? record.pt / 10 : null,
      plantHumidity: plantValid ? record.ph / 10 : null,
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

export function buildConfigEpochs(records: HistoryRecord[], windowEndMs: number): ConfigEpoch[] {
  const configEvents = records.filter((r): r is HistoryEventRecord => isEvent(r) && r.e === 'config' && !!r.cfg);
  const epochs: ConfigEpoch[] = [];

  for (let i = 0; i < configEvents.length; i++) {
    const event = configEvents[i];
    const [tempCtrl, tempMin, tempMax, humCtrl, humMin, humMax, fanLayout] = event.cfg!;
    const end = i + 1 < configEvents.length ? configEvents[i + 1].t * 1000 : windowEndMs;
    epochs.push({
      start: event.t * 1000,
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
        windows.push({ start: open.start, end: event.t * 1000, direction: open.direction, peakValue: open.peakValue });
        open = null;
      }
      continue;
    }

    const direction: RangeDirection = event.a === 1 ? 'low' : 'high';
    if (open) {
      // Direction flipped without an intervening "back in range" - close the previous window here and
      // open a new one; shouldn't normally happen, but keeps the window list well-formed if it does.
      windows.push({ start: open.start, end: event.t * 1000, direction: open.direction, peakValue: open.peakValue });
    }
    open = { start: event.t * 1000, direction, peakValue: event.v !== undefined ? event.v / 10 : null };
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
    const gapMs = (curr.t - prev.t) * 1000;
    if (gapMs <= OFFLINE_GAP_THRESHOLD_MS) continue;

    const isBootBoundary = isEvent(curr) && curr.e === 'boot';
    gaps.push({
      start: prev.t * 1000,
      end: curr.t * 1000,
      resetReason: isBootBoundary ? resetReasonText(curr.a ?? -1) : null,
      activeErrorMask: isBootBoundary ? (curr.m ?? 0) : null,
    });
  }

  return gaps;
}

export interface EventMarker {
  t: number; // ms
  label: string;
  kind: 'boot' | 'watering' | 'error_raised' | 'error_cleared';
}

export function buildEventMarkers(records: HistoryRecord[]): EventMarker[] {
  const markers: EventMarker[] = [];

  for (const record of records) {
    if (!isEvent(record)) continue;
    switch (record.e) {
      case 'boot':
        markers.push({ t: record.t * 1000, label: `Boot (${resetReasonText(record.a ?? -1)})`, kind: 'boot' });
        break;
      case 'watering_started':
        markers.push({
          t: record.t * 1000,
          label: record.a === 2 ? 'Watering (soil-dry)' : 'Watering (schedule)',
          kind: 'watering',
        });
        break;
      case 'error_raised':
        markers.push({ t: record.t * 1000, label: `Error ${record.a} raised`, kind: 'error_raised' });
        break;
      case 'error_cleared':
        markers.push({ t: record.t * 1000, label: `Error ${record.a} cleared`, kind: 'error_cleared' });
        break;
      default:
        break;
    }
  }

  return markers;
}
