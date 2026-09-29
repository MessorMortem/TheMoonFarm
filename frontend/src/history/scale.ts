// Tiny scale/tick helpers for the history chart (kept dependency-free on purpose).

export function niceStep(rawStep: number): number {
  const pow = Math.pow(10, Math.floor(Math.log10(rawStep)));
  const base = rawStep / pow;
  const nice = base <= 1 ? 1 : base <= 2 ? 2 : base <= 5 ? 5 : 10;
  return nice * pow;
}

// Round tick values covering [min, max], and the widened domain they imply.
export function niceTicks(min: number, max: number, target = 5): { ticks: number[]; domain: [number, number] } {
  if (!(max > min)) {
    max = min + 1;
  }
  const step = niceStep((max - min) / Math.max(1, target));
  const lo = Math.floor(min / step) * step;
  const hi = Math.ceil(max / step) * step;
  const ticks: number[] = [];
  for (let v = lo; v <= hi + step / 2; v += step) ticks.push(Number(v.toFixed(10)));
  return { ticks, domain: [lo, hi] };
}

const MINUTE = 60_000;
const HOUR = 60 * MINUTE;
const DAY = 24 * HOUR;
const TIME_STEPS = [MINUTE, 2 * MINUTE, 5 * MINUTE, 10 * MINUTE, 15 * MINUTE, 30 * MINUTE, HOUR, 2 * HOUR, 3 * HOUR, 6 * HOUR, 12 * HOUR, DAY, 2 * DAY, 7 * DAY];

export interface TimeTick {
  t: number;
  label: string;
  major: boolean; // local midnight - drawn with the date
}

// Ticks on round local-time boundaries (whole hours, quarter hours, midnights…), at most `maxTicks` of them.
export function timeTicks(from: number, to: number, maxTicks: number): TimeTick[] {
  const span = to - from;
  const step = TIME_STEPS.find((s) => span / s <= maxTicks) ?? 14 * DAY;
  const first = new Date(from);

  if (step >= DAY) {
    first.setHours(0, 0, 0, 0);
  } else {
    // align to a multiple of `step` since local midnight
    first.setHours(0, 0, 0, 0);
    const sinceMidnight = Math.ceil((from - first.getTime()) / step) * step;
    first.setTime(first.getTime() + sinceMidnight);
  }

  const ticks: TimeTick[] = [];
  for (let t = first.getTime(); t <= to; t += step) {
    const d = new Date(t);
    const midnight = d.getHours() === 0 && d.getMinutes() === 0;
    ticks.push({
      t,
      major: midnight,
      label:
        step >= DAY || midnight
          ? d.toLocaleDateString([], { day: 'numeric', month: 'short' })
          : d.toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' }),
    });
  }
  return ticks;
}

// Index of the last item whose `t` is <= target (binary search), or -1.
export function lastIndexAtOrBefore<T extends { t: number }>(items: T[], target: number): number {
  let lo = 0;
  let hi = items.length - 1;
  let found = -1;
  while (lo <= hi) {
    const mid = (lo + hi) >> 1;
    if (items[mid].t <= target) {
      found = mid;
      lo = mid + 1;
    } else {
      hi = mid - 1;
    }
  }
  return found;
}
