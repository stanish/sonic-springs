import type { ActiveMode, NodeRuntime, RGB, SystemConfig } from '../types.ts';
import { renderSpin } from './spin.ts';
import { renderStrobe } from './strobe.ts';
import { renderRainbowRipple } from './rainbow-ripple.ts';
import { renderLightning } from './lightning.ts';
import { renderIdle } from './idle.ts';
import { getDecayFactor } from '../state.ts';

export interface ModeRenderContext {
  node: NodeRuntime;
  system: SystemConfig;
  now: number;
  activeCount: number;
  idleNodeIds: number[];
}

type ModeRenderer = (ctx: ModeRenderContext) => void;

const activeRenderers: Record<ActiveMode, ModeRenderer> = {
  'spin': renderSpin,
  'strobe': renderStrobe,
  'rainbow-ripple': renderRainbowRipple,
  'lightning': renderLightning,
};

export function renderNode(ctx: ModeRenderContext): void {
  const { node, system } = ctx;
  const N = node.leds.length;

  if (node.state === 'idle') {
    renderIdle(ctx);
  } else {
    const activeLeds: RGB[] = Array.from({ length: N }, () => ({ r: 0, g: 0, b: 0 }));
    const idleLeds: RGB[] = Array.from({ length: N }, () => ({ r: 0, g: 0, b: 0 }));

    const savedLeds = node.leds;

    node.leds = activeLeds;
    const activeMode = system.cycleModesEnabled ? system.cycleMode : node.config.activeMode;
    activeRenderers[activeMode](ctx);

    node.leds = idleLeds;
    renderIdle(ctx);

    node.leds = savedLeds;

    const decay = getDecayFactor(node, ctx.system, ctx.now);
    for (let i = 0; i < N; i++) {
      node.leds[i].r = idleLeds[i].r + (activeLeds[i].r - idleLeds[i].r) * decay;
      node.leds[i].g = idleLeds[i].g + (activeLeds[i].g - idleLeds[i].g) * decay;
      node.leds[i].b = idleLeds[i].b + (activeLeds[i].b - idleLeds[i].b) * decay;
    }
  }

  const brightnessBoost = system.crossNodeEnabled
    ? 1 + ctx.activeCount * 0.15
    : 1;
  const brightness = system.maxBrightness * brightnessBoost;

  for (let i = 0; i < N; i++) {
    node.leds[i].r = Math.min(255, node.leds[i].r * brightness);
    node.leds[i].g = Math.min(255, node.leds[i].g * brightness);
    node.leds[i].b = Math.min(255, node.leds[i].b * brightness);
  }
}
