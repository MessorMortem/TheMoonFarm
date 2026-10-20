import { useEffect, useRef } from 'react';
import type { StateMessage } from '../api/types';
import type { AlertSettings } from './settings';
import { playAlertSound } from './sounds';

// Plays a sound when an error becomes *active* (absent -> present), always - the app may be full-screen but not being
// watched. The system notification is added only while the window is in the background (in the foreground the errors
// card already shows it). The first state after a (re)connect only establishes the baseline, so errors that were already active
// never alert on connect.
export function useErrorAlerts(state: StateMessage | null, settings: AlertSettings, controllerLabel: string) {
  const previous = useRef<Set<number> | null>(null);

  useEffect(() => {
    if (!state) {
      previous.current = null;
      return;
    }
    const present = new Set(state.errors.entries.filter((e) => e.present).map((e) => e.code));
    const before = previous.current;
    previous.current = present;
    if (!before || !settings.enabled) return;

    const fresh = state.errors.entries.filter((e) => e.present && !before.has(e.code));
    if (fresh.length === 0) return;
    playAlertSound(settings.soundId, settings.volume);
    if (document.hasFocus() && !document.hidden) return;
    if (typeof Notification !== 'undefined' && Notification.permission === 'granted') {
      const body = fresh.map((e) => e.text).join('\n');
      const notification = new Notification(`${controllerLabel}: ${fresh.length === 1 ? 'new error' : `${fresh.length} new errors`}`, { body, silent: true });
      notification.onclick = () => window.focus();
    }
  }, [state, settings, controllerLabel]);
}
