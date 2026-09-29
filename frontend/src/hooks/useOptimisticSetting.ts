import { useCallback, useEffect, useRef, useState } from 'react';

// How long a confirmed value keeps overriding the device's own until its next `state` broadcast catches up.
const CONFIRMED_HOLD_MS = 2500;

// Optimistic setting: the control shows the requested value the moment the user acts, `pending` is true while the
// command is in flight, and a rejected write puts the shown value back to what the device reports. A confirmed
// write keeps showing the new value until the device's telemetry agrees (or the hold expires), so the control never
// flickers back to the old value between the acknowledgement and the next `state` message.
export function useOptimisticSetting<T extends string | number | boolean>(
  deviceValue: T,
  save: (value: T) => Promise<boolean>,
) {
  const [optimistic, setOptimistic] = useState<{ value: T } | null>(null);
  const [pending, setPending] = useState(false);
  const holdTimer = useRef<number | null>(null);

  // The device reported a different value than last time: its truth wins, drop the override.
  const [seen, setSeen] = useState(deviceValue);
  if (seen !== deviceValue) {
    setSeen(deviceValue);
    if (!pending) setOptimistic(null);
  }

  useEffect(
    () => () => {
      if (holdTimer.current !== null) window.clearTimeout(holdTimer.current);
    },
    [],
  );

  const commit = useCallback(
    async (next: T) => {
      if (holdTimer.current !== null) window.clearTimeout(holdTimer.current);
      setOptimistic({ value: next });
      setPending(true);
      const ok = await save(next);
      setPending(false);
      if (ok) {
        holdTimer.current = window.setTimeout(() => setOptimistic(null), CONFIRMED_HOLD_MS);
      } else {
        setOptimistic(null); // rollback: show the device's value again
      }
      return ok;
    },
    [save],
  );

  return { value: optimistic ? optimistic.value : deviceValue, pending, commit };
}
