// Mock-mode stand-in for the firmware's write_setting / clear_errors handling, so the settings and error UI can be
// exercised without a device. Mirrors src/app/SettingsWriter.cpp validation and min/max auto-normalization.
import type { ClimateFansLayout, SettingValue, Settings, StateMessage, WritableSettingKey } from '../api/types';

const RANGES: Partial<Record<WritableSettingKey, [number, number]>> = {
  'light.start_min': [0, 1439],
  'light.end_min': [0, 1439],
  'humidity.min': [0, 100],
  'humidity.max': [0, 100],
  'temperature.min_c': [0, 99],
  'temperature.max_c': [0, 99],
  'watering.interval_min': [0, 14399],
  'watering.duration_s': [0, 99],
  'soil.interval_s': [0, 65535],
  'soil.threshold_raw': [0, 4095],
  'soil.delay_s': [0, 65535],
  'manual_fan.intake_duty': [0, 100],
  'manual_fan.exhaust_duty': [0, 100],
};

export function applySettingLocally(
  state: StateMessage,
  key: WritableSettingKey,
  value: SettingValue,
): StateMessage | null {
  const s: Settings = structuredClone(state.settings);
  const range = RANGES[key];
  const num = Number(value);
  if (range && !(Number.isInteger(num) && num >= range[0] && num <= range[1])) return null;

  switch (key) {
    case 'light.start_min': s.light.start_min = num; break;
    case 'light.end_min': s.light.end_min = num; break;
    case 'humidity.ctrl': s.humidity.ctrl = Boolean(value); break;
    case 'humidity.min':
      s.humidity.min = num;
      if (s.humidity.max < num) s.humidity.max = num;
      break;
    case 'humidity.max':
      s.humidity.max = num;
      if (s.humidity.min > num) s.humidity.min = num;
      break;
    case 'temperature.ctrl': s.temperature.ctrl = Boolean(value); break;
    case 'temperature.min_c':
      s.temperature.min_c = num;
      if (s.temperature.max_c < num) s.temperature.max_c = num;
      break;
    case 'temperature.max_c':
      s.temperature.max_c = num;
      if (s.temperature.min_c > num) s.temperature.min_c = num;
      break;
    case 'watering.enabled': s.watering.enabled = Boolean(value); break;
    case 'watering.interval_min': s.watering.interval_min = num; break;
    case 'watering.duration_s': s.watering.duration_s = num; break;
    case 'soil.interval_s': s.soil.interval_s = num; break;
    case 'soil.threshold_raw': s.soil.threshold_raw = num; break;
    case 'soil.delay_s': s.soil.delay_s = num; break;
    case 'manual_fan.intake_duty': s.manual_fan.intake_duty = num; break;
    case 'manual_fan.exhaust_duty': s.manual_fan.exhaust_duty = num; break;
    case 'fan.climate_fans':
      if (value !== 'both' && value !== 'intake' && value !== 'exhaust') return null;
      s.fan = { climate_fans: value as ClimateFansLayout };
      break;
    default:
      return null;
  }
  return { ...state, settings: s };
}

export function clearErrorsLocally(
  state: StateMessage,
  action: 'all' | 'present' | 'code',
  code?: number,
): { state: StateMessage; error?: 'invalid_error_code' | 'error_code_not_found' | 'unknown_action' } {
  let entries = state.errors.entries;
  if (action === 'all') {
    entries = [];
  } else if (action === 'present') {
    entries = entries.map((e) => ({ ...e, present: false }));
  } else if (action === 'code') {
    if (code === undefined || code < 1 || code > 13) return { state, error: 'invalid_error_code' };
    if (!entries.some((e) => e.code === code)) return { state, error: 'error_code_not_found' };
    entries = entries.map((e) => (e.code === code ? { ...e, present: false } : e));
  } else {
    return { state, error: 'unknown_action' };
  }
  return { state: { ...state, errors: { count: entries.length, entries } } };
}
