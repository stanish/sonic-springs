import type { NodeId, SensorEvent } from '../engine/types.ts';
import type { AdminPanel } from '../admin/panel.ts';

type SensorCallback = (event: SensorEvent) => void;

export class MockSensor {
  callback: SensorCallback;
  keyMap: Record<string, NodeId> = { '1': 0, '2': 1, '3': 2, '!': 0, '@': 1, '#': 2 };
  adminPanel: AdminPanel | null = null;

  constructor(callback: SensorCallback) {
    this.callback = callback;
    this.setupKeyboard();
    // Node-click handling lives in main.ts so it can route Tune clicks to the
    // real device; the keyboard stays here as a simulation-only affordance.
  }

  private emit(nodeId: NodeId, intensity: number): void {
    const now = performance.now();
    this.callback({ nodeId, timestamp: now, intensity, phase: 'land' });
  }

  setupKeyboard(): void {
    window.addEventListener('keydown', (e) => {
      if (!(e.key in this.keyMap)) return;
      const intensity = e.shiftKey ? 1.0 : 0.5 + Math.random() * 0.3;

      if (this.adminPanel?.isPreviewActive) {
        this.adminPanel.triggerPreviewImpact(intensity);
      } else {
        this.emit(this.keyMap[e.key], intensity);
      }
    });
  }

}
