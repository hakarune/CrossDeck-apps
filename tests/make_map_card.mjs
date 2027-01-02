// Makes the small, invented map the Maps app's tests use, with the web page's
// own code:  node tests/make_map_card.mjs
import { readFileSync, writeFileSync, mkdirSync } from "node:fs";

const source = readFileSync(new URL("../docs/maps/pack.js", import.meta.url), "utf8");
const { Pack } = await import("data:text/javascript;base64," + Buffer.from(source).toString("base64"));

// Streets every 128 pixels of the last level, a lake, and a park.
function tile(shift, x, y) {
  const bits = new Uint8Array(8192);
  for (let row = 0; row < 256; ++row) {
    for (let col = 0; col < 256; ++col) {
      const px = (x * 256 + col) << shift, py = (y * 256 + row) << shift;
      const street = px % 128 < 4 << shift || py % 128 < 4 << shift;
      const lake = (px - 1100) ** 2 + (py - 700) ** 2 < 200 ** 2;
      const park = px > 300 && px < 620 && py > 1100 && py < 1400;
      if (lake ? (row + col) % 2 === 0 : street || (park && row % 4 === 0 && col % 4 === 0)) bits[row * 32 + (col >> 3)] |= 128 >> (col & 7);
    }
  }
  return bits;
}

const pack = new Pack({ title: "Inkton", center: { x: 1024, y: 1024 }, metres: 1.5, made: 1800000000, miles: false });
[2, 1, 0].forEach((shift) => {
  const n = 8 >> shift;
  pack.addLevel(16 - shift, 0, 0, n, n);
  for (let y = 0; y < n; ++y) {
    for (let x = 0; x < n; ++x) pack.addTile(x, y, tile(shift, x, y));
  }
});
const blob = pack.finish([
  { kind: 0, name: "Inkton", x: 1024, y: 1024 },
  { kind: 1, name: "Quire Street", x: 900, y: 1152 },
  { kind: 1, name: "Łuk Émile", x: 1400, y: 1300 },
  { kind: 2, name: "The Folio Café", x: 1160, y: 1030 },
  { kind: 2, name: "Inkton Noodles", x: 400, y: 200 },
  { kind: 4, name: "Inkton Station", x: 640, y: 1664 },
  { kind: 12, name: "Town Library", x: 1030, y: 900 },
]);
const card = new URL("../apps/maps/screens/card/maps/", import.meta.url);
mkdirSync(card, { recursive: true });
writeFileSync(new URL("Inkton.cdmap", card), Buffer.from(await blob.arrayBuffer()));
console.log(blob.size, "bytes");
