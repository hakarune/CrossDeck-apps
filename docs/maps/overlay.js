// What came from .kmz and .kml files, drawn over the map. GPL-3.0-or-later.
import { project } from "./tiles.js";

// Evenly spread greys that go on from one tile to the next.
const GREYS = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5];

export class Overlay {
  constructor(files) {
    this.files = files;
    this.z = -1;
  }

  // Everything in the world's pixels at zoom z.
  at(z) {
    if (this.z === z) return this;
    this.z = z;
    const path = (points) => {
      const p = [];
      const box = [Infinity, Infinity, -Infinity, -Infinity];
      points.forEach((one, i) => {
        const { x, y } = project(one.lat, one.lon, z);
        box[0] = Math.min(box[0], x);
        box[1] = Math.min(box[1], y);
        box[2] = Math.max(box[2], x);
        box[3] = Math.max(box[3], y);
        const n = p.length;
        if (i === 0 || i === points.length - 1 || Math.hypot(x - p[n - 2], y - p[n - 1]) >= 1) p.push(x, y);
      });
      return { p, box };
    };
    this.lines = this.files.flatMap((f) => f.lines.map((l) => ({ name: l.name, ...path(l.points) })));
    this.edges = this.files.flatMap((f) => f.areas.flatMap((a) => a.rings.map((r) => path(r))));
    this.pictures = this.files.flatMap((f) => f.pictures.map((o) => {
      const a = project(o.north, o.west, z), b = project(o.south, o.east, z);
      return { ...o, x: (a.x + b.x) / 2, y: (a.y + b.y) / 2, w: b.x - a.x, h: b.y - a.y };
    }));
    return this;
  }

  drawPictures(ctx, left, top, side) {
    for (const o of this.pictures) {
      const r = Math.hypot(o.w, o.h) / 2;
      if (o.x + r < left || o.y + r < top || o.x - r > left + side || o.y - r > top + side) continue;
      const canvas = new OffscreenCanvas(side, side);
      const g = canvas.getContext("2d", { willReadFrequently: true });
      g.translate(o.x - left, o.y - top);
      g.rotate(-o.turn * Math.PI / 180);
      g.imageSmoothingQuality = "high";
      g.drawImage(o.image, -o.w / 2, -o.h / 2, o.w, o.h);
      const data = g.getImageData(0, 0, side, side), d = data.data;
      for (let y = 0, i = 0; y < side; ++y) {
        for (let x = 0; x < side; ++x, i += 4) {
          const grey = d[i] * 0.3 + d[i + 1] * 0.59 + d[i + 2] * 0.11;
          d[i] = d[i + 1] = d[i + 2] = grey > GREYS[(y & 3) * 4 + (x & 3)] * 13 + 22 ? 255 : 0;
          d[i + 3] = d[i + 3] < 128 ? 0 : 255;
        }
      }
      g.putImageData(data, 0, 0);
      ctx.drawImage(canvas, 0, 0);
    }
  }

  drawLines(ctx, left, top, side) {
    const stroke = (list, width, color) => {
      ctx.strokeStyle = color;
      ctx.lineWidth = width;
      for (const { p, box } of list) {
        if (box[2] < left - 9 || box[3] < top - 9 || box[0] > left + side + 9 || box[1] > top + side + 9) continue;
        ctx.beginPath();
        ctx.moveTo(p[0] - left, p[1] - top);
        for (let i = 2; i < p.length; i += 2) ctx.lineTo(p[i] - left, p[i + 1] - top);
        ctx.stroke();
      }
    };
    const w = this.z >= 15 ? 5 : this.z >= 12 ? 4 : 3;
    ctx.lineJoin = ctx.lineCap = "round";
    stroke(this.edges, w + 3, "#fff");
    stroke(this.lines, w + 5, "#fff");
    stroke(this.edges, w - 1, "#000");
    stroke(this.lines, w, "#000");
    ctx.lineCap = "butt";
  }

  // The names, in the form draw.js places them.
  names() {
    const out = [];
    for (const f of this.files) {
      for (const pin of f.pins) {
        const { x, y } = project(pin.lat, pin.lon, this.z);
        // Every pin first, then the names there is room for.
        out.push({ s: " ", size: 1, rank: -3, x, y, a: 0, mark: "pin", always: true });
        if (pin.name) out.push({ s: pin.name, size: 17, rank: -2, x, y, a: 0, under: true });
      }
    }
    for (const l of this.lines) {
      const m = (l.p.length >> 2) * 2;
      if (l.name && Math.hypot(l.box[2] - l.box[0], l.box[3] - l.box[1]) > 120) out.push({ s: l.name, size: 17, rank: -1, x: l.p[m], y: l.p[m + 1], a: 0 });
    }
    return out;
  }

  // For Find: every pin, and where each route and area with a name begins.
  places() {
    return this.files.flatMap((f) => [
      ...f.pins,
      ...f.lines.filter((l) => l.name).map((l) => ({ name: l.name, ...l.points[0] })),
      ...f.areas.filter((a) => a.name).map((a) => ({ name: a.name, ...a.rings[0][0] })),
    ]).map((p) => ({ ...p, name: p.name || "Pin" }));
  }
}
