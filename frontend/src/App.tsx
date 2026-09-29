import { useEffect, useState } from 'react';
import Box from '@mui/material/Box';
import Container from '@mui/material/Container';
import Typography from '@mui/material/Typography';
import Stack from '@mui/material/Stack';
import CircularProgress from '@mui/material/CircularProgress';
import Tabs from '@mui/material/Tabs';
import Tab from '@mui/material/Tab';
import { ConnectionBar } from './components/ConnectionBar';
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

  useEffect(() => {
    // A saved/selected controller always wins, in dev or prod - only fall back to mock data (dev only,
    // so there's something to look at without hardware nearby) when nothing real is configured yet.
    if (activeController) {
      connectLive(activeController);
    } else if (import.meta.env.DEV) {
      startMock('live-capture');
    } else {
      disconnect();
    }
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [activeController?.id, activeController?.host, activeController?.port, activeController?.token]);

  return (
    <Box sx={{ minHeight: '100vh', bgcolor: 'background.default' }}>
      <ConnectionBar
        status={status}
        lastError={lastError}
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
          <Stack spacing={2} sx={{ alignItems: 'center', justifyContent: 'center', py: 10 }}>
            {status === 'connecting' ? (
              <>
                <CircularProgress size={28} />
                <Typography color="text.secondary">Connecting to device…</Typography>
              </>
            ) : (
              <Typography color="text.secondary">
                Not connected. Use the controller menu above to add or select a device
                {import.meta.env.DEV ? ', or pick a "Mock data" scenario.' : '.'}
              </Typography>
            )}
          </Stack>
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
