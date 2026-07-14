import type { NodeRuntime, SystemConfig } from './types.ts';
import { decayMomentum } from './momentum.ts';

export function updateNodeState(node: NodeRuntime, system: SystemConfig, now: number, dt: number): void {
  decayMomentum(node, dt);

  const timeSinceImpact = now - node.lastImpactTime;

  if (node.state === 'active' || node.state === 'decaying') {
    if (timeSinceImpact > node.config.decayMs) {
      node.state = 'decaying';
    }
    if (timeSinceImpact > system.idleTimeoutMs) {
      node.state = 'idle';
      node.momentum = 0;
    }
  }
}

export function getDecayFactor(node: NodeRuntime, system: SystemConfig, now: number): number {
  if (node.state === 'idle') return 0;
  if (node.lastImpactTime === 0) return 0;

  const timeSinceImpact = now - node.lastImpactTime;
  if (timeSinceImpact <= 0) return 1;

  // Hold active mode at 100% until 1s before idle timeout, then crossfade
  const fadeMs = 1000;
  const fadeStart = system.idleTimeoutMs - fadeMs;
  if (timeSinceImpact <= fadeStart) return 1;
  return Math.max(0, 1 - (timeSinceImpact - fadeStart) / fadeMs);
}
