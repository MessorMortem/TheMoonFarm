import { useEffect, useState } from 'react';
import Card from '@mui/material/Card';
import CardContent from '@mui/material/CardContent';
import Typography from '@mui/material/Typography';
import Stack from '@mui/material/Stack';
import Button from '@mui/material/Button';
import Collapse from '@mui/material/Collapse';
import CircularProgress from '@mui/material/CircularProgress';
import WifiOffIcon from '@mui/icons-material/WifiOff';
import LockOutlinedIcon from '@mui/icons-material/LockOutlined';
import VpnKeyOffIcon from '@mui/icons-material/VpnKeyOff';
import type { ConnectionStatus, RetryInfo } from '../hooks/useDeviceState';

interface Problem {
  icon: React.ReactNode;
  title: string;
  hint: string;
  details?: string;
}

// Turns raw connection state into something a person can act on. The technical text (fingerprints, raw error)
// goes into a collapsed "Details" section instead of the header.
function describe(status: ConnectionStatus, lastError: string | null, cert: CertRejection | null): Problem {
  if (status === 'auth_failed') {
    return {
      icon: <VpnKeyOffIcon fontSize="large" color="error" />,
      title: 'The controller rejected the token',
      hint: 'Open the controller menu (top left), choose the pencil next to this controller and re-enter the token from secrets_token.hex.',
    };
  }
  if (cert) {
    const notSaved = cert.pinned === null;
    return {
      icon: <LockOutlinedIcon fontSize="large" color="error" />,
      title: notSaved ? 'No certificate saved for this controller' : "The controller's certificate doesn't match",
      hint: notSaved
        ? 'Edit the controller and load secrets_cert.pem into the certificate field.'
        : 'The certificate you saved is not the one this controller presents. Edit the controller and load the current secrets_cert.pem - it changes whenever the secrets partition is regenerated.',
      details: [
        `Host: ${cert.host}`,
        `Controller presented: ${cert.presented}`,
        cert.pinned ? `Saved certificate:      ${cert.pinned}` : `Certificates saved for: ${cert.pinnedFor.join(', ') || 'no host'}`,
        `Reason: ${cert.error}`,
      ].join('\n'),
    };
  }
  return {
    icon: <WifiOffIcon fontSize="large" color="error" />,
    title: "Can't reach the controller",
    hint: 'Check that it is powered, on the same network as this computer, and that the host and port are right. The controller can take up to ~10 seconds to answer.',
    details: lastError ?? undefined,
  };
}

export function ConnectionProblem({
  status,
  lastError,
  cert,
  retry,
  onRetry,
}: {
  status: ConnectionStatus;
  lastError: string | null;
  cert: CertRejection | null;
  retry: RetryInfo | null;
  onRetry: () => void;
}) {
  const [showDetails, setShowDetails] = useState(false);
  const [now, setNow] = useState(() => Date.now());

  // Tick only while a retry is pending; the countdown is derived from the deadline, not decremented.
  useEffect(() => {
    if (!retry) return;
    const timer = window.setInterval(() => setNow(Date.now()), 250);
    return () => window.clearInterval(timer);
  }, [retry]);

  if (status === 'connecting') {
    return (
      <Stack spacing={2} sx={{ alignItems: 'center', py: 10 }}>
        <CircularProgress size={28} />
        <Typography color="text.secondary">Connecting to the controller…</Typography>
        <Typography variant="caption" color="text.secondary">
          It can take several seconds to answer.
        </Typography>
      </Stack>
    );
  }

  const problem = describe(status, lastError, cert);
  const secondsLeft = retry ? Math.max(0, Math.ceil((retry.at - now) / 1000)) : 0;

  return (
    <Card sx={{ maxWidth: 560, mx: 'auto', mt: 6 }}>
      <CardContent>
        <Stack spacing={2}>
          <Stack direction="row" spacing={2} sx={{ alignItems: 'center' }}>
            {problem.icon}
            <Typography variant="h6">{problem.title}</Typography>
          </Stack>
          <Typography variant="body2" color="text.secondary">
            {problem.hint}
          </Typography>

          {retry && (
            <Stack spacing={0.75}>
              <Typography variant="caption" color="text.secondary">
                {secondsLeft > 0 ? `Retrying in ${secondsLeft}s` : 'Retrying…'} · attempt {retry.attempt}
              </Typography>
            </Stack>
          )}

          <Stack direction="row" spacing={1} sx={{ alignItems: 'center' }}>
            {status !== 'auth_failed' && (
              <Button variant="contained" size="small" onClick={onRetry}>
                Retry now
              </Button>
            )}
            {problem.details && (
              <Button size="small" onClick={() => setShowDetails((v) => !v)}>
                {showDetails ? 'Hide details' : 'Details'}
              </Button>
            )}
          </Stack>

          {problem.details && (
            <Collapse in={showDetails}>
              <Typography
                component="pre"
                variant="caption"
                sx={{ m: 0, p: 1.5, borderRadius: 1, bgcolor: 'action.hover', whiteSpace: 'pre-wrap', wordBreak: 'break-all' }}
              >
                {problem.details}
              </Typography>
            </Collapse>
          )}
        </Stack>
      </CardContent>
    </Card>
  );
}
