import Card from '@mui/material/Card';
import CardContent from '@mui/material/CardContent';
import Typography from '@mui/material/Typography';
import Stack from '@mui/material/Stack';
import Box from '@mui/material/Box';
import Chip from '@mui/material/Chip';
import AirIcon from '@mui/icons-material/Air';
import LocalFloristIcon from '@mui/icons-material/LocalFlorist';
import GrassIcon from '@mui/icons-material/Grass';
import type { DhtSensorReading, PlantSensorReading, RangeFlag, SoilSensorReading } from '../../api/types';
import { formatPercent, formatTemperature } from '../../utils/format';

function RangeChip({ flag, lowLabel, highLabel }: { flag: RangeFlag | undefined; lowLabel: string; highLabel: string }) {
  if (!flag) return null;
  return (
    <Chip
      size="small"
      label={flag < 0 ? lowLabel : highLabel}
      color={flag < 0 ? 'info' : 'warning'}
      variant="outlined"
    />
  );
}

function DhtRow({
  icon,
  label,
  reading,
  rangeFlags,
}: {
  icon: React.ReactNode;
  label: string;
  reading: DhtSensorReading;
  rangeFlags?: { temp: RangeFlag | undefined; humidity: RangeFlag | undefined };
}) {
  return (
    <Stack direction="row" spacing={1.5} sx={{ alignItems: 'center' }}>
      <Box
        sx={{
          display: 'flex',
          alignItems: 'center',
          justifyContent: 'center',
          width: 36,
          height: 36,
          borderRadius: '50%',
          bgcolor: 'rgba(255,255,255,0.06)',
          color: 'primary.main',
        }}
      >
        {icon}
      </Box>
      <Box sx={{ flexGrow: 1 }}>
        <Typography variant="body2" color="text.secondary">
          {label}
        </Typography>
        {reading.valid ? (
          <Stack direction="row" spacing={1.5}>
            <Typography variant="h6">{formatTemperature(reading.temp_c)}</Typography>
            <Typography variant="h6" color="text.secondary">
              {formatPercent(reading.humidity_pct, 1)}
            </Typography>
          </Stack>
        ) : (
          <Typography variant="h6" color="text.secondary">
            &mdash;
          </Typography>
        )}
      </Box>
      <Stack direction="row" spacing={0.5}>
        {rangeFlags && <RangeChip flag={rangeFlags.temp} lowLabel="cold" highLabel="hot" />}
        {rangeFlags && <RangeChip flag={rangeFlags.humidity} lowLabel="dry" highLabel="humid" />}
        {!reading.valid && <Chip size="small" label="no signal" color="error" variant="outlined" />}
      </Stack>
    </Stack>
  );
}

function SoilRow({ reading }: { reading: SoilSensorReading }) {
  return (
    <Stack direction="row" spacing={1.5} sx={{ alignItems: 'center' }}>
      <Box
        sx={{
          display: 'flex',
          alignItems: 'center',
          justifyContent: 'center',
          width: 36,
          height: 36,
          borderRadius: '50%',
          bgcolor: 'rgba(255,255,255,0.06)',
          color: 'primary.main',
        }}
      >
        <GrassIcon fontSize="small" />
      </Box>
      <Box sx={{ flexGrow: 1 }}>
        <Typography variant="body2" color="text.secondary">
          Soil moisture
        </Typography>
        {reading.valid ? (
          <Typography variant="h6">{formatPercent(reading.moisture_pct, 1)}</Typography>
        ) : (
          <Typography variant="h6" color="text.secondary">
            &mdash;
          </Typography>
        )}
      </Box>
      {!reading.valid && <Chip size="small" label="disconnected" color="warning" variant="outlined" />}
    </Stack>
  );
}

export function SensorsCard({
  intake,
  plant,
  soil,
}: {
  intake: DhtSensorReading;
  plant: PlantSensorReading;
  soil: SoilSensorReading;
}) {
  return (
    <Card>
      <CardContent>
        <Typography variant="overline" color="text.secondary">
          Sensors
        </Typography>
        <Stack spacing={2.5} sx={{ mt: 1.5 }}>
          <DhtRow icon={<AirIcon fontSize="small" />} label="Intake air" reading={intake} />
          <DhtRow
            icon={<LocalFloristIcon fontSize="small" />}
            label="Plant zone"
            reading={plant}
            rangeFlags={{ temp: plant.temp_range, humidity: plant.humidity_range }}
          />
          <SoilRow reading={soil} />
        </Stack>
      </CardContent>
    </Card>
  );
}
