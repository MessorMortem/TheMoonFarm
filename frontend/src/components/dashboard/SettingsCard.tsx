import { useState } from 'react';
import Box from '@mui/material/Box';
import Card from '@mui/material/Card';
import CardContent from '@mui/material/CardContent';
import Typography from '@mui/material/Typography';
import Stack from '@mui/material/Stack';
import Divider from '@mui/material/Divider';
import Switch from '@mui/material/Switch';
import Slider from '@mui/material/Slider';
import TextField from '@mui/material/TextField';
import InputAdornment from '@mui/material/InputAdornment';
import FormControlLabel from '@mui/material/FormControlLabel';
import Snackbar from '@mui/material/Snackbar';
import Alert from '@mui/material/Alert';
import ToggleButtonGroup from '@mui/material/ToggleButtonGroup';
import ToggleButton from '@mui/material/ToggleButton';
import type { ClimateFansLayout, SettingValue, Settings, WritableSettingKey } from '../../api/types';

export type WriteSetting = (key: WritableSettingKey, value: SettingValue) => Promise<boolean>;

function Section({ title, children }: { title: string; children: React.ReactNode }) {
  return (
    <Stack spacing={1.5}>
      <Typography variant="subtitle2">{title}</Typography>
      {children}
    </Stack>
  );
}

// Integer field: keeps a local draft while typing and writes on blur / Enter only if the draft is valid and
// changed. An out-of-range draft is flagged instead of being sent (the device would reject it anyway), and the
// field re-syncs to the device value whenever the device state changes underneath it.
function NumberField({
  label,
  unit,
  value,
  min,
  max,
  settingKey,
  onWrite,
  helper,
  disabled,
}: {
  label: string;
  unit?: string;
  value: number;
  min: number;
  max: number;
  settingKey: WritableSettingKey;
  onWrite: WriteSetting;
  helper?: string;
  disabled?: boolean;
}) {
  const [draft, setDraft] = useState(String(value));
  const [seen, setSeen] = useState(value);
  if (seen !== value) {
    setSeen(value);
    setDraft(String(value));
  }

  const parsed = draft.trim() === '' ? NaN : Number(draft);
  const valid = Number.isInteger(parsed) && parsed >= min && parsed <= max;

  const commit = () => {
    if (!valid) {
      setDraft(String(value));
      return;
    }
    if (parsed !== value) void onWrite(settingKey, parsed).then((ok) => !ok && setDraft(String(value)));
  };

  return (
    <TextField
      size="small"
      label={label}
      value={draft}
      disabled={disabled}
      onChange={(e) => setDraft(e.target.value)}
      onBlur={commit}
      onKeyDown={(e) => e.key === 'Enter' && (e.target as HTMLInputElement).blur()}
      error={!valid}
      helperText={!valid ? `Whole number ${min}–${max}` : helper}
      slotProps={{
        htmlInput: { inputMode: 'numeric' },
        input: { endAdornment: unit ? <InputAdornment position="end">{unit}</InputAdornment> : undefined },
      }}
      sx={{ flex: 1, minWidth: 110 }}
    />
  );
}

function minutesToTime(minutes: number): string {
  return `${String(Math.floor(minutes / 60)).padStart(2, '0')}:${String(minutes % 60).padStart(2, '0')}`;
}

function TimeField({
  label,
  value,
  settingKey,
  onWrite,
}: {
  label: string;
  value: number;
  settingKey: WritableSettingKey;
  onWrite: WriteSetting;
}) {
  return (
    <TextField
      size="small"
      type="time"
      label={label}
      value={minutesToTime(value)}
      onChange={(e) => {
        const [h, m] = e.target.value.split(':').map(Number);
        if (Number.isInteger(h) && Number.isInteger(m) && h * 60 + m !== value) void onWrite(settingKey, h * 60 + m);
      }}
      slotProps={{ inputLabel: { shrink: true } }}
      sx={{ flex: 1 }}
    />
  );
}

function ToggleRow({
  label,
  checked,
  settingKey,
  onWrite,
}: {
  label: string;
  checked: boolean;
  settingKey: WritableSettingKey;
  onWrite: WriteSetting;
}) {
  return (
    <FormControlLabel
      control={<Switch size="small" checked={checked} onChange={(e) => void onWrite(settingKey, e.target.checked)} />}
      label={label}
    />
  );
}

function DutySlider({
  label,
  value,
  settingKey,
  onWrite,
}: {
  label: string;
  value: number;
  settingKey: WritableSettingKey;
  onWrite: WriteSetting;
}) {
  const [draft, setDraft] = useState(value);
  const [seen, setSeen] = useState(value);
  if (seen !== value) {
    setSeen(value);
    setDraft(value);
  }
  return (
    <Stack direction="row" spacing={2} sx={{ alignItems: 'center' }}>
      <Typography variant="body2" color="text.secondary" sx={{ width: 64 }}>
        {label}
      </Typography>
      <Slider
        size="small"
        min={0}
        max={100}
        value={draft}
        onChange={(_e, v) => setDraft(v)}
        onChangeCommitted={(_e, v) => v !== value && void onWrite(settingKey, v)}
      />
      <Typography variant="body2" sx={{ width: 44, textAlign: 'right', fontWeight: 600 }}>
        {draft}%
      </Typography>
    </Stack>
  );
}

function Group({ title, children }: { title: string; children: React.ReactNode }) {
  // Cards flow into CSS columns (no dead space under a short card); breakInside keeps each card whole.
  return (
    <Card sx={{ breakInside: 'avoid', mb: 3, display: 'block' }}>
      <CardContent>
        <Typography variant="overline" color="text.secondary">
          {title}
        </Typography>
        <Stack spacing={2.5} sx={{ mt: 1.5 }}>
          {children}
        </Stack>
      </CardContent>
    </Card>
  );
}

// The whole settings page: independent cards in a responsive grid, one per concern, so the page reads as a set of
// small forms instead of one long column. Every control writes on its own (see the field components above).
export function SettingsCard({ settings, onWrite }: { settings: Settings; onWrite: WriteSetting }) {
  const [failed, setFailed] = useState<string | null>(null);

  // Every write goes through here so a device-side rejection surfaces once, in one place.
  const write: WriteSetting = async (key, value) => {
    const ok = await onWrite(key, value);
    if (!ok) setFailed(`Device rejected ${key} = ${String(value)}`);
    return ok;
  };

  return (
    <>
      <Box sx={{ columnCount: { xs: 1, md: 2 }, columnGap: 3 }}>
        <Group title="Light">
          <Section title="Schedule">
            <Stack direction="row" spacing={1.5}>
              <TimeField label="On" value={settings.light.start_min} settingKey="light.start_min" onWrite={write} />
              <TimeField label="Off" value={settings.light.end_min} settingKey="light.end_min" onWrite={write} />
            </Stack>
            <Typography variant="caption" color="text.secondary">
              Same on and off time means no schedule (lamp stays off). Off earlier than on wraps past midnight.
            </Typography>
          </Section>
        </Group>

        <Group title="Climate">
          <Section title="Temperature">
            <ToggleRow label="Automatic temperature control" checked={settings.temperature.ctrl} settingKey="temperature.ctrl" onWrite={write} />
            <Stack direction="row" spacing={1.5}>
              <NumberField label="Min" unit="°C" value={settings.temperature.min_c} min={0} max={99} settingKey="temperature.min_c" onWrite={write} />
              <NumberField label="Max" unit="°C" value={settings.temperature.max_c} min={0} max={99} settingKey="temperature.max_c" onWrite={write} />
            </Stack>
            <Typography variant="caption" color="text.secondary">
              Raising min above max (or lowering max below min) moves the other bound along with it.
            </Typography>
          </Section>
          <Divider />
          <Section title="Humidity">
            <ToggleRow label="Automatic humidity control" checked={settings.humidity.ctrl} settingKey="humidity.ctrl" onWrite={write} />
            <Stack direction="row" spacing={1.5}>
              <NumberField label="Min" unit="%" value={settings.humidity.min} min={0} max={100} settingKey="humidity.min" onWrite={write} />
              <NumberField label="Max" unit="%" value={settings.humidity.max} min={0} max={100} settingKey="humidity.max" onWrite={write} />
            </Stack>
          </Section>
        </Group>

        <Group title="Watering">
          <Section title="Schedule">
            <ToggleRow label="Scheduled watering" checked={settings.watering.enabled} settingKey="watering.enabled" onWrite={write} />
            <Stack direction="row" spacing={1.5}>
              <NumberField label="Interval" unit="min" value={settings.watering.interval_min} min={0} max={14399} settingKey="watering.interval_min" onWrite={write} />
              <NumberField label="Pulse" unit="s" value={settings.watering.duration_s} min={0} max={99} settingKey="watering.duration_s" onWrite={write} helper="0 = never pulses" />
            </Stack>
          </Section>
          <Divider />
          <Section title="Soil moisture trigger">
            <Stack direction="row" spacing={1.5} useFlexGap sx={{ flexWrap: 'wrap' }}>
              <NumberField label="Poll every" unit="s" value={settings.soil.interval_s} min={0} max={65535} settingKey="soil.interval_s" onWrite={write} helper="0 = sensor off" />
              <NumberField label="Dry threshold" value={settings.soil.threshold_raw} min={0} max={4095} settingKey="soil.threshold_raw" onWrite={write} helper="Raw ADC, higher = drier" />
              <NumberField label="Dry delay" unit="s" value={settings.soil.delay_s} min={0} max={65535} settingKey="soil.delay_s" onWrite={write} helper="Dry this long → water" />
            </Stack>
          </Section>
        </Group>

        <Group title="Fans">
          <Section title="Manual duty">
            <DutySlider label="Intake" value={settings.manual_fan.intake_duty} settingKey="manual_fan.intake_duty" onWrite={write} />
            <DutySlider label="Exhaust" value={settings.manual_fan.exhaust_duty} settingKey="manual_fan.exhaust_duty" onWrite={write} />
          </Section>
          {settings.fan && (
            <>
              <Divider />
              <Section title="Climate fan layout">
                <ToggleButtonGroup
                  size="small"
                  exclusive
                  value={settings.fan.climate_fans}
                  onChange={(_event, value: ClimateFansLayout | null) => value && void write('fan.climate_fans', value)}
                >
                  <ToggleButton value="both">Both</ToggleButton>
                  <ToggleButton value="intake">Intake</ToggleButton>
                  <ToggleButton value="exhaust">Exhaust</ToggleButton>
                </ToggleButtonGroup>
                <Typography variant="caption" color="text.secondary">
                  {settings.temperature.ctrl
                    ? 'The fan not selected here becomes a manual circulation fan (manual duty applies to it).'
                    : 'Only applies while temperature control is enabled - both fans are manual otherwise.'}
                </Typography>
              </Section>
            </>
          )}
        </Group>
      </Box>
      <Snackbar open={failed !== null} autoHideDuration={4000} onClose={() => setFailed(null)}>
        <Alert severity="error" onClose={() => setFailed(null)}>
          {failed}
        </Alert>
      </Snackbar>
    </>
  );
}
