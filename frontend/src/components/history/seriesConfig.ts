import type { ChartSamplePoint } from '../../history/transform';

export type SeriesAxis = 'temp' | 'pct' | 'rpm';

export interface SeriesDef {
  key: keyof ChartSamplePoint;
  label: string;
  axis: SeriesAxis;
  color: string;
  defaultVisible: boolean;
}

export const SERIES: SeriesDef[] = [
  { key: 'plantTemp', label: 'Plant temp', axis: 'temp', color: '#5fd98a', defaultVisible: true },
  { key: 'intakeTemp', label: 'Intake temp', axis: 'temp', color: '#f0b429', defaultVisible: false },
  { key: 'plantHumidity', label: 'Plant humidity', axis: 'pct', color: '#5bc8e8', defaultVisible: true },
  { key: 'intakeHumidity', label: 'Intake humidity', axis: 'pct', color: '#a5b4fc', defaultVisible: false },
  { key: 'soilPct', label: 'Soil moisture', axis: 'pct', color: '#c98a4b', defaultVisible: false },
  { key: 'intakeDuty', label: 'Intake fan duty', axis: 'pct', color: '#e8a9dd', defaultVisible: false },
  { key: 'exhaustDuty', label: 'Exhaust fan duty', axis: 'pct', color: '#f2685c', defaultVisible: false },
  { key: 'intakeRpm', label: 'Intake RPM', axis: 'rpm', color: '#9aa5b1', defaultVisible: false },
  { key: 'exhaustRpm', label: 'Exhaust RPM', axis: 'rpm', color: '#6b7684', defaultVisible: false },
];

export interface BooleanTrackDef {
  key: 'pump' | 'humidifier' | 'lamp' | 'testingMode' | 'errorPresent';
  label: string;
  color: string;
}

export const BOOLEAN_TRACKS: BooleanTrackDef[] = [
  { key: 'pump', label: 'Pump', color: '#5bc8e8' },
  { key: 'humidifier', label: 'Humidifier', color: '#a5b4fc' },
  { key: 'lamp', label: 'Lamp', color: '#f0b429' },
  { key: 'testingMode', label: 'Testing mode', color: '#c98a4b' },
  { key: 'errorPresent', label: 'Error active', color: '#f2685c' },
];
