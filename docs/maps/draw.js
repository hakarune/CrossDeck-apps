// Draws the map in black and white for an e-ink reader, and places its names.
// GPL-3.0-or-later.
import { TILE } from "./tiles.js";

export const LAYERS = new Set(["landcover", "landuse", "park", "water", "waterway", "building", "aeroway", "transportation",
  "boundary", "place", "transportation_name", "water_name", "poi", "mountain_peak", "aerodrome_label"]);

// Which vector tiles a zoom is drawn from: one step coarser shows less, and 14 is the finest there is.
export const sourceZoom = (z) => Math.max(0, Math.min(14, z - 1));

const FONT = '"Noto Sans", "Segoe UI", Roboto, "Helvetica Neue", Arial, sans-serif';

// ---- Greys, as dots that repeat every four pixels ----

const DOTS = {
  water: ["#.#.", ".#.#", "#.#.", ".#.#"],
  park: ["#...", "....", "....", "...."],
  wood: ["#...", "..#.", "#...", "..#."],
  sand: ["#...", "....", "....", "...."],
  building: ["#.#.", "....", "#.#.", "...."],
  block: [".#..", "....", "...#", "...."],
};

function patterns(ctx) {
  const out = {};
  for (const [name, rows] of Object.entries(DOTS)) {
    const c = new OffscreenCanvas(4, 4);
    const g = c.getContext("2d");
    rows.forEach((row, y) => [...row].forEach((dot, x) => {
      g.fillStyle = dot === "#" ? "#000" : "#fff";
      g.fillRect(x, y, 1, 1);
    }));
    out[name] = ctx.createPattern(c, "repeat");
  }
  return out;
}

// ---- Roads: how wide, by zoom. [width, edge]: an edge of 0 is all black. ----

const CLASSES = ["path", "track", "service", "minor", "tertiary", "secondary", "primary", "trunk", "motorway"];
const ROADS = {
  17: { path: [2, 0], track: [2, 0], service: [6, 1.5], minor: [11, 1.5], tertiary: [14, 2], secondary: [16, 2], primary: [18, 2.5], trunk: [18, 5], motorway: [18, 6] },
  16: { path: [1.6, 0], track: [1.6, 0], service: [1.8, 0], minor: [7, 1.5], tertiary: [10, 2], secondary: [11, 2], primary: [12, 2.5], trunk: [12, 3.5], motorway: [13, 4.5] },
  15: { track: [1.5, 0], minor: [1.8, 0], tertiary: [5.5, 1.5], secondary: [7, 1.6], primary: [8, 2], trunk: [9, 3], motorway: [9, 3.5] },
  14: { minor: [1.5, 0], tertiary: [2.4, 0], secondary: [5.5, 1.5], primary: [6.5, 1.8], trunk: [7, 2.4], motorway: [7, 2.8] },
  13: { tertiary: [1.5, 0], secondary: [2.4, 0], primary: [3.4, 0], trunk: [6, 1.8], motorway: [6.5, 2.2] },
  12: { secondary: [1.6, 0], primary: [2.2, 0], trunk: [3.4, 0], motorway: [5.5, 1.8] },
  11: { primary: [1.6, 0], trunk: [2.4, 0], motorway: [3.4, 0] },
  9: { trunk: [1.6, 0], motorway: [2.4, 0] },
};
const roads = (z) => ROADS[z < 10 ? 9 : Math.max(11, Math.min(17, z))];

function roadClass(tags) {
  let c = tags.class;
  if (c === "busway" || c === "minor_construction" || c === "raceway") c = "minor";
  if (c === "pedestrian") c = "minor";
  if (tags.subclass === "sidewalk" || tags.subclass === "crossing") return null;
  return c;
}

function trace(ctx, parts, k, close) {
  ctx.beginPath();
  for (const p of parts) {
    ctx.moveTo(p[0] * k, p[1] * k);
    for (let i = 2; i < p.length; i += 2) ctx.lineTo(p[i] * k, p[i + 1] * k);
    if (close) ctx.closePath();
  }
}

// One vector tile, `side` pixels square, without its names.
export function drawGround(ctx, layers, side, z) {
  const k = side / 4096;
  const dots = patterns(ctx);
  ctx.setTransform(1, 0, 0, 1, 0, 0);
  ctx.fillStyle = "#fff";
  ctx.fillRect(0, 0, side, side);
  ctx.lineJoin = "round";
  ctx.lineCap = "butt";
  const area = (list, fill, edge) => {
    list = list.filter((f) => f.type === 3);
    // The edges first: where an area is cut in pieces, the next piece covers the cut.
    if (edge) {
      ctx.strokeStyle = "#000";
      ctx.lineWidth = 2 * edge;
      for (const f of list) {
        trace(ctx, f.parts, k, true);
        ctx.stroke();
      }
    }
    ctx.fillStyle = fill;
    for (const f of list) {
      trace(ctx, f.parts, k, true);
      ctx.fill("evenodd");
    }
  };
  const line = (list, width, dash) => {
    ctx.strokeStyle = "#000";
    ctx.lineWidth = width;
    ctx.setLineDash(dash || []);
    for (const f of list) {
      if (f.type !== 2) continue;
      trace(ctx, f.parts, k, false);
      ctx.stroke();
    }
    ctx.setLineDash([]);
  };
  const of = (name, test) => (layers[name] || []).filter((f) => test(f.tags));

  // In a .map file the land lies on the sea.
  area(of("sea", () => true), dots.water);
  area(of("land", () => true), "#fff", z >= 14 ? 2 : 1.5);
  area(of("landcover", (t) => t.class === "grass"), dots.park);
  area(of("landuse", (t) => ["cemetery", "pitch", "stadium", "zoo", "playground"].includes(t.class)), dots.park);
  area(of("landcover", (t) => t.class === "sand"), dots.sand);
  area(of("landcover", (t) => t.class === "wood"), dots.wood);
  // Where a river is wide it is an area too, which covers its line. Out at sea it has none.
  ctx.save();
  if (layers.sea) {
    trace(ctx, (layers.land || []).flatMap((f) => f.parts), k, true);
    ctx.clip();
  }
  line(of("waterway", (t) => t.brunnel !== "tunnel" && (t.class === "river" || t.class === "canal")), z >= 15 ? 3 : 2);
  if (z >= 15) line(of("waterway", (t) => t.brunnel !== "tunnel" && t.class !== "river" && t.class !== "canal"), 1.5);
  ctx.restore();
  area(of("water", (t) => t.brunnel !== "tunnel"), dots.water, z >= 14 ? 2 : 1.5);
  if (z >= 16) area(of("building", (t) => !t.hide_3d), z >= 17 ? dots.building : dots.block, z >= 17 ? 1.5 : 0);
  line(of("aeroway", (t) => t.class === "runway"), z >= 15 ? 14 : z >= 13 ? 6 : 3);
  if (z >= 14) line(of("aeroway", (t) => t.class === "taxiway"), 2);
  if (z <= 14) line(of("boundary", (t) => !t.maritime && t.admin_level <= 4), 2, [10, 4, 2, 4]);

  const ways = (layers.transportation || []).filter((f) => f.type === 2);
  const widths = roads(z);
  const on = (c) => ways.filter((f) => roadClass(f.tags) === c && f.tags.brunnel !== "tunnel" && !(f.tags.ramp && z < 13));
  const size = (f, w) => f.tags.ramp ? w * 0.7 : w;
  ctx.lineCap = "round";
  // The edges of every road first, then their white middles, so that crossings are open.
  for (const pass of [0, 1]) {
    for (const c of CLASSES) {
      const [w, edge] = widths[c] || [0, 0];
      if (w === 0 || (edge === 0 && pass === 1)) continue;
      const dashed = c === "path" || c === "track";
      if (dashed) ctx.lineCap = "butt";
      for (const f of on(c)) {
        const wide = size(f, w);
        if (pass === 1 && wide - 2 * edge < 1) continue;
        trace(ctx, f.parts, k, false);
        ctx.strokeStyle = pass === 0 ? "#000" : "#fff";
        ctx.lineWidth = pass === 0 ? wide : wide - 2 * edge;
        ctx.setLineDash(dashed ? (c === "path" ? [4, 3] : [8, 3]) : []);
        ctx.stroke();
      }
      ctx.setLineDash([]);
      ctx.lineCap = "round";
    }
  }
  ctx.lineCap = "butt";
  // A tunnel keeps the road's line, in dashes.
  if (z >= 14) {
    line(ways.filter((f) => f.tags.brunnel === "tunnel" && ["motorway", "trunk", "primary", "secondary", "tertiary"].includes(f.tags.class)), 2, [6, 5]);
  }
  if (z >= 12) {
    const rail = ways.filter((f) => f.tags.class === "rail" && f.tags.brunnel !== "tunnel" && !f.tags.service);
    line(rail, z >= 15 ? 2 : 1.6);
    if (z >= 14) line(rail, z >= 16 ? 7 : 6, [2, 12]);
    if (z >= 15) line(ways.filter((f) => f.tags.class === "transit" && f.tags.brunnel !== "tunnel" && !f.tags.service), 1.5);
  }
  if (z >= 15) line(ways.filter((f) => f.tags.class === "ferry"), 1.6, [8, 8]);
}

// ---- Names ----

const PLACES = { // zoom it starts at, size, weight of the choice
  city: [0, 30, 0], town: [10, 25, 1], village: [12, 21, 2], suburb: [13, 20, 2], quarter: [14, 18, 3],
  neighbourhood: [15, 18, 3], hamlet: [13, 18, 3], island: [12, 18, 3], isolated_dwelling: [16, 16, 6],
};

export function nameOf(tags, latin) {
  return ((latin ? tags["name:latin"] || tags.name : tags.name) || "").trim();
}

let measure = null;
function widthOf(font, s) {
  if (!measure) measure = new OffscreenCanvas(8, 8).getContext("2d");
  measure.font = font;
  return measure.measureText(s).width;
}

// One or two lines, split at the space nearest the middle.
function wrap(s, font, most) {
  if (widthOf(font, s) <= most) return [s];
  let best = -1;
  for (let i = s.indexOf(" "); i >= 0; i = s.indexOf(" ", i + 1)) {
    if (best < 0 || Math.abs(i - s.length / 2) < Math.abs(best - s.length / 2)) best = i;
  }
  return best < 0 ? [s] : [s.slice(0, best), s.slice(best + 1)];
}

// A stretch of a line that is straight enough and long enough for a name.
function straight(part, k, need) {
  const n = part.length / 2;
  let best = null;
  let from = 0, length = 0;
  for (let to = 1; to < n; ++to) {
    length += Math.hypot(part[2 * to] - part[2 * to - 2], part[2 * to + 1] - part[2 * to - 1]) * k;
    for (;;) {
      const dx = (part[2 * to] - part[2 * from]) * k, dy = (part[2 * to + 1] - part[2 * from + 1]) * k;
      const chord = Math.hypot(dx, dy);
      if (chord >= length * 0.975) {
        if (chord >= need && (!best || chord > best.chord)) {
          best = { chord, x: (part[2 * to] + part[2 * from]) / 2 * k, y: (part[2 * to + 1] + part[2 * from + 1]) / 2 * k, a: Math.atan2(dy, dx) };
        }
        break;
      }
      if (from >= to - 1) break;
      length -= Math.hypot(part[2 * from + 2] - part[2 * from], part[2 * from + 3] - part[2 * from + 1]) * k;
      ++from;
    }
  }
  return best;
}

const MAJOR = { motorway: 1, trunk: 1, primary: 1, secondary: 2, tertiary: 3 };

// The names one vector tile could show at zoom z, in the world's pixels at z.
export function candidates(layers, tx, ty, side, z, latin) {
  const out = [];
  const k = side / 4096;
  const ox = tx * side, oy = ty * side;
  const inside = (p) => p[0] >= 0 && p[1] >= 0 && p[0] < 4096 && p[1] < 4096;
  const point = (f, s, size, rank, extra) => {
    const p = f.parts[0];
    if (!s || !p || !inside(p)) return;
    out.push({ s, size, rank, x: ox + p[0] * k, y: oy + p[1] * k, a: 0, ...extra });
  };
  for (const f of layers.place || []) {
    const rule = PLACES[f.tags.class];
    if (!rule || z < rule[0] || (rule[2] === 0 && z > 16)) continue;
    point(f, nameOf(f.tags, latin), rule[1], rule[2] + Math.min(f.tags.rank || 9, 20) / 21);
  }
  for (const f of layers.water_name || []) {
    const large = ["lake", "bay", "sea", "ocean", "river", "strait"].includes(f.tags.class);
    if (z < (large ? 13 : 16)) continue;
    if (f.type === 1) {
      point(f, nameOf(f.tags, latin), large ? 18 : 15, large ? 3.5 : 5.5, { apart: f.tags.apart });
    } else if (f.type === 2) {
      const s = nameOf(f.tags, latin), p = f.parts[0], m = (p.length >> 2) * 2;
      if (s && inside([p[m], p[m + 1]])) out.push({ s, size: 18, rank: 3.5, x: ox + p[m] * k, y: oy + p[m + 1] * k, a: 0, apart: f.tags.apart });
    }
  }
  if (z >= 14) {
    for (const f of layers.mountain_peak || []) {
      const s = nameOf(f.tags, latin);
      point(f, s && f.tags.ele ? `${s} ${f.tags.ele} m` : s, 16, 4.2, { mark: "peak" });
    }
  }
  if (z >= 12) {
    for (const f of layers.aerodrome_label || []) point(f, nameOf(f.tags, latin), 18, 2.5, { mark: "badge", sign: "A" });
  }
  for (const f of layers.transportation_name || []) {
    if (f.type !== 2) continue;
    const rank = MAJOR[f.tags.class] || 9;
    const ref = (f.tags.ref || "").split(";")[0];
    if (ref && rank <= (z >= 13 ? 2 : 1) && z >= 11 && z <= 16 && ref.length <= 8) {
      const p = f.parts[0], m = (p.length >> 2) * 2;
      if (inside([p[m], p[m + 1]])) {
        out.push({ s: ref, size: 15, rank: 4 + rank / 10, x: ox + p[m] * k, y: oy + p[m + 1] * k, a: 0, box: true, apart: 420 });
      }
    }
    const s = nameOf(f.tags, latin);
    if (!s || z < 15 || (z === 15 && rank > 3) || f.tags.class === "ferry") continue;
    const size = z >= 17 ? (rank <= 3 ? 20 : 18) : rank <= 3 ? 18 : 16;
    const need = widthOf(`600 ${size}px ${FONT}`, s) + 8;
    let best = null;
    for (const p of f.parts) {
      const at = straight(p, k, need);
      if (at && inside([at.x / k, at.y / k]) && (!best || at.chord > best.chord)) best = at;
    }
    if (!best) continue;
    let a = best.a;
    if (a > Math.PI / 2) a -= Math.PI;
    if (a <= -Math.PI / 2) a += Math.PI;
    out.push({ s, size, rank: 4.5 + rank / 10, x: ox + best.x, y: oy + best.y, a, road: true, apart: z >= 17 ? 700 : 500 });
  }
  if (z >= 16) {
    for (const f of layers.poi || []) {
      const t = f.tags;
      const sign = { railway: "T", hospital: "H", parking: "P", toilets: "WC", pharmacy: "+" }[t.class === "railway" || t.subclass !== "toilets" ? t.class : "toilets"];
      const station = t.class === "railway" && ["station", "halt", "subway", "tram_stop"].includes(t.subclass);
      const rank = t.rank || 99;
      if (t.class === "railway" && !station) continue;
      if (z === 16 && !station && t.class !== "hospital" && rank > 12) continue;
      const s = nameOf(t, latin);
      if (!s && sign === undefined) continue;
      if (t.class === "parking" && z < 17) continue;
      point(f, s || " ", 15, (station ? 3.8 : t.class === "hospital" ? 4 : 5.6) + Math.min(rank, 200) / 400,
        { mark: sign ? "badge" : "dot", sign, apart: Math.max(90, f.tags.apart || 0) });
    }
  }
  return out;
}

// Keeps the names that have room, the most important first.
export class Placer {
  constructor(x0, y0, width, height) {
    this.x0 = x0;
    this.y0 = y0;
    this.cell = 8;
    this.cols = Math.ceil(width / this.cell);
    this.rows = Math.ceil(height / this.cell);
    this.used = new Uint8Array(this.cols * this.rows);
    this.seen = new Map();
  }

  cells(boxes, each) {
    for (const [cx, cy, hw, hh, a] of boxes) {
      const c = Math.cos(a), s = Math.sin(a);
      const step = this.cell * 0.7;
      const nx = Math.ceil(2 * hw / step), ny = Math.ceil(2 * hh / step);
      for (let i = 0; i <= nx; ++i) {
        for (let j = 0; j <= ny; ++j) {
          const u = -hw + 2 * hw * i / nx, v = -hh + 2 * hh * j / ny;
          const x = Math.floor((cx + u * c - v * s - this.x0) / this.cell), y = Math.floor((cy + u * s + v * c - this.y0) / this.cell);
          if (x < 0 || y < 0 || x >= this.cols || y >= this.rows) continue;
          if (each(y * this.cols + x) === false) return false;
        }
      }
    }
    return true;
  }

  place(list) {
    const kept = [];
    list.sort((a, b) => a.rank - b.rank);
    for (const l of list) {
      const key = l.s + (l.box ? "#" : "");
      const near = this.seen.get(key);
      if (l.apart && near && near.some((p) => Math.hypot(p[0] - l.x, p[1] - l.y) < l.apart)) continue;
      const weight = l.size >= 20 ? 700 : 600;
      l.font = `${weight} ${l.size}px ${FONT}`;
      l.lines = l.road || l.box ? [l.s] : wrap(l.s, l.font, l.mark ? 130 : 190);
      const w = Math.max(...l.lines.map((s) => widthOf(l.font, s)));
      const h = l.lines.length * l.size * 1.1;
      const signed = l.mark === "badge" ? 11 : 5;
      l.below = l.mark ? signed + 2 + h / 2 : l.under ? 3 + h / 2 : 0;
      const boxes = [[l.x, l.y + l.below, w / 2 + 3, h / 2 + 1, l.a]];
      if (l.mark) boxes.push(l.mark === "pin" ? [l.x, l.y - 12, 11, 13, 0] : [l.x, l.y, signed + 1, signed + 1, 0]);
      if (!this.cells(boxes, (i) => this.used[i] === 0)) {
        if (!l.always) continue;
      }
      this.cells(boxes, (i) => { this.used[i] = 1; });
      if (near) near.push([l.x, l.y]);
      else this.seen.set(key, [[l.x, l.y]]);
      l.reach = Math.hypot(w / 2, h) + 16;
      kept.push(l);
    }
    return kept;
  }
}

// Draws the names over a picture whose corner is at left, top in the world's pixels.
export function drawNames(ctx, names, left, top, side) {
  ctx.textAlign = "center";
  ctx.textBaseline = "middle";
  ctx.lineJoin = "round";
  for (const l of names) {
    const x = l.x - left, y = l.y - top;
    if (x < -l.reach || y < -l.reach || x > side + l.reach || y > side + l.reach) continue;
    ctx.setTransform(Math.cos(l.a), Math.sin(l.a), -Math.sin(l.a), Math.cos(l.a), x, y);
    ctx.font = l.font;
    if (l.box) {
      const w = widthOf(l.font, l.s) + 10;
      ctx.fillStyle = "#000";
      ctx.fillRect(-w / 2 - 2, -12, w + 4, 24);
      ctx.fillStyle = "#fff";
      ctx.fillRect(-w / 2, -10, w, 20);
    }
    const h = l.size * 1.1;
    l.lines.forEach((s, i) => {
      const at = l.below + (i - (l.lines.length - 1) / 2) * h + 1;
      if (!l.box) {
        ctx.strokeStyle = "#fff";
        ctx.lineWidth = l.road ? 5 : 6;
        ctx.strokeText(s, 0, at);
      }
      ctx.fillStyle = "#000";
      ctx.fillText(s, 0, at);
    });
    if (l.mark) mark(ctx, l);
  }
  ctx.setTransform(1, 0, 0, 1, 0, 0);
}

function mark(ctx, l) {
  const disc = (r, color) => {
    ctx.fillStyle = color;
    ctx.beginPath();
    ctx.arc(0, 0, r, 0, 7);
    ctx.fill();
  };
  if (l.mark === "peak") {
    ctx.fillStyle = "#000";
    ctx.beginPath();
    ctx.moveTo(0, -6);
    ctx.lineTo(7, 5);
    ctx.lineTo(-7, 5);
    ctx.fill();
  } else if (l.mark === "pin") {
    const drop = (r, color) => {
      ctx.fillStyle = color;
      ctx.beginPath();
      ctx.arc(0, -15, r, Math.PI * 0.85, Math.PI * 2.15);
      ctx.lineTo(0, r - 9);
      ctx.fill();
    };
    drop(11, "#fff");
    drop(9, "#000");
    ctx.fillStyle = "#fff";
    ctx.beginPath();
    ctx.arc(0, -15, 3.5, 0, 7);
    ctx.fill();
  } else if (l.mark === "badge") {
    disc(12, "#fff");
    disc(10.5, "#000");
    ctx.fillStyle = "#fff";
    ctx.font = `700 ${l.sign.length > 1 ? 10 : 15}px ${FONT}`;
    ctx.fillText(l.sign, 0, 1);
  } else {
    disc(5.5, "#fff");
    disc(4, "#000");
  }
}

// The ink of a picture as bits, 32 bytes a row for each tile of 256 pixels.
export function inkOf(image, left, top, width = TILE, height = TILE) {
  const out = new Uint8Array(width / 8 * height);
  const d = image.data;
  for (let y = 0; y < height; ++y) {
    let at = ((top + y) * image.width + left) * 4;
    for (let x = 0; x < width; ++x, at += 4) {
      if (d[at] + d[at + 1] + d[at + 2] < 440) out[y * width / 8 + (x >> 3)] |= 128 >> (x & 7);
    }
  }
  return out;
}
