#!/usr/bin/env python3
"""Render the TPMS-003 journey mockup page from real DrawOp previews.

Input: the JSON emitted by apps/tpms_preview (the same draw-op lists the
Cardputer renderer executes). Output: a standalone, interactive, dark
terminal-aesthetic HTML page under docs/preview/ for browser review.

Every value is SIMULATED (labelled synthetic fixtures); nothing here is a
hardware-validation claim. Stdlib only; deterministic. The journey is an
interactive playback of scripted steps: pressing the shown keys (or the
on-screen buttons, or the mapped keyboard keys) advances the device frame.

Usage:
  build-host/apps/tpms_preview/tpms_preview > scenes.json
  python3 tools/render_previews.py scenes.json docs/preview/index.html
"""
import json
import sys
from pathlib import Path

SCALE = 3  # 240x135 -> 720x405 device pixels


def rgb565_hex(color: int) -> str:
    r5 = (color >> 11) & 0x1F
    g6 = (color >> 5) & 0x3F
    b5 = color & 0x1F
    return (f"#{round(r5 * 255 / 31):02x}{round(g6 * 255 / 63):02x}"
            f"{round(b5 * 255 / 31):02x}")


def esc(text: str) -> str:
    return (
        text.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
    )


CSS = """
:root{color-scheme:dark;--ink:#d7e2dc;--dim:#7d8f87;--line:#22302b;
--bg:#070b09;--panel:#0c120f;--grn:#3ce68b;--amb:#ffc75a;--cyan:#55dded;
--red:#ff6a5e}
*{box-sizing:border-box}
html{scroll-behavior:smooth}
body{margin:0;background:var(--bg);color:var(--ink);
font:16px/1.55 ui-monospace,"JetBrains Mono",Menlo,Consolas,monospace}
::selection{background:var(--grn);color:#04130b}
a{color:var(--cyan)}
.wrap{max-width:64rem;margin:0 auto;padding:0 1.25rem 4rem}
header{padding:2.4rem 0 1.2rem;border-bottom:1px solid var(--line)}
h1{font-size:1.5rem;margin:0;letter-spacing:.02em;color:var(--grn)}
h1 .cursor{animation:blink 1.1s steps(1) infinite}
@keyframes blink{50%{opacity:0}}
.sub{color:var(--dim);margin:.5rem 0 0;max-width:46rem}
.badges{margin-top:.9rem;display:flex;gap:.5rem;flex-wrap:wrap}
.badge{font-size:.72rem;padding:.18rem .6rem;border:1px solid var(--line);
border-radius:2rem;color:var(--dim)}
.badge.warn{border-color:var(--amb);color:var(--amb)}
nav{position:sticky;top:0;z-index:9;background:#070b09f2;
backdrop-filter:blur(8px);border-bottom:1px solid var(--line);
padding:.55rem 0;margin:0 -1.25rem;padding-left:1.25rem;padding-right:1.25rem}
nav .in{max-width:64rem;margin:0 auto;display:flex;gap:1.1rem;flex-wrap:wrap;
font-size:.85rem}
nav b{color:var(--grn)}
nav a{color:var(--dim);text-decoration:none}
nav a:hover{color:var(--ink)}
h2{color:var(--grn);font-size:1.05rem;margin:2.6rem 0 .4rem;
border-bottom:1px dashed var(--line);padding-bottom:.35rem}
h2 .tag{color:var(--dim);font-weight:400;font-size:.8rem}
p.note{color:var(--dim);max-width:50rem;margin:.4rem 0 0}
p.note b,li b{color:var(--ink)}
/* ---- interactive device ---- */
.journey{display:grid;grid-template-columns:auto 1fr;gap:1.5rem;margin-top:1.4rem;
align-items:start}
@media(max-width:56rem){.journey{grid-template-columns:1fr}}
.device{background:#101511;border:1px solid #2b3a33;border-radius:.9rem;
padding:1rem 1rem .8rem;box-shadow:0 18px 60px #000c,inset 0 1px 0 #1d2822}
.screen{position:relative;background:#000;border-radius:4px;overflow:hidden;
border:1px solid #060907}
.screen canvas{display:block;width:100%;height:auto}
.screen .led{position:absolute;top:6px;right:8px;width:6px;height:6px;
border-radius:50%;background:var(--grn);box-shadow:0 0 8px var(--grn)}
.device .brand{display:flex;justify-content:space-between;color:var(--dim);
font-size:.7rem;margin:.55rem .2rem 0;letter-spacing:.14em}
.jright{min-width:0}
.stephead{display:flex;align-items:baseline;gap:.7rem;flex-wrap:wrap}
.stepnum{color:var(--grn);font-size:.8rem}
.steptitle{font-size:1.05rem;color:var(--ink);margin:0}
.keysrow{display:flex;gap:.4rem;flex-wrap:wrap;margin:.9rem 0 .6rem;
align-items:center}
kbd{background:#131a16;border:1px solid #2b3a33;border-bottom-width:3px;
border-radius:.35rem;padding:.1rem .5rem;font-size:.85em;color:var(--ink);
cursor:pointer;user-select:none}
kbd:hover{border-color:var(--grn)}
kbd.primary{border-color:var(--grn);color:var(--grn)}
.kdesc{color:var(--dim);font-size:.8rem}
.stepnote{color:var(--dim);margin:.2rem 0 0;max-width:34rem;font-size:.92rem}
.progress{display:flex;gap:.3rem;margin-bottom:.9rem;flex-wrap:wrap}
.progress i{width:1.6rem;height:3px;background:var(--line);border-radius:2px}
.progress i.on{background:var(--grn)}
.simtag{display:inline-block;margin-left:.6rem;font-size:.68rem;color:var(--amb);
border:1px solid var(--amb);border-radius:2rem;padding:.05rem .55rem;
vertical-align:middle}
/* ---- galleries ---- */
.gallery{display:grid;grid-template-columns:repeat(auto-fill,minmax(19rem,1fr));
gap:1.1rem;margin-top:1rem}
.shot{background:var(--panel);border:1px solid var(--line);border-radius:.6rem;
padding:.65rem}
.shot .svghost svg{display:block;width:100%;height:auto;background:#000;
border-radius:3px}
.shot h3{margin:.5rem 0 .15rem;font-size:.85rem;color:var(--grn)}
.shot p{margin:0;color:var(--dim);font-size:.78rem}
/* ---- dashboard mock ---- */
.browser{border:1px solid var(--line);border-radius:.8rem;overflow:hidden;
box-shadow:0 16px 50px #000a;margin-top:1rem}
.browser .bar{background:#101511;padding:.45rem .7rem;display:flex;gap:.4rem;
align-items:center}
.browser .dot{width:.55rem;height:.55rem;border-radius:50%;background:#2b3a33}
.browser .url{flex:1;background:var(--bg);border-radius:.4rem;color:var(--dim);
font-size:.72rem;padding:.14rem .55rem}
.webbody{background:#0b0d10;color:#e8eef2;padding:1rem;
font-family:system-ui,sans-serif}
.webbody h1{font-size:1.05rem;color:#e8eef2;margin:0 0 .1rem}
.webnote{color:#9fb0bd;font-size:.78rem;margin:.1rem 0 .7rem}
.wgrid{display:grid;gap:.6rem;grid-template-columns:repeat(auto-fit,
minmax(13.5rem,1fr))}
.wslot{border:1px solid #3a4653;border-radius:.5rem;padding:.6rem}
.wslot h2{font-size:.9rem;margin:0 0 .3rem;border:0;display:flex;
gap:.5rem;justify-content:space-between;color:#e8eef2}
.wstate{font-size:.68rem;font-weight:700;letter-spacing:.05em}
.fresh{color:#3ce68b}.stale{color:#ffc75a}.missing{color:#b9c6cf}
.wslot dl{margin:0;display:grid;grid-template-columns:auto 1fr;gap:.05rem .6rem;
font-size:.74rem}
.wslot dt{color:#9fb0bd}.wslot dd{margin:0;font-variant-numeric:tabular-nums}
.wunavail{color:#ffc75a;font-weight:600}
.wcounters{color:#9fb0bd;font-size:.68rem;margin:.35rem 0 0}
.phone{max-width:23rem;border:1px solid var(--line);border-radius:1.3rem;
padding:.55rem;margin-top:1rem;box-shadow:0 16px 50px #000a}
.concept{border:2px dashed var(--amb);border-radius:.7rem;padding:1rem 1.2rem;
margin-top:1rem;background:#141107}
.concept h3{color:var(--amb);margin:.1rem 0 .4rem;font-size:.95rem}
pre.log{background:#000;border:1px solid var(--line);border-radius:.5rem;
padding:.8rem;overflow:auto;font-size:.78rem;color:#bfe9cf;margin:.6rem 0 0}
footer{color:var(--dim);font-size:.8rem;border-top:1px solid var(--line);
padding-top:1rem;margin-top:3rem}
footer code{color:var(--cyan)}
"""

KEY_GLYPH = {
    "boot": "boot", "passive scan": "scan", "down": "\u2193",
    "enter": "\u23ce", "enter (confirm)": "\u23ce\u00d7", "c (page)": "c",
    "x (page)": "x", "esc": "esc",
}


def svg_scene(scene) -> str:
    parts = [
        f'<svg viewBox="0 0 {240 * SCALE} {135 * SCALE}" preserveAspectRatio='
        f'"xMidYMid meet" role="img" aria-label="{esc(scene["title"])}">'
    ]
    parts.append('<rect width="100%" height="100%" fill="#000"/>')
    for op in scene["ops"]:
        if op["kind"] == "rect":
            parts.append(
                f'<rect x="{op["x"] * SCALE}" y="{op["y"] * SCALE}" '
                f'width="{max(op["w"], 0) * SCALE}" '
                f'height="{max(op["h"], 0) * SCALE}" '
                f'fill="{rgb565_hex(op["color"])}"/>'
            )
        else:
            font_px = int(6 * SCALE * op["size"] / 0.6)
            baseline = op["y"] * SCALE + int(0.8 * font_px)
            parts.append(
                f'<text x="{op["x"] * SCALE}" y="{baseline}" '
                f'font-family="ui-monospace,Menlo,monospace" '
                f'font-size="{font_px}" fill="{rgb565_hex(op["color"])}" '
                f'xml:space="preserve">{esc(op["text"])}</text>'
            )
    parts.append("</svg>")
    return "".join(parts)


JS_TEMPLATE = r"""
const scenes = __SCENES__;
const S = 3, W = 240 * S, H = 135 * S;
const css = c => { const r5=(c>>11)&31, g6=(c>>5)&63, b5=c&31;
  return `rgb(${Math.round(r5*255/31)},${Math.round(g6*255/63)},${Math.round(b5*255/31)})`; };
function draw(ctx, scene){
  ctx.fillStyle = '#000'; ctx.fillRect(0,0,W,H);
  for (const op of scene.ops){
    if (op.kind === 'rect'){
      ctx.fillStyle = css(op.color);
      ctx.fillRect(op.x*S, op.y*S, Math.max(op.w,0)*S, Math.max(op.h,0)*S);
    } else {
      const fs = Math.floor(6*S*op.size/0.6);
      ctx.font = `${fs}px ui-monospace, Menlo, monospace`;
      ctx.fillStyle = css(op.color);
      ctx.fillText(op.text, op.x*S, op.y*S + Math.floor(0.8*fs));
    }
  }
}
const canvas = document.getElementById('scr');
const ctx = canvas.getContext('2d');
let idx = 0;
const prog = document.getElementById('prog');
function renderProg(){
  prog.innerHTML = scenes.map((_, i) =>
    `<i class="${i <= idx ? 'on' : ''}"></i>`).join('');
}
function show(i){
  idx = Math.max(0, Math.min(scenes.length - 1, i));
  const s = scenes[idx];
  draw(ctx, s);
  document.getElementById('stepnum').textContent =
    `step ${idx + 1}/${scenes.length}`;
  document.getElementById('steptitle').textContent = s.title;
  document.getElementById('stepnote').textContent = s.note;
  const keys = document.getElementById('keys');
  keys.innerHTML = `<kbd class="primary">${s.key}</kbd>
    <span class="kdesc">press to continue</span>
    ${idx > 0 ? '<kbd id="back">&#8592;</kbd>' : ''}
    ${idx < scenes.length - 1 ? '<kbd id="fwd">&#8594;</kbd>' : ''}`;
  const fwd = document.getElementById('fwd');
  if (fwd) fwd.onclick = () => show(idx + 1);
  const back = document.getElementById('back');
  if (back) back.onclick = () => show(idx - 1);
  const primary = keys.querySelector('kbd.primary');
  primary.onclick = () => show(idx + 1);
  renderProg();
}
document.addEventListener('keydown', e => {
  if (e.key === 'ArrowRight' || e.key === 'Enter') show(idx + 1);
  else if (e.key === 'ArrowLeft') show(idx - 1);
});
show(0);
"""

DASHBOARD_SLOTS = """<section class="wslot"><h2>FL <span class="wstate fresh">FRESH</span></h2>
<dl><dt>pressure</dt><dd>2.85 bar</dd><dt>temperature</dt><dd>18.0 &#176;C</dd>
<dt>tyre battery</dt><dd>3.12 V</dd><dt>measured</dt><dd>4s ago</dd>
<dt>last packet</dt><dd>1s ago</dd>
<dt>signal</dt><dd>-57 dBm (hint, not identity)</dd></dl>
<p class="wcounters">210 adverts &#183; 205 sleep &#183; 5 awake &#183; 0 rejected</p></section>
<section class="wslot"><h2>FR <span class="wstate stale">STALE</span></h2>
<dl><dt>pressure</dt><dd>2.90 bar</dd><dt>temperature</dt><dd>22.0 &#176;C</dd>
<dt>tyre battery</dt><dd>3.054 V</dd><dt>measured</dt><dd>12m ago</dd>
<dt>last packet</dt><dd>2s ago</dd>
<dt>signal</dt><dd>-61 dBm (hint, not identity)</dd></dl>
<p class="wcounters">198 adverts &#183; 193 sleep &#183; 5 awake &#183; 0 rejected</p></section>
<section class="wslot"><h2>RL <span class="wstate missing">MISSING</span></h2>
<dl><dt>pressure</dt><dd><span class="wunavail">unavailable</span></dd>
<dt>temperature</dt><dd><span class="wunavail">unavailable</span></dd>
<dt>tyre battery</dt><dd><span class="wunavail">unavailable</span></dd>
<dt>measured</dt><dd>never</dd><dt>last packet</dt><dd>3s ago</dd>
<dt>signal</dt><dd>-66 dBm (hint, not identity)</dd></dl>
<p class="wcounters">175 adverts &#183; 175 sleep &#183; 0 awake &#183; 0 rejected</p></section>
<section class="wslot"><h2>RR <span class="wstate missing">MISSING</span></h2>
<dl><dt>pressure</dt><dd><span class="wunavail">unavailable</span></dd>
<dt>temperature</dt><dd><span class="wunavail">unavailable</span></dd>
<dt>tyre battery</dt><dd><span class="wunavail">unavailable</span></dd>
<dt>measured</dt><dd>never</dd><dt>last packet</dt><dd>5s ago</dd>
<dt>signal</dt><dd>-59 dBm (hint, not identity)</dd></dl>
<p class="wcounters">160 adverts &#183; 160 sleep &#183; 0 awake &#183; 0 rejected</p></section>
"""


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    import re

    scenes = json.loads(Path(sys.argv[1]).read_text())["scenes"]
    out_path = Path(sys.argv[2])
    out_path.parent.mkdir(parents=True, exist_ok=True)

    # Structural asserts (preview parity gate): every screen must exist,
    # carry the honest words, and contain no leaked template artifacts.
    ids = [s["id"] for s in scenes]
    for required in ["discover-empty", "discover", "discover-awake", "assign",
                     "assign-staged", "compare-partial", "compare-all",
                     "wheel", "diag"]:
        assert required in ids, f"missing scene {required}"
    joined = json.dumps(scenes)
    for token in ["NOT IMPLEMENTED", "unavailable", "hint", "enter=confirm",
                  "unassigned"]:
        assert token in joined, f"honest word missing from previews: {token}"
    assert "argv1" not in joined

    slots = [s for s in re.split(r"(?=<section)", DASHBOARD_SLOTS) if s.strip()]

    journey_json = json.dumps(scenes)
    gallery_svg = [(s, svg_scene(s)) for s in scenes]

    gallery = "".join(
        f'<div class="shot"><div class="svghost">{svg}</div>'
        f"<h3>{esc(s['title'])}</h3><p>{esc(s['note'])}</p></div>"
        for s, svg in gallery_svg
    )

    # The interactive script is a plain template (no f-string) so its JS
    # template literals survive verbatim; placeholders carry the data.
    js = JS_TEMPLATE.replace("__SCENES__", journey_json).replace(
        "__SCALE__", str(SCALE))

    html = f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>cardputer-tpms &#183; UX journey (simulated)</title>
<style>{CSS}</style></head><body>
<div class="wrap">
<header>
<h1>raf@cardputer:~/tpms$ ./preview --journey<span class="cursor">&#9608;</span></h1>
<p class="sub">The Cardputer TPMS user journey, end to end: discover
candidates with signal shown only as a hint, assign wheels explicitly with
confirm and undo, read a focused wheel battery, compare four wheels, and an
advanced-diagnostics screen that tells the truth.</p>
<div class="badges">
<span class="badge warn">ALL VALUES SIMULATED</span>
<span class="badge">screens = real DrawOps from core/src/display.cpp</span>
<span class="badge">no hardware validation claimed</span>
<span class="badge">keyboard driver unverified on hardware</span>
</div>
</header>

<nav><div class="in"><b>tpms</b>
<a href="#journey">journey</a><a href="#screens">all screens</a>
<a href="#dashboard">web dashboard</a><a href="#diag">diagnostics</a>
<a href="#results">results</a></div></nav>

<h2 id="journey">the stationary journey <span class="tag">&#8212; interactive:
press the keys</span></h2>
<p class="note">This is a scripted playback of the journey state machine
(<code>core/src/ui_controller.cpp</code>, host-tested as K1&#8211;K12). Each
step is a real draw-op list produced by the same composer the device
executes. Click the highlighted key, or press it on your keyboard, to take
the next step. <b>Nothing here talks to a sensor:</b> the scan is passive
and the diagnostic radio step fails closed.</p>

<div class="journey">
  <div class="device">
    <div class="screen"><canvas id="scr" width="{240 * SCALE}" height="{135 * SCALE}"></canvas>
    <span class="led"></span></div>
    <div class="brand"><span>M5STACK</span><span>CARDPUTER 240&#215;135</span>
    <span>{SCALE}&#215; scale</span></div>
  </div>
  <div class="jright">
    <div class="progress" id="prog"></div>
    <div class="stephead"><span class="stepnum" id="stepnum"></span>
    <h3 class="steptitle" id="steptitle"></h3>
    <span class="simtag">simulated</span></div>
    <div class="keysrow" id="keys"></div>
    <p class="stepnote" id="stepnote"></p>
  </div>
</div>

<h2 id="screens">every screen <span class="tag">&#8212; static gallery,
same DrawOps</span></h2>
<p class="note">All nine screens of the journey IA at a glance, rendered
from the exact draw-op lists <code>apps/tpms_preview</code> emits.</p>
<div class="gallery">{gallery}</div>

<h2 id="dashboard">web dashboard <span class="tag">opt-in, read-only,
simulated data</span></h2>
<p class="note">The dashboard compiles only in the opt-in build with
operator-provided credentials (it refuses an open AP) and stays read-only:
assignment and diagnostics happen at the device. Static mock of
<code>firmware/src/dashboard.cpp</code>.</p>
<div class="browser"><div class="bar"><span class="dot"></span>
<span class="dot"></span><span class="dot"></span>
<span class="url">http://192.168.4.1/</span></div>
<div class="webbody"><h1>TPMS passive monitor</h1>
<p class="webnote">read-only &#183; wheel assignment happens at the device
&#183; signal is a hint, not identity</p>
<div class="wgrid">{''.join(slots)}</div></div></div>
<div class="phone"><div class="webbody"><h1>TPMS passive monitor</h1>
<p class="webnote">read-only &#183; phone layout &#183; simulated</p>
<div class="wgrid">{''.join(slots[:2])}</div></div></div>

<h2 id="diag">diagnostics <span class="tag">honest by design</span></h2>
<div class="concept">
<h3>what exists today (real, fail-closed)</h3>
<p class="note">A bounded manual diagnostic session exists in code and is
host-tested: disabled by default, one outstanding request, tick()-enforced
timeouts, a request budget, strictly read-only. The radio step does not
exist and fails closed &#8212; no connection is ever attempted. Enabling a
session is a physical operator action at the serial console:</p>
<pre class="log">tpms-passive: scanning (passive mode; no scan requests transmitted)
diag on
diag=enabled (bounded session; radio step not implemented)
diag status
diag state=1 requests=0 replies=0 armed_not_transmitted=0</pre>
<h3>what would be required before any radio step</h3>
<p class="note">Owner approval of an operator-selected target sensor,
verified characteristic UUIDs, and a bounded asynchronous
connect/indicate/cleanup flow with host tests. Until then every surface
keeps saying the honest thing: <b>unavailable by design</b>. The DIAG screen
in the journey above is the implemented truth, not a promise.</p>
</div>

<h2 id="results">results, honestly</h2>
<p class="note">A "result" in this project is a verified per-wheel reading
with its age, source and availability &#8212; or an explicit
unavailable. The WHEEL and COMPARE screens above are the result surface:
voltage primary, both ages labelled, counters for judging whether the
passive path delivers awake frames at all. Every number on this page is
simulated; <b>no sensor has been read in this project</b>.</p>

<footer>generated from real DrawOps by <code>tools/render_previews.py</code>
&#183; regenerate:
<code>build-host/apps/tpms_preview/tpms_preview &gt; scenes.json &amp;&amp;
python3 tools/render_previews.py scenes.json {out_path}</code>
&#183; see <code>specs/changes/TPMS-003-ux/design.md</code></footer>
</div>
<script>{js}
</script>
</body></html>
"""
    out_path.write_text(html, encoding="utf-8")
    print(f"wrote {out_path} ({out_path.stat().st_size} bytes, "
          f"{len(scenes)} scenes, structural asserts passed)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
