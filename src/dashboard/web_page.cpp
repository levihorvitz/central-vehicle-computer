#include "dashboard/web_page.hpp"

namespace cvc::dashboard {

namespace {

// The sound needs one tap: browsers do not play sound before the user has touched the page. The tap is
// before driving and optional; the lamps and the fault list work without it (SYS_SAFE_003).
constexpr std::string_view kPage = R"html(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>CVC dashboard</title>
<link rel="icon" href="data:,">
<style>
  :root { color-scheme: dark; --bg: #0d1014; --panel: #171b21; --line: #262c35; --text: #e8ebef;
          --dim: #8a93a0; --amber: #ffb020; --red: #ff3b3b; --green: #3ecf6e; }
  * { box-sizing: border-box; }
  body { margin: 0; padding: 12px; background: var(--bg); color: var(--text);
         font: 16px/1.4 system-ui, -apple-system, "Segoe UI", Roboto, sans-serif; }
  header { display: flex; align-items: center; justify-content: space-between; margin-bottom: 12px; }
  h1 { font-size: 15px; font-weight: 600; color: var(--dim); margin: 0; letter-spacing: .04em; }
  #link { font-size: 13px; color: var(--dim); }
  #link.bad { color: var(--red); font-weight: 600; }
  .lamps { display: grid; grid-template-columns: 1fr 1fr; gap: 12px; margin-bottom: 12px; }
  .lamp { border-radius: 14px; padding: 18px 12px; text-align: center; font-weight: 700; font-size: 18px;
          background: var(--panel); border: 2px solid var(--line); color: var(--dim); }
  .lamp.amber.on { background: var(--amber); border-color: var(--amber); color: #201400; }
  .lamp.red.on { background: var(--red); border-color: var(--red); color: #fff; animation: pulse 1s infinite; }
  @keyframes pulse { 50% { opacity: .55; } }
  .state { background: var(--panel); border: 1px solid var(--line); border-radius: 14px; padding: 12px 16px;
           margin-bottom: 12px; display: flex; justify-content: space-between; align-items: baseline; }
  .state b { font-size: 26px; }
  .state b.Normal { color: var(--green); } .state b.LIMITED { color: var(--amber); }
  .state b.SAFE { color: var(--red); }
  .speed { text-align: center; margin: 4px 0 12px; }
  .speed b { font-size: 72px; font-weight: 700; font-variant-numeric: tabular-nums; line-height: 1; }
  .speed small { display: block; color: var(--dim); font-size: 14px; }
  .speed.silent b { color: var(--dim); text-decoration: line-through; }
  .values { display: grid; grid-template-columns: repeat(2, 1fr); gap: 12px; margin-bottom: 12px; }
  .values .value:last-child:nth-child(odd) { grid-column: span 2; }
  .value { background: var(--panel); border: 1px solid var(--line); border-radius: 14px; padding: 12px 16px; }
  .value span { display: block; font-size: 13px; color: var(--dim); }
  .value b { font-size: 28px; font-variant-numeric: tabular-nums; }
  .value small { color: var(--dim); }
  .value.silent b { color: var(--dim); text-decoration: line-through; }
  .faults { background: var(--panel); border: 1px solid var(--line); border-radius: 14px; padding: 12px 16px; }
  .faults h2 { font-size: 13px; color: var(--dim); font-weight: 600; margin: 0 0 8px; }
  .faults ul { list-style: none; margin: 0; padding: 0; }
  .faults li { padding: 8px 0; border-top: 1px solid var(--line); display: flex; gap: 12px; }
  .faults li:first-child { border-top: 0; }
  .faults code { font: 600 15px ui-monospace, Menlo, Consolas, monospace; color: var(--amber); }
  .faults .none { color: var(--dim); }
  #sound { position: fixed; inset: auto 12px 12px 12px; padding: 14px; border-radius: 14px; border: 0;
           background: #2a3140; color: var(--text); font: inherit; }
  #sound[hidden] { display: none; }
  body.stale section { opacity: .3; }
</style>
</head>
<body>
<header><h1>CENTRAL VEHICLE COMPUTER</h1><span id="link">connecting</span></header>
<section class="lamps">
  <div id="amber" class="lamp amber">Warning</div>
  <div id="red" class="lamp red">Critical</div>
</section>
<section class="speed" id="speed-box"><b id="speed">-</b><small>km/h</small></section>
<section class="state"><span>Vehicle state</span><b id="state">-</b></section>
<section class="values">
  <div class="value" id="engine"><span>Engine speed</span><b id="rpm">-</b> <small>rpm</small></div>
  <div class="value" id="coolant-box"><span>Coolant</span><b id="coolant">-</b> <small>&deg;C</small></div>
  <div class="value" id="brakes"><span>Brake pressure</span><b id="pressure">-</b> <small>bar</small></div>
  <div class="value" id="battery"><span>Battery</span><b id="voltage">-</b> <small>V</small></div>
  <div class="value" id="lights"><span>Brake lights</span><b id="lights-on">-</b></div>
</section>
<section class="faults"><h2 id="fault-title">Active faults</h2><ul id="faults"></ul></section>
<button id="sound" type="button">Tap once to turn on the alert sound</button>
<script>
"use strict";
const $ = (id) => document.getElementById(id);
let audio = null;
let lastAlert = false;
let lastEvent = 0;

$("sound").addEventListener("click", () => {
  audio = new (window.AudioContext || window.webkitAudioContext)();
  $("sound").hidden = true;
});

function beep(times) {
  if (!audio) { return; }
  for (let i = 0; i < times; i++) {
    const start = audio.currentTime + i * 0.35;
    const tone = audio.createOscillator();
    const gain = audio.createGain();
    tone.frequency.value = 880;
    gain.gain.setValueAtTime(0.4, start);
    gain.gain.setValueAtTime(0, start + 0.2);
    tone.connect(gain).connect(audio.destination);
    tone.start(start);
    tone.stop(start + 0.25);
  }
}

function setValue(box, valueId, fresh, text) {
  $(box).classList.toggle("silent", fresh !== "ok");
  $(valueId).textContent = fresh === "no data" ? "-" : text;
}

function show(s) {
  $("amber").classList.toggle("on", s.amber);
  $("red").classList.toggle("on", s.red);
  if (s.alert && !lastAlert) { beep(3); }
  lastAlert = s.alert;

  const state = s.stateFresh === "ok" ? s.state : "not reporting";
  $("state").textContent = state;
  $("state").className = state;

  setValue("engine", "rpm", s.engine.fresh, s.engine.rpm.toFixed(0));
  setValue("coolant-box", "coolant", s.engine.fresh, s.engine.coolant.toFixed(0));
  setValue("speed-box", "speed", s.brakes.fresh, s.brakes.speed.toFixed(0));
  setValue("brakes", "pressure", s.brakes.fresh, s.brakes.pressure.toFixed(1));
  setValue("battery", "voltage", s.battery.fresh, s.battery.voltage.toFixed(1));
  setValue("lights", "lights-on", s.lights.fresh, s.lights.on ? "ON" : "off");

  const list = $("faults");
  list.replaceChildren();
  if (s.central !== "ok") {
    $("fault-title").textContent = "Active faults: central computer not reporting";
  } else {
    $("fault-title").textContent = "Active faults (" + s.faults.length + ")";
  }
  if (s.central === "ok" && s.faults.length === 0) {
    const item = document.createElement("li");
    item.className = "none";
    item.textContent = "None";
    list.append(item);
  }
  for (const fault of s.faults) {
    const item = document.createElement("li");
    const code = document.createElement("code");
    code.textContent = fault.dtc || "...";
    const text = document.createElement("span");
    text.textContent = fault.text || "";
    item.append(code, text);
    list.append(item);
  }
}

const stream = new EventSource("/events");
stream.onmessage = (event) => {
  lastEvent = Date.now();
  show(JSON.parse(event.data));
};

setInterval(() => {
  const connected = Date.now() - lastEvent < 1000;
  $("link").textContent = connected ? "live" : "not connected";
  $("link").classList.toggle("bad", !connected);
  document.body.classList.toggle("stale", !connected);  // Old values are not shown as current.
}, 250);
</script>
</body>
</html>
)html";

}  // namespace

std::string_view webPage() noexcept {
    return kPage;
}

}  // namespace cvc::dashboard
