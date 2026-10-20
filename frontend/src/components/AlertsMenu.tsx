import { useState } from 'react';
import IconButton from '@mui/material/IconButton';
import Tooltip from '@mui/material/Tooltip';
import Popover from '@mui/material/Popover';
import Stack from '@mui/material/Stack';
import Box from '@mui/material/Box';
import Typography from '@mui/material/Typography';
import Switch from '@mui/material/Switch';
import Slider from '@mui/material/Slider';
import Divider from '@mui/material/Divider';
import ButtonBase from '@mui/material/ButtonBase';
import NotificationsNoneIcon from '@mui/icons-material/NotificationsNone';
import NotificationsOffOutlinedIcon from '@mui/icons-material/NotificationsOffOutlined';
import PlayArrowRoundedIcon from '@mui/icons-material/PlayArrowRounded';
import VolumeDownRoundedIcon from '@mui/icons-material/VolumeDownRounded';
import VolumeUpRoundedIcon from '@mui/icons-material/VolumeUpRounded';
import CheckCircleRoundedIcon from '@mui/icons-material/CheckCircleRounded';
import RadioButtonUncheckedIcon from '@mui/icons-material/RadioButtonUnchecked';
import type { AlertSettings } from '../alerts/settings';
import { ALERT_SOUNDS, playAlertSound } from '../alerts/sounds';

function SwitchRow({
  title,
  caption,
  checked,
  disabled,
  onChange,
}: {
  title: string;
  caption?: string;
  checked: boolean;
  disabled?: boolean;
  onChange: (checked: boolean) => void;
}) {
  return (
    <Stack direction="row" sx={{ alignItems: 'center', justifyContent: 'space-between', gap: 2 }}>
      <Box sx={{ minWidth: 0 }}>
        <Typography variant="body2" sx={{ fontWeight: 600 }}>
          {title}
        </Typography>
        {caption && (
          <Typography variant="caption" color="text.secondary" sx={{ display: 'block', lineHeight: 1.35, mt: 0.25 }}>
            {caption}
          </Typography>
        )}
      </Box>
      <Switch size="small" checked={checked} disabled={disabled} onChange={(_e, value) => onChange(value)} />
    </Stack>
  );
}

export function AlertsMenu({ settings, onChange }: { settings: AlertSettings; onChange: (patch: Partial<AlertSettings>) => void }) {
  const [anchor, setAnchor] = useState<HTMLElement | null>(null);

  const toggleEnabled = (enabled: boolean) => {
    onChange({ enabled });
    // The system asks once; without a grant only the sound plays.
    if (enabled && typeof Notification !== 'undefined' && Notification.permission === 'default') void Notification.requestPermission();
  };

  return (
    <>
      <Tooltip title="Error alerts">
        <IconButton size="small" onClick={(event) => setAnchor(event.currentTarget)} sx={{ flexShrink: 0 }}>
          {settings.enabled ? <NotificationsNoneIcon fontSize="small" /> : <NotificationsOffOutlinedIcon fontSize="small" />}
        </IconButton>
      </Tooltip>
      <Popover
        open={Boolean(anchor)}
        anchorEl={anchor}
        onClose={() => setAnchor(null)}
        anchorOrigin={{ vertical: 'bottom', horizontal: 'right' }}
        transformOrigin={{ vertical: 'top', horizontal: 'right' }}
        slotProps={{ paper: { sx: { mt: 1, width: 340 } } }}
      >
        <Stack sx={{ p: 2.5, gap: 2 }}>
          <Typography variant="overline" color="text.secondary" sx={{ lineHeight: 1 }}>
            Error alerts
          </Typography>

          <SwitchRow
            title="Alert on new errors"
            caption="Sound always plays. A system notification is added while the window is in the background."
            checked={settings.enabled}
            onChange={toggleEnabled}
          />

          <Divider />

          <Typography variant="body2" sx={{ fontWeight: 600, mb: -0.5 }}>
            Alert sound
          </Typography>

          <Stack direction="row" sx={{ alignItems: 'center', gap: 1.5 }}>
            <VolumeDownRoundedIcon fontSize="small" sx={{ color: 'text.secondary' }} />
            <Slider
              size="small"
              min={0.1}
              max={1}
              step={0.05}
              value={settings.volume}
              onChange={(_e, value) => onChange({ volume: value })}
              onChangeCommitted={() => playAlertSound(settings.soundId, settings.volume)}
              aria-label="Volume"
            />
            <VolumeUpRoundedIcon fontSize="small" sx={{ color: 'text.secondary' }} />
          </Stack>

          <Stack sx={{ gap: 0.75 }}>
            {ALERT_SOUNDS.map((sound) => {
              const selected = settings.soundId === sound.id;
              return (
                <ButtonBase
                  key={sound.id}
                  onClick={() => {
                    onChange({ soundId: sound.id });
                    playAlertSound(sound.id, settings.volume);
                  }}
                  sx={{
                    display: 'flex',
                    alignItems: 'center',
                    justifyContent: 'flex-start',
                    gap: 1.5,
                    px: 1.5,
                    py: 1.25,
                    borderRadius: 1, // theme radius, same as the Settings fields
                    textAlign: 'left',
                    border: '1px solid',
                    borderColor: selected ? 'primary.main' : 'divider',
                    bgcolor: selected ? 'rgba(95,217,138,0.08)' : 'transparent',
                    '&:hover': { bgcolor: selected ? 'rgba(95,217,138,0.12)' : 'action.hover' },
                  }}
                >
                  {selected ? (
                    <CheckCircleRoundedIcon fontSize="small" color="primary" />
                  ) : (
                    <RadioButtonUncheckedIcon fontSize="small" sx={{ color: 'text.disabled' }} />
                  )}
                  <Box sx={{ flexGrow: 1, minWidth: 0 }}>
                    <Typography variant="body2" sx={{ fontWeight: 600 }}>
                      {sound.label}
                    </Typography>
                    <Typography variant="caption" color="text.secondary" sx={{ display: 'block', lineHeight: 1.3 }}>
                      {sound.description}
                    </Typography>
                  </Box>
                  <PlayArrowRoundedIcon fontSize="small" sx={{ color: 'text.secondary', flexShrink: 0 }} />
                </ButtonBase>
              );
            })}
          </Stack>
        </Stack>
      </Popover>
    </>
  );
}
