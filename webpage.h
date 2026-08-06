/* =============================================================================
   webpage.h - Dashboard UI stored in ESP32 flash (PROGMEM)

   Served by handleRoot() with server.send_P(). Self-contained: no CDN, no
   external fonts, no frameworks - the ESP32 access point has no internet.
   Talks to the firmware over one JSON endpoint: GET /api/state
   ============================================================================= */

#ifndef WEBPAGE_H
#define WEBPAGE_H

#include <pgmspace.h>

static const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#0a0d14">
<title>ESP32 Arcade - Pattern &amp; Reaction</title>
<style>
  :root{
    --bg:#080b11; --bg2:#0e1420; --card:#121a28; --card2:#16203040;
    --line:#22304a; --txt:#e7eef8; --dim:#8296b4; --dim2:#5f7290;
    --cyan:#22d3ee; --green:#34d399; --amber:#fbbf24; --red:#f87171;
    --violet:#a78bfa; --shadow:0 8px 28px rgba(0,0,0,.45);
  }
  *{box-sizing:border-box;margin:0;padding:0}
  body{
    background:
      radial-gradient(1100px 520px at 12% -12%, #16233a 0%, transparent 60%),
      radial-gradient(900px 460px at 100% 0%, #1a1633 0%, transparent 55%),
      var(--bg);
    color:var(--txt); min-height:100vh; padding:18px 14px 44px;
    font:15px/1.5 ui-sans-serif,system-ui,"Segoe UI",Roboto,Helvetica,Arial,sans-serif;
    -webkit-font-smoothing:antialiased;
  }
  .wrap{max-width:1080px;margin:0 auto}

  /* ---------- header ---------- */
  header{display:flex;align-items:center;gap:14px;flex-wrap:wrap;margin-bottom:20px}
  .logo{
    width:46px;height:46px;border-radius:13px;flex:none;display:grid;place-items:center;
    background:linear-gradient(145deg,#22d3ee,#6366f1);color:#04101a;
    font-size:23px;box-shadow:0 0 26px #22d3ee5c;
  }
  h1{font-size:19px;font-weight:700;letter-spacing:.2px}
  .sub{font-size:12px;color:var(--dim);letter-spacing:.5px;text-transform:uppercase}
  .link{margin-left:auto;display:flex;align-items:center;gap:8px;
        font-size:12.5px;color:var(--dim);
        background:var(--card);border:1px solid var(--line);
        padding:7px 13px;border-radius:999px}
  .dot{width:8px;height:8px;border-radius:50%;background:var(--green);
       box-shadow:0 0 9px var(--green);transition:.3s}
  .dot.off{background:var(--red);box-shadow:0 0 9px var(--red)}

  /* ---------- cards ---------- */
  .card{
    background:linear-gradient(180deg,#131c2c,#101725);
    border:1px solid var(--line);border-radius:16px;padding:18px;
    box-shadow:var(--shadow);margin-bottom:16px;
  }
  .card h2{font-size:11.5px;font-weight:700;letter-spacing:1.6px;
           text-transform:uppercase;color:var(--dim2);margin-bottom:14px}

  /* ---------- status hero ---------- */
  .hero{display:flex;align-items:center;gap:20px;flex-wrap:wrap}
  .badge{
    font-size:26px;font-weight:800;letter-spacing:1.5px;padding:14px 26px;
    border-radius:14px;border:1px solid;white-space:nowrap;transition:.25s;
  }
  .b-idle {color:var(--dim);  border-color:#2b3a55; background:#151d2c}
  .b-show {color:var(--amber);border-color:#5b451080;background:#2a200a;
           box-shadow:0 0 30px #fbbf2426}
  .b-play {color:var(--cyan); border-color:#0e5c6c;  background:#062630;
           box-shadow:0 0 30px #22d3ee2e}
  .b-ok   {color:var(--green);border-color:#125c46;  background:#062a20;
           box-shadow:0 0 32px #34d39933}
  .b-fail {color:var(--red);  border-color:#6b2230;  background:#2a0d13;
           box-shadow:0 0 32px #f8717133}
  .heroInfo{flex:1;min-width:210px}
  .heroInfo .big{font-size:15px;color:var(--txt);margin-bottom:9px}
  .heroInfo .big b{color:var(--cyan);font-size:19px}
  .bar{height:9px;border-radius:99px;background:#0b1220;
       border:1px solid #1e2b41;overflow:hidden}
  .bar>i{display:block;height:100%;width:0;border-radius:99px;
         background:linear-gradient(90deg,#22d3ee,#34d399);transition:width .18s}
  .barTxt{display:flex;justify-content:space-between;
          font-size:11.5px;color:var(--dim2);margin-top:7px}

  /* ---------- stat grid ---------- */
  .grid{display:grid;gap:12px;grid-template-columns:repeat(auto-fit,minmax(158px,1fr))}
  .stat{background:#0d1524;border:1px solid var(--line);border-radius:13px;padding:14px}
  .stat .k{font-size:10.5px;letter-spacing:1.2px;text-transform:uppercase;
           color:var(--dim2);margin-bottom:7px}
  .stat .v{font-size:27px;font-weight:750;line-height:1.1;
           font-variant-numeric:tabular-nums}
  .stat .u{font-size:12px;color:var(--dim2);font-weight:500;margin-left:3px}
  .c-cyan{color:var(--cyan)} .c-green{color:var(--green)}
  .c-amber{color:var(--amber)} .c-violet{color:var(--violet)}

  /* ---------- neon mirror ---------- */
  .pads{display:flex;gap:14px;flex-wrap:wrap;justify-content:center;padding:6px 0 2px}
  .pad{width:64px;text-align:center}
  .pad .lamp{
    width:64px;height:64px;border-radius:50%;
    background:#0c1220;border:2px solid #22304a;
    display:grid;place-items:center;font-size:19px;font-weight:800;color:#33456a;
    transition:background .06s,box-shadow .06s,border-color .06s,transform .06s;
  }
  .pad.on .lamp{transform:scale(1.07)}
  .pad .hz{font-size:10.5px;color:var(--dim2);margin-top:6px;
           font-variant-numeric:tabular-nums}

  /* ---------- reaction chips ---------- */
  .chips{display:flex;gap:7px;flex-wrap:wrap}
  .chip{font-size:12px;font-variant-numeric:tabular-nums;padding:5px 10px;
        border-radius:8px;background:#0d1524;border:1px solid var(--line);
        color:var(--dim)}
  .chip b{color:var(--cyan);font-weight:700}
  .empty{color:var(--dim2);font-size:13px;font-style:italic}

  /* ---------- table ---------- */
  .tblWrap{overflow-x:auto;-webkit-overflow-scrolling:touch}
  table{width:100%;border-collapse:collapse;min-width:430px}
  th{font-size:10.5px;letter-spacing:1.2px;text-transform:uppercase;
     color:var(--dim2);text-align:left;padding:0 10px 9px;font-weight:700}
  td{padding:10px;border-top:1px solid #1b2740;font-size:13.5px;
     font-variant-numeric:tabular-nums}
  tbody tr:hover{background:#ffffff06}
  .tag{display:inline-block;font-size:10.5px;font-weight:700;letter-spacing:.8px;
       padding:3.5px 10px;border-radius:99px;border:1px solid}
  .t-ok  {color:var(--green);border-color:#125c46;background:#062a20}
  .t-bad {color:var(--red);  border-color:#6b2230;background:#2a0d13}

  /* ---------- buttons ---------- */
  .row{display:flex;gap:10px;flex-wrap:wrap}
  button{
    font:inherit;font-weight:650;font-size:13.5px;cursor:pointer;
    padding:11px 20px;border-radius:11px;border:1px solid var(--line);
    background:#16203a;color:var(--txt);transition:.16s;
  }
  button:hover{border-color:#38507a;background:#1c2a48;transform:translateY(-1px)}
  button:active{transform:translateY(0)}
  button:disabled{opacity:.38;cursor:not-allowed;transform:none}
  .primary{background:linear-gradient(145deg,#22d3ee,#4f7cf7);
           border-color:transparent;color:#04121c}
  .primary:hover{filter:brightness(1.09);background:linear-gradient(145deg,#22d3ee,#4f7cf7)}
  .danger{color:var(--red);border-color:#5a2130;background:#22101700}
  .danger:hover{background:#2a0d13;border-color:#7a2c3f}
  footer{text-align:center;color:var(--dim2);font-size:11.5px;margin-top:22px}

  /* ---------- difficulty sliders ---------- */
  .sliders{display:grid;gap:16px;grid-template-columns:repeat(auto-fit,minmax(250px,1fr))}
  .sl{display:block;background:#0d1524;border:1px solid var(--line);
      border-radius:13px;padding:13px 15px 11px}
  .sk{display:block;font-size:12.5px;color:var(--dim);margin-bottom:11px}
  .sk b{color:var(--cyan);font-size:15px;font-weight:750;
        font-variant-numeric:tabular-nums;margin-left:3px}
  .sr{display:flex;justify-content:space-between;margin-top:7px}
  .sr i{font-style:normal;font-size:10.5px;color:var(--dim2)}
  input[type=range]{
    -webkit-appearance:none;appearance:none;width:100%;height:6px;border-radius:99px;
    background:linear-gradient(90deg,#22d3ee,#4f7cf7);outline:none;cursor:pointer;
  }
  input[type=range]::-webkit-slider-thumb{
    -webkit-appearance:none;appearance:none;width:20px;height:20px;border-radius:50%;
    background:#e7eef8;border:3px solid #101725;box-shadow:0 0 10px #22d3ee99;cursor:pointer;
  }
  input[type=range]::-moz-range-thumb{
    width:16px;height:16px;border-radius:50%;background:#e7eef8;
    border:3px solid #101725;box-shadow:0 0 10px #22d3ee99;cursor:pointer;
  }
  .saveMsg{align-self:center;font-size:12.5px;color:var(--green);opacity:0;transition:.3s}
  .saveMsg.show{opacity:1}

  @media(max-width:560px){
    .badge{font-size:20px;padding:12px 18px}
    .pad,.pad .lamp{width:52px}
    .pad .lamp{height:52px;font-size:16px}
    .stat .v{font-size:23px}
  }
</style>
</head>
<body>
<div class="wrap">

  <header>
    <div class="logo">&#9670;</div>
    <div>
      <h1>Pattern Recognition &amp; Reaction Time Arcade</h1>
      <div class="sub">ESP32 &middot; 7 Channel &middot; 12V Neon</div>
    </div>
    <div class="link"><span class="dot" id="dot"></span><span id="conn">connecting</span></div>
  </header>

  <!-- ============ STATUS ============ -->
  <div class="card">
    <h2>Game Status</h2>
    <div class="hero">
      <div class="badge b-idle" id="badge">IDLE</div>
      <div class="heroInfo">
        <div class="big">Round <b id="round">0</b> &nbsp;&middot;&nbsp;
             Sequence length <b id="len">3</b></div>
        <div class="bar"><i id="bar"></i></div>
        <div class="barTxt">
          <span id="prog">0 / 3 correct</span>
          <span id="clock">&nbsp;</span>
        </div>
      </div>
    </div>
  </div>

  <!-- ============ LIVE STATS ============ -->
  <div class="card">
    <h2>Live Statistics</h2>
    <div class="grid">
      <div class="stat"><div class="k">Sequence Length</div>
        <div class="v c-violet" id="s_len">3</div></div>
      <div class="stat"><div class="k">Round Completion</div>
        <div class="v c-cyan"><span id="s_total">0</span><span class="u">ms</span></div></div>
      <div class="stat"><div class="k">Avg Reaction / Button</div>
        <div class="v c-cyan"><span id="s_avg">0</span><span class="u">ms</span></div></div>
      <div class="stat"><div class="k">Best Avg (session)</div>
        <div class="v c-green"><span id="s_best">--</span><span class="u">ms</span></div></div>
      <div class="stat"><div class="k">Best Sequence</div>
        <div class="v c-amber" id="s_lvl">--</div></div>
      <div class="stat"><div class="k">Last Result</div>
        <div class="v" id="s_res" style="font-size:19px;padding-top:6px">--</div></div>
    </div>
  </div>

  <!-- ============ ALL-TIME RECORDS (NVS flash) ============ -->
  <div class="card">
    <h2>All-Time Records &mdash; saved in flash, survives power-off</h2>
    <div class="grid">
      <div class="stat"><div class="k">Record Sequence</div>
        <div class="v c-amber" id="r_lvl">--</div></div>
      <div class="stat"><div class="k">Record Avg / Button</div>
        <div class="v c-green"><span id="r_avg">--</span><span class="u">ms</span></div></div>
      <div class="stat"><div class="k">That Round's Total</div>
        <div class="v c-green"><span id="r_tot">--</span><span class="u">ms</span></div></div>
      <div class="stat"><div class="k">Lifetime Games</div>
        <div class="v c-violet" id="r_gm">0</div></div>
    </div>
  </div>

  <!-- ============ NEON MIRROR ============ -->
  <div class="card">
    <h2>Neon Channel Mirror &mdash; live</h2>
    <div class="pads" id="pads"></div>
  </div>

  <!-- ============ PER-PRESS ============ -->
  <div class="card">
    <h2>Reaction Time Per Button &mdash; current round</h2>
    <div class="chips" id="chips"><span class="empty">No presses recorded yet.</span></div>
  </div>

  <!-- ============ DIFFICULTY ============ -->
  <div class="card">
    <h2>Difficulty &mdash; applied on the next round, stored in flash</h2>
    <div class="sliders">
      <label class="sl">
        <span class="sk">Starting sequence length <b id="v_start">3</b></span>
        <input type="range" id="c_start" min="1" max="12" step="1" value="3">
        <span class="sr"><i>1 &mdash; easy</i><i>12 &mdash; brutal</i></span>
      </label>
      <label class="sl">
        <span class="sk">Pattern step time <b id="v_on">420</b> ms</span>
        <input type="range" id="c_on" min="150" max="900" step="10" value="420">
        <span class="sr"><i>150 &mdash; fast</i><i>900 &mdash; slow</i></span>
      </label>
      <label class="sl">
        <span class="sk">Gap between steps <b id="v_gap">140</b> ms</span>
        <input type="range" id="c_gap" min="40" max="400" step="10" value="140">
        <span class="sr"><i>40</i><i>400</i></span>
      </label>
      <label class="sl">
        <span class="sk">Timeout per press <b id="v_to">5000</b> ms</span>
        <input type="range" id="c_to" min="1000" max="20000" step="250" value="5000">
        <span class="sr"><i>1 s &mdash; reflex</i><i>20 s &mdash; relaxed</i></span>
      </label>
    </div>
    <div class="row" style="margin-top:16px">
      <button class="primary" id="btnApply">&#10004;&nbsp; Apply &amp; Save</button>
      <button id="btnDefaults">&#8634;&nbsp; Factory Defaults</button>
      <span class="saveMsg" id="saveMsg"></span>
    </div>
  </div>

  <!-- ============ CONTROLS ============ -->
  <div class="card">
    <h2>Controls</h2>
    <div class="row">
      <button class="primary" id="btnStart">&#9654;&nbsp; Start Game</button>
      <button id="btnAbort">&#9632;&nbsp; Abort to Idle</button>
      <button class="danger" id="btnReset">&#10006;&nbsp; Clear Session Stats</button>
      <button class="danger" id="btnRec">&#9762;&nbsp; Wipe All-Time Records</button>
    </div>
  </div>

  <!-- ============ HISTORY ============ -->
  <div class="card">
    <h2>Attempt History</h2>
    <div class="tblWrap">
      <table>
        <thead><tr>
          <th>#</th><th>Seq. Length</th><th>Total Time</th>
          <th>Avg / Button</th><th>Result</th>
        </tr></thead>
        <tbody id="hist">
          <tr><td colspan="5" class="empty">No attempts logged yet.</td></tr>
        </tbody>
      </table>
    </div>
  </div>

  <footer>ESP32 DevKit V1 &middot; uptime <span id="up">0</span>s &middot;
          polling /api/state</footer>
</div>

<script>
"use strict";

/* ---- per-channel neon colours (hue spread across the 7 buttons) ---- */
var HUE = [188, 265, 320, 0, 34, 66, 140];
var HZ  = [262, 330, 392, 440, 523, 659, 784];
var N   = 7;

/* ---- build the mirror pads once ---- */
var padsEl = document.getElementById('pads');
var lamps  = [];
for (var i = 0; i < N; i++) {
  var d = document.createElement('div');
  d.className = 'pad';
  d.innerHTML = '<div class="lamp">' + (i + 1) + '</div>' +
                '<div class="hz">' + HZ[i] + ' Hz</div>';
  padsEl.appendChild(d);
  lamps.push(d);
}

function setLamp(i, on) {
  var pad  = lamps[i];
  var lamp = pad.firstElementChild;
  if (on) {
    pad.classList.add('on');
    lamp.style.background   = 'hsl(' + HUE[i] + ',95%,58%)';
    lamp.style.borderColor  = 'hsl(' + HUE[i] + ',95%,72%)';
    lamp.style.boxShadow    = '0 0 26px 5px hsl(' + HUE[i] + ',95%,58%)';
    lamp.style.color        = '#050b14';
  } else {
    pad.classList.remove('on');
    lamp.style.background   = '';
    lamp.style.borderColor  = '';
    lamp.style.boxShadow    = '';
    lamp.style.color        = '';
  }
}

/* ---- helpers ---- */
var $ = function (id) { return document.getElementById(id); };
function txt(id, v) { var e = $(id); if (e.textContent !== String(v)) e.textContent = v; }

var BADGE = {
  0: ['IDLE',      'b-idle'],
  1: ['GET READY', 'b-show'],
  2: ['PATTERN',   'b-show'],
  3: ['PLAYING',   'b-play'],
  4: ['SUCCESS',   'b-ok'  ],
  5: ['GAME OVER', 'b-fail']
};

var histRev = -1;

/* ---- difficulty sliders ------------------------------------------------------
   The poll runs 4-5 times a second, so we must NOT stamp server values over a
   slider the user is dragging. We only adopt the server's config when its
   cfgRev changes (i.e. someone actually applied a change, possibly from another
   phone) - and never while this browser has unsaved edits.                    */
var CFG = [
  { id: 'start', el: 'c_start', lbl: 'v_start' },
  { id: 'on',    el: 'c_on',    lbl: 'v_on'    },
  { id: 'gap',   el: 'c_gap',   lbl: 'v_gap'   },
  { id: 'to',    el: 'c_to',    lbl: 'v_to'    }
];
var cfgRev = -1, cfgDirty = false;

function cfgLabels() {
  for (var i = 0; i < CFG.length; i++)
    $(CFG[i].lbl).textContent = $(CFG[i].el).value;
}
function cfgAdopt(c) {
  for (var i = 0; i < CFG.length; i++) $(CFG[i].el).value = c[CFG[i].id];
  cfgLabels();
  cfgDirty = false;
  $('btnApply').textContent = '\u2714  Apply & Save';
}
for (var ci = 0; ci < CFG.length; ci++) {
  $(CFG[ci].el).oninput = function () {
    cfgLabels();
    cfgDirty = true;
    $('btnApply').textContent = '\u2714  Apply & Save *';
  };
}

function flash(msg) {
  var m = $('saveMsg');
  m.textContent = msg;
  m.classList.add('show');
  setTimeout(function () { m.classList.remove('show'); }, 2200);
}

function cfgSend(query) {
  fetch('/api/config' + query, { cache: 'no-store' })
    .then(function (r) { return r.json(); })
    .then(function (c) { cfgRev = c.cfgRev; cfgAdopt(c); flash('Saved to flash'); })
    .catch(function () { flash('Save failed'); });
}

$('btnApply').onclick = function () {
  cfgSend('?start=' + $('c_start').value + '&on=' + $('c_on').value +
          '&gap='  + $('c_gap').value   + '&to=' + $('c_to').value);
};
$('btnDefaults').onclick = function () { cfgSend('?defaults=1'); };

function render(d) {
  /* status badge */
  var b  = BADGE[d.state] || ['?', 'b-idle'];
  var el = $('badge');
  if (el.textContent !== b[0]) { el.textContent = b[0]; el.className = 'badge ' + b[1]; }

  txt('round', d.round);
  txt('len',   d.level);

  /* progress bar */
  var pct = d.level ? (d.progress / d.level * 100) : 0;
  $('bar').style.width = pct.toFixed(1) + '%';
  txt('prog', d.progress + ' / ' + d.level + ' correct');
  txt('clock', d.state === 3
        ? 'timeout in ' + (d.timeLeftMs / 1000).toFixed(1) + ' s'
        : ' ');

  /* stat cards */
  txt('s_len',   d.level);
  txt('s_total', d.totalMs);
  txt('s_avg',   d.avgMs);
  txt('s_best',  d.bestAvgMs ? d.bestAvgMs : '--');
  txt('s_lvl',   d.bestLevel ? d.bestLevel : '--');

  /* all-time records from NVS flash */
  txt('r_lvl', d.recLevel   ? d.recLevel   : '--');
  txt('r_avg', d.recAvgMs   ? d.recAvgMs   : '--');
  txt('r_tot', d.recTotalMs ? d.recTotalMs : '--');
  txt('r_gm',  d.recGames);

  /* difficulty sliders - adopt only on a genuine remote change */
  if (d.cfg && d.cfgRev !== cfgRev && !cfgDirty) {
    cfgRev = d.cfgRev;
    cfgAdopt(d.cfg);
  }

  var r = $('s_res');
  r.textContent = d.lastResult;
  r.className   = 'v ' + (d.lastResult === 'CORRECT' ? 'c-green'
                        : d.lastResult === '-'       ? '' : 'c-amber');
  r.style.color = (d.lastResult === 'WRONG' || d.lastResult === 'TIMEOUT')
                  ? 'var(--red)' : '';

  /* neon mirror: lit = -1 none, 0..6 one channel, 7 all */
  for (var i = 0; i < N; i++) setLamp(i, d.lit === 7 || d.lit === i);

  /* per-press reaction chips */
  var c = $('chips');
  if (d.rt && d.rt.length) {
    var h = '';
    for (var k = 0; k < d.rt.length; k++)
      h += '<span class="chip">#' + (k + 1) + ' <b>' + d.rt[k] + '</b> ms</span>';
    c.innerHTML = h;
  } else if (c.children.length !== 1 || c.firstElementChild.className !== 'empty') {
    c.innerHTML = '<span class="empty">No presses recorded yet.</span>';
  }

  /* controls */
  $('btnStart').disabled = (d.state !== 0);
  $('btnAbort').disabled = (d.state === 0);

  txt('up', d.upSec);

  /* history table - only redrawn when the firmware bumps histRev */
  if (d.hist) {
    histRev = d.histRev;
    var t = $('hist');
    if (!d.hist.length) {
      t.innerHTML = '<tr><td colspan="5" class="empty">No attempts logged yet.</td></tr>';
    } else {
      var rows = '', n = d.hist.length;
      for (var j = 0; j < n; j++) {
        var e = d.hist[j];
        rows += '<tr><td style="color:var(--dim2)">' + (n - j) + '</td>' +
                '<td><b>' + e.r + '</b></td>' +
                '<td>' + e.t + ' <span style="color:var(--dim2)">ms</span></td>' +
                '<td>' + e.a + ' <span style="color:var(--dim2)">ms</span></td>' +
                '<td><span class="tag ' + (e.k ? 't-ok">CORRECT' : 't-bad">FAILED') +
                '</span></td></tr>';
      }
      t.innerHTML = rows;
    }
  }
}

/* ---- connection indicator ---- */
var fails = 0;
function online(ok) {
  if (ok) { fails = 0; $('dot').classList.remove('off'); $('conn').textContent = 'connected'; }
  else if (++fails >= 3) { $('dot').classList.add('off'); $('conn').textContent = 'offline'; }
}

/* ---- polling loop (sequential, so slow responses never pile up) ---- */
function poll() {
  fetch('/api/state?h=' + histRev, { cache: 'no-store' })
    .then(function (r) { return r.json(); })
    .then(function (d) { render(d); online(true); })
    .catch(function () { online(false); })
    .then(function () { setTimeout(poll, 220); });
}
poll();

/* ---- control buttons ---- */
function cmd(path) {
  fetch(path, { cache: 'no-store' }).then(function () { histRev = -1; });
}
$('btnStart').onclick = function () { cmd('/api/start'); };
$('btnAbort').onclick = function () { cmd('/api/abort'); };
$('btnReset').onclick = function () {
  if (confirm('Clear all session statistics and history?')) cmd('/api/reset');
};
$('btnRec').onclick = function () {
  if (confirm('Permanently erase the all-time records stored in flash?\n' +
              'This cannot be undone.')) cmd('/api/records/clear');
};
</script>
</body>
</html>
)rawliteral";

#endif  // WEBPAGE_H
