import { useEffect, useState } from 'react';
import { useAlertSettings } from './alerts/settings';
import { useErrorAlerts } from './alerts/useErrorAlerts';
import { UpdatedIndicator } from './components/UpdatedIndicator';
import Box from '@mui/material/Box';
import Stack from '@mui/material/Stack';
import Container from '@mui/material/Container';
import Typography from '@mui/material/Typography';
import Tabs from '@mui/material/Tabs';
import Tab from '@mui/material/Tab';
import { ConnectionBar } from './components/ConnectionBar';
import { ConnectionProblem } from './components/ConnectionProblem';
import { ClimateHero } from './components/dashboard/ClimateHero';
import { OutputsSection } from './components/dashboard/OutputsSection';
import { SettingsCard } from './components/dashboard/SettingsCard';
import { ErrorsCard } from './components/dashboard/ErrorsCard';
import { HistoryPanel } from './components/history/HistoryPanel';
import { useDeviceState } from './hooks/useDeviceState';
import type { SettingValue, WritableSettingKey } from './api/types';
import { useControllers } from './hooks/useControllers';

type ViewTab = 'live' | 'history' | 'settings';

function App() {
  const {
    status,
    state,
    lastError,
    retry,
    retryNow,
    mockScenarioId,
    connectLive,
    startMock,
    disconnect,
    sendWriteSetting,
    sendClearErrors,
    sendGetHistory,
  } = useDeviceState();
  const { controllers, activeController, addController, updateController, removeController, setActive } =
    useControllers();
  const [tab, setTab] = useState<ViewTab>('live');
  const [alertSettings, updateAlertSettings] = useAlertSettings();
  useErrorAlerts(state, alertSettings, activeController?.label ?? 'TheMoonFarm');
  // When the newest `state` arrived (every object is a fresh broadcast), for the "Updated N s ago" indicator.
  const [updatedAt, setUpdatedAt] = useState(() => Date.now());
  useEffect(() => {
    if (state) setUpdatedAt(Date.now());
  }, [state]);
  // Desktop app only: why the controller's TLS certificate was refused (a WebSocket error alone says nothing).
  const [certProblem, setCertProblem] = useState<CertRejection | null>(null);
  useEffect(() => {
    if (status === 'connected') setCertProblem(null);
  }, [status]);
  useEffect(() => window.moonfarm?.onCertRejected(setCertProblem), []);

  useEffect(() => {
    // A saved/selected controller always wins, in dev or prod - only fall back to mock data (dev only,
    // so there's something to look at without hardware nearby) when nothing real is configured yet.
    let cancelled = false;
    if (activeController) {
      // In the desktop app the certificate pin has to be registered before the socket is opened.
      const pin = window.moonfarm?.setPinnedCert(activeController.host, activeController.certPem ?? '') ?? Promise.resolve();
      void pin.then(() => {
        if (!cancelled) connectLive(activeController);
      });
    } else if (import.meta.env.DEV) {
      startMock('live-capture');
    } else {
      disconnect();
    }
    return () => {
      cancelled = true;
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [activeController?.id, activeController?.host, activeController?.port, activeController?.token, activeController?.certPem]);

  const activeErrors = state ? state.errors.entries.filter((entry) => entry.present).length : 0;
  const writeSetting = async (key: WritableSettingKey, value: SettingValue) => (await sendWriteSetting(key, value)).ok;
  const clearErrors = async (action: 'all' | 'present' | 'code', code?: number) => (await sendClearErrors(action, code)).ok;

  return (
    <Box sx={{ minHeight: '100vh', bgcolor: 'background.default' }}>
      <ConnectionBar
        status={status}
        mockScenarioId={mockScenarioId}
        onStartMock={startMock}
        controllers={controllers}
        activeController={activeController}
        onSelectController={setActive}
        onAddController={addController}
        onUpdateController={updateController}
        onRemoveController={removeController}
        alertSettings={alertSettings}
        onAlertSettingsChange={updateAlertSettings}
      />

      <Container maxWidth="lg" sx={{ py: 4 }}>
        {!state ? (
          activeController && !(import.meta.env.DEV && status === 'mock') ? (
            <ConnectionProblem
              status={status}
              lastError={lastError}
              cert={certProblem}
              retry={retry}
              onRetry={retryNow}
            />
          ) : (
            <Typography color="text.secondary" sx={{ textAlign: 'center', py: 10 }}>
              Not connected. Use the controller menu above to add or select a device
              {import.meta.env.DEV ? ', or pick a "Mock data" scenario.' : '.'}
            </Typography>
          )
        ) : (
          <>
            <Stack direction="row" sx={{ alignItems: 'center', justifyContent: 'space-between', mb: 3 }}>
              <Tabs value={tab} onChange={(_event, value: ViewTab) => setTab(value)}>
                <Tab value="live" label="Live" />
                <Tab value="history" label="History" />
                <Tab value="settings" label="Settings" />
              </Tabs>
              <UpdatedIndicator updatedAt={updatedAt} />
            </Stack>

            {tab === 'live' && (
              <Stack spacing={3}>
                {activeErrors > 0 && <ErrorsCard errors={state.errors} onClear={clearErrors} />}
                <ClimateHero plant={state.sensors.plant} intake={state.sensors.intake} settings={state.settings} />
                <OutputsSection actuators={state.actuators} settings={state.settings} soil={state.sensors.soil} />
                {activeErrors === 0 && state.errors.entries.length > 0 && (
                  <ErrorsCard errors={state.errors} onClear={clearErrors} />
                )}
              </Stack>
            )}
            {tab === 'settings' && <SettingsCard settings={state.settings} onWrite={writeSetting} />}
            {/* Stays mounted while another tab is showing, so history keeps loading and tailing in the background and
                is already there (with its zoom and filters) when the tab is opened again. */}
            <Box sx={{ display: tab === 'history' ? 'block' : 'none' }}>
              <HistoryPanel
                key={`${activeController?.id ?? 'none'}:${state.clock?.epoch ?? 'legacy'}`}
                sendGetHistory={sendGetHistory}
                historySummary={state.history}
                currentSettings={state.settings}
              />
            </Box>
          </>
        )}
      </Container>
    </Box>
  );
}

export default App;
