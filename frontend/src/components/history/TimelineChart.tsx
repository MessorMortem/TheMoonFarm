import { useEffect, useMemo, useRef, useState } from 'react';
import { useTheme } from '@mui/material/styles';
import type { ChartSamplePoint, ConfigEpoch, OfflineGap, RangeWindow } from '../../history/transform';
import { TONE_COLOR, clusterEvents, type EventCluster, type HistoryEventItem } from '../../history/events';
import { lastIndexAtOrBefore, niceTicks, timeTicks } from '../../history/scale';
import { useElementWidth } from '../../hooks/useElementWidth';
import { BOOLEAN_TRACKS, type SeriesDef } from './seriesConfig';

// One SVG holds the value plot, the event lane and the relay tracks on a single shared time axis, so everything lines
// up by construction and pointer interaction (hover readout, drag-to-zoom, event bubbles) works in one coordinate
// system.

const LEFT = 84; // wide enough for the relay track labels, which sit in the same column as the y-axis numbers
const RIGHT_BASE = 52;
const RPM_AXIS_WIDTH = 50;
const TOP = 20;
const PLOT_H = 300;
const LANE_GAP = 10;
const LANE_H = 30;
const TRACK_H = 14;
const TRACK_GAP = 4;
const AXIS_H = 26;
const CLUSTER_PX = 16;

const RANGE_LOW_COLOR = '#5bc8e8';
const RANGE_HIGH_COLOR = '#f2685c';
const OFFLINE_COLOR = '#8a8f98';

type Selection = { startX: number; currentX: number };

interface Hover {
  viewKey: string;
  x: number;
  t: number;
  cluster: EventCluster | null;
}

function stepPath(items: { x: number; y: number | null }[], xEnd: number): string {
  let d = '';
  let started = false;
  let last: { x: number; y: number } | null = null;
  for (const p of items) {
    if (p.y === null) {
      // close the hold up to the gap, then break the line
      if (last) d += `H${p.x.toFixed(1)}`;
      started = false;
      last = null;
      continue;
    }
    d += started ? `H${p.x.toFixed(1)}V${p.y.toFixed(1)}` : `M${p.x.toFixed(1)},${p.y.toFixed(1)}`;
    started = true;
    last = { x: p.x, y: p.y };
  }
  if (last) d += `H${Math.max(last.x, xEnd).toFixed(1)}`;
  return d;
}

// Smoothed readings are averages, not held samples, so they are joined by straight lines instead of steps.
function linePath(items: { x: number; y: number | null }[]): string {
  let d = '';
  let started = false;
  for (const p of items) {
    if (p.y === null) {
      started = false;
      continue;
    }
    d += `${started ? 'L' : 'M'}${p.x.toFixed(1)},${p.y.toFixed(1)}`;
    started = true;
  }
  return d;
}

function formatValue(key: string, v: number | null): string {
  if (v === null) return '—';
  if (key.endsWith('Temp')) return `${v.toFixed(1)} °C`;
  if (key.endsWith('Rpm')) return `${Math.round(v)} rpm`;
  if (key.endsWith('Duty')) return `${Math.round(v)} %`;
  return `${v.toFixed(1)} %`;
}

export function TimelineChart({
  points,
  series,
  smooth,
  visibleSeries,
  view,
  latestT,
  configEpochs,
  tempRangeWindows,
  humidityRangeWindows,
  offlineGaps,
  events,
  selectedEventId,
  onSelectEvent,
  onZoomTo,
  onPan,
  onZoomBy,
  onResetZoom,
}: {
  points: ChartSamplePoint[];
  series: SeriesDef[];
  smooth: boolean;
  visibleSeries: Set<string>;
  view: [number, number];
  latestT: number;
  configEpochs: ConfigEpoch[];
  tempRangeWindows: RangeWindow[];
  humidityRangeWindows: RangeWindow[];
  offlineGaps: OfflineGap[];
  events: HistoryEventItem[];
  selectedEventId: number | null;
  onSelectEvent: (id: number | null) => void;
  onZoomTo: (from: number, to: number) => void;
  onPan: (deltaMs: number) => void;
  onZoomBy: (factor: number, anchorT: number) => void;
  onResetZoom: () => void;
}) {
  const theme = useTheme();
  const { ref, width } = useElementWidth<HTMLDivElement>();
  const svgRef = useRef<SVGSVGElement | null>(null);
  const [rawHover, setHover] = useState<Hover | null>(null);
  const [selection, setSelectionState] = useState<Selection | null>(null);
  // Mirrors `selection` synchronously: a fast drag can deliver pointerup before React has re-rendered with the
  // latest move, and the gesture must still resolve to what the pointer actually did.
  const selectionRef = useRef<Selection | null>(null);
  const setSelection = (next: Selection | null) => {
    selectionRef.current = next;
    setSelectionState(next);
  };

  const showRpm = visibleSeries.has('intakeRpm') || visibleSeries.has('exhaustRpm');
  const right = RIGHT_BASE + (showRpm ? RPM_AXIS_WIDTH : 0);
  const plotW = Math.max(100, width - LEFT - right);
  const [v0, v1] = view;
  const viewKey = `${Math.round(v0)}:${Math.round(v1)}:${width}`;
  const hover = rawHover && rawHover.viewKey === viewKey ? rawHover : null;
  const span = Math.max(1, v1 - v0);

  const toX = (t: number) => LEFT + ((t - v0) / span) * plotW;
  const toT = (x: number) => v0 + ((x - LEFT) / plotW) * span;

  const tracksTop = TOP + PLOT_H + LANE_GAP + LANE_H + LANE_GAP;
  const tracksH = BOOLEAN_TRACKS.length * (TRACK_H + TRACK_GAP);
  const axisTop = tracksTop + tracksH;
  const totalH = axisTop + AXIS_H;

  // Slice with one point of overhang each side so step lines reach the edges.
  const visiblePoints = useMemo(() => {
    if (points.length === 0) return points;
    const start = Math.max(0, lastIndexAtOrBefore(points, v0));
    let end = lastIndexAtOrBefore(points, v1) + 1;
    end = Math.min(points.length, end + 1);
    return points.slice(start, Math.max(start + 1, end));
  }, [points, v0, v1]);

  // --- y scales -------------------------------------------------------------------------------------------------
  // Axis extents come from the 1st-99th percentile so a lone spurious reading can't stretch the whole scale (the
  // spike is simply clipped at the plot edge); the hover readout still shows its true value.
  const axisExtent = (axis: 'temp' | 'pct' | 'rpm') => {
    const values: number[] = [];
    for (const s of series) {
      if (s.axis !== axis || !visibleSeries.has(s.key)) continue;
      for (const p of visiblePoints) {
        const v = p[s.key] as number | null;
        if (v !== null && v !== undefined) values.push(v);
      }
    }
    if (values.length === 0) return { lo: Infinity, hi: -Infinity };
    values.sort((a, b) => a - b);
    const trim = values.length > 40 ? Math.floor(values.length * 0.01) : 0;
    return { lo: values[trim], hi: values[values.length - 1 - trim] };
  };

  const tempScale = useMemo(() => {
    const { lo, hi } = axisExtent('temp');
    let min = Number.isFinite(lo) ? lo : 15;
    let max = Number.isFinite(hi) ? hi : 30;
    // Keep the target band in frame while the temperature series it belongs to is on.
    if (visibleSeries.has('plantTemp')) {
      for (const e of configEpochs) {
        if (e.tempCtrl && e.end >= v0 && e.start <= v1) {
          min = Math.min(min, e.tempMinC);
          max = Math.max(max, e.tempMaxC);
        }
      }
    }
    const pad = Math.max(1, (max - min) * 0.12);
    return niceTicks(min - pad, max + pad, 5);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [visiblePoints, visibleSeries, configEpochs, v0, v1]);

  const pctScale = useMemo(() => {
    const { lo, hi } = axisExtent('pct');
    let min = Number.isFinite(lo) ? lo : 0;
    let max = Number.isFinite(hi) ? hi : 100;
    if (visibleSeries.has('plantHumidity')) {
      for (const e of configEpochs) {
        if (e.humCtrl && e.end >= v0 && e.start <= v1) {
          min = Math.min(min, e.humMin);
          max = Math.max(max, e.humMax);
        }
      }
    }
    const pad = Math.max(3, (max - min) * 0.1);
    const scale = niceTicks(Math.max(0, min - pad), Math.min(100, max + pad), 5);
    return { ticks: scale.ticks.filter((t) => t >= 0 && t <= 100), domain: [Math.max(0, scale.domain[0]), Math.min(100, scale.domain[1])] as [number, number] };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [visiblePoints, visibleSeries, configEpochs, v0, v1]);

  const rpmScale = useMemo(() => {
    const { hi } = axisExtent('rpm');
    return niceTicks(0, Number.isFinite(hi) ? hi * 1.1 : 2000, 4);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [visiblePoints, visibleSeries]);

  const yFor = (axis: 'temp' | 'pct' | 'rpm', v: number) => {
    const [d0, d1] = axis === 'temp' ? tempScale.domain : axis === 'pct' ? pctScale.domain : rpmScale.domain;
    return TOP + PLOT_H - ((v - d0) / Math.max(1e-9, d1 - d0)) * PLOT_H;
  };

  // --- events ---------------------------------------------------------------------------------------------------
  const clusters = useMemo(() => {
    const inView = events.filter((e) => e.t >= v0 - span * 0.02 && e.t <= v1 + span * 0.02);
    return clusterEvents(inView, toX, CLUSTER_PX);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [events, v0, v1, plotW]);

  const selectedEvent = selectedEventId === null ? null : (events.find((e) => e.id === selectedEventId) ?? null);
  const timeAxis = useMemo(() => timeTicks(v0, v1, Math.max(3, Math.floor(plotW / 90))), [v0, v1, plotW]);

  // --- pointer interaction --------------------------------------------------------------------------------------
  const localX = (event: { clientX: number }) => {
    const rect = svgRef.current!.getBoundingClientRect();
    return event.clientX - rect.left;
  };
  const inPlotX = (x: number) => Math.min(LEFT + plotW, Math.max(LEFT, x));

  const clusterAt = (x: number, y: number): EventCluster | null => {
    const laneMid = TOP + PLOT_H + LANE_GAP + LANE_H / 2;
    if (Math.abs(y - laneMid) > LANE_H / 2 + 2) return null;
    let best: EventCluster | null = null;
    let bestD = Infinity;
    for (const c of clusters) {
      const r = c.events.length > 1 ? 11 : 7;
      const d = Math.abs(c.x - x);
      if (d <= r + 2 && d < bestD) {
        best = c;
        bestD = d;
      }
    }
    return best;
  };

  const onPointerMove = (e: React.PointerEvent<SVGSVGElement>) => {
    const rect = svgRef.current!.getBoundingClientRect();
    const x = e.clientX - rect.left;
    const y = e.clientY - rect.top;
    if (selectionRef.current) {
      setSelection({ ...selectionRef.current, currentX: inPlotX(x) });
      return;
    }
    if (x < LEFT || x > LEFT + plotW) {
      setHover(null);
      return;
    }
    setHover({ viewKey, x, t: toT(x), cluster: clusterAt(x, y) });
  };

  const onPointerDown = (e: React.PointerEvent<SVGSVGElement>) => {
    const x = localX(e);
    const y = e.clientY - svgRef.current!.getBoundingClientRect().top;
    if (x < LEFT || x > LEFT + plotW || e.button !== 0) return;
    if (clusterAt(x, y)) return; // clicks on a bubble are handled by the bubble itself
    svgRef.current!.setPointerCapture(e.pointerId);
    setSelection({ startX: x, currentX: x });
  };

  const onPointerUp = () => {
    const current = selectionRef.current;
    if (!current) return;
    const a = Math.min(current.startX, current.currentX);
    const b = Math.max(current.startX, current.currentX);
    setSelection(null);
    if (b - a > 8) onZoomTo(toT(a), toT(b));
    else onSelectEvent(null);
  };

  // React attaches wheel listeners as passive, so preventDefault (needed to stop the page scrolling while zooming)
  // has to go on a native listener.
  const wheelHandler = useRef<(e: WheelEvent) => void>(() => {});
  wheelHandler.current = (e: WheelEvent) => {
    const rect = svgRef.current!.getBoundingClientRect();
    const x = e.clientX - rect.left;
    if (x < LEFT || x > LEFT + plotW) return;
    if (e.ctrlKey || e.metaKey) {
      e.preventDefault();
      onZoomBy(Math.exp(e.deltaY * 0.01), toT(x));
    } else if (Math.abs(e.deltaX) > Math.abs(e.deltaY) || e.shiftKey) {
      e.preventDefault();
      onPan(((e.shiftKey && e.deltaX === 0 ? e.deltaY : e.deltaX) / plotW) * span);
    }
  };
  useEffect(() => {
    const el = svgRef.current;
    if (!el) return;
    const listener = (e: WheelEvent) => wheelHandler.current(e);
    el.addEventListener('wheel', listener, { passive: false });
    return () => el.removeEventListener('wheel', listener);
  }, []);

  const textColor = theme.palette.text.secondary;
  const gridColor = 'rgba(255,255,255,0.06)';

  // --- hover readout --------------------------------------------------------------------------------------------
  const hoverIndex = hover ? lastIndexAtOrBefore(points, hover.t) : -1;
  const hoverPoint = hoverIndex >= 0 ? points[hoverIndex] : null;
  const hoverGap = hover ? offlineGaps.find((g) => hover.t >= g.start && hover.t <= g.end) : undefined;
  const readoutLeft = hover ? (hover.x > width * 0.6 ? hover.x - 12 : hover.x + 12) : 0;
  const readoutFlip = hover ? hover.x > width * 0.6 : false;

  const drawBands = (
    windows: RangeWindow[],
    axisVisible: boolean,
    keyPrefix: string,
  ) =>
    axisVisible &&
    windows.map((w) => {
      const x0 = Math.max(LEFT, toX(w.start));
      const x1 = Math.min(LEFT + plotW, toX(w.end));
      if (x1 <= x0) return null;
      return (
        <rect
          key={`${keyPrefix}-${w.start}`}
          x={x0}
          y={TOP}
          width={x1 - x0}
          height={PLOT_H}
          fill={w.direction === 'high' ? RANGE_HIGH_COLOR : RANGE_LOW_COLOR}
          opacity={0.13}
        />
      );
    });

  return (
    <div ref={ref} style={{ position: 'relative', width: '100%', userSelect: 'none' }}>
      <svg
        ref={svgRef}
        width={width}
        height={totalH}
        style={{ display: 'block', touchAction: 'pan-y', cursor: selection ? 'col-resize' : 'crosshair' }}
        onPointerMove={onPointerMove}
        onPointerDown={onPointerDown}
        onPointerUp={onPointerUp}
        onPointerLeave={() => !selection && setHover(null)}
        onDoubleClick={onResetZoom}
      >
        <defs>
          <clipPath id="plot-clip">
            <rect x={LEFT} y={TOP} width={plotW} height={PLOT_H} />
          </clipPath>
          <clipPath id="lane-clip">
            <rect x={LEFT} y={TOP + PLOT_H + LANE_GAP} width={plotW} height={LANE_H} />
          </clipPath>
          <pattern id="offline-hatch" width="6" height="6" patternUnits="userSpaceOnUse" patternTransform="rotate(45)">
            <rect width="6" height="6" fill={OFFLINE_COLOR} opacity="0.10" />
            <line x1="0" y1="0" x2="0" y2="6" stroke={OFFLINE_COLOR} strokeWidth="2" opacity="0.28" />
          </pattern>
        </defs>

        {/* plot frame + grid */}
        <rect x={LEFT} y={TOP} width={plotW} height={PLOT_H} fill="rgba(255,255,255,0.015)" />
        {tempScale.ticks.map((tick) => {
          const y = yFor('temp', tick);
          return (
            <g key={`gt-${tick}`}>
              <line x1={LEFT} x2={LEFT + plotW} y1={y} y2={y} stroke={gridColor} />
              <text x={LEFT - 8} y={y + 3.5} textAnchor="end" fontSize={11} fill={textColor}>
                {tick}
              </text>
            </g>
          );
        })}
        <text x={LEFT - 8} y={TOP - 8} textAnchor="end" fontSize={10} fill={textColor}>
          °C
        </text>
        {pctScale.ticks.map((tick) => (
          <text key={`gp-${tick}`} x={LEFT + plotW + 8} y={yFor('pct', tick) + 3.5} fontSize={11} fill={textColor}>
            {tick}
          </text>
        ))}
        <text x={LEFT + plotW + 8} y={TOP - 8} fontSize={10} fill={textColor}>
          %
        </text>
        {showRpm &&
          rpmScale.ticks.map((tick) => (
            <text key={`gr-${tick}`} x={LEFT + plotW + RIGHT_BASE - 4} y={yFor('rpm', tick) + 3.5} fontSize={10} fill={textColor}>
              {tick}
            </text>
          ))}
        {timeAxis.map((tick) => (
          <line key={`gx-${tick.t}`} x1={toX(tick.t)} x2={toX(tick.t)} y1={TOP} y2={axisTop} stroke={gridColor} strokeDasharray={tick.major ? undefined : '2 4'} />
        ))}

        <g clipPath="url(#plot-clip)">
          {/* offline gaps */}
          {offlineGaps.map((g) => {
            const x0 = Math.max(LEFT, toX(g.start));
            const x1 = Math.min(LEFT + plotW, toX(g.end));
            return x1 > x0 ? <rect key={`off-${g.start}`} x={x0} y={TOP} width={x1 - x0} height={PLOT_H} fill="url(#offline-hatch)" /> : null;
          })}
          {/* out-of-range windows, only for a metric whose line is shown */}
          {drawBands(tempRangeWindows, visibleSeries.has('plantTemp'), 'tr')}
          {drawBands(humidityRangeWindows, visibleSeries.has('plantHumidity'), 'hr')}
          {/* target bands from the settings history */}
          {visibleSeries.has('plantTemp') &&
            configEpochs
              .filter((e) => e.tempCtrl)
              .map((e) => (
                <rect
                  key={`tb-${e.start}`}
                  x={toX(e.start)}
                  width={Math.max(0, toX(e.end) - toX(e.start))}
                  y={yFor('temp', e.tempMaxC)}
                  height={Math.max(0, yFor('temp', e.tempMinC) - yFor('temp', e.tempMaxC))}
                  fill="#5fd98a"
                  opacity={0.08}
                />
              ))}
          {visibleSeries.has('plantHumidity') &&
            configEpochs
              .filter((e) => e.humCtrl)
              .map((e) => (
                <rect
                  key={`hb-${e.start}`}
                  x={toX(e.start)}
                  width={Math.max(0, toX(e.end) - toX(e.start))}
                  y={yFor('pct', e.humMax)}
                  height={Math.max(0, yFor('pct', e.humMin) - yFor('pct', e.humMax))}
                  fill="#5bc8e8"
                  opacity={0.08}
                />
              ))}

          {series
            .filter((s) => visibleSeries.has(s.key))
            .map((s) => {
              const items = visiblePoints.map((p) => {
                const v = p[s.key] as number | null;
                return { x: toX(p.t), y: v === null || v === undefined ? null : yFor(s.axis, v) };
              });
              // Duty is a commanded value, always a step; only the measured series get smoothed.
              const stepped = !smooth || s.key.endsWith('Duty');
              return (
              <path
                key={s.key}
                d={stepped ? stepPath(items, toX(Math.min(v1, latestT))) : linePath(items)}
                fill="none"
                stroke={s.color}
                strokeWidth={2}
                strokeLinejoin="round"
              />
              );
            })}
        </g>

        {/* event lane */}
        <g>
          <rect x={LEFT} y={TOP + PLOT_H + LANE_GAP} width={plotW} height={LANE_H} fill="rgba(255,255,255,0.025)" rx={4} />
          <text x={LEFT - 8} y={TOP + PLOT_H + LANE_GAP + LANE_H / 2 + 3.5} textAnchor="end" fontSize={11} fill={textColor}>
            Events
          </text>
          <g clipPath="url(#lane-clip)">
            {clusters.map((c) => {
              const many = c.events.length > 1;
              const cy = TOP + PLOT_H + LANE_GAP + LANE_H / 2;
              const isSelected = selectedEvent !== null && c.events.some((e) => e.id === selectedEvent.id);
              return (
                <g
                  key={`${c.t0}-${c.events[0].id}`}
                  style={{ cursor: 'pointer' }}
                  onPointerDown={(e) => e.stopPropagation()}
                  onClick={(e) => {
                    e.stopPropagation();
                    if (many) onZoomTo(c.t0 - Math.max(30_000, (c.t1 - c.t0) * 0.3), c.t1 + Math.max(30_000, (c.t1 - c.t0) * 0.3));
                    else onSelectEvent(c.events[0].id);
                  }}
                >
                  <circle
                    cx={c.x}
                    cy={cy}
                    r={many ? 10 : 6}
                    fill={TONE_COLOR[c.tone]}
                    fillOpacity={many ? 0.85 : 1}
                    stroke={isSelected ? '#fff' : 'rgba(0,0,0,0.5)'}
                    strokeWidth={isSelected ? 2 : 1}
                  />
                  {many && (
                    <text x={c.x} y={cy + 3.5} textAnchor="middle" fontSize={10} fontWeight={700} fill="#0b0f0d">
                      {c.events.length > 99 ? '99+' : c.events.length}
                    </text>
                  )}
                </g>
              );
            })}
          </g>
        </g>

        {/* relay / state tracks */}
        {BOOLEAN_TRACKS.map((track, index) => {
          const y = tracksTop + index * (TRACK_H + TRACK_GAP);
          const runs: { from: number; to: number }[] = [];
          let open: number | null = null;
          for (let i = 0; i < points.length; i++) {
            const p = points[i];
            if (p[track.key] && open === null) open = p.t;
            if (!p[track.key] && open !== null) {
              runs.push({ from: open, to: p.t });
              open = null;
            }
          }
          if (open !== null) runs.push({ from: open, to: Math.max(open, latestT) });
          return (
            <g key={track.key}>
              <text x={LEFT - 8} y={y + TRACK_H / 2 + 3.5} textAnchor="end" fontSize={11} fill={textColor}>
                {track.label}
              </text>
              <rect x={LEFT} y={y} width={plotW} height={TRACK_H} fill="rgba(255,255,255,0.025)" rx={3} />
              {runs.map((run) => {
                const x0 = Math.max(LEFT, toX(run.from));
                const x1 = Math.min(LEFT + plotW, toX(run.to));
                return x1 > x0 ? (
                  <rect key={run.from} x={x0} y={y} width={Math.max(1.5, x1 - x0)} height={TRACK_H} fill={track.color} opacity={0.9} rx={2} />
                ) : null;
              })}
            </g>
          );
        })}

        {/* time axis */}
        {timeAxis.map((tick) => (
          <text key={`tx-${tick.t}`} x={toX(tick.t)} y={axisTop + 16} textAnchor="middle" fontSize={11} fontWeight={tick.major ? 700 : 400} fill={textColor}>
            {tick.label}
          </text>
        ))}

        {/* selected event marker through everything */}
        {selectedEvent && selectedEvent.t >= v0 && selectedEvent.t <= v1 && (
          <line x1={toX(selectedEvent.t)} x2={toX(selectedEvent.t)} y1={TOP} y2={axisTop} stroke={TONE_COLOR[selectedEvent.tone]} strokeWidth={1.5} strokeDasharray="4 3" />
        )}

        {/* drag-to-zoom selection */}
        {selection && (
          <rect
            x={Math.min(selection.startX, selection.currentX)}
            y={TOP}
            width={Math.abs(selection.currentX - selection.startX)}
            height={axisTop - TOP}
            fill="#5fd98a"
            opacity={0.14}
            stroke="#5fd98a"
            strokeOpacity={0.6}
          />
        )}

        {/* hover crosshair + value dots */}
        {hover && !selection && (
          <g pointerEvents="none">
            <line x1={hover.x} x2={hover.x} y1={TOP} y2={axisTop} stroke="rgba(255,255,255,0.35)" />
            {hoverPoint &&
              series
                .filter((s) => visibleSeries.has(s.key))
                .map((s) => {
                  const v = hoverPoint[s.key] as number | null;
                  return v === null || v === undefined ? null : <circle key={s.key} cx={hover.x} cy={yFor(s.axis, v)} r={3.5} fill={s.color} stroke="#0b0f0d" />;
                })}
          </g>
        )}
      </svg>

      {hover && !selection && (
        <div
          style={{
            position: 'absolute',
            top: TOP + 4,
            left: readoutFlip ? undefined : readoutLeft,
            right: readoutFlip ? width - readoutLeft : undefined,
            pointerEvents: 'none',
            background: 'rgba(18,22,19,0.96)',
            border: '1px solid rgba(255,255,255,0.12)',
            borderRadius: 8,
            padding: '8px 10px',
            fontSize: 12,
            minWidth: 170,
            maxWidth: 300,
            zIndex: 2,
          }}
        >
          {hover.cluster ? (
            <>
              <div style={{ opacity: 0.6, marginBottom: 4 }}>
                {hover.cluster.events.length} event{hover.cluster.events.length > 1 ? 's' : ''} · click {hover.cluster.events.length > 1 ? 'to zoom in' : 'to select'}
              </div>
              {hover.cluster.events.slice(0, 6).map((e) => (
                <div key={e.id} style={{ display: 'flex', gap: 6, alignItems: 'baseline', marginBottom: 2 }}>
                  <span style={{ width: 8, height: 8, borderRadius: 4, background: TONE_COLOR[e.tone], flexShrink: 0 }} />
                  <span style={{ opacity: 0.6, flexShrink: 0 }}>{new Date(e.t).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit', second: '2-digit' })}</span>
                  <span>{e.title}</span>
                </div>
              ))}
              {hover.cluster.events.length > 6 && <div style={{ opacity: 0.6 }}>+{hover.cluster.events.length - 6} more</div>}
            </>
          ) : (
            <>
              <div style={{ opacity: 0.6, marginBottom: 4 }}>{new Date(hover.t).toLocaleString()}</div>
              {hoverGap ? (
                <div>
                  No data recorded
                  {hoverGap.resetReason ? ` · restarted (${hoverGap.resetReason})` : ''}
                </div>
              ) : (
                <>
                  {series
                    .filter((s) => visibleSeries.has(s.key))
                    .map((s) => (
                      <div key={s.key} style={{ display: 'flex', justifyContent: 'space-between', gap: 12 }}>
                        <span>
                          <span style={{ display: 'inline-block', width: 8, height: 8, borderRadius: 4, background: s.color, marginRight: 6 }} />
                          {s.label}
                        </span>
                        <b>{hoverPoint ? formatValue(s.key as string, hoverPoint[s.key] as number | null) : '—'}</b>
                      </div>
                    ))}
                  {hoverPoint && (
                    <div style={{ marginTop: 4, opacity: 0.75 }}>
                      {BOOLEAN_TRACKS.filter((tr) => hoverPoint[tr.key]).map((tr) => tr.label).join(' · ') || 'All outputs off'}
                    </div>
                  )}
                </>
              )}
            </>
          )}
        </div>
      )}
    </div>
  );
}
