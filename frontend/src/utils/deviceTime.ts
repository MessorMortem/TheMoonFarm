// Device timestamps -> true epoch milliseconds.
//
// Current firmware sends real UTC and says so with `clock.epoch: "utc"` in `state` (docs/network-api.md §4.1).
// TECH DEBT / COMPAT: firmware from before that fix sent *local* wall time (UTC+3, hardcoded in NtpSync) in the same
// fields - 3 h ahead of real UTC - and sent no `clock` field. Until every controller is reflashed, a missing
// `clock.epoch` means "shift by the legacy offset". Once all devices are on the new firmware, delete this module's
// legacy branch (keep the conversions as identity) and the `clock` check in useDeviceState.
const LEGACY_LOCAL_OFFSET_S = 3 * 3600;

let offsetSeconds = LEGACY_LOCAL_OFFSET_S;

// Called with every `state` message (before it is stored) so all later conversions use the right mode.
export function setClockEpoch(epoch: 'utc' | 'legacy-local'): void {
  offsetSeconds = epoch === 'utc' ? 0 : LEGACY_LOCAL_OFFSET_S;
}

export function isLegacyClock(): boolean {
  return offsetSeconds !== 0;
}

// Device seconds -> true epoch milliseconds.
export function deviceSecondsToMs(deviceSeconds: number): number {
  return (deviceSeconds - offsetSeconds) * 1000;
}

// True epoch milliseconds -> device seconds (for since_unix and similar request fields).
export function msToDeviceSeconds(ms: number): number {
  return Math.floor(ms / 1000) + offsetSeconds;
}
