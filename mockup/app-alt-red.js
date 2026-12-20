/* SPDX-License-Identifier: AGPL-3.0-only */
/* InfeKt-FM1 GUI mockup — tactile hardware skin, Virus Red colorway (opened
 * via index-alt-red.html): renders every page from the shared layout tables
 * (layout.js, generated from resources/ui/layout.json) with the plugin's
 * layout algorithm and drawing primitives (src/gui/LayoutEngine.cpp,
 * src/gui/*.cpp), plus the same-slot interaction controls: WAVE dropdown,
 * numeric drag/type fields, segmented states and pickers. Knobs and panels
 * match the hardware reference photo (image_3ff21ceb.jpg); the shared theme
 * tables stay untouched. */
(() => {
const D = window.FM1, UI = window.UI, T = UI.theme, M = UI.metrics;
for (const [k, v] of Object.entries(T)) document.documentElement.style.setProperty("--" + k, v);
/* tactile chrome palette (index-alt-red only): charcoal with Virus Red
 * accents. The chassis, panels, caps and text stay neutral; only the accent
 * family below changes. Recolours everything drawn inline from the theme and
 * is re-emitted as CSS vars for the classed controls. Geometry is untouched. */
const TSKIN = {
  bg: "#33383e", header: "#282c30", headerLine: "#0a0c0f",
  tab: "#26292e", tabLine: "#0b0d10", tabText: "#a7b0bc",
  tabOn: "#30343a", tabOnLine: "#0b0d10", tabOnText: "#ffffff",
  panel: "#212429", panelLine: "#0b0d10", panelHead: "#1a1d21",
  knob: "#2e3238", knobRim: "#565d68", knobRimHot: "#c6cfdb",
  track: "#14171b", well: "#0c1014", wellLine: "#3a4148",
  led: "#272a2f", ledOff: "#3f4750", ledOn: "#ff3b30",
  button: "#272b30", buttonLine: "#0b0d10", buttonText: "#cdd4de", buttonHot: "#9aa4b0",
  lcd: "#0a0e13", lcdLine: "#06070a",
  accent: "#ff3b30", edited: "#ffb454",
};
Object.assign(T, TSKIN);
for (const [k, v] of Object.entries(TSKIN)) document.documentElement.style.setProperty("--" + k, v);
const canvas = document.getElementById("canvas");
const pid = b => "p" + String(b).padStart(3, "0");

/* ------------------------------------------------------------ state */
const state = {};
for (let b = 0; b < 256; b++) state[pid(b)] = D.init[b];
[0, 0, 100, 64, 0, 0, 0, 57].forEach((v, i) => (state["s" + i] = v));
for (let i = 0; i < 12; i++) state["r" + i] = 0;
Object.assign(state, { wglide: 5, maxVoices: 32, resampler: 3, reverbFull: 0, oscClean: 0, filterSmooth: 0, limiter: 0, hostBpm: 0, bypass: 0 });
const defaults = { ...state };
let loaded = { ...state };
let source = { bank: 2, slot: 0 };
const listeners = {}, globals = [];
const on = (id, f) => (listeners[id] ||= []).push(f);
function set(id, v) {
  const r = paramRange(id);
  v = Math.max(r.min, Math.min(r.max, Math.round(v)));
  if (state[id] === v) return;
  state[id] = v;
  (listeners[id] || []).forEach(f => f());
  globals.forEach(f => f(id));
}

/* ------------------------------------------------------------ parameters */
const ROUTE_BYTES = [193, 196, 198, 201, 203, 205, 232, 235, 238, 207, 209, 139];
const WAVE_ENUM_BYTES = new Set([68, 80, 136, 169]);
const NOTES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"];
const isReverb = () => state.p112 >= 2 && state.p112 <= 4;
const byteOf = id => (/^p\d{3}$/.test(id) ? +id.slice(1) : -1);
const metaOf = b => D.meta[b] || { k: "NUM", e: null, m: 0 };
function kindOf(b) {
  if (b === 117) return isReverb() ? "ROOM" : "NUM";
  if (b === 118) return isReverb() ? "NUM" : metaOf(b).k;   /* (SHAPE in a delay, DAMPING in a reverb) */
  return metaOf(b).k;
}
function enumOf(b) {
  if (b === 117) return null;
  if (b === 118 && isReverb()) return null;
  return metaOf(b).e;
}
function uiMaxOf(b) {
  const k = kindOf(b), m = metaOf(b).m;
  if (b === 117) return isReverb() ? 3 : 127;
  if (b === 118) return isReverb() ? 127 : (m || 7);
  if (k === "ROOM" || k === "PLUS1") return m || 3;
  if (k === "UNI") return m || 15;
  return 127;
}
function paramRange(id) {
  if (byteOf(id) >= 0 || /^s\d$/.test(id)) return { min: 0, max: 127 };
  if (id === "wglide") return { min: 0, max: 15 };
  if (id === "maxVoices") return { min: 1, max: 128 };
  if (id === "resampler") return { min: 0, max: 3 };
  if (/^r\d+$/.test(id)) return { min: 0, max: 2 };
  return { min: 0, max: 1 };
}
function knobRange(id) {
  const b = byteOf(id);
  if (b >= 0) return { min: 0, max: uiMaxOf(b) };
  return paramRange(id);
}
const bipolar = id => { const b = byteOf(id); return b >= 0 && ["BI", "SEMI"].includes(kindOf(b)); };
const RESAMPLING = ["OFF (HOST RATE)", "LOW", "MEDIUM", "HIGH"];

function fmt(id, v) {
  const b = byteOf(id);
  if (b >= 0) {
    const e = enumOf(b);
    if (e) {
      const names = D.enums[e];
      if (v < names.length) return names[v];
      return WAVE_ENUM_BYTES.has(b) ? "WAVE " + (v - names.length + 3) : "RAW " + v;
    }
    const um = uiMaxOf(b);
    switch (kindOf(b)) {
      case "BI": case "SEMI": return (v >= 64 ? "+" : "") + (v - 64);
      case "BPM": return String(v + 63);
      case "OFFON": case "O3ON": return v ? "ON" : "OFF";
      case "ROOM": case "PLUS1": return v > um ? "RAW " + v : String(v + 1);
      case "UNI": return v > um ? "RAW " + v : v === 0 ? "OFF" : String(Math.min(v + 1, 12));
      case "NOTE": return NOTES[v % 12] + (Math.floor(v / 12) - 1);
      case "SHAPE": return v === 0 ? "SINE" : v === 64 ? "SAW" : v === 127 ? "SQUARE" : String(v);
      case "WPW": return v === 0 ? "SINE" : v === 1 ? "TRI" : v <= 64 ? "WAVE " + v : String(v);
    }
    return String(v);
  }
  if (id === "s1") return D.enums.SHLAY[v] ?? "RAW " + v;
  if (id === "s6") return D.enums.SHTAIL[v] ?? "RAW " + v;
  if (id === "s0" || id === "s4" || id === "s5") return v === 0 ? "OFF" : String(v);
  if (id === "resampler") return RESAMPLING[v];
  if (["reverbFull", "oscClean", "filterSmooth", "limiter", "hostBpm", "bypass"].includes(id)) return v ? "ON" : "OFF";
  return String(v);
}
/* the combo's entries: [value, text]; a route byte adds the shimmer targets */
function comboEntries(id) {
  const b = byteOf(id), v = state[id], out = [];
  let count;
  if (b >= 0) { const e = enumOf(b); const n = e ? D.enums[e].length : 0; count = e ? (metaOf(b).m ? metaOf(b).m + 1 : n) : 2; }
  else if (id === "s1") count = D.enums.SHLAY.length;
  else if (id === "s6") count = 2;
  else if (id === "resampler") count = 4;
  else count = 2;
  for (let i = 0; i < count; i++) out.push([String(i), fmt(id, i)]);
  if (v >= count) out.push([String(v), fmt(id, v)]);
  if (ROUTE_BYTES.includes(b)) { out.push(["r1", "SHIM AMT"]); out.push(["r2", "SHIM MOD"]); }
  return out;
}
function comboValue(id) {
  const ri = ROUTE_BYTES.indexOf(byteOf(id));
  if (ri >= 0 && state["r" + ri] > 0) return "r" + state["r" + ri];
  return String(state[id]);
}
function comboSet(id, value) {
  const ri = ROUTE_BYTES.indexOf(byteOf(id));
  if (value[0] === "r") { set("r" + ri, +value.slice(1)); set(id, ri === 11 ? 3 : 0); (listeners[id] || []).forEach(f => f()); return; }
  if (ri >= 0) set("r" + ri, 0);
  set(id, +value);
}

/* ------------------------------------------------------------ drawing helpers */
function box(cls, x, y, w, h, parent = canvas, tag = "div") {
  const e = document.createElement(tag);
  if (cls) e.className = cls;
  Object.assign(e.style, { left: x + "px", top: y + "px", width: w + "px", height: h + "px" });
  parent.appendChild(e);
  return e;
}
function text(str, x, y, w, h, o = {}, parent = canvas) {
  const e = box("txt" + (o.align === "c" ? " c" : o.align === "r" ? " r" : ""), x, y, w, h, parent);
  Object.assign(e.style, { fontSize: o.size + "px", fontWeight: o.weight || 700, color: o.color || T.label,
    letterSpacing: (o.track || 0) * o.size + "px" });
  e.textContent = str;
  return e;
}
const NS = "http://www.w3.org/2000/svg";
function svgEl(tag, attrs, parent) {
  const e = document.createElementNS(NS, tag);
  for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, v);
  parent.appendChild(e);
  return e;
}
const A0 = -135, A1 = 135;
function pt(cx, cy, a, r) { const t = a * Math.PI / 180; return [cx + r * Math.sin(t), cy - r * Math.cos(t)]; }
function arcD(cx, cy, r, a0, a1) {
  if (a1 < a0) [a0, a1] = [a1, a0];
  if (a1 - a0 < 0.5) return "";
  const [x0, y0] = pt(cx, cy, a0, r), [x1, y1] = pt(cx, cy, a1, r);
  return `M${x0} ${y0}A${r} ${r} 0 ${a1 - a0 > 180 ? 1 : 0} 1 ${x1} ${y1}`;
}
/* a knob in a size x size square: shadow, track arc, glowing value arc,
 * knurled skirt, flat charcoal cap, dark outline, hairline top bevel, pointer.
 * Mockup-only tactile skin (index-alt-red.html) designed to speak the same
 * language as the brushed panels: lit from above, no dome hotspot, thin dark
 * border like the panel outline, bevel highlight like the panel edge. */
const KSKIN = {
  face: "#2c3036",                    /* flat charcoal cap — panel family */
  skirt: "rgba(10,12,15,.6)",           /* knurl grooves, soft */
  edge: "#0b0d10",                      /* outline, like the panel border */
  bevel: "rgba(255,255,255,.10)",       /* hairline top bevel, like .sec */
  bevelHot: "rgba(255,255,255,.38)",    /* hover/drag state */
  track: "rgba(172,182,196,.26)",       /* unlit ring behind the value arc */
  glow: "rgba(255,59,48,.26)",          /* arc bloom, inner (Virus Red) */
  halo: "rgba(255,59,48,.13)",          /* arc bloom, outer (Virus Red) */
  shadow: "rgba(0,0,0,.38)",            /* drop shadow under the cap */
  ptr: "#e6ecf3",                       /* pointer line */
};
let kUid = 0;
function knob(parent, x, y, size, center = false) {
  const s = svgEl("svg", { class: "k", width: size, height: size }, parent);
  Object.assign(s.style, { left: x + "px", top: y + "px" });
  const c = size / 2, r = size * 0.425, sw = size * 0.07;
  const uid = ++kUid, defs = svgEl("defs", {}, s);
  const shade = svgEl("radialGradient", { id: "kshade" + uid }, defs);
  svgEl("stop", { offset: ".62", "stop-color": KSKIN.shadow }, shade);
  svgEl("stop", { offset: "1", "stop-color": "rgba(0,0,0,0)" }, shade);
  /* soft drop shadow so the cap sits on the panel */
  svgEl("circle", { cx: c, cy: c + size * 0.045, r: size * 0.36, fill: `url(#kshade${uid})` }, s);
  /* track + value ring with a two-pass bloom */
  svgEl("path", { d: arcD(c, c, r, A0, A1), stroke: KSKIN.track, "stroke-width": sw, fill: "none", "stroke-linecap": "round" }, s);
  const halo = svgEl("path", { stroke: KSKIN.halo, "stroke-width": sw * 2.2, fill: "none", "stroke-linecap": "round" }, s);
  const bloom = svgEl("path", { stroke: KSKIN.glow, "stroke-width": sw * 1.4, fill: "none", "stroke-linecap": "round" }, s);
  const val = svgEl("path", { stroke: T.accent, "stroke-width": sw, fill: "none", "stroke-linecap": "round" }, s);
  /* knurled skirt: fine grooves around the cap edge */
  const ticks = 48, kr = size * 0.272, dash = (2 * Math.PI * kr) / (ticks * 2);
  svgEl("circle", { cx: c, cy: c, r: kr, fill: "none", stroke: KSKIN.skirt, "stroke-width": size * 0.055,
    "stroke-dasharray": `${dash.toFixed(2)} ${dash.toFixed(2)}` }, s);
  /* flat charcoal cap with the panel's dark outline */
  const body = svgEl("circle", { cx: c, cy: c, r: size * 0.3, fill: KSKIN.face, stroke: KSKIN.edge, "stroke-width": 1 }, s);
  /* hairline top bevel on the cap, like the panel's top edge */
  const bevel = svgEl("path", { d: arcD(c, c, size * 0.288, -118, -8), stroke: KSKIN.bevel, "stroke-width": 1.2,
    fill: "none", "stroke-linecap": "round" }, s);
  if (center) {
    const [tx0, ty0] = pt(c, c, 0, size * 0.305), [tx1, ty1] = pt(c, c, 0, size * 0.365);
    svgEl("line", { x1: tx0, y1: ty0, x2: tx1, y2: ty1, stroke: "rgba(200,210,222,.5)", "stroke-width": 1.5, "stroke-linecap": "round" }, s);
  }
  const ptr = svgEl("line", { stroke: KSKIN.ptr, "stroke-width": Math.max(1.6, size * 0.055), "stroke-linecap": "round" }, s);
  return {
    el: s,
    draw(n, from, hot) {
      const a = A0 + n * (A1 - A0), d = arcD(c, c, r, from, a);
      val.setAttribute("d", d);
      bloom.setAttribute("d", d);
      halo.setAttribute("d", d);
      const [x0, y0] = pt(c, c, a, size * 0.09), [x1, y1] = pt(c, c, a, size * 0.26);
      ptr.setAttribute("x1", x0); ptr.setAttribute("y1", y0); ptr.setAttribute("x2", x1); ptr.setAttribute("y2", y1);
      bevel.setAttribute("stroke", hot ? KSKIN.bevelHot : KSKIN.bevel);
    },
  };
}

/* ------------------------------------------------------------ the LCD */
let lcdParam, lcdName, lcdSrc, lcdEdited;
function showParam(c) {
  if (!lcdParam) return;
  const name = isReverb() && c.alt ? "REVERB " + c.alt : c.n;
  lcdParam.innerHTML = "";
  lcdParam.append(name + "   ");
  const b = document.createElement("b");
  b.style.color = T.lcdValue;
  b.textContent = fmt(c.id, state[c.id]);
  lcdParam.append(b);
}

/* ------------------------------------------------------------ controls */
const ctxControls = [];
/* mockup-local FX gating (the shared layout table only flags FULL, LAYERS and
 * TAIL): with the FX mode selector OFF everything mutes — the MODE selector
 * too, as a muted state it stays clickable — and the delay clock only speaks
 * in the delay mode. */
const FX_OFF_MUTE = new Set(["p114", "p115", "p116", "p117", "p118", "p119", "reverbFull"]);
function ctxOffFor(c) {
  if (c.id === "p112") return () => state.p112 === 0;        /* the FX switch reads as off */
  if (c.ctx === "reverb") return () => !isReverb();
  if (c.ctx) return () => isReverb();
  if (c.id === "p148") return () => state.p112 === 0;        /* delay clock / reverb pre-delay clock */
  if (FX_OFF_MUTE.has(c.id)) return () => state.p112 === 0;  /* asleep while the FX is off */
  return null;
}
const labelOf = c => (isReverb() && c.alt ? c.alt : c.l);

/* ------------------------------------------------------------ interaction model
 * Same slots, richer affordances: small 2–4-state parameters become segmented
 * controls; large/discrete lists become same-slot pickers; bipolar knobs get
 * a centre detent. Nothing moves. */
const SEGMENTS = {
  p158: { options: [["NEG", 0], ["POS", 1]] },                              // FILTER 1 ENV POL
  p159: { options: [["NEG", 0], ["POS", 1]] },                              // FILTER 2 ENV POL
  p035: { options: [["SQR", 0], ["TRI", 1]], get: v => (v > 0 ? 1 : 0) },   // SUB SHAPE
  p102: { options: [["L", 0], ["LR", 1], ["R", 2]], get: v => (v > 2 ? 0 : v) }, // INPUT SELECT
  p053: { options: [["SER 4", 0], ["SER 6", 1], ["PAR", 2], ["SPL", 3]], grid: true }, // ROUTING
  p070: { options: [["POLY", 0], ["MONO", 1]] },                            // LFO 1 MODE
  p082: { options: [["POLY", 0], ["MONO", 1]] },                            // LFO 2 MODE
  p137: { options: [["POLY", 0], ["MONO", 1]] },                            // LFO 3 MODE
  p153: { options: [["STEP", 0], ["GLIDE", 1], ["STEP 2", 2], ["GLIDE 2", 3]], grid: true } // SMOOTH
};

const PICKERS = {
  p019: { kind: "wave", min: 0, max: 64, layout: "p5", title: "OSC 1 WAVE" },
  p024: { kind: "wave", min: 0, max: 64, layout: "p5", title: "OSC 2 WAVE" }
};

/* Drag fields. Click to type, drag to change, wheel to step. */
const NUMFIELDS = {
  p097: {
    min: 0, max: 15, dragPx: 5,
    label: v => v === 0 ? "OFF" : fmt("p097", v) + "v",
    editMin: 0, editMax: 12, editValue: v => v === 0 ? 0 : parseInt(fmt("p097", v), 10),
    fromEdit: v => v <= 0 ? 0 : Math.min(11, Math.max(1, v - 1))
  },
  maxVoices: {
    min: 1, max: 128, dragPx: 0.75,
    label: v => fmt("maxVoices", v) + "v",
    editMin: 1, editMax: 128, editValue: v => v, fromEdit: v => v
  },
  p130: {
    min: 0, max: 127, dragPx: 1,
    label: v => patternLabel(v),
    editMin: 0, editMax: 127, editValue: v => v, fromEdit: v => v
  },
  p131: {
    min: 0, max: 3, dragPx: 4,
    label: v => fmt("p131", v),
    editMin: 1, editMax: 4, editValue: v => v + 1, fromEdit: v => v - 1
  },
  p144: {
    min: 0, max: 127, dragPx: 0.75,
    label: v => fmt("p144", v),
    editMin: 63, editMax: 190, editValue: v => v + 63, fromEdit: v => v - 63
  }
};

/* WAVE is a dropdown, not a knob. */
const WAVE_DROPDOWNS = new Set(["p019", "p024"]);

function waveLabel(v) {
  if (v === 0) return "SINE";
  if (v === 1) return "TRI";
  if (v === 64) return "WIDE PULSE";
  return "WAVE " + v;
}
function patternLabel(v) {
  if (v === 0 || v > 61) return "STR";
  return "PAT " + v;
}
function segCurrent(id, v) {
  const spec = SEGMENTS[id];
  return spec && spec.get ? spec.get(v) : v;
}

let pickerEl = null, pickerScrim = null;
function pickerKey(e) { if (e.key === "Escape") closePicker(); }
function closePicker() {
  if (pickerEl) { pickerEl.remove(); pickerEl = null; }
  if (pickerScrim) { pickerScrim.remove(); pickerScrim = null; }
  document.removeEventListener("keydown", pickerKey);
}
function openPicker(c, anchor) {
  const spec = PICKERS[c.id];
  if (!spec) return;
  closePicker();

  const scrim = document.createElement("div");
  scrim.className = "picker-scrim";
  scrim.onclick = closePicker;

  const el = document.createElement("div");
  el.className = "picker";

  const head = document.createElement("div");
  head.className = "picker-head";
  const title = document.createElement("span");
  title.className = "picker-title";
  title.textContent = spec.title || c.n;
  const cur = document.createElement("span");
  cur.className = "picker-value";
  cur.textContent = fmt(c.id, state[c.id]);
  const close = document.createElement("button");
  close.className = "picker-close";
  close.textContent = "×";
  close.onclick = closePicker;
  head.append(title, cur, close);

  const body = document.createElement("div");
  body.className = "picker-body";

  if (spec.kind === "number") {
    const row = document.createElement("div");
    row.className = "picker-num";
    const minus = document.createElement("button");
    minus.textContent = "−";
    const input = document.createElement("input");
    input.type = "number";
    input.min = spec.min; input.max = spec.max; input.step = spec.step || 1;
    input.value = spec.disp(state[c.id]);
    const plus = document.createElement("button");
    plus.textContent = "+";
    const commit = () => {
      let v = parseInt(input.value, 10);
      if (isNaN(v)) return;
      v = Math.max(spec.min, Math.min(spec.max, v));
      set(c.id, spec.raw(v));
      showParam(c);
      input.value = spec.disp(state[c.id]);
    };
    minus.onclick = () => { input.value = spec.disp(state[c.id]) - (spec.step || 1); commit(); };
    plus.onclick = () => { input.value = spec.disp(state[c.id]) + (spec.step || 1); commit(); };
    input.addEventListener("keydown", e => { if (e.key === "Enter") commit(); });
    row.append(minus, input, plus);
    body.append(row);
    requestAnimationFrame(() => { input.focus(); input.select(); });
  } else {
    const grid = document.createElement("div");
    grid.className = "picker-grid " + spec.layout;
    for (let v = spec.min; v <= spec.max; v++) {
      const b = document.createElement("button");
      b.textContent = spec.kind === "wave" ? waveLabel(v)
                    : spec.kind === "pattern" ? patternLabel(v)
                    : fmt(c.id, v);
      b.title = b.textContent;
      if (v === state[c.id]) b.classList.add("on");
      b.onclick = () => { set(c.id, v); showParam(c); closePicker(); };
      grid.append(b);
    }
    body.append(grid);
  }

  el.append(head, body);
  document.body.append(scrim, el);
  const r = anchor.getBoundingClientRect();
  const w = el.offsetWidth || 360, h = el.offsetHeight || 320;
  let left = Math.min(Math.max(8, r.left), window.innerWidth - w - 8);
  let top = r.bottom + 6;
  if (top + h > window.innerHeight - 8) top = Math.max(8, r.top - h - 6);
  el.style.left = left + "px";
  el.style.top = top + "px";
  pickerEl = el;
  pickerScrim = scrim;
  document.addEventListener("keydown", pickerKey);
}


/* p118 is the delay LFO shape combo in delay modes and the reverb damping
 * knob in reverb modes.  Both live in the same slot; the mode picks one. */
function dampingControl(c, x, y, w, h, small) {
  const root = box("ctl", x, y, w, h);
  const labelH = small ? 13 : 15, labelY = small ? 34 : 48, size = small ? M.fSmallLabel : M.fLabel;
  const label = text(c.l, 0, labelY, w, labelH, { size, color: T.label, align: "c", track: 0.02 }, root);
  let hot = false, drag = false;
  const relabel = () => {
    const showValue = isReverb() && (hot || drag);
    label.textContent = showValue ? fmt(c.id, state[c.id]) : labelOf(c);
    label.style.color = hot || drag ? T.labelHot : T.label;
  };

  const delayBody = box("", 0, 0, w, h, root);
  const reverbBody = box("", 0, 0, w, h, root);

  const sel = box("combo", 3, 13, w - 6, M.comboH, delayBody, "select");
  sel.style.fontSize = M.fCombo + "px";
  const rebuildDelay = () => {
    sel.innerHTML = "";
    for (const [v, t] of comboEntries(c.id)) { const o = document.createElement("option"); o.value = v; o.textContent = t; sel.appendChild(o); }
    sel.value = comboValue(c.id);
  };
  sel.addEventListener("change", () => { comboSet(c.id, sel.value); showParam(c); });

  const ks = small ? M.smallKnob : M.knob;
  const kx = 4, ky = small ? 2 : 4;
  const k = knob(reverbBody, kx, ky, ks, false);
  const readout = text("", 48, 16, w - 50, 16, { size: M.fValue, color: T.value }, reverbBody);
  const redrawKnob = () => {
    const r = knobRange(c.id), v = Math.max(r.min, Math.min(r.max, state[c.id]));
    const n = (v - r.min) / (r.max - r.min || 1);
    k.draw(n, A0, hot || drag);
    readout.textContent = fmt(c.id, state[c.id]);
  };
  let startY = 0, startV = 0, moved = false, suppressClick = false, clickTimer = 0;
  k.el.addEventListener("pointerdown", e => {
    k.el.setPointerCapture(e.pointerId);
    drag = true; moved = false; suppressClick = false;
    startY = e.clientY; startV = state[c.id];
    redraw(); showParam(c);
  });
  k.el.addEventListener("pointermove", e => {
    if (!drag) return;
    if (Math.abs(e.clientY - startY) > 2) moved = true;
    const r = knobRange(c.id), px = e.shiftKey ? 800 : 200;
    let nv = startV + (startY - e.clientY) / px * (r.max - r.min);
    nv = Math.max(r.min, Math.min(r.max, nv));
    set(c.id, nv);
    showParam(c);
  });
  const end = () => { suppressClick = moved; drag = false; redraw(); };
  k.el.addEventListener("pointerup", end);
  k.el.addEventListener("pointercancel", end);
  k.el.addEventListener("dblclick", () => { clearTimeout(clickTimer); set(c.id, defaults[c.id]); showParam(c); });
  k.el.addEventListener("wheel", e => {
    e.preventDefault();
    const r = knobRange(c.id);
    let nv = state[c.id] + (e.deltaY < 0 ? 1 : -1);
    nv = Math.max(r.min, Math.min(r.max, nv));
    set(c.id, nv); showParam(c);
  }, { passive: false });

  const redraw = () => {
    const rev = isReverb();
    delayBody.style.display = rev ? "none" : "";
    reverbBody.style.display = rev ? "" : "none";
    if (rev) redrawKnob(); else rebuildDelay();
    relabel();
  };
  root.addEventListener("mouseenter", () => { hot = true; redraw(); showParam(c); });
  root.addEventListener("mouseleave", () => { hot = false; redraw(); });
  on(c.id, redraw);
  on("p112", redraw);
  redraw();
  const ctxOff = ctxOffFor(c);
  if (ctxOff) ctxControls.push({ root, off: ctxOff });
  labels.push({ c, label, w });
  return root;
}

function control(c, x, y, w, h, small) {
  if (c.id === "p118") return dampingControl(c, x, y, w, h, small);
  const root = box("ctl", x, y, w, h);
  const labelH = small ? 13 : 15, labelY = small ? 34 : 48, size = small ? M.fSmallLabel : M.fLabel;
  const label = text(c.l, 0, labelY, w, labelH, { size, color: T.label, align: "c", track: 0.02 }, root);
  let hot = false, drag = false;
  const relabel = () => {
    const showValue = c.t === "knob" && (hot || drag);
    label.textContent = showValue ? fmt(c.id, state[c.id]) : labelOf(c);
    label.style.color = hot || drag ? T.labelHot : T.label;
  };
  let redraw = () => {};
  if (WAVE_DROPDOWNS.has(c.id)) {
    const sel = box("combo wavecombo", 3, 13, w - 6, M.comboH, root, "button");
    const val = document.createElement("span");
    val.className = "wave-value";
    sel.append(val);
    sel.title = "Open wave list";
    redraw = () => { val.textContent = waveLabel(state[c.id]); relabel(); };
    sel.addEventListener("click", () => openPicker(c, root));
    sel.addEventListener("wheel", e => {
      e.preventDefault();
      set(c.id, Math.max(0, Math.min(64, state[c.id] + (e.deltaY < 0 ? 1 : -1))));
      showParam(c);
    }, { passive: false });
  } else if (NUMFIELDS[c.id]) {
    const def = NUMFIELDS[c.id];
    /* same proportions as the dropdown strips beside it */
    const field = box("numfield", 3, 13, w - 6, M.comboH, root);
    const val = document.createElement("span");
    val.className = "numfield-value";
    field.append(val);
    field.title = "Click to type; drag up/down to change; wheel steps";
    let editing = false;
    const edit = () => {
      if (editing) return;
      editing = true;
      const input = document.createElement("input");
      input.className = "numfield-input";
      input.type = "number";
      input.inputMode = "numeric";
      input.min = def.editMin;
      input.max = def.editMax;
      input.step = 1;
      input.value = def.editValue(state[c.id]);
      field.appendChild(input);
      input.focus();
      input.select();
      let done = false;
      const finish = commit => {
        if (done) return;
        done = true;
        if (commit) {
          const v = parseInt(input.value, 10);
          if (!isNaN(v)) {
            const shown = Math.max(def.editMin, Math.min(def.editMax, v));
            const raw = def.fromEdit(shown);
            set(c.id, Math.max(def.min, Math.min(def.max, raw)));
            showParam(c);
          }
        }
        input.remove();
        editing = false;
        redraw();
      };
      input.addEventListener("pointerdown", e => e.stopPropagation());
      input.addEventListener("pointerup", e => e.stopPropagation());
      input.addEventListener("click", e => e.stopPropagation());
      input.addEventListener("keydown", e => {
        if (e.key === "Enter") { e.preventDefault(); finish(true); }
        else if (e.key === "Escape") { e.preventDefault(); finish(false); }
      });
      input.addEventListener("blur", () => finish(true));
    };
    redraw = () => { val.textContent = def.label(state[c.id]); relabel(); };
    let startY = 0, startV = 0, dragging = false, moved = false;
    field.addEventListener("pointerdown", e => {
      field.setPointerCapture(e.pointerId);
      dragging = true; moved = false; startY = e.clientY; startV = state[c.id];
      showParam(c);
    });
    field.addEventListener("pointermove", e => {
      if (!dragging) return;
      const px = e.shiftKey ? def.dragPx * 3 : def.dragPx;
      let nv = Math.round(startV + (startY - e.clientY) / px);
      nv = Math.max(def.min, Math.min(def.max, nv));
      if (nv !== state[c.id]) { moved = true; set(c.id, nv); showParam(c); }
    });
    const end = () => {
      if (!dragging) return;
      dragging = false;
      if (!moved) edit();
    };
    field.addEventListener("pointerup", end);
    field.addEventListener("pointercancel", () => { dragging = false; });
    field.addEventListener("wheel", e => {
      e.preventDefault();
      set(c.id, Math.max(def.min, Math.min(def.max, state[c.id] + (e.deltaY < 0 ? 1 : -1))));
      showParam(c);
    }, { passive: false });
  } else if (SEGMENTS[c.id]) {
    const spec = SEGMENTS[c.id];
    const cls = "seg" + (spec.grid ? " grid" : "") + (spec.compact ? " compact" : "");
    const wrap = box(cls, 3, 13, w - 6, spec.grid ? 30 : 26, root);
    const btns = spec.options.map(([txt, val]) => {
      const b = document.createElement("button");
      b.type = "button";
      b.textContent = txt;
      b.dataset.v = String(val);
      b.title = txt;
      wrap.appendChild(b);
      b.addEventListener("click", () => { set(c.id, val); showParam(c); redraw(); });
      return b;
    });
    redraw = () => {
      const cur = String(segCurrent(c.id, state[c.id]));
      btns.forEach(b => b.classList.toggle("on", b.dataset.v === cur));
      relabel();
    };
  } else if (c.t === "knob" || c.t === "knobv") {
    const ks = small ? M.smallKnob : M.knob;
    const kx = c.t === "knobv" ? 4 : Math.round((w - ks) / 2), ky = small ? 2 : 4;
    const k = knob(root, kx, ky, ks, bipolar(c.id));
    let readout = null;
    if (c.t === "knobv")
      readout = text("", 48, 16, w - 50, 16, { size: M.fValue, color: T.value }, root);
    let pickHint = null;   /* picker hint glyph removed; the knob itself opens the picker */
    redraw = () => {
      const r = knobRange(c.id), v = Math.max(r.min, Math.min(r.max, state[c.id]));
      const n = (v - r.min) / (r.max - r.min || 1);
      const from = bipolar(c.id) ? A0 + ((64 - r.min) / (r.max - r.min)) * (A1 - A0) : A0;
      k.draw(n, from, hot || drag);
      if (readout) readout.textContent = fmt(c.id, state[c.id]);
      relabel();
    };
    let startY = 0, startV = 0, moved = false, suppressClick = false, clickTimer = 0;
    k.el.addEventListener("pointerdown", e => {
      k.el.setPointerCapture(e.pointerId);
      drag = true; moved = false; suppressClick = false;
      startY = e.clientY; startV = state[c.id];
      redraw(); showParam(c);
    });
    k.el.addEventListener("pointermove", e => {
      if (!drag) return;
      if (Math.abs(e.clientY - startY) > 2) moved = true;
      const r = knobRange(c.id), px = e.shiftKey ? 800 : 200;
      let nv = startV + (startY - e.clientY) / px * (r.max - r.min);
      nv = Math.max(r.min, Math.min(r.max, nv));
      if (bipolar(c.id) && Math.abs(nv - 64) <= 2) nv = 64;
      set(c.id, nv);
      showParam(c);
    });
    const end = () => { suppressClick = moved; drag = false; redraw(); };
    k.el.addEventListener("pointerup", end);
    k.el.addEventListener("pointercancel", end);
    k.el.addEventListener("dblclick", () => { clearTimeout(clickTimer); set(c.id, defaults[c.id]); showParam(c); });
    k.el.addEventListener("wheel", e => {
      e.preventDefault();
      const r = knobRange(c.id);
      let nv = state[c.id] + (e.deltaY < 0 ? 1 : -1);
      nv = Math.max(r.min, Math.min(r.max, nv));
      if (bipolar(c.id) && Math.abs(nv - 64) <= 2) nv = 64;
      set(c.id, nv); showParam(c);
    }, { passive: false });
    if (PICKERS[c.id]) {
      const open = e => { e.stopPropagation(); openPicker(c, root); };
      if (readout) {
        readout.style.cursor = "pointer";
        readout.title = "Click to choose";
        readout.addEventListener("click", open);
      }
      if (pickHint) pickHint.addEventListener("click", open);
      k.el.addEventListener("click", e => {
        e.stopPropagation();
        if (suppressClick) { suppressClick = false; return; }
        clearTimeout(clickTimer);
        clickTimer = setTimeout(() => openPicker(c, root), 220);
      });
    }
  } else if (c.t === "combo") {
    const sel = box("combo", 3, 13, w - 6, M.comboH, root, "select");
    sel.style.fontSize = M.fCombo + "px";
    redraw = () => {
      sel.innerHTML = "";
      for (const [v, t] of comboEntries(c.id)) { const o = document.createElement("option"); o.value = v; o.textContent = t; sel.appendChild(o); }
      sel.value = comboValue(c.id);
      relabel();
    };
    sel.addEventListener("change", () => { comboSet(c.id, sel.value); showParam(c); });
    const ri = ROUTE_BYTES.indexOf(byteOf(c.id));
    if (ri >= 0) on("r" + ri, () => redraw());
  } else {
    const btn = box("led", Math.round((w - M.ledW) / 2), 14, M.ledW, M.ledH, root, "button");
    const bar = box("", 9, 7, 20, 4, btn);
    bar.style.borderRadius = "2px";
    redraw = () => {
      const lit = !!state[c.id];
      btn.classList.toggle("on", lit);
      bar.style.background = lit ? T.accent : "transparent";
      bar.style.boxShadow = lit ? `0 0 3px color-mix(in srgb, ${T.accent} 55%, transparent)` : "none";
      relabel();
    };
    btn.addEventListener("click", () => { set(c.id, state[c.id] ? 0 : 1); showParam(c); });
  }
  root.addEventListener("mouseenter", () => { hot = true; redraw(); showParam(c); });
  root.addEventListener("mouseleave", () => { hot = false; redraw(); });
  on(c.id, redraw);
  if (byteOf(c.id) === 117 || c.alt) on("p112", redraw);
  redraw();
  const ctxOff = ctxOffFor(c);
  if (ctxOff) ctxControls.push({ root, off: ctxOff });
  labels.push({ c, label, w });
  return root;
}
const labels = [];

/* ------------------------------------------------------------ layout (LayoutEngine.cpp) */
function layoutNode(node, x, y, w, h, out) {
  if (node.section) { out.push({ sec: node.section, x, y, w, h }); return; }
  const items = node.items, horiz = node.dir === "h";
  const total = (horiz ? w : h) - M.gap * (items.length - 1);
  let fixed = 0, weights = 0;
  for (const c of items) { if (c.px > 0) fixed += c.px; else weights += c.w; }
  const rem = Math.max(0, total - fixed);
  let pos = horiz ? x : y;
  for (const c of items) {
    const size = c.px > 0 ? c.px : (weights > 0 ? rem * c.w / weights : 0);
    const a = Math.round(pos), b = Math.round(pos + size);
    if (horiz) layoutNode(c, a, y, b - a, h, out); else layoutNode(c, x, a, w, b - a, out);
    pos += size + M.gap;
  }
}
function bodyOf(r) {
  return { x: r.x + M.bodyX, y: r.y + M.secHead + M.bodyTop, w: r.w - 2 * M.bodyX, h: r.h - M.secHead - M.bodyTop - M.bodyBottom };
}
function rowsLayout(rows, body, cellH) {
  const n = rows.length, gapY = Math.max(0, (body.h - n * cellH) / (n + 1));
  const cells = [], seps = [];
  rows.forEach((row, i) => {
    const yy = body.y + gapY + i * (cellH + gapY);
    if (i > 0) seps.push(Math.round(yy - gapY / 2));
    const sum = row.reduce((s, c) => s + c.w, 0);
    const s = Math.max(0, (body.w - sum) / row.length);
    let xx = body.x + s / 2;
    for (const c of row) { cells.push({ c, x: Math.round(xx), y: Math.round(yy), w: c.w, h: cellH }); xx += c.w + s; }
  });
  return { cells, seps };
}
function gridLayout(items, cols, body, cellH) {
  const colW = body.w / cols;
  let col = 0, row = 0;
  const pos = [];
  for (const c of items) { if (col + c.span > cols) { col = 0; row++; } pos.push({ c, col, row }); col += c.span; }
  const nRows = items.length ? row + 1 : 0, gapY = Math.max(0, (body.h - nRows * cellH) / (nRows + 1));
  return pos.map(p => {
    const iw = p.c.span > 1 ? Math.round(p.c.span * colW - 8) : p.c.w;
    return { c: p.c, x: Math.round(body.x + p.col * colW + (p.c.span * colW - iw) / 2),
             y: Math.round(body.y + gapY + p.row * (cellH + gapY)), w: iw, h: cellH };
  });
}

/* ------------------------------------------------------------ sections */
/* the DEFAULTS and PROJECT / GLOBAL panels (the product's custom sections) */
function defaultsPanel(body) {
  const bx = body.x, by = body.y, bw = body.w;
  const save = box("btn", bx + 4, by + 10, 140, 26, canvas, "button");
  save.textContent = "SAVE DEFAULTS";
  Object.assign(save.style, { fontFamily: "Manrope, sans-serif", fontWeight: "700",
    fontSize: M.fButton + "px", letterSpacing: (0.04 * M.fButton) + "px", borderColor: T.accent });
  text("UI ZOOM", bx + 4, by + 46, 70, 18, { size: M.fInfo, color: T.hint, track: 0.06 });
  text("AUTO", bx + 78, by + 46, 80, 18, { size: M.fInfo, color: T.title });
  text("RESAMPLING", bx + 180, by + 46, 90, 18, { size: M.fInfo, color: T.hint, track: 0.06 });
  text("HIGH", bx + 274, by + 46, 80, 18, { size: M.fInfo, color: T.title });
  text("SOUND DEFAULTS", bx + 4, by + 67, 108, 16, { size: M.fHint, weight: 700, color: T.hint, track: 0.06 });
  text("REV FULL ON   OSC CLEAN ON   FLT SMOOTH ON   LIMITER OFF",
       bx + 112, by + 67, Math.round(bw * 0.52) - 120, 16,
       { size: M.fHint, weight: 700, color: T.title, track: 0.03 });
  text("SAVE DEFAULTS STORES ZOOM, RESAMPLING, SOUND QUALITY AND LIMITER FOR NEW INSTANCES.",
       bx + 4, by + 86, Math.round(bw * 0.52) - 12, 15,
       { size: M.fHint, weight: 500, color: T.hint, track: 0.03 });
  const rx = bx + Math.round(bw * 0.52);
  const toggle = box("led", rx, by + 12, M.ledW, M.ledH, canvas, "button");
  const bar = box("", 9, 7, 20, 4, toggle);
  bar.style.borderRadius = "2px";
  bar.style.background = "transparent";
  text("SHOW RAW PATCH BYTES", rx + M.ledW + 10, by + 11, 220, 20,
       { size: M.fInfo, color: T.label, track: 0.04 });
  text("PRESERVED IN THE PATCH; THE RAW PAGE IS HIDDEN BY DEFAULT.",
       rx, by + 46, bw - (rx - bx) - 8, 18,
       { size: M.fHint, weight: 500, color: T.hint, track: 0.03 });
  text("FACTORY PATCHES USE 27 OF THE 60 UNNAMED BYTES.",
       rx, by + 66, bw - (rx - bx) - 8, 18,
       { size: M.fHint, weight: 500, color: T.hint, track: 0.03 });
  let on = false;
  toggle.onclick = () => {
    on = !on;
    toggle.classList.toggle("on", on);
    bar.style.background = on ? T.accent : "transparent";
    bar.style.boxShadow = on ? `0 0 3px color-mix(in srgb, ${T.accent} 55%, transparent)` : "none";
    if (window.__setRawPage) window.__setRawPage(on);
  };
}

function statePanel(body) {
  const rows = [
    ["PATCH / SHIMMER / ROUTES", "WITH THE PROJECT"],
    ["RESAMPLING", "PROJECT + DEFAULT"],
    ["MAX VOICES", "WITH THE PROJECT"],
    ["UI ZOOM", "GLOBAL + SESSION"],
    ["RAW PATCH BYTES", "PRESERVED / HIDDEN"],
  ];
  let y = body.y + 4;
  const col = Math.round(body.w * 0.60);
  for (const [k, v] of rows) {
    text(k, body.x + 8, y, col - 8, 17, { size: M.fHint, weight: 500, color: T.hint, track: 0.04 });
    text(v, body.x + col, y, body.w - col - 8, 17,
         { size: M.fHint, weight: 700, color: T.title, align: "r", track: 0.03 });
    y += 19;
  }
  if (body.h >= 145)
    text("SOUND SETTINGS FOLLOW THE PROJECT; UI PREFERENCES ARE GLOBAL.",
         body.x + 8, body.y + body.h - 20, body.w - 16, 16,
         { size: M.fHint, weight: 500, color: T.hint, track: 0.03 });
}

function section(r) {
  const s = r.sec;
  const frame = box("sec", r.x, r.y, r.w, r.h);
  frame.style.overflow = "hidden";
  box("sechead", -1, -1, r.w, M.secHead, frame);
  text(s.title, 17, 0, r.w - 25, M.secHead - 1, { size: M.fTitle, color: T.title, track: 0.08 }, frame);
  if (s.hint) text(s.hint, 0, 0, r.w - 9, M.secHead - 1, { size: M.fHint, weight: 500, color: T.hint, align: "r", track: 0.04 }, frame);
  const body = bodyOf(r);
  const cellH = s.small ? M.smallH : M.cellH;
  if (s.kind === "rows") {
    const { cells, seps } = rowsLayout(s.rows, body, cellH);
    for (const y of seps) { const l = box("", body.x, y, body.w, 1); l.style.background = T.sep; }
    for (const p of cells) control(p.c, p.x, p.y, p.w, p.h, s.small);
    if (s.title === "OUTPUT") outputMeter(body);
  } else if (s.kind === "grid") {
    for (const p of gridLayout(s.items, s.cols, body, cellH)) control(p.c, p.x, p.y, p.w, p.h, s.small);
  } else if (s.kind === "matrix") matrix(body);
  else if (s.kind === "chain") chain(body);
  else if (s.kind === "patch") patch(body);
  else if (s.kind === "defaults") defaultsPanel(body);
  else if (s.kind === "state") statePanel(body);
}

/* matrix: slot | source | arrow | destination | amount | value */
function matrixColumns(body) {
  const flex = body.w - (30 + 14 + 110 + 38) - 5 * 6;
  const srcW = flex / 2.15, dstW = flex - srcW;
  const xs = [body.x, body.x + 30 + 6];
  xs.push(xs[1] + srcW + 6); xs.push(xs[2] + 14 + 6); xs.push(xs[3] + dstW + 6); xs.push(xs[4] + 110 + 6);
  return { xs: xs.map(Math.round), srcW: Math.round(srcW), dstW: Math.round(dstW) };
}
function matrix(body) {
  const { xs, srcW, dstW } = matrixColumns(body);
  const head = { size: M.fMatrixHead, color: T.hint, track: 0.1 };
  text("SLOT", xs[0], body.y, 30, 18, head);
  text("SOURCE", xs[1], body.y, srcW, 18, head);
  text("DESTINATION", xs[3], body.y, dstW, 18, head);
  text("AMOUNT", xs[4], body.y, 110, 18, head);
  const rowH = (body.h - 18) / 9;
  UI.matrix.forEach(([slot, src, dst, amt], i) => {
    const y = Math.round(body.y + 18 + i * rowH), h = Math.round(body.y + 18 + (i + 1) * rowH) - y;
    if (i < 8) { const l = box("", body.x, y + h - 1, body.w, 1); l.style.background = T.sep; }
    const cy = y + Math.round((h - M.comboH) / 2);
    text(slot, xs[0], y, 30, h, { size: M.fMatrixSlot, color: T.label });
    const shared = i > 0 && UI.matrix[i - 1][1] === src;
    const nameOf = what => ({ id: pid(what === "s" ? src : what === "d" ? dst : amt), n: `MATRIX ${slot} ${what === "s" ? "SOURCE" : what === "d" ? "DESTINATION" : "AMOUNT"}` });
    if (shared) {
      const t = text("", xs[1] + 6, y, srcW - 6, h, { size: M.fCombo, weight: 500, color: T.hint });
      const upd = () => (t.textContent = "SAME: " + fmt(pid(src), state[pid(src)]));
      on(pid(src), upd); upd();
    } else bareCombo(nameOf("s"), xs[1], cy, srcW);
    const ar = document.createElementNS(NS, "svg");
    ar.setAttribute("width", 14); ar.setAttribute("height", 10);
    Object.assign(ar.style, { position: "absolute", left: xs[2] + "px", top: y + Math.round(h / 2) - 5 + "px" });
    svgEl("path", { d: "M1 5 H12 M8 1.5 L12 5 L8 8.5", stroke: T.hint, "stroke-width": 1.4, fill: "none" }, ar);
    canvas.appendChild(ar);
    bareCombo(nameOf("d"), xs[3], cy, dstW);
    hslider(nameOf("a"), xs[4], y, 110, h, xs[5], 38);
  });
}
function bareCombo(c, x, y, w) {
  const sel = box("combo", x, y, w, M.comboH, canvas, "select");
  sel.style.fontSize = M.fCombo + "px";
  const fill = () => {
    sel.innerHTML = "";
    for (const [v, t] of comboEntries(c.id)) { const o = document.createElement("option"); o.value = v; o.textContent = t; sel.appendChild(o); }
    sel.value = comboValue(c.id);
  };
  sel.addEventListener("change", () => { comboSet(c.id, sel.value); showParam(c); });
  on(c.id, fill);
  const ri = ROUTE_BYTES.indexOf(byteOf(c.id));
  if (ri >= 0) on("r" + ri, fill);
  fill();
}
function hslider(c, x, y, w, h, vx, vw) {
  const root = box("hs", x, y, w, h);
  const cy = Math.round(h / 2);
  const track = box("", 0, cy - 2, w, 4, root);
  Object.assign(track.style, { background: T.track, border: `1px solid ${T.wellLine}`, borderRadius: "2px" });
  const fill = box("", 0, cy - 2, 0, 4, root);
  fill.style.background = T.accent;
  const zero = box("", Math.round(w * 64 / 127), cy - 6, 1, 12, root);
  zero.style.background = "#565d68";
  const handle = box("", 0, cy - 6, 10, 12, root);
  Object.assign(handle.style, { background: "#2e3339", border: "1px solid #0b0d10",
    borderRadius: "2px", boxShadow: "inset 0 1px 0 rgba(255,255,255,.08)" });
  const val = text("", vx, y, vw, h, { size: M.fValue, color: T.title, align: "r" });
  const draw = () => {
    const v = state[c.id], n = v / 127, z = 64 / 127;
    fill.style.left = Math.round(Math.min(n, z) * w) + "px";
    fill.style.width = Math.round(Math.abs(n - z) * w) + "px";
    handle.style.left = Math.round(n * (w - 10)) + "px";
    val.textContent = fmt(c.id, v);
  };
  const at = e => { const r = root.getBoundingClientRect(); set(c.id, (e.clientX - r.left) / r.width * 127); showParam(c); };
  root.addEventListener("pointerdown", e => { root.setPointerCapture(e.pointerId); root.dataset.d = 1; at(e); });
  root.addEventListener("pointermove", e => { if (root.dataset.d) at(e); });
  root.addEventListener("pointerup", () => delete root.dataset.d);
  root.addEventListener("dblclick", () => set(c.id, 64));
  on(c.id, draw); draw();
}

/* the signal flow: lines of boxes with arrows, lit when the stage is in use */
const activity = {
  input: () => state.p101 > 0, dist: () => state.p228 > 0, chorus: () => state.p105 > 0,
  delay: () => state.p112 > 0, shimmer: () => isReverb() && state.s0 > 0,
  phaser: () => state.p213 > 0, eq: () => true, output: () => true,
};
function chain(body) {
  const lines = UI.chain.length, nodeH = 22, arrowW = 20;
  const gapY = Math.max(0, (body.h - lines * nodeH) / (lines + 1));
  const boxes = [];
  UI.chain.forEach((line, li) => {
    const total = line.reduce((s, n) => s + n[1], 0) + (line.length - 1) * arrowW;
    let x = Math.round(body.x + (body.w - total) / 2);
    const y = Math.round(body.y + gapY + li * (nodeH + gapY));
    line.forEach(([label, w, act], i) => {
      if (i > 0) {
        const ar = document.createElementNS(NS, "svg");
        ar.setAttribute("width", 12); ar.setAttribute("height", 10);
        Object.assign(ar.style, { position: "absolute", left: x + 4 + "px", top: y + 6 + "px" });
        svgEl("path", { d: "M0 5 H10 M6.5 1.5 L10 5 L6.5 8.5", stroke: T.hint, "stroke-width": 1.4, fill: "none" }, ar);
        canvas.appendChild(ar);
        x += arrowW;
      }
      const b = box("", x, y, w, nodeH);
      Object.assign(b.style, { background: T.well, border: `1px solid ${T.wellLine}`, borderRadius: "2px" });
      const t = text(label, 0, 0, w - 2, nodeH - 2, { size: M.fChain, color: T.label, align: "c", track: 0.04 }, b);
      boxes.push({ b, t, act });
      x += w;
    });
  });
  const upd = () => boxes.forEach(({ b, t, act }) => {
    const live = activity[act]();
    b.style.borderColor = live ? T.accent : T.wellLine;
    t.style.color = live ? "#ffffff" : T.hint;
  });
  globals.push(upd); upd();
}

function patch(body) {
  text("NAME", body.x + 8, body.y + 8, 50, 26, { size: M.fInfo, color: T.hint, track: 0.06 });
  const f = box("namef", body.x + 62, body.y + 8, 170, 26, canvas, "input");
  f.value = "Init Saw"; f.maxLength = 10; f.style.fontSize = "13px";
  const lines = [["SOURCE", () => sourceLabel()], ["BANKS", () => "FACTORY A / B READ-ONLY"],
                 ["SAVE AS", () => "WRITES A USER .SYX FILE"], ["FOLDER", () => "%APPDATA%\\InfeKt-FM1\\Patches"]];
  const vals = lines.map(([k], i) => {
    text(k, body.x + 8, body.y + 46 + i * 22, 70, 18, { size: M.fInfo, color: T.hint, track: 0.06 });
    return text("", body.x + 80, body.y + 46 + i * 22, body.w - 88, 18, { size: M.fInfo, color: T.title });
  });
  const upd = () => lines.forEach(([, f], i) => (vals[i].textContent = f()));
  globals.push(upd); upd();
}

/* ------------------------------------------------------------ output meters */
/* Passive demo reading: the same flat semantic-gradient bars as the editor. */
const DEMO_METER = { L: 0.32, R: 0.25, holdL: 0.45, holdR: 0.35 };
function meterPosition(level) {
  if (!(level > 0)) return 0;
  const db = 20 * Math.log10(level);
  if (db <= -60) return 0;
  if (db >= 0) return 1;
  return (db + 60) / 60;
}
function formatMeterDb(level) {
  if (!(level > 0)) return "-INF";
  const db = 20 * Math.log10(level);
  return (db > 0 ? "+" : "") + db.toFixed(1) + " dB";
}
function meterGradient(vertical = false) {
  const p = db => (Math.max(0, Math.min(1, (db + 60) / 60)) * 100).toFixed(3);
  const dir = vertical ? "to top" : "to right";
  return `linear-gradient(${dir}, ${T.meterGreen} 0%, ${T.meterGreen} ${p(-24)}%, ` +
         `${T.meterYellow} ${p(-12)}%, ${T.meterAmber} ${p(-6)}%, ${T.meterRed} 100%)`;
}
function meterBar(parent, x, y, w, h, level, hold, showHold) {
  const track = box("", x, y, w, h, parent);
  Object.assign(track.style, { background: T.meterTrack, border: `1px solid ${T.meterBorder}`, overflow: "hidden" });
  const fill = box("", 0, 0, w, h, track);
  Object.assign(fill.style, { left: "0px", top: "0px", width: "100%", height: "100%" });
  if (level > 1) {
    fill.style.background = T.meterRed;
  } else {
    const pos = meterPosition(level);
    fill.style.background = meterGradient();
    fill.style.clipPath = `inset(0 ${(100 * (1 - pos)).toFixed(3)}% 0 0)`;
  }
  if (showHold && hold > 0) {
    const hp = meterPosition(hold);
    const marker = box("", 0, 0, 1, h, track);
    Object.assign(marker.style, { left: (hp * 100).toFixed(3) + "%", top: "0px", width: "1px",
      height: "100%", transform: "translateX(-1px)", background: hold > 1 ? T.meterRed : T.meterHold });
  }
}
function verticalMeterBar(parent, x, y, w, h, level, hold, showHold) {
  const track = box("", x, y, w, h, parent);
  Object.assign(track.style, { background: T.meterTrack, border: `1px solid ${T.meterBorder}`, overflow: "hidden" });
  const fill = box("", 0, 0, w, h, track);
  Object.assign(fill.style, { left: "0px", top: "0px", width: "100%", height: "100%" });
  if (level > 1) {
    fill.style.background = T.meterRed;
  } else {
    const pos = meterPosition(level);
    fill.style.background = meterGradient(true);
    fill.style.clipPath = `inset(${(100 * (1 - pos)).toFixed(3)}% 0 0 0)`;
  }
  if (showHold && hold > 0) {
    const hp = meterPosition(hold);
    const marker = box("", 0, 0, w, 1, track);
    Object.assign(marker.style, { left: "0px", top: ((1 - hp) * 100).toFixed(3) + "%",
      width: "100%", height: "1px", background: hold > 1 ? T.meterRed : T.meterHold });
  }
}
function headerMeter() {
  const root = box("", 140, 15, 15, 28);
  root.id = "headerMeter";
  verticalMeterBar(root, 0, 0, 6, 28, DEMO_METER.L, DEMO_METER.holdL, true);
  verticalMeterBar(root, 9, 0, 6, 28, DEMO_METER.R, DEMO_METER.holdR, true);
}
function outputMeter(body) {
  const x = body.x, y = body.y + body.h - 13, w = body.w, h = 12;
  const root = box("", x, y, w, h);
  root.id = "outputMeter";
  const barW = w - 58;
  meterBar(root, 0, 1, barW, 4, DEMO_METER.L, DEMO_METER.holdL, true);
  meterBar(root, 0, 7, barW, 4, DEMO_METER.R, DEMO_METER.holdR, true);
  const shown = Math.max(DEMO_METER.holdL, DEMO_METER.holdR);
  text(formatMeterDb(shown), w - 54, 0, 54, h,
       { size: 8, color: shown > 1 ? T.meterRed : T.title, align: "r" }, root);
}

/* ------------------------------------------------------------ header, tabs, footer */
const sourceLabel = () => (source.bank === 2 ? "INIT" : (source.bank ? "B" : "A") + String(source.slot + 1).padStart(3, "0"));
function header() {
  const bg = box("", 0, 0, M.canvasW, M.headerH);
  /* flat titlebar plate with bevel edges, like the panels */
  Object.assign(bg.style, { background: "#282c30",
    boxShadow: "inset 0 1px 0 rgba(255,255,255,.04)" });
  const logo = text("", 14, 10, 160, 26, { size: M.fLogo, color: T.title, track: 0.03 });
  logo.innerHTML = `INFEKT<span style="position:static;color:${T.accent}">-FM1</span>`;
  logo.title = "ENGINE BY J0KERPACK — VERSION 0.1.0";
  logo.style.textShadow = "0 0 14px rgba(255,59,48,.35)";
  text("VA SYNTHESIZER", 15, 36, 160, 11, { size: M.fLogoSub, weight: 500, color: T.hint, track: 0.2 });
  headerMeter();

  const prev = box("btn", 172, 7, 24, 44, canvas, "button");
  const lcd = box("lcd", 196, 7, 352, 44);
  const next = box("btn", 548, 7, 24, 44, canvas, "button");
  prev.textContent = "<"; next.textContent = ">";
  prev.style.fontSize = next.style.fontSize = "13px";
  Object.assign(lcd.style, { background: T.lcd, border: `1px solid ${T.lcdLine}` });
  lcdSrc = text("INIT", 10, 6, 50, 22, { size: M.fLcdSource, color: T.lcdSource }, lcd);
  lcdName = text("Init Saw", 60, 4, 200, 24, { size: M.fLcdName, color: T.lcdName, track: 0.02 }, lcd);
  lcdEdited = text("", 260, 6, 80, 22, { size: M.fLcdParam, color: T.edited, align: "r", track: 0.06 }, lcd);
  lcdParam = text("HOVER OR DRAG A CONTROL", 10, 28, 330, 13, { size: M.fLcdParam, weight: 500, color: T.lcdParam, track: 0.02 }, lcd);
  lcdParam.style.whiteSpace = "pre";
  const step = d => {
    let i = source.bank === 2 ? (d > 0 ? -1 : 256) : source.bank * 128 + source.slot;
    i = (i + d + 256) % 256;
    source = { bank: i >> 7, slot: i & 127 };
    loaded = { ...state };
    refreshHeader();
  };
  prev.onclick = () => step(-1);
  next.onclick = () => step(1);

  let x = 584;
  for (const [label, w] of [["BROWSE", 72], ["INIT", 50], ["SAVE", 54], ["SAVE AS", 72], ["IMPORT", 66], ["EXPORT", 66]]) {
    const b = box("btn", x, 16, w, 26, canvas, "button");
    b.textContent = label;
    Object.assign(b.style, { fontSize: M.fButton + "px", letterSpacing: 0.04 * M.fButton + "px" });
    x += w + 5;
  }
  text("UI", 1004, 16, 24, 26, { size: M.fHint, color: T.hint, align: "r", track: 0.1 });
  const ui = box("combo", 1032, 16, 76, 26, canvas, "select");
  ui.style.fontSize = M.fCombo + "px";
  for (const t of ["AUTO", "90%", "100%", "110%", "125%", "150%", "200%"]) { const o = document.createElement("option"); o.textContent = t; ui.appendChild(o); }
}
function refreshHeader() {
  lcdSrc.textContent = sourceLabel();
  lcdName.textContent = source.bank === 2 ? "Init Saw" : D.factory[source.bank][source.slot];
  const edited = Object.keys(loaded).some(k => (k[0] === "p" || k[0] === "s" || k[0] === "r" || k === "wglide") && state[k] !== loaded[k]);
  lcdEdited.textContent = edited ? "EDITED" : "";
}

/* latency (EngineHost::latencyFor) for the footer */
function half(fi, fo, q) {
  const A = [60, 60, 80, 100][q], P = [0.38, 0.38, 0.42, 0.4535][q], low = Math.min(fi, fo);
  const tr = low - 2 * P * low;
  return Math.max(2, Math.ceil(((A - 7.95) / (14.36 * tr / fi) + 1) * 0.5));
}
function latency(host, mode) {
  if (mode <= 0 || host === 44100) return 128;
  return Math.round((128 + half(44100, host, mode)) * host / 44100 + half(host, 44100, mode));
}
let statusEl = null;
let layoutStatus = () => {};
function statusBand() {
  const x = 698, y = M.headerH + 11, w = M.canvasW - M.padX - x, h = 12;
  statusEl = text("", x, y, w, h,
                  { size: 9.5, weight: 500, color: T.footerText, align: "r", track: 0.04 });
  const status = statusEl;
  layoutStatus = () => {
    const raw = pages.length > 4 && pages[4].tab.style.display !== "none";
    const sx = raw ? M.padX + 5 * (M.tabW + M.tabGap) + 8
                   : M.padX + 4 * (M.tabW + M.tabGap) + 10;
    statusEl.style.left = sx + "px";
    statusEl.style.width = (M.canvasW - M.padX - sx) + "px";
    statusEl.style.fontSize = (raw ? 8 : 9.5) + "px";
    statusEl.style.letterSpacing = (raw ? 0.02 * 8 : 0.04 * 9.5) + "px";
  };
  layoutStatus();
  const upd = () => {
    const host = 48000, engine = state.resampler ? 44100 : host;
    const v = s => `<span style="position:static;color:${T.footerValue};font-weight:700">${s}</span>`;
    status.innerHTML = `ENGINE&nbsp;${v((engine / 1000).toFixed(1) + " kHz")}&nbsp;/&nbsp;HOST&nbsp;${v(host / 1000 + " kHz")}&nbsp;/&nbsp;LATENCY&nbsp;${v(latency(host, state.resampler))}&nbsp;/&nbsp;VOICES&nbsp;${v(state.maxVoices)}`;
  };
  globals.push(upd); upd();
}

const pages = [];
function tabs() {
  const bg = box("", 0, M.headerH, M.canvasW, M.navH);
  Object.assign(bg.style, {
    background: "#282c30", borderBottom: `1px solid ${T.headerLine}`,
    boxShadow: "inset 0 -1px 0 rgba(0,0,0,.22)",
  });
  UI.pages.forEach((p, i) => {
    const t = box("tab", M.padX + i * (M.tabW + M.tabGap), M.headerH + 4, M.tabW - 8, M.navH - 9, canvas, "button");
    t.textContent = p.name;
    Object.assign(t.style, { fontSize: M.fTab + "px", letterSpacing: 0.08 * M.fTab + "px" });
    t.onclick = () => show(i);
    pages[i] = { tab: t, els: [] };
  });
}
function show(i) {
  pages.forEach((p, j) => {
    p.tab.classList.toggle("on", i === j);
    p.els.forEach(e => (e.style.display = i === j ? "" : "none"));
  });
}

/* ------------------------------------------------------------ build */
header();
tabs();
statusBand();
const content = { x: M.padX, y: M.headerH + M.navH + M.padY, w: M.canvasW - 2 * M.padX,
                  h: M.canvasH - M.headerH - M.navH - M.footerH - 2 * M.padY };
UI.pages.forEach((p, i) => {
  const before = canvas.childElementCount;
  const rects = [];
  layoutNode(p.root, content.x, content.y, content.w, content.h, rects);
  rects.forEach(section);
  pages[i].els = [...canvas.children].slice(before);
});
const refreshCtx = () => {
  ctxControls.forEach(({ root, off }) =>
    root.classList.toggle("off", off ? off() : false));
};
globals.push(id => { if (id === "p112") refreshCtx(); refreshHeader(); });
refreshCtx();
refreshHeader();
show(0);
if (pages.length > 4) {
  pages[4].tab.style.display = "none";
  layoutStatus();
  window.__setRawPage = visible => {
    pages[4].tab.style.display = visible ? "" : "none";
    layoutStatus();
    if (visible) show(4);
    else if (pages[4].tab.classList.contains("on")) show(3);
  };
} else {
  window.__setRawPage = () => {};
}
window.__show = show;
window.__overflow = () => labels.filter(({ label }) => label.scrollWidth > label.clientWidth + 0.5)
  .map(({ c, label, w }) => `${c.id} "${label.textContent}" ${label.scrollWidth}/${w}`);

/* ------------------------------------------------------------ mockup view */
const host = document.getElementById("host"), screen = document.getElementById("screen"), stage = document.getElementById("stage");
const scaleSel = document.getElementById("scale"), viewSel = document.getElementById("view");
function layoutView() {
  const s = +scaleSel.value, view = viewSel.value;
  const w = M.canvasW * s, h = M.canvasH * s;
  screen.classList.toggle("frame720", view === "720");
  let k = s;
  if (view === "fit") k = Math.min((stage.clientWidth - 20) / M.canvasW, (stage.clientHeight - 20) / M.canvasH);
  host.style.transform = `scale(${k})`;
  host.style.width = M.canvasW * k + "px"; host.style.height = M.canvasH * k + "px";
  if (view === "720") {
    const x = Math.max(0, (1280 - w) / 2), y = 30 + Math.max(0, (720 - 40 - 30 - h) / 2);
    host.style.left = x + "px"; host.style.top = y + "px";
    const t = document.getElementById("dawTitle");
    t.style.left = x + "px"; t.style.top = y - 30 + "px"; t.style.width = w + "px";
  } else { host.style.left = host.style.top = ""; }
  screen.style.width = view === "720" ? "" : M.canvasW * k + "px";
  screen.style.height = view === "720" ? "" : M.canvasH * k + "px";
}
scaleSel.onchange = viewSel.onchange = layoutView;
window.addEventListener("resize", layoutView);
layoutView();
})();
