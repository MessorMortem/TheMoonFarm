import Card from '@mui/material/Card';
import CardContent from '@mui/material/CardContent';
import Typography from '@mui/material/Typography';
import Stack from '@mui/material/Stack';
import Box from '@mui/material/Box';
import Chip from '@mui/material/Chip';
import Tooltip from '@mui/material/Tooltip';
import WaterDropIcon from '@mui/icons-material/WaterDrop';
import CloudIcon from '@mui/icons-material/Cloud';
import LightbulbIcon from '@mui/icons-material/Lightbulb';
import AirIcon from '@mui/icons-material/Air';
import BuildIcon from '@mui/icons-material/Build';
import type { Actuators } from '../../api/types';

function RelayChip({
  icon,
  label,
  target,
  active,
}: {
  icon: React.ReactNode;
  label: string;
  target: boolean;
  active: boolean;
}) {
  const overridden = target !== active;
  const chip = (
    <Chip
      icon={icon as React.ReactElement}
      label={label}
      color={active ? 'primary' : 'default'}
      variant={active ? 'filled' : 'outlined'}
      sx={overridden ? { borderStyle: 'dashed', borderColor: 'warning.main', borderWidth: 1 } : undefined}
    />
  );

  if (!overridden) return chip;

  return (
    <Tooltip title={`Requested ${target ? 'on' : 'off'}, but interlock/safety logic forced it ${active ? 'on' : 'off'}`}>
      {chip}
    </Tooltip>
  );
}

function FanRow({
  label,
  duty,
  rpm,
}: {
  label: string;
  duty: number;
  rpm: number;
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
          color: 'secondary.main',
        }}
      >
        <AirIcon fontSize="small" />
      </Box>
      <Box sx={{ flexGrow: 1 }}>
        <Typography variant="body2" color="text.secondary">
          {label}
        </Typography>
        <Typography variant="h6">{duty}% duty</Typography>
      </Box>
      <Typography variant="body2" color="text.secondary">
        {rpm} rpm
      </Typography>
    </Stack>
  );
}

export function ActuatorsCard({ actuators }: { actuators: Actuators }) {
  const { relay, fan, testing_mode: testingMode } = actuators;

  return (
    <Card>
      <CardContent>
        <Stack direction="row" sx={{ alignItems: 'center', justifyContent: 'space-between' }}>
          <Typography variant="overline" color="text.secondary">
            Actuators
          </Typography>
          {testingMode && (
            <Chip
              size="small"
              icon={<BuildIcon fontSize="small" />}
              label="Testing mode"
              color="warning"
              variant="outlined"
            />
          )}
        </Stack>

        <Stack direction="row" spacing={1} useFlexGap sx={{ mt: 1.5, flexWrap: 'wrap' }}>
          <RelayChip icon={<WaterDropIcon />} label="Pump" target={relay.target.pump} active={relay.active.pump} />
          <RelayChip
            icon={<CloudIcon />}
            label="Humidifier"
            target={relay.target.humidifier}
            active={relay.active.humidifier}
          />
          <RelayChip icon={<LightbulbIcon />} label="Lamp" target={relay.target.lamp} active={relay.active.lamp} />
        </Stack>

        <Stack spacing={2.5} sx={{ mt: 3 }}>
          <FanRow label="Intake fan" duty={fan.active.intake_duty} rpm={fan.rpm.intake} />
          <FanRow label="Exhaust fan" duty={fan.active.exhaust_duty} rpm={fan.rpm.exhaust} />
        </Stack>
      </CardContent>
    </Card>
  );
}
