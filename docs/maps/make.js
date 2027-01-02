// Makes a map: fetches the vector tiles of an area, draws every zoom and
// gathers the places. GPL-3.0-or-later.
import { TILE, decodeTile, metresPerPixel, project } from "./tiles.js";
import { Overlay } from "./overlay.js";
import { LAYERS, Placer, candidates, drawGround, drawNames, inkOf, nameOf, sourceZoom } from "./draw.js";
import { Pack } from "./pack.js";

// OpenFreeMap's terms for maps used offline: openfreemap.org, "Offline Downloads".
const MOST_TILES = 3000;
const MOST_BYTES = 50e6;
const AT_ONCE = 4;

let template = null;
async function tileAddress(z, x, y) {
  if (!template) {
    const r = await fetch("https://tiles.openfreemap.org/planet");
    if (!r.ok) throw new Error("The map server does not answer. Try again later.");
    template = (await r.json()).tiles[0];
  }
  return template.replace("{z}", z).replace("{x}", x).replace("{y}", y);
}

export class Source {
  constructor() {
    this.tiles = new Map();
    this.bytes = 0;
  }

  async fetch(z, x, y, signal) {
    const key = `${z}/${x}/${y}`;
    if (this.tiles.has(key)) return;
    const r = await fetch(await tileAddress(z, x, y), { signal });
    if (!r.ok && r.status !== 404 && r.status !== 204) throw new Error("The map server stopped answering. Try again in a while.");
    const data = r.ok ? new Uint8Array(await r.arrayBuffer()) : new Uint8Array(0);
    this.bytes += Number(r.headers.get("content-length")) || data.length;
    this.tiles.set(key, data);
  }

  async fetchAll(list, signal, progress) {
    let next = 0, done = 0;
    const work = async () => {
      while (next < list.length) {
        const t = list[next++];
        if (this.bytes > MOST_BYTES) throw new Error("There is too much on this map for one download. Choose a smaller area.");
        await this.fetch(t.z, t.x, t.y, signal);
        progress(++done, list.length);
      }
    };
    await Promise.all(Array.from({ length: AT_ONCE }, work));
  }

  async layers(z, x, y) {
    const data = this.tiles.get(`${z}/${x}/${y}`);
    return data && data.length ? decodeTile(data, LAYERS) : {};
  }
}

// The levels of a map of `km` around a point, coarse to fine, and their tiles.
export function plan(lat, lon, km, online = true) {
  const top = km <= 3 ? 17 : km <= 12 ? 16 : km <= 50 ? 15 : km <= 100 ? 14 : 13;
  const levels = [];
  for (let z = top; z >= 6; --z) {
    const half = km * 1000 / metresPerPixel(lat, z);
    const c = project(lat, lon, z);
    const from = (v) => Math.max(0, Math.floor((v - half) / TILE));
    const to = (v) => Math.min(2 ** z - 1, Math.floor((v + half) / TILE));
    const l = { z, x0: from(c.x), y0: from(c.y), x1: to(c.x), y1: to(c.y) };
    levels.unshift(l);
    if (half <= 260) break;
  }
  const tiles = [], have = new Set();
  for (const l of online ? levels : []) {
    const s = sourceZoom(l.z), d = 2 ** (l.z - s);
    for (let y = Math.floor(l.y0 / d); y <= Math.floor(l.y1 / d); ++y) {
      for (let x = Math.floor(l.x0 / d); x <= Math.floor(l.x1 / d); ++x) {
        const key = `${s}/${x}/${y}`;
        if (!have.has(key)) tiles.push({ z: s, x, y });
        have.add(key);
      }
    }
  }
  const pictures = levels.reduce((n, l) => n + (l.x1 - l.x0 + 1) * (l.y1 - l.y0 + 1), 0);
  return { levels, tiles, pictures, tooMany: tiles.length > MOST_TILES };
}

// Lets the page draw and hear the buttons. A timer would stand still while the page is not in front.
const channel = new MessageChannel();
const waiting = [];
channel.port1.onmessage = () => waiting.shift()();
const breathe = () => new Promise((go) => {
  waiting.push(go);
  channel.port2.postMessage(0);
});

// Draws the tiles of one level, and hands each vector tile's picture to `take`.
async function drawLevel(source, l, latin, over, signal, take) {
  const s = sourceZoom(l.z), d = 2 ** (l.z - s), side = d * TILE;
  const sx0 = Math.floor(l.x0 / d), sx1 = Math.floor(l.x1 / d), sy0 = Math.floor(l.y0 / d), sy1 = Math.floor(l.y1 / d);
  const all = [];
  for (let y = sy0; y <= sy1; ++y) {
    for (let x = sx0; x <= sx1; ++x) all.push(...candidates(await source.layers(s, x, y, l.z), x, y, side, l.z, latin));
    if (signal?.aborted) throw new DOMException("", "AbortError");
    await breathe();
  }
  over.at(l.z);
  all.push(...over.names());
  const placer = new Placer(sx0 * side, sy0 * side, (sx1 - sx0 + 1) * side, (sy1 - sy0 + 1) * side);
  const near = new Map();
  for (const n of placer.place(all)) {
    const r = n.reach;
    for (let y = Math.floor((n.y - r) / side); y <= Math.floor((n.y + r) / side); ++y) {
      for (let x = Math.floor((n.x - r) / side); x <= Math.floor((n.x + r) / side); ++x) {
        const key = `${x}/${y}`;
        if (!near.has(key)) near.set(key, []);
        near.get(key).push(n);
      }
    }
  }
  const canvas = new OffscreenCanvas(side, side);
  const ctx = canvas.getContext("2d", { willReadFrequently: true });
  for (let y = sy0; y <= sy1; ++y) {
    for (let x = sx0; x <= sx1; ++x) {
      drawGround(ctx, await source.layers(s, x, y, l.z), side, l.z);
      over.drawPictures(ctx, x * side, y * side, side);
      over.drawLines(ctx, x * side, y * side, side);
      drawNames(ctx, near.get(`${x}/${y}`) || [], x * side, y * side, side);
      take(x, y, d, side, ctx);
      if (signal?.aborted) throw new DOMException("", "AbortError");
      await breathe();
    }
  }
}

// A picture of the middle of an area, black and white, as the reader has it.
export async function preview(source, lat, lon, km, width, height, latin, files, signal) {
  let z = 16;
  while (z > 5 && km * 1000 / metresPerPixel(lat, z) > Math.min(width, height) * 0.47) --z;
  const c = project(lat, lon, z);
  const left = Math.round(c.x - width / 2), top = Math.round(c.y - height / 2);
  const l = { z, x0: Math.floor(left / TILE), y0: Math.floor(top / TILE), x1: Math.floor((left + width - 1) / TILE), y1: Math.floor((top + height - 1) / TILE) };
  const s = sourceZoom(z), d = 2 ** (z - s);
  const tiles = [];
  for (let y = Math.floor(l.y0 / d); y <= Math.floor(l.y1 / d); ++y) {
    for (let x = Math.floor(l.x0 / d); x <= Math.floor(l.x1 / d); ++x) {
      if (y >= 0 && x >= 0 && y < 2 ** s && x < 2 ** s) tiles.push({ z: s, x, y });
    }
  }
  await source.fetchAll(tiles, signal, () => {});
  const canvas = new OffscreenCanvas(width, height);
  const out = canvas.getContext("2d", { willReadFrequently: true });
  out.fillStyle = "#fff";
  out.fillRect(0, 0, width, height);
  await drawLevel(source, l, latin, new Overlay(files), signal, (x, y, _, side, ctx) => out.drawImage(ctx.canvas, x * side - left, y * side - top));
  const image = out.getImageData(0, 0, width, height);
  for (let i = 0; i < image.data.length; i += 4) {
    const v = image.data[i] + image.data[i + 1] + image.data[i + 2] < 440 ? 0 : 255;
    image.data[i] = image.data[i + 1] = image.data[i + 2] = v;
  }
  return { image, z, left, top, half: km * 1000 / metresPerPixel(lat, z) };
}

// ---- Places to search for ----

const KIND_OF = {
  restaurant: 2, fast_food: 2, cafe: 2, bar: 2, beer: 2, ice_cream: 2, bakery: 2,
  grocery: 3, shop: 3, clothing_store: 3, alcohol_shop: 3, laundry: 3, music: 3, hairdresser: 3, car: 3,
  railway: 4, bus: 4, ferry_terminal: 4, aerialway: 4, harbor: 4, airport: 4,
  hospital: 5, pharmacy: 5, doctors: 5, dentist: 5, veterinary: 5,
  bank: 6, atm: 6, lodging: 7, campsite: 7,
  attraction: 8, museum: 8, art_gallery: 8, castle: 8, monument: 8, theatre: 8, cinema: 8, stadium: 8, zoo: 8, place_of_worship: 8, information: 8,
  toilets: 9, fuel: 10, parking: 10, charging_station: 10, park: 11, garden: 11, playground: 11, golf: 11, swimming: 11,
  library: 12, book: 12,
};
const UNNAMED = { toilets: "Toilets", atm: "Cash machine", parking: "Parking", fuel: "Fuel", charging_station: "Charging", drinking_water: "Drinking water",
  pharmacy: "Pharmacy", playground: "Playground" };
const SKIP = new Set(["bollard", "gate", "lift_gate", "cycle_barrier", "stile", "kissing_gate", "entrance", "recycling", "waste_basket", "bicycle_parking", "motorcycle_parking",
  "post", "sally_port", "toll_booth", "border_control", "picnic_site", "shelter", "bench", "telephone"]);

// On a map this large only what a traveller looks for from far away.
const FAR = new Set([0, 4, 5, 8, 11]);

// `signal` and `progress` as in makeMap. `far` leaves out streets, shops and the like.
export async function gather(source, tiles, latin, at, inside, far, signal, progress) {
  const out = [];
  const seen = new Map();  // the same name of the same kind close by is one place
  const add = (kind, name, x, y, spread) => {
    if (!name || !inside(x, y) || (far && !FAR.has(kind))) return;
    const key = `${kind}/${name}`;
    const before = seen.get(key) || [];
    const apart = kind === 1 ? 1500 : kind === 0 ? 3000 : spread || 60;
    if (before.some((p) => Math.hypot(p.x - x, p.y - y) < apart / at.metres)) return;
    const place = { kind, name, x, y };
    before.push(place);
    seen.set(key, before);
    out.push(place);
  };
  const side = TILE * 2 ** (at.z - 14);
  let done = 0;
  for (const t of tiles) {
    if (++done % 50 === 0) {
      progress(done / tiles.length);
      if (signal?.aborted) throw new DOMException("", "AbortError");
      await breathe();
    }
    const layers = await source.layers(14, t.x, t.y, 17, far);
    const each = (name, f) => {
      for (const feature of layers[name] || []) {
        const p = feature.parts[0];
        if (!p) continue;
        const m = feature.type === 1 ? 0 : (p.length >> 2) * 2;
        if (p[m] < 0 || p[m + 1] < 0 || p[m] >= 4096 || p[m + 1] >= 4096) continue;
        f(feature.tags, nameOf(feature.tags, latin), (t.x + p[m] / 4096) * side, (t.y + p[m + 1] / 4096) * side);
      }
    };
    each("place", (_, name, x, y) => add(0, name, x, y));
    each("transportation_name", (tags, name, x, y) => add(1, name, x, y));
    each("water_name", (tags, name, x, y) => add(11, name, x, y, tags.apart && 3000));
    each("mountain_peak", (_, name, x, y) => add(11, name, x, y));
    each("aerodrome_label", (_, name, x, y) => add(4, name, x, y));
    each("poi", (tags, name, x, y) => {
      if (SKIP.has(tags.subclass) || SKIP.has(tags.class)) return;
      if (far && tags.class === "bus") return;
      const kind = tags.subclass === "books" ? 12 : KIND_OF[tags.subclass] ?? KIND_OF[tags.class] ?? 13;
      add(kind, name || UNNAMED[tags.subclass] || UNNAMED[tags.class], x, y, tags.apart);
    });
  }
  return out;
}

// `mapFile` is an opened .map file, or null for the map server; `files` are opened .kmz and .kml files.
export async function makeMap({ title, lat, lon, km, latin, miles, mapFile, files }, signal, progress) {
  const { levels, tiles, tooMany } = plan(lat, lon, km, !mapFile);
  if (tooMany) throw new Error("This area is too large for one map. Choose a smaller one.");
  const source = mapFile || new Source();
  const got = mapFile ? 0 : 0.35;
  const over = new Overlay(files);
  await source.fetchAll(tiles, signal, (n, of) => progress("Getting the map", n / of * got));
  const last = levels[levels.length - 1];
  const at = { z: last.z, metres: metresPerPixel(lat, last.z) };
  const pack = new Pack({ title, center: project(lat, lon, last.z), metres: at.metres, miles, made: Math.floor(Date.now() / 1000) });
  const work = (l) => (l.x1 - l.x0 + 1) * (l.y1 - l.y0 + 1);
  const total = levels.reduce((n, l) => n + work(l), 0);
  let done = 0;
  for (const l of levels) {
    pack.addLevel(l.z, l.x0, l.y0, l.x1 - l.x0 + 1, l.y1 - l.y0 + 1);
    await drawLevel(source, l, latin, over, signal, (x, y, d, side, ctx) => {
      const image = ctx.getImageData(0, 0, side, side);
      for (let row = 0; row < d; ++row) {
        for (let col = 0; col < d; ++col) {
          const tx = x * d + col, ty = y * d + row;
          if (tx < l.x0 || ty < l.y0 || tx > l.x1 || ty > l.y1) continue;
          pack.addTile(tx, ty, inkOf(image, col * TILE, row * TILE));
          ++done;
        }
      }
      progress("Drawing it for the reader", got + (0.9 - got) * done / total);
    });
  }
  const x0 = last.x0 * TILE, y0 = last.y0 * TILE, x1 = (last.x1 + 1) * TILE, y1 = (last.y1 + 1) * TILE;
  const inside = (x, y) => x >= x0 && y >= y0 && x < x1 && y < y1;
  const fine = [];
  const d = 2 ** (last.z - 14);
  for (let y = Math.floor(last.y0 / d); y < (last.y1 + 1) / d; ++y) {
    for (let x = Math.floor(last.x0 / d); x < (last.x1 + 1) / d; ++x) {
      if (mapFile || source.tiles.has(`14/${x}/${y}`)) fine.push({ x, y });
    }
  }
  const places = await gather(source, fine, latin, at, inside, km > 50, signal, (part) => progress("Gathering the places", 0.9 + 0.1 * part));
  let outside = 0;
  for (const p of over.places()) {
    const { x, y } = project(p.lat, p.lon, last.z);
    if (inside(x, y)) places.push({ kind: 14, name: p.name, x, y });
    else ++outside;
  }
  const blob = pack.finish(places);
  return { blob, places: places.length, outside };
}
