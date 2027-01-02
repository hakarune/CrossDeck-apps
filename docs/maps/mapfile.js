// Reads Mapsforge .map files, versions 3 to 5, straight from the disk: only the
// parts an area needs. Written from the format's published specification.
// What it finds is handed on as the layers draw.js knows. GPL-3.0-or-later.
import { unproject } from "./tiles.js";

const text = new TextDecoder();
const MAGIC = "mapsforge binary OSM";

class Reader {
  constructor(bytes) {
    this.b = bytes;
    this.v = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    this.at = 0;
  }
  u8() { return this.v.getUint8(this.at++); }
  i16() { this.at += 2; return this.v.getInt16(this.at - 2); }
  i32() { this.at += 4; return this.v.getInt32(this.at - 4); }
  f32() { this.at += 4; return this.v.getFloat32(this.at - 4); }
  i64() { this.at += 8; return Number(this.v.getBigInt64(this.at - 8)); }
  unsigned() {
    let value = 0, scale = 1;
    for (;;) {
      const c = this.u8();
      value += (c & 127) * scale;
      if (c < 128) return value;
      scale *= 128;
    }
  }
  // The last byte has six bits and the sign.
  signed() {
    let value = 0, scale = 1;
    for (;;) {
      const c = this.u8();
      if (c < 128) {
        value += (c & 63) * scale;
        return c & 64 ? -value : value;
      }
      value += (c & 127) * scale;
      scale *= 128;
    }
  }
  string() {
    const n = this.unsigned();
    if (this.at + n > this.b.length) throw new RangeError();
    this.at += n;
    return text.decode(this.b.subarray(this.at - n, this.at));
  }
}

const read = async (blob, from, to) => new Uint8Array(await blob.slice(from, to).arrayBuffer());

// ---- What the tags mean, in the words of draw.js ----

const MINOR = new Set(["unclassified", "residential", "living_street", "road", "pedestrian", "busway"]);
const PATHS = new Set(["path", "footway", "cycleway", "bridleway", "steps", "byway"]);
const BIG = new Set(["motorway", "trunk", "primary", "secondary", "tertiary"]);
const AREAS = {
  natural: { wood: ["landcover", "wood"], scrub: ["landcover", "wood"], grassland: ["landcover", "grass"], beach: ["landcover", "sand"], sand: ["landcover", "sand"],
    water: ["water", "lake"], sea: ["sea", "sea"], nosea: ["land", "land"] },
  landuse: { forest: ["landcover", "wood"], wood: ["landcover", "wood"], grass: ["landcover", "grass"], meadow: ["landcover", "grass"], village_green: ["landcover", "grass"],
    recreation_ground: ["landcover", "grass"], cemetery: ["landuse", "cemetery"], reservoir: ["water", "lake"], basin: ["water", "lake"] },
  leisure: { park: ["landcover", "grass"], garden: ["landcover", "grass"], common: ["landcover", "grass"], golf_course: ["landcover", "grass"], pitch: ["landuse", "pitch"],
    playground: ["landuse", "playground"], stadium: ["landuse", "stadium"] },
  amenity: { grave_yard: ["landuse", "cemetery"] },
  tourism: { zoo: ["landuse", "zoo"] },
  waterway: { riverbank: ["water", "river"], dock: ["water", "dock"] },
};
const PLACES = new Set(["city", "town", "village", "suburb", "quarter", "neighbourhood", "hamlet", "island", "isolated_dwelling"]);

const same = (words) => Object.fromEntries(words.split(" ").map((w) => [w, w]));
const POIS = {
  amenity: { ...same("restaurant fast_food cafe bar ice_cream hospital doctors dentist pharmacy veterinary bank atm library fuel parking charging_station toilets theatre cinema " +
    "place_of_worship school university college kindergarten townhall police post_office fire_station courthouse community_centre ferry_terminal drinking_water"),
    pub: "beer", biergarten: "beer", nightclub: "bar", clinic: "doctors", arts_centre: "theatre", bus_station: "bus", marketplace: "shop" },
  tourism: { ...same("museum attraction zoo"), gallery: "art_gallery", theme_park: "attraction", viewpoint: "attraction", artwork: "attraction", hotel: "lodging", motel: "lodging",
    hostel: "lodging", guest_house: "lodging", apartment: "lodging", chalet: "lodging", alpine_hut: "lodging", camp_site: "campsite", caravan_site: "campsite" },
  historic: { castle: "castle", ruins: "castle", fort: "castle", monument: "monument", memorial: "monument", archaeological_site: "monument" },
  leisure: { ...same("park garden playground stadium"), sports_centre: "stadium", golf_course: "golf", nature_reserve: "park", water_park: "swimming", marina: "harbor" },
  railway: { station: "railway", halt: "railway", tram_stop: "railway" },
  highway: { bus_stop: "bus" },
  boundary: { national_park: "park" },
  natural: { beach: "park" },
};
const SHOPS = { supermarket: "grocery", convenience: "grocery", greengrocer: "grocery", bakery: "bakery", alcohol: "alcohol_shop", clothes: "clothing_store", hairdresser: "hairdresser",
  laundry: "laundry", books: "book", car: "car" };
// Shown first where there is not room for all.
const WELL_KNOWN = new Set(["railway", "hospital", "museum", "attraction", "theatre", "library", "castle", "university", "stadium", "zoo", "townhall", "park"]);

function poiOf(t) {
  if (t.shop && t.shop !== "no" && t.shop !== "vacant") return { class: SHOPS[t.shop] || "shop", subclass: t.shop };
  for (const key in POIS) {
    const c = t[key] && POIS[key][t[key]];
    if (c) return { class: c, subclass: t[key] };
  }
  return t.office && t.office !== "no" ? { class: "office", subclass: "office" } : null;
}

// "Köln\ren\bCologne": the local name, then others by language.
function names(s, out) {
  const [local, ...others] = s.split("\r");
  out.name = local;
  const english = others.find((o) => o.startsWith("en\b"));
  if (english) out["name:latin"] = english.slice(3);
  return out;
}

const put = (layers, layer, type, tags, parts) => (layers[layer] ||= []).push({ type, tags, parts });

function addPoint(layers, t, name, ele, p, apart) {
  const named = name ? names(name, {}) : {};
  if (apart) named.apart = apart;
  if (t.place) {
    if (name && PLACES.has(t.place)) put(layers, "place", 1, { class: t.place, ...named }, [p]);
  } else if (t.natural === "peak" || t.natural === "volcano") {
    if (name) put(layers, "mountain_peak", 1, { ...named, ele }, [p]);
  } else if (t.natural === "bay" || t.natural === "strait") {
    if (name) put(layers, "water_name", 1, { class: "bay", ...named }, [p]);
  } else if (t.aeroway === "aerodrome" || t.aeroway === "airport") {
    if (name) put(layers, "aerodrome_label", 1, named, [p]);
  } else {
    const poi = poiOf(t);
    if (poi) put(layers, "poi", 1, { ...poi, ...named, rank: WELL_KNOWN.has(poi.class) ? 8 : 30 }, [p]);
  }
}

function addWay(layers, t, name, ref, parts, label, zoom, metres) {
  const outer = parts[0], n = outer.length;
  const closed = n >= 8 && outer[0] === outer[n - 2] && outer[1] === outer[n - 1];
  const yes = (v) => v !== undefined && v !== "no";
  const tunnel = yes(t.tunnel) ? { brunnel: "tunnel" } : {};

  if (t.highway) {
    if (closed && t.area === "yes") return;
    const plain = t.highway.replace(/_link$/, "");
    const c = BIG.has(plain) ? plain : MINOR.has(t.highway) ? "minor" : PATHS.has(t.highway) ? "path" : t.highway === "track" || t.highway === "service" ? t.highway : null;
    if (!c || (zoom < 17 && t.highway === "footway")) return;
    const tags = { class: c, ...tunnel };
    if (plain !== t.highway) tags.ramp = 1;
    put(layers, "transportation", 2, tags, parts);
    if ((name || ref) && !tags.ramp) put(layers, "transportation_name", 2, { class: c, ref, ...(name ? names(name, {}) : {}) }, parts);
    return;
  }
  if (t.railway && !closed) {
    const c = t.railway === "rail" ? "rail" : ["light_rail", "subway", "tram", "narrow_gauge", "monorail", "funicular"].includes(t.railway) ? "transit" : null;
    if (c) put(layers, "transportation", 2, { class: c, service: yes(t.service) ? t.service : undefined, ...tunnel }, parts);
    return;
  }
  if (t.route === "ferry") {
    put(layers, "transportation", 2, { class: "ferry" }, parts);
    return;
  }
  if (t.waterway && !(closed && AREAS.waterway[t.waterway])) {
    if (!["river", "canal", "stream", "ditch", "drain"].includes(t.waterway)) return;
    put(layers, "waterway", 2, { class: t.waterway, ...tunnel }, parts);
    if (name && (t.waterway === "river" || t.waterway === "canal")) put(layers, "water_name", 2, { class: "river", ...names(name, {}), apart: 900 }, parts);
    return;
  }
  if (!closed) {
    if (t.aeroway === "runway" || t.aeroway === "taxiway") put(layers, "aeroway", 2, { class: t.aeroway }, parts);
    else if (Number(t.admin_level) <= 4) put(layers, "boundary", 2, { admin_level: Number(t.admin_level) }, parts);
    return;
  }

  let water = false;
  for (const key in AREAS) {
    const a = t[key] && AREAS[key][t[key]];
    if (!a) continue;
    water = a[0] === "water";
    put(layers, a[0], 3, { class: a[1] }, parts);
    break;
  }
  if (yes(t.building)) put(layers, "building", 3, {}, parts);
  if (!name) return;
  let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity;
  for (let i = 0; i < n; i += 2) {
    x0 = Math.min(x0, outer[i]);
    x1 = Math.max(x1, outer[i]);
    y0 = Math.min(y0, outer[i + 1]);
    y1 = Math.max(y1, outer[i + 1]);
  }
  const at = label || [(x0 + x1) / 2, (y0 + y1) / 2];
  // An area cut in pieces has its name on each of them.
  if (water) {
    const large = (x1 - x0) * (y1 - y0) * metres * metres > 250000;
    put(layers, "water_name", 1, { class: large ? "lake" : "pond", ...names(name, {}), apart: 500 }, [at]);
  } else {
    addPoint(layers, t, name, undefined, at, 300);
  }
}

// ---- The file ----

export class MapFile {
  static async open(file) {
    const first = await read(file, 0, 65536);
    const head = text.decode(first.subarray(0, 24));
    if (!head.startsWith(MAGIC)) {
      if (/^OziExplorer/i.test(head)) throw new Error(`${file.name} is an OziExplorer calibration file, which has no map in it. This page reads the .map files of Mapsforge.`);
      throw new Error(`${file.name} is not a Mapsforge map. This page reads the .map files that Mapsforge, OpenAndroMaps and BBBike offer.`);
    }
    const size = new DataView(first.buffer).getUint32(20);
    if (size > 4e6) throw new Error(`${file.name} is damaged.`);
    const self = new MapFile();
    self.file = file;
    self.name = file.name;
    try {
      self.header(new Reader(size + 24 > first.length ? await read(file, 0, size + 24) : first));
    } catch (e) {
      throw e instanceof RangeError ? new Error(`${file.name} is damaged.`) : e;
    }
    if (file.size < self.size) throw new Error(`${file.name} is not complete. Download it again.`);
    for (const part of self.parts) {
      part.index = await read(file, part.start + (self.debug ? 16 : 0), part.start + (self.debug ? 16 : 0) + part.cols * part.rows * 5);
    }
    return self;
  }

  header(r) {
    r.at = 24;
    const version = r.i32();
    if (version < 3 || version > 5) throw new Error(`${this.name} has version ${version} of the format. This page reads versions 3 to 5.`);
    this.size = r.i64();
    this.made = r.i64();
    const [south, west, north, east] = [r.i32(), r.i32(), r.i32(), r.i32()].map((n) => n / 1e6);
    this.bounds = { south, west, north, east };
    r.i16();
    const projection = r.string();
    if (projection !== "Mercator") throw new Error(`${this.name} is drawn in a way this page does not know: ${projection}.`);
    const flags = r.u8();
    this.debug = (flags & 0x80) !== 0;
    this.start = flags & 0x40 ? { lat: r.i32() / 1e6, lon: r.i32() / 1e6 } : { lat: (south + north) / 2, lon: (west + east) / 2 };
    if (flags & 0x20) r.u8();
    for (const bit of [0x10, 0x08, 0x04]) if (flags & bit) r.string();
    const tags = () => Array.from({ length: r.i16() & 0xFFFF }, () => {
      const s = r.string(), i = s.indexOf("=");
      return [s.slice(0, i), s.slice(i + 1)];
    });
    this.pointTags = tags();
    this.wayTags = tags();
    this.parts = Array.from({ length: r.u8() }, () => {
      const p = { base: r.u8(), min: r.u8(), max: r.u8(), start: r.i64(), size: r.i64() };
      const n = 2 ** p.base;
      const column = (lon) => Math.min(n - 1, Math.max(0, Math.floor((lon + 180) / 360 * n)));
      const row = (lat) => {
        const s = Math.sin(lat * Math.PI / 180);
        return Math.min(n - 1, Math.max(0, Math.floor((0.5 - Math.log((1 + s) / (1 - s)) / (4 * Math.PI)) * n)));
      };
      p.x0 = column(west);
      p.y0 = row(north);
      p.cols = column(east) - p.x0 + 1;
      p.rows = row(south) - p.y0 + 1;
      return p;
    });
    if (this.parts.length === 0) throw new RangeError();
  }

  holds(lat, lon) {
    const b = this.bounds;
    return lat >= b.south && lat <= b.north && lon >= b.west && lon <= b.east;
  }

  // Everything is on the disk already.
  get bytes() { return 0; }
  async fetchAll() {}

  // The layers of tile s/x/y as they are at `zoom`; `points` leaves out what has a shape.
  async layers(s, x, y, zoom, points = false) {
    const part = this.parts.find((p) => zoom >= p.min && zoom <= p.max) || (zoom < this.parts[0].min ? this.parts[0] : this.parts[this.parts.length - 1]);
    const out = {};
    const d = 2 ** (part.base - s);
    const x0 = Math.floor(x * d), y0 = Math.floor(y * d), side = Math.max(1, d);
    // A row of the file's tiles lies together: read it in one go.
    for (let ty = Math.max(y0, part.y0); ty < Math.min(y0 + side, part.y0 + part.rows); ++ty) {
      const from = Math.max(x0, part.x0), to = Math.min(x0 + side, part.x0 + part.cols);
      if (from >= to) continue;
      const entry = (tx) => {
        const i = (ty - part.y0) * part.cols + tx - part.x0;
        if (i >= part.cols * part.rows) return { at: part.size, water: false };
        const b = part.index, o = i * 5;
        return { at: (b[o] & 127) * 2 ** 32 + (b[o + 1] << 24 >>> 0) + (b[o + 2] << 16) + (b[o + 3] << 8) + b[o + 4], water: b[o] > 127 };
      };
      const begin = entry(from).at, end = entry(to).at;
      const data = end > begin ? await read(this.file, part.start + begin, part.start + end) : new Uint8Array(0);
      for (let tx = from; tx < to; ++tx) {
        const e = entry(tx), next = entry(tx + 1).at;
        if (e.water) {
          const k = 4096 / d, px = (tx - x * d) * k, py = (ty - y * d) * k;
          put(out, "sea", 3, { class: "sea" }, [[px, py, px + k, py, px + k, py + k, px, py + k, px, py]]);
        }
        if (next <= e.at) continue;
        try {
          this.tile(new Reader(data.subarray(e.at - begin, next - begin)), part, tx, ty, s, x, y, zoom, points, out);
        } catch (problem) {
          if (!(problem instanceof RangeError)) throw problem;  // a damaged tile shows what was read of it
        }
      }
    }
    return out;
  }

  tile(r, part, tx, ty, s, x, y, zoom, points, out) {
    if (this.debug) r.at += 32;
    const rows = part.max - part.min + 1;
    let pois = 0, ways = 0;
    for (let i = 0; i < rows; ++i) {
      const p = r.unsigned(), w = r.unsigned();
      if (part.min + i <= zoom) {
        pois += p;
        ways += w;
      }
    }
    let firstWay = r.unsigned();
    firstWay += r.at;

    // Millionths of a degree from the tile's corner, to 4096ths of tile s/x/y.
    const corner = unproject(tx * 256, ty * 256, part.base);
    const lat0 = Math.trunc(corner.lat * 1e6), lon0 = Math.trunc(corner.lon * 1e6);
    const world = 4096 * 2 ** s;
    const px = (lon) => (lon / 1e6 + 180) / 360 * world - x * 4096;
    const py = (lat) => {
      const q = Math.sin(lat / 1e6 * Math.PI / 180);
      return (0.5 - Math.log((1 + q) / (1 - q)) / (4 * Math.PI)) * world - y * 4096;
    };
    const metres = 40075016.686 * Math.cos(corner.lat * Math.PI / 180) / world;

    const tagsOf = (list, count) => {
      const t = {};
      const found = [];
      for (let i = 0; i < count; ++i) found.push(list[r.unsigned()] || ["", ""]);
      for (const [key, value] of found) {
        t[key] = value === "%b" ? r.u8() : value === "%i" ? r.i32() : value === "%f" ? r.f32() : value === "%h" ? r.i16() : value === "%s" ? r.string() : value;
      }
      return t;
    };

    for (let i = 0; i < pois; ++i) {
      if (this.debug) r.at += 32;
      const lat = lat0 + r.signed(), lon = lon0 + r.signed();
      const t = tagsOf(this.pointTags, r.u8() & 15);
      const has = r.u8();
      const name = has & 0x80 ? r.string() : "";
      if (has & 0x40) r.string();
      const ele = has & 0x20 ? r.signed() : undefined;
      addPoint(out, t, name, ele, [px(lon), py(lat)]);
    }
    if (points) return;

    r.at = firstWay;
    for (let i = 0; i < ways; ++i) {
      if (this.debug) r.at += 32;
      const size = r.unsigned();
      const next = r.at + size;
      r.at += 2;  // which quarters of quarters of the tile it is in
      const t = tagsOf(this.wayTags, r.u8() & 15);
      const has = r.u8();
      const name = has & 0x80 ? r.string() : "";
      if (has & 0x40) r.string();
      const ref = has & 0x20 ? r.string() : undefined;
      const label = has & 0x10 ? [r.signed(), r.signed()] : null;
      const blocks = has & 0x08 ? r.unsigned() : 1;
      for (let b = 0; b < blocks; ++b) {
        let at = null;
        const parts = [];
        for (let rings = r.unsigned(); rings > 0; --rings) {
          const nodes = r.unsigned();
          if (nodes > r.b.length) throw new RangeError();
          const p = new Array(2 * nodes);
          let lat = lat0 + r.signed(), lon = lon0 + r.signed(), dLat = 0, dLon = 0;
          if (label && !at) at = [px(lon + label[1]), py(lat + label[0])];
          p[0] = px(lon);
          p[1] = py(lat);
          for (let n = 1; n < nodes; ++n) {
            const a = r.signed(), o = r.signed();
            dLat = has & 0x04 ? dLat + a : a;
            dLon = has & 0x04 ? dLon + o : o;
            lat += dLat;
            lon += dLon;
            p[2 * n] = px(lon);
            p[2 * n + 1] = py(lat);
          }
          parts.push(p);
        }
        if (parts.length) addWay(out, t, name, ref, parts, at, zoom, metres);
      }
      r.at = next;
    }
  }
}
