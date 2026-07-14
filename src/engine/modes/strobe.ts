import type { ModeRenderContext } from './index.ts';

export function renderStrobe(ctx: ModeRenderContext): void {
  const { node } = ctx;
  const { primaryColor, secondaryColor } = node.config;
  const N = node.leds.length;
  const momentum = node.momentum;

  const burstDuration = 250;
  const timeSinceImpact = ctx.now - node.lastImpactTime;
  if (timeSinceImpact > burstDuration) {
    for (let i = 0; i < N; i++) {
      node.leds[i].r = 0;
      node.leds[i].g = 0;
      node.leds[i].b = 0;
    }
    return;
  }

  // Faster strobe rate with momentum: 80ms period → 40ms at full momentum
  const strobePeriod = 80 - momentum * 40;
  const phase = Math.floor(timeSinceImpact / strobePeriod) % 2 === 0;
  const fade = 1 - timeSinceImpact / burstDuration;

  // At low momentum: primary/off. At high momentum: primary/secondary
  const secondaryMix = momentum;

  for (let i = 0; i < N; i++) {
    if (phase) {
      node.leds[i].r = primaryColor.r * fade;
      node.leds[i].g = primaryColor.g * fade;
      node.leds[i].b = primaryColor.b * fade;
    } else {
      node.leds[i].r = secondaryColor.r * secondaryMix * fade;
      node.leds[i].g = secondaryColor.g * secondaryMix * fade;
      node.leds[i].b = secondaryColor.b * secondaryMix * fade;
    }
  }
}
