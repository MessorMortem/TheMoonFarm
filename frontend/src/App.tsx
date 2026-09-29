import { useEffect, useState } from 'react';
import Box from '@mui/material/Box';
import Container from '@mui/material/Container';
import Typography from '@mui/material/Typography';
import Tabs from '@mui/material/Tabs';
import Tab from '@mui/material/Tab';
import { ConnectionBar } from './components/ConnectionBar';
import { ConnectionProblem } from './components/ConnectionProblem';
import { SensorsCard } from './components/dashboard/SensorsCard';
import { ActuatorsCard } from './components/dashboard/ActuatorsCard';
import { SettingsCard } from './components/dashboard/SettingsCard';
import { ErrorsCard } from './components/dashboard/ErrorsCard';
import { HistoryPanel } from './components/history/HistoryPanel';
import { useDeviceState } from './hooks/useDeviceState';
import { useControllers } from './hooks/useControllers';

type ViewTab = 'live' | 'history';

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
  // Desktop app only: why the controller's TLS certificate was refused (a WebSocket error alone says nothing).
  const [certProblem, setCertProblem] = useState<CertRejection | null>(null);
  useEffect(() => {
    if (status === 'connected') setCertProblem(null);
  }, [status]);
  useEffect(() => window.moonfarm?.onCertRejected(setCertProblem), []);

  useEffect(() => {
    // A saved/selected controller always wins, in dev or prod - only fall back to mock data (dev only,
    // so there's something to look at without hardware nearby) when nothing real is configured yet.
    if (activeController) {
      // In the desktop app the certificate pin has to be registered before the socket is opened.
      const pin = window.moonfarm?.setPinnedCert(activeController.host, activeController.certPem ?? '') ?? Promise.resolve();
      void pin.then(() => connectLive(activeController));
    } else if (import.meta.env.DEV) {
      startMock('live-capture');
    } else {
      disconnect();
    }
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [activeController?.id, activeController?.host, activeController?.port, activeController?.token, activeController?.certPem]);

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
            <Tabs value={tab} onChange={(_event, value: ViewTab) => setTab(value)} sx={{ mb: 3 }}>
              <Tab value="live" label="Live" />
              <Tab value="history" label="History" />
            </Tabs>

            {tab === 'live' ? (
              <Box
                sx={{
                  display: 'grid',
                  gridTemplateColumns: 'repeat(auto-fit, minmax(320px, 1fr))',
                  gap: 3,
                }}
              >
                <SensorsCard intake={state.sensors.intake} plant={state.sensors.plant} soil={state.sensors.soil} />
                <ActuatorsCard actuators={state.actuators} />
                <SettingsCard
                  settings={state.settings}
                  onWrite={async (key, value) => (await sendWriteSetting(key, value)).ok}
                />
                <ErrorsCard
                  errors={state.errors}
                  onClear={async (action, code) => (await sendClearErrors(action, code)).ok}
                />
              </Box>
            ) : (
              <HistoryPanel sendGetHistory={sendGetHistory} historySummary={state.history} />
            )}
          </>
        )}
      </Container>
    </Box>
  );
}

export default App;
