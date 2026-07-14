import type { ModeRenderContext } from './index.ts';

function hash(n: number): number {
  n = (n ^ (n >>> 16)) * 0x45d9f3b | 0;
  n = (n ^ (n >>> 16)) * 0x45d9f3b | 0;
  return (n ^ (n >>> 16)) >>> 0;
}

export function renderLightning(ctx: ModeRenderContext): void {
  const { node, now } = ctx;
  const { primaryColor } = node.config;
  const N = node.leds.length;
  const momentum = node.momentum;

  for (let i = 0; i < N; i++) {
    node.leds[i].r = 0;
    node.leds[i].g = 0;
    node.leds[i].b = 0;
  }

  if (node.lastImpactTime === 0) return;

  const timeSinceImpact = now - node.lastImpactTime;

  // Initial strike — bright white flash, 80ms
  if (timeSinceImpact < 80) {
    const flash = (1 - timeSinceImpact / 80) * node.lastImpactIntensity;
    for (let i = 0; i < N; i++) {
      node.leds[i].r = 255 * flash;
      node.leds[i].g = 255 * flash;
      node.leds[i].b = 255 * flash;
    }
    return;
  }

  // Aftershock crackling — random bolts flicker around the ring
  const fadeProgress = Math.min(1, timeSinceImpact / node.config.decayMs);
  const baseIntensity = (1 - fadeProgress) * node.lastImpactIntensity;
  if (baseIntensity <= 0) return;

  // More bolts with momentum, faster flicker
  const boltCount = 3 + Math.floor(momentum * 8);
  const flickerInterval = Math.max(20, Math.floor(60 - momentum * 40));
  const slot = Math.floor(now / flickerInterval);

  for (let bi = 0; bi < boltCount; bi++) {
    const h = hash(slot * 131 + bi * 997);

    // ~60% chance visible each slot — creates flicker
    if (h % 5 < 2) continue;

    const pos = h % N;
    const boltLen = 2 + (hash(h + 7) % 5); // 2–6 LEDs
    const brightness = baseIntensity * (0.4 + (hash(h + 13) % 600) / 1000);

    for (let j = 0; j < boltLen; j++) {
      const idx = (pos + j) % N;
      // Sharp edges — core bright, tips dimmer
      const edge = (j === 0 || j === boltLen - 1) ? 0.3 : 1.0;
      const b = brightness * edge;
      node.leds[idx].r = Math.min(255, node.leds[idx].r + primaryColor.r * b);
      node.leds[idx].g = Math.min(255, node.leds[idx].g + primaryColor.g * b);
      node.leds[idx].b = Math.min(255, node.leds[idx].b + primaryColor.b * b);
    }
  }
}
