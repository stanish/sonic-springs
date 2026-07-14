# Sonic Springs — Assembly Guide

Complete instructions for building and deploying the 3-node Sonic Springs installation.

**Time estimate:** 2-3 hours for first build, ~45 minutes for subsequent setups.

**Prerequisites:** A laptop with USB-C and the parts from [shopping-list.md](shopping-list.md). A soldering iron is needed only if your MPU6050 or logic level shifter boards came with loose header pins (see [What Needs Soldering](shopping-list.md#what-needs-soldering)).

---

## Overview

Each trampoline is an independent node consisting of:
- **Luirsay ESP32-S3-DevKitC-1** microcontroller
- **GY-521 MPU6050** accelerometer
- **BTF-LIGHTING WS2812B** LED strip (3m, ~150 LEDs @ 50/m, IP67, built-in diffuser)
- **HiLetgo 4-channel** logic level shifter
- **USB-C breakout** (USB-C female → 5 V / GND wires) — powers the node from the bank
- USB-C power bank

All three nodes run identical firmware. The first one powered on becomes the master and hosts the admin panel. The others join automatically, and if the master ever drops, a remaining node re-elects itself.

---

## Wiring Reference

**Full diagram:** [node-wiring.svg](node-wiring.svg)

**Wire color scheme:**

| Color | Signal |
|---|---|
| 🔴 Red | +5 V (HV power) |
| 🟠 Orange | +3.3 V (LV) |
| ⚪ White | GND (common) — matches the strip's white pigtail |
| 🟢 Green | LED data (GPIO 48 → shifter → strip DIN) |
| 🔵 Blue | I²C SDA (GPIO 8 → MPU) |
| 🟣 Purple | I²C SCL (GPIO 9 → MPU) |

**Power architecture — read this first (it changed):** The ESP32-S3 pin labeled **`5Vin` is a power *input*, not an output.** USB power does **not** come back out of it, so the LED strip *cannot* be powered "from the board." Instead, power the whole node through a **USB-C breakout**:

- Power bank → **USB-C breakout** → a **5 V rail** + **GND rail** (breadboard rows).
- From the 5 V rail, run **separate parallel** wires to: the ESP32 **`5Vin`** pin (powers the board), the **strip +5 V**, and the level shifter **HV**. Never chain the strip's current *through* the board or the shifter.
- All grounds tie to the **GND rail**: breakout, ESP32, shifter (both LV and HV grounds), MPU, strip, and the cap.
- The board's **USB port is now only for flashing/serial** — not power.

> This replaces the older "power the board over USB and share its 5 V rail with the strip" plan, which doesn't work because `5Vin` is input-only.

---

## Phase 1: Workbench Prep

Do this at a workbench before heading to the site.

### 1.1 Solder Header Pins (if needed)

Check your **GY-521 (MPU6050)** and **HiLetgo logic level shifter** boards. If the header pins are loose in the bag (not soldered to the board), you need to solder them on. This is basic through-hole soldering.

**For each board:**

1. Push the header pin strip into the **mini breadboard** first — this holds the pins perfectly straight while you solder. (Both the GY-521 and level shifter are small enough to fit.)
2. Set the board on top of the pins so the pins poke through the board's through-holes.
3. Flip the board over (pins stay in breadboard) and solder each pin from the top side: touch the iron to the pad and pin for 2 seconds, apply solder until it flows around the joint, remove iron.
4. Let it cool, then pull the board out of the breadboard.

**Pin counts:**
- **GY-521:** 8 pins in a single row
- **Logic level shifter:** Two rows of 6 pins each (12 total)

> If your boards came with header pins **already soldered**, skip this step entirely — no soldering needed for the rest of the build.

### 1.2 Test-Fit the LED Strip

1. Unbox one **BTF-LIGHTING** strip and loosely wrap it around a **Stamina trampoline** frame to confirm the length. The 9.8ft (3m) strip closely matches the 38" trampoline's ~3m circumference. A small gap of 1-2 inches is fine.
2. Identify the **input end** — look for the arrow printed on the strip inside the silicone tube. Data flows in the arrow's direction. The **input end** is where the arrow points *away from*. This end has a **JST-SM male connector** (3-pin, with pigtail wires exiting the silicone tube).
3. The **output end** has a JST-SM female connector. You won't use this for daisy-chaining, but **don't discard it** — you'll cut it off in Phase 2 and use it as the enclosure-side connector so the strip stays detachable.

> **Note:** These strips have a built-in 360° silicone diffuser tube and IP67 waterproofing. No separate diffuser tubing or weatherproofing needed. The milky silicone blurs individual LED dots into a smooth, continuous glow.

---

## Phase 2: Wire the Electronics Enclosure

Build 3 identical enclosures. Each takes about 20 minutes.

### 2.1 Prepare the Enclosure

1. Drill or punch **2 holes** in the side of the waterproof enclosure for cable glands:
   - **20mm hole** for the USB-C power cable (PG13.5 gland)
   - **12mm hole** for the LED strip wires (PG7 gland)
2. Thread the **PG13.5 cable gland** into the larger hole and the **PG7 cable gland** into the smaller hole. Tighten the lock nuts on each.
3. **Thread the USB-C cable now:** Remove the rubber seal insert from the PG13.5 gland, pass one end of the USB-C cable through from the outside, then replace the seal. Wrap a small piece of electrical tape around the cable where it sits in the gland — this fills the gap between the thin cable (~4mm) and the gland's clamping range (6-12mm). Tighten the gland nut to clamp snugly.

### 2.2 Place the Components

1. Peel the adhesive backing off a **mini breadboard** and stick it to the enclosure floor. This is the wiring hub — the level shifter, resistor, and capacitor plug into it, and all dupont wires terminate here. (The ESP32 is too long to plug directly into the 170-point breadboard.)
2. **Place the ESP32-S3 loosely in the enclosure** next to the breadboard. **Power is fed into the `5Vin` pin** from the USB-C breakout (see [Wiring Reference](#wiring-reference)) — *not* through a USB port. The board's **USB** port is used only for **flashing firmware / serial** from your laptop (and USB-MIDI in Phase 2).
   - Flash via the port labeled **USB** (the native USB port) — the firmware (`ARDUINO_USB_CDC_ON_BOOT`) routes its serial output there.
   - The **UART/COM** port isn't required. (Heads-up: one of our boards had a dead UART port — if a board won't enumerate on UART, use the USB port, which is all the firmware needs for both flashing and serial.)
3. Optionally place a small piece of **foam** on top of the ESP32 before closing the lid to prevent rattle from trampoline vibrations.

### 2.3 Wire the Logic Level Shifter

The ESP32-S3 outputs 3.3V on its GPIO pins, but WS2812B LEDs need a 5V data signal. The HiLetgo level shifter bridges this gap.

**First, set up the power rails** from the USB-C breakout (see [Wiring Reference](#wiring-reference)):
- Connect the breakout's **5 V** wire to a breadboard **5 V row** and its **GND** wire to a **GND row**.
- Run a wire from the **5 V row** → ESP32 **`5Vin`** pin, and from the **GND row** → an ESP32 **GND** pin. This powers the board.

Then wire the level shifter:

1. **Plug the level shifter into the breadboard.**
2. Wire it to the ESP32 using M-F dupont wires (female end onto ESP32 header pins, male end into the breadboard):

| Level Shifter Pin | Connects To | How |
|-------------------|-------------|-----|
| **LV** | ESP32 **3.3V** | M-F dupont: female on ESP32 pin → male into breadboard 3.3V row. Level shifter LV is in the same row. |
| **HV** | **5 V rail** (from breakout) | Jumper into the breadboard **5 V row**; level shifter HV sits in that row. *(Not the board's `5Vin` — that's a power input.)* |
| **GND** (either side) | ESP32 **GND** | M-F dupont: female on ESP32 pin → male into breadboard GND row. Level shifter GND is in the same row. |
| **LV1** (input) | ESP32 **GPIO 48** | M-F dupont: female on ESP32 GPIO 48 → male into breadboard row shared with LV1. |
| **HV1** (output) | LED strip **DIN** wire | HV1's breadboard row receives the strip DIN wire (through 470Ω resistor if using). |

> **Note:** You only need 1 of the 4 channels (LV1/HV1). The other 3 channels (LV2-4/HV2-4) are unused. The breadboard rows for **3.3V**, **5V**, and **GND** are shared — the MPU6050 will tap into these same rows in the next step.

### 2.4 Wire the MPU6050 Accelerometer

The GY-521 connects to the ESP32 through the breadboard. The breadboard already has shared rows for 3.3V and GND (from the level shifter wiring above), so the MPU6050 taps into those same rows.

For each connection, use a pair of M-F dupont wires meeting at a breadboard row:
- **Female end** onto a header pin (ESP32 or GY-521)
- **Male end** into the breadboard

| GY-521 Pin | Breadboard Row | ESP32-S3 Pin |
|------------|---------------|-------------|
| VCC | → 3.3V row ← | 3.3V (already wired from step 2.3) |
| GND | → GND row ← | GND (already wired from step 2.3) |
| SDA | → row A ← | GPIO 8 |
| SCL | → row B ← | GPIO 9 |

So for SDA: one M-F wire from ESP32 GPIO 8 to a breadboard row, another M-F wire from that same row to GY-521 SDA. VCC and GND just need one wire each from the GY-521 to the existing 3.3V/GND breadboard rows.

> **Note:** Check the Luirsay board's pinout silkscreen to confirm pin locations. Use any available I2C-capable GPIO pair.

1. Mount the GY-521 inside the enclosure using a small velcro strip — orientation doesn't matter. The firmware calibrates the gravity vector at startup, so it knows which way is "down" regardless of how the sensor is mounted.
2. The 10cm dupont wires reach comfortably inside the 100×68mm enclosure.

### 2.5 Wire the LED Strip

The LED strip stays **detachable** via its JST-SM connectors. You'll use the female connector from the strip's unused output end as the enclosure-side jack.

**Prepare the enclosure-side connector:**

1. **Cut the JST-SM female connector** off the **output end** of the strip, keeping as much pigtail wire as possible (~6" / 15cm).
2. Thread the 3 cut wires through the **PG7 cable gland** from outside, so the **female connector stays outside** the enclosure.
3. Inside the enclosure, strip ~8mm of insulation from each wire end.
4. **Tin the stripped ends** with a soldering iron — the pigtail uses stranded wire, which won't push into a breadboard without tinning. Touch the iron to the strands, apply solder until it wicks in and forms a solid tip. ~5 seconds per wire.
5. Push the tinned ends into the breadboard:

| Strip Wire | Connects To |
|------------|-------------|
| **5V** (red) | 5V row on breadboard |
| **GND** (black or white) | GND row on breadboard |
| **DIN** (green) | Level shifter **HV1** output row (through 470Ω resistor if using) |

**To connect the strip:** plug the strip's **input end male JST-SM** into the **female JST-SM** hanging outside the cable gland. To disconnect for transport, unplug the JST-SM.

> **If the pigtail wires are too short** to reach from the cable gland to the breadboard: solder 22 AWG extension wires onto each lead, covered with heat shrink tubing.

### 2.6 Add Protection Components (Recommended)

If you have the optional resistor and capacitor, push them into the breadboard now:

1. **470 ohm resistor:** Insert between the level shifter's HV1 output and the row where the DIN wire connects. One leg in each row — the resistor bridges them.
2. **1000uF 6.3V capacitor:** Insert across the 5V and GND rails on the breadboard. Mind polarity — the **longer leg is positive** (5V row), the **striped side is negative** (GND row).

> No soldering — just push the component leads into the breadboard holes.

### 2.7 Close and Seal

1. Tighten all cable glands snugly around the wires passing through them.
2. Close the enclosure lid and secure the clips/screws.
3. Label the enclosure **Node 1**, **Node 2**, or **Node 3** (optional — the firmware is identical, labels are just for your reference during troubleshooting).

> **Power & brightness:** The strip, the ESP32 (`5Vin`), and the shifter HV all draw from the **USB-C breakout's 5 V rail** in parallel. The firmware default **max brightness is 25%** to stay within what a USB power bank can sustain (150 LEDs can pull several amps near full white), and a **soft-start ramps brightness up over ~1.2 s at boot** to avoid an inrush spike that would brown out the board. Push brightness higher in the admin panel only if your supply has headroom.

---

## Phase 3: Bench Test

Test each node individually before mounting to trampolines.

### 3.1 Flash the Firmware

1. Connect the ESP32-S3 to your laptop via the **USB** port (the native USB port — the firmware's serial output comes out here).
2. From the project root, flash the firmware using PlatformIO:
   ```
   cd firmware
   pio run -t upload
   ```
3. Open the serial monitor to verify it boots:
   ```
   pio device monitor
   ```
   You should see `=== Sonic Springs ===`, the mesh election (`Mesh: ... becoming MASTER (HUB)` or `joined as MEMBER`), sensor calibration (`Calibration: restG=...`), and `Ready — jump to begin!`
4. Repeat for all 3 boards.

### 3.2 Test a Single Node

1. Connect the LED strip to the enclosure (if not already wired through).
2. Plug the power bank into the **USB-C breakout**, which feeds 5 V into the board's `5Vin` pin and the strip. (The board's USB port is only for flashing.)
3. **Enable trickle charge mode** on the power bank — on Anker models, double-press the power button (a small green LED confirms it's active). This prevents the power bank from auto-shutting off during idle when current draw is low.
4. The ESP32 should boot in ~2 seconds. Since it's the first (and only) node, it becomes the master.
5. Look for the Wi-Fi network **"SonicSprings"** on your phone/laptop and connect.
6. Open a browser and navigate to **http://192.168.4.1** — the admin panel should load.
7. In the diagnostics section, tap or shake the GY-521 — you should see the sensor activity bar respond.
8. Tap it harder — the LED strip should light up with the active mode.
9. Adjust sensitivity threshold until taps reliably trigger the lights.

### 3.3 Test All 3 Nodes Together

1. Power on Node 1 first — it becomes the master.
2. Power on Nodes 2 and 3 — they should join as secondaries within ~3 seconds.
3. The admin panel should show all 3 nodes with connectivity indicators in the diagnostics view.
4. Trigger each node's accelerometer and verify:
   - Each node's LED strip responds to its own sensor
   - The admin panel shows all 3 nodes' status updating
   - Cross-node effects work (brightness boost when multiple nodes are active)

---

## Phase 4: Mount on Trampolines

### 4.1 Attach LED Strips

1. **Unfold the Stamina trampoline** and lock the legs in place.
2. **Clean the mounting surface** on the frame rim with isopropyl alcohol.
3. **Wrap the LED strip around the frame perimeter** and secure with zip ties at regular intervals (~every 15cm). Options:
   - **Rim mount (visible):** Zip-tie to the top of the frame rail. LEDs face outward for maximum visibility.
   - **Underside mount (hidden):** Zip-tie to the underside of the frame. Creates an underglow effect. More protected from feet.
4. **Mind the direction:** The input end (where the pigtail wires exit the silicone tube) should be near where you'll mount the enclosure.
5. The IP67 silicone tube is flexible enough to follow the frame curve. Avoid sharp kinks — gentle bends only.

### 4.2 Mount the Enclosure

1. Zip-tie the waterproof enclosure to the **frame rail** (not a folding leg). Choose a spot accessible but out of the way of jumpers.
2. **Orient the enclosure so the cable glands are accessible** — the USB-C and LED strip connections should be easy to reach.
3. The LED strip's wires should already be connected through the cable gland from Phase 2.

### 4.3 Mount the Power Bank

1. Velcro the power bank to the **frame rail** near the enclosure (not a folding leg).
2. Plug the power bank's USB-C cable into the **USB-C breakout** (which feeds the board's `5Vin` and the strip) — not directly into the board.
3. Route cables neatly with zip ties to prevent tripping hazards.

> **Folding note:** The Stamina trampolines have folding legs. Mount all components (enclosure, power bank, LED strip) to the **frame rail**, not the legs. This way the legs fold freely for transport without disturbing anything. To pack up: unplug the USB-C power cable and fold the legs.

### 4.4 Repeat for All 3 Trampolines

---

## Phase 5: Field Calibration

This is where the admin panel earns its keep.

### 5.1 Connect to the Admin Panel

1. Power on the first trampoline node. Wait 3 seconds.
2. Power on the remaining two nodes.
3. Connect your phone/tablet to the **"SonicSprings"** Wi-Fi network.
4. Open **http://192.168.4.1** in your browser.
5. Enter the password (default: **springs**).

### 5.2 Calibrate Sensitivity Per Node

1. Open the diagnostics section and watch the sensor activity bars.
2. Have someone step onto each trampoline and do a few test jumps.
3. **Adjust Sensitivity Threshold** per node:
   - If jumps aren't registering, lower the threshold.
   - If walking nearby triggers the lights, raise the threshold.
   - Heavy jumpers and light jumpers produce different forces — find the sweet spot.
4. **Adjust Debounce** if you see double-triggers from a single landing (mat wobble). Increase debounce to filter it out. Default 100ms is a good starting point.

### 5.3 Tune the Visual Feel

1. **Decay Rate:** Controls how long the lights stay active after a landing. Short (500ms) for snappy response, long (3-5 seconds) for lingering trails.
2. **Active Mode:** Try different modes on different trampolines or keep them all the same.
3. **Colors:** Set primary and secondary colors per node. Distinct colors per trampoline help jumpers identify "their" trampoline.
4. **Idle Profile:** Choose how the trampolines look when nobody's jumping. "Slow Breathe" is the default ambient.
5. **Max Brightness:** Default is **25%** to stay within a USB power bank's current budget (150 LEDs can pull several amps near full white). A soft-start ramps it up at boot to avoid inrush brownout. Push it higher only if your supply has headroom.
6. **Cross-Node Ripple:** With Cross-Node Effects on, a jump on one trampoline echoes to the others at ~35% intensity, so the whole field reacts. Toggle off for independent operation.

### 5.4 Verify Cross-Node Effects

1. Have 2-3 people jump simultaneously on different trampolines.
2. Verify brightness boost kicks in (should be noticeably brighter than single-trampoline jumping).
3. Toggle "Cross-Node Effects" off if you prefer independent operation.

---

## Teardown and Transport

1. Unplug the USB-C power cable from each node.
2. **Unplug the JST-SM connector** outside each enclosure to disconnect the LED strip.
3. Leave LED strips zip-tied to the trampoline frames — no need to remove them.
4. Fold the Stamina trampoline legs (enclosure and power bank stay on the frame rail).
5. For compact packing: detach the power banks (velcro) and store separately.
6. If you need to remove LED strips, coil them loosely — don't bend tighter than a 3cm radius.

**Config persists across power cycles** — you won't need to recalibrate next time. Just power on and go.

---

## Troubleshooting

| Symptom | Likely Cause | Fix |
|---------|-------------|-----|
| LED strip doesn't light up | Data wire on wrong end, or level shifter not powered | Check arrow direction (data flows with arrow). Verify HV (5 V) and LV (3.3 V) both connected to the level shifter, and that grounds are common. |
| Strip won't light, ~2 V on its 5 V pad | Strip powered from the board's `5Vin` (an input — no output) | Power the strip's 5 V from the **USB-C breakout's 5 V rail**, in parallel with `5Vin` — not from the board. (~2 V is phantom voltage leaking through the data line.) |
| First few LEDs flicker / board resets on power-up | Inrush current sag | The firmware soft-starts brightness over ~1.2 s to limit this; also add the 1000 µF cap across 5 V/GND (stripe → GND), and confirm the strip's 5 V comes from the breakout rail. |
| LEDs show wrong colors or garbage | Data signal noise or level shifter wiring | Check level shifter connections — LV1 from ESP32, HV1 to strip DIN. Add 470 ohm resistor if not using one. |
| Sensor doesn't register jumps | Sensitivity too high, or sensor not connected | Lower sensitivity threshold in admin panel; check dupont wire connections to GY-521 |
| Double-triggers on single landing | Mat wobble after impact | Increase debounce timing in admin panel |
| Node doesn't join the mesh | ESP-NOW pairing issue | Power cycle the node; ensure all 3 boards have the same firmware version |
| Admin panel won't load | Connected to wrong Wi-Fi, or master node is down | Verify you're on the "SonicSprings" network; check which node is master |
| Power bank shuts off during idle | Low-current shutoff triggered | Enable trickle charge mode (double-press power button on Anker). If your power bank doesn't support this, switch to one that does. |
| Lights are too dim | Max brightness low (default 25%) | Increase in the admin panel. Higher draw needs a power bank with current headroom. |
| Jumps only register on very hard landings | Sensitivity/`MAX_EXCESS_RATIO` tuned to hand-bounces, not real jumps | Lower the sensitivity threshold in the admin panel; the detection constants get re-tuned against real mounted jumps during field calibration. |
