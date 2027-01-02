// Reads .kmz and .kml files: pins, routes, outlines, and pictures laid over the
// map. GPL-3.0-or-later.

const text = new TextDecoder();
const MOST = 200e6;  // of one file inside a .kmz

async function unpack(file) {
  const bytes = new Uint8Array(await file.arrayBuffer());
  const v = new DataView(bytes.buffer);
  const damaged = () => new Error(`${file.name} is damaged.`);
  let end = bytes.length - 22;
  while (end >= 0 && v.getUint32(end, true) !== 0x06054b50) --end;
  if (end < 0) throw damaged();
  const files = new Map();
  let at = v.getUint32(end + 16, true);
  try {
    for (let n = v.getUint16(end + 10, true); n > 0; --n) {
      if (v.getUint32(at, true) !== 0x02014b50) throw damaged();
      const name = v.getUint16(at + 28, true);
      files.set(text.decode(bytes.subarray(at + 46, at + 46 + name)).replaceAll("\\", "/"), {
        packed: v.getUint16(at + 10, true), size: v.getUint32(at + 20, true), full: v.getUint32(at + 24, true), at: v.getUint32(at + 42, true) });
      at += 46 + name + v.getUint16(at + 30, true) + v.getUint16(at + 32, true);
    }
  } catch {
    throw damaged();
  }
  const open = async (name) => {
    const f = files.get(name);
    if (!f || f.full > MOST || f.at + 30 > bytes.length) return null;
    const from = f.at + 30 + v.getUint16(f.at + 26, true) + v.getUint16(f.at + 28, true);
    const blob = new Blob([bytes.subarray(from, from + f.size)]);
    if (f.packed === 0) return blob;
    if (f.packed !== 8) return null;
    return new Response(blob.stream().pipeThrough(new DecompressionStream("deflate-raw"))).blob();
  };
  return { names: [...files.keys()], open };
}

function parse(source, name) {
  const read = (s) => new DOMParser().parseFromString(s, "application/xml");
  let doc = read(source);
  // Many programs use these prefixes without saying what they are.
  if (doc.getElementsByTagName("parsererror").length) {
    doc = read(source.replace(/<kml\b[^>]*>/, '<kml xmlns="http://www.opengis.net/kml/2.2" xmlns:gx="http://www.google.com/kml/ext/2.2" ' +
      'xmlns:atom="http://www.w3.org/2005/Atom" xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance">'));
  }
  if (doc.getElementsByTagName("parsererror").length || !/^(.*:)?kml$/i.test(doc.documentElement.nodeName)) throw new Error(`${name} cannot be read as KML.`);
  return doc;
}

const all = (node, tag) => [...node.getElementsByTagNameNS("*", tag)];
const child = (node, tag) => [...node.children].find((c) => c.localName === tag);
const words = (node) => (node?.textContent || "").trim();
const plain = (s) => s.replace(/<[^>]*>/g, " ").replace(/\s+/g, " ").trim();

function points(s) {
  const out = [];
  for (const one of s.trim().split(/\s+/)) {
    const [lon, lat] = one.split(",").map(Number);
    if (Number.isFinite(lat) && Number.isFinite(lon) && Math.abs(lat) < 85 && Math.abs(lon) <= 180) out.push({ lat, lon });
  }
  return out;
}

// { name, pins: [{ name, lat, lon }], lines: [{ name, points }], areas: [{ name, rings }],
//   pictures: [{ image, north, south, east, west, turn }], links, left, bounds }
export async function openKml(file) {
  const start = new Uint8Array(await file.slice(0, 4).arrayBuffer());
  const zipped = start[0] === 0x50 && start[1] === 0x4b;
  const zip = zipped ? await unpack(file) : null;
  const sources = [];
  if (zip) {
    for (const name of zip.names.filter((n) => /\.kml$/i.test(n))) {
      const blob = await zip.open(name);
      if (blob) sources.push({ name, text: await blob.text() });
    }
    if (!sources.length) throw new Error(`${file.name} has no KML in it.`);
  } else {
    sources.push({ name: "", text: await file.text() });
  }

  const out = { name: file.name, pins: [], lines: [], areas: [], pictures: [], links: 0, left: 0, bounds: null };
  const reach = (lat, lon) => {
    const b = out.bounds ||= { south: lat, north: lat, west: lon, east: lon };
    b.south = Math.min(b.south, lat);
    b.north = Math.max(b.north, lat);
    b.west = Math.min(b.west, lon);
    b.east = Math.max(b.east, lon);
  };
  for (const source of sources) {
    const doc = parse(source.text, file.name);
    for (const mark of all(doc, "Placemark")) {
      const name = plain(words(child(mark, "name"))).slice(0, 90);
      for (const g of all(mark, "Point")) {
        const p = points(words(child(g, "coordinates")))[0];
        if (p) out.pins.push({ name, ...p });
      }
      for (const g of all(mark, "LineString")) {
        const p = points(words(child(g, "coordinates")));
        if (p.length > 1) out.lines.push({ name, points: p });
      }
      for (const g of all(mark, "Track")) {
        const p = points(all(g, "coord").map((c) => words(c).split(/\s+/).slice(0, 2).join(",")).join(" "));
        if (p.length > 1) out.lines.push({ name, points: p });
      }
      for (const g of all(mark, "Polygon")) {
        const rings = all(g, "LinearRing").map((r) => points(words(child(r, "coordinates")))).filter((p) => p.length > 2);
        if (rings.length) out.areas.push({ name, rings });
      }
    }
    for (const over of all(doc, "GroundOverlay")) {
      const box = all(over, "LatLonBox")[0];
      const href = decodeURIComponent(words(all(over, "href")[0]).replace(/%(?![0-9a-f]{2})/gi, "%25"));
      const [north, south, east, west] = ["north", "south", "east", "west"].map((k) => parseFloat(words(box && child(box, k)) || "x"));
      const folder = source.name.replace(/[^/]*$/, "");
      const blob = zip && ((await zip.open(folder + href.replace(/^\.\//, ""))) || (await zip.open(href)));
      let image = null;
      try {
        image = blob && await createImageBitmap(blob);
      } catch {
        // A kind of picture the browser does not know.
      }
      if (!image || !(north > south) || !(east > west)) {
        ++out.left;
        continue;
      }
      out.pictures.push({ image, north, south, east, west, turn: parseFloat(words(child(box, "rotation"))) || 0 });
      reach(north, west);
      reach(south, east);
    }
    out.links += all(doc, "NetworkLink").length;
  }
  for (const p of out.pins) reach(p.lat, p.lon);
  for (const l of out.lines) for (const p of l.points) reach(p.lat, p.lon);
  for (const a of out.areas) for (const p of a.rings[0]) reach(p.lat, p.lon);
  if (!out.bounds) {
    throw new Error(out.links ? `${file.name} only has links to maps on the internet, so there is nothing in it to put on a map.`
      : out.left ? `The pictures of ${file.name} are not in the file, so there is nothing to put on a map.` : `${file.name} has no pins, routes or areas in it.`);
  }
  return out;
}
