/* =============================================================================
   7-BUTTON PATTERN RECOGNITION & REACTION TIME ARCADE GAME
   ESP32 DevKit V1  |  Arduino framework  |  12V neon via low-side MOSFETs

   Hardware summary (full details in WIRING.md):
     - 7x push button        -> INPUT_PULLUP, active LOW, NO+COM to GND
     - 7x 12V neon module    -> logic-level N-MOSFET low-side switch, active HIGH
     - 1x 8ohm speaker       -> 2N2222 NPN on GPIO23, LEDC hardware PWM tone
     - ESP32 on 5V power bank, neons on separate 12V PSU, COMMON GROUND

   Software design:
     - Everything is non-blocking. There is not a single delay() in the run loop,
       so the web server stays responsive and millis() timing stays accurate.
     - Audio + lighting are driven by one shared "cue engine" (a timed step list).
     - Button reads are debounced with a 25 ms settle timer per pin.
     - Web dashboard is served from PROGMEM; the browser polls /api/state.

   Board: "ESP32 Dev Module"  |  Tested on arduino-esp32 core 2.0.x and 3.x
   ============================================================================= */

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include "webpage.h"

/* =============================================================================
   SECTION 1 - USER CONFIGURATION
   ============================================================================= */

// --- Networking ---------------------------------------------------------------
// 1 = ESP32 creates its own Wi-Fi hotspot (no router needed, IP 192.168.4.1)
// 0 = ESP32 joins your existing Wi-Fi (fill in STA_SSID / STA_PASS below)
#define USE_ACCESS_POINT   1

static const char *AP_SSID  = "ESP32-Arcade-Game";
static const char *AP_PASS  = "123456789";          // >= 8 chars, WPA2
static const char *STA_SSID = "YourWiFiName";
static const char *STA_PASS = "YourWiFiPassword";
static const char *MDNS_HOST = "arcade";            // -> http://arcade.local

// --- Pin map (see WIRING.md section 1) ----------------------------------------
#define NUM_BTN 7

static const uint8_t BTN_PIN[NUM_BTN]  = { 32, 33, 25, 26, 27, 14, 13 };
static const uint8_t NEON_PIN[NUM_BTN] = { 16, 17,  4, 18, 19, 21, 22 };
static const uint8_t SPK_PIN           = 23;

// Low-side N-MOSFET / ULN2003: GPIO HIGH turns the neon ON.
// If you ever switch to an active-LOW driver board, flip these two lines.
#define NEON_ON   HIGH
#define NEON_OFF  LOW

// --- Audio --------------------------------------------------------------------
// One distinct pitch per button (C4 E4 G4 A4 C5 E5 G5 - a C6/9 arpeggio, so any
// order the game plays back still sounds musical).
static const uint16_t NOTE_HZ[NUM_BTN] = { 262, 330, 392, 440, 523, 659, 784 };

#define SPK_LEDC_CH   0      // LEDC channel (only used on core 2.x)
#define SPK_LEDC_RES  10     // 10-bit duty resolution -> 0..1023
static const uint16_t SPK_VOLUME = 350;   // 0..512. 512 = loudest (50% duty).

// --- Gameplay tuning ----------------------------------------------------------
// The four DEF_* values are only the FACTORY DEFAULTS. They are copied into the
// cfg* runtime variables at boot, can be changed live from the web dashboard,
// and are then persisted in NVS flash - so they survive a power cycle.
static const uint8_t  DEF_START_LEN      = 3;     // sequence length of round 1
static const uint16_t DEF_SHOW_ON_MS     = 420;   // neon on-time, round 1
static const uint16_t DEF_SHOW_GAP_MS    = 140;   // dark gap between steps
static const uint16_t DEF_PRESS_TIMEOUT  = 5000;  // think-time per button press

// Accepted ranges for the dashboard sliders (values are clamped server-side).
static const uint8_t  LIM_START_MIN = 1,    LIM_START_MAX = 12;
static const uint16_t LIM_ON_MIN    = 150,  LIM_ON_MAX    = 900;
static const uint16_t LIM_GAP_MIN   = 40,   LIM_GAP_MAX   = 400;
static const uint16_t LIM_TO_MIN    = 1000, LIM_TO_MAX    = 20000;

// Fixed, compile-time only.
static const uint8_t  MAX_LEN          = 32;    // hard cap on sequence length
static const uint16_t SHOW_ON_MS_MIN   = 190;   // playback speed-up floor
static const uint16_t SHOW_ON_DECAY    = 12;    // ms shaved off per extra step
static const uint16_t SHOW_LEAD_IN_MS  = 550;   // pause before a pattern starts
static const uint16_t FEEDBACK_MS      = 150;   // light/tone length on a press
static const uint16_t DEBOUNCE_MS      = 25;    // button settle time
static const uint16_t RESTART_LOCK_MS  = 700;   // dead time after game over

// --- Live (dashboard-editable, NVS-backed) difficulty settings ----------------
static uint8_t  cfgStartLen    = DEF_START_LEN;
static uint16_t cfgShowOnMs    = DEF_SHOW_ON_MS;
static uint16_t cfgShowGapMs   = DEF_SHOW_GAP_MS;
static uint16_t cfgPressTimeout= DEF_PRESS_TIMEOUT;
static uint16_t g_cfgRev       = 0;   // bumped on every change; the dashboard
                                      // uses it to know when to reload sliders

// 1 = classic Simon: each round APPENDS one new step to the same sequence.
// 0 = a brand new random sequence is generated every round.
#define APPEND_MODE  1

#define HIST_MAX 12   // rows kept in the dashboard history table

/* =============================================================================
   SECTION 2 - CUE ENGINE (shared non-blocking light + sound sequencer)
   -----------------------------------------------------------------------------
   A "cue" is a list of timed steps. Each step says: play this frequency, light
   this neon, hold for this many ms. Pattern playback, press feedback, the victory
   melody and the game-over melody are all just different cues. One engine, no
   delay(), no blocking.
   ============================================================================= */

#define LED_NONE  (-1)
#define LED_ALL   (NUM_BTN)   // == 7, means "flash every neon"

struct Step {
  uint16_t freq;   // Hz, 0 = silence
  uint16_t dur;    // ms to hold this step
  int8_t   led;    // 0..6 = one neon, LED_NONE, or LED_ALL
};

#define CUE_MAX (MAX_LEN * 2 + 4)   // worst case: 32 notes + 32 gaps

static Step     g_cue[CUE_MAX];
static uint8_t  g_cueLen  = 0;
static uint8_t  g_cueIdx  = 0;
static uint32_t g_cueStepStart = 0;
static bool     g_cueActive = false;

// --- Low level output helpers -------------------------------------------------

static void audioTone(uint16_t f) {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  if (f == 0) {
    ledcWrite(SPK_PIN, 0);                 // duty 0 = silence
  } else {
    ledcWriteTone(SPK_PIN, f);             // sets the timer frequency (duty 50%)
    ledcWrite(SPK_PIN, SPK_VOLUME);        // then trim duty for volume
  }
#else
  if (f == 0) {
    ledcWrite(SPK_LEDC_CH, 0);
  } else {
    ledcWriteTone(SPK_LEDC_CH, f);
    ledcWrite(SPK_LEDC_CH, SPK_VOLUME);
  }
#endif
}

static void audioInit() {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(SPK_PIN, 1000, SPK_LEDC_RES);
#else
  ledcSetup(SPK_LEDC_CH, 1000, SPK_LEDC_RES);
  ledcAttachPin(SPK_PIN, SPK_LEDC_CH);
#endif
  audioTone(0);
}

static void neonAllOff() {
  for (uint8_t i = 0; i < NUM_BTN; i++) digitalWrite(NEON_PIN[i], NEON_OFF);
}

static void neonSet(int8_t which) {
  if (which == LED_ALL) {
    for (uint8_t i = 0; i < NUM_BTN; i++) digitalWrite(NEON_PIN[i], NEON_ON);
  } else {
    for (uint8_t i = 0; i < NUM_BTN; i++)
      digitalWrite(NEON_PIN[i], (which == (int8_t)i) ? NEON_ON : NEON_OFF);
  }
}

// --- Engine -------------------------------------------------------------------

static void cueApplyStep(uint8_t i) {
  neonSet(g_cue[i].led);
  audioTone(g_cue[i].freq);
  g_cueStepStart = millis();
}

// Start playing whatever was written directly into g_cue[0..n-1].
static void cueStart(uint8_t n) {
  if (n == 0) { g_cueActive = false; audioTone(0); neonAllOff(); return; }
  if (n > CUE_MAX) n = CUE_MAX;
  g_cueLen = n;
  g_cueIdx = 0;
  g_cueActive = true;
  cueApplyStep(0);
}

// Convenience wrapper for const arrays (the fixed melodies).
static void cuePlay(const Step *src, uint8_t n) {
  if (n > CUE_MAX) n = CUE_MAX;
  memcpy(g_cue, src, (size_t)n * sizeof(Step));
  cueStart(n);
}

static void cueStop() {
  g_cueActive = false;
  audioTone(0);
  neonAllOff();
}

static inline bool cueBusy() { return g_cueActive; }

static int8_t cueCurrentLed() {
  return g_cueActive ? g_cue[g_cueIdx].led : LED_NONE;
}

static void cueUpdate() {
  if (!g_cueActive) return;
  if ((uint32_t)(millis() - g_cueStepStart) < g_cue[g_cueIdx].dur) return;

  g_cueIdx++;
  if (g_cueIdx >= g_cueLen) {
    g_cueActive = false;
    audioTone(0);
    neonAllOff();
    return;
  }
  cueApplyStep(g_cueIdx);
}

// --- Fixed melodies -----------------------------------------------------------

static const Step MELODY_WIN[] = {
  { 523, 110, LED_ALL  }, {   0,  35, LED_NONE },
  { 659, 110, LED_ALL  }, {   0,  35, LED_NONE },
  { 784, 110, LED_ALL  }, {   0,  35, LED_NONE },
  {1047, 260, LED_ALL  }, {   0, 120, LED_NONE },
};

static const Step MELODY_FAIL[] = {
  { 392, 170, LED_ALL  }, {   0,  50, LED_NONE },
  { 330, 170, LED_ALL  }, {   0,  50, LED_NONE },
  { 262, 170, LED_ALL  }, {   0,  50, LED_NONE },
  { 196, 480, LED_ALL  }, {   0, 150, LED_NONE },
};

static const Step MELODY_BOOT[] = {
  { 392,  90, LED_NONE }, { 523,  90, LED_NONE }, { 659, 150, LED_NONE },
  {   0,  60, LED_NONE },
};

/* =============================================================================
   SECTION 3 - BUTTON INPUT (non-blocking software debounce)
   ============================================================================= */

struct Button {
  uint8_t  lastRaw;      // last raw sample
  uint8_t  stable;       // debounced level (HIGH = released, LOW = pressed)
  uint32_t lastChange;   // millis() of the last raw transition
  bool     pressEvent;   // latched falling edge, cleared by whoever consumes it
};

static Button g_btn[NUM_BTN];

static void buttonsInit() {
  for (uint8_t i = 0; i < NUM_BTN; i++) {
    pinMode(BTN_PIN[i], INPUT_PULLUP);
    g_btn[i].lastRaw    = HIGH;
    g_btn[i].stable     = HIGH;
    g_btn[i].lastChange = 0;
    g_btn[i].pressEvent = false;
  }
}

static void buttonsUpdate() {
  uint32_t now = millis();
  for (uint8_t i = 0; i < NUM_BTN; i++) {
    uint8_t raw = digitalRead(BTN_PIN[i]);

    if (raw != g_btn[i].lastRaw) {          // bouncing - restart the settle timer
      g_btn[i].lastRaw    = raw;
      g_btn[i].lastChange = now;
      continue;
    }
    if ((uint32_t)(now - g_btn[i].lastChange) < DEBOUNCE_MS) continue;

    if (raw != g_btn[i].stable) {           // settled at a new level
      g_btn[i].stable = raw;
      if (raw == LOW) g_btn[i].pressEvent = true;   // active-LOW: falling = press
    }
  }
}

static void buttonsClearEvents() {
  for (uint8_t i = 0; i < NUM_BTN; i++) g_btn[i].pressEvent = false;
}

// Returns the index of one pending press (lowest index wins), or -1 for none.
static int8_t buttonsTakePress() {
  for (uint8_t i = 0; i < NUM_BTN; i++) {
    if (g_btn[i].pressEvent) { g_btn[i].pressEvent = false; return (int8_t)i; }
  }
  return -1;
}

/* =============================================================================
   SECTION 4 - GAME STATE (finite state machine + statistics)
   ============================================================================= */

enum GameState : uint8_t {
  S_IDLE    = 0,   // waiting for any button (or the web Start button)
  S_LEADIN  = 1,   // short pause before showing the pattern
  S_SHOW    = 2,   // PATTERN_SHOW - playing the sequence back
  S_INPUT   = 3,   // USER_INPUT   - player is tracing it, timer running
  S_SUCCESS = 4,   // EVALUATION / correct
  S_FAIL    = 5    // EVALUATION / wrong or timed out
};

static const char *STATE_NAME[] = {
  "IDLE", "GET READY", "PATTERN", "PLAYING", "SUCCESS", "GAME OVER"
};

struct HistEntry {
  uint16_t level;
  uint32_t totalMs;
  uint16_t avgMs;
  bool     ok;
};

// --- live game variables ---
static GameState g_state      = S_IDLE;
static uint32_t  g_stateStart = 0;

static uint8_t   g_seq[MAX_LEN];      // the pattern (button indices)
static uint8_t   g_seqLen     = DEF_START_LEN;
static uint8_t   g_inputIdx   = 0;    // how many correct presses so far this round

static uint32_t  g_roundStart = 0;    // millis() when USER_INPUT began
static uint32_t  g_lastPress  = 0;    // millis() of the previous accepted press
static uint16_t  g_react[MAX_LEN];    // per-press reaction times of this round
static uint8_t   g_reactCount = 0;

static uint32_t  g_lastTotalMs = 0;   // completed round total
static uint16_t  g_lastAvgMs   = 0;
static int8_t    g_lastLed     = LED_NONE;  // mirrored to the dashboard
static uint32_t  g_lockUntil   = 0;   // ignore presses until this time

// --- session statistics ---
static uint16_t  g_roundNumber   = 0;   // rounds attempted this game
static uint16_t  g_gamesPlayed   = 0;
static uint16_t  g_bestLevel     = 0;   // longest sequence ever cleared
static uint16_t  g_bestAvgMs     = 0;   // 0 = none yet
static uint32_t  g_bestTotalMs   = 0;   // total time of the best-avg round
static const char *g_lastResult  = "-";

static HistEntry g_hist[HIST_MAX];
static uint8_t   g_histCount = 0;
static uint16_t  g_histRev   = 0;

/* =============================================================================
   SECTION 4b - PERSISTENT STORAGE (NVS flash via Preferences)
   -----------------------------------------------------------------------------
   Two things survive a power cycle: the all-time records, and the difficulty
   settings chosen on the dashboard.

   Flash endurance: NVS is wear-levelled and rated ~100k write cycles per entry.
   Records are written only when someone actually beats one, and settings only
   when Apply is pressed - both negligible. The one entry that IS written every
   game is the lifetime games counter, which still gives ~100k games before wear
   matters. If that ever bothers you, move the prefs.putULong("recGames", ...)
   call out of gameStart() and into storageSaveRecords().
   ============================================================================= */

// Plain overloads rather than a template: the Arduino .ino preprocessor injects
// auto-generated prototypes and does not always handle templates cleanly.
static uint8_t clampU8(long v, uint8_t lo, uint8_t hi) {
  if (v < (long)lo) return lo;
  if (v > (long)hi) return hi;
  return (uint8_t)v;
}
static uint16_t clampU16(long v, uint16_t lo, uint16_t hi) {
  if (v < (long)lo) return lo;
  if (v > (long)hi) return hi;
  return (uint16_t)v;
}

static Preferences prefs;

static uint16_t g_recLevel   = 0;   // all-time longest sequence cleared
static uint16_t g_recAvgMs   = 0;   // all-time fastest average per button
static uint32_t g_recTotalMs = 0;   // total time of that record round
static uint32_t g_recGames   = 0;   // lifetime games started

static void storageLoad() {
  prefs.begin("arcade", false);     // read/write namespace, stays open

  g_recLevel   = prefs.getUShort("recLvl",  0);
  g_recAvgMs   = prefs.getUShort("recAvg",  0);
  g_recTotalMs = prefs.getULong ("recTot",  0);
  g_recGames   = prefs.getULong ("recGames", 0);

  // Clamped on the way in too, so a corrupt or hand-edited NVS blob can never
  // leave the game in an unplayable state.
  cfgStartLen     = clampU8 (prefs.getUChar ("cStart", DEF_START_LEN),
                             LIM_START_MIN, LIM_START_MAX);
  cfgShowOnMs     = clampU16(prefs.getUShort("cOn",    DEF_SHOW_ON_MS),
                             LIM_ON_MIN, LIM_ON_MAX);
  cfgShowGapMs    = clampU16(prefs.getUShort("cGap",   DEF_SHOW_GAP_MS),
                             LIM_GAP_MIN, LIM_GAP_MAX);
  cfgPressTimeout = clampU16(prefs.getUShort("cTo",    DEF_PRESS_TIMEOUT),
                             LIM_TO_MIN, LIM_TO_MAX);

  Serial.printf("[NVS ] records: level=%u avg=%ums games=%lu\n",
                g_recLevel, g_recAvgMs, (unsigned long)g_recGames);
  Serial.printf("[NVS ] config : start=%u on=%ums gap=%ums timeout=%ums\n",
                cfgStartLen, cfgShowOnMs, cfgShowGapMs, cfgPressTimeout);
}

static void storageSaveConfig() {
  prefs.putUChar ("cStart", cfgStartLen);
  prefs.putUShort("cOn",    cfgShowOnMs);
  prefs.putUShort("cGap",   cfgShowGapMs);
  prefs.putUShort("cTo",    cfgPressTimeout);
}

static void storageSaveRecords() {
  prefs.putUShort("recLvl",   g_recLevel);
  prefs.putUShort("recAvg",   g_recAvgMs);
  prefs.putULong ("recTot",   g_recTotalMs);
  prefs.putULong ("recGames", g_recGames);
}

static void storageClearRecords() {
  g_recLevel = 0; g_recAvgMs = 0; g_recTotalMs = 0; g_recGames = 0;
  storageSaveRecords();
  Serial.println("[NVS ] all-time records cleared");
}

/* =============================================================================
   SECTION 5 - GAME LOGIC HELPERS
   ============================================================================= */

static void histPush(uint16_t level, uint32_t totalMs, uint16_t avgMs, bool ok) {
  if (g_histCount < HIST_MAX) g_histCount++;
  for (int8_t i = (int8_t)g_histCount - 1; i > 0; i--) g_hist[i] = g_hist[i - 1];
  g_hist[0].level   = level;
  g_hist[0].totalMs = totalMs;
  g_hist[0].avgMs   = avgMs;
  g_hist[0].ok      = ok;
  g_histRev++;
}

static void statsReset() {
  g_histCount    = 0;
  g_histRev++;
  g_roundNumber  = 0;
  g_gamesPlayed  = 0;
  g_bestLevel    = 0;
  g_bestAvgMs    = 0;
  g_bestTotalMs  = 0;
  g_lastTotalMs  = 0;
  g_lastAvgMs    = 0;
  g_reactCount   = 0;
  g_lastResult   = "-";
}

static uint16_t showOnMs() {
  // Playback accelerates as the sequence grows, but never below the floor.
  // If the user has already dialled the base below the floor, respect their choice.
  uint16_t floorMs = (cfgShowOnMs < SHOW_ON_MS_MIN) ? cfgShowOnMs : SHOW_ON_MS_MIN;
  uint16_t extra   = (g_seqLen > cfgStartLen) ? (uint16_t)(g_seqLen - cfgStartLen) : 0;
  uint32_t decay   = (uint32_t)extra * SHOW_ON_DECAY;
  uint32_t d = (decay >= cfgShowOnMs) ? floorMs : (uint32_t)cfgShowOnMs - decay;
  if (d < floorMs) d = floorMs;
  return (uint16_t)d;
}

static void sequenceGenerate(bool append) {
  if (append && g_seqLen > 0 && g_seqLen <= MAX_LEN) {
    g_seq[g_seqLen - 1] = (uint8_t)random(NUM_BTN);   // only the new tail step
  } else {
    for (uint8_t i = 0; i < g_seqLen; i++) g_seq[i] = (uint8_t)random(NUM_BTN);
  }
}

static void setState(GameState s) {
  g_state = s;
  g_stateStart = millis();
}

// Build the PATTERN_SHOW cue directly into the engine buffer and start it.
static void startPatternPlayback() {
  uint16_t on = showOnMs();
  uint8_t n = 0;
  for (uint8_t i = 0; i < g_seqLen && n + 2 <= CUE_MAX; i++) {
    g_cue[n].freq = NOTE_HZ[g_seq[i]];
    g_cue[n].dur  = on;
    g_cue[n].led  = (int8_t)g_seq[i];
    n++;
    g_cue[n].freq = 0;
    g_cue[n].dur  = cfgShowGapMs;
    g_cue[n].led  = LED_NONE;
    n++;
  }
  cueStart(n);
}

static void pressFeedback(uint8_t idx) {
  Step s[1];
  s[0].freq = NOTE_HZ[idx];
  s[0].dur  = FEEDBACK_MS;
  s[0].led  = (int8_t)idx;
  cuePlay(s, 1);
}

static void gameStart() {
  g_seqLen      = cfgStartLen;
  g_roundNumber = 1;
  g_inputIdx    = 0;
  g_reactCount  = 0;
  g_lastTotalMs = 0;
  g_lastAvgMs   = 0;
  g_lastResult  = "-";
  g_gamesPlayed++;
  g_recGames++;
  prefs.putULong("recGames", g_recGames);
  sequenceGenerate(false);
  buttonsClearEvents();
  cueStop();
  setState(S_LEADIN);
  Serial.printf("[GAME] start  level=%u\n", g_seqLen);
}

static void roundSucceed() {
  g_lastTotalMs = (uint32_t)(millis() - g_roundStart);
  g_lastAvgMs   = (uint16_t)(g_seqLen ? (g_lastTotalMs / g_seqLen) : 0);
  g_lastResult  = "CORRECT";

  // --- session bests ---
  if (g_seqLen > g_bestLevel) g_bestLevel = g_seqLen;
  if (g_bestAvgMs == 0 || g_lastAvgMs < g_bestAvgMs) {
    g_bestAvgMs   = g_lastAvgMs;
    g_bestTotalMs = g_lastTotalMs;
  }

  // --- all-time records (persisted to NVS only when actually beaten) ---
  bool newRecord = false;
  if (g_seqLen > g_recLevel) { g_recLevel = g_seqLen; newRecord = true; }
  if (g_lastAvgMs > 0 && (g_recAvgMs == 0 || g_lastAvgMs < g_recAvgMs)) {
    g_recAvgMs   = g_lastAvgMs;
    g_recTotalMs = g_lastTotalMs;
    newRecord    = true;
  }
  if (newRecord) {
    storageSaveRecords();
    Serial.printf("[NVS ] NEW RECORD  level=%u avg=%ums\n", g_recLevel, g_recAvgMs);
  }

  histPush(g_seqLen, g_lastTotalMs, g_lastAvgMs, true);

  Serial.printf("[GAME] CORRECT level=%u total=%lums avg=%ums\n",
                g_seqLen, (unsigned long)g_lastTotalMs, g_lastAvgMs);

  buttonsClearEvents();
  cuePlay(MELODY_WIN, sizeof(MELODY_WIN) / sizeof(MELODY_WIN[0]));
  setState(S_SUCCESS);
}

static void roundFail(const char *why) {
  g_lastTotalMs = (uint32_t)(millis() - g_roundStart);
  g_lastAvgMs   = (uint16_t)(g_inputIdx ? (g_lastTotalMs / g_inputIdx) : 0);
  g_lastResult  = why;

  histPush(g_seqLen, g_lastTotalMs, g_lastAvgMs, false);

  Serial.printf("[GAME] %s  level=%u at step %u\n", why, g_seqLen, g_inputIdx);

  buttonsClearEvents();
  cuePlay(MELODY_FAIL, sizeof(MELODY_FAIL) / sizeof(MELODY_FAIL[0]));
  setState(S_FAIL);
}

/* =============================================================================
   SECTION 6 - THE FINITE STATE MACHINE
   ============================================================================= */

static void fsmUpdate() {
  uint32_t now = millis();

  switch (g_state) {

    // ---------------------------------------------------------------- IDLE ---
    case S_IDLE: {
      // signed difference keeps this correct across the 49-day millis() rollover
      if ((int32_t)(now - g_lockUntil) < 0) { buttonsClearEvents(); break; }
      if (buttonsTakePress() >= 0) gameStart();
      break;
    }

    // -------------------------------------------------------------- LEADIN ---
    case S_LEADIN: {
      buttonsClearEvents();                       // ignore mashing before the show
      if ((uint32_t)(now - g_stateStart) >= SHOW_LEAD_IN_MS) {
        startPatternPlayback();
        setState(S_SHOW);
      }
      break;
    }

    // ------------------------------------------------- PATTERN_SHOW state ---
    case S_SHOW: {
      buttonsClearEvents();                       // presses during playback ignored
      if (!cueBusy()) {
        g_inputIdx   = 0;
        g_reactCount = 0;
        g_roundStart = millis();
        g_lastPress  = g_roundStart;
        setState(S_INPUT);
        Serial.printf("[GAME] your turn - %u steps\n", g_seqLen);
      }
      break;
    }

    // -------------------------------------------------- USER_INPUT state ---
    case S_INPUT: {
      if ((uint32_t)(now - g_lastPress) > cfgPressTimeout) {
        roundFail("TIMEOUT");
        break;
      }
      int8_t p = buttonsTakePress();
      if (p < 0) break;

      uint32_t rt = (uint32_t)(now - g_lastPress);
      if (rt > 65535UL) rt = 65535UL;
      if (g_reactCount < MAX_LEN) g_react[g_reactCount++] = (uint16_t)rt;
      g_lastPress = now;

      pressFeedback((uint8_t)p);

      if ((uint8_t)p == g_seq[g_inputIdx]) {
        g_inputIdx++;
        if (g_inputIdx >= g_seqLen) roundSucceed();
      } else {
        roundFail("WRONG");
      }
      break;
    }

    // -------------------------------------------- EVALUATION / correct ---
    case S_SUCCESS: {
      buttonsClearEvents();
      if (cueBusy()) break;
      if (g_seqLen < MAX_LEN) {
        g_seqLen++;
        sequenceGenerate(APPEND_MODE ? true : false);
      } else {
        sequenceGenerate(false);                  // cap reached - reshuffle
      }
      g_roundNumber++;
      setState(S_LEADIN);
      break;
    }

    // ------------------------------------------------ EVALUATION / fail ---
    case S_FAIL: {
      buttonsClearEvents();
      if (cueBusy()) break;
      g_seqLen    = cfgStartLen;                  // reset difficulty
      g_inputIdx  = 0;
      g_lockUntil = millis() + RESTART_LOCK_MS;   // stop an instant re-trigger
      setState(S_IDLE);
      Serial.println("[GAME] back to IDLE");
      break;
    }
  }

  g_lastLed = cueBusy() ? cueCurrentLed() : LED_NONE;
}

/* =============================================================================
   SECTION 7 - WEB SERVER
   ============================================================================= */

static WebServer server(80);

static void handleRoot() {
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html", INDEX_HTML);
}

// Live total time: counts up while the player is tracing, freezes afterwards.
static uint32_t liveTotalMs() {
  if (g_state == S_INPUT) return (uint32_t)(millis() - g_roundStart);
  return g_lastTotalMs;
}

static uint16_t liveAvgMs() {
  if (g_state == S_INPUT) {
    if (g_inputIdx == 0) return 0;
    return (uint16_t)(liveTotalMs() / g_inputIdx);
  }
  return g_lastAvgMs;
}

static uint16_t timeLeftMs() {
  if (g_state != S_INPUT) return 0;
  uint32_t used = (uint32_t)(millis() - g_lastPress);
  return (used >= cfgPressTimeout) ? 0 : (uint16_t)(cfgPressTimeout - used);
}

static void handleState() {
  // The client sends ?h=<rev>; we only re-send the history table when it changed.
  long clientRev = -1;
  if (server.hasArg("h")) clientRev = server.arg("h").toInt();

  String j;
  j.reserve(1400);

  j  = "{\"state\":";        j += (int)g_state;
  j += ",\"stateName\":\"";  j += STATE_NAME[g_state];      j += "\"";
  j += ",\"level\":";        j += g_seqLen;
  j += ",\"progress\":";     j += g_inputIdx;
  j += ",\"round\":";        j += g_roundNumber;
  j += ",\"games\":";        j += g_gamesPlayed;
  j += ",\"totalMs\":";      j += liveTotalMs();
  j += ",\"avgMs\":";        j += liveAvgMs();
  j += ",\"bestAvgMs\":";    j += g_bestAvgMs;
  j += ",\"bestTotalMs\":";  j += g_bestTotalMs;
  j += ",\"bestLevel\":";    j += g_bestLevel;
  j += ",\"lastResult\":\""; j += g_lastResult;            j += "\"";
  j += ",\"timeoutMs\":";    j += cfgPressTimeout;
  j += ",\"timeLeftMs\":";   j += timeLeftMs();
  j += ",\"lit\":";          j += (int)g_lastLed;
  j += ",\"nBtn\":";         j += NUM_BTN;
  j += ",\"upSec\":";        j += (millis() / 1000UL);

  // all-time records, restored from NVS flash on every boot
  j += ",\"recLevel\":";     j += g_recLevel;
  j += ",\"recAvgMs\":";     j += g_recAvgMs;
  j += ",\"recTotalMs\":";   j += g_recTotalMs;
  j += ",\"recGames\":";     j += g_recGames;

  // live difficulty settings (also persisted)
  j += ",\"cfg\":{\"start\":"; j += cfgStartLen;
  j += ",\"on\":";             j += cfgShowOnMs;
  j += ",\"gap\":";            j += cfgShowGapMs;
  j += ",\"to\":";             j += cfgPressTimeout;
  j += "},\"cfgRev\":";        j += g_cfgRev;

  // last round's individual reaction times
  j += ",\"rt\":[";
  for (uint8_t i = 0; i < g_reactCount; i++) {
    if (i) j += ',';
    j += g_react[i];
  }
  j += ']';

  j += ",\"histRev\":"; j += g_histRev;
  if (clientRev != (long)g_histRev) {
    j += ",\"hist\":[";
    for (uint8_t i = 0; i < g_histCount; i++) {
      if (i) j += ',';
      j += "{\"r\":";  j += g_hist[i].level;
      j += ",\"t\":";  j += g_hist[i].totalMs;
      j += ",\"a\":";  j += g_hist[i].avgMs;
      j += ",\"k\":";  j += (g_hist[i].ok ? 1 : 0);
      j += '}';
    }
    j += ']';
  }
  j += '}';

  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", j);
}

static void handleStart() {
  if (g_state == S_IDLE) {
    g_lockUntil = 0;
    gameStart();
    server.send(200, "application/json", "{\"ok\":1,\"msg\":\"started\"}");
  } else {
    server.send(200, "application/json", "{\"ok\":0,\"msg\":\"already running\"}");
  }
}

static void handleAbort() {
  cueStop();
  buttonsClearEvents();
  g_seqLen    = cfgStartLen;
  g_inputIdx  = 0;
  g_lockUntil = millis() + RESTART_LOCK_MS;
  setState(S_IDLE);
  server.send(200, "application/json", "{\"ok\":1,\"msg\":\"aborted\"}");
}

static void handleReset() {
  statsReset();
  server.send(200, "application/json", "{\"ok\":1,\"msg\":\"session stats cleared\"}");
}

static void handleClearRecords() {
  storageClearRecords();
  server.send(200, "application/json", "{\"ok\":1,\"msg\":\"all-time records cleared\"}");
}

/* Difficulty selector.
     GET /api/config                         -> just echoes the current values
     GET /api/config?start=4&on=380&gap=120&to=4000
     GET /api/config?defaults=1              -> restore factory defaults
   Every argument is optional and clamped server-side, so a hand-typed URL can
   never push the game into an unplayable state. Changes take effect on the next
   round; they are written to NVS immediately.                                */
static void handleConfig() {
  bool changed = false;

  if (server.hasArg("defaults")) {
    cfgStartLen     = DEF_START_LEN;
    cfgShowOnMs     = DEF_SHOW_ON_MS;
    cfgShowGapMs    = DEF_SHOW_GAP_MS;
    cfgPressTimeout = DEF_PRESS_TIMEOUT;
    changed = true;
  } else {
    if (server.hasArg("start")) {
      cfgStartLen = clampU8(server.arg("start").toInt(),
                            LIM_START_MIN, LIM_START_MAX);
      changed = true;
    }
    if (server.hasArg("on")) {
      cfgShowOnMs = clampU16(server.arg("on").toInt(), LIM_ON_MIN, LIM_ON_MAX);
      changed = true;
    }
    if (server.hasArg("gap")) {
      cfgShowGapMs = clampU16(server.arg("gap").toInt(), LIM_GAP_MIN, LIM_GAP_MAX);
      changed = true;
    }
    if (server.hasArg("to")) {
      cfgPressTimeout = clampU16(server.arg("to").toInt(), LIM_TO_MIN, LIM_TO_MAX);
      changed = true;
    }
  }

  if (changed) {
    if (cfgStartLen > MAX_LEN) cfgStartLen = MAX_LEN;
    storageSaveConfig();
    g_cfgRev++;
    if (g_state == S_IDLE) g_seqLen = cfgStartLen;   // reflect it immediately
    Serial.printf("[CFG ] start=%u on=%ums gap=%ums timeout=%ums\n",
                  cfgStartLen, cfgShowOnMs, cfgShowGapMs, cfgPressTimeout);
  }

  String j = "{\"ok\":1,\"start\":";
  j += cfgStartLen;
  j += ",\"on\":";  j += cfgShowOnMs;
  j += ",\"gap\":"; j += cfgShowGapMs;
  j += ",\"to\":";  j += cfgPressTimeout;
  j += ",\"cfgRev\":"; j += g_cfgRev;
  j += '}';
  server.send(200, "application/json", j);
}

static void handleNotFound() {
  server.sendHeader("Location", "/", true);
  server.send(302, "text/plain", "");
}

static void netInit() {
  IPAddress ip;

#if USE_ACCESS_POINT
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  delay(120);                       // startup only - lets the AP settle
  ip = WiFi.softAPIP();
  Serial.printf("[WIFI] AP  SSID=\"%s\"  PASS=\"%s\"\n", AP_SSID, AP_PASS);
#else
  WiFi.mode(WIFI_STA);
  WiFi.begin(STA_SSID, STA_PASS);
  Serial.printf("[WIFI] joining \"%s\" ", STA_SSID);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) {
    delay(250);                     // startup only
    Serial.print('.');
  }
  Serial.println();
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[WIFI] join failed - falling back to Access Point mode");
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASS);
    delay(120);
    ip = WiFi.softAPIP();
  } else {
    ip = WiFi.localIP();
    if (MDNS.begin(MDNS_HOST)) {
      MDNS.addService("http", "tcp", 80);
      Serial.printf("[WIFI] mDNS ready: http://%s.local\n", MDNS_HOST);
    }
  }
#endif

  Serial.print("[WEB ] dashboard: http://");
  Serial.println(ip);

  server.on("/",            HTTP_GET, handleRoot);
  server.on("/api/state",   HTTP_GET, handleState);
  server.on("/api/start",   HTTP_GET, handleStart);
  server.on("/api/abort",   HTTP_GET, handleAbort);
  server.on("/api/reset",   HTTP_GET, handleReset);
  server.on("/api/config",  HTTP_GET, handleConfig);
  server.on("/api/records/clear", HTTP_GET, handleClearRecords);
  server.onNotFound(handleNotFound);
  server.begin();
}

/* =============================================================================
   SECTION 8 - SETUP / LOOP
   ============================================================================= */

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n\n=== 7-Button Pattern & Reaction Arcade ===");

  // Neon outputs first, driven LOW immediately so nothing lights during boot.
  for (uint8_t i = 0; i < NUM_BTN; i++) {
    pinMode(NEON_PIN[i], OUTPUT);
    digitalWrite(NEON_PIN[i], NEON_OFF);
  }

  buttonsInit();
  audioInit();

  storageLoad();          // restore records + difficulty settings from NVS
  g_seqLen = cfgStartLen;

  // esp_random() is a true hardware RNG - seeds differently on every power-up.
  randomSeed(esp_random());

  netInit();

  cuePlay(MELODY_BOOT, sizeof(MELODY_BOOT) / sizeof(MELODY_BOOT[0]));
  setState(S_IDLE);
  Serial.println("[GAME] IDLE - press any button to start");
}

void loop() {
  server.handleClient();   // ~microseconds when idle
  buttonsUpdate();
  cueUpdate();
  fsmUpdate();
}
