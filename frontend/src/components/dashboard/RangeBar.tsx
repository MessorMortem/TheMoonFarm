import Box from '@mui/material/Box';
import Typography from '@mui/material/Typography';

import { ZONE_COLOR, type Zone } from './zone';

// A horizontal "where are we relative to the target" bar: the target band highlighted, a marker at the current value.
// The axis is padded around the band and stretched to always contain the value, so an excursion stays visible.
export function RangeBar({
  value,
  min,
  max,
  zone,
  unit,
}: {
  value: number;
  min: number;
  max: number;
  zone: Zone;
  unit: string;
}) {
  const pad = Math.max(max - min, 4);
  const lo = Math.min(min - pad, value - 1);
  const hi = Math.max(max + pad, value + 1);
  const pct = (v: number) => ((v - lo) / (hi - lo)) * 100;

  return (
    <Box sx={{ pt: 0.5, pb: 2.5 }}>
      <Box sx={{ position: 'relative', height: 8, borderRadius: 4, bgcolor: 'rgba(255,255,255,0.07)' }}>
        <Box
          sx={{
            position: 'absolute',
            top: 0,
            bottom: 0,
            left: `${pct(min)}%`,
            width: `${pct(max) - pct(min)}%`,
            borderRadius: 4,
            bgcolor: 'rgba(95,217,138,0.35)',
          }}
        />
        <Box
          sx={{
            position: 'absolute',
            top: -4,
            left: `${pct(value)}%`,
            width: 16,
            height: 16,
            ml: '-8px',
            borderRadius: '50%',
            bgcolor: ZONE_COLOR[zone],
            border: '3px solid #121613',
            boxSizing: 'border-box',
            transition: 'left 0.6s ease',
          }}
        />
        {[min, max].map((edge) => (
          <Typography
            key={edge}
            variant="caption"
            color="text.secondary"
            sx={{ position: 'absolute', top: 14, left: `${pct(edge)}%`, transform: 'translateX(-50%)', whiteSpace: 'nowrap' }}
          >
            {edge}
            {unit}
          </Typography>
        ))}
      </Box>
    </Box>
  );
}
