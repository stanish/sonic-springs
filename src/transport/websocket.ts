import type { NodeConfig, SystemConfig, ActiveMode, IdleProfile, RGB } from '../engine/types.ts';

// The hub sends two shapes on the same channel: a full "state" (on connect and
// every couple of seconds) and a cheap "live" tick at rate. The live tick omits
// config and system — sending those 10x/sec fragmented the hub's heap — so both
// are optional here and consumers must guard before reading them.
export interface EspNode {
  id: number;
  isHub: boolean;
  state: string;
  momentum: number;
  lastIntensity: number;
  lastImpactMs: number;
  config?: {
    sensitivityThreshold: number;
    debounceMs: number;
    activeMode: ActiveMode;
    primaryColor: RGB;
    secondaryColor: RGB;
    decayMs: number;
    trampolineDiameter: number;
  };
}

export interface EspState {
  nodes: EspNode[];
  system?: {
    maxBrightness: number;
    idleTimeoutMs: number;
    crossNodeEnabled: boolean;
    idleProfile: IdleProfile;
    idleColors: Record<IdleProfile, RGB>;
    momentumGain: number;
    spinSpeedMax: number;
    spinCycleColors: boolean;
    cycleModesEnabled: boolean;
    cycleMode: ActiveMode;
  };
}

export interface SensorMsg {
  intensity: number;
  momentum: number;
}

export interface HeartbeatMsg {
  uptime: number;
  heap: number;
  rssi: number;
}

type ConnectionState = 'connecting' | 'connected' | 'disconnected';

export class WebSocketTransport {
  private ws: WebSocket | null = null;
  private reconnectTimer: ReturnType<typeof setTimeout> | null = null;
  private url: string;

  state: ConnectionState = 'disconnected';

  onState: ((state: EspState) => void) | null = null;
  onSensor: ((msg: SensorMsg) => void) | null = null;
  onHeartbeat: ((msg: HeartbeatMsg) => void) | null = null;
  onConnectionChange: ((state: ConnectionState) => void) | null = null;

  constructor(url: string) {
    this.url = url;
  }

  connect(): void {
    if (this.ws) return;
    this.setState('connecting');

    this.ws = new WebSocket(this.url);

    this.ws.onopen = () => {
      this.setState('connected');
    };

    this.ws.onmessage = (e: MessageEvent) => {
      try {
        const msg = JSON.parse(e.data as string);
        // 'state' carries config + system; 'live' is the cheap tick with neither.
        if ((msg.type === 'state' || msg.type === 'live') && this.onState) this.onState(msg);
        if (msg.type === 'sensor' && this.onSensor) this.onSensor(msg);
        if (msg.type === 'heartbeat' && this.onHeartbeat) this.onHeartbeat(msg);
      } catch { /* ignore malformed messages */ }
    };

    this.ws.onclose = () => {
      this.ws = null;
      this.setState('disconnected');
      this.scheduleReconnect();
    };

    this.ws.onerror = () => {
      this.ws?.close();
    };
  }

  disconnect(): void {
    if (this.reconnectTimer) {
      clearTimeout(this.reconnectTimer);
      this.reconnectTimer = null;
    }
    this.ws?.close();
    this.ws = null;
    this.setState('disconnected');
  }

  sendNodeConfig(nodeId: number, config: Partial<NodeConfig>): void {
    this.send({ type: 'node_config', nodeId, config });
  }

  sendSystemConfig(config: Partial<SystemConfig>): void {
    this.send({ type: 'system_config', config });
  }

  /** Inject a real impact on the device, as if someone jumped on the trampoline. */
  sendTrigger(nodeId: number, intensity: number): void {
    this.send({ type: 'trigger', nodeId, intensity });
  }

  private send(msg: unknown): void {
    if (this.ws?.readyState === WebSocket.OPEN) {
      this.ws.send(JSON.stringify(msg));
    }
  }

  private setState(s: ConnectionState): void {
    this.state = s;
    this.onConnectionChange?.(s);
  }

  private scheduleReconnect(): void {
    if (this.reconnectTimer) return;
    this.reconnectTimer = setTimeout(() => {
      this.reconnectTimer = null;
      this.connect();
    }, 3000);
  }
}
