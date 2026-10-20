// Alert sounds are synthesised with Web Audio (no audio assets to ship or license). All of them are deliberately soft:
// sine/triangle tones, a ~10 ms attack so there is no click, and a smooth exponential decay - noticeable, never harsh.

export interface AlertSound {
  id: string;
  label: string;
  description: string;
  play: (ctx: AudioContext, out: AudioNode, t0: number) => void;
}

// One bell-like note: a fundamental plus a quiet upper partial, fast attack, long exponential tail.
function bell(ctx: AudioContext, out: AudioNode, t0: number, freq: number, gain: number, decay: number, partial = 2.76) {
  for (const [mult, level] of [[1, 1], [partial, 0.25]] as const) {
    const osc = ctx.createOscillator();
    const env = ctx.createGain();
    osc.type = 'sine';
    osc.frequency.value = freq * mult;
    env.gain.setValueAtTime(0.0001, t0);
    env.gain.exponentialRampToValueAtTime(gain * level, t0 + 0.012);
    env.gain.exponentialRampToValueAtTime(0.0001, t0 + decay);
    osc.connect(env).connect(out);
    osc.start(t0);
    osc.stop(t0 + decay + 0.05);
  }
}

export const ALERT_SOUNDS: AlertSound[] = [
  {
    id: 'chime',
    label: 'Chime',
    description: 'Two soft bell notes, rising',
    play: (ctx, out, t) => {
      bell(ctx, out, t, 659.25, 0.5, 1.1); // E5
      bell(ctx, out, t + 0.22, 880, 0.5, 1.4); // A5
    },
  },
  {
    id: 'droplet',
    label: 'Droplet',
    description: 'A water drop, twice',
    play: (ctx, out, t) => {
      for (const start of [t, t + 0.34]) {
        const osc = ctx.createOscillator();
        const env = ctx.createGain();
        osc.type = 'sine';
        osc.frequency.setValueAtTime(1250, start);
        osc.frequency.exponentialRampToValueAtTime(520, start + 0.16);
        env.gain.setValueAtTime(0.0001, start);
        env.gain.exponentialRampToValueAtTime(0.55, start + 0.01);
        env.gain.exponentialRampToValueAtTime(0.0001, start + 0.32);
        osc.connect(env).connect(out);
        osc.start(start);
        osc.stop(start + 0.35);
      }
    },
  },
  {
    id: 'marimba',
    label: 'Marimba',
    description: 'Three short wooden plucks, descending',
    play: (ctx, out, t) => {
      [783.99, 659.25, 523.25].forEach((freq, i) => bell(ctx, out, t + i * 0.16, freq, 0.55, 0.45, 4)); // G5 E5 C5
    },
  },
  {
    id: 'glass',
    label: 'Glass',
    description: 'A clear, airy fifth with a long tail',
    play: (ctx, out, t) => {
      bell(ctx, out, t, 987.77, 0.35, 2.0, 2.0); // B5
      bell(ctx, out, t + 0.04, 1479.98, 0.28, 2.0, 2.0); // F#6
    },
  },
  {
    id: 'lantern',
    label: 'Lantern',
    description: 'Warm, low-mid triangle tones, like a gentle doorbell',
    play: (ctx, out, t) => {
      [[392, 0], [523.25, 0.3]].forEach(([freq, offset]) => {
        const start = t + offset;
        const osc = ctx.createOscillator();
        const env = ctx.createGain();
        osc.type = 'triangle';
        osc.frequency.value = freq;
        env.gain.setValueAtTime(0.0001, start);
        env.gain.exponentialRampToValueAtTime(0.4, start + 0.03);
        env.gain.exponentialRampToValueAtTime(0.0001, start + 0.9);
        osc.connect(env).connect(out);
        osc.start(start);
        osc.stop(start + 0.95);
      });
    },
  },
];

let context: AudioContext | null = null;

export function playAlertSound(id: string, volume: number): void {
  const sound = ALERT_SOUNDS.find((s) => s.id === id) ?? ALERT_SOUNDS[0];
  try {
    context ??= new AudioContext();
    const ctx = context;
    void ctx.resume();
    const master = ctx.createGain();
    master.gain.value = Math.min(1, Math.max(0, volume));
    master.connect(ctx.destination);
    sound.play(ctx, master, ctx.currentTime + 0.02);
  } catch {
    // no audio device / blocked - the system notification still goes out
  }
}
