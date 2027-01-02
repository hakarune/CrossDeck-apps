// The page that makes maps. GPL-3.0-or-later.
import { metresPerPixel, project, unproject } from "./tiles.js";
import { Source, makeMap, plan, preview } from "./make.js";
import { MapFile } from "./mapfile.js";
import { openKml } from "./kml.js";

const $ = (id) => document.getElementById(id);
const canvas = $("map");
const ctx = canvas.getContext("2d");

let place = null;    // { lat, lon }
let shown = null;    // what preview() answered
let source = new Source();
let mapFile = null;  // an opened .map file, used in place of the map server
let files = [];      // opened .kmz and .kml files
let drawing = null;  // stops the picture being drawn
let making = null;   // stops the map being made
let address = null;
let named = "";      // the title this page chose itself

const km = () => Number(document.querySelector("input[name=km]:checked").value);
const miles = () => $("units").value === "mi";
const across = () => miles() ? `${(2 * km() * 0.621371).toFixed(1)} miles` : `${2 * km()} km`;
const latin = () => $("names").value === "latin";

function say(where, words, problem = false) {
  where.textContent = words;
  where.classList.toggle("problem", problem);
}

function describe() {
  const p = plan(place.lat, place.lon, km(), !mapFile);
  // A finished tile takes 1 to 7 KB on the card.
  const mb = Math.max(1, Math.round(p.pictures * 7 / 1000));
  const detail = km() > 100 ? " It shows the larger roads, without street names." : km() > 50 ? " It shows the streets, but not their names." : "";
  say($("about"), p.tooMany ? "This area is too large for one map." : `${across()} across, at most about ${mb} MB on the card.${detail}`, p.tooMany);
  $("make").disabled = p.tooMany || making !== null;
}

async function show() {
  drawing?.abort();
  const mine = drawing = new AbortController();
  $("chosen").hidden = false;
  describe();
  say($("hint"), "Drawing…");
  try {
    if (source.bytes > 30e6) source = new Source();
    const p = await preview(mapFile || source, place.lat, place.lon, km(), canvas.width, canvas.height, latin(), files, mine.signal);
    if (mine.signal.aborted) return;
    shown = p;
    ctx.putImageData(p.image, 0, 0);
    const c = canvas.width / 2;
    ctx.lineWidth = 7;
    ctx.strokeStyle = "#fff";
    ctx.strokeRect(c - p.half, c - p.half, 2 * p.half, 2 * p.half);
    ctx.lineWidth = 3;
    ctx.strokeStyle = "#000";
    ctx.strokeRect(c - p.half, c - p.half, 2 * p.half, 2 * p.half);
    say($("hint"), "The frame is what goes on the map. Tap the picture to move the middle.");
  } catch (e) {
    if (!mine.signal.aborted) say($("hint"), trouble(e), true);
  }
}

function trouble(e) {
  if (e.name === "NotReadableError" || e.name === "NotFoundError") return "The browser can no longer read the file. Open it again.";
  return e instanceof TypeError ? "The map server cannot be reached." : e.message;
}

function choose(lat, lon, title) {
  if (mapFile && !mapFile.holds(lat, lon)) {
    say($("say"), `That is not on ${mapFile.name}. Choose another place, or remove the file.`, true);
    return;
  }
  place = { lat, lon };
  if (title) $("title").value = named = title.slice(0, 40);
  say($("say"), "");
  show();
}

$("search").addEventListener("submit", async (event) => {
  event.preventDefault();
  const words = $("query").value.trim();
  if (!words) return;
  $("found").replaceChildren();
  say($("say"), "Looking…");
  try {
    const r = await fetch(`https://nominatim.openstreetmap.org/search?format=jsonv2&limit=5&q=${encodeURIComponent(words)}`);
    if (!r.ok) throw new Error();
    const list = await r.json();
    say($("say"), list.length ? "" : "Nothing by that name. Try a town and a country.");
    for (const one of list) {
      const b = document.createElement("button");
      b.type = "button";
      b.className = "secondary";
      b.textContent = one.display_name;
      b.addEventListener("click", () => {
        $("found").replaceChildren();
        choose(Number(one.lat), Number(one.lon), one.name || one.display_name.split(",")[0]);
      });
      const li = document.createElement("li");
      li.append(b);
      $("found").append(li);
    }
  } catch {
    say($("say"), "The search cannot be reached. Try again in a while.", true);
  }
});

// ---- Files ----

function setSize(most) {
  const inputs = [...document.querySelectorAll("input[name=km]")].filter((i) => mapFile || !i.closest("label").classList.contains("wide"));
  (inputs.find((i) => Number(i.value) >= most) || inputs[inputs.length - 1]).checked = true;
}

function listFiles() {
  $("files").replaceChildren(...[...(mapFile ? [mapFile] : []), ...files].map((f) => {
    const li = document.createElement("li");
    const b = document.createElement("button");
    b.type = "button";
    b.className = "secondary";
    b.textContent = "Remove";
    b.setAttribute("aria-label", `Remove ${f.name}`);
    b.addEventListener("click", () => {
      if (making) return;
      if (f === mapFile) mapFile = null;
      else files = files.filter((o) => o !== f);
      listFiles();
      say($("filesay"), "");
      if (place) show();
    });
    const count = (n, one, many) => n ? [`${n.toLocaleString()} ${n === 1 ? one : many}`] : [];
    const what = f === mapFile ? `the map, from ${new Date(f.made).toLocaleDateString()}`
      : [...count(f.pins.length, "pin", "pins"), ...count(f.lines.length, "route", "routes"), ...count(f.areas.length, "area", "areas"), ...count(f.pictures.length, "picture", "pictures")].join(", ");
    li.append(b, ` ${f.name}: ${what}`);
    return li;
  }));
  for (const wide of document.querySelectorAll(".wide")) wide.hidden = !mapFile;
  if (!mapFile && km() > 30) setSize(30);
}

async function openFiles(list) {
  if (making || !list.length) return;
  say($("filesay"), "Opening…");
  const problems = [], notes = [];
  let opened = null, newMap = false;
  for (const file of list) {
    try {
      if (/\.km[lz]$/i.test(file.name)) {
        const k = await openKml(file);
        files.push(k);
        opened = k;
        if (k.links) notes.push(`${k.name} also has links to maps on the internet, which are left out.`);
        if (k.left) notes.push(`${k.left} of the pictures of ${k.name} could not be read.`);
      } else {
        mapFile = await MapFile.open(file);
        newMap = true;
      }
    } catch (e) {
      problems.push(e.name === "NotReadableError" ? `${file.name} cannot be read.` : e.message);
    }
  }
  listFiles();
  say($("filesay"), [...problems, ...notes].join(" "), problems.length > 0);
  if (!opened && !newMap) return;
  const bare = (name) => name.replace(/\.[^.]*$/, "").replace(/[-_]+/g, " ").replace(/(^| )[a-z]/g, (c) => c.toUpperCase());
  if (opened) {
    const b = opened.bounds;
    const lat = (b.north + b.south) / 2, lon = (b.east + b.west) / 2;
    if (mapFile && !mapFile.holds(lat, lon)) {
      say($("filesay"), `What is in ${opened.name} is not on ${mapFile.name}.`, true);
    } else {
      const a = project(b.north, b.west, 14), c = project(b.south, b.east, 14);
      setSize(Math.max(c.x - a.x, c.y - a.y) / 2 * metresPerPixel(lat, 14) / 1000 * 1.1);
      choose(lat, lon, $("title").value && $("title").value !== named ? "" : bare(opened.name));
      return;
    }
  }
  if (place && (!mapFile || mapFile.holds(place.lat, place.lon))) show();
  else choose(mapFile.start.lat, mapFile.start.lon, bare(mapFile.name));
}

$("open").addEventListener("change", async () => {
  await openFiles([...$("open").files]);
  $("open").value = "";
});
document.addEventListener("dragover", (event) => event.preventDefault());
document.addEventListener("drop", (event) => {
  event.preventDefault();
  openFiles([...event.dataTransfer.files]);
});

$("here").addEventListener("click", () => {
  say($("say"), "Asking your browser where you are…");
  navigator.geolocation.getCurrentPosition(
    (p) => choose(p.coords.latitude, p.coords.longitude, "My area"),
    () => say($("say"), "Your browser did not say where you are. Search for the place instead.", true));
});

canvas.addEventListener("click", (event) => {
  if (!shown || making) return;
  const r = canvas.getBoundingClientRect();
  const at = unproject(shown.left + (event.clientX - r.left) * canvas.width / r.width,
    shown.top + (event.clientY - r.top) * canvas.height / r.height, shown.z);
  choose(at.lat, at.lon);
});

function units() {
  for (const input of document.querySelectorAll("input[name=km]")) {
    input.nextElementSibling.textContent = miles() ? `${(input.value * 0.621371).toFixed(1)} mi` : `${input.value} km`;
  }
}
if (/^en-(US|GB)|^my|-(US|LR)$/.test(navigator.language)) $("units").value = "mi";
units();
$("units").addEventListener("change", () => {
  units();
  if (place) describe();
});
$("sizes").addEventListener("change", show);
$("names").addEventListener("change", show);
$("stop").addEventListener("click", () => making?.abort());

const fileName = (title) => (title.normalize("NFD").replace(/[^A-Za-z0-9]+/g, "-").replace(/^-+|-+$/g, "") || "map").slice(0, 40) + ".cdmap";

$("make").addEventListener("click", async () => {
  drawing?.abort();
  making = new AbortController();
  const title = $("title").value.trim() || "Map";
  $("ready").hidden = true;
  $("progress").hidden = $("stop").hidden = false;
  $("make").disabled = true;
  try {
    const made = await makeMap({ title, ...place, km: km(), latin: latin(), miles: miles(), mapFile, files }, making.signal, (words, part) => {
      say($("state"), words + "…");
      $("progress").value = part;
    });
    if (address) URL.revokeObjectURL(address);
    address = URL.createObjectURL(made.blob);
    $("save").href = address;
    $("save").download = fileName(title);
    $("save").click();
    $("ready").hidden = false;
    say($("state"), `Ready: ${(made.blob.size / 1e6).toFixed(1)} MB, with ${made.places.toLocaleString()} places to search for.${made.outside ? ` ${made.outside.toLocaleString()} from your files are outside it.` : ""}`);
  } catch (e) {
    const stopped = making.signal.aborted;
    say($("state"), stopped ? "Stopped." : trouble(e), !stopped);
  }
  making = null;
  $("progress").hidden = $("stop").hidden = true;
  describe();
});
