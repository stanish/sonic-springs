# Changelog

## Unreleased

- **Fixed the hub's web server dying over hours** (the v0.1.0 blocker). The hub was serializing every node's full config — colors, diameter, thresholds — into a fresh JSON document and String **ten times a second**, then discarding both. Over a night that churn fragmented the heap until the server couldn't allocate for a new connection: the AP stayed up, but pages stopped loading and settings stopped saving. Confirmed in the field — power-cycling the *hub* restored it, because the role moved to a node with a fresh heap. Three changes: config and system config now ship on connect and every 2s instead of on every tick; a new lightweight `live` message carries only what actually changes at 10 Hz; and the serialize buffer is reused rather than reallocated per broadcast.
- **Heap telemetry** — nodes log free heap, largest contiguous block, and client count every 10s. Fragmentation shows up as the largest block collapsing while free heap still looks healthy.
- **Idle timeout default 60s → 4s.** The old value held the *active* mode at full for 59 seconds after the last jump. Modes that render nothing once their burst ends (Strobe) left the trampoline dark that whole time — a trip hazard in a dark field, and one that mode-cycling would land on periodically. The slider range is now 2–30s.
- **Sensitivity is now a percentage** — 100% = most sensitive, 0% = least, in 5% steps. It previously exposed the raw detection threshold, where a *lower* number meant *more* sensitive, which read backwards.
- **Rebalanced the sensitivity range**, fixing the "no headroom" issue from v0.1.0. The floor moved to `0.02` (was `0.10` — exactly where the field-tuned default sat, so a node reading cold had nowhere to go), and the ceiling to `0.85` (was `1.0`; since `MAX_EXCESS_RATIO` is 0.85, any threshold above it could never fire, making the top of the old range dead settings). The default now reads **90%**, with room in both directions.

Both are UI-only — the firmware still stores the threshold — so they deploy with a filesystem upload and no reflash.

## v0.1.0 — "First Light" (2026-07-15)

The first complete build: three mini-trampolines that react to jumps and to each other, running off-grid on battery in a dark field. Field-tested over a multi-night campout — it ran, it held up, and people jumped on it.

Jump on one and its LED ring erupts; the other two ripple in answer. When nobody's jumping, all three breathe in unison — or hand a rainbow comet around the circle, one node at a time. Every node runs identical firmware and the installation elects its own leader, so there's nothing to configure at setup beyond powering them on.

Tagged `0.1.0` rather than `1.0.0` because of one unresolved issue: the admin interface is unreliable in the field (see [Known issues](#known-issues)). The lights are solid; controlling them isn't yet.

### Field results

From three nights of real use, roughly 9pm–2am each night:

- **Battery: excellent.** Each node drew about **10% of a 20,000 mAh bank per 5-hour night** — call it 40–50 hours per charge. Battery life is a non-issue.
- **Range: good.** Two trampolines about 10 ft apart, the third about 25 ft away. The mesh held across that spread.
- **Idle sync works.** Breathe pulses in unison; travel hands the comet off one node at a time, cleanly.
- **Mode cycling and spin color cycling both work** on hardware.
- **Emergent use:** people used the trampolines to sit and lie on as much as to jump. Unanticipated, no problem, and a genuinely nice thing to watch.

### Jump detection

- **Scale-independent detection.** Impact strength is measured as a fractional spike above the sensor's own resting baseline (`verticalG / restG − 1`), so it works regardless of an MPU6050 module's absolute scale — the three nodes ship with modules reading anywhere from ~1.0 g to ~2.2 g at rest and need no per-board math.
- **Orientation-agnostic.** Calibration captures whatever direction gravity is pulling at boot, so the sensor can be mounted at any angle.
- **Idle auto-recalibration** re-trims the baseline after 30 s of quiet, correcting for drift.
- **Per-node sensitivity and debounce**, tunable live in the field for trampolines that read hot or cold.

### Lighting

- **Momentum system** — jumps accumulate energy that decays over time, driving animation speed and intensity rather than a simple on/off trigger.
- **Four active modes:** Spin (orbiting comet, speed scales with momentum), Strobe Burst, Rainbow Ripple, Lightning.
- **Five idle profiles:** Off, Breathe, Glow, Orbit, and Travel — a comet that hands off between nodes in sequence.
- **Cross-node ripple** — a jump echoes to every other node at 35% intensity, so the whole field responds together. Toggleable.
- **Auto mode-cycling** — optionally rotates the active mode every 3 rests, hub-driven and synced across nodes.
- **Spin color cycling** — optional synced rainbow sweep instead of fixed colors.

### The mesh

- **Identical firmware on every board.** The first node powered on becomes master, hosts the Wi-Fi AP, and serves the admin UI; the others join as members.
- **Self-healing** — members re-elect a new master if the current one goes silent, and boards can join a running mesh at any time.
- **Stable node IDs** derived from MAC sort order, independent of who's master.
- **Clock synchronization** — the hub stamps its presence broadcasts, members align to it, and idle animations run off that shared clock. This is what makes breathe pulse in unison and travel hand off cleanly one node at a time.
- **Config sync** from the hub to all members, persisted to NVS on each board.

### Web admin

Served by the hub at `http://192.168.4.1` over its own AP, live over WebSocket, organized around three jobs:

- **Design** — build each mode in isolation with a live preview ring; edit idle profiles without changing what's active.
- **Setup** — system settings (idle profile, timeout, brightness, momentum, cross-node, mode cycling) and per-node mode/color assignment.
- **Tune** — field calibration: per-node sensitivity/debounce, live mesh status (which node is hub, which are offline), tap-to-trigger real jumps, and a diagnostics bar + event log visible across all tabs.

### Boot and power

- **Boot progress bar** — a green fill sweeps the strip through the real startup milestones (sensor calibration → mesh election → ready), ending in a flash when the node is live. The gradual fill doubles as inrush protection.
- **Soft-start** brightness ramp guards against brownout on power-up.
- Powered from a USB-C power bank through a breakout feeding a 5 V rail; the strip draws from the rail in parallel, never through the board.

### Built simulation-first

The lighting engine, modes, and admin panel were developed as a browser app (Vite + TypeScript) and ported to C++ firmware. The same UI bundle runs both as the dev simulator and as the embedded interface flashed to the hub's LittleFS — so the preview you design against is the interface you use in the field.

### Hardware (per node)

ESP32-S3-DevKitC-1 · MPU6050 (GY-521) · WS2812B strip, 150 LEDs (50/m on a 38" frame) · BSS138 4-channel level shifter · USB-C breakout + 20,000 mAh power bank · IP65 enclosure. Full parts list in [docs/shopping-list.md](docs/shopping-list.md); build steps in [docs/assembly-guide.md](docs/assembly-guide.md).

### Field-tuned defaults

Dialed in against real jumps on a mounted trampoline:

| Setting | Value | Why |
|---|---|---|
| Sensitivity | 0.10 | 0.30 missed light and medium jumps entirely |
| Debounce | 350 ms | Collapses the mat's post-landing ring-out into one trigger per jump |
| Max brightness | 25% | Plenty in the dark; keeps current draw and battery life sane |
| Ripple gain | 0.35 | Others answer clearly without stealing the jumped node's moment |

### Known issues

- **The admin interface is unreliable in the field.** Sometimes it won't load at all despite being associated to the `SonicSprings` AP, and settings don't always save. Private browsing doesn't work around it. Prime suspects: radio contention on the hub (ESP-NOW announces + AP + HTTP + a 100 ms WebSocket state broadcast, all on one radio), or master-conflict reboots dropping the AP. **Unresolved — the main reason this is 0.1.0.**
- **Sensitivity has no headroom.** The field-tuned default of 0.10 *is* the floor of the range, so a node that reads cold can't be made more sensitive.
- **Bass triggers the sensors at full sensitivity.** On the third night the nodes began responding to music bass with no config change. Pinned at the most-sensitive setting, they were picking up sound energy through the ground/frame. Left in — it looked good — but the mechanism isn't established.
- **Flash all boards together.** Mesh messages are packed structs; mixed firmware versions can't read each other and you'll get a split mesh or two hubs.
- **Reaching the admin UI from a phone** — turn mobile data off and type the full `http://192.168.4.1`. Otherwise the phone routes around the no-internet AP or forces https. (Distinct from the reliability bug above, which persists even when you get this right.)
- **Anker power banks auto-shut-off** under the low idle draw. Double-press the power button for trickle mode.
- **`5Vin` is a power input, not an output.** The strip cannot be powered "from the board" — it draws from the breakout's 5 V rail.
- **A failed USB-C breakout is invisible** while the board runs off laptop USB, since that only powers the ESP32 and not the strip's rail. If a strip goes dark, meter the breakout's output under load before suspecting the wiring.

### Not in this release

- Web OTA firmware updates (partitions already support it)
- Ripple-strength slider in the UI (currently a firmware constant)
- Pinned hub — designating a specific board as always-master
