#!/usr/bin/env python3
"""Render the TPMS-003 mockup page from real DrawOp previews.

Input: the JSON emitted by apps/tpms_preview (the same draw-op lists the
Cardputer renderer executes — not a parallel design). Output: a standalone
HTML page under docs/preview/ for review in a browser.

Every value on the page is SIMULATED (labelled synthetic fixtures); nothing
here is a hardware-validation claim. Stdlib only; deterministic.

Usage:
  build-host/apps/tpms_preview/tpms_preview > scenes.json
  python3 tools/render_previews.py scenes.json docs/preview/index.html
"""
import json
import sys
from pathlib import Path

SCALE = 3  # 240x135 -> 720x405


def rgb565_hex(color: int) -> str:
    r5 = (color >> 11) & 0x1F
    g6 = (color >> 5) & 0x3F
    b5 = color & 0x1F
    r8 = round(r5 * 255 / 31)
    g8 = round(g6 * 255 / 63)
    b8 = round(b5 * 255 / 31)
    return f"#{r8:02x}{g8:02x}{b8:02x}"


def esc(text: str) -> str:
    return (
        text.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
    )


def render_scene_svg(scene) -> str:
    parts = [
        f'<svg viewBox="0 0 {240 * SCALE} {135 * SCALE}" '
        f'width="{240 * SCALE}" height="{135 * SCALE}" '
        f'role="img" aria-label="{esc(scene["title"])} '
        f'(simulated screen)">'
    ]
    parts.append(
        f'<rect width="100%" height="100%" fill="#000"/>'
    )
    for op in scene["ops"]:
        if op["kind"] == "rect":
            parts.append(
                f'<rect x="{op["x"] * SCALE}" y="{op["y"] * SCALE}" '
                f'width="{max(op["w"], 0) * SCALE}" '
                f'height="{max(op["h"], 0) * SCALE}" '
                f'fill="{rgb565_hex(op["color"])}"/>'
            )
        else:
            size = op["size"]
            font_px = int(size * 10 * SCALE / 1.0)
            # Monospace advance ~= 0.6em; target 6px per char at size 1.
            font_px = int(6 * SCALE * size / 0.6)
            baseline = op["y"] * SCALE + int(0.8 * font_px)
            parts.append(
                f'<text x="{op["x"] * SCALE}" y="{baseline}" '
                f'font-family="ui-monospace, Menlo, Consolas, monospace" '
                f'font-size="{font_px}" fill="{rgb565_hex(op["color"])}" '
                f'xml:space="preserve">{esc(op["text"])}</text>'
            )
    parts.append("</svg>")
    return "".join(parts)


def device_frame(inner: str, label: str) -> str:
    return (
        f'<figure class="device"><div class="bezel">{inner}</div>'
        f'<figcaption>{esc(label)} &middot; 240&times;135 at {SCALE}&times; '
        f"&middot; <strong>simulated data</strong></figcaption></figure>"
    )


# Key hints shown per scene (the journey's keyboard inputs).
KEY_HINTS = {
    "boot": "boot &rarr; grid view, cursor on FL",
    "discovery": "passive scan only &middot; no keys pressed",
    "signal-ambiguity": "keys: <kbd>enter</kbd> (open detail of S0)",
    "candidate-selection": "keys: <kbd>a</kbd> <kbd>&darr;</kbd> (assign mode, row S1)",
    "assignment-staged": "keys: <kbd>enter</kbd> (stage FL=S1)",
    "all-assigned": "keys: <kbd>enter</kbd> <kbd>enter</kbd> then repeat for FR, RL, RR",
    "detail-voltage": "keys: <kbd>&darr;</kbd> <kbd>enter</kbd> (detail of FL)",
    "stale-unavailable": "14 minutes pass with no awake frame (no keys)",
}


def scene_section(scene) -> str:
    keys = KEY_HINTS.get(scene["id"], "")
    svg = render_scene_svg(scene)
    return f"""
<section id="scene-{scene['id']}" class="scene">
  <h3>{esc(scene['title'])}</h3>
  <p class="note">{esc(scene['note'])}</p>
  <p class="keys">{keys}</p>
  {device_frame(svg, "Cardputer screen")}
</section>"""


DASHBOARD_SLOTS = """
<section class="wslot"><h2>FL <span class="wstate fresh">FRESH</span></h2>
<dl><dt>pressure</dt><dd>2.85 bar</dd><dt>temperature</dt><dd>18.0 °C</dd>
<dt>tyre battery</dt><dd>3.12 V</dd><dt>measured</dt><dd>4s ago</dd>
<dt>last packet</dt><dd>1s ago</dd>
<dt>signal</dt><dd>-57 dBm (hint, not identity)</dd></dl>
<p class="wcounters">210 adverts · 205 sleep · 5 awake · 0 rejected</p></section>
<section class="wslot"><h2>FR <span class="wstate stale">STALE</span></h2>
<dl><dt>pressure</dt><dd>2.90 bar</dd><dt>temperature</dt><dd>22.0 °C</dd>
<dt>tyre battery</dt><dd>3.054 V</dd><dt>measured</dt><dd>12m ago</dd>
<dt>last packet</dt><dd>2s ago</dd>
<dt>signal</dt><dd>-61 dBm (hint, not identity)</dd></dl>
<p class="wcounters">198 adverts · 193 sleep · 5 awake · 0 rejected</p></section>
<section class="wslot"><h2>RL <span class="wstate missing">MISSING</span></h2>
<dl><dt>pressure</dt><dd><span class="wunavail">unavailable</span></dd>
<dt>temperature</dt><dd><span class="wunavail">unavailable</span></dd>
<dt>tyre battery</dt><dd><span class="wunavail">unavailable</span></dd>
<dt>measured</dt><dd>never</dd><dt>last packet</dt><dd>3s ago</dd>
<dt>signal</dt><dd>-66 dBm (hint, not identity)</dd></dl>
<p class="wcounters">175 adverts · 175 sleep · 0 awake · 0 rejected</p></section>
<section class="wslot"><h2>S3 unassigned
<span class="wstate missing">MISSING</span></h2>
<dl><dt>pressure</dt><dd><span class="wunavail">unavailable</span></dd>
<dt>temperature</dt><dd><span class="wunavail">unavailable</span></dd>
<dt>tyre battery</dt><dd><span class="wunavail">unavailable</span></dd>
<dt>measured</dt><dd>never</dd><dt>last packet</dt><dd>5s ago</dd>
<dt>signal</dt><dd>-59 dBm (hint, not identity)</dd></dl>
<p class="wcounters">160 adverts · 160 sleep · 0 awake · 0 rejected</p></section>
"""

SERIAL_LOG = """tpms-passive: scanning (passive mode; no scan requests transmitted)
console: type help for wheel assignment (stage, confirm, undo)
slot=0 state=fresh age=4000ms pressure=290.0kPa temperature=22.0C battery=3.054V source=advertisement rssi=-61
diag on
diag=enabled (bounded session; radio step not implemented)
diag status
diag state=1 requests=0 replies=0 armed_not_transmitted=0
  ^ the honest state today: no request is ever transmitted (fail-closed)"""


CSS = """
:root{color-scheme:dark;--ink:#e8eef2;--muted:#9fb0bd;--line:#3a4653;
--bg:#0b0d10;--panel:#11151a;--accent:#3ce68b;--amber:#ffc75a;--cyan:#55dded}
*{box-sizing:border-box}
body{margin:0;font-family:system-ui,-apple-system,Segoe UI,sans-serif;
background:var(--bg);color:var(--ink);line-height:1.5}
header.hero{padding:2rem 1rem 1rem;max-width:62rem;margin:0 auto}
h1{font-size:1.8rem;margin:0 0 .25rem}
.badge{display:inline-block;background:var(--amber);color:#111;font-weight:700;
font-size:.8rem;padding:.15rem .6rem;border-radius:1rem;vertical-align:middle}
.sub{color:var(--muted);margin:.2rem 0 1rem}
.provenance{background:var(--panel);border:1px solid var(--line);
border-radius:.6rem;padding:.75rem 1rem;font-size:.9rem}
.provenance code{color:var(--cyan)}
nav{position:sticky;top:0;background:#0b0d10ee;backdrop-filter:blur(6px);
border-bottom:1px solid var(--line);padding:.5rem 1rem;z-index:9}
nav .in{max-width:62rem;margin:0 auto;display:flex;flex-wrap:wrap;gap:.75rem}
nav a{color:var(--cyan);text-decoration:none;font-size:.9rem}
nav a:hover{text-decoration:underline}
main{max-width:62rem;margin:0 auto;padding:0 1rem 3rem}
h2{border-bottom:1px solid var(--line);padding-bottom:.3rem;margin-top:2.5rem}
.scene{margin-top:1.5rem}
.device{margin:0}
.bezel{display:inline-block;background:#1c2127;border:1px solid #45505c;
border-radius:.6rem;padding:.9rem;box-shadow:0 8px 30px #0009}
.bezel svg{display:block;border-radius:3px;background:#000}
figcaption{color:var(--muted);font-size:.85rem;margin-top:.4rem}
.note{color:var(--ink);max-width:48rem}
.keys{color:var(--muted);font-size:.9rem}
kbd{background:#222a31;border:1px solid #45505c;border-bottom-width:2px;
border-radius:.3rem;padding:0 .35rem;font-family:ui-monospace,monospace;
font-size:.85em}
.legend{display:flex;flex-wrap:wrap;gap:1rem;margin-top:.75rem}
.legend span{font-weight:700}
.fresh{color:var(--accent)}.stale{color:var(--amber)}
.missing{color:var(--muted)}
.concept{border:2px dashed var(--amber);border-radius:.6rem;padding:1rem;
background:#1a1608}
.concept h3{margin-top:0}
.concept .tag{background:var(--amber);color:#111;font-weight:700;
font-size:.75rem;padding:.1rem .5rem;border-radius:1rem;margin-left:.5rem;
vertical-align:middle}
.browser{border:1px solid var(--line);border-radius:.7rem;overflow:hidden;
box-shadow:0 10px 34px #000a;margin:1rem 0}
.browser .bar{background:#1c2127;padding:.4rem .6rem;display:flex;gap:.4rem;
align-items:center}
.browser .bar .dot{width:.7rem;height:.7rem;border-radius:50%;background:#45505c}
.browser .bar .url{flex:1;background:#0b0d10;border-radius:.4rem;color:var(--muted);
font-size:.75rem;padding:.15rem .5rem;font-family:ui-monospace,monospace}
.phone{max-width:24rem;border:1px solid var(--line);border-radius:1.4rem;
padding:.6rem;box-shadow:0 10px 34px #000a;margin:1rem 0}
.phone .notch{width:35%;height:1rem;background:#1c2127;border-radius:1rem;
margin:0 auto .4rem}
.webbody{background:var(--bg);color:var(--ink);font-family:system-ui,sans-serif;
padding:.75rem}
.webbody h1{font-size:1.15rem;margin:0 0 .15rem}
.webnote{color:var(--muted);font-size:.8rem;margin:.1rem 0 .6rem}
.wgrid{display:grid;gap:.6rem;grid-template-columns:repeat(auto-fit,
minmax(14rem,1fr))}
.wslot{border:1px solid var(--line);border-radius:.5rem;padding:.6rem}
.wslot h2{font-size:.95rem;margin:0 0 .3rem;border:0;display:flex;
gap:.5rem;justify-content:space-between;align-items:baseline}
.wstate{font-size:.7rem;font-weight:700;letter-spacing:.05em}
.wslot dl{margin:0;display:grid;grid-template-columns:auto 1fr;
gap:.05rem .6rem;font-size:.78rem}
.wslot dt{color:var(--muted)}.wslot dd{margin:0}
.wunavail{color:var(--amber);font-weight:600}
.wcounters{color:var(--muted);font-size:.72rem;margin:.35rem 0 0}
pre.log{background:#000;border:1px solid var(--line);border-radius:.5rem;
padding:.75rem;overflow:auto;font-size:.8rem;color:#bfe9cf}
footer{color:var(--muted);font-size:.85rem;border-top:1px solid var(--line);
padding-top:1rem;max-width:62rem;margin:0 auto 2rem}
footer code{color:var(--cyan)}
a.top{color:var(--cyan);font-size:.85rem;float:right;text-decoration:none}
"""


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    import re

    scenes = json.loads(Path(sys.argv[1]).read_text())["scenes"]
    out_path = Path(sys.argv[2])
    out_path.parent.mkdir(parents=True, exist_ok=True)

    slots = [s for s in re.split(r"(?=<section)", DASHBOARD_SLOTS) if s.strip()]
    desktop_slots = "".join(slots)
    phone_slots = "".join(slots[:2])  # the phone mock shows the first two

    nav_items = "".join(
        f'<a href="#scene-{s["id"]}">{esc(s["title"].split(".")[0])}</a>'
        for s in scenes
    )
    scene_html = "".join(scene_section(s) for s in scenes)

    html = f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>cardputer-tpms — TPMS-003 UX mockups (simulated)</title>
<style>{CSS}</style></head><body>
<header class="hero">
<h1>cardputer-tpms &mdash; UX mockups <span class="badge">SIMULATED DATA</span></h1>
<p class="sub">Cardputer screens, web dashboard and the full stationary user
journey for review. Nothing on this page was measured: every value comes from
labelled synthetic fixtures. Nothing has been validated on hardware.</p>
<div class="provenance">
<strong>Provenance:</strong> the Cardputer screens below are the real
draw-op lists produced by the repository's own layout composer
(<code>core/src/display.cpp</code>, the same code the device executes),
rendered here by <code>apps/tpms_preview</code> at {SCALE}&times; scale.
Regenerate with
<code>build-host/apps/tpms_preview/tpms_preview &gt; scenes.json &amp;&amp;
python3 tools/render_previews.py scenes.json {out_path}</code>.
The web dashboard panels are static mockups of
<code>firmware/src/dashboard.cpp</code> with simulated data.
Diagnostic screens are explicitly-marked concepts: no radio diagnostic step
exists in this codebase (fail-closed by design).
</div>
<div class="legend">
<span class="fresh">FRESH green</span>
<span class="stale">STALE amber</span>
<span class="missing">MISSING grey</span>
<span>every state is a word + a colour, never colour alone</span>
</div>
</header>
<nav><div class="in"><a href="#journey">Journey</a>{nav_items}
<a href="#dashboard">Web dashboard</a><a href="#diag">Diagnostics</a>
<a href="#results">Results</a></div></nav>
<main>
<h2 id="journey">The stationary workflow, end to end</h2>
<p class="note">The workflow is designed for standing beside a parked car
(or a spare sensor off the wheel): discover passively, accept that signal
strength is ambiguous, pick candidates by hand, confirm each wheel binding
explicitly, and undo mistakes. Diagnostics remain gated behind an approval
step that is deliberately not implemented. <strong>No step ever transmits to
a sensor:</strong> the scan is passive-only and the diagnostic radio step
fails closed.</p>
{scene_html}

<h2 id="dashboard">Web dashboard (opt-in, read-only)</h2>
<p class="note">The dashboard compiles only in the opt-in build with
operator-provided credentials (it refuses an open AP). It is read-only:
wheel assignment and diagnostics happen at the device. This mock uses
simulated data to show the desktop and phone layouts.</p>
<div class="browser"><div class="bar"><span class="dot"></span>
<span class="dot"></span><span class="dot"></span>
<span class="url">http://192.168.4.1/</span></div>
<div class="webbody"><h1>TPMS passive monitor</h1>
<p class="webnote">read-only status &middot; wheel assignment happens at the
device console &middot; signal is a hint, not identity</p>
<p class="webnote" style="border:1px solid var(--accent);border-radius:.4rem;
padding:.3rem .5rem;display:inline-block">pending at device: RR=S3
(confirm or cancel at the console)</p>
<div class="wgrid">{desktop_slots}</div></div></div>
<div class="phone"><div class="notch"></div>
<div class="webbody"><h1>TPMS passive monitor</h1>
<p class="webnote">read-only &middot; simulated</p>
<div class="wgrid">{phone_slots}</div></div></div>

<h2 id="diag">Diagnostics &mdash; approval concept <span
class="badge">NOT IMPLEMENTED</span></h2>
<div class="concept">
<h3>What exists today <span class="tag">real, fail-closed</span></h3>
<p class="note">A bounded manual diagnostic session exists in code and is
host-tested: disabled by default, one outstanding request, tick()-enforced
timeouts, a request budget, read-only. The radio step does not exist and
fails closed &mdash; no connection is ever attempted. Enabling a session is
a physical operator action at the serial console:</p>
<pre class="log">{esc(SERIAL_LOG)}</pre>
<h3>Approval concept <span class="tag">CONCEPT ONLY</span></h3>
<p class="note">Before any radio diagnostic could exist, the owner would
have to approve an operator-selected target sensor, verified characteristic
UUIDs and a bounded asynchronous connect/indicate/cleanup flow with host
tests. Until then the UI keeps saying the honest thing: unavailable by
design. No such screen is implemented and none is claimed.</p>
</div>

<h2 id="results">Results, honestly</h2>
<p class="note">"Results" in this project means: a verified per-wheel
reading with its age, source and availability &mdash; or an explicit
unavailable. The detail screens above (scenes 3, 7, 8) are the result
surface: voltage primary, pressure and temperature secondary, measurement
age separate from packet age, counters for judging whether the passive path
delivers awake frames at all. Every number on this page is simulated; no
sensor has been read in this project.</p>
</main>
<footer>Generated from real DrawOps by <code>tools/render_previews.py</code>
&middot; all data simulated &middot; no hardware validation claimed &middot;
see <code>specs/changes/TPMS-003-ux/</code> and <code>docs/preview/README.md</code>
</footer>
</body></html>
"""
    out_path.write_text(html, encoding="utf-8")
    print(f"wrote {out_path} ({out_path.stat().st_size} bytes, "
          f"{len(scenes)} scenes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
