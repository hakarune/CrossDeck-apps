// Vector tiles (Mapbox Vector Tile 2) and the map's own numbers.
// GPL-3.0-or-later.

const text = new TextDecoder();

function varint(b, p) {
  let value = 0, shift = 1;
  for (;;) {
    const c = b[p.at++];
    value += (c & 127) * shift;
    if (c < 128) return value;
    shift *= 128;
  }
}

// Calls each(field, value) for every field: a number, or the bytes of one.
function fields(b, each) {
  const p = { at: 0 };
  while (p.at < b.length) {
    const key = varint(b, p);
    const type = key & 7;
    if (type === 0) {
      each(key >> 3, varint(b, p));
    } else if (type === 2) {
      const n = varint(b, p);
      each(key >> 3, b.subarray(p.at, p.at + n));
      p.at += n;
    } else if (type === 1 || type === 5) {
      const n = type === 1 ? 8 : 4;
      each(key >> 3, b.subarray(p.at, p.at + n));
      p.at += n;
    } else {
      throw new Error("This map tile cannot be read.");
    }
  }
}

function packed(b) {
  const out = [];
  const p = { at: 0 };
  while (p.at < b.length) out.push(varint(b, p));
  return out;
}

function value(b) {
  let out = null;
  fields(b, (f, v) => {
    if (f === 1) out = text.decode(v);
    else if (f === 2) out = new DataView(v.buffer, v.byteOffset).getFloat32(0, true);
    else if (f === 3) out = new DataView(v.buffer, v.byteOffset).getFloat64(0, true);
    else if (f === 6) out = v % 2 ? -(v + 1) / 2 : v / 2;
    else if (f === 7) out = v !== 0;
    else out = v;
  });
  return out;
}

const signed = (n) => (n >>> 1) ^ -(n & 1);

// The parts of a shape: arrays of x, y, x, y…; `closed` ones end where they began.
function geometry(codes) {
  const parts = [];
  let x = 0, y = 0, now = null;
  for (let i = 0; i < codes.length;) {
    const command = codes[i] & 7;
    let count = codes[i++] >> 3;
    if (command === 7) continue;
    for (; count > 0; --count) {
      x += signed(codes[i++]);
      y += signed(codes[i++]);
      if (command === 1) parts.push(now = []);
      now.push(x, y);
    }
  }
  return parts;
}

// { layer: [{ type, tags, parts }] }; type is 1 points, 2 lines, 3 areas.
// Layers not in `wanted` are left out.
export function decodeTile(bytes, wanted) {
  const layers = {};
  fields(bytes, (f, b) => {
    if (f !== 3) return;
    let name = "", extent = 4096;
    const keys = [], values = [], raw = [];
    fields(b, (g, v) => {
      if (g === 1) name = text.decode(v);
      else if (g === 2) raw.push(v);
      else if (g === 3) keys.push(text.decode(v));
      else if (g === 4) values.push(v);
      else if (g === 5) extent = v;
    });
    if (!wanted.has(name)) return;
    const read = values.map(() => undefined);
    layers[name] = raw.map((r) => {
      const feature = { type: 0, tags: {}, parts: [] };
      fields(r, (g, v) => {
        if (g === 3) feature.type = v;
        else if (g === 4) feature.parts = geometry(packed(v));
        else if (g === 2) {
          const t = packed(v);
          for (let i = 0; i + 1 < t.length; i += 2) {
            if (read[t[i + 1]] === undefined) read[t[i + 1]] = value(values[t[i + 1]]);
            feature.tags[keys[t[i]]] = read[t[i + 1]];
          }
        }
      });
      if (extent !== 4096) feature.parts = feature.parts.map((p) => p.map((n) => n * 4096 / extent));
      return feature;
    });
  });
  return layers;
}

// ---- Where things are. Zoom z is 256 * 2^z pixels round the world. ----

export const TILE = 256;

export function project(lat, lon, z) {
  const size = TILE * 2 ** z;
  const s = Math.sin(lat * Math.PI / 180);
  return { x: (lon + 180) / 360 * size, y: (0.5 - Math.log((1 + s) / (1 - s)) / (4 * Math.PI)) * size };
}

export function unproject(x, y, z) {
  const size = TILE * 2 ** z;
  const n = Math.PI * (1 - 2 * y / size);
  return { lat: Math.atan(Math.sinh(n)) * 180 / Math.PI, lon: x / size * 360 - 180 };
}

export const metresPerPixel = (lat, z) => 40075016.686 * Math.cos(lat * Math.PI / 180) / (TILE * 2 ** z);
