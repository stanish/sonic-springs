import type { NodeConfig, NodeRuntime, SystemConfig, ActiveMode, IdleProfile, RGB, NodeId, ModeDefaults, ModeDefaultsMap, NodeOffsets } from '../engine/types.ts';
import { NODE_COLORS, ledsForDiameter, FIELD_RANGES, LEDS_PER_NODE, DEFAULT_NODE_CONFIG,
         sensitivityToPercent, percentToSensitivity } from '../engine/types.ts';
import { LedRingRenderer } from '../viz/led-ring.ts';
import { renderNode } from '../engine/modes/index.ts';
import { applyImpact } from '../engine/momentum.ts';
import { updateNodeState } from '../engine/state.ts';

type ConfigChangeCallback = (nodeId: NodeId, config: Partial<NodeConfig>) => void;
type SystemChangeCallback = (config: Partial<SystemConfig>) => void;
type ModeDefaultsChangeCallback = (mode: ActiveMode, defaults: Partial<ModeDefaults>) => void;
type NodeOffsetChangeCallback = (nodeId: NodeId, offsets: Partial<NodeOffsets>) => void;

const ACTIVE_MODES: { value: ActiveMode; label: string }[] = [
  { value: 'spin', label: 'Spin' },
  { value: 'strobe', label: 'Strobe Burst' },
  { value: 'rainbow-ripple', label: 'Rainbow Ripple' },
  { value: 'lightning', label: 'Lightning' },
];

const IDLE_PROFILES: { value: IdleProfile; label: string }[] = [
  { value: 'off', label: 'Off' },
  { value: 'breathe', label: 'Slow Breathe' },
  { value: 'glow', label: 'Constant Glow' },
  { value: 'orbit', label: 'Orbit' },
  { value: 'travel', label: 'Travel' },
];

// Profiles you can edit a color for (everything except 'off').
const EDITABLE_IDLE_PROFILES = IDLE_PROFILES.filter(p => p.value !== 'off');

// ---- Utility ----

function rgbToHex(c: RGB): string {
  return '#' + [c.r, c.g, c.b].map(v => Math.round(v).toString(16).padStart(2, '0')).join('');
}

function hexToRgb(hex: string): RGB {
  const m = hex.match(/^#?([0-9a-f]{2})([0-9a-f]{2})([0-9a-f]{2})$/i);
  if (!m) return { r: 0, g: 0, b: 0 };
  return { r: parseInt(m[1], 16), g: parseInt(m[2], 16), b: parseInt(m[3], 16) };
}

// ---- Reusable controls ----

interface SliderRef {
  el: HTMLElement;
  setValue: (v: number) => void;
}

function createSlider(label: string, min: number, max: number, step: number, value: number, unit: string, onChange: (v: number) => void, format?: (v: number) => string): SliderRef {
  const fmt = format ?? ((v: number) => `${v}${unit}`);
  const row = document.createElement('div');
  row.className = 'control-row';

  const lbl = document.createElement('label');
  lbl.className = 'control-label';
  lbl.textContent = label;

  const wrap = document.createElement('div');
  wrap.className = 'slider-wrap';

  const input = document.createElement('input');
  input.type = 'range';
  input.min = String(min);
  input.max = String(max);
  input.step = String(step);
  input.value = String(value);
  input.className = 'slider';

  const display = document.createElement('span');
  display.className = 'slider-value';
  display.textContent = fmt(value);

  input.addEventListener('input', () => {
    const v = parseFloat(input.value);
    display.textContent = fmt(v);
    onChange(v);
  });

  wrap.appendChild(input);
  wrap.appendChild(display);
  row.appendChild(lbl);
  row.appendChild(wrap);

  return {
    el: row,
    setValue(v: number) {
      input.value = String(v);
      display.textContent = fmt(v);
    },
  };
}

function createSelect<T extends string>(label: string, options: { value: T; label: string }[], value: T, onChange: (v: T) => void): HTMLElement {
  const row = document.createElement('div');
  row.className = 'control-row';

  const lbl = document.createElement('label');
  lbl.className = 'control-label';
  lbl.textContent = label;

  const select = document.createElement('select');
  select.className = 'select';
  for (const opt of options) {
    const el = document.createElement('option');
    el.value = opt.value;
    el.textContent = opt.label;
    el.selected = opt.value === value;
    select.appendChild(el);
  }

  select.addEventListener('change', () => onChange(select.value as T));

  row.appendChild(lbl);
  row.appendChild(select);
  return row;
}

interface ColorInputRef {
  el: HTMLElement;
  setValue: (c: RGB) => void;
}

function createColorInput(label: string, value: RGB, onChange: (c: RGB) => void): ColorInputRef {
  const row = document.createElement('div');
  row.className = 'control-row';

  const lbl = document.createElement('label');
  lbl.className = 'control-label';
  lbl.textContent = label;

  const input = document.createElement('input');
  input.type = 'color';
  input.value = rgbToHex(value);
  input.className = 'color-input';
  input.addEventListener('input', () => onChange(hexToRgb(input.value)));

  row.appendChild(lbl);
  row.appendChild(input);

  return {
    el: row,
    setValue(c: RGB) { input.value = rgbToHex(c); },
  };
}

function createToggle(label: string, value: boolean, onChange: (v: boolean) => void): HTMLElement {
  const row = document.createElement('div');
  row.className = 'control-row';

  const lbl = document.createElement('label');
  lbl.className = 'control-label';
  lbl.textContent = label;

  const toggle = document.createElement('label');
  toggle.className = 'toggle';

  const input = document.createElement('input');
  input.type = 'checkbox';
  input.checked = value;
  input.addEventListener('change', () => onChange(input.checked));

  const slider = document.createElement('span');
  slider.className = 'toggle-slider';

  toggle.appendChild(input);
  toggle.appendChild(slider);
  row.appendChild(lbl);
  row.appendChild(toggle);
  return row;
}

// ---- Stepper control (for per-node offsets) ----

interface StepperRef {
  el: HTMLElement;
  setValue: (v: number) => void;
}

/** A plain numeric +/- stepper showing the current value (no offset framing). */
function createStepper(
  label: string,
  min: number, max: number, step: number,
  value: number,
  unit: string, decimals: number,
  onChange: (v: number) => void,
): StepperRef {
  const row = document.createElement('div');
  row.className = 'control-row';

  const lbl = document.createElement('label');
  lbl.className = 'control-label';
  lbl.textContent = label;

  const wrap = document.createElement('div');
  wrap.className = 'stepper-wrap';

  const minusBtn = document.createElement('button');
  minusBtn.className = 'stepper-btn';
  minusBtn.textContent = '−';

  const display = document.createElement('span');
  display.className = 'stepper-display';

  const plusBtn = document.createElement('button');
  plusBtn.className = 'stepper-btn';
  plusBtn.textContent = '+';

  let cur = value;

  function render() {
    display.textContent = `${cur.toFixed(decimals)}${unit}`;
  }

  render();

  minusBtn.addEventListener('click', () => {
    const next = Math.round((cur - step) * 1000) / 1000;
    if (next >= min) { cur = next; render(); onChange(cur); }
  });

  plusBtn.addEventListener('click', () => {
    const next = Math.round((cur + step) * 1000) / 1000;
    if (next <= max) { cur = next; render(); onChange(cur); }
  });

  wrap.appendChild(minusBtn);
  wrap.appendChild(display);
  wrap.appendChild(plusBtn);
  row.appendChild(lbl);
  row.appendChild(wrap);

  return {
    el: row,
    setValue(v: number) {
      cur = v;
      render();
    },
  };
}

// ---- Admin Panel ----

type TabName = 'design' | 'setup' | 'tune';

export class AdminPanel {
  el: HTMLElement;
  collapsed = false;

  // Tab state
  activeTab: TabName = 'design';
  designSubView: 'mode' | 'system' = 'mode';

  // Expose for diagnostics panel placement
  systemSubViewEl: HTMLElement = null!;
  diagnosticsEl: HTMLElement = null!;

  // Preview state (Design → Mode)
  previewNode: NodeRuntime;
  previewRenderer!: LedRingRenderer;
  previewSlot!: HTMLElement;
  previewMode: ActiveMode = 'spin';
  previewStatusEl!: HTMLElement;
  previewLastImpact = 0;
  previewImpactCount = 0;
  previewLastFrame = 0;

  // References
  system: SystemConfig;
  modeDefaults: ModeDefaultsMap;
  nodeSlots: HTMLElement[];
  onModeDefaultsChange: ModeDefaultsChangeCallback;
  onSystemChange: SystemChangeCallback;

  momentumSlider!: SliderRef;
  setupBrightnessSlider!: SliderRef;

  // Live node references + Tune steppers, so Tune reflects the device's real
  // saved values (synced on tab switch), not the build-time defaults.
  nodes!: NodeRuntime[];
  nodeTuneSteppers = new Map<NodeId, { sensitivity: StepperRef; debounce: StepperRef }>();
  nodeTuneCards = new Map<NodeId, { card: HTMLElement; badge: HTMLElement }>();

  // Design → Mode color pickers (updated when mode changes)
  designPrimaryColor!: ColorInputRef;
  designSecondaryColor!: ColorInputRef;
  designSlidersContainer!: HTMLElement;

  // Setup → per-node color refs (updated when mode colors propagate)
  setupNodeColors = new Map<NodeId, { primary: ColorInputRef; secondary: ColorInputRef; container: HTMLElement }>();

  // Design → System: which idle profile is being edited (does NOT change the
  // active profile — that lives in Setup as system.idleProfile).
  editIdleProfile: IdleProfile = 'breathe';

  get isPreviewActive(): boolean {
    return this.activeTab === 'design' && this.designSubView === 'mode';
  }

  // True while the Design → System view is open — used to preview the idle
  // profile being edited instead of the active one.
  get isEditingIdle(): boolean {
    return this.activeTab === 'design' && this.designSubView === 'system';
  }

  // Design (System sub-view) and Setup auto-demo the node rings so you see the
  // expected behavior; Tune shows only real input (live, for field calibration).
  get shouldDemoNodes(): boolean {
    if (this.activeTab === 'setup') return true;
    return this.activeTab === 'design' && this.designSubView === 'system';
  }

  constructor(
    container: HTMLElement,
    vizArea: HTMLElement,
    nodeSlots: HTMLElement[],
    nodes: NodeRuntime[],
    system: SystemConfig,
    modeDefaults: ModeDefaultsMap,
    nodeOffsets: Record<NodeId, NodeOffsets>,
    onNodeChange: ConfigChangeCallback,
    onSystemChange: SystemChangeCallback,
    onModeDefaultsChange: ModeDefaultsChangeCallback,
    onNodeOffsetChange: NodeOffsetChangeCallback,
    onResizeNeeded: () => void,
  ) {
    this.system = system;
    this.nodes = nodes;
    this.modeDefaults = modeDefaults;
    this.onModeDefaultsChange = onModeDefaultsChange;
    this.onSystemChange = onSystemChange;
    this.nodeSlots = nodeSlots;
    this.el = document.createElement('div');
    this.el.className = 'admin-panel';

    // ---- Header ----
    const header = document.createElement('div');
    header.className = 'admin-header';
    header.innerHTML = '<h2>Sonic Springs</h2>';

    const toggleBtn = document.createElement('button');
    toggleBtn.className = 'admin-toggle';
    toggleBtn.textContent = '◀';
    toggleBtn.addEventListener('click', () => {
      this.collapsed = !this.collapsed;
      this.el.classList.toggle('collapsed', this.collapsed);
      toggleBtn.textContent = this.collapsed ? '▶' : '◀';
      onResizeNeeded();
    });
    header.appendChild(toggleBtn);
    this.el.appendChild(header);

    // ---- Content ----
    const content = document.createElement('div');
    content.className = 'admin-content';

    // ---- Tab bar (Design / Setup / Tune) ----
    const tabBar = document.createElement('div');
    tabBar.className = 'tab-bar';

    const tabBtns: Record<TabName, HTMLButtonElement> = {} as any;
    const tabPanes: Record<TabName, HTMLElement> = {} as any;

    for (const name of ['design', 'setup', 'tune'] as TabName[]) {
      const btn = document.createElement('button');
      btn.className = 'tab-btn' + (name === 'design' ? ' active' : '');
      btn.textContent = name.charAt(0).toUpperCase() + name.slice(1);
      tabBar.appendChild(btn);
      tabBtns[name] = btn;

      const pane = document.createElement('div');
      pane.className = 'tab-pane' + (name === 'design' ? ' active' : '');
      tabPanes[name] = pane;
    }

    const switchTab = (name: TabName) => {
      this.activeTab = name;
      for (const t of ['design', 'setup', 'tune'] as TabName[]) {
        tabBtns[t].classList.toggle('active', t === name);
        tabPanes[t].classList.toggle('active', t === name);
      }
      this.updateVizVisibility();
      this.syncControls();
      onResizeNeeded();
    };

    tabBtns.design.addEventListener('click', () => switchTab('design'));
    tabBtns.setup.addEventListener('click', () => switchTab('setup'));
    tabBtns.tune.addEventListener('click', () => switchTab('tune'));

    content.appendChild(tabBar);

    // ================================================================
    // DESIGN TAB
    // ================================================================
    const designPane = tabPanes.design;

    // Mode / System segmented control
    const segmentControl = document.createElement('div');
    segmentControl.className = 'segment-control';
    const modeSegBtn = document.createElement('button');
    modeSegBtn.className = 'segment-btn active';
    modeSegBtn.textContent = 'Mode';
    const systemSegBtn = document.createElement('button');
    systemSegBtn.className = 'segment-btn';
    systemSegBtn.textContent = 'System';
    segmentControl.appendChild(modeSegBtn);
    segmentControl.appendChild(systemSegBtn);
    designPane.appendChild(segmentControl);

    // Sub-view containers
    const modeSubView = document.createElement('div');
    const systemSubView = document.createElement('div');
    systemSubView.style.display = 'none';
    this.systemSubViewEl = systemSubView;

    modeSegBtn.addEventListener('click', () => {
      this.designSubView = 'mode';
      modeSegBtn.classList.add('active');
      systemSegBtn.classList.remove('active');
      modeSubView.style.display = '';
      systemSubView.style.display = 'none';
      this.updateVizVisibility();
      onResizeNeeded();
    });
    systemSegBtn.addEventListener('click', () => {
      this.designSubView = 'system';
      systemSegBtn.classList.add('active');
      modeSegBtn.classList.remove('active');
      systemSubView.style.display = '';
      modeSubView.style.display = 'none';
      this.updateVizVisibility();
      onResizeNeeded();
    });

    // ---- Design → Mode sub-view ----
    // Mode selector
    modeSubView.appendChild(createSelect('Mode', ACTIVE_MODES, this.previewMode, v => {
      this.previewMode = v;
      this.previewNode.config.activeMode = v;
      const d = this.modeDefaults[v];
      this.previewNode.config.decayMs = d.decayMs;
      this.previewNode.config.primaryColor = { ...d.primaryColor };
      this.previewNode.config.secondaryColor = { ...d.secondaryColor };
      this.rebuildDesignSliders();
      this.designPrimaryColor.setValue(d.primaryColor);
      this.designSecondaryColor.setValue(d.secondaryColor);
    }));

    // Preview status line
    this.previewStatusEl = document.createElement('div');
    this.previewStatusEl.className = 'node-status';
    this.previewStatusEl.textContent = 'Idle — momentum: 0%';
    modeSubView.appendChild(this.previewStatusEl);

    // Sliders container (rebuilt on mode change)
    this.designSlidersContainer = document.createElement('div');
    this.designSlidersContainer.className = 'mode-defaults-section';
    modeSubView.appendChild(this.designSlidersContainer);

    // Mode colors
    const initDefaults = modeDefaults[this.previewMode];
    this.designPrimaryColor = createColorInput('Primary Color', initDefaults.primaryColor, v => {
      this.previewNode.config.primaryColor = { ...v };
      this.onModeDefaultsChange(this.previewMode, { primaryColor: v });
    });
    modeSubView.appendChild(this.designPrimaryColor.el);

    this.designSecondaryColor = createColorInput('Secondary Color', initDefaults.secondaryColor, v => {
      this.previewNode.config.secondaryColor = { ...v };
      this.onModeDefaultsChange(this.previewMode, { secondaryColor: v });
    });
    modeSubView.appendChild(this.designSecondaryColor.el);

    designPane.appendChild(modeSubView);

    // ---- Design → System sub-view ----
    // Edit a profile's color here; this previews it but does NOT change which
    // profile is active (that's selected in Setup).
    this.editIdleProfile = system.idleProfile !== 'off' ? system.idleProfile : 'breathe';
    const idleColorRef = createColorInput('Idle Color', system.idleColors[this.editIdleProfile], v => {
      onSystemChange({ idleColors: { ...this.system.idleColors, [this.editIdleProfile]: v } });
    });
    systemSubView.appendChild(createSelect('Edit Profile', EDITABLE_IDLE_PROFILES, this.editIdleProfile, v => {
      this.editIdleProfile = v;
      idleColorRef.setValue(this.system.idleColors[v]);
    }));
    systemSubView.appendChild(idleColorRef.el);

    // Help text
    const helpSection = document.createElement('div');
    helpSection.className = 'help-section';
    const keys = nodes.map((_, i) => `<kbd>${i + 1}</kbd>`).join(' ');
    helpSection.innerHTML = `<p class="help-text">Press ${keys} to simulate jumps. Hold <kbd>Shift</kbd> for heavy impact.</p>`;
    systemSubView.appendChild(helpSection);

    // (Diagnostics live in a persistent host below the tabs — see diagnosticsEl.)

    designPane.appendChild(systemSubView);

    // ================================================================
    // SETUP TAB
    // ================================================================
    const setupPane = tabPanes.setup;

    // System section — global settings, above the per-node cards.
    const setupSystemSection = document.createElement('div');
    setupSystemSection.className = 'system-section';
    const setupSysHeader = document.createElement('h3');
    setupSysHeader.textContent = 'System';
    setupSysHeader.className = 'section-header';
    setupSystemSection.appendChild(setupSysHeader);

    setupSystemSection.appendChild(createSelect('Idle Profile', IDLE_PROFILES, system.idleProfile, v => onSystemChange({ idleProfile: v })));
    setupSystemSection.appendChild(createSlider('Idle Timeout', 5, 120, 5, system.idleTimeoutMs / 1000, 's', v => onSystemChange({ idleTimeoutMs: v * 1000 })).el);
    setupSystemSection.appendChild(createToggle('Cross-Node Effects', system.crossNodeEnabled, v => onSystemChange({ crossNodeEnabled: v })));
    setupSystemSection.appendChild(createToggle('Cycle Modes', system.cycleModesEnabled, v => onSystemChange({ cycleModesEnabled: v })));

    this.setupBrightnessSlider = createSlider('Max Brightness', 0.1, 1.0, 0.05, system.maxBrightness, '', v => onSystemChange({ maxBrightness: v }), v => `${Math.round(v * 100)}%`);
    setupSystemSection.appendChild(this.setupBrightnessSlider.el);

    this.momentumSlider = createSlider('Momentum Gain', 0.05, 0.50, 0.05, system.momentumGain, '', v => onSystemChange({ momentumGain: v }));
    setupSystemSection.appendChild(this.momentumSlider.el);

    setupPane.appendChild(setupSystemSection);

    // Per-node cards
    for (const node of nodes) {
      const card = document.createElement('div');
      card.className = 'node-panel';

      const color = NODE_COLORS[node.id];
      const cardHeader = document.createElement('h3');
      cardHeader.className = 'node-header';
      cardHeader.innerHTML = `<span class="node-dot" style="background:rgb(${color.r},${color.g},${color.b})"></span> Node ${node.id + 1}`;
      card.appendChild(cardHeader);

      const statusEl = document.createElement('div');
      statusEl.className = 'node-status';
      statusEl.id = `node-status-${node.id}`;
      statusEl.textContent = 'Idle';
      card.appendChild(statusEl);

      // Mode assignment
      card.appendChild(createSelect('Active Mode', ACTIVE_MODES, node.config.activeMode, v => onNodeChange(node.id, { activeMode: v })));

      // Diameter (drives LED count)
      const diameterRow = createSlider('Diameter', 30, 55, 1, node.config.trampolineDiameter, '"', v => {
        onNodeChange(node.id, { trampolineDiameter: v });
        const info = diameterRow.el.querySelector('.led-count-info');
        if (info) info.textContent = `${ledsForDiameter(v)} LEDs`;
      });
      const ledInfo = document.createElement('span');
      ledInfo.className = 'led-count-info';
      ledInfo.textContent = `${ledsForDiameter(node.config.trampolineDiameter)} LEDs`;
      diameterRow.el.querySelector('.slider-wrap')!.appendChild(ledInfo);
      card.appendChild(diameterRow.el);

      // Custom Colors toggle + color pickers
      const colorContainer = document.createElement('div');
      colorContainer.style.display = nodeOffsets[node.id].useCustomColors ? '' : 'none';

      const primaryRef = createColorInput('Primary Color', node.config.primaryColor, v => onNodeChange(node.id, { primaryColor: v }));
      const secondaryRef = createColorInput('Secondary Color', node.config.secondaryColor, v => onNodeChange(node.id, { secondaryColor: v }));
      colorContainer.appendChild(primaryRef.el);
      colorContainer.appendChild(secondaryRef.el);

      card.appendChild(createToggle('Custom Colors', nodeOffsets[node.id].useCustomColors, v => {
        colorContainer.style.display = v ? '' : 'none';
        onNodeOffsetChange(node.id, { useCustomColors: v });
      }));
      card.appendChild(colorContainer);

      this.setupNodeColors.set(node.id, { primary: primaryRef, secondary: secondaryRef, container: colorContainer });

      setupPane.appendChild(card);
    }

    // ================================================================
    // TUNE TAB
    // ================================================================
    const tunePane = tabPanes.tune;

    for (const node of nodes) {
      const card = document.createElement('div');
      card.className = 'node-panel';

      const color = NODE_COLORS[node.id];
      const cardHeader = document.createElement('h3');
      cardHeader.className = 'node-header';
      cardHeader.innerHTML = `<span class="node-dot" style="background:rgb(${color.r},${color.g},${color.b})"></span> Node ${node.id + 1}`;
      const badge = document.createElement('span');
      badge.className = 'node-badge';
      cardHeader.appendChild(badge);
      card.appendChild(cardHeader);
      this.nodeTuneCards.set(node.id, { card, badge });

      // Per-node detection — plain values, all default the same; trim per node for hot/cold.
      const f = FIELD_RANGES;

      // Shown as a percentage — 100% is most sensitive. Converted to/from the
      // underlying threshold, which is what the firmware actually stores.
      const sensitivity = createStepper('Sensitivity', 0, 100, 5,
        sensitivityToPercent(node.config.sensitivityThreshold), '%', 0,
        v => onNodeChange(node.id, { sensitivityThreshold: percentToSensitivity(v) }));
      card.appendChild(sensitivity.el);

      const debounce = createStepper('Debounce', f.debounce.min, f.debounce.max, f.debounce.step,
        node.config.debounceMs, f.debounce.unit, f.debounce.decimals,
        v => onNodeChange(node.id, { debounceMs: v }));
      card.appendChild(debounce.el);

      this.nodeTuneSteppers.set(node.id, { sensitivity, debounce });

      tunePane.appendChild(card);
    }

    // ---- Assemble ----
    content.appendChild(tabPanes.design);
    content.appendChild(tabPanes.setup);
    content.appendChild(tabPanes.tune);

    this.el.appendChild(content);

    // Persistent diagnostics — a pinned footer below the scrolling tab content,
    // so it stays visible on every tab.
    this.diagnosticsEl = document.createElement('div');
    this.diagnosticsEl.className = 'diagnostics-host';
    this.el.appendChild(this.diagnosticsEl);

    container.appendChild(this.el);

    // ---- Preview ring (in viz area, hidden by default) ----
    this.previewSlot = document.createElement('div');
    this.previewSlot.className = 'viz-slot';
    this.previewSlot.style.display = 'none';
    vizArea.appendChild(this.previewSlot);

    // ---- Init preview node ----
    this.previewNode = {
      id: 0 as NodeId,
      config: {
        ...DEFAULT_NODE_CONFIG,
        activeMode: this.previewMode,
        decayMs: initDefaults.decayMs,
        primaryColor: { ...initDefaults.primaryColor },
        secondaryColor: { ...initDefaults.secondaryColor },
      },
      state: 'idle',
      momentum: 0,
      lastImpactTime: 0,
      lastImpactIntensity: 0,
      leds: Array.from({ length: LEDS_PER_NODE }, () => ({ r: 0, g: 0, b: 0 })),
    };

    this.previewRenderer = new LedRingRenderer(this.previewSlot);
    this.rebuildDesignSliders();
    this.startPreviewLoop();

    // Initial viz visibility
    this.updateVizVisibility();
  }

  private updateVizVisibility(): void {
    const showPreview = this.isPreviewActive;
    for (const s of this.nodeSlots) s.style.display = showPreview ? 'none' : '';
    this.previewSlot.style.display = showPreview ? '' : 'none';
  }

  /** Refresh controls from current state — called on tab switch so Setup/Tune
   *  reflect the device's real values rather than build-time defaults. */
  private syncControls(): void {
    this.momentumSlider.setValue(this.system.momentumGain);
    this.setupBrightnessSlider.setValue(this.system.maxBrightness);
    for (const [id, s] of this.nodeTuneSteppers) {
      const cfg = this.nodes[id]?.config;
      if (!cfg) continue;
      s.sensitivity.setValue(sensitivityToPercent(cfg.sensitivityThreshold));
      s.debounce.setValue(cfg.debounceMs);
    }
  }

  private rebuildDesignSliders(): void {
    this.designSlidersContainer.innerHTML = '';
    const d = this.modeDefaults[this.previewMode];
    const f = FIELD_RANGES;

    this.designSlidersContainer.appendChild(createSlider('Fade', f.decay.min, f.decay.max, f.decay.step, d.decayMs, f.decay.unit, v => {
      this.previewNode.config.decayMs = v;
      this.onModeDefaultsChange(this.previewMode, { decayMs: v });
    }).el);

    if (this.previewMode === 'spin') {
      this.designSlidersContainer.appendChild(createSlider('Spin Speed Max', 2, 50, 1, this.system.spinSpeedMax, 'x', v => {
        this.onSystemChange({ spinSpeedMax: v });
      }).el);
      this.designSlidersContainer.appendChild(createToggle('Cycle Colors', this.system.spinCycleColors, v => {
        this.onSystemChange({ spinCycleColors: v });
      }));
    }
  }

  private startPreviewLoop(): void {
    this.previewLastFrame = performance.now();

    const tick = () => {
      const now = performance.now();
      const dt = now - this.previewLastFrame;
      this.previewLastFrame = now;

      if (now - this.previewLastImpact >= 2500) {
        this.previewImpactCount++;
        const intensity = Math.min(1, (this.previewImpactCount % 2 === 0) ? 0.9 : 0.5 + this.previewImpactCount * 0.05);
        applyImpact(this.previewNode, intensity, now, this.system.momentumGain);
        this.previewLastImpact = now;
      }

      updateNodeState(this.previewNode, this.system, now, dt);

      renderNode({
        node: this.previewNode,
        system: this.system,
        now,
        activeCount: 1,
        idleNodeIds: [0],
      });

      this.previewRenderer.render(this.previewNode.leds, 'Preview', this.previewNode.state !== 'idle');

      const stateLabel = this.previewNode.state.charAt(0).toUpperCase() + this.previewNode.state.slice(1);
      const momentum = Math.round(this.previewNode.momentum * 100);
      this.previewStatusEl.textContent = `${stateLabel} — momentum: ${momentum}%`;
      this.previewStatusEl.className = `node-status state-${this.previewNode.state}`;

      requestAnimationFrame(tick);
    };

    requestAnimationFrame(tick);
  }

  triggerPreviewImpact(intensity: number): void {
    applyImpact(this.previewNode, intensity, performance.now(), this.system.momentumGain);
  }

  resizePreview(size: number): void {
    this.previewSlot.style.width = `${size}px`;
    this.previewSlot.style.height = `${size}px`;
    this.previewRenderer.resize(size, size);
  }

  updateNodeColors(nodeId: NodeId, primary: RGB, secondary: RGB): void {
    const refs = this.setupNodeColors.get(nodeId);
    if (!refs) return;
    refs.primary.setValue(primary);
    refs.secondary.setValue(secondary);
  }

  updateStatus(nodes: NodeRuntime[]): void {
    for (const node of nodes) {
      const el = document.getElementById(`node-status-${node.id}`);
      if (!el) continue;
      const stateLabel = node.state.charAt(0).toUpperCase() + node.state.slice(1);
      const momentum = Math.round(node.momentum * 100);
      el.textContent = `${stateLabel} — momentum: ${momentum}%`;
      el.className = `node-status state-${node.state}`;
    }
  }

  /** Reflect live mesh presence on the Tune cards: badge the head (hub) node
   *  and dim + label any node not currently in the mesh as offline. */
  updateMeshStatus(onlineIds: Set<number>, hubId: number | null): void {
    for (const [id, refs] of this.nodeTuneCards) {
      const online = onlineIds.has(id);
      if (!online) {
        refs.badge.textContent = 'offline';
        refs.badge.className = 'node-badge badge-offline';
      } else if (id === hubId) {
        refs.badge.textContent = 'HEAD';
        refs.badge.className = 'node-badge badge-head';
      } else {
        refs.badge.textContent = '';
        refs.badge.className = 'node-badge';
      }
      refs.card.classList.toggle('node-offline', !online);
    }
  }
}
