// The page that makes maps. GPL-3.0-or-later.
import { unproject } from "./tiles.js";
import { Source, makeMap, plan, preview } from "./make.js";

const $ = (id) => document.getElementById(id);
const canvas = $("map");
const ctx = canvas.getContext("2d");

let place = null;    // { lat, lon }
let shown = null;    // what preview() answered
let source = new Source();
let drawing = null;  // stops the picture being drawn
let making = null;   // stops the map being made
let address = null;

const km = () => Number(document.querySelector("input[name=km]:checked").value);
const miles = () => $("units").value === "mi";
const across = () => miles() ? `${(2 * km() * 0.621371).toFixed(1)} miles` : `${2 * km()} km`;
const latin = () => $("names").value === "latin";

function say(where, words, problem = false) {
  where.textContent = words;
  where.classList.toggle("problem", problem);
}

function describe() {
  const p = plan(place.lat, place.lon, km());
  // A finished tile takes 1 to 7 KB on the card.
  const mb = Math.max(1, Math.round(p.pictures * 7 / 1000));
  say($("about"), p.tooMany ? "This area is too large for one map." : `${across()} across, at most about ${mb} MB on the card.`, p.tooMany);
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
    const p = await preview(source, place.lat, place.lon, km(), canvas.width, canvas.height, latin(), mine.signal);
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
    if (!mine.signal.aborted) say($("hint"), e instanceof TypeError ? "The map server cannot be reached." : e.message, true);
  }
}

function choose(lat, lon, title) {
  place = { lat, lon };
  if (title) $("title").value = title.slice(0, 40);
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
    const made = await makeMap({ title, ...place, km: km(), latin: latin(), miles: miles() }, making.signal, (words, part) => {
      say($("state"), words + "…");
      $("progress").value = part;
    });
    if (address) URL.revokeObjectURL(address);
    address = URL.createObjectURL(made.blob);
    $("save").href = address;
    $("save").download = fileName(title);
    $("save").click();
    $("ready").hidden = false;
    say($("state"), `Ready: ${(made.blob.size / 1e6).toFixed(1)} MB, with ${made.places.toLocaleString()} places to search for.`);
  } catch (e) {
    const stopped = making.signal.aborted;
    say($("state"), stopped ? "Stopped." : e instanceof TypeError ? "The map server cannot be reached." : e.message, !stopped);
  }
  making = null;
  $("progress").hidden = $("stop").hidden = true;
  describe();
});
