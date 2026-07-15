export interface RGB {
  r: number;
  g: number;
  b: number;
}

export type NodeId = 0 | 1 | 2;

export type NodeState = 'idle' | 'active' | 'decaying';

export type IdleProfile = 'off' | 'breathe' | 'glow' | 'orbit' | 'travel';

export type ActiveMode = 'spin' | 'strobe' | 'rainbow-ripple' | 'lightning';

export interface NodeConfig {
  sensitivityThreshold: number;
  debounceMs: number;
  activeMode: ActiveMode;
  primaryColor: RGB;
  secondaryColor: RGB;
  decayMs: number;
  trampolineDiameter: number; // inches — LED count derived from circumference
}

export interface SystemConfig {
  maxBrightness: number;
  idleTimeoutMs: number;
  crossNodeEnabled: boolean;
  idleProfile: IdleProfile;             // active profile
  idleColors: Record<IdleProfile, RGB>; // per-profile color (edited in Design)
  password: string;
  momentumGain: number;
  spinSpeedMax: number;
  spinCycleColors: boolean;   // spin: sweep the comet through the rainbow instead of fixed colors
  cycleModesEnabled: boolean; // auto-rotate the active mode every 3 rests (hub-driven)
  cycleMode: ActiveMode;      // the mode the auto-cycle currently has selected
}

export interface NodeRuntime {
  id: NodeId;
  config: NodeConfig;
  state: NodeState;
  momentum: number;
  lastImpactTime: number;
  lastImpactIntensity: number;
  leds: RGB[];
}

export type SensorPhase = 'launch' | 'land';

export interface SensorEvent {
  nodeId: NodeId;
  timestamp: number;
  intensity: number;
  phase: SensorPhase;
}

/** Compute LED count from trampoline diameter (50 LEDs/m, round to nearest cut point of 3) */
export function ledsForDiameter(inches: number): number {
  const circumferenceMeters = Math.PI * inches * 0.0254;
  const rawCount = circumferenceMeters * 50; // 50 LEDs/m
  return Math.floor(rawCount / 3) * 3;       // WS2812B cut every 3 LEDs
}

export const DEFAULT_TRAMPOLINE_DIAMETER = 38; // inches
export const LEDS_PER_NODE = ledsForDiameter(DEFAULT_TRAMPOLINE_DIAMETER); // 150

export const DEFAULT_NODE_CONFIG: NodeConfig = {
  sensitivityThreshold: 0.10,
  debounceMs: 350,
  activeMode: 'spin',
  primaryColor: { r: 0, g: 100, b: 255 },
  secondaryColor: { r: 255, g: 140, b: 0 },
  decayMs: 2000,
  trampolineDiameter: DEFAULT_TRAMPOLINE_DIAMETER,
};

export const DEFAULT_SYSTEM_CONFIG: SystemConfig = {
  maxBrightness: 0.25,
  idleTimeoutMs: 60_000,
  crossNodeEnabled: true,
  idleProfile: 'breathe',
  idleColors: {
    'off':     { r: 0, g: 0, b: 0 },
    'breathe': { r: 20, g: 100, b: 200 },
    'glow':    { r: 200, g: 120, b: 20 },
    'orbit':   { r: 120, g: 0, b: 200 },
    'travel':  { r: 0, g: 180, b: 160 },
  },
  password: 'springs',
  momentumGain: 0.15,
  spinSpeedMax: 30,
  spinCycleColors: false,
  cycleModesEnabled: false,
  cycleMode: 'spin',
};

// Cross-node ripple: a jump on one node echoes to the others at this fraction
// of its intensity (when crossNodeEnabled), so the whole field responds.
export const CROSS_NODE_RIPPLE_GAIN = 0.35;

export const NODE_COLORS: RGB[] = [
  { r: 0, g: 150, b: 255 },
  { r: 255, g: 50, b: 0 },
  { r: 0, g: 255, b: 100 },
];

// ---- Mode Defaults + Per-Node Offsets (simulation only) ----

// Per-mode look: fade/linger duration + signature colors. Detection params
// (sensitivity, debounce) are NOT here — they're per-node, set in Tune.
export interface ModeDefaults {
  decayMs: number;
  primaryColor: RGB;
  secondaryColor: RGB;
}

export type ModeDefaultsMap = Record<ActiveMode, ModeDefaults>;

/** Per-node preferences that aren't part of the mode look. */
export interface NodeOffsets {
  useCustomColors: boolean;
}

const DEFAULT_DECAY_MS = 2000;

export const DEFAULT_MODE_DEFAULTS: ModeDefaultsMap = {
  'spin':           { decayMs: DEFAULT_DECAY_MS, primaryColor: { r: 0, g: 100, b: 255 },   secondaryColor: { r: 255, g: 140, b: 0 } },
  'strobe':         { decayMs: DEFAULT_DECAY_MS, primaryColor: { r: 255, g: 255, b: 255 }, secondaryColor: { r: 0, g: 80, b: 255 } },
  'rainbow-ripple': { decayMs: DEFAULT_DECAY_MS, primaryColor: { r: 255, g: 0, b: 200 },   secondaryColor: { r: 0, g: 255, b: 200 } },
  'lightning':      { decayMs: DEFAULT_DECAY_MS, primaryColor: { r: 0, g: 220, b: 255 },   secondaryColor: { r: 255, g: 255, b: 255 } },
};

export const DEFAULT_NODE_OFFSETS: NodeOffsets = {
  useCustomColors: false,
};

/** Min/max/step metadata for the numeric controls. */
export const FIELD_RANGES = {
  // Detection threshold bounds — never shown directly; the UI presents a
  // percentage (see below). 0.02 is a hair trigger. 0.85 is MAX_EXCESS_RATIO,
  // the ratio a maximum-force jump produces, so the span covers exactly the
  // detectable band — a threshold above it could never fire at all.
  sensitivity: { min: 0.02, max: 0.85 },
  debounce:    { min: 20,  max: 500, step: 10,   unit: 'ms', decimals: 0 },
  decay:       { min: 200, max: 5000, step: 100, unit: 'ms', decimals: 0 },
} as const;

// Sensitivity is stored and sent as a detection threshold, where a LOWER value
// means MORE sensitive — backwards to read. The UI shows it as a plain
// percentage instead: 100% = most sensitive (lowest threshold), 0% = least.
export function sensitivityToPercent(threshold: number): number {
  const { min, max } = FIELD_RANGES.sensitivity;
  return Math.round((1 - (threshold - min) / (max - min)) * 100);
}

export function percentToSensitivity(percent: number): number {
  const { min, max } = FIELD_RANGES.sensitivity;
  return min + (1 - percent / 100) * (max - min);
}
