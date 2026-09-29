// Pulls straight from docs/mock-data (see docs/mock-data/README.md) instead of duplicating fixtures into
// the frontend - Vite's JSON/raw import plugins read these off disk at build time, so there's one source
// of truth for both the capture tooling and the UI.
import type { StateMessage } from '../api/types';

// Imported as raw text (not JSON modules) so this doesn't depend on the JSON files living under the
// frontend's own TS project root/resolveJsonModule config - docs/mock-data stays the single source of
// truth (see docs/mock-data/README.md) and we just parse it ourselves.
import healthyRaw from '../../../docs/mock-data/scenarios/healthy.json?raw';
import allErrorsActiveRaw from '../../../docs/mock-data/scenarios/all-errors-active.json?raw';
import errorsMixedHistoryRaw from '../../../docs/mock-data/scenarios/errors-mixed-history.json?raw';
import testingModeRaw from '../../../docs/mock-data/scenarios/testing-mode.json?raw';
import wateringActiveRaw from '../../../docs/mock-data/scenarios/watering-active.json?raw';
import boundarySettingsRaw from '../../../docs/mock-data/scenarios/boundary-settings.json?raw';
import stateStreamRaw from '../../../docs/mock-data/state-stream.jsonl?raw';

const staticScenarios = {
  'live-capture': { data: null as unknown as StateMessage, label: 'Live capture (replay)', description: 'Real ~60s capture from an actual device, looped' },
  healthy: { data: JSON.parse(healthyRaw) as StateMessage, label: 'Healthy', description: 'Everything nominal, no errors' },
  'all-errors-active': { data: JSON.parse(allErrorsActiveRaw) as StateMessage, label: 'All errors active', description: 'All 11 error codes present at once' },
  'errors-mixed-history': { data: JSON.parse(errorsMixedHistoryRaw) as StateMessage, label: 'Mixed error history', description: 'Some errors cleared, one still active' },
  'testing-mode': { data: JSON.parse(testingModeRaw) as StateMessage, label: 'Testing mode', description: 'Manual relay/fan override active' },
  'watering-active': { data: JSON.parse(wateringActiveRaw) as StateMessage, label: 'Watering active', description: 'Pump running, soil on the dry side' },
  'boundary-settings': { data: JSON.parse(boundarySettingsRaw) as StateMessage, label: 'Boundary settings', description: 'Every setting at its min/max extreme' },
} as const;

export type MockScenarioId = keyof typeof staticScenarios;

export interface MockScenario {
  id: MockScenarioId;
  label: string;
  description: string;
}

export const MOCK_SCENARIOS: MockScenario[] = (Object.keys(staticScenarios) as MockScenarioId[]).map((id) => ({
  id,
  label: staticScenarios[id].label,
  description: staticScenarios[id].description,
}));

export function getStaticScenario(id: Exclude<MockScenarioId, 'live-capture'>): StateMessage {
  return staticScenarios[id].data;
}

interface CapturedFrame {
  captured_at: number;
  message: StateMessage;
}

export const LIVE_CAPTURE_FRAMES: CapturedFrame[] = stateStreamRaw
  .split('\n')
  .filter((line) => line.trim().length > 0)
  .map((line) => JSON.parse(line) as CapturedFrame);
