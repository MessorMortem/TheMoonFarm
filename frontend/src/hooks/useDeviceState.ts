import { useCallback, useEffect, useRef, useState } from 'react';
import type {
  ClearErrorsResult,
  GetHistoryRequest,
  HistoryReply,
  ServerMessage,
  SettingValue,
  StateMessage,
  WritableSettingKey,
  WriteSettingResult,
} from '../api/types';
import { getStaticScenario, LIVE_CAPTURE_FRAMES, type MockScenarioId } from '../mock/scenarios';
import { queryMockHistory } from '../mock/history';
import { setClockEpoch } from '../utils/deviceTime';
import { applySettingLocally, clearErrorsLocally } from '../mock/applyLocal';

export type ConnectionStatus =
  | 'idle'
  | 'connecting'
  | 'connected'
  | 'auth_failed'
  | 'disconnected'
  | 'error'
  | 'mock';

export interface DeviceCredentials {
  host: string;
  port: number;
  token: string;
}

const LIVE_CAPTURE_INTERVAL_MS = 1000;
// Backoff between automatic reconnect attempts (seconds), last value repeats. The controller needs several seconds
// per TLS handshake, so hammering it every 3 s just keeps its few session slots busy.
const RECONNECT_DELAYS_S = [3, 5, 10, 15];

// Shown by the connection panel: which automatic attempt is pending and when it fires.
export interface RetryInfo {
  attempt: number;
  at: number;
}

export function useDeviceState() {
  const [status, setStatus] = useState<ConnectionStatus>('idle');
  const [state, setState] = useState<StateMessage | null>(null);
  const [lastError, setLastError] = useState<string | null>(null);
  const [mockScenarioId, setMockScenarioId] = useState<MockScenarioId | null>(null);
  const [retry, setRetry] = useState<RetryInfo | null>(null);
  const attemptRef = useRef(0);

  const wsRef = useRef<WebSocket | null>(null);
  const mockTimerRef = useRef<number | null>(null);
  const reconnectTimerRef = useRef<number | null>(null);
  const lastCredentialsRef = useRef<DeviceCredentials | null>(null);
  const wasAuthFailedRef = useRef(false);
  const stateRef = useRef(state);
  useEffect(() => {
    stateRef.current = state;
  }, [state]);
  const statusRef = useRef(status);
  useEffect(() => {
    statusRef.current = status;
  }, [status]);
  const pendingWriteResolvers = useRef<((result: WriteSettingResult) => void)[]>([]);
  const pendingClearResolvers = useRef<((result: ClearErrorsResult) => void)[]>([]);
  const pendingHistoryResolvers = useRef<((result: HistoryReply) => void)[]>([]);

  const stopMock = useCallback(() => {
    if (mockTimerRef.current !== null) {
      window.clearInterval(mockTimerRef.current);
      mockTimerRef.current = null;
    }
  }, []);

  const stopReconnectTimer = useCallback(() => {
    if (reconnectTimerRef.current !== null) {
      window.clearTimeout(reconnectTimerRef.current);
      reconnectTimerRef.current = null;
    }
    setRetry(null);
  }, []);

  // connectLive is declared further down (it's what a scheduled reconnect calls) - referenced through a
  // ref so this callback's own identity doesn't need to depend on the not-yet-declared function.
  const connectLiveRef = useRef<(credentials: DeviceCredentials, isRetry?: boolean) => void>(() => {});

  const disconnect = useCallback(() => {
    lastCredentialsRef.current = null;
    stopReconnectTimer();
    stopMock();
    wsRef.current?.close();
    wsRef.current = null;
    setMockScenarioId(null);
    setStatus('idle');
    setState(null);
  }, [stopMock, stopReconnectTimer]);

  const startMock = useCallback(
    (scenarioId: MockScenarioId) => {
      lastCredentialsRef.current = null;
      stopReconnectTimer();
      stopMock();
      wsRef.current?.close();
      wsRef.current = null;
      setLastError(null);
      setClockEpoch('legacy-local'); // mock messages carry no `clock` field
      setMockScenarioId(scenarioId);
      setStatus('mock');

      if (scenarioId === 'live-capture') {
        let frameIndex = 0;
        setState(LIVE_CAPTURE_FRAMES[0]?.message ?? null);
        mockTimerRef.current = window.setInterval(() => {
          frameIndex = (frameIndex + 1) % LIVE_CAPTURE_FRAMES.length;
          setState(LIVE_CAPTURE_FRAMES[frameIndex].message);
        }, LIVE_CAPTURE_INTERVAL_MS);
      } else {
        setState(getStaticScenario(scenarioId));
      }
    },
    [stopMock, stopReconnectTimer],
  );

  const connectLive = useCallback(
    (credentials: DeviceCredentials, isRetry = false) => {
      stopReconnectTimer();
      stopMock();
      wsRef.current?.close();
      // A fresh connect (new/edited controller) starts the backoff over; a retry keeps counting.
      if (!isRetry) attemptRef.current = 0;
      lastCredentialsRef.current = credentials;
      wasAuthFailedRef.current = false;
      setMockScenarioId(null);
      setLastError(null);
      setStatus('connecting');

      const ws = new WebSocket(`wss://${credentials.host}:${credentials.port}/ws`);
      wsRef.current = ws;

      ws.onopen = () => {
        if (wsRef.current !== ws) return;
        ws.send(JSON.stringify({ type: 'auth', token: credentials.token }));
      };

      ws.onmessage = (event) => {
        if (wsRef.current !== ws) return;
        let msg: ServerMessage;
        try {
          msg = JSON.parse(event.data as string) as ServerMessage;
        } catch {
          return;
        }

        switch (msg.type) {
          case 'state':
            attemptRef.current = 0;
            setClockEpoch(msg.clock?.epoch === 'utc' ? 'utc' : 'legacy-local');
            setState(msg);
            setStatus('connected');
            break;
          case 'write_setting_result':
            pendingWriteResolvers.current.shift()?.(msg);
            break;
          case 'clear_errors_result':
            pendingClearResolvers.current.shift()?.(msg);
            break;
          case 'history':
            pendingHistoryResolvers.current.shift()?.(msg);
            break;
          case 'error':
            if (msg.message === 'auth_failed') {
              wasAuthFailedRef.current = true;
              setStatus('auth_failed');
              setLastError('Wrong or missing token');
            } else {
              setLastError(msg.message);
            }
            break;
        }
      };

      ws.onerror = () => {
        if (wsRef.current !== ws) return;
        setLastError('WebSocket connection error');
      };

      ws.onclose = () => {
        // A stale/superseded socket (we've already moved on to a different connectLive/disconnect call)
        // - its close is expected housekeeping, not something to react to or reconnect from.
        if (wsRef.current !== ws) return;
        wsRef.current = null;
        setStatus((current) => (current === 'auth_failed' ? current : 'disconnected'));

        // Auto-reconnect after an unexpected drop - a wrong token isn't going to fix itself on retry,
        // and a deliberate disconnect() already cleared lastCredentialsRef, so neither reschedules here.
        if (!wasAuthFailedRef.current && lastCredentialsRef.current) {
          const credentialsToRetry = lastCredentialsRef.current;
          const attempt = attemptRef.current + 1;
          attemptRef.current = attempt;
          const delayMs = RECONNECT_DELAYS_S[Math.min(attempt - 1, RECONNECT_DELAYS_S.length - 1)] * 1000;
          setRetry({ attempt, at: Date.now() + delayMs });
          reconnectTimerRef.current = window.setTimeout(() => {
            connectLiveRef.current(credentialsToRetry, true);
          }, delayMs);
        }
      };
    },
    [stopMock, stopReconnectTimer],
  );
  useEffect(() => {
    connectLiveRef.current = connectLive;
  }, [connectLive]);

  const retryNow = useCallback(() => {
    if (lastCredentialsRef.current) connectLiveRef.current(lastCredentialsRef.current, true);
  }, []);

  const sendWriteSetting = useCallback((key: WritableSettingKey, value: SettingValue) => {
    return new Promise<WriteSettingResult>((resolve) => {
      if (statusRef.current === 'mock') {
        // The mock live-capture timer overwrites state every second, so edits only stick in static scenarios.
        const next = stateRef.current && applySettingLocally(stateRef.current, key, value);
        if (next) setState(next);
        resolve(next ? { type: 'write_setting_result', ok: true } : { type: 'write_setting_result', ok: false, error: 'invalid_setting_or_value' });
        return;
      }
      if (wsRef.current?.readyState !== WebSocket.OPEN) {
        resolve({ type: 'write_setting_result', ok: false, error: 'invalid_setting_or_value' });
        return;
      }
      pendingWriteResolvers.current.push(resolve);
      wsRef.current.send(JSON.stringify({ type: 'write_setting', key, value }));
    });
  }, []);

  const sendClearErrors = useCallback((action: 'all' | 'present' | 'code', code?: number) => {
    return new Promise<ClearErrorsResult>((resolve) => {
      if (statusRef.current === 'mock' && stateRef.current) {
        const result = clearErrorsLocally(stateRef.current, action, code);
        if (!result.error) setState(result.state);
        resolve({ type: 'clear_errors_result', ok: !result.error, error: result.error });
        return;
      }
      if (wsRef.current?.readyState !== WebSocket.OPEN) {
        resolve({ type: 'clear_errors_result', ok: false, error: 'unknown_action' });
        return;
      }
      pendingClearResolvers.current.push(resolve);
      wsRef.current.send(JSON.stringify({ type: 'clear_errors', action, code }));
    });
  }, []);

  // Works in both live and mock mode - mock mode answers from the bundled synthetic history sample
  // (docs/mock-data/history-sample.json) via the same from/since_unix/limit/more paging contract §5.4
  // describes, so the history view's loading logic doesn't need a separate code path for either mode.
  const sendGetHistory = useCallback((request: GetHistoryRequest) => {
    if (statusRef.current === 'mock') {
      return Promise.resolve(queryMockHistory(request));
    }
    return new Promise<HistoryReply>((resolve) => {
      if (wsRef.current?.readyState !== WebSocket.OPEN) {
        resolve({ type: 'history', ok: false, error: 'history_unavailable', records: [], next: 0, more: false });
        return;
      }
      pendingHistoryResolvers.current.push(resolve);
      wsRef.current.send(JSON.stringify({ type: 'get_history', ...request }));
    });
  }, []);

  useEffect(() => {
    return () => {
      stopMock();
      stopReconnectTimer();
      wsRef.current?.close();
    };
  }, [stopMock, stopReconnectTimer]);

  return {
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
  };
}
