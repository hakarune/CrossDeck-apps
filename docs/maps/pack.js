// The map file the Maps app reads (apps/maps/logic.h has the other half).
// GPL-3.0-or-later.
//
//   0  "CDMAP1\0\0"
//   8  u8 levels, u8 1 for miles, u8[2]
//  12  u32 millionths of a metre a pixel of the last level covers
//  16  i32 x, i32 y   where the map opens, in the last level's pixels
//  24  u32 offset, u32 size, u32 count   of the places to search for
//  36  u32 the day it was made, Unix time
//  40  char[64] title
// 104  u32[16] where in the places each kind ends
// 168  the levels, 24 bytes each, from coarse to fine:
//      u8 zoom, u8[3], u32 x, u32 y  the first tile, u16 columns, u16 rows,
//      u32 offset  of the index: u32 offset, u16 size, u16 for each tile
// A tile is 256 pixels square, one bit each, ink set: every row mixed (xor)
// with the one four above, then run-length coded. Size 0 is a white tile, and
// one of 8192 bytes is neither mixed nor coded: it would hardly get smaller.
// A place: u8 kind, u8 name bytes, u8 search bytes, i32 x, i32 y, both texts.
// The second is the name in plain small letters, left out when lowering A to Z
// gives the same.

export const KINDS = ["Towns and areas", "Streets", "Food and drink", "Shops", "Stations and stops", "Hospitals and pharmacies",
  "Banks and cash", "Hotels", "Sights and culture", "Toilets", "Fuel, charging and parking", "Parks and nature",
  "Books and libraries", "Schools and offices", "Pins from your files"];

const HEADER = 168;
const LEVEL = 24;
const MOST = 6144;  // a tile squeezed to more than this is kept as it is, to open sooner

export function squeeze(bits, rowBytes = 32) {
  const b = new Uint8Array(bits.length);
  for (let i = 0; i < bits.length; ++i) b[i] = i < 4 * rowBytes ? bits[i] : bits[i] ^ bits[i - 4 * rowBytes];
  if (b.every((v) => v === 0)) return new Uint8Array(0);
  const out = [];
  for (let i = 0; i < b.length;) {
    let run = 1;
    while (run < 128 && i + run < b.length && b[i + run] === b[i]) ++run;
    if (run >= 2) {
      out.push(257 - run, b[i]);
      i += run;
      continue;
    }
    const from = i;
    while (i < b.length && i - from < 128 && !(i + 2 < b.length && b[i] === b[i + 1] && b[i] === b[i + 2])) ++i;
    out.push(i - from - 1, ...b.subarray(from, i));
  }
  return Uint8Array.from(out);
}

const LETTERS = { ß: "ss", æ: "ae", œ: "oe", ø: "o", đ: "d", ð: "d", þ: "th", ł: "l", ı: "i", "’": "'" };
export function fold(s) {
  return s.normalize("NFD").replace(/[\u0300-\u036f]/g, "").toLowerCase().replace(/[ßæœøđðþłı’]/g, (c) => LETTERS[c]);
}

const utf8 = new TextEncoder();
function cut(s, most) {
  while (utf8.encode(s).length > most) s = [...s].slice(0, -1).join("");
  return utf8.encode(s);
}

export class Pack {
  constructor({ title, center, metres, made, miles }) {
    Object.assign(this, { title, center, metres, made, miles });
    this.levels = [];
    this.parts = [];  // of the tiles
    this.size = 0;
    this.same = new Map();
  }

  addLevel(z, x0, y0, cols, rows) {
    this.levels.push({ z, x0, y0, cols, rows, index: new Uint32Array(cols * rows * 2) });
  }

  addTile(x, y, bits) {
    const l = this.levels[this.levels.length - 1];
    const col = x - l.x0, row = y - l.y0;
    if (col < 0 || row < 0 || col >= l.cols || row >= l.rows) return;
    let data = squeeze(bits);
    if (data.length > MOST) data = bits;
    if (data.length === 0) return;
    const at = 2 * (row * l.cols + col);
    let offset;
    if (data.length < 400) {  // all water and the like
      const key = data.join();
      offset = this.same.get(key);
      if (offset === undefined) this.same.set(key, this.size);
    }
    if (offset === undefined) {
      offset = this.size;
      this.parts.push(data);
      this.size += data.length;
    }
    l.index[at] = offset;
    l.index[at + 1] = data.length;
  }

  // places: { kind, name, x, y }
  finish(places) {
    places = places.slice().sort((a, b) => a.kind - b.kind);
    const indexAt = HEADER + LEVEL * this.levels.length;
    const indexes = this.levels.reduce((n, l) => n + l.cols * l.rows * 8, 0);
    const tilesAt = indexAt + indexes;
    const head = new DataView(new ArrayBuffer(tilesAt));
    const bytes = new Uint8Array(head.buffer);
    bytes.set(utf8.encode("CDMAP1"));
    bytes.set(cut(this.title, 63), 40);
    head.setUint8(8, this.levels.length);
    head.setUint8(9, this.miles ? 1 : 0);
    head.setUint32(12, Math.round(this.metres * 1e6), true);
    head.setInt32(16, Math.round(this.center.x), true);
    head.setInt32(20, Math.round(this.center.y), true);
    head.setUint32(36, this.made, true);
    let at = indexAt;
    this.levels.forEach((l, i) => {
      const h = HEADER + i * LEVEL;
      head.setUint8(h, l.z);
      head.setUint32(h + 4, l.x0, true);
      head.setUint32(h + 8, l.y0, true);
      head.setUint16(h + 12, l.cols, true);
      head.setUint16(h + 14, l.rows, true);
      head.setUint32(h + 16, at, true);
      for (let t = 0; t < l.index.length; t += 2, at += 8) {
        if (l.index[t + 1] === 0) continue;
        head.setUint32(at, l.index[t] + tilesAt, true);
        head.setUint16(at + 4, l.index[t + 1], true);
      }
    });
    const names = [];
    const ends = new Array(16).fill(0);
    let size = 0;
    for (const p of places) {
      const name = cut(p.name, 90);
      let search = cut(fold(p.name), 90);
      const plain = utf8.encode(p.name.replace(/[A-Z]/g, (c) => c.toLowerCase())).subarray(0, name.length);
      if (search.length === name.length && search.every((c, i) => c === plain[i])) search = new Uint8Array(0);
      const r = new DataView(new ArrayBuffer(11 + name.length + search.length));
      r.setUint8(0, p.kind);
      r.setUint8(1, name.length);
      r.setUint8(2, search.length);
      r.setInt32(3, Math.round(p.x), true);
      r.setInt32(7, Math.round(p.y), true);
      const b = new Uint8Array(r.buffer);
      b.set(name, 11);
      b.set(search, 11 + name.length);
      names.push(b);
      size += b.length;
      for (let k = p.kind; k < 16; ++k) ends[k] = size;
    }
    head.setUint32(24, tilesAt + this.size, true);
    head.setUint32(28, size, true);
    head.setUint32(32, places.length, true);
    ends.forEach((n, k) => head.setUint32(104 + 4 * k, n, true));
    if (tilesAt + this.size + size > 0xF0000000) throw new Error("This map is too large. Choose a smaller area.");
    return new Blob([bytes, ...this.parts, ...names], { type: "application/octet-stream" });
  }
}
