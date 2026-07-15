import './style.css';
import type { NodeId, NodeRuntime, SystemConfig, SensorEvent, NodeOffsets, ActiveMode } from './engine/types.ts';
import { ledsForDiameter, DEFAULT_NODE_CONFIG, DEFAULT_SYSTEM_CONFIG, DEFAULT_MODE_DEFAULTS, DEFAULT_NODE_OFFSETS, CROSS_NODE_RIPPLE_GAIN } from './engine/types.ts';
import type { ModeDefaultsMap } from './engine/types.ts';
import { applyImpact } from './engine/momentum.ts';
import { updateNodeState } from './engine/state.ts';
import { renderNode } from './engine/modes/index.ts';
import { LedRingRenderer } from './viz/led-ring.ts';
import { AdminPanel } from './admin/panel.ts';
import { DiagnosticsPanel } from './admin/diagnostics.ts';
import { MockSensor } from './sim/mock-sensor.ts';
import { WebSocketTransport } from './transport/websocket.ts';

const isEmbedded = !import.meta.env.DEV;
// 3 trampolines in the mesh install; the sim also runs 3 virtual nodes.
const nodeCount = 3;

function createNode(id: NodeId): NodeRuntime {
  const modeColors = DEFAULT_MODE_DEFAULTS[DEFAULT_NODE_CONFIG.activeMode];
  const config = {
    ...DEFAULT_NODE_CONFIG,
    primaryColor: { ...modeColors.primaryColor },
    secondaryColor: { ...modeColors.secondaryColor },
  };
  const ledCount = ledsForDiameter(config.trampolineDiameter);
  return {
    id,
    config,
    state: 'idle',
    momentum: 0,
    lastImpactTime: 0,
    lastImpactIntensity: 0,
    leds: Array.from({ length: ledCount }, () => ({ r: 0, g: 0, b: 0 })),
  };
}

const nodes: NodeRuntime[] = [];
for (let i = 0; i < nodeCount; i++) {
  nodes.push(createNode(i as NodeId));
}
const systemConfig: SystemConfig = {
  ...DEFAULT_SYSTEM_CONFIG,
  idleColors: { ...DEFAULT_SYSTEM_CONFIG.idleColors },
};

// Mode defaults + per-node offsets (simulation-only)
function cloneModeDefaults(d: typeof DEFAULT_MODE_DEFAULTS[ActiveMode]) {
  return { ...d, primaryColor: { ...d.primaryColor }, secondaryColor: { ...d.secondaryColor } };
}

const modeDefaults: ModeDefaultsMap = {
  'spin': cloneModeDefaults(DEFAULT_MODE_DEFAULTS['spin']),
  'strobe': cloneModeDefaults(DEFAULT_MODE_DEFAULTS['strobe']),
  'rainbow-ripple': cloneModeDefaults(DEFAULT_MODE_DEFAULTS['rainbow-ripple']),
  'lightning': cloneModeDefaults(DEFAULT_MODE_DEFAULTS['lightning']),
};

// Auto-cycle (dev sim only): advance the active mode every 3 rests. On hardware
// the hub drives this and the embedded UI just reflects systemConfig.cycleMode.
const CYCLE_ORDER: ActiveMode[] = ['spin', 'strobe', 'rainbow-ripple', 'lightning'];
let cycleRestCount = 0;
let prevAnyActive = false;

const nodeOffsets: Record<NodeId, NodeOffsets> = {
  0: { ...DEFAULT_NODE_OFFSETS },
  1: { ...DEFAULT_NODE_OFFSETS },
  2: { ...DEFAULT_NODE_OFFSETS },
};

let wsTransport: WebSocketTransport | null = null;

/** Recompute a node's effective config from mode defaults + offsets */
function recomputeNodeConfig(nodeId: NodeId): void {
  const node = nodes[nodeId];
  if (!node) return;
  const defaults = modeDefaults[node.config.activeMode];
  const offsets = nodeOffsets[nodeId];
  // Fade/linger follows the assigned mode. Sensitivity/debounce are
  // independent per-node values (set in Tune) and left untouched here.
  node.config.decayMs = defaults.decayMs;
  if (!offsets.useCustomColors) {
    node.config.primaryColor = { ...defaults.primaryColor };
    node.config.secondaryColor = { ...defaults.secondaryColor };
    adminPanel?.updateNodeColors(nodeId, defaults.primaryColor, defaults.secondaryColor);
  }
  wsTransport?.sendNodeConfig(nodeId, node.config);
}

(window as any).__sonic = { nodes, systemConfig };

const app = document.getElementById('app')!;

const vizArea = document.createElement('div');
vizArea.className = 'viz-area';
app.appendChild(vizArea);

const renderers: LedRingRenderer[] = [];
const slots: HTMLElement[] = [];

for (let i = 0; i < nodeCount; i++) {
  const slot = document.createElement('div');
  slot.className = 'viz-slot';
  slot.setAttribute('data-node', String(i));
  vizArea.appendChild(slot);
  slots.push(slot);

  const renderer = new LedRingRenderer(slot);
  renderers.push(renderer);
}

function handleSensorEvent(event: SensorEvent): void {
  if (event.phase === 'launch') return;
  const node = nodes[event.nodeId];
  if (!node) return;
  if (event.intensity < node.config.sensitivityThreshold) return;
  applyImpactWithRipple(node, event.intensity, event.timestamp);
}

/** Apply an impact to a node, plus a scaled cross-node ripple to the others. */
function applyImpactWithRipple(node: NodeRuntime, intensity: number, now: number): void {
  applyImpact(node, intensity, now, systemConfig.momentumGain);
  if (!systemConfig.crossNodeEnabled) return;
  for (const other of nodes) {
    if (other.id === node.id) continue;
    applyImpact(other, intensity * CROSS_NODE_RIPPLE_GAIN, now, systemConfig.momentumGain);
  }
}

let adminPanel: AdminPanel | null = null;
adminPanel = new AdminPanel(
  app,
  vizArea,
  slots,
  nodes,
  systemConfig,
  modeDefaults,
  nodeOffsets,
  // onNodeChange
  (nodeId, partial) => {
    Object.assign(nodes[nodeId].config, partial);
    if (partial.trampolineDiameter !== undefined) {
      const newCount = ledsForDiameter(partial.trampolineDiameter);
      const node = nodes[nodeId];
      if (newCount !== node.leds.length) {
        node.leds = Array.from({ length: newCount }, () => ({ r: 0, g: 0, b: 0 }));
      }
    }
    if (partial.activeMode !== undefined) {
      recomputeNodeConfig(nodeId);
    }
    wsTransport?.sendNodeConfig(nodeId, partial);
  },
  // onSystemChange
  (partial) => {
    Object.assign(systemConfig, partial);
    wsTransport?.sendSystemConfig(partial);
  },
  // onModeDefaultsChange — propagate colors to non-custom nodes
  (mode, partial) => {
    Object.assign(modeDefaults[mode], partial);
    for (const node of nodes) {
      if (node.config.activeMode === mode) {
        recomputeNodeConfig(node.id);
      }
    }
  },
  // onNodeOffsetChange
  (nodeId, partial) => {
    Object.assign(nodeOffsets[nodeId], partial);
    recomputeNodeConfig(nodeId);
  },
  // onResizeNeeded (tab switch)
  () => sizeRings(),
);

const diagnostics = new DiagnosticsPanel(adminPanel!.diagnosticsEl, nodeCount);
(window as any).__sonic.adminPanel = adminPanel;

// In embedded mode, connect to ESP32 via WebSocket.
// In simulation mode, use keyboard-driven mock sensor.
if (isEmbedded) {
  wsTransport = new WebSocketTransport(`ws://${window.location.host}/ws`);
  const lastImpactSeen: Record<number, number> = {};
  wsTransport.onState = (state) => {
    // Live ticks carry only the fields that change; config + system arrive on
    // the periodic full 'state' message, so both are optional here.
    if (state.system) Object.assign(systemConfig, state.system);
    // Mirror every mesh node's config + live state onto the local rings.
    for (const ns of state.nodes) {
      const node = nodes[ns.id];
      if (!node) continue;
      if (ns.config) Object.assign(node.config, ns.config);
      node.state = ns.state as NodeRuntime['state'];
      node.momentum = ns.momentum;
      // A change in the device's impact timestamp = a fresh hit: flash the
      // diagnostics bar (in our timebase) and log the event.
      const prev = lastImpactSeen[ns.id];
      if (prev !== undefined && ns.lastImpactMs !== prev) {
        node.lastImpactTime = performance.now();
        node.lastImpactIntensity = ns.lastIntensity;
        diagnostics.logEvent(ns.id as NodeId, ns.lastIntensity);
      }
      lastImpactSeen[ns.id] = ns.lastImpactMs;
      const led = ledsForDiameter(node.config.trampolineDiameter);
      if (led !== node.leds.length) {
        node.leds = Array.from({ length: led }, () => ({ r: 0, g: 0, b: 0 }));
      }
    }
    // Tune pane: which nodes are present and which is the head (hub).
    const onlineIds = new Set(state.nodes.map(n => n.id));
    const hub = state.nodes.find(n => n.isHub);
    adminPanel?.updateMeshStatus(onlineIds, hub ? hub.id : null);
  };
  wsTransport.connect();
} else {
  const mockSensor = new MockSensor((event) => {
    handleSensorEvent(event);
    diagnostics.logEvent(event.nodeId, event.intensity);
  });
  mockSensor.adminPanel = adminPanel;
}

// Click/tap a node ring to trigger a jump. Design/Setup pulse the on-screen
// simulator; Tune triggers the real trampoline (the device) when connected.
document.addEventListener('click', (e) => {
  const target = e.target as HTMLElement;
  const slot = target.closest('.viz-slot');
  if (!slot) return;
  const intensity = e.shiftKey ? 1.0 : 0.5 + Math.random() * 0.3;
  const dataNode = slot.getAttribute('data-node');

  if (dataNode === null) {
    // Design → Mode preview ring (no node id).
    if (adminPanel?.isPreviewActive) adminPanel.triggerPreviewImpact(intensity);
    return;
  }

  const nodeId = parseInt(dataNode, 10) as NodeId;
  if (wsTransport) {
    // Embedded: everything's real — clicking any node triggers that trampoline.
    wsTransport.sendTrigger(nodeId, intensity);
  } else {
    handleSensorEvent({ nodeId, intensity, timestamp: performance.now(), phase: 'land' });
    diagnostics.logEvent(nodeId, intensity);
  }
});

function sizeRings(): void {
  const style = getComputedStyle(vizArea);
  const padX = parseFloat(style.paddingLeft) + parseFloat(style.paddingRight);
  const padY = parseFloat(style.paddingTop) + parseFloat(style.paddingBottom);
  const w = vizArea.clientWidth - padX;
  const h = vizArea.clientHeight - padY;
  const gap = 12;

  if (adminPanel?.isPreviewActive) {
    const size = Math.floor(Math.max(80, Math.min(w, h) * 0.75));
    adminPanel.resizePreview(size);
  } else {
    let cols: number, rows: number;
    if (w < 250) {
      cols = 1; rows = nodeCount;
    } else if (w / h < 1.8) {
      cols = 2; rows = 2;
    } else {
      cols = 3; rows = 1;
    }

    const maxW = (w - gap * (cols - 1)) / cols;
    const maxH = (h - gap * (rows - 1)) / rows;
    const size = Math.floor(Math.max(80, Math.min(maxW, maxH)));

    for (let i = 0; i < nodeCount; i++) {
      slots[i].style.width = `${size}px`;
      slots[i].style.height = `${size}px`;
      renderers[i].resize(size, size);
    }
  }
}

window.addEventListener('resize', sizeRings);
requestAnimationFrame(sizeRings);

let lastTime = performance.now();

// Auto-fire driver: on the Design (System) and Setup tabs, periodically pulse
// one node at a time so its cross-node ripple to the others is clearly visible.
let demoNextFire = 0;

function tick(): void {
  const now = performance.now();
  const dt = now - lastTime;
  lastTime = now;

  // Local simulation (demo auto-fire) only in dev mode. Embedded mirrors the
  // real device state from the mesh over WebSocket.
  const demoActive = !isEmbedded && !!adminPanel?.shouldDemoNodes;
  if (demoActive && now >= demoNextFire) {
    // Jump one random node; its ripple echoes to the others simultaneously.
    const node = nodes[Math.floor(Math.random() * nodes.length)];
    applyImpactWithRipple(node, 0.55 + Math.random() * 0.35, now);
    demoNextFire = now + 2000 + Math.random() * 1000;
  }

  const activeCount = nodes.filter(n => n.state !== 'idle').length;
  const idleNodeIds = nodes.filter(n => n.state === 'idle').map(n => n.id);

  // Auto-cycle modes (dev): every 3 times the installation goes quiet, advance.
  if (!isEmbedded && systemConfig.cycleModesEnabled) {
    const anyActive = activeCount > 0;
    if (prevAnyActive && !anyActive && ++cycleRestCount % 3 === 0) {
      const i = CYCLE_ORDER.indexOf(systemConfig.cycleMode);
      systemConfig.cycleMode = CYCLE_ORDER[(i + 1) % CYCLE_ORDER.length];
    }
    prevAnyActive = anyActive;
  }

  // While editing an idle profile in Design → System, preview that profile on
  // the rings without changing which profile is actually active.
  const displaySystem = adminPanel?.isEditingIdle
    ? { ...systemConfig, idleProfile: adminPanel.editIdleProfile }
    : systemConfig;

  for (const node of nodes) {
    // Dev re-simulates locally; embedded drives momentum/state from the device.
    if (!isEmbedded) updateNodeState(node, systemConfig, now, dt);
    renderNode({ node, system: displaySystem, now, activeCount, idleNodeIds });
  }

  for (let i = 0; i < nodeCount; i++) {
    renderers[i].render(
      nodes[i].leds,
      `Node ${i + 1}`,
      nodes[i].state !== 'idle',
    );
  }

  adminPanel!.updateStatus(nodes);
  diagnostics.update(nodes);
  requestAnimationFrame(tick);
}

requestAnimationFrame(tick);
