import { useState } from 'react';
import AppBar from '@mui/material/AppBar';
import Toolbar from '@mui/material/Toolbar';
import Typography from '@mui/material/Typography';
import Stack from '@mui/material/Stack';
import Chip from '@mui/material/Chip';
import Button from '@mui/material/Button';
import Menu from '@mui/material/Menu';
import MenuItem from '@mui/material/MenuItem';
import ListItemText from '@mui/material/ListItemText';
import ListItemIcon from '@mui/material/ListItemIcon';
import IconButton from '@mui/material/IconButton';
import Divider from '@mui/material/Divider';
import Dialog from '@mui/material/Dialog';
import DialogTitle from '@mui/material/DialogTitle';
import DialogContent from '@mui/material/DialogContent';
import DialogActions from '@mui/material/DialogActions';
import TextField from '@mui/material/TextField';
import SpaIcon from '@mui/icons-material/Spa';
import ScienceIcon from '@mui/icons-material/Science';
import AddIcon from '@mui/icons-material/Add';
import CloseIcon from '@mui/icons-material/Close';
import EditOutlinedIcon from '@mui/icons-material/EditOutlined';
import DeleteOutlineIcon from '@mui/icons-material/DeleteOutlineOutlined';
import ExpandMoreIcon from '@mui/icons-material/ExpandMore';
import type { ConnectionStatus } from '../hooks/useDeviceState';
import type { ControllerProfile } from '../controllers/storage';
import { AlertsMenu } from './AlertsMenu';
import type { AlertSettings } from '../alerts/settings';
import { MOCK_SCENARIOS, type MockScenarioId } from '../mock/scenarios';

const STATUS_META: Record<ConnectionStatus, { label: string; color: 'default' | 'primary' | 'error' | 'warning' | 'success' }> = {
  idle: { label: 'Not connected', color: 'default' },
  connecting: { label: 'Connecting…', color: 'warning' },
  connected: { label: 'Connected', color: 'success' },
  auth_failed: { label: 'Auth failed', color: 'error' },
  disconnected: { label: 'Disconnected', color: 'error' },
  error: { label: 'Error', color: 'error' },
  mock: { label: 'Mock data', color: 'primary' },
};

// Desktop app on Windows/Linux draws no title bar of its own (see electron/main.cjs): this header is the title bar. The
// empty parts of it drag the window, interactive parts opt out, and the right edge stays clear for the system buttons.
const desktopPlatform = typeof window !== 'undefined' ? window.moonfarm?.platform : undefined;
// Windows has its own compact title bar above the header (WindowTitleBar); only Linux still folds the header into it.
const windowsTitleBar = desktopPlatform === 'win32';
const customTitleBar = !!desktopPlatform && desktopPlatform !== 'darwin' && !windowsTitleBar;
// Width the system's minimize/maximize/close overlay takes on the right of the Windows title bar (3 x 46 px) plus air.
const WINDOWS_CONTROLS_WIDTH = 146;

function WindowTitleBar() {
  return (
    <Stack
      direction="row"
      sx={{
        height: 32, // must equal TITLE_BAR_HEIGHT in electron/main.cjs
        alignItems: 'center',
        gap: 1,
        pl: 1.5,
        pr: `${WINDOWS_CONTROLS_WIDTH}px`,
        bgcolor: '#0a0d0b',
        WebkitAppRegion: 'drag',
        userSelect: 'none',
      }}
    >
      <SpaIcon color="primary" sx={{ fontSize: 16 }} />
      <Typography variant="caption" sx={{ fontWeight: 600, letterSpacing: 0.3, color: 'text.secondary' }}>
        TheMoonFarm
      </Typography>
    </Stack>
  );
}
const customTitleBarSx = {
  gap: 2,
  minHeight: '56px !important', // must equal TITLE_BAR_HEIGHT in electron/main.cjs
  WebkitAppRegion: 'drag',
  paddingRight: 'calc(100vw - env(titlebar-area-x, 0px) - env(titlebar-area-width, 100vw) + 16px)',
  '& button, & .MuiChip-root, & input, & [role="button"]': { WebkitAppRegion: 'no-drag' },
} as const;

export function ConnectionBar({
  status,
  mockScenarioId,
  onStartMock,
  controllers,
  activeController,
  onSelectController,
  onAddController,
  onUpdateController,
  onRemoveController,
  alertSettings,
  onAlertSettingsChange,
}: {
  status: ConnectionStatus;
  mockScenarioId: MockScenarioId | null;
  onStartMock: (id: MockScenarioId) => void;
  controllers: ControllerProfile[];
  activeController: ControllerProfile | null;
  onSelectController: (id: string) => void;
  onAddController: (profile: Omit<ControllerProfile, 'id'>) => void;
  onUpdateController: (id: string, profile: Omit<ControllerProfile, 'id'>) => void;
  onRemoveController: (id: string) => void;
  alertSettings: AlertSettings;
  onAlertSettingsChange: (patch: Partial<AlertSettings>) => void;
}) {
  const [mockMenuAnchor, setMockMenuAnchor] = useState<null | HTMLElement>(null);
  const [controllerMenuAnchor, setControllerMenuAnchor] = useState<null | HTMLElement>(null);
  const [dialogOpen, setDialogOpen] = useState(false);
  const [editingId, setEditingId] = useState<string | null>(null);
  const [label, setLabel] = useState('');
  const [host, setHost] = useState('');
  const [port, setPort] = useState('443');
  const [token, setToken] = useState('');
  const [certPem, setCertPem] = useState('');

  const meta = STATUS_META[status];

  const openAddDialog = () => {
    setControllerMenuAnchor(null);
    setEditingId(null);
    setLabel('');
    setHost('');
    setPort('443');
    setToken('');
    setCertPem('');
    setDialogOpen(true);
  };

  const openEditDialog = (controller: ControllerProfile) => {
    setControllerMenuAnchor(null);
    setEditingId(controller.id);
    setLabel(controller.label);
    setHost(controller.host);
    setPort(String(controller.port));
    setToken(controller.token);
    setCertPem(controller.certPem ?? '');
    setDialogOpen(true);
  };

  const submitDialog = () => {
    const profile = { label: label || host, host, port: Number(port) || 443, token, certPem: certPem.trim() || undefined };
    if (editingId) {
      onUpdateController(editingId, profile);
    } else {
      onAddController(profile);
    }
    setDialogOpen(false);
  };

  return (
    <AppBar position="sticky" elevation={0}>
      {windowsTitleBar && <WindowTitleBar />}
      <Toolbar sx={customTitleBar ? customTitleBarSx : { gap: 2 }}>
        {!windowsTitleBar && (
          <>
            <SpaIcon color="primary" />
            <Typography variant="h6" sx={{ flexShrink: 0 }}>
              TheMoonFarm
            </Typography>
          </>
        )}

        <Button
          size="small"
          onClick={(event) => setControllerMenuAnchor(event.currentTarget)}
          endIcon={<ExpandMoreIcon />}
          sx={{ textTransform: 'none', minWidth: 0, flexShrink: 1, whiteSpace: 'nowrap', '& .label': { overflow: 'hidden', textOverflow: 'ellipsis' } }}
        >
          <span className="label">{activeController ? activeController.label : 'No controller selected'}</span>
        </Button>
        <Menu anchorEl={controllerMenuAnchor} open={Boolean(controllerMenuAnchor)} onClose={() => setControllerMenuAnchor(null)}>
          {controllers.length === 0 && (
            <MenuItem disabled>
              <ListItemText secondary="No saved controllers yet" />
            </MenuItem>
          )}
          {controllers.map((controller) => (
            <MenuItem
              key={controller.id}
              selected={controller.id === activeController?.id}
              onClick={() => {
                onSelectController(controller.id);
                setControllerMenuAnchor(null);
              }}
            >
              <ListItemText primary={controller.label} secondary={`${controller.host}:${controller.port}`} />
              <IconButton
                size="small"
                edge="end"
                onClick={(event) => {
                  event.stopPropagation();
                  openEditDialog(controller);
                }}
              >
                <EditOutlinedIcon fontSize="small" />
              </IconButton>
              <IconButton
                size="small"
                edge="end"
                onClick={(event) => {
                  event.stopPropagation();
                  onRemoveController(controller.id);
                }}
              >
                <DeleteOutlineIcon fontSize="small" />
              </IconButton>
            </MenuItem>
          ))}
          <Divider />
          <MenuItem onClick={openAddDialog}>
            <ListItemIcon>
              <AddIcon fontSize="small" />
            </ListItemIcon>
            <ListItemText primary="Add controller…" />
          </MenuItem>
        </Menu>

        <Stack direction="row" sx={{ flexGrow: 1, minWidth: 0 }} />

        <AlertsMenu settings={alertSettings} onChange={onAlertSettingsChange} />

        <Chip size="small" label={meta.label} color={meta.color} variant={status === 'mock' ? 'filled' : 'outlined'} sx={{ flexShrink: 0 }} />

        {status === 'mock' && mockScenarioId && (
          <Chip size="small" variant="outlined" label={MOCK_SCENARIOS.find((s) => s.id === mockScenarioId)?.label} sx={{ flexShrink: 0, display: { xs: 'none', md: 'inline-flex' } }} />
        )}

        {import.meta.env.DEV && (
          <>
            <Button
              size="small"
              startIcon={<ScienceIcon />}
              sx={{ flexShrink: 0, whiteSpace: 'nowrap' }}
              onClick={(event) => setMockMenuAnchor(event.currentTarget)}
            >
              Mock data
            </Button>
            <Menu anchorEl={mockMenuAnchor} open={Boolean(mockMenuAnchor)} onClose={() => setMockMenuAnchor(null)}>
              {MOCK_SCENARIOS.map((scenario) => (
                <MenuItem
                  key={scenario.id}
                  selected={scenario.id === mockScenarioId}
                  onClick={() => {
                    onStartMock(scenario.id);
                    setMockMenuAnchor(null);
                  }}
                >
                  <ListItemText primary={scenario.label} secondary={scenario.description} />
                </MenuItem>
              ))}
            </Menu>
          </>
        )}
      </Toolbar>

      <Dialog open={dialogOpen} onClose={() => setDialogOpen(false)} maxWidth="xs" fullWidth>
        <DialogTitle sx={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between' }}>
          {editingId ? 'Edit controller' : 'Add controller'}
          <IconButton size="small" onClick={() => setDialogOpen(false)}>
            <CloseIcon fontSize="small" />
          </IconButton>
        </DialogTitle>
        <DialogContent>
          <Stack spacing={2} sx={{ mt: 1 }}>
            <TextField
              label="Name"
              placeholder="Greenhouse #1"
              value={label}
              onChange={(event) => setLabel(event.target.value)}
              fullWidth
            />
            <TextField
              label="Host"
              placeholder="MoonController-XXXXXX.local"
              value={host}
              onChange={(event) => setHost(event.target.value)}
              fullWidth
            />
            <TextField label="Port" value={port} onChange={(event) => setPort(event.target.value)} fullWidth />
            <TextField
              label="Auth token"
              type="password"
              value={token}
              onChange={(event) => setToken(event.target.value)}
              helperText="From secrets_token.hex, distributed out of band - never sent except over this TLS connection."
              fullWidth
            />
            {window.moonfarm && (
              <>
                <TextField
                  label="Controller certificate (PEM)"
                  value={certPem}
                  onChange={(event) => setCertPem(event.target.value)}
                  multiline
                  minRows={3}
                  maxRows={6}
                  placeholder="-----BEGIN CERTIFICATE-----"
                  helperText="Contents of secrets_cert.pem. The app trusts exactly this certificate for this host."
                  slotProps={{ htmlInput: { style: { fontFamily: 'monospace', fontSize: 12 } } }}
                  fullWidth
                />
                <Button component="label" size="small" sx={{ alignSelf: 'flex-start' }}>
                  Load from file…
                  <input
                    hidden
                    type="file"
                    accept=".pem,.crt,.cer"
                    onChange={(event) => {
                      void event.target.files?.[0]?.text().then(setCertPem);
                      event.target.value = '';
                    }}
                  />
                </Button>
              </>
            )}
          </Stack>
        </DialogContent>
        <DialogActions>
          <Button onClick={() => setDialogOpen(false)}>Cancel</Button>
          <Button variant="contained" disabled={!host || !token} onClick={submitDialog}>
            {editingId ? 'Save & reconnect' : 'Add & connect'}
          </Button>
        </DialogActions>
      </Dialog>
    </AppBar>
  );
}
