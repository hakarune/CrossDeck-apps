import { Sender, SERVICE, CONTROL, DATA, STATUS, EXISTS, WRONG_CODE, LOCKED, cardName } from "./protocol.js";

const $ = (id) => document.getElementById(id);
const books = []; // { file, name, state, element }
let connection = null; // { device, sender }
let busy = false;

function say(text) {
  $("status").textContent = text;
}

function sizeOf(n) {
  return n < 1048576 ? `${Math.max(1, Math.round(n / 1024))} KB` : `${(n / 1048576).toFixed(1)} MB`;
}

function timeOf(seconds) {
  return seconds < 90 ? `${Math.max(1, Math.round(seconds))} s` : `${Math.round(seconds / 60)} min`;
}

function refresh() {
  const digits = $("code").value.replace(/\D/g, "");
  const waiting = books.some((b) => b.state === "waiting");
  $("send").disabled = busy || !waiting || (!connection && digits.length !== 6) || !navigator.bluetooth;
  $("send").textContent = connection ? "Send" : "Connect and send";
  $("send").hidden = busy;
  $("stop").hidden = !busy;
  for (const b of books) b.remove.hidden = b.state === "sending";
}

function add(files) {
  for (const file of files) {
    const name = cardName(file.name);
    if (!/\.(epub|txt|md|xtc|xtch)$/i.test(name)) {
      say(`${file.name} is not a book the reader can open.`);
      continue;
    }
    const element = document.createElement("li");
    const title = document.createElement("span");
    title.className = "name";
    title.textContent = name;
    const remove = document.createElement("button");
    remove.type = "button";
    remove.className = "secondary";
    remove.textContent = "Remove";
    const state = document.createElement("span");
    state.className = "state";
    state.textContent = sizeOf(file.size);
    element.append(title, remove, state);
    const book = { file, name, state: "waiting", element, line: state, remove };
    remove.addEventListener("click", () => {
      books.splice(books.indexOf(book), 1);
      element.remove();
      refresh();
    });
    books.push(book);
    $("books").append(element);
  }
  refresh();
}

async function connect(code) {
  const device = await navigator.bluetooth.requestDevice({ filters: [{ services: [SERVICE] }] });
  say(`Connecting to ${device.name || "the reader"}…`);
  const server = await device.gatt.connect();
  try {
    const service = await server.getPrimaryService(SERVICE);
    const control = await service.getCharacteristic(CONTROL);
    const data = await service.getCharacteristic(DATA);
    const status = await service.getCharacteristic(STATUS);
    // One Bluetooth operation at a time: browsers refuse a second.
    let last = Promise.resolve();
    const inTurn = (action) => {
      const mine = last.then(action);
      last = mine.catch(() => {});
      return mine;
    };
    const sender = new Sender({
      control: (bytes) => inTurn(() => control.writeValueWithResponse(bytes)),
      data: (bytes) => inTurn(() => data.writeValueWithoutResponse(bytes)),
    });
    status.addEventListener("characteristicvaluechanged", (event) => {
      const v = event.target.value;
      sender.received(new Uint8Array(v.buffer, v.byteOffset, v.byteLength));
    });
    await status.startNotifications();
    device.addEventListener("gattserverdisconnected", () => {
      sender.lost();
      if (connection && connection.sender === sender) {
        connection = null;
        if (!busy) say("The reader is no longer connected.");
        refresh();
      }
    }, { once: true });
    await sender.hello(code);
    return { device, sender };
  } catch (error) {
    server.disconnect();
    throw error;
  }
}

async function sendOne(sender, book) {
  const bytes = new Uint8Array(await book.file.arrayBuffer());
  const bar = document.createElement("progress");
  bar.max = bytes.length;
  bar.value = 0;
  book.element.append(bar);
  book.state = "sending";
  refresh();
  const start = Date.now();
  const onProgress = (got) => {
    bar.value = got;
    const seconds = (Date.now() - start) / 1000;
    const speed = got / Math.max(seconds, 0.1);
    const rest = seconds > 3 ? `, about ${timeOf((bytes.length - got) / speed)} left` : "";
    book.line.textContent = `${sizeOf(got)} of ${sizeOf(bytes.length)}, ${Math.round(speed / 1024)} KB/s${rest}`;
  };
  try {
    say(`Sending ${book.name}`);
    try {
      await sender.send(book.name, bytes, { onProgress });
    } catch (error) {
      if (error.why !== EXISTS || !confirm(`${book.name} is already on the reader. Replace it?`)) throw error;
      await sender.send(book.name, bytes, { replace: true, onProgress });
    }
    book.state = "sent";
    book.line.textContent = `On the reader (${sizeOf(bytes.length)} in ${timeOf((Date.now() - start) / 1000)})`;
  } catch (error) {
    book.state = error.why === EXISTS ? "skipped" : "waiting";
    book.line.textContent = error.message;
    throw error;
  } finally {
    bar.remove();
    refresh();
  }
}

async function go() {
  busy = true;
  refresh();
  let lock = null;
  try {
    if (!connection) {
      say("Choose the reader in the list.");
      connection = await connect($("code").value.replace(/\D/g, ""));
    }
    lock = await navigator.wakeLock?.request("screen").catch(() => null);
    let sent = 0;
    for (const book of [...books]) {
      if (book.state !== "waiting") continue;
      try {
        await sendOne(connection.sender, book);
        sent++;
      } catch (error) {
        if (!error.why) throw error; // the connection is gone, or stopped by hand
      }
    }
    say(sent === 1 ? "One book sent." : `${sent} books sent.`);
  } catch (error) {
    if (error.name === "NotFoundError") say("No reader chosen. Is its Bluetooth screen open?");
    else say(error.message || "Bluetooth failed.");
    if (error.why === WRONG_CODE || error.why === LOCKED) $("code").select();
  } finally {
    lock?.release().catch(() => {});
    busy = false;
    refresh();
  }
}

$("pick").addEventListener("click", () => $("files").click());
$("files").addEventListener("change", () => {
  add($("files").files);
  $("files").value = "";
});
$("code").addEventListener("input", refresh);
$("code").addEventListener("keydown", (e) => {
  if (e.key === "Enter" && !$("send").disabled) go();
});
$("send").addEventListener("click", go);
$("stop").addEventListener("click", () => connection?.sender.cancel());
for (const type of ["dragenter", "dragover"]) {
  document.addEventListener(type, (e) => {
    e.preventDefault();
    $("drop").classList.add("over");
  });
}
for (const type of ["dragleave", "drop"]) {
  document.addEventListener(type, (e) => {
    e.preventDefault();
    $("drop").classList.remove("over");
    if (type === "drop") add(e.dataTransfer.files);
  });
}
window.addEventListener("beforeunload", (e) => {
  if (busy) e.preventDefault();
});

if (!navigator.bluetooth) {
  $("unsupported").hidden = false;
  $("unsupported").textContent = window.isSecureContext
    ? "This browser has no Bluetooth for web pages. Open this page in Chrome or Edge on Android, Windows, macOS or ChromeOS."
    : "Browsers allow Bluetooth only on https pages. Open this page's https address.";
}
refresh();
