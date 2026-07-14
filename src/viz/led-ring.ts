import type { RGB } from '../engine/types.ts';

const RING_PADDING = 20;

export class LedRingRenderer {
  private canvas: HTMLCanvasElement;
  private ctx: CanvasRenderingContext2D;
  private ringRadius: number = 0;
  private centerX: number = 0;
  private centerY: number = 0;
  private ledRadius: number = 4;

  constructor(container: HTMLElement) {
    this.canvas = document.createElement('canvas');
    this.canvas.className = 'led-ring-canvas';
    container.appendChild(this.canvas);
    this.ctx = this.canvas.getContext('2d')!;
  }

  resize(width: number, height: number): void {
    const dpr = window.devicePixelRatio || 1;
    this.canvas.width = width * dpr;
    this.canvas.height = height * dpr;
    this.canvas.style.width = `${width}px`;
    this.canvas.style.height = `${height}px`;
    this.ctx.setTransform(dpr, 0, 0, dpr, 0, 0);

    this.centerX = width / 2;
    this.centerY = height / 2;
    this.ringRadius = Math.min(width, height) / 2 - RING_PADDING;
    this.ledRadius = Math.max(2, this.ringRadius * 0.03);
  }

  render(leds: RGB[], label: string, active: boolean): void {
    const { ctx, centerX, centerY, ringRadius, ledRadius } = this;
    const w = this.canvas.width / (window.devicePixelRatio || 1);
    const h = this.canvas.height / (window.devicePixelRatio || 1);

    ctx.clearRect(0, 0, w, h);

    ctx.beginPath();
    ctx.arc(centerX, centerY, ringRadius + ledRadius + 6, 0, Math.PI * 2);
    ctx.strokeStyle = active ? 'rgba(255,255,255,0.15)' : 'rgba(255,255,255,0.05)';
    ctx.lineWidth = 1.5;
    ctx.stroke();

    for (let i = 0; i < leds.length; i++) {
      const angle = (i / leds.length) * Math.PI * 2 - Math.PI / 2;
      const x = centerX + Math.cos(angle) * ringRadius;
      const y = centerY + Math.sin(angle) * ringRadius;

      const led = leds[i];
      const r = Math.round(Math.max(0, Math.min(255, led.r)));
      const g = Math.round(Math.max(0, Math.min(255, led.g)));
      const b = Math.round(Math.max(0, Math.min(255, led.b)));

      const brightness = (r + g + b) / 765;

      if (brightness > 0.05) {
        const glowSize = ledRadius + 4 + brightness * 8;
        const gradient = ctx.createRadialGradient(x, y, 0, x, y, glowSize);
        gradient.addColorStop(0, `rgba(${r},${g},${b},${0.4 * brightness})`);
        gradient.addColorStop(1, `rgba(${r},${g},${b},0)`);
        ctx.beginPath();
        ctx.arc(x, y, glowSize, 0, Math.PI * 2);
        ctx.fillStyle = gradient;
        ctx.fill();
      }

      ctx.beginPath();
      ctx.arc(x, y, ledRadius, 0, Math.PI * 2);
      ctx.fillStyle = `rgb(${r},${g},${b})`;
      ctx.fill();
    }

    ctx.fillStyle = active ? '#fff' : 'rgba(255,255,255,0.4)';
    ctx.font = 'bold 14px system-ui, sans-serif';
    ctx.textAlign = 'center';
    ctx.fillText(label, centerX, centerY);
  }
}
