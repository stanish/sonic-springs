import type { NodeRuntime, NodeId } from '../engine/types.ts';
import { NODE_COLORS } from '../engine/types.ts';

export class DiagnosticsPanel {
  private el: HTMLElement;
  private bars: HTMLElement[] = [];
  private intensityLabels: HTMLElement[] = [];
  private stateLabels: HTMLElement[] = [];
  private momentumBars: HTMLElement[] = [];
  private eventLog: HTMLElement;
  private maxEvents = 20;
  private nodeCount: number;

  constructor(container: HTMLElement, nodeCount = 3) {
    this.nodeCount = nodeCount;
    this.el = document.createElement('div');
    this.el.className = 'diagnostics-section';

    const header = document.createElement('h3');
    header.className = 'section-header';
    header.textContent = 'Diagnostics';
    header.style.cursor = 'pointer';
    this.el.appendChild(header);

    const content = document.createElement('div');
    content.className = 'diag-content';

    for (let i = 0; i < nodeCount; i++) {
      const row = document.createElement('div');
      row.className = 'diag-node-row';

      const color = NODE_COLORS[i];
      const label = document.createElement('span');
      label.className = 'diag-label';
      label.innerHTML = `<span class="node-dot" style="background:rgb(${color.r},${color.g},${color.b})"></span> N${i + 1}`;

      const barWrap = document.createElement('div');
      barWrap.className = 'diag-bar-wrap';

      const bar = document.createElement('div');
      bar.className = 'diag-bar';
      bar.style.background = `rgb(${color.r},${color.g},${color.b})`;
      this.bars.push(bar);
      barWrap.appendChild(bar);

      const momentumWrap = document.createElement('div');
      momentumWrap.className = 'diag-bar-wrap momentum';

      const momentumBar = document.createElement('div');
      momentumBar.className = 'diag-bar momentum-bar';
      this.momentumBars.push(momentumBar);
      momentumWrap.appendChild(momentumBar);

      const info = document.createElement('div');
      info.className = 'diag-info';

      const stateLabel = document.createElement('span');
      stateLabel.className = 'diag-state';
      this.stateLabels.push(stateLabel);

      const intensityLabel = document.createElement('span');
      intensityLabel.className = 'diag-intensity';
      this.intensityLabels.push(intensityLabel);

      info.appendChild(stateLabel);
      info.appendChild(intensityLabel);

      row.appendChild(label);
      row.appendChild(barWrap);
      row.appendChild(momentumWrap);
      row.appendChild(info);
      content.appendChild(row);
    }

    const logHeader = document.createElement('div');
    logHeader.className = 'diag-log-header';
    logHeader.textContent = 'Event Log';
    content.appendChild(logHeader);

    this.eventLog = document.createElement('div');
    this.eventLog.className = 'diag-log';
    content.appendChild(this.eventLog);

    this.el.appendChild(content);
    container.appendChild(this.el);
  }

  update(nodes: NodeRuntime[]): void {
    for (let i = 0; i < this.nodeCount; i++) {
      const node = nodes[i];
      const timeSince = performance.now() - node.lastImpactTime;
      const recentHit = timeSince < 300;

      this.bars[i].style.width = `${recentHit ? node.lastImpactIntensity * 100 : 0}%`;
      this.bars[i].style.opacity = recentHit ? '1' : '0.3';
      this.momentumBars[i].style.width = `${node.momentum * 100}%`;
      this.stateLabels[i].textContent = node.state;
      this.stateLabels[i].className = `diag-state state-${node.state}`;
      this.intensityLabels[i].textContent = node.lastImpactIntensity > 0
        ? `${Math.round(node.lastImpactIntensity * 100)}%`
        : '—';
    }
  }

  logEvent(nodeId: NodeId, intensity: number): void {
    const time = new Date().toLocaleTimeString('en-US', { hour12: false, hour: '2-digit', minute: '2-digit', second: '2-digit' });
    const entry = document.createElement('div');
    entry.className = 'diag-log-entry';
    const color = NODE_COLORS[nodeId];
    entry.innerHTML = `<span class="log-time">${time}</span> <span class="node-dot" style="background:rgb(${color.r},${color.g},${color.b})"></span> N${nodeId + 1} impact <span class="log-intensity">${Math.round(intensity * 100)}%</span>`;

    this.eventLog.prepend(entry);
    while (this.eventLog.children.length > this.maxEvents) {
      this.eventLog.lastChild?.remove();
    }
  }
}
