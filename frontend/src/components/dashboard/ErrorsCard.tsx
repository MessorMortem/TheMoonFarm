import { useState } from 'react';
import Card from '@mui/material/Card';
import CardContent from '@mui/material/CardContent';
import Typography from '@mui/material/Typography';
import Stack from '@mui/material/Stack';
import Chip from '@mui/material/Chip';
import Button from '@mui/material/Button';
import IconButton from '@mui/material/IconButton';
import Tooltip from '@mui/material/Tooltip';
import Dialog from '@mui/material/Dialog';
import DialogTitle from '@mui/material/DialogTitle';
import DialogContent from '@mui/material/DialogContent';
import DialogContentText from '@mui/material/DialogContentText';
import DialogActions from '@mui/material/DialogActions';
import Snackbar from '@mui/material/Snackbar';
import Alert from '@mui/material/Alert';
import CheckCircleIcon from '@mui/icons-material/CheckCircle';
import ErrorIcon from '@mui/icons-material/Error';
import DoneIcon from '@mui/icons-material/Done';
import type { Errors } from '../../api/types';
import { formatUnixSeconds } from '../../utils/format';

export type ClearErrors = (action: 'all' | 'present' | 'code', code?: number) => Promise<boolean>;

// errors.count is the total number of log entries ever recorded (history included), NOT how many are
// currently active - a cleared error stays in the log with present:false. The badge below is computed
// from entries[].present, which is what actually matters for "is something wrong right now".
export function ErrorsCard({ errors, onClear }: { errors: Errors; onClear: ClearErrors }) {
  const activeCount = errors.entries.filter((entry) => entry.present).length;
  const [confirmAll, setConfirmAll] = useState(false);
  const [failed, setFailed] = useState(false);
  const [busy, setBusy] = useState(false);

  // Buttons lock while a request is in flight so a double click can't send it twice.
  const run = async (action: 'all' | 'present' | 'code', code?: number) => {
    setBusy(true);
    try {
      if (!(await onClear(action, code))) setFailed(true);
    } finally {
      setBusy(false);
    }
  };

  return (
    <Card>
      <CardContent>
        <Stack direction="row" sx={{ alignItems: 'center', justifyContent: 'space-between' }}>
          <Typography variant="overline" color="text.secondary">
            Errors
          </Typography>
          <Chip
            size="small"
            icon={activeCount > 0 ? <ErrorIcon fontSize="small" /> : <CheckCircleIcon fontSize="small" />}
            label={activeCount > 0 ? `${activeCount} active` : 'all clear'}
            color={activeCount > 0 ? 'error' : 'success'}
            variant={activeCount > 0 ? 'filled' : 'outlined'}
          />
        </Stack>

        {errors.entries.length === 0 ? (
          <Typography variant="body2" color="text.secondary" sx={{ mt: 1.5 }}>
            No errors logged.
          </Typography>
        ) : (
          <Stack spacing={1} sx={{ mt: 1.5 }} divider={<Stack sx={{ borderTop: '1px solid rgba(255,255,255,0.06)' }} />}>
            {errors.entries.map((entry) => (
              <Stack key={entry.code} direction="row" spacing={1.5} sx={{ alignItems: 'flex-start', py: 0.5 }}>
                <Chip
                  size="small"
                  label={entry.present ? 'active' : 'cleared'}
                  color={entry.present ? 'error' : 'default'}
                  variant={entry.present ? 'filled' : 'outlined'}
                  sx={{ mt: 0.25 }}
                />
                <Stack sx={{ flexGrow: 1 }}>
                  <Typography variant="body2">{entry.text}</Typography>
                  <Typography variant="caption" color="text.secondary">
                    code {entry.code} &middot; first seen {formatUnixSeconds(entry.last_seen_unix)}
                  </Typography>
                </Stack>
                {entry.present && (
                  <Tooltip title="Mark resolved (keeps it in the log)">
                    <IconButton size="small" disabled={busy} aria-label={`Mark error ${entry.code} resolved`} onClick={() => void run('code', entry.code)}>
                      <DoneIcon fontSize="small" />
                    </IconButton>
                  </Tooltip>
                )}
              </Stack>
            ))}
          </Stack>
        )}

        <Stack direction="row" sx={{ alignItems: 'center', justifyContent: 'space-between', mt: 2 }}>
          <Typography variant="caption" color="text.secondary">
            {errors.count} logged total
          </Typography>
          {errors.entries.length > 0 && (
            <Stack direction="row" spacing={1}>
              <Button size="small" disabled={activeCount === 0 || busy} onClick={() => void run('present')}>
                Mark all resolved
              </Button>
              <Button size="small" color="error" disabled={busy} onClick={() => setConfirmAll(true)}>
                Clear log
              </Button>
            </Stack>
          )}
        </Stack>
      </CardContent>

      <Dialog open={confirmAll} onClose={() => setConfirmAll(false)}>
        <DialogTitle>Clear the whole error log?</DialogTitle>
        <DialogContent>
          <DialogContentText>
            This erases every entry, including resolved history, from the device&apos;s error memory. It cannot be
            undone. Errors that are still happening will be logged again.
          </DialogContentText>
        </DialogContent>
        <DialogActions>
          <Button onClick={() => setConfirmAll(false)}>Cancel</Button>
          <Button
            color="error"
            onClick={() => {
              setConfirmAll(false);
              void run('all');
            }}
          >
            Clear log
          </Button>
        </DialogActions>
      </Dialog>

      <Snackbar open={failed} autoHideDuration={4000} onClose={() => setFailed(false)}>
        <Alert severity="error" onClose={() => setFailed(false)}>
          Device rejected the request
        </Alert>
      </Snackbar>
    </Card>
  );
}
