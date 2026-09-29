// Mirrors logResetReason()'s switch in src/main.cpp (esp_reset_reason_t numeric values are stable
// across ESP-IDF versions) - the `boot` event's `a` field is this raw enum value (docs/network-api.md §4.6).
const RESET_REASON_TEXT: Record<number, string> = {
  0: 'Unknown',
  1: 'Power-on',
  2: 'External pin',
  3: 'Software (esp_restart)',
  4: 'Panic/exception',
  5: 'Interrupt watchdog',
  6: 'Task watchdog',
  7: 'Other watchdog',
  8: 'Deep sleep wake',
  9: 'Brownout',
  10: 'SDIO',
};

export function resetReasonText(code: number): string {
  return RESET_REASON_TEXT[code] ?? `Unknown (${code})`;
}
