// Web dashboard — implementation (compile-gated, see dashboard.h).
#if TPMS_ENABLE_DASHBOARD

#include "dashboard.h"

#include <WebServer.h>
#include <WiFi.h>

#include "tpms/state.h"

namespace tpms {
namespace {

WebServer gServer(80);

// Read-only status page. Accessibility posture: state is a WORD plus a
// colour (never colour alone), ages are labelled values (measurement age
// and packet age are separate), unavailable is a word, the list is an
// aria-live region so screen readers announce updates, and text scales in
// rem so it stays readable on phones. Signal is shown as a labelled hint
// with the explicit "not identity" words, mirroring the console.
const char* kIndexHtml PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><title>cardputer-tpms</title>
<meta name="viewport" content="width=device-width,initial-scale=1">
<style>
:root{color-scheme:dark}
body{font-family:system-ui,sans-serif;background:#0b0d10;color:#e8eef2;
 margin:0;padding:1rem;font-size:1rem}
h1{font-size:1.4rem;margin:0 0 .2rem}
p.note{color:#9fb0bd;margin:.2rem 0 1rem}
main{display:grid;gap:.75rem;grid-template-columns:repeat(auto-fit,
 minmax(19rem,1fr))}
section{border:1px solid #3a4653;border-radius:.5rem;padding:.75rem}
h2{font-size:1.15rem;margin:0 0 .4rem;display:flex;gap:.5rem;
 justify-content:space-between;align-items:baseline}
.state{font-size:.85rem;font-weight:700;letter-spacing:.05em}
.fresh{color:#3ce68b}.stale{color:#ffc75a}.missing{color:#9fb0bd}
dl{margin:0;display:grid;grid-template-columns:auto 1fr;gap:.15rem .75rem}
dt{color:#9fb0bd}dd{margin:0;font-variant-numeric:tabular-nums}
.unavailable{color:#ffc75a;font-weight:600}
.counters{color:#9fb0bd;font-size:.85rem;margin-top:.4rem}
#pending{border:1px solid #3ce68b;border-radius:.5rem;padding:.5rem .75rem;
 margin-bottom:.75rem;font-weight:600}
footer{color:#9fb0bd;font-size:.85rem;margin-top:1rem}
</style></head><body>
<h1>TPMS passive monitor</h1>
<p class="note">read-only status &middot; wheel assignment happens at the
device console &middot; signal is a hint, not identity</p>
<div id="pending" hidden></div>
<main id="slots" role="status" aria-live="polite"></main>
<footer>manual diagnostics stay gated at the device; the radio diagnostic
step is not implemented</footer>
<script>
const ageWord = ms => ms==null ? null :
  ms<60000 ? Math.floor(ms/1000)+"s ago" :
  ms<3600000 ? Math.floor(ms/60000)+"m ago" :
  Math.floor(ms/3600000)+"h ago";
const val = (v,unit) => v==null ?
  '<span class="unavailable">unavailable</span>' : v+" "+unit;
const esc = s => String(s);
setInterval(async()=>{const j=await(await fetch('/api/status')).json();
const p=document.getElementById('pending');
if(j.assignment&&j.assignment.pending){p.hidden=false;
 p.textContent="pending at device: "+j.assignment.pending+
 " (confirm or cancel at the console)";}
else{p.hidden=true;}
document.getElementById('slots').innerHTML=j.slots.map(s=>
`<section><h2>${s.wheel?esc(s.wheel):"S"+s.slot+" unassigned"}
<span class="state ${s.freshness}">${s.freshness.toUpperCase()}</span></h2>
<dl><dt>pressure</dt><dd>${val(s.pressure_bar,"bar")}</dd>
<dt>temperature</dt><dd>${val(s.temperature_c,"&#176;C")}</dd>
<dt>tyre battery</dt><dd>${val(s.battery_volts,"V")}</dd>
<dt>measured</dt><dd>${ageWord(s.measurement_age_ms)||"never"}</dd>
<dt>last packet</dt><dd>${ageWord(s.heard_age_ms)||"never"}</dd>
<dt>signal</dt><dd>${s.last_rssi_dbm==null?"unknown":
 s.last_rssi_dbm+" dBm (hint, not identity)"}</dd></dl>
<p class="counters">${s.adverts} adverts &middot; ${s.sleep} sleep &middot;
${s.awake} awake &middot; ${s.rejected} rejected</p></section>`).join('');
},2000);</script></body></html>)HTML";

void handleIndex() { gServer.send_P(200, "text/html", kIndexHtml); }

void handleStatus() {
  gServer.send(200, "application/json", dashboard_status_json());
}

}  // namespace

void dashboard_begin(const char* ssid, const char* password) {
  // No open access point: the operator must provide BOTH an SSID and a
  // password as build-time definitions (no hardcoded secret is committed).
  // Without credentials the dashboard compiles but never starts.
  if (ssid == nullptr || ssid[0] == '\0' || password == nullptr ||
      password[0] == '\0') {
    WiFi.mode(WIFI_AP);
    WiFi.disconnect(true, true);
    return;  // refuse: an unauthenticated AP broadcasting telemetry is unsafe
  }
  WiFi.softAP(ssid, password);
  gServer.on("/", handleIndex);
  gServer.on("/api/status", handleStatus);
  gServer.begin();
}

void dashboard_tick() { gServer.handleClient(); }

}  // namespace tpms

#endif  // TPMS_ENABLE_DASHBOARD
