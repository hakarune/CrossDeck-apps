// Checks the map page's reading of .map files on a small one written here from
// the format's specification:  node tests/map_files.mjs
import assert from "node:assert/strict";
import { MapFile } from "../docs/maps/mapfile.js";
import { project, unproject } from "../docs/maps/tiles.js";

const utf8 = new TextEncoder();
const int = (n, bytes) => Array.from({ length: bytes }, (_, i) => Number(BigInt.asUintN(64, BigInt(n)) >> BigInt(8 * (bytes - 1 - i)) & 255n));
function unsigned(n) {
  const out = [];
  for (; n > 127; n = Math.floor(n / 128)) out.push(n % 128 | 128);
  return [...out, n];
}
function signed(n) {
  const out = [];
  let m = Math.abs(n);
  for (; m > 63; m = Math.floor(m / 128)) out.push(m % 128 | 128);
  return [...out, m | (n < 0 ? 64 : 0)];
}
const string = (s) => [...unsigned(utf8.encode(s).length), ...utf8.encode(s)];

// One tile of zoom 14, with another, all water, to its right.
const TX = 4710, TY = 6262;
const corner = unproject(TX * 256, TY * 256, 14);
const lat0 = Math.trunc(corner.lat * 1e6), lon0 = Math.trunc(corner.lon * 1e6);
const pointTags = ["place=town", "amenity=cafe", "natural=tree"];
const wayTags = ["highway=primary", "natural=water", "height=%f", "building=yes", "highway=footway"];

const poi = (dLat, dLon, tags, name) => [...signed(dLat), ...signed(dLon), 5 << 4 | tags.length, ...tags.flatMap(unsigned), name ? 0x80 : 0, ...(name ? string(name) : [])];
function ring(nodes, twice) {
  const out = [...unsigned(nodes.length), ...signed(nodes[0][0]), ...signed(nodes[0][1])];
  let before = [0, 0];
  for (let i = 1; i < nodes.length; ++i) {
    const d = [nodes[i][0] - nodes[i - 1][0], nodes[i][1] - nodes[i - 1][1]];
    out.push(...signed(twice ? d[0] - before[0] : d[0]), ...signed(twice ? d[1] - before[1] : d[1]));
    before = d;
  }
  return out;
}
function way(tags, values, { name, ref, label, twice }, rings) {
  const body = [255, 255, 5 << 4 | tags.length, ...tags.flatMap(unsigned), ...values,
    (name ? 0x80 : 0) | (ref ? 0x20 : 0) | (label ? 0x10 : 0) | (twice ? 0x04 : 0),
    ...(name ? string(name) : []), ...(ref ? string(ref) : []), ...(label ? label.flatMap(signed) : []),
    ...unsigned(rings.length), ...rings.flatMap((r) => ring(r, twice))];
  return [...unsigned(body.length), ...body];
}
const road = [[-3000, 1000], [-3500, 9000], [-4200, 17000]];
const lake = [[-1000, 1000], [-1000, 9000], [-6000, 9000], [-6000, 1000], [-1000, 1000]];
const island = [[-2000, 3000], [-2000, 5000], [-4000, 5000], [-4000, 3000], [-2000, 3000]];
const house = [[-7000, 1000], [-7000, 1300], [-7200, 1300], [-7200, 1000], [-7000, 1000]];
const pois = [...poi(-5000, 8000, [0], "Köln\ren\bCologne"), ...poi(-100, 200, [2], ""), ...poi(-6000, 300, [1], "Inkwell")];
const ways = [...way([0], [], { name: "Main Street", ref: "MD 70", twice: true }, [road]), ...way([1], [], { name: "Blot Lake", label: [-2500, 4000] }, [lake, island]),
  ...way([2, 3], [0x41, 0x20, 0, 0], {}, [house]), ...way([4], [], {}, [road])];
// Town, road and lake from zoom 12; the rest from 14.
const table = [1, 2, 0, 0, 2, 2, ...Array(14).fill(0)];
const tile = [...table, ...unsigned(pois.length), ...pois, ...ways];

const east = unproject((TX + 1.5) * 256, (TY + 0.5) * 256, 14), west = unproject((TX + 0.5) * 256, (TY + 0.5) * 256, 14);
const micro = (n) => int(Math.round(n * 1e6), 4);
function build() {
  const index = [...int(10, 5), 0x80, ...int(10 + tile.length, 4)];
  const rest = (start, size, total) => [...int(5, 4), ...int(total, 8), ...int(1800000000000, 8), ...micro(west.lat - 1e-5), ...micro(west.lon), ...micro(west.lat + 1e-5), ...micro(east.lon),
    ...int(256, 2), ...string("Mercator"), 0x44, ...micro(west.lat), ...micro(west.lon), ...string("test"),
    ...int(pointTags.length, 2), ...pointTags.flatMap(string), ...int(wayTags.length, 2), ...wayTags.flatMap(string), 1, 14, 12, 21, ...int(start, 8), ...int(size, 8)];
  const size = rest(0, 0, 0).length, start = 24 + size, body = [...index, ...tile];
  return Uint8Array.from([...utf8.encode("mapsforge binary OSM"), ...int(size, 4), ...rest(start, body.length, start + body.length), ...body]);
}
const file = (bytes) => Object.assign(new Blob([bytes]), { name: "test.map" });
const bytes = build();
const map = await MapFile.open(file(bytes));

const spot = ([dLat, dLon]) => {
  const p = project((lat0 + dLat) / 1e6, (lon0 + dLon) / 1e6, 14);
  return [(p.x / 256 - TX) * 4096, (p.y / 256 - TY) * 4096];
};
const near = (a, b) => assert.ok(a.length === b.length && a.every((v, i) => Math.abs(v - b[i]) < 0.01), `${a} is not ${b}`);

assert.ok(map.holds(west.lat, (west.lon + east.lon) / 2) && !map.holds(0, 0));
const all = await map.layers(14, TX, TY, 17);
assert.deepEqual(all.place[0].tags, { class: "town", name: "Köln", "name:latin": "Cologne" });
near(all.place[0].parts[0], spot([-5000, 8000]));
assert.equal(all.poi.length, 1);
assert.equal(all.poi[0].tags.name, "Inkwell");
assert.deepEqual(all.transportation.map((f) => f.tags.class), ["primary", "path"]);
near(all.transportation[0].parts[0], road.flatMap(spot));
assert.equal(all.transportation_name[0].tags.ref, "MD 70");
near(all.water[0].parts[1], island.flatMap(spot));
near(all.water_name[0].parts[0], spot([-3500, 5000]));
assert.equal(all.building.length, 1);

const far = await map.layers(11, TX >> 3, TY >> 3, 12);
assert.ok(far.place.length === 1 && far.transportation.length === 1 && far.water.length === 1 && !far.building && !far.poi && far.sea.length === 1);
assert.ok((await map.layers(14, TX + 1, TY, 15)).sea);
assert.deepEqual(await map.layers(14, TX + 9, TY, 15), {});
const points = await map.layers(14, TX, TY, 17, true);
assert.ok(points.place && !points.transportation);

await assert.rejects(MapFile.open(file(bytes.subarray(0, bytes.length - 9))), /not complete/);
await assert.rejects(MapFile.open(file(utf8.encode("OziExplorer Map Data File Version 2.2"))), /OziExplorer/);
await assert.rejects(MapFile.open(file(new Uint8Array(500))), /not a Mapsforge/);
console.log("map files: passed");
