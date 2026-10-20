import { useEffect, useState } from 'react';
import Stack from '@mui/material/Stack';
import Typography from '@mui/material/Typography';

// "Updated 2 s ago" for the live stream: the controller broadcasts every second, so this turning amber/red is the
// earliest visible sign that data stopped flowing (before the connection watchdog gives up).
export function UpdatedIndicator({ updatedAt }: { updatedAt: number }) {
  const [now, setNow] = useState(() => Date.now());
  useEffect(() => {
    const timer = window.setInterval(() => setNow(Date.now()), 1000);
    return () => window.clearInterval(timer);
  }, []);

  const seconds = Math.max(0, Math.round((now - updatedAt) / 1000));
  const color = seconds <= 3 ? '#5fd98a' : seconds <= 8 ? '#f0b429' : '#f2685c';
  const text = seconds <= 1 ? 'Updated just now' : seconds < 60 ? `Updated ${seconds} s ago` : `No data for ${Math.floor(seconds / 60)} min`;

  return (
    <Stack direction="row" sx={{ alignItems: 'center', gap: 0.75 }}>
      <span style={{ width: 8, height: 8, borderRadius: 4, background: color }} />
      <Typography variant="caption" color="text.secondary">
        {text}
      </Typography>
    </Stack>
  );
}
