# Sonic Springs — Hardware Shopping List

Quantities are for all 3 nodes. Spares noted where applicable.

---

## Core Components

| Item | Qty | Product | Link |
|------|-----|---------|------|
| ESP32-S3 DevKit | 5-pack (3 + 2 spare) | Luirsay ESP32-S3-DevKitC-1 (WROOM-1-N16R8). USB-C, dual-core 240MHz, 16MB flash, 8MB PSRAM. | [Amazon](https://www.amazon.com/dp/B0FPLRLYZX) |
| MPU6050 Accelerometer | 5-pack (3 + 2 spare) | GY-521 breakout. I2C interface, 6-DOF. **Header pins may need soldering** — see below. | [Amazon](https://www.amazon.com/dp/B07PY38BCB) |
| WS2812B LED Strip | 3 | BTF-LIGHTING 9.8ft (3m), IP67. Built-in 360° silicone diffuser tube — no separate tubing needed. JST-SM connectors on each end. One strip per trampoline. **Note:** firmware derives LED count from strip density — the build is set to **50 LEDs/m (~150 LEDs per 38" trampoline)**. If your strip is a different density, update the `50` in `ledsForDiameter()` (firmware `config.h` + sim `types.ts`) to match. | [Amazon](https://www.amazon.com/dp/B0CNXL9Z8Q) |
| USB-C Power Bank | 3 | 20,000mAh+, must support 5V/3A output (check spec — don't rely on total wattage alone). Anker recommended for trickle charge mode (double-press power button to prevent idle auto-shutoff). | [Search Amazon](https://www.amazon.com/s?k=Anker+power+bank+20000mAh+USB+C) |
| USB-C to USB-C Cable | 3 | 1m length. Connects the power bank to the USB-C breakout. | [Search Amazon](https://www.amazon.com/s?k=USB+C+to+USB+C+cable+1m+short) |
| USB-C Breakout Board | 3 (often sold in multipacks) | USB-C female → 5 V / GND pads (or screw terminals). **Required:** the ESP32's `5Vin` pin is a power *input*, so power is fed in from the bank through this breakout — and the 5 V rail also powers the LED strip + shifter HV. The strip cannot be powered "from the board." | [Search Amazon](https://www.amazon.com/s?k=USB+C+female+breakout+board+power+5V) |

## Wiring & Connectors

| Item | Qty | Product | Link |
|------|-----|---------|------|
| Mini breadboard (170 tie-points) | 3 | Wiring hub for level shifter, resistor, capacitor, and all wire connections. Adhesive back sticks to enclosure floor. The ESP32 is too long to plug into this breadboard — it connects via dupont wires instead. | [Search Amazon](https://www.amazon.com/s?k=mini+breadboard+170+point+solderless) |
| Dupont jumper wires (M-F, 10cm) | 1 pack | Female end onto MPU6050/level shifter header pins, male end into breadboard. | [Amazon](https://www.amazon.com/dp/B0BRTKS564) |
| Logic level shifter (3.3V ↔ 5V) | 3 (from 10-pack) | HiLetgo 4-channel bidirectional. Shifts ESP32's 3.3V data signal to 5V for the LED strip. **Header pins may need soldering** — see below. | [Amazon](https://www.amazon.com/dp/B07F7W91LC) |
| 22 AWG wire (red, white, green) | 1 roll each (~5m) | For extending the LED strip's pigtail if it's too short to reach the breadboard through the cable gland. Colors follow the scheme: red = +5 V, white = GND, green = data. | [Search Amazon](https://www.amazon.com/s?k=22+AWG+silicone+wire+kit) |

## Mounting & Enclosure

| Item | Qty | Product | Link |
|------|-----|---------|------|
| Mini trampolines | 3 | Stamina 38" folding (InTone Plus). ~3m circumference matches LED strip length. Folding legs for transport. | [Amazon](https://www.amazon.com/dp/B005IQS6P2) |
| Waterproof enclosure (100×68×50mm) | 3 | IP65 ABS junction box. Houses ESP32 + accelerometer + level shifter on breadboard. | [Amazon](https://www.amazon.com/dp/B08396DLCK) |
| Zip ties, assorted sizes | 1 bag (100pc) | Mounting LED strips and enclosures to frame. | [Search Amazon](https://www.amazon.com/s?k=zip+ties+assorted+sizes+100+pack) |
| Velcro adhesive strips | 1 pack | Mounting power banks to frame and MPU6050 inside enclosure. | [Search Amazon](https://www.amazon.com/s?k=velcro+adhesive+strips+heavy+duty) |
| Cable glands, PG7 | 3+ | Weatherproof entry for LED strip wires (3 thin conductors). | [Search Amazon](https://www.amazon.com/s?k=PG7+cable+gland+waterproof+nylon) |
| Cable glands, PG13.5 | 3 | Weatherproof entry for USB-C cable. The larger bore (~13mm) lets you pass the USB-C connector through, then clamp around the cable. Wrap tape around the cable at the gland to fill the gap. | [Search Amazon](https://www.amazon.com/s?k=PG13.5+cable+gland+waterproof+nylon) |

## Optional but Recommended

| Item | Qty | Notes | Link |
|------|-----|-------|------|
| 470 ohm resistor | 3 | Inline on data line between level shifter and LED strip — prevents signal ringing. Push into breadboard, no soldering. | [Search Amazon](https://www.amazon.com/s?k=470+ohm+resistor+pack+through+hole) |
| 1000uF 16V (or 25V) capacitor | 3 | Across the LED strip's 5 V/GND — absorbs inrush on power-up. Use ≥16 V rating (not 6.3 V — too little headroom over 5 V). **Mind polarity: stripe = negative → GND.** Push into breadboard, no soldering. | [Search Amazon](https://www.amazon.com/s?k=1000uF+25V+electrolytic+capacitor) |

---

## What Needs Soldering

Most of this build is solderless (breadboard + dupont wires + JST-SM connectors). The only soldering you may need:

1. **MPU6050 header pins** — If your GY-521 boards came with loose header pins (common), solder them onto the board so dupont wires can attach. 8 pins, basic through-hole soldering. *If pins came pre-soldered, skip this.*
2. **Logic level shifter header pins** — Same situation. If pins are loose, solder them on so the board can plug into the breadboard. ~12 pins per board. *If pins came pre-soldered, skip this.*
3. **Tin the LED strip pigtail wires** — The JST-SM pigtails use stranded wire that won't push into breadboard holes. Touch a soldering iron + solder to the stripped ends to fuse the strands into a solid tip. 3 wires per enclosure, ~5 seconds each.
4. **LED strip wire extensions** *(only if needed)* — If the pigtail wires aren't long enough to reach from the cable gland to the breadboard, solder on extension wires (22 AWG) with heat shrink.
5. **USB-C breakout leads** *(if pad-type)* — Solder the 5 V and GND wires to the breakout's pads. Screw-terminal versions are solderless.

**No soldering needed for:** ESP32 (ships with pins pre-soldered), LED strip JST-SM connections (detachable, pre-attached), resistor and capacitor (push into breadboard), all dupont wiring.

---

## Not Needed

These items from the original spec are **not required** with the BTF-LIGHTING IP67 strips:

- ~~Silicone diffuser tubing~~ — Built into the strip (360° silicone tube with milky diffusion)
- ~~Solderless LED strip clip connectors~~ — Strips come pre-terminated with JST-SM connectors on both ends

---

## Future Improvements (not needed for v1)

The build works without these — revisit later.

| Item | Qty | Why | Link |
|------|-----|-----|------|
| 5.1 kΩ resistors | 6 (2 per node) | **Contingency only.** Our Anker banks output 5 V on **USB-C** without CC termination, so we power over USB-C directly and *don't currently need these*. Keep on hand in case a different bank/model gates its USB-C port (reads 0 V) — then add 5.1 kΩ from each **CC1/CC2 → GND** to present as a sink. 4.7 kΩ or 5.6 kΩ also work; through-hole or SMD to suit the breakout's CC pads. | [Search Amazon](https://www.amazon.com/s?k=5.1k+ohm+resistor+kit) |

**Deferred (software — no parts):**
- **Web OTA firmware updates** — flash the hub wirelessly over its AP so you don't USB-flash each board (partitions already support it; whole-mesh OTA as a follow-up).
- **Ripple-strength slider** — promote `CROSS_NODE_RIPPLE_GAIN` (currently 0.35) to a field-tunable control in the admin panel.
- **Pinned hub** — let you designate a specific board as the always-master, instead of lowest-MAC-wins.

---

## Estimated Cost

| Category | Estimate |
|----------|----------|
| ESP32-S3 boards (5-pack) | ~$25-35 |
| Accelerometers (5-pack) | ~$10-14 |
| LED strips (3× 3m) | ~$30-45 |
| Power banks (×3) | ~$60-90 |
| Logic level shifters (10-pack) | ~$7-10 |
| Wiring, connectors, misc | ~$15-25 |
| Enclosures + mounting | ~$20-30 |
| Trampolines (×3) | ~$90-150 |
| **Total** | **~$260-400** |

Trampolines are the biggest variable. Everything else is under $200.
