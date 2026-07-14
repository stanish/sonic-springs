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

export function renderIdle(ctx: ModeRenderContext): void {
  const { node, system } = ctx;
  const { idleProfile } = system;
  const idleColor = system.idleColors[idleProfile];
  const N = node.leds.length;

  if (idleProfile === 'off') {
    for (let i = 0; i < N; i++) {
      node.leds[i].r = 0;
      node.leds[i].g = 0;
      node.leds[i].b = 0;
    }
    return;
  }

  if (idleProfile === 'orbit') {
    const period = 2000;
    const position = ((ctx.now % period) / period) * N;
    const tailLength = 30;

    for (let i = 0; i < N; i++) {
      const dist = (position - i + N) % N;
      if (dist < tailLength) {
        const t = dist / tailLength;
        const brightness = 0.55 * (1 - t * t);
        node.leds[i].r = idleColor.r * brightness;
        node.leds[i].g = idleColor.g * brightness;
        node.leds[i].b = idleColor.b * brightness;
      } else {
        node.leds[i].r = 0;
        node.leds[i].g = 0;
        node.leds[i].b = 0;
      }
    }
    return;
  }

  if (idleProfile === 'travel') {
    const idleIds = ctx.idleNodeIds;
    const nodeCount = idleIds.length;

    if (nodeCount === 0 || !idleIds.includes(node.id)) {
      for (let i = 0; i < N; i++) { node.leds[i].r = 0; node.leds[i].g = 0; node.leds[i].b = 0; }
      return;
    }

    // Single idle node — just orbit locally, no transitions
    if (nodeCount === 1) {
      const period = 2000;
      const position = ((ctx.now % period) / period) * N;
      const tailLength = 30;
      const baseHue = (ctx.now % 5000) / 5000 * 360;
      for (let i = 0; i < N; i++) {
        const dist = (position - i + N) % N;
        if (dist < tailLength) {
          const t = dist / tailLength;
          const hue = (baseHue + t * 120) % 360;
          const brightness = 0.55 * (1 - t * t);
          const [r, g, b] = hslToRgb(hue, 1, 0.5);
          node.leds[i].r = r * brightness;
          node.leds[i].g = g * brightness;
          node.leds[i].b = b * brightness;
        } else {
          node.leds[i].r = 0; node.leds[i].g = 0; node.leds[i].b = 0;
        }
      }
      return;
    }

    const ORBIT_MS = 2000;
    const TRANSITION_MS = 500;
    const SLOT_MS = ORBIT_MS + TRANSITION_MS;
    const CYCLE_MS = SLOT_MS * nodeCount;
    const TAIL_LENGTH = 30;
    const HUE_CYCLE_MS = 5000;

    const cyclePos = ctx.now % CYCLE_MS;
    const currentSlotIdx = Math.floor(cyclePos / SLOT_MS);
    const slotPos = cyclePos - currentSlotIdx * SLOT_MS;
    const nextSlotIdx = (currentSlotIdx + 1) % nodeCount;

    const myIdx = idleIds.indexOf(node.id);

    let envelope = 0;
    if (myIdx === currentSlotIdx) {
      envelope = slotPos < ORBIT_MS ? 1 : 1 - (slotPos - ORBIT_MS) / TRANSITION_MS;
    } else if (myIdx === nextSlotIdx && slotPos >= ORBIT_MS) {
      envelope = (slotPos - ORBIT_MS) / TRANSITION_MS;
    }

    if (envelope <= 0) {
      for (let i = 0; i < N; i++) { node.leds[i].r = 0; node.leds[i].g = 0; node.leds[i].b = 0; }
      return;
    }

    let position = 0;
    if (myIdx === currentSlotIdx) {
      const orbitT = Math.min(slotPos, ORBIT_MS + TRANSITION_MS) / ORBIT_MS;
      position = (orbitT * N) % N;
    } else {
      const tp = (slotPos - ORBIT_MS) / TRANSITION_MS;
      position = (((tp - 1) * TRANSITION_MS / ORBIT_MS * N) % N + N) % N;
    }

    const baseHue = (ctx.now % HUE_CYCLE_MS) / HUE_CYCLE_MS * 360;

    for (let i = 0; i < N; i++) {
      const dist = (position - i + N) % N;
      if (dist < TAIL_LENGTH) {
        const t = dist / TAIL_LENGTH;
        const hue = (baseHue + t * 120) % 360;
        const brightness = 0.55 * (1 - t * t) * envelope;
        const [r, g, b] = hslToRgb(hue, 1, 0.5);
        node.leds[i].r = r * brightness;
        node.leds[i].g = g * brightness;
        node.leds[i].b = b * brightness;
      } else {
        node.leds[i].r = 0; node.leds[i].g = 0; node.leds[i].b = 0;
      }
    }
    return;
  }

  let intensity = 1;
  if (idleProfile === 'breathe') {
    intensity = 0.02 + 0.48 * (0.5 + 0.5 * Math.sin(ctx.now * Math.PI / 2000)); // nearly off at the trough
  } else if (idleProfile === 'glow') {
    intensity = 0.35;
  }

  for (let i = 0; i < N; i++) {
    node.leds[i].r = idleColor.r * intensity;
    node.leds[i].g = idleColor.g * intensity;
    node.leds[i].b = idleColor.b * intensity;
  }
}
