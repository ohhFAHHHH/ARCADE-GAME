# 7-Button Pattern Recognition & Reaction Time Arcade Game
## Deliverable 1 — Full Wiring, Pinout & Driver Circuit Guide

Target board: **ESP32 DevKit V1 (30-pin, ESP32-WROOM-32)**
Rails: **5 V USB power bank** (ESP32 only) + **12 V DC supply** (neon modules only) + **common ground**

---

## 1. Master Pinout Table

### 1.1 Neon Light Outputs (MOSFET gate drive)

| # | Button/Neon | ESP32 GPIO | Header pin (30-pin devkit) | Direction | Idle level | Notes |
|---|-------------|-----------|---------------------------|-----------|-----------|-------|
| 0 | NEON 1 | **GPIO 16** | RX2 | OUTPUT | LOW (off) | Safe general IO |
| 1 | NEON 2 | **GPIO 17** | TX2 | OUTPUT | LOW (off) | Safe general IO |
| 2 | NEON 3 | **GPIO 4**  | D4  | OUTPUT | LOW (off) | Safe, not a strapping pin |
| 3 | NEON 4 | **GPIO 18** | D18 | OUTPUT | LOW (off) | VSPI SCK (unused here) |
| 4 | NEON 5 | **GPIO 19** | D19 | OUTPUT | LOW (off) | VSPI MISO (unused here) |
| 5 | NEON 6 | **GPIO 21** | D21 | OUTPUT | LOW (off) | I2C SDA (unused here) |
| 6 | NEON 7 | **GPIO 22** | D22 | OUTPUT | LOW (off) | I2C SCL (unused here) |

### 1.2 Push-button Inputs (`INPUT_PULLUP`, active LOW)

| # | Button | ESP32 GPIO | Header pin | Direction | Wiring |
|---|--------|-----------|-----------|-----------|--------|
| 0 | BTN 1 | **GPIO 32** | D32 | INPUT_PULLUP | NO → GPIO, COM → GND |
| 1 | BTN 2 | **GPIO 33** | D33 | INPUT_PULLUP | NO → GPIO, COM → GND |
| 2 | BTN 3 | **GPIO 25** | D25 | INPUT_PULLUP | NO → GPIO, COM → GND |
| 3 | BTN 4 | **GPIO 26** | D26 | INPUT_PULLUP | NO → GPIO, COM → GND |
| 4 | BTN 5 | **GPIO 27** | D27 | INPUT_PULLUP | NO → GPIO, COM → GND |
| 5 | BTN 6 | **GPIO 14** | D14 | INPUT_PULLUP | NO → GPIO, COM → GND |
| 6 | BTN 7 | **GPIO 13** | D13 | INPUT_PULLUP | NO → GPIO, COM → GND |

### 1.3 Audio + Power

| Function | ESP32 pin | Connects to |
|----------|-----------|-------------|
| Speaker PWM (LEDC) | **GPIO 23** | 1 kΩ → base of 2N2222 |
| ESP32 supply | **Micro-USB / Type-C** | 5 V USB power bank (preferred) |
| ESP32 supply (alt.) | **VIN** | 5 V power bank +, *never both at once* |
| Logic ground | **GND (any)** | Star ground node (see §4) |
| Speaker collector rail | **VIN / 5V pin** | +5 V for the speaker only |

### 1.4 Reserved — DO NOT USE

| GPIO | Why |
|------|-----|
| 6, 7, 8, 9, 10, 11 | Wired to internal SPI flash — board will not boot |
| 0, 2, 5, 12, 15 | Boot-strapping pins; a MOSFET gate pulldown here can brick the boot |
| 1, 3 | UART0 TX/RX — needed for flashing and Serial Monitor |
| 34, 35, 36, 39 | **Input-only**, and they have *no* internal pull-ups |

> The pin map above was chosen specifically to avoid every entry in this table.
> If you re-map pins, change only the arrays at the top of `ArcadeGame.ino`.

---

## 2. 12 V Neon Driver — Low-Side N-Channel MOSFET (×7)

The MOSFET is a **low-side switch**: it sits between the neon module's **negative**
terminal and ground. The neon's positive terminal stays permanently on +12 V.

### 2.1 Per-channel schematic (repeat 7×)

```
                    +12V RAIL (from 12V PSU +)
                          │
                          ├──────────────┐
                          │              │  D1  1N4007
                    ┌─────┴─────┐        │  (cathode/stripe → +12V)
                    │  12V NEON │       ─┴─
                    │  MODULE   │       ▲ ▼
                    └─────┬─────┘       ─┬─
                          │              │
                          ├──────────────┘
                          │
                          │  (neon NEGATIVE)
                          │
                          ●  DRAIN
                       ┌──┴──┐
  ESP32 GPIO ──[220Ω]──┤ GATE│  IRLZ44N  (logic-level N-ch MOSFET)
       │               └──┬──┘
       │                  ●  SOURCE
      [10k]               │
       │                  │
      GND ────────────────┴──────────── COMMON GROUND RAIL
```

**Bill of materials per channel**

| Ref | Value | Purpose |
|-----|-------|---------|
| Q | IRLZ44N (or IRL540N / AO3400 for < 1 A) | Logic-level N-channel MOSFET, `V_GS(th)` ≈ 1–2 V so 3.3 V turns it on |
| R_gate | 220 Ω, ¼ W | Limits gate-charge inrush, protects the GPIO |
| R_pulldown | 10 kΩ, ¼ W | Holds the gate at 0 V while the ESP32 boots/resets → neon stays OFF |
| D1 | 1N4007 | Flyback clamp. 12 V "neon"/EL modules contain an inverter with a transformer — treat the load as inductive and fit this diode. Stripe (cathode) to **+12 V**. |

**Critical:** use a **logic-level** MOSFET. A standard IRF540N needs ~10 V on the
gate and will only partially turn on at 3.3 V — it will get hot and the neons will
be dim. `IRLZ44N`, `IRL540N`, `IRLB8721`, or SMD `AO3400` are all correct choices.

### 2.2 Alternative: ULN2003A Darlington array (simplest build)

The ULN2003A gives you exactly **7 channels in one 16-pin DIP** with the flyback
diodes already inside. Use it if each neon module draws **≤ 350 mA** (500 mA
absolute max per channel, and do not run all 7 at full 500 mA simultaneously).

| ULN2003A pin | Connect to |
|--------------|-----------|
| 1 (IN1) | ESP32 GPIO 16 |
| 2 (IN2) | ESP32 GPIO 17 |
| 3 (IN3) | ESP32 GPIO 4 |
| 4 (IN4) | ESP32 GPIO 18 |
| 5 (IN5) | ESP32 GPIO 19 |
| 6 (IN6) | ESP32 GPIO 21 |
| 7 (IN7) | ESP32 GPIO 22 |
| 8 (GND) | **Common ground rail** |
| 9 (COM) | **+12 V rail** ← this enables the internal flyback diodes. Do not leave it floating. |
| 10 (OUT7) | Neon 7 negative |
| 11 (OUT6) | Neon 6 negative |
| 12 (OUT5) | Neon 5 negative |
| 13 (OUT4) | Neon 4 negative |
| 14 (OUT3) | Neon 3 negative |
| 15 (OUT2) | Neon 2 negative |
| 16 (OUT1) | Neon 1 negative |

All neon **positive** leads go to the +12 V rail. No gate resistors or pulldowns
are needed with the ULN2003A. The firmware is identical — logic is still
active-HIGH (GPIO HIGH → neon ON).

### 2.3 12 V current budget

| Item | Typical | Design for |
|------|---------|-----------|
| One 12 V neon / EL / COB module | 0.15 – 0.5 A | 0.5 A |
| 7 modules, worst case all on | — | **3.5 A** |
| Recommended PSU | — | **12 V / 5 A** with a 5 A inline fuse |

In normal gameplay only **one** neon is lit at a time (≈ 0.5 A). The victory /
game-over melodies flash all 7 together, which is the worst-case burst — size the
supply for it. Use 18–20 AWG for the 12 V rails, 24–26 AWG for signal wires.

---

## 3. Speaker Driver — 2N2222 NPN

Driven from the **5 V** rail, *not* 12 V. An 8 Ω speaker straight across 12 V
would pull 1.5 A and destroy both the 2N2222 (800 mA absolute max) and the driver.

```
                     +5V  (ESP32 VIN / 5V pin, i.e. the power bank rail)
                      │
                      ├───────────────┐
                      │               │   D2  1N4148
                    [100Ω]           ─┴─   (stripe/cathode → +5V)
                      │               ▲▼
                 ┌────┴────┐         ─┬─
                 │ 8Ω SPKR │          │
                 └────┬────┘          │
                      ├───────────────┘
                      │
                      ●  COLLECTOR
                   ┌──┴──┐
 GPIO 23 ──[1kΩ]───┤ BASE│  2N2222A  (flat face toward you: E–B–C)
                   └──┬──┘
                      ●  EMITTER
                      │
                     GND ──────────── COMMON GROUND RAIL
```

| Ref | Value | Purpose |
|-----|-------|---------|
| R_base | 1 kΩ | Base current limit ≈ (3.3 − 0.7)/1 k ≈ 2.6 mA → ~260 mA collector capability |
| R_series | 100 Ω, ½ W | Limits speaker current to ≈ 45 mA. Drop to **33 Ω** (1 W) for a much louder build. |
| D2 | 1N4148 | Flyback clamp across the speaker coil |
| Q | 2N2222A / BC337 / S8050 | NPN switch |

**2N2222A (TO-92) pinout**, flat face toward you, legs down: **E — B — C** (left to
right). The metal-can 2N2222 (TO-18) has a different pinout — check your part.

If you use a **piezo buzzer (passive)** instead: no transistor is needed at all.
Wire piezo + → GPIO 23, piezo − → GND, and delete the transistor stage. Volume is
also software-adjustable via `SPK_VOLUME` in the firmware.

---

## 4. Common Ground — the single most important connection

The 5 V power bank and the 12 V supply are **two independent, isolated sources**.
Without a shared reference, the ESP32's "HIGH" means nothing to the MOSFET gate and
the neons will either never light or flicker randomly.

```
   5V POWER BANK                              12V DC SUPPLY
   ┌───────────┐                              ┌───────────┐
   │  +5V  GND │                              │ +12V  GND │
   └───┬────┬──┘                              └───┬────┬──┘
       │    │                                     │    │
       │    │                                     │    │
   USB │    │                              +12V   │    │
  cable│    │                              RAIL ──┘    │
       ▼    │                            (neon +)      │
   ┌────────┴───┐                                      │
   │   ESP32    │                                      │
   │  DevKit V1 │                                      │
   │        GND ├──────────┐                           │
   └────────────┘          │                           │
                           ▼                           ▼
              ★★★  COMMON GROUND RAIL (star point)  ★★★
                           ▲              ▲            ▲
                           │              │            │
                  MOSFET sources    Button COMs   2N2222 emitter
                  + 10k pulldowns
```

Rules:
1. Run **one** thick ground bus (18 AWG) down the breadboard/perfboard. Every GND
   in the project lands on it — ESP32 GND, 12 V PSU GND, all 7 MOSFET sources, all
   7 gate pulldowns, all 7 button COM terminals, the 2N2222 emitter.
2. **Never** connect +5 V to +12 V. Only the grounds are shared.
3. **Never** power the ESP32 from USB *and* VIN at the same time.
4. Keep the 12 V neon wiring physically away from the button wiring — the EL
   inverters are noisy and can inject false button edges. Twist each neon's
   +/− pair if the runs are long.

---

## 5. Push-button Wiring (transparent arcade buttons)

Arcade buttons have a detachable microswitch with three lugs: **NO**, **NC**, **COM**.
Use **NO** and **COM** only.

```
   ESP32 GPIO 32 ──────────────┬──── NO  ┐
                               │         ├─ microswitch (button 1)
   (internal 45kΩ pull-up      │    COM  ┘
    to 3.3V, enabled in SW)    │      │
                               │      └────── COMMON GROUND RAIL
                          (optional)
                            100nF
                               │
                              GND
```

- Idle: switch open → internal pull-up holds the pin **HIGH (1)**.
- Pressed: switch closes → pin is shorted to ground → **LOW (0)**.
- The firmware uses `INPUT_PULLUP`, so **no external resistor is required**.
- The optional 100 nF ceramic cap from GPIO to GND is a hardware debounce aid. The
  firmware already does a 25 ms non-blocking software debounce, so it is genuinely
  optional — add it only if long cable runs cause false triggers.

The transparent button cover is illuminated by the 12 V neon module mounted behind
or under it. The neon module's electrical circuit is **completely separate** from
the microswitch circuit — do not connect them to each other.

---

## 6. Assembly Order & Bring-up Checklist

1. **Bare board first.** Flash the firmware with nothing attached. Confirm the
   serial monitor prints the AP IP `192.168.4.1` and that the dashboard loads.
2. **Grounds.** Build the common ground bus. Measure continuity: ESP32 GND ↔ 12 V
   PSU GND should read < 1 Ω.
3. **Buttons.** Wire all 7. Open the dashboard — the 7 mirror lights should light
   as you press each button, and the serial monitor prints the button index.
   Verify each physical button maps to the index you expect *before* wiring 12 V.
4. **One MOSFET channel.** Wire channel 0 only. Power the 12 V supply. Confirm the
   neon is **OFF** at boot (this proves the 10 kΩ gate pulldown works) and toggles
   with the game. Then replicate ×7.
5. **Speaker last.** Verify all 7 tones are distinct.

Safety: 12 V DC at 5 A is not a shock hazard but it *is* a fire hazard. Fuse the
12 V rail, use screw terminals or soldered joints for the 12 V runs (not
breadboard jumpers — a breadboard rail is rated ~1 A), and do not leave the build
powered unattended.

---

## 7. Complete Connection List (single reference)

| From | To | Wire |
|------|----|------|
| Power bank USB | ESP32 Micro-USB/Type-C | USB cable |
| 12 V PSU + | +12 V distribution rail | 18 AWG |
| 12 V PSU − | Common ground rail | 18 AWG |
| ESP32 GND | Common ground rail | 20 AWG |
| Neon 1..7 (+) | +12 V rail | 20 AWG |
| Neon *n* (−) | MOSFET *n* DRAIN | 20 AWG |
| MOSFET *n* SOURCE | Common ground rail | 20 AWG |
| GPIO 16/17/4/18/19/21/22 | 220 Ω → MOSFET *n* GATE | 26 AWG |
| MOSFET *n* GATE | 10 kΩ → Common ground rail | 26 AWG |
| 1N4007 ×7 | Across each neon, cathode → +12 V | — |
| Button *n* NO | GPIO 32/33/25/26/27/14/13 | 26 AWG |
| Button *n* COM | Common ground rail | 26 AWG |
| GPIO 23 | 1 kΩ → 2N2222 BASE | 26 AWG |
| 2N2222 EMITTER | Common ground rail | 26 AWG |
| 2N2222 COLLECTOR | 8 Ω speaker (−) | 26 AWG |
| Speaker (+) | 100 Ω → ESP32 5V/VIN pin | 26 AWG |
| 1N4148 | Across speaker, cathode → +5 V | — |
