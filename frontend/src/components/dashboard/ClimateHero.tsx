import Card from '@mui/material/Card';
import CardContent from '@mui/material/CardContent';
import Typography from '@mui/material/Typography';
import Stack from '@mui/material/Stack';
import Box from '@mui/material/Box';
import Chip from '@mui/material/Chip';
import type { DhtSensorReading, PlantSensorReading, RangeFlag, Settings } from '../../api/types';
import { RangeBar } from './RangeBar';
import { zoneColor, type Zone } from './zone';

interface Metric {
  title: string;
  unit: string;
  digits: number;
  value: number | null;
  intakeValue: number | null;
  target: { min: number; max: number } | null; // null = control off
  flag: RangeFlag | undefined;
  lowWord: string; // "Too cold"
  highWord: string; // "Too hot"
}

function zoneFor(metric: Metric): Zone {
  if (metric.value === null || !metric.target) return 'off';
  // Prefer the controller's own verdict (it has hysteresis); fall back to comparing when it isn't reported.
  const flag =
    metric.flag ?? (metric.value < metric.target.min ? -1 : metric.value > metric.target.max ? 1 : 0);
  return flag < 0 ? 'low' : flag > 0 ? 'high' : 'ok';
}

function MetricTile({ metric }: { metric: Metric }) {
  const zone = zoneFor(metric);
  const verdict =
    metric.value === null
      ? { label: 'No signal', color: 'error' as const }
      : !metric.target
        ? { label: 'No target (control off)', color: 'default' as const }
        : zone === 'ok'
          ? { label: 'In range', color: 'success' as const }
          : zone === 'low'
            ? { label: metric.lowWord, color: 'info' as const }
            : { label: metric.highWord, color: 'error' as const };

  return (
    <Box sx={{ flex: 1, minWidth: 240 }}>
      <Stack direction="row" sx={{ alignItems: 'center', justifyContent: 'space-between', mb: 0.5 }}>
        <Typography variant="body2" color="text.secondary">
          {metric.title}
        </Typography>
        <Chip size="small" label={verdict.label} color={verdict.color} variant={verdict.color === 'default' ? 'outlined' : 'filled'} />
      </Stack>
      <Stack direction="row" sx={{ alignItems: 'baseline', gap: 0.75, mb: 2 }}>
        <Typography sx={{ fontSize: 52, lineHeight: 1.05, fontWeight: 600, letterSpacing: -1.5, color: metric.value === null ? 'text.disabled' : zoneFor(metric) === 'off' ? 'text.primary' : zoneColor(zone) }}>
          {metric.value === null ? '—' : metric.value.toFixed(metric.digits)}
        </Typography>
        <Typography variant="h6" color="text.secondary">
          {metric.unit}
        </Typography>
      </Stack>
      {metric.target && metric.value !== null ? (
        <RangeBar value={metric.value} min={metric.target.min} max={metric.target.max} zone={zone} unit={metric.unit} />
      ) : (
        <Box sx={{ height: 8, borderRadius: 4, bgcolor: 'rgba(255,255,255,0.07)', mb: 3 }} />
      )}
      <Typography variant="caption" color="text.secondary">
        Intake air:{' '}
        {metric.intakeValue === null ? '—' : `${metric.intakeValue.toFixed(metric.digits)} ${metric.unit}`}
      </Typography>
    </Box>
  );
}

export function ClimateHero({
  plant,
  intake,
  settings,
}: {
  plant: PlantSensorReading;
  intake: DhtSensorReading;
  settings: Settings;
}) {
  const temperature: Metric = {
    title: 'Plant zone temperature',
    unit: '°C',
    digits: 1,
    value: plant.valid ? plant.temp_c : null,
    intakeValue: intake.valid ? intake.temp_c : null,
    target: settings.temperature.ctrl ? { min: settings.temperature.min_c, max: settings.temperature.max_c } : null,
    flag: plant.temp_range,
    lowWord: 'Too cold',
    highWord: 'Too hot',
  };
  const humidity: Metric = {
    title: 'Plant zone humidity',
    unit: '%',
    digits: 1,
    value: plant.valid ? plant.humidity_pct : null,
    intakeValue: intake.valid ? intake.humidity_pct : null,
    target: settings.humidity.ctrl ? { min: settings.humidity.min, max: settings.humidity.max } : null,
    flag: plant.humidity_range,
    lowWord: 'Too dry',
    highWord: 'Too humid',
  };

  return (
    <Card>
      <CardContent sx={{ p: 3 }}>
        <Stack direction={{ xs: 'column', md: 'row' }} spacing={{ xs: 3, md: 5 }}>
          <MetricTile metric={temperature} />
          <MetricTile metric={humidity} />
        </Stack>
      </CardContent>
    </Card>
  );
}
