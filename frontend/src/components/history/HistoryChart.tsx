import {
  ComposedChart,
  Line,
  XAxis,
  YAxis,
  CartesianGrid,
  Tooltip,
  ReferenceArea,
  ReferenceLine,
  ResponsiveContainer,
} from 'recharts';
import type { ChartSamplePoint, ConfigEpoch, EventMarker, OfflineGap, RangeWindow } from '../../history/transform';
import type { SeriesDef } from './seriesConfig';

const CHART_MARGIN = { top: 8, right: 16, left: 16, bottom: 0 };
const RANGE_LOW_COLOR = '#5bc8e8';
const RANGE_HIGH_COLOR = '#f2685c';
const OFFLINE_COLOR = '#8a8f98';
const MARKER_COLORS: Record<EventMarker['kind'], string> = {
  boot: '#a5b4fc',
  watering: '#5bc8e8',
  error_raised: '#f2685c',
  error_cleared: '#5fd98a',
};

function timeTick(ms: number): string {
  return new Date(ms).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' });
}

export function HistoryChart({
  points,
  visibleSeries,
  series,
  domain,
  tempConfigEpochs,
  humidityConfigEpochs,
  tempRangeWindows,
  humidityRangeWindows,
  offlineGaps,
  eventMarkers,
  showMarkers,
}: {
  points: ChartSamplePoint[];
  visibleSeries: Set<string>;
  series: SeriesDef[];
  domain: [number, number];
  tempConfigEpochs: ConfigEpoch[];
  humidityConfigEpochs: ConfigEpoch[];
  tempRangeWindows: RangeWindow[];
  humidityRangeWindows: RangeWindow[];
  offlineGaps: OfflineGap[];
  eventMarkers: EventMarker[];
  showMarkers: boolean;
}) {
  const showRpmAxis = visibleSeries.has('intakeRpm') || visibleSeries.has('exhaustRpm');

  return (
    <ResponsiveContainer width="100%" height={360}>
      <ComposedChart data={points} margin={CHART_MARGIN} syncId="history">
        <CartesianGrid strokeDasharray="3 3" stroke="rgba(255,255,255,0.06)" />
        <XAxis dataKey="t" type="number" domain={domain} tickFormatter={timeTick} tick={{ fontSize: 11 }} />
        <YAxis yAxisId="temp" tick={{ fontSize: 11 }} width={40} label={{ value: '°C', position: 'insideTopLeft', fontSize: 11 }} />
        <YAxis yAxisId="pct" orientation="right" tick={{ fontSize: 11 }} width={40} domain={[0, 100]} label={{ value: '%', position: 'insideTopRight', fontSize: 11 }} />
        {showRpmAxis && (
          <YAxis yAxisId="rpm" orientation="right" tick={{ fontSize: 11 }} width={50} hide={false} axisLine={false} />
        )}
        <Tooltip
          labelFormatter={(label) => new Date(Number(label)).toLocaleString()}
          contentStyle={{ background: '#121613', border: '1px solid rgba(255,255,255,0.1)', borderRadius: 8 }}
        />

        {/* Offline gaps - full-height neutral bands, drawn first so everything else layers on top.
            ifOverflow="visible" is required here - recharts' default ("discard") drops a reference area
            whose bounds touch/exceed the axis domain, which a full-height area (no y1/y2) always does. */}
        {offlineGaps.map((gap) => (
          <ReferenceArea
            key={`offline-${gap.start}`}
            yAxisId="temp"
            x1={gap.start}
            x2={gap.end}
            fill={OFFLINE_COLOR}
            fillOpacity={0.16}
            stroke={OFFLINE_COLOR}
            strokeOpacity={0.4}
            strokeDasharray="4 4"
            ifOverflow="visible"
          />
        ))}

        {/* Out-of-range windows - full-height, colored by direction */}
        {tempRangeWindows.map((w) => (
          <ReferenceArea
            key={`temp-range-${w.start}`}
            yAxisId="temp"
            x1={w.start}
            x2={w.end}
            fill={w.direction === 'high' ? RANGE_HIGH_COLOR : RANGE_LOW_COLOR}
            fillOpacity={0.12}
            ifOverflow="visible"
          />
        ))}
        {humidityRangeWindows.map((w) => (
          <ReferenceArea
            key={`hum-range-${w.start}`}
            yAxisId="pct"
            x1={w.start}
            x2={w.end}
            fill={w.direction === 'high' ? RANGE_HIGH_COLOR : RANGE_LOW_COLOR}
            fillOpacity={0.12}
            ifOverflow="visible"
          />
        ))}

        {/* Threshold bands from config history - only while the matching control loop was enabled */}
        {tempConfigEpochs
          .filter((e) => e.tempCtrl)
          .map((e) => (
            <ReferenceArea
              key={`temp-band-${e.start}`}
              yAxisId="temp"
              x1={e.start}
              x2={e.end}
              y1={e.tempMinC}
              y2={e.tempMaxC}
              fill="#5fd98a"
              fillOpacity={0.06}
              stroke="none"
              ifOverflow="visible"
            />
          ))}
        {humidityConfigEpochs
          .filter((e) => e.humCtrl)
          .map((e) => (
            <ReferenceArea
              key={`hum-band-${e.start}`}
              yAxisId="pct"
              x1={e.start}
              x2={e.end}
              y1={e.humMin}
              y2={e.humMax}
              fill="#5bc8e8"
              fillOpacity={0.06}
              stroke="none"
              ifOverflow="visible"
            />
          ))}

        {showMarkers &&
          eventMarkers.map((marker) => (
            <ReferenceLine
              key={`${marker.kind}-${marker.t}`}
              x={marker.t}
              yAxisId="temp"
              stroke={MARKER_COLORS[marker.kind]}
              strokeDasharray="3 3"
              ifOverflow="visible"
              label={{ value: marker.label, angle: -90, position: 'insideTopRight', fontSize: 9, fill: MARKER_COLORS[marker.kind] }}
            />
          ))}

        {series
          .filter((s) => visibleSeries.has(s.key))
          .map((s) => (
            <Line
              key={s.key}
              yAxisId={s.axis}
              dataKey={s.key}
              name={s.label}
              stroke={s.color}
              dot={false}
              type="stepAfter"
              strokeWidth={2}
              connectNulls={false}
              isAnimationActive={false}
            />
          ))}
      </ComposedChart>
    </ResponsiveContainer>
  );
}
