import { useCallback, useState } from 'react';
import { ALERT_SOUNDS } from './sounds';

export interface AlertSettings {
  enabled: boolean; // notify when a new error becomes active while the window is not in the foreground
  soundId: string;
  volume: number; // 0..1
}

const KEY = 'moonfarm.alerts';
const DEFAULTS: AlertSettings = { enabled: true, soundId: ALERT_SOUNDS[0].id, volume: 0.6 };

function load(): AlertSettings {
  try {
    const raw = localStorage.getItem(KEY);
    return raw ? { ...DEFAULTS, ...(JSON.parse(raw) as Partial<AlertSettings>) } : DEFAULTS;
  } catch {
    return DEFAULTS;
  }
}

export function useAlertSettings(): [AlertSettings, (patch: Partial<AlertSettings>) => void] {
  const [settings, setSettings] = useState(load);
  const update = useCallback((patch: Partial<AlertSettings>) => {
    setSettings((current) => {
      const next = { ...current, ...patch };
      try {
        localStorage.setItem(KEY, JSON.stringify(next));
      } catch {
        // storage unavailable - the setting just won't persist
      }
      return next;
    });
  }, []);
  return [settings, update];
}
