# 7-Button Pattern Recognition & Reaction Time Arcade Game

ESP32-based Simon-style arcade cabinet with 12 V neon-lit transparent buttons,
millisecond reaction-time measurement, and a live web dashboard served from the
board itself.

```
NUV SEM 3 GAME/
├─ README.md            <- this file (build + flash + play)
├─ WIRING.md            <- Deliverable 1: pinout tables, MOSFET/speaker circuits, grounding
└─ ArcadeGame/
   ├─ ArcadeGame.ino    <- Deliverable 2: full firmware (Arduino C++)
   └─ webpage.h         <- Deliverable 3: dashboard HTML/CSS/JS in PROGMEM
```

---

## 1. Toolchain setup

1. Install the **Arduino IDE 2.x** (or PlatformIO).
2. Add the ESP32 board manager URL:
   `File → Preferences → Additional Board Manager URLs`
   ```
   https://espressif.github.io/arduino-esp32/package_esp32_index.json
   ```
3. `Tools → Board → Boards Manager` → install **esp32 by Espressif Systems**
   (the code compiles on both core **2.0.x** and **3.x** — version differences in
   the LEDC tone API are handled with `#if ESP_ARDUINO_VERSION_MAJOR >= 3`).
4. Select:
   | Setting | Value |
   |---|---|
   | Board | **ESP32 Dev Module** |
   | Upload Speed | 921600 (drop to 115200 if uploads fail) |
   | Flash Size | 4MB (32Mb) |
   | Partition Scheme | Default 4MB with spiffs |
   | Port | your COM port |

No external libraries are required. `WiFi.h`, `WebServer.h` and `ESPmDNS.h` all
ship with the ESP32 core.

---

## 2. Flash it

1. Open `ArcadeGame/ArcadeGame.ino` (keep `webpage.h` in the same folder — the IDE
   opens it as a second tab automatically).
2. Upload. If the board does not enter bootloader mode, hold **BOOT** while the
   IDE prints `Connecting......`.
3. Open Serial Monitor at **115200 baud**. You should see:
   ```
   === 7-Button Pattern & Reaction Arcade ===
   [WIFI] AP  SSID="ESP32-Arcade-Game"  PASS="123456789"
   [WEB ] dashboard: http://192.168.4.1
   [GAME] IDLE - press any button to start
   ```

---

## 3. Connect to the dashboard

**Access Point mode (default, no router needed):**
1. On your phone/laptop join Wi-Fi **`ESP32-Arcade-Game`**, password **`123456789`**.
2. Open **http://192.168.4.1**
3. Android/iOS may warn "no internet connection" — choose *stay connected*.

**Station mode (join your own Wi-Fi):** in `ArcadeGame.ino` set
```cpp
#define USE_ACCESS_POINT 0
static const char *STA_SSID = "YourWiFiName";
static const char *STA_PASS = "YourWiFiPassword";
```
The board then prints its DHCP address and also answers at **http://arcade.local**.
If the join fails within 20 s it automatically falls back to Access Point mode, so
you can never lock yourself out of the dashboard.

---

## 4. How to play

| Phase | What happens |
|---|---|
| **IDLE** | Dashboard shows `IDLE`. Press **any** physical button (or *Start Game* on the web page). |
| **GET READY** | 550 ms pause so the player can focus. |
| **PATTERN** | The ESP32 plays a random 3-step sequence: each step lights one 12 V neon and sounds that button's pitch. Playback speeds up as the sequence grows (420 ms → 190 ms per step). |
| **PLAYING** | `millis()` timer starts. Trace the sequence on the physical buttons. Each press flashes its neon and plays its note. You have **5 s per press**. |
| **SUCCESS** | Victory arpeggio, all 7 neons flash, total time + average reaction time are logged, sequence grows by one step, next round begins. |
| **GAME OVER** | Wrong button or timeout → descending fail melody, attempt logged as FAILED, sequence resets to 3 steps, back to IDLE. |

Because `APPEND_MODE` is `1`, each round **appends** one new step to the existing
sequence (classic Simon). Set it to `0` for a completely fresh random pattern each
round.

---

## 5. Difficulty selector (live, no reflash)

The **Difficulty** card on the dashboard has four sliders. Press **Apply & Save**
and the new values take effect from the next round *and* are written to NVS flash,
so they survive a power cycle.

| Slider | Range | Default | Effect |
|---|---|---|---|
| Starting sequence length | 1 – 12 | 3 | How many steps round 1 has |
| Pattern step time | 150 – 900 ms | 420 | How long each neon stays lit during playback |
| Gap between steps | 40 – 400 ms | 140 | Dark pause between pattern steps |
| Timeout per press | 1 – 20 s | 5000 ms | Think-time allowed before TIMEOUT |

**Factory Defaults** restores all four. Every value is clamped server-side, so a
hand-typed `/api/config?...` URL can never push the game into an unplayable state.
The dashboard never overwrites a slider you are mid-drag on — it only adopts the
server's values when the firmware's `cfgRev` counter changes.

## 6. Persistent records (NVS flash)

Stored in the `arcade` NVS namespace and restored on every boot:

| Record | Meaning |
|---|---|
| Record Sequence | Longest sequence ever cleared |
| Record Avg / Button | Fastest average reaction time ever achieved |
| That Round's Total | Completion time of the record round |
| Lifetime Games | Total games started since first flash |

**Clear Session Stats** wipes only the in-RAM session table. **Wipe All-Time
Records** erases the flash-backed records (with a confirm prompt).

*Flash endurance:* records are only written when someone actually beats one.
The one entry written every game is the lifetime counter — ~100k games before
wear matters. To remove even that, move the `prefs.putULong("recGames", ...)`
call out of `gameStart()` and into `storageSaveRecords()`.

## 7. Compile-time constants (top of `ArcadeGame.ino`)

| Constant | Default | Effect |
|---|---|---|
| `DEF_START_LEN` / `DEF_SHOW_ON_MS` / `DEF_SHOW_GAP_MS` / `DEF_PRESS_TIMEOUT` | 3 / 420 / 140 / 5000 | Factory defaults for the four sliders above |
| `LIM_*_MIN` / `LIM_*_MAX` | — | Slider ranges and server-side clamps |
| `MAX_LEN` | 32 | Hard cap on sequence length |
| `SHOW_ON_MS_MIN` / `SHOW_ON_DECAY` | 190 / 12 | Playback speed-up floor and per-step ramp |
| `DEBOUNCE_MS` | 25 | Button settle time — raise to 40 if you get double-presses |
| `SPK_VOLUME` | 350 | 0–512. 512 is loudest (50 % duty) |
| `NOTE_HZ[]` | C4 E4 G4 A4 C5 E5 G5 | The 7 button pitches |
| `NEON_ON` / `NEON_OFF` | HIGH / LOW | Flip if you use an active-LOW driver board |
| `APPEND_MODE` | 1 | 1 = append a step each round, 0 = fresh random pattern |
| `HIST_MAX` | 12 | Rows kept in the history table |

---

## 8. HTTP API

| Endpoint | Method | Returns / does |
|---|---|---|
| `/` | GET | The dashboard (served from PROGMEM) |
| `/api/state?h=<rev>` | GET | Full JSON game state. The `hist` array is only included when `<rev>` differs from the server's `histRev`, which keeps the 220 ms poll cheap. |
| `/api/start` | GET | Starts a game if currently IDLE |
| `/api/abort` | GET | Force-stops any round and returns to IDLE |
| `/api/reset` | GET | Clears session statistics and the history table |
| `/api/config` | GET | Echoes current difficulty settings |
| `/api/config?start=&on=&gap=&to=` | GET | Sets any subset of the four values (clamped) and saves to NVS |
| `/api/config?defaults=1` | GET | Restores factory defaults |
| `/api/records/clear` | GET | Erases the all-time records from flash |

Example `/api/state` response:
```json
{"state":3,"stateName":"PLAYING","level":5,"progress":2,"round":3,"games":1,
 "totalMs":1184,"avgMs":592,"bestAvgMs":410,"bestTotalMs":1640,"bestLevel":4,
 "lastResult":"CORRECT","timeoutMs":5000,"timeLeftMs":4310,"lit":2,"nBtn":7,
 "upSec":214,"recLevel":9,"recAvgMs":388,"recTotalMs":3492,"recGames":41,
 "cfg":{"start":3,"on":420,"gap":140,"to":5000},"cfgRev":2,
 "rt":[642,542],"histRev":6,
 "hist":[{"r":4,"t":1640,"a":410,"k":1}]}
```

---

## 9. Firmware architecture

**Everything is non-blocking.** There is no `delay()` anywhere in `loop()` — only
in `setup()`/Wi-Fi bring-up. That matters for two reasons: `WebServer::handleClient()`
must be serviced continuously, and any blocking call would corrupt the millisecond
reaction-time measurement.

```
loop()
 ├─ server.handleClient()   HTTP requests
 ├─ buttonsUpdate()         sample 7 pins, 25 ms debounce, latch falling edges
 ├─ cueUpdate()             advance the shared light+sound sequencer
 └─ fsmUpdate()             S_IDLE → S_LEADIN → S_SHOW → S_INPUT → S_SUCCESS/S_FAIL
```

Source layout of `ArcadeGame.ino`:

| Section | Contents |
|---|---|
| 1 | User configuration — Wi-Fi, pin map, audio, gameplay defaults |
| 2 | Cue engine — the shared non-blocking light + sound sequencer |
| 3 | Button input — debounce and edge latching |
| 4 | Game state — FSM enum, live variables, session statistics |
| 4b | Persistent storage — NVS load/save, clamp helpers |
| 5 | Game logic helpers — sequence generation, round success/failure |
| 6 | The finite state machine |
| 7 | Web server — JSON state, control and config endpoints, Wi-Fi bring-up |
| 8 | `setup()` / `loop()` |

The **cue engine** is the core abstraction: a cue is an array of
`{frequency, duration, led}` steps. Pattern playback, single-press feedback, the
victory melody and the game-over melody are all just different cues fed to one
timed player. That is why nothing in the audio or lighting path ever blocks.

**Timing accuracy:** the round timer starts the instant `S_INPUT` is entered
(immediately after the last pattern step goes dark) and each press records
`millis() - previousPress`, so the per-button reaction times are true
inter-press intervals, not cumulative offsets.

---

## 10. Troubleshooting

| Symptom | Cause / fix |
|---|---|
| Neons all light at boot, then behave normally | Missing 10 kΩ gate pulldowns — the gates float while the ESP32 boots. Fit them. |
| Neons are dim / MOSFET gets hot | Not a logic-level MOSFET. IRF540N does **not** work at 3.3 V; use IRLZ44N / IRLB8721 / AO3400. |
| Neons never light, ESP32 logic looks fine | 5 V and 12 V grounds are not tied together. See WIRING.md §4. |
| Random false button presses | 12 V neon inverter noise coupling into the button harness. Separate the looms, add the optional 100 nF cap at each GPIO, or raise `DEBOUNCE_MS`. |
| One button registers twice per press | Worn microswitch — raise `DEBOUNCE_MS` to 40–50. |
| Board resets when all neons flash | 12 V supply sagging and browning out a shared regulator. The ESP32 must be on its own 5 V power bank, never tapped off the 12 V rail. |
| No sound | Check the 2N2222 pinout (TO-92 flat face: E–B–C) and that the speaker returns to **+5 V**, not +12 V. |
| Dashboard says "offline" | Phone dropped the AP because it has no internet. Disable "auto-switch to mobile data". |
| Upload fails | Hold BOOT during `Connecting...`, or lower upload speed to 115200. |
| Sliders snap back while dragging | Only happens if another phone applied a change at the same moment. Yours takes priority once you press Apply. |
| Records survived an "Erase Flash" upload | Set `Tools → Erase All Flash Before Sketch Upload → Enabled`, or use the Wipe All-Time Records button. |
