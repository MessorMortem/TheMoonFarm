import Card from '@mui/material/Card';
import CardContent from '@mui/material/CardContent';
import Typography from '@mui/material/Typography';
import Stack from '@mui/material/Stack';
import Box from '@mui/material/Box';
import Chip from '@mui/material/Chip';
import LinearProgress from '@mui/material/LinearProgress';
import Tooltip from '@mui/material/Tooltip';
import WaterDropIcon from '@mui/icons-material/WaterDrop';
import CloudIcon from '@mui/icons-material/Cloud';
import LightbulbIcon from '@mui/icons-material/Lightbulb';
import AirIcon from '@mui/icons-material/Air';
import GrassIcon from '@mui/icons-material/Grass';
import BuildIcon from '@mui/icons-material/Build';
import type { Actuators, Settings, SoilSensorReading } from '../../api/types';
import { formatMinutesOfDay } from '../../utils/format';
import { fanTitle, isCirculationFan } from '../../utils/fanRole';

const soilAdcMax = 4095;
const soilPercentFromRaw = (raw: number) => Math.min(100, Math.max(0, 100 - (raw / soilAdcMax) * 100));

function Tile({
  span,
  icon,
  title,
  headline,
  headlineColor,
  subtitle,
  children,
  warning,
}: {
  span?: number;
  icon: React.ReactNode;
  title: string;
  headline: string;
  headlineColor?: string;
  subtitle?: string;
  children?: React.ReactNode;
  warning?: string;
}) {
  const body = (
    <Card variant="outlined" sx={{ height: '100%', gridColumn: span ? { md: `span ${span}` } : undefined, borderStyle: warning ? 'dashed' : 'solid', borderColor: warning ? 'warning.main' : undefined }}>
      <CardContent sx={{ p: 2, '&:last-child': { pb: 2 } }}>
        <Stack direction="row" spacing={1} sx={{ alignItems: 'center', color: 'text.secondary', mb: 1 }}>
          <Box sx={{ display: 'flex', '& svg': { fontSize: 18 } }}>{icon}</Box>
          <Typography variant="body2">{title}</Typography>
        </Stack>
        <Typography variant="h5" sx={{ color: headlineColor }}>
          {headline}
        </Typography>
        {subtitle && (
          <Typography variant="caption" color="text.secondary" sx={{ display: 'block', mt: 0.25 }}>
            {subtitle}
          </Typography>
        )}
        {children}
      </CardContent>
    </Card>
  );
  return warning ? <Tooltip title={warning}>{body}</Tooltip> : body;
}

function RelayTile({
  icon,
  title,
  target,
  active,
  subtitle,
}: {
  icon: React.ReactNode;
  title: string;
  target: boolean;
  active: boolean;
  subtitle: string;
}) {
  const overridden = target !== active;
  return (
    <Tile
      icon={icon}
      title={title}
      headline={active ? 'On' : 'Off'}
      headlineColor={active ? '#5fd98a' : undefined}
      subtitle={subtitle}
      warning={overridden ? `Requested ${target ? 'on' : 'off'}, but interlock/safety logic forced it ${active ? 'on' : 'off'}` : undefined}
    />
  );
}

function fanMode(settings: Settings, fan: 'intake' | 'exhaust'): string {
  if (!settings.temperature.ctrl) return 'Manual';
  const layout = settings.fan?.climate_fans ?? 'both';
  return layout === 'both' || layout === fan ? 'Auto (temperature)' : 'Circulation (manual)';
}

export function OutputsSection({
  actuators,
  settings,
  soil,
}: {
  actuators: Actuators;
  settings: Settings;
  soil: SoilSensorReading;
}) {
  const { relay, fan, testing_mode: testing } = actuators;
  const soilThresholdPct = soilPercentFromRaw(settings.soil.threshold_raw);
  const soilDry = soil.valid && soil.moisture_pct < soilThresholdPct;

  return (
    <Stack spacing={1.5}>
      {testing && (
        <Chip icon={<BuildIcon />} color="warning" variant="outlined" label="Testing mode: outputs are overridden by hand" sx={{ alignSelf: 'flex-start' }} />
      )}
      <Box sx={{ display: 'grid', gap: 1.5, gridTemplateColumns: { xs: 'repeat(2, 1fr)', md: 'repeat(4, 1fr)' } }}>
        <Tile
          icon={<GrassIcon />}
          title="Soil moisture"
          headline={soil.valid ? `${soil.moisture_pct.toFixed(0)}%` : '—'}
          headlineColor={soilDry ? '#f0b429' : undefined}
          subtitle={
            !soil.valid
              ? 'Sensor off or disconnected'
              : `${soilDry ? 'Dry' : 'Fine'} · waters below ${soilThresholdPct.toFixed(0)}%`
          }
        >
          {soil.valid && <LinearProgress variant="determinate" value={soil.moisture_pct} color={soilDry ? 'warning' : 'primary'} sx={{ mt: 1.5, height: 6, borderRadius: 3 }} />}
        </Tile>
        <RelayTile
          icon={<LightbulbIcon />}
          title="Lamp"
          target={relay.target.lamp}
          active={relay.active.lamp}
          subtitle={
            settings.light.start_min === settings.light.end_min
              ? 'No schedule set'
              : `Schedule ${formatMinutesOfDay(settings.light.start_min)}–${formatMinutesOfDay(settings.light.end_min)}`
          }
        />
        <RelayTile
          icon={<WaterDropIcon />}
          title="Water pump"
          target={relay.target.pump}
          active={relay.active.pump}
          subtitle={
            settings.watering.enabled
              ? `Every ${settings.watering.interval_min} min for ${settings.watering.duration_s} s`
              : 'Scheduled watering off'
          }
        />
        <RelayTile
          icon={<CloudIcon />}
          title="Humidifier"
          target={relay.target.humidifier}
          active={relay.active.humidifier}
          subtitle={settings.humidity.ctrl ? `Auto · ${settings.humidity.min}–${settings.humidity.max}%` : 'Control off'}
        />
        {(['intake', 'exhaust'] as const).map((which) => {
          const duty = which === 'intake' ? fan.active.intake_duty : fan.active.exhaust_duty;
          return (
            <Tile
              key={which}
              span={2}
              icon={<AirIcon />}
              title={fanTitle(which, isCirculationFan(which, settings.fan?.climate_fans))}
              headline={`${duty}%`}
              subtitle={`${fan.rpm[which]} rpm · ${fanMode(settings, which)}`}
            >
              <LinearProgress variant="determinate" value={duty} color="secondary" sx={{ mt: 1.5, height: 6, borderRadius: 3 }} />
            </Tile>
          );
        })}
      </Box>
    </Stack>
  );
}
