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
// A socket that never opens (e.g. the host is on a network we just left: SYN goes nowhere) fires no event for a
// minute or more; give up on it and retry instead of sitting in "Connecting" forever.
const CONNECT_TIMEOUT_MS = 20_000;
// The controller broadcasts `state` every second. Silence for this long means the link is dead even though the socket
// still looks open (half-open TCP after switching Wi-Fi networks, sleep/wake) - drop it and reconnect.
const STALE_LINK_MS = 10_000;
const WATCHDOG_TICK_MS = 1_000;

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
  const watchdogRef = useRef<number | null>(null);
  const lastMessageAtRef = useRef(0);
  const connectStartedAtRef = useRef(0);
  const connectSeqRef = useRef(0);

  // Replies are matched to requests purely by order, so requests left over from a dead socket would swallow the
  // replies of the next one. Settle everything outstanding whenever a socket goes away.
  const failPending = useCallback(() => {
    for (const resolve of pendingWriteResolvers.current.splice(0))
      resolve({ type: 'write_setting_result', ok: false, error: 'invalid_setting_or_value' });
    for (const resolve of pendingClearResolvers.current.splice(0))
      resolve({ type: 'clear_errors_result', ok: false, error: 'unknown_action' });
    for (const resolve of pendingHistoryResolvers.current.splice(0))
      resolve({ type: 'history', ok: false, error: 'history_unavailable', records: [], next: 0, more: false });
  }, []);

  const stopWatchdog = useCallback(() => {
    if (watchdogRef.current !== null) {
      window.clearInterval(watchdogRef.current);
      watchdogRef.current = null;
    }
  }, []);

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
    connectSeqRef.current++;
    stopReconnectTimer();
    stopWatchdog();
    stopMock();
    wsRef.current?.close();
    wsRef.current = null;
    failPending();
    setMockScenarioId(null);
    setStatus('idle');
    setState(null);
  }, [stopMock, stopReconnectTimer, stopWatchdog, failPending]);

  const startMock = useCallback(
    (scenarioId: MockScenarioId) => {
      lastCredentialsRef.current = null;
      connectSeqRef.current++;
      stopReconnectTimer();
      stopWatchdog();
      stopMock();
      wsRef.current?.close();
      wsRef.current = null;
      failPending();
      setLastError(null);
      setClockEpoch('legacy-local'); // mock messages carry no `clock` field
      setMockScenarioId(scenarioId);
      statusRef.current = 'mock'; // synchronously: children mounting on the first mock state already query history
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
    [stopMock, stopReconnectTimer, stopWatchdog, failPending],
  );

  const connectLive = useCallback(
    (credentials: DeviceCredentials, isRetry = false) => {
      stopReconnectTimer();
      stopWatchdog();
      stopMock();
      const previous = wsRef.current;
      wsRef.current = null; // detach first so the old socket's late events are ignored
      previous?.close();
      failPending();
      // A fresh connect (new/edited controller) starts the backoff over; a retry keeps counting.
      if (!isRetry) attemptRef.current = 0;
      lastCredentialsRef.current = credentials;
      wasAuthFailedRef.current = false;
      setMockScenarioId(null);
      setLastError(null);
      setStatus('connecting');

      // Desktop app: `<name>.local` is resolved by asking the network directly first. The OS/Chromium resolver can keep
      // failing with ERR_NAME_NOT_RESOLVED for minutes after a network switch; the controller answers mDNS at once.
      const seq = ++connectSeqRef.current;
      const open = (target: string) => {
        if (seq !== connectSeqRef.current) return; // superseded while resolving
        const ws = new WebSocket(`wss://${target}:${credentials.port}/ws`);
        wsRef.current = ws;
        connectStartedAtRef.current = Date.now();
        lastMessageAtRef.current = 0;

        // Single place that reacts to a dead link, whether the socket reported it (`onclose`) or the watchdog
        // noticed it: tear the socket down and schedule the next automatic attempt.
        const handleLost = () => {
          if (wsRef.current !== ws) return;
          wsRef.current = null;
          stopWatchdog();
          try {
            ws.close();
          } catch {
            // already closed
          }
          failPending();
          void window.moonfarm?.resetNetwork();
          setStatus((current) => (current === 'auth_failed' ? current : 'disconnected'));

          // A wrong token isn't going to fix itself on retry, and a deliberate disconnect() already cleared
          // lastCredentialsRef, so neither reschedules here.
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

      watchdogRef.current = window.setInterval(() => {
        if (wsRef.current !== ws) return;
        const now = Date.now();
        if (lastMessageAtRef.current === 0) {
          if (now - connectStartedAtRef.current > CONNECT_TIMEOUT_MS) {
            setLastError('Connection timed out - is the controller reachable on this network?');
            handleLost();
          }
        } else if (now - lastMessageAtRef.current > STALE_LINK_MS) {
          setLastError('Connection lost - no data from the controller');
          handleLost();
        }
      }, WATCHDOG_TICK_MS);

      ws.onopen = () => {
        if (wsRef.current !== ws) return;
        ws.send(JSON.stringify({ type: 'auth', token: credentials.token }));
      };

      ws.onmessage = (event) => {
        if (wsRef.current !== ws) return;
        lastMessageAtRef.current = Date.now();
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

      ws.onclose = handleLost;
      };

      if (window.moonfarm && credentials.host.toLowerCase().endsWith('.local')) {
        window.moonfarm.resolveHost(credentials.host).then(
          (ip) => open(ip ?? credentials.host),
          () => open(credentials.host),
        );
      } else {
        open(credentials.host);
      }
    },
    [stopMock, stopReconnectTimer, stopWatchdog, failPending],
  );
  useEffect(() => {
    connectLiveRef.current = connectLive;
  }, [connectLive]);

  const retryNow = useCallback(() => {
    if (lastCredentialsRef.current) connectLiveRef.current(lastCredentialsRef.current, true);
  }, []);

  // The OS says a network came up (or we woke from sleep): whatever we were waiting on is obsolete, so reconnect right
  // away with a fresh backoff instead of sitting out the remaining delay - or a socket bound to the old network.
  useEffect(() => {
    const onOnline = () => {
      const credentials = lastCredentialsRef.current;
      if (!credentials || statusRef.current === 'mock' || statusRef.current === 'auth_failed') return;
      attemptRef.current = 0;
      const reconnect = () => connectLiveRef.current(credentials, true);
      if (window.moonfarm) void window.moonfarm.resetNetwork().then(reconnect, reconnect);
      else reconnect();
    };
    window.addEventListener('online', onOnline);
    return () => window.removeEventListener('online', onOnline);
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
      stopWatchdog();
      wsRef.current?.close();
    };
  }, [stopMock, stopReconnectTimer, stopWatchdog]);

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
