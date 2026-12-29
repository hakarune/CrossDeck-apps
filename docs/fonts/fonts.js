import { drawPage, readCpfont, zip } from "./cpfont.js";

const $ = (id) => document.getElementById(id);
const STYLES = { regular: "Regular", bold: "Bold", italic: "Italic", bolditalic: "Bold italic", fallback: "For missing letters" };
const SIZES = [8, 10, 12, 14, 16, 18, 20, 22, 24, 28];
const USUAL = [12, 14, 16, 18];
const SCRIPTS = [
  ["latin-ext", "Latin (English and most of Europe)"], ["greek", "Greek"], ["cyrillic", "Cyrillic"],
  ["vietnamese", "Vietnamese"], ["hebrew", "Hebrew"], ["arabic", "Arabic"], ["armenian", "Armenian"],
  ["georgian", "Georgian"], ["ethiopic", "Ethiopic"], ["devanagari", "Devanagari (Hindi, Marathi)"],
  ["bengali", "Bengali"], ["gurmukhi", "Gurmukhi"], ["gujarati", "Gujarati"], ["oriya", "Odia"], ["tamil", "Tamil"],
  ["telugu", "Telugu"], ["kannada", "Kannada"], ["malayalam", "Malayalam"], ["sinhala", "Sinhala"],
  ["cjk", "Chinese and Japanese"], ["hangul", "Korean"], ["cherokee", "Cherokee"], ["tifinagh", "Tifinagh"],
  ["ipa-chars", "Phonetic (IPA)"], ["symbols", "Symbols and arrows"],
];
const SAMPLE = `Alice was beginning to get very tired of sitting by her sister on the bank, and of having nothing to do: once or twice she had peeped into the book her sister was reading, but it had no pictures or conversations in it, “and what is the use of a book,” thought Alice “without pictures or conversations?”

So she was considering in her own mind (as well as she could, for the hot day made her feel very sleepy and stupid), whether the pleasure of making a daisy-chain would be worth the trouble of getting up and picking the daisies.

0123456789 & fi fl ffi AV To Ty é ü ñ ß`;
const MOST_INTERVALS = 4096; // more than this and the reader refuses the font

const chosen = new Map(); // style -> File
let worker = null, files = [], styles = {};

for (const size of SIZES) {
  $("sizes").insertAdjacentHTML("beforeend",
    `<label><input type="checkbox" value="${size}"${USUAL.includes(size) ? " checked" : ""}> ${size}</label>`);
}
for (const [id, name] of SCRIPTS) {
  $("scripts").insertAdjacentHTML("beforeend",
    `<label><input type="checkbox" value="${id}"${id === "latin-ext" ? " checked" : ""}> ${name}</label>`);
}
$("sample").value = SAMPLE;

const ticked = (id) => [...$(id).querySelectorAll("input:checked")].map((box) => box.value);

function say(text, problem = false) {
  $("status").textContent = text;
  $("status").classList.toggle("problem", problem);
}

function styleOf(fileName) {
  const name = fileName.replace(/\.[^.]*$/, "");
  const bold = /bold|[-_ ](bd|b|bi|z)$/i.test(name) && !/semi-?bold|demi-?bold/i.test(name);
  const italic = /italic|oblique|[-_ ](it|i|bi|z)$/i.test(name);
  return bold ? (italic ? "bolditalic" : "bold") : italic ? "italic" : "regular";
}

function familyOf(fileName) {
  return fileName.replace(/\.[^.]*$/, "")
    .replace(/[-_ ]*(variablefont.*|regular|book|roman|semi-?bold|bold|italic|oblique|medium)+$/i, "")
    .replace(/[^A-Za-z0-9-]+/g, "-").replace(/^-+|-+$/g, "").slice(0, 31);
}

function add(list) {
  const rejected = [];
  for (const file of list) {
    if (!/\.(ttf|otf)$/i.test(file.name)) {
      rejected.push(file.name);
      continue;
    }
    let style = styleOf(file.name);
    if (chosen.has(style)) style = Object.keys(STYLES).find((free) => free !== "fallback" && !chosen.has(free)) ?? style;
    chosen.set(style, file);
  }
  if (!$("name").value && chosen.size) $("name").value = familyOf((chosen.get("regular") ?? [...chosen.values()][0]).name);
  say(rejected.length ? `Only TTF and OTF files work here, not ${rejected.join(", ")}.` : "", rejected.length > 0);
  showFonts();
}

function showFonts() {
  $("fonts").replaceChildren(...Object.keys(STYLES).filter((style) => chosen.has(style)).map((style) => {
    const item = document.createElement("li");
    const name = document.createElement("span");
    name.className = "name";
    name.textContent = chosen.get(style).name;
    const select = document.createElement("select");
    select.setAttribute("aria-label", `Style of ${chosen.get(style).name}`);
    for (const [id, label] of Object.entries(STYLES)) select.add(new Option(label, id, false, id === style));
    select.onchange = () => {
      const other = chosen.get(select.value), mine = chosen.get(style);
      chosen.set(select.value, mine);
      if (other) chosen.set(style, other);
      else chosen.delete(style);
      showFonts();
    };
    const remove = document.createElement("button");
    remove.type = "button";
    remove.className = "secondary";
    remove.textContent = "Remove";
    remove.onclick = () => {
      chosen.delete(style);
      showFonts();
    };
    item.append(name, select, remove);
    return item;
  }));
  check();
}

function check() {
  const usable = [...chosen.keys()].some((style) => style !== "fallback");
  $("make").disabled = !usable || !$("name").value.trim() ||
    !ticked("sizes").length || !(ticked("scripts").length || $("ranges").value.trim());
}

function working(on) {
  $("make").hidden = on;
  $("stop").hidden = !on;
  $("progress").hidden = !on;
  for (const field of document.querySelectorAll("#drop button, #fonts button, #fonts select, #name, #sizes input, #scripts input, details input")) {
    field.disabled = on;
  }
}

function dropWorker() {
  worker?.terminate();
  worker = null;
}

async function make() {
  const name = $("name").value.trim();
  if (!/^[A-Za-z0-9-]{1,31}$/.test(name)) return say("The name can only have letters, numbers and dashes, 31 at most.", true);
  const ranges = $("ranges").value.split(",").map((range) => range.trim()).filter(Boolean);
  if (!ranges.every((range) => /^\(0x[0-9a-f]+-0x[0-9a-f]+\)$/i.test(range))) {
    return say("Write other characters as ranges such as (0x2190-0x21FF).", true);
  }
  // The reader needs a regular style, so a lone bold or italic file becomes it.
  const order = Object.keys(STYLES).filter((style) => chosen.has(style));
  const fonts = {};
  for (const style of order) fonts[style] = await chosen.get(style).arrayBuffer();
  if (!fonts.regular) {
    const first = order.find((style) => style !== "fallback");
    fonts.regular = fonts[first];
    delete fonts[first];
  }
  const sizes = ticked("sizes").map(Number);
  $("result").hidden = true;
  working(true);
  $("progress").removeAttribute("value");
  say(worker ? "Drawing the letters…" : "Loading the tools…");
  const started = performance.now();
  worker ??= new Worker("worker.js", { type: "module" });
  const failed = (message) => {
    dropWorker();
    working(false);
    say(message, true);
  };
  worker.onerror = () => failed("The tools could not start. Try a current version of Chrome, Edge, Firefox or Safari.");
  worker.onmessage = ({ data }) => {
    if (data.type === "ready") say("Drawing the letters…");
    if (data.type === "progress") $("progress").value = data.done / data.total;
    if (data.type === "error") failed(data.message);
    if (data.type === "done") {
      working(false);
      say(`Done in ${Math.max(1, Math.round((performance.now() - started) / 1000))} seconds.`);
      finish(name, data.files);
    }
  };
  worker.postMessage({
    name, fonts, sizes, autohint: $("autohint").checked, intervals: [...ticked("scripts"), ...ranges].join(","),
  });
}

function finish(name, made) {
  files = made.map((file) => ({ name: `fonts/${name}/${file.name}`, bytes: file.bytes }));
  $("folder").textContent = `fonts/${name}`;
  const total = files.reduce((sum, file) => sum + file.bytes.length, 0);
  $("size").textContent = `${(total / 1e6).toFixed(1)} MB, ${files.length} ${files.length === 1 ? "size" : "sizes"}`;
  $("showSize").replaceChildren(...files.map((file, i) => new Option(file.name.match(/_(\d+)\.cpfont$/)[1] + " pt", i)));
  const usual = files.findIndex((file) => file.name.endsWith("_14.cpfont"));
  $("showSize").value = Math.max(0, usual);
  $("result").hidden = false;
  open();
}

function open() {
  styles = readCpfont(files[$("showSize").value].bytes);
  const before = $("showStyle").value;
  $("showStyle").replaceChildren(...Object.keys(styles).map((id) => new Option(Object.values(STYLES)[id], id)));
  if (before in styles) $("showStyle").value = before;
  if (Object.values(styles).some((style) => style.intervalCount > MOST_INTERVALS)) {
    say("This font has too many gaps for the reader. Add a fuller font as “For missing letters”, or choose fewer alphabets.", true);
  }
  draw();
}

function draw() {
  const missing = drawPage($("page"), styles[$("showStyle").value], $("sample").value);
  $("missing").textContent = missing.length ? `Not in these files: ${missing.join(" ")}` : "";
}

$("pick").onclick = () => $("files").click();
$("files").onchange = () => {
  add($("files").files);
  $("files").value = "";
};
$("drop").ondragover = (event) => {
  event.preventDefault();
  $("drop").classList.add("over");
};
$("drop").ondragleave = () => $("drop").classList.remove("over");
$("drop").ondrop = (event) => {
  event.preventDefault();
  $("drop").classList.remove("over");
  if (!$("pick").disabled) add(event.dataTransfer.files);
};
document.querySelector("main").addEventListener("input", check);
$("make").onclick = make;
$("stop").onclick = () => {
  dropWorker();
  working(false);
  say("Stopped.");
};
$("save").onclick = () => {
  const link = document.createElement("a");
  link.href = URL.createObjectURL(zip(files));
  link.download = `${$("folder").textContent.slice(6)}-fonts.zip`;
  link.click();
  setTimeout(() => URL.revokeObjectURL(link.href), 60000);
};
$("showSize").onchange = open;
$("showStyle").onchange = draw;
$("sample").oninput = draw;
