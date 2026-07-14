import type { ModeRenderContext } from './index.ts';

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

export function renderRainbowRipple(ctx: ModeRenderContext): void {
  const { node, now } = ctx;
  const N = node.leds.length;

  const speed = 0.2 + node.momentum * 0.5;
  const width = 30 + node.momentum * 60;
  const timeSinceImpact = now - node.lastImpactTime;
  const ripplePos = timeSinceImpact * speed;

  for (let i = 0; i < N; i++) {
    const distFromOrigin = Math.min(i, N - i);
    const distFromRipple = Math.abs(distFromOrigin - ripplePos % (N / 2));

    if (distFromRipple < width) {
      const t = distFromRipple / width;
      const hue = (i / N * 360 + now * 0.1) % 360;
      const brightness = (1 - t) * Math.max(0.2, 1 - timeSinceImpact / (node.config.decayMs * 2));
      const [r, g, b] = hslToRgb(hue, 1, 0.5);
      node.leds[i].r = r * brightness;
      node.leds[i].g = g * brightness;
      node.leds[i].b = b * brightness;
    } else {
      node.leds[i].r = 0;
      node.leds[i].g = 0;
      node.leds[i].b = 0;
    }
  }
}
