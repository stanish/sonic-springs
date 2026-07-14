import type { ModeRenderContext } from './index.ts';

const spinState = new WeakMap<object, { lastTime: number; position: number }>();

function hslToRgb(h: number, s: number, l: number): [number, number, number] {
  const c = (1 - Math.abs(2 * l - 1)) * s;
  const x = c * (1 - Math.abs((h / 60) % 2 - 1));
  const m = l - c / 2;
  let r = 0, g = 0, b = 0;
  if (h < 60) { r = c; g = x; }
  else if (h < 120) { r = x; g = c; }
  else if (h < 180) { g = c; b = x; }
  else if (h < 240) { g = x; b = c; }
  else if (h < 300) { r = x; b = c; }
  else { r = c; b = x; }
  return [(r + m) * 255, (g + m) * 255, (b + m) * 255];
}

export function renderSpin(ctx: ModeRenderContext): void {
  const { node, now } = ctx;
  const { primaryColor, secondaryColor } = node.config;
  const N = node.leds.length;
  const cycle = ctx.system.spinCycleColors;
  const baseHue = (now / 5000 * 360) % 360; // full rainbow sweep every 5s

  // Accumulate position incrementally so speed changes only affect future movement
  let state = spinState.get(node);
  if (!state) {
    state = { lastTime: now, position: 0 };
    spinState.set(node, state);
  }

  const dt = now - state.lastTime;
  state.lastTime = now;

  const baseSpeed = 0.05;
  const speedMultiplier = 1 + node.momentum * (ctx.system.spinSpeedMax - 1);
  state.position = (state.position + baseSpeed * speedMultiplier / 1000 * N * dt) % N;

  const position = state.position;
  const tailLength = 10 + node.momentum * 20;

  for (let i = 0; i < N; i++) {
    const dist = (position - i + N) % N;

    if (dist < tailLength) {
      const t = dist / tailLength;
      const brightness = 1 - t * t;
      let r: number, g: number, b: number;
      if (cycle) {
        [r, g, b] = hslToRgb((baseHue + t * 60) % 360, 1, 0.5);
      } else {
        r = primaryColor.r + (secondaryColor.r - primaryColor.r) * t;
        g = primaryColor.g + (secondaryColor.g - primaryColor.g) * t;
        b = primaryColor.b + (secondaryColor.b - primaryColor.b) * t;
      }
      node.leds[i].r = r * brightness;
      node.leds[i].g = g * brightness;
      node.leds[i].b = b * brightness;
    } else {
      node.leds[i].r = 0;
      node.leds[i].g = 0;
      node.leds[i].b = 0;
    }
  }

  // Flash on impact — a dim wash over the whole ring, kept well below the
  // orbiting comet so the spin stays the dominant element. Fades over 200ms.
  const flashMs = 200;
  const IMPACT_FLASH_GAIN = 0.25;
  const timeSinceImpact = now - node.lastImpactTime;
  if (node.lastImpactTime > 0 && timeSinceImpact < flashMs) {
    const flash = (1 - timeSinceImpact / flashMs) * node.lastImpactIntensity * IMPACT_FLASH_GAIN;
    const [fr, fg, fb] = cycle
      ? hslToRgb(baseHue, 1, 0.5)
      : [primaryColor.r, primaryColor.g, primaryColor.b];
    for (let i = 0; i < N; i++) {
      node.leds[i].r = Math.min(255, node.leds[i].r + fr * flash);
      node.leds[i].g = Math.min(255, node.leds[i].g + fg * flash);
      node.leds[i].b = Math.min(255, node.leds[i].b + fb * flash);
    }
  }
}
