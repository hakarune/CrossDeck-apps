// Turns fonts into .cpfont files away from the page's own thread. Python runs
// here (Pyodide) with CrossDeck's converter; ft.wasm draws the letters.
import { loadPyodide } from "./lib/pyodide.mjs";

const here = new URL(".", import.meta.url);

async function bytesOf(path) {
  const answer = await fetch(new URL(path, here));
  if (!answer.ok) throw new Error(`Could not load ${path}. Reload the page to try again.`);
  return answer.arrayBuffer();
}

async function loadFreeType() {
  let memory;
  // The module never opens files; these only keep its C library content.
  const wasi = new Proxy({}, {
    get: (_, name) => (a, b) => {
      if (name === "environ_sizes_get") {
        new DataView(memory.buffer).setUint32(a, 0, true);
        new DataView(memory.buffer).setUint32(b, 0, true);
        return 0;
      }
      if (name === "environ_get") return 0;
      if (name === "proc_exit") throw new Error("The font could not be read.");
      return 8; // no such file
    },
  });
  const { instance } = await WebAssembly.instantiate(await bytesOf("ft.wasm"), { wasi_snapshot_preview1: wasi });
  const ft = instance.exports;
  memory = ft.memory;
  ft._initialize();
  const open = new Map(); // face -> where its bytes are
  return {
    open(bytes) {
      const data = bytes.toJs ? bytes.toJs() : bytes;
      const at = ft.cp_alloc(data.length);
      if (!at) return 0;
      new Uint8Array(memory.buffer, at, data.length).set(data);
      const face = ft.cp_open(at, data.length);
      if (face) open.set(face, at);
      else ft.cp_free(at);
      return face;
    },
    closeAll() {
      for (const [face, at] of open) {
        ft.cp_close(face);
        ft.cp_free(at);
      }
      open.clear();
    },
    setSize: ft.cp_size,
    metric: ft.cp_metric,
    index: ft.cp_index,
    load: ft.cp_load,
    numbers: () => Array.from(new Int32Array(memory.buffer, ft.cp_result(), 6)),
    packed: () => new Uint8Array(memory.buffer, ft.cp_packed(), new Int32Array(memory.buffer, ft.cp_result(), 6)[5]),
  };
}

async function start() {
  const [python, drawer] = await Promise.all([loadPyodide({ indexURL: new URL("lib/", here).href }), loadFreeType()]);
  python.registerJsModule("ftwasm", drawer);
  python.unpackArchive(await bytesOf("lib/fonttools.whl"), "wheel");
  const files = ["freetype.py", "convert.py", "lib/fontconvert_sdcard.py", "lib/shaping_blob.py", "lib/cpfont_version.py"];
  python.FS.mkdirTree("/tool");
  python.FS.mkdirTree("/in");
  await Promise.all(files.map(async (file) =>
    python.FS.writeFile("/tool/" + file.split("/").pop(), new Uint8Array(await bytesOf(file)))));
  python.runPython("import sys; sys.path.insert(0, '/tool')");
  return { python, convert: python.pyimport("convert") };
}

let ready;

self.onmessage = async ({ data: job }) => {
  try {
    ready ??= start();
    const { python, convert } = await ready;
    self.postMessage({ type: "ready" });
    for (const [style, bytes] of Object.entries(job.fonts)) python.FS.writeFile("/in/" + style, new Uint8Array(bytes));
    const styles = Object.keys(job.fonts).filter((style) => style !== "fallback").join(",");
    const paths = convert.build(job.name, styles, "fallback" in job.fonts, job.intervals, job.sizes.join(","), job.autohint,
      (done, total) => self.postMessage({ type: "progress", done, total }));
    const files = paths.split(",").map((path) => ({ name: path.split("/").pop(), bytes: python.FS.readFile(path) }));
    self.postMessage({ type: "done", files }, files.map((file) => file.bytes.buffer));
  } catch (error) {
    // A Python error ends with "ValueError: what went wrong".
    const last = String(error.message ?? error).trim().split("\n").pop().replace(/^\w*(Error|Exception): /, "");
    self.postMessage({ type: "error", message: last });
  }
};
