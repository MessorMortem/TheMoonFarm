import type { HistoryEventRecord, HistoryRecord } from '../api/types';
import { deviceSecondsToMs } from '../utils/deviceTime';
import { resetReasonText } from './resetReason';

// Short human names for ErrorCode values (docs/network-api.md §5.2, src/app/ErrorCodes.h).
export const ERROR_LABELS: Record<number, string> = {
  1: 'Intake sensor read failed',
  2: 'Plant sensor read failed',
  3: 'Intake sensor implausible',
  4: 'Plant sensor implausible',
  5: 'Humidifier not working',
  6: 'Temperature too low for 1 h',
  7: 'Temperature too high for 1 h',
  8: 'Intake fan has no RPM',
  9: 'Exhaust fan has no RPM',
  10: 'Clock sync (NTP) failed',
  11: 'Pump ran too long',
  12: 'Humidity too low for 1 h',
  13: 'Humidity too high for 1 h',
};

export function errorLabel(code: number | undefined): string {
  return code !== undefined ? (ERROR_LABELS[code] ?? `Error ${code}`) : 'Error';
}

export type EventCategory = 'error' | 'boot' | 'watering' | 'range' | 'testing' | 'config';
// bad = something is wrong now, warn = notable, good = recovered, info = neutral fact, muted = bookkeeping.
export type EventTone = 'bad' | 'warn' | 'good' | 'info' | 'muted';

export interface HistoryEventItem {
  id: number; // the record's cursor - unique and stable
  t: number; // true epoch ms
  category: EventCategory;
  tone: EventTone;
  title: string;
  detail?: string;
}

export const TONE_COLOR: Record<EventTone, string> = {
  bad: '#f2685c',
  warn: '#f0b429',
  good: '#5fd98a',
  info: '#7aa2f7',
  muted: '#8a8f98',
};

// Drawing/sort priority when several events collapse into one marker: the worst one colors the bubble.
export const TONE_RANK: Record<EventTone, number> = { bad: 4, warn: 3, good: 2, info: 1, muted: 0 };

export const CATEGORY_META: Record<EventCategory, { label: string; defaultOn: boolean }> = {
  error: { label: 'Errors', defaultOn: true },
  boot: { label: 'Restarts', defaultOn: true },
  range: { label: 'Out of range', defaultOn: true },
  watering: { label: 'Watering', defaultOn: true },
  testing: { label: 'Testing mode', defaultOn: true },
  config: { label: 'Settings', defaultOn: false },
};

// Reset reasons that mean the firmware did not choose to restart (panic, watchdogs, brownout).
const ABNORMAL_RESETS = new Set([4, 5, 6, 7, 9]);

function errorsInMask(mask: number | undefined): string[] {
  const names: string[] = [];
  for (let code = 1; code < 16; code++) {
    if (mask !== undefined && (mask & (1 << code)) !== 0) names.push(errorLabel(code));
  }
  return names;
}

function describeConfig(cfg: NonNullable<HistoryEventRecord['cfg']>): string {
  const [tempCtrl, tempMin, tempMax, humCtrl, humMin, humMax, layout] = cfg;
  const fans = layout === 1 ? 'intake only' : layout === 2 ? 'exhaust only' : 'both fans';
  return [
    `Temperature ${tempCtrl ? 'auto' : 'manual'} ${tempMin}–${tempMax} °C`,
    `Humidity ${humCtrl ? 'auto' : 'manual'} ${humMin}–${humMax} %`,
    `Climate fans: ${fans}`,
  ].join(' · ');
}

// Turns raw event records into readable, categorised items (samples are ignored).
export function buildEventItems(records: HistoryRecord[]): HistoryEventItem[] {
  const items: HistoryEventItem[] = [];
  let lastBootT = -Infinity;
  let openWatering: HistoryEventItem | null = null;

  for (const record of records) {
    if (record.k !== 'e') continue;
    const t = deviceSecondsToMs(record.t);
    const base = { id: record.c, t };

    switch (record.e) {
      case 'boot': {
        const reason = record.a ?? -1;
        const active = errorsInMask(record.m);
        lastBootT = t;
        items.push({
          ...base,
          category: 'boot',
          tone: ABNORMAL_RESETS.has(reason) ? 'bad' : 'info',
          title: ABNORMAL_RESETS.has(reason) ? 'Controller crashed and restarted' : 'Controller restarted',
          detail: `${resetReasonText(reason)}${active.length ? ` · active errors: ${active.join(', ')}` : ''}`,
        });
        break;
      }
      case 'error_raised':
        items.push({ ...base, category: 'error', tone: 'bad', title: errorLabel(record.a), detail: `Error ${record.a} raised` });
        break;
      case 'error_cleared':
        items.push({ ...base, category: 'error', tone: 'good', title: errorLabel(record.a), detail: `Error ${record.a} cleared` });
        break;
      case 'testing_mode':
        items.push({
          ...base,
          category: 'testing',
          tone: 'warn',
          title: record.a === 1 ? 'Testing mode on' : 'Testing mode off',
          detail: record.a === 1 ? 'Outputs are overridden by hand' : undefined,
        });
        break;
      case 'watering_started':
        openWatering = {
          ...base,
          category: 'watering',
          tone: 'info',
          title: 'Watering',
          detail: record.a === 2 ? 'Soil was dry' : 'By schedule',
        };
        items.push(openWatering);
        break;
      case 'watering_ended':
        // Folded into the start entry as a duration - a start/end pair is one fact, and two markers a few pixels
        // apart only clutter the lane.
        if (openWatering) {
          const seconds = Math.round((t - openWatering.t) / 1000);
          openWatering.detail = `${openWatering.detail} · ${seconds} s`;
          openWatering = null;
        } else {
          items.push({ ...base, category: 'watering', tone: 'muted', title: 'Watering ended' });
        }
        break;
      case 'temp_range':
      case 'humidity_range': {
        const isTemp = record.e === 'temp_range';
        const what = isTemp ? 'Temperature' : 'Humidity';
        const value = record.v !== undefined ? `${(record.v / 10).toFixed(1)} ${isTemp ? '°C' : '%'}` : undefined;
        items.push({
          ...base,
          category: 'range',
          tone: record.a === 0 ? 'good' : 'bad',
          title: record.a === 0 ? `${what} back in range` : `${what} ${record.a === 1 ? 'below' : 'above'} range`,
          detail: value,
        });
        break;
      }
      case 'config':
        if (record.cfg) {
          items.push({
            ...base,
            category: 'config',
            tone: 'muted',
            // A config record written right after a boot is just the baseline snapshot, not a change.
            title: t - lastBootT < 3000 ? 'Settings at startup' : 'Settings changed',
            detail: describeConfig(record.cfg),
          });
        }
        break;
    }
  }

  return items;
}

export interface EventCluster {
  x: number; // px, mean position
  t0: number;
  t1: number;
  tone: EventTone;
  events: HistoryEventItem[];
}

// Groups events whose markers would sit within `minGapPx` of each other so a burst reads as one bubble with a count
// instead of a wall of overlapping labels. Events must be sorted by time.
export function clusterEvents(events: HistoryEventItem[], toX: (t: number) => number, minGapPx: number): EventCluster[] {
  const clusters: EventCluster[] = [];
  let current: EventCluster | null = null;
  let lastX = -Infinity;

  for (const event of events) {
    const x = toX(event.t);
    if (current && x - lastX <= minGapPx) {
      current.events.push(event);
      current.t1 = event.t;
      current.x = (current.x * (current.events.length - 1) + x) / current.events.length;
      if (TONE_RANK[event.tone] > TONE_RANK[current.tone]) current.tone = event.tone;
    } else {
      current = { x, t0: event.t, t1: event.t, tone: event.tone, events: [event] };
      clusters.push(current);
    }
    lastX = x;
  }

  return clusters;
}
