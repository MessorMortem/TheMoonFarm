import { createContext, useCallback, useContext, useEffect, useRef, useState } from 'react';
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
import CircularProgress from '@mui/material/CircularProgress';
import ToggleButtonGroup from '@mui/material/ToggleButtonGroup';
import ToggleButton from '@mui/material/ToggleButton';
import dayjs, { type Dayjs } from 'dayjs';
import { DesktopTimePicker } from '@mui/x-date-pickers/DesktopTimePicker';
import { renderTimeViewClock } from '@mui/x-date-pickers/timeViewRenderers';
import { useOptimisticSetting } from '../../hooks/useOptimisticSetting';
import { isCirculationFan } from '../../utils/fanRole';
import type { ClimateFansLayout, SettingValue, Settings, WritableSettingKey } from '../../api/types';

export type WriteSetting = (key: WritableSettingKey, value: SettingValue) => Promise<boolean>;

// True while any write from this page is in flight: every control is locked for that time, so two overlapping edits
// can't race each other (the device applies them in order, but the optimistic display would get confusing).
const BusyContext = createContext(false);

function PendingSpinner({ pending }: { pending: boolean }) {
  return pending ? <CircularProgress size={14} thickness={5} aria-label="Sending" /> : null;
}

function Section({ title, children }: { title: string; children: React.ReactNode }) {
  return (
    <Stack spacing={1.5}>
      <Typography variant="subtitle2">{title}</Typography>
      {children}
    </Stack>
  );
}

// Integer field: keeps a local draft while typing and writes on blur / Enter only if the draft is valid and
// changed. An out-of-range draft is flagged instead of being sent (the device would reject it anyway). The draft
// stays as typed while the command is in flight and is reset to the device value if the write is rejected.
function NumberField({
  label,
  unit,
  value,
  min,
  max,
  settingKey,
  onWrite,
  helper,
}: {
  label: string;
  unit?: string;
  value: number;
  min: number;
  max: number;
  settingKey: WritableSettingKey;
  onWrite: WriteSetting;
  helper?: string;
}) {
  const busy = useContext(BusyContext);
  const [draft, setDraft] = useState(String(value));
  const [seen, setSeen] = useState(value);
  const [pending, setPending] = useState(false);
  const [focused, setFocused] = useState(false);
  // A device value that changes underneath the field is adopted, but never while the user is typing in it.
  if (seen !== value && !focused) {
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
    if (parsed === value) return;
    setPending(true);
    void onWrite(settingKey, parsed).then((ok) => {
      setPending(false);
      if (!ok) setDraft(String(value));
    });
  };

  return (
    <TextField
      size="small"
      label={label}
      value={draft}
      onChange={(e) => setDraft(e.target.value)}
      onFocus={() => setFocused(true)}
      onBlur={() => {
        setFocused(false);
        commit();
      }}
      onKeyDown={(e) => e.key === 'Enter' && (e.target as HTMLInputElement).blur()}
      error={!valid}
      helperText={!valid ? `Whole number ${min}–${max}` : helper}
      slotProps={{
        htmlInput: { inputMode: 'numeric' },
        input: {
          // readOnly, not disabled: a disabled input drops keyboard focus, which would throw the user out of the
          // field they are typing in whenever another write is in flight.
          readOnly: busy,
          endAdornment: (
            <InputAdornment position="end">
              {pending ? <CircularProgress size={14} thickness={5} /> : unit}
            </InputAdornment>
          ),
        },
      }}
      sx={{ flex: 1, minWidth: 110 }}
    />
  );
}

// Time of day as minutes since midnight, edited with MUI's clock picker (24 h).
//
// The field is uncontrolled while the user edits: keystrokes only land in `draftRef`, nothing re-renders per digit
// (typing "12" passes through "01", which must neither be saved nor rebuild the field under the cursor). The value is
// committed once editing is over - focus leaves the field, Enter, or OK in the clock - and, as a safety net, when the
// screen unmounts with an unsaved edit (e.g. switching tabs). `key` remounts the field only when the value it shows
// really changed (a commit, a rejection rolling back, the device changing it), never while the user is inside it.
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
  const busy = useContext(BusyContext);
  const save = useCallback((next: number) => onWrite(settingKey, next), [onWrite, settingKey]);
  const { value: shown, commit } = useOptimisticSetting(value, save);
  const toDayjs = (minutes: number) => dayjs().startOf('day').add(minutes, 'minute');

  const draftRef = useRef<Dayjs | null>(null);
  const shownRef = useRef(shown);
  const commitRef = useRef(commit);
  useEffect(() => {
    shownRef.current = shown;
    commitRef.current = commit;
  });

  const [editing, setEditing] = useState(false);
  const [syncedTo, setSyncedTo] = useState(shown);
  if (!editing && syncedTo !== shown) setSyncedTo(shown);

  const flush = useCallback(() => {
    const next = draftRef.current;
    draftRef.current = null;
    if (!next || !next.isValid()) return;
    const minutes = next.hour() * 60 + next.minute();
    if (minutes !== shownRef.current) void commitRef.current(minutes);
  }, []);
  useEffect(() => () => flush(), [flush]);

  const finish = () => {
    setEditing(false);
    flush();
  };

  return (
    <DesktopTimePicker
      key={syncedTo}
      label={label}
      ampm={false}
      // Analog clock in the popup (the desktop default is a plain list of numbers); the field stays typeable.
      viewRenderers={{ hours: renderTimeViewClock, minutes: renderTimeViewClock }}
      defaultValue={toDayjs(syncedTo)}
      readOnly={busy}
      onChange={(next) => {
        draftRef.current = next;
      }}
      // Not onAccept: for typing in the field MUI fires it on every valid value, i.e. after each digit. The clock's OK
      // (or Cancel) closes the popup, which is the moment to commit.
      onOpen={() => setEditing(true)}
      onClose={() => finish()}
      slotProps={{
        textField: {
          size: 'small',
          onFocus: () => setEditing(true),
          // Moving between the hour and minute parts of this field briefly reports focus as lost (no related target), so
          // decide on the next tick: only if focus really is outside the field (and its popup) is editing over.
          onBlur: (e) => {
            const root = e.currentTarget;
            window.setTimeout(() => {
              const active = document.activeElement;
              if (active && (root.contains(active) || active.closest('[role="dialog"], .MuiClock-root'))) return;
              finish();
            }, 0);
          },
          onKeyDown: (e) => {
            if (e.key === 'Enter') finish();
          },
        },
        actionBar: { actions: ['cancel', 'accept'] },
      }}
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
  const busy = useContext(BusyContext);
  const save = useCallback((next: boolean) => onWrite(settingKey, next), [onWrite, settingKey]);
  const { value, pending, commit } = useOptimisticSetting(checked, save);

  return (
    <Stack direction="row" spacing={1} sx={{ alignItems: 'center' }}>
      <FormControlLabel
        control={<Switch size="small" checked={value} disabled={busy} onChange={(e) => void commit(e.target.checked)} />}
        label={label}
      />
      <PendingSpinner pending={pending} />
    </Stack>
  );
}

function LayoutPicker({ value, onWrite }: { value: ClimateFansLayout; onWrite: WriteSetting }) {
  const busy = useContext(BusyContext);
  const save = useCallback((next: ClimateFansLayout) => onWrite('fan.climate_fans', next), [onWrite]);
  const { value: shown, pending, commit } = useOptimisticSetting(value, save);

  return (
    <Stack direction="row" spacing={1.5} sx={{ alignItems: 'center' }}>
      <ToggleButtonGroup
        size="small"
        exclusive
        disabled={busy}
        value={shown}
        onChange={(_event, next: ClimateFansLayout | null) => next && next !== shown && void commit(next)}
      >
        <ToggleButton value="both">Both</ToggleButton>
        <ToggleButton value="intake">Intake</ToggleButton>
        <ToggleButton value="exhaust">Exhaust</ToggleButton>
      </ToggleButtonGroup>
      <PendingSpinner pending={pending} />
    </Stack>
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
  const busy = useContext(BusyContext);
  const save = useCallback((next: number) => onWrite(settingKey, next), [onWrite, settingKey]);
  const { value: shown, pending, commit } = useOptimisticSetting(value, save);
  // While dragging, the slider follows the pointer; once released it holds the optimistic value.
  const [dragging, setDragging] = useState<number | null>(null);
  const display = dragging ?? shown;

  return (
    <Stack direction="row" spacing={2} sx={{ alignItems: 'center' }}>
      <Typography variant="body2" color="text.secondary" sx={{ width: 64 }}>
        {label}
      </Typography>
      <Slider
        size="small"
        min={0}
        max={100}
        value={display}
        disabled={busy}
        onChange={(_e, v) => setDragging(v)}
        onChangeCommitted={(_e, v) => {
          setDragging(null);
          if (v !== shown) void commit(v);
        }}
      />
      <Stack direction="row" spacing={0.75} sx={{ width: 60, justifyContent: 'flex-end', alignItems: 'center' }}>
        <PendingSpinner pending={pending} />
        <Typography variant="body2" sx={{ fontWeight: 600 }}>
          {display}%
        </Typography>
      </Stack>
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
  const [inFlight, setInFlight] = useState(0);

  // Every write goes through here: it locks the page while in flight and surfaces a rejection once, in one place
  // (the control that sent it rolls its own value back).
  const write: WriteSetting = useCallback(
    async (key, value) => {
      setInFlight((n) => n + 1);
      try {
        const ok = await onWrite(key, value);
        if (!ok) setFailed(`Device rejected ${key} = ${String(value)}`);
        return ok;
      } finally {
        setInFlight((n) => n - 1);
      }
    },
    [onWrite],
  );

  return (
    <BusyContext.Provider value={inFlight > 0}>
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
            <DutySlider label={isCirculationFan('intake', settings.fan?.climate_fans) ? 'Circulation' : 'Intake'} value={settings.manual_fan.intake_duty} settingKey="manual_fan.intake_duty" onWrite={write} />
            <DutySlider label={isCirculationFan('exhaust', settings.fan?.climate_fans) ? 'Circulation' : 'Exhaust'} value={settings.manual_fan.exhaust_duty} settingKey="manual_fan.exhaust_duty" onWrite={write} />
          </Section>
          {settings.fan && (
            <>
              <Divider />
              <Section title="Climate fan layout">
                <LayoutPicker value={settings.fan.climate_fans} onWrite={write} />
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
    </BusyContext.Provider>
  );
}
