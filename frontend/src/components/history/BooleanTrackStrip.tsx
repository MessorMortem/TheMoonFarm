import { useMemo } from 'react';
import Box from '@mui/material/Box';
import Typography from '@mui/material/Typography';
import { ComposedChart, Area, XAxis, YAxis, ResponsiveContainer } from 'recharts';
import type { ChartSamplePoint } from '../../history/transform';

const CHART_MARGIN = { top: 0, right: 16, left: 16, bottom: 0 };

export function BooleanTrackStrip({
  label,
  color,
  points,
  pick,
  domain,
  showAxis,
}: {
  label: string;
  color: string;
  points: ChartSamplePoint[];
  pick: (p: ChartSamplePoint) => boolean;
  domain: [number, number];
  showAxis: boolean;
}) {
  const data = useMemo(() => points.map((p) => ({ t: p.t, on: pick(p) ? 1 : 0 })), [points, pick]);

  return (
    <Box sx={{ display: 'flex', alignItems: 'center', gap: 1.5 }}>
      <Typography variant="caption" color="text.secondary" sx={{ width: 110, flexShrink: 0, textAlign: 'right' }}>
        {label}
      </Typography>
      <Box sx={{ flexGrow: 1, height: showAxis ? 34 : 22 }}>
        <ResponsiveContainer width="100%" height="100%">
          <ComposedChart data={data} margin={CHART_MARGIN} syncId="history">
            <XAxis
              dataKey="t"
              type="number"
              domain={domain}
              hide={!showAxis}
              tickFormatter={(ms: number) => new Date(ms).toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' })}
              height={showAxis ? 20 : 0}
              tick={{ fontSize: 10 }}
            />
            <YAxis domain={[0, 1]} hide />
            <Area
              type="stepAfter"
              dataKey="on"
              stroke={color}
              fill={color}
              fillOpacity={0.85}
              strokeWidth={0}
              isAnimationActive={false}
              dot={false}
              connectNulls={false}
            />
          </ComposedChart>
        </ResponsiveContainer>
      </Box>
    </Box>
  );
}
