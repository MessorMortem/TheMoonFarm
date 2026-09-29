// Mirrors docs/network-api.md exactly - keep field names/shapes in sync with that doc, it's the
// source of truth (and with src/net/NetworkApiServer.cpp on the firmware side).

export interface DhtSensorReading {
  valid: boolean;
  temp_c: number;
  humidity_pct: number;
  last_read_ms: number;
  last_ok_ms: number;
}

// -1 below min, 0 in range (or control disabled / reading unusable), +1 above max - see §4.1.2.
export type RangeFlag = -1 | 0 | 1;

export interface PlantSensorReading extends DhtSensorReading {
  // Optional: absent on captures from before this field existed (see docs/mock-data/README.md) - real
  // current firmware always sends both.
  temp_range?: RangeFlag;
  humidity_range?: RangeFlag;
}

export interface SoilSensorReading {
  valid: boolean;
  raw: number;
  moisture_pct: number;
  last_read_ms: number;
  last_ok_ms: number;
}

export interface Sensors {
  intake: DhtSensorReading;
  plant: PlantSensorReading;
  soil: SoilSensorReading;
}

export type ClimateFansLayout = 'both' | 'intake' | 'exhaust';

export interface Settings {
  light: { start_min: number; end_min: number };
  humidity: { ctrl: boolean; min: number; max: number };
  temperature: { ctrl: boolean; min_c: number; max_c: number };
  watering: { enabled: boolean; interval_min: number; duration_s: number };
  soil: { interval_s: number; threshold_raw: number; delay_s: number };
  manual_fan: { intake_duty: number; exhaust_duty: number };
  // Optional: absent on captures from before this field existed (see docs/mock-data/README.md) - real
  // current firmware always sends it.
  fan?: { climate_fans: ClimateFansLayout };
}

export interface RelayState {
  pump: boolean;
  humidifier: boolean;
  lamp: boolean;
}

export interface FanDuty {
  intake_duty: number;
  exhaust_duty: number;
}

export interface Actuators {
  testing_mode: boolean;
  relay: { target: RelayState; active: RelayState };
  fan: {
    target: FanDuty;
    active: FanDuty;
    rpm: { intake: number; exhaust: number };
  };
}

export interface ErrorEntry {
  code: number;
  present: boolean;
  last_seen_unix: number;
  text: string;
}

export interface Errors {
  count: number;
  entries: ErrorEntry[];
}

// history.ready === false means no history partition - every other field is then absent.
export type HistorySummary =
  | { ready: false }
  | { ready: true; records: number; capacity: number; oldest_unix: number; next: number };

export interface StateMessage {
  type: 'state';
  // Absent on firmware older than the UTC fix (timestamps were local time, UTC+3) - see utils/deviceTime.ts.
  clock?: { epoch: 'utc' };
  settings: Settings;
  sensors: Sensors;
  actuators: Actuators;
  errors: Errors;
  history: HistorySummary;
}

export interface PongMessage {
  type: 'pong';
}

export interface WriteSettingResult {
  type: 'write_setting_result';
  ok: boolean;
  error?: 'invalid_write_syntax' | 'invalid_setting_or_value';
}

export interface ClearErrorsResult {
  type: 'clear_errors_result';
  ok: boolean;
  error?: 'invalid_error_code' | 'error_code_not_found' | 'unknown_action';
}

export interface ErrorMessage {
  type: 'error';
  message: 'auth_failed' | 'invalid_json' | 'unknown_type';
}

// --- History log (docs/network-api.md §4.6) ---

// Sample flag bitmask (§4.6 table) - kept as named bits instead of a magic-number lookup at each use site.
export const HistoryFlag = {
  Pump: 1 << 0,
  Humidifier: 1 << 1,
  Lamp: 1 << 2,
  IntakeDhtValid: 1 << 3,
  PlantDhtValid: 1 << 4,
  SoilValid: 1 << 5,
  TestingMode: 1 << 6,
  TempBelowMin: 1 << 7,
  TempAboveMax: 1 << 8,
  HumidityBelowMin: 1 << 9,
  HumidityAboveMax: 1 << 10,
  TemperatureCtrl: 1 << 11,
  HumidityCtrl: 1 << 12,
  ErrorPresent: 1 << 13,
} as const;

export interface HistorySampleRecord {
  c: number;
  t: number;
  k: 's';
  f: number;
  it: number;
  ih: number;
  pt: number;
  ph: number;
  sr: number;
  id: number;
  ed: number;
  ir: number;
  er: number;
}

export type HistoryEventKind =
  | 'boot'
  | 'error_raised'
  | 'error_cleared'
  | 'testing_mode'
  | 'watering_started'
  | 'watering_ended'
  | 'temp_range'
  | 'humidity_range'
  | 'config';

export interface HistoryEventRecord {
  c: number;
  t: number;
  k: 'e';
  e: HistoryEventKind;
  a?: number;
  m?: number;
  v?: number;
  // [temp_ctrl, temp_min, temp_max, hum_ctrl, hum_min, hum_max, fan_layout]
  cfg?: [number, number, number, number, number, number, number];
}

export type HistoryRecord = HistorySampleRecord | HistoryEventRecord;

export interface HistoryReply {
  type: 'history';
  ok: boolean;
  error?: 'history_unavailable';
  records: HistoryRecord[];
  next: number;
  more: boolean;
}

export type ServerMessage =
  | StateMessage
  | PongMessage
  | WriteSettingResult
  | ClearErrorsResult
  | ErrorMessage
  | HistoryReply;

export interface GetHistoryRequest {
  from?: number;
  since_unix?: number;
  limit?: number;
}

// Keys accepted by write_setting, from the table in docs/network-api.md §5.1.
export type WritableSettingKey =
  | 'light.start_min'
  | 'light.end_min'
  | 'humidity.ctrl'
  | 'humidity.min'
  | 'humidity.max'
  | 'temperature.ctrl'
  | 'temperature.min_c'
  | 'temperature.max_c'
  | 'watering.enabled'
  | 'watering.interval_min'
  | 'watering.duration_s'
  | 'soil.interval_s'
  | 'soil.threshold_raw'
  | 'soil.delay_s'
  | 'manual_fan.intake_duty'
  | 'manual_fan.exhaust_duty'
  | 'fan.climate_fans';

export type SettingValue = number | boolean | string;
