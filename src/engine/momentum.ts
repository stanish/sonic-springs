import type { NodeRuntime } from './types.ts';

const MOMENTUM_DECAY_RATE = 0.0001;
const MOMENTUM_MAX = 1.0;

export function applyImpact(node: NodeRuntime, intensity: number, now: number, momentumGain: number): void {
  const timeSinceLast = now - node.lastImpactTime;
  if (timeSinceLast < node.config.debounceMs) return;

  node.momentum = Math.min(MOMENTUM_MAX, node.momentum + momentumGain * intensity);
  node.lastImpactTime = now;
  node.lastImpactIntensity = intensity;
  node.state = 'active';
}

export function decayMomentum(node: NodeRuntime, dt: number): void {
  node.momentum = Math.max(0, node.momentum - MOMENTUM_DECAY_RATE * dt);
}
