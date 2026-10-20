import type { ClimateFansLayout } from '../api/types';

export type FanName = 'intake' | 'exhaust';

// With a single climate fan selected (layout intake/exhaust) the other fan is not part of climate control: it is a
// general-purpose circulation fan (e.g. mixing air top/bottom), no longer the box's intake or exhaust, so naming it
// "Intake"/"Exhaust" would be misleading - whether or not temperature control is currently enabled.
// `layout` is the firmware's layout; history config events encode it as 0 both, 1 intake, 2 exhaust.
export function isCirculationFan(fan: FanName, layout: ClimateFansLayout | undefined): boolean {
  return !!layout && layout !== 'both' && layout !== fan;
}

export function layoutFromCode(code: number): ClimateFansLayout {
  return code === 1 ? 'intake' : code === 2 ? 'exhaust' : 'both';
}

export function fanTitle(fan: FanName, circulation: boolean): string {
  return circulation ? 'Circulation fan' : fan === 'intake' ? 'Intake fan' : 'Exhaust fan';
}
