export type Zone = 'ok' | 'low' | 'high' | 'off';

export const ZONE_COLOR: Record<Zone, string> = {
  ok: '#5fd98a',
  low: '#5bc8e8',
  high: '#f2685c',
  off: 'rgba(255,255,255,0.4)',
};

export function zoneColor(zone: Zone): string {
  return ZONE_COLOR[zone];
}

