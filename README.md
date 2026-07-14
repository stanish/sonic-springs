# Sonic Springs

Three mini-trampolines with reactive LED lighting, built for an off-grid campout. Jump on one and its LED ring erupts; the other two ripple in response. When nobody's jumping, all three breathe (or orbit, or hand a traveling comet around the circle) in perfect sync.

Each trampoline is a self-contained battery-powered node: an ESP32-S3 reads jumps through an accelerometer and drives a 150-LED WS2812B ring. All three run **identical firmware** and form an ESP-NOW mesh — the first node powered on becomes the hub, hosts a Wi-Fi access point, and serves a web admin UI for the whole installation. Any node can fail or join and the mesh re-elects on its own.

## How it's built

Development is **simulation-first**: the lighting engine, modes, and admin panel were built as a browser app (Vite + TypeScript), then ported line-for-line to C++ firmware. The same UI runs in both worlds:

- **Dev mode** (`npm run dev`) — three simulated LED rings, keyboard-triggered jumps, everything runs locally in the browser.
- **Embedded mode** — the identical UI bundle is flashed into the ESP32's LittleFS; the hub serves it at `http://192.168.4.1` and drives it with live mesh state over WebSocket.

```
src/                  Browser sim + admin UI (TypeScript)
  engine/             Lighting engine: modes, momentum, state machine
  admin/              3-tab admin panel (Design / Setup / Tune) + diagnostics
  transport/          WebSocket client (embedded mode)
  sim/                Keyboard mock sensor (dev mode)
  viz/                Canvas LED-ring renderer
firmware/             PlatformIO project (ESP32-S3, Arduino framework)
  src/                C++ port of the engine + mesh, web server, NVS, sensor
docs/                 Assembly guide, wiring diagrams, shopping list
```

## Running the simulator

```bash
npm install
npm run dev
```

Press `1`/`2`/`3` to jump a node (hold Shift for a heavy impact), or click a ring.

## Building a node

Hardware per node (see [docs/shopping-list.md](docs/shopping-list.md) and [docs/assembly-guide.md](docs/assembly-guide.md)):

- ESP32-S3-DevKitC-1
- MPU6050 (GY-521) accelerometer on I²C
- WS2812B strip, 50 LEDs/m — LED count is derived from the trampoline diameter (38" ≈ 150 LEDs)
- BSS138 4-channel level shifter (3.3 V → 5 V data)
- USB-C breakout feeding a 5 V rail from a USB power bank — the ESP32's `5Vin` is a power *input*; the strip is powered from the rail in parallel, never through the board
- 1000 µF cap across the strip's supply; 470 Ω in the data line

Wiring diagrams: [docs/node-wiring.svg](docs/node-wiring.svg) (standard build) and [docs/node3-compact-wiring.svg](docs/node3-compact-wiring.svg) (compact, two-tiny-breadboard variant).

## Flashing firmware

One-time setup — create your WiFi credentials header:

```bash
cp firmware/src/secrets.h.example firmware/src/secrets.h
# edit firmware/src/secrets.h
```

Then build the UI bundle and flash both partitions:

```bash
npm run build:firmware        # builds the web UI into firmware/data/
cd firmware
pio run -t upload             # firmware
pio run -t uploadfs           # web UI (LittleFS)
```

Flash all boards with the same build — mesh messages are packed structs, so mixed firmware versions can't see each other.

On boot each node shows a green progress bar on its strip (calibration → mesh election → ready flash), then joins the mesh. Connect to the **SonicSprings** AP and open `http://192.168.4.1` (turn mobile data off, and type the `http://` — phones otherwise route around the no-internet AP or force https).

## The admin UI

- **Design** — build each active mode in isolation (colors, fade, spin speed, rainbow cycling) and edit idle profiles with a live preview ring.
- **Setup** — system settings (idle profile, timeout, brightness, momentum, cross-node ripple, auto mode-cycling) and per-node mode/color assignment.
- **Tune** — field calibration: per-node sensitivity and debounce, live node status (which node is the hub, who's offline), and tap-to-trigger real jumps.

Config persists to NVS on the node and syncs across the mesh from the hub.
