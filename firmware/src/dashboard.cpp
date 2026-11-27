// Web dashboard — implementation (compile-gated, see dashboard.h).
#if TPMS_ENABLE_DASHBOARD

#include "dashboard.h"

#include <WebServer.h>
#include <WiFi.h>

#include "tpms/state.h"

namespace tpms {
namespace {

WebServer gServer(80);

const char* kIndexHtml PROGMEM = R"HTML(<!doctype html>
<html><head><meta charset="utf-8"><title>cardputer-tpms</title>
<meta name="viewport" content="width=device-width,initial-scale=1">
<style>body{font-family:monospace;background:#111;color:#ddd;margin:1rem}
.slot{border:1px solid #444;padding:.5rem;margin:.5rem 0}
.unavailable{color:#a33}</style></head><body>
<h2>TPMS passive monitor</h2><div id="s"></div>
<script>setInterval(async()=>{const j=await(await fetch('/api/status')).json();
document.getElementById('s').innerHTML=j.slots.map(s=>
`<div class="slot"><b>slot ${s.slot}</b> ${s.freshness}
 pressure ${s.pressure_bar ?? '<span class=unavailable>unavailable</span>'} bar
 temp ${s.temperature_c ?? '<span class=unavailable>unavailable</span>'} C
 battery ${s.battery_volts ?? '<span class=unavailable>unavailable</span>'} V<br>
 counters ${s.adverts} adverts / ${s.sleep} sleep / ${s.awake} awake /
 ${s.rejected} rejected</div>`).join('');},2000);</script></body></html>)HTML";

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
