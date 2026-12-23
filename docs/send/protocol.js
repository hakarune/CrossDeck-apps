// The sender's side of CrossDeck's Bluetooth book transfer. No page and no radio in here:
// tests/send.mjs runs it against the reader's own code.
// The protocol: https://github.com/hakarune/CrossDeck/blob/main/docs/crossdeck/bluetooth-transfer.md

export const SERVICE = "c0d30001-5b1e-4c5a-9d2a-7a4e0b8c1f60";
export const CONTROL = "c0d30002-5b1e-4c5a-9d2a-7a4e0b8c1f60";
export const DATA = "c0d30003-5b1e-4c5a-9d2a-7a4e0b8c1f60";
export const STATUS = "c0d30004-5b1e-4c5a-9d2a-7a4e0b8c1f60";

const VERSION = 1;
const HELLO = 1, BEGIN = 2, END = 3, CANCEL = 4;
const WELCOME = 0x81, READY = 0x82, GOT = 0x83, DONE = 0x84, REFUSED = 0x85;
const ANSWER_MS = 5000;   // ask again after this long without an answer
const FINISH_MS = 15000;  // the reader may need a while to put a book in its place
const TRIES = 4;
const STALL_MS = 1500;    // no progress for this long: go back to what the reader has
const DEAD_MS = 20000;    // no progress for this long: give up

export const WRONG_CODE = 1, LOCKED = 2, NOT_A_BOOK = 4, EXISTS = 5;
const WHY = {
  1: "That is not the code on the reader's screen.",
  2: "Too many wrong codes. Leave the Bluetooth screen on the reader and open it again for a new code.",
  3: "The reader did not understand. This page and the reader's firmware may be of different versions.",
  4: "The reader takes EPUB, TXT, MD, XTC and XTCH files.",
  5: "A book with this name is already on the reader.",
  6: "The reader could not write to its card. It may be full.",
  7: "The book arrived damaged. Send it again.",
  8: "The book is empty or too big.",
  9: "The reader cannot use this file name.",
  10: "The reader lost track of the book. Send it again.",
};

export class Refused extends Error {
  constructor(why) {
    super(WHY[why] || `The reader refused (${why}).`);
    this.why = why;
  }
}

const TABLE = new Uint32Array(256).map((_, n) => {
  for (let k = 0; k < 8; k++) n = n & 1 ? (n >>> 1) ^ 0xedb88320 : n >>> 1;
  return n;
});

export function crc32(bytes) {
  let crc = 0xffffffff;
  for (const b of bytes) crc = (crc >>> 8) ^ TABLE[(crc ^ b) & 255];
  return (crc ^ 0xffffffff) >>> 0;
}

// The name as the reader's card can hold it: at most 180 bytes, its ending kept.
export function cardName(name) {
  name = name.normalize("NFC").replace(/[\u0000-\u001f\u007f/\\:*?"<>|]/g, "_").replace(/^[. ]+|[. ]+$/g, "");
  const dot = name.lastIndexOf(".");
  const end = dot > 0 ? name.slice(dot) : "";
  const stem = [...(dot > 0 ? name.slice(0, dot) : name)];
  const size = (s) => new TextEncoder().encode(s).length;
  while (stem.length > 1 && size(stem.join("") + end) > 180) stem.pop();
  return stem.join("").trimEnd() + end;
}

// `link` has control(bytes) and data(bytes), which send one packet each and return a promise. Give every
// packet from the reader to received(), and call lost() when the connection ends.
export class Sender {
  constructor(link) {
    this.link = link;
    this.gone = false;
    this.wake = null;
  }

  received(bytes) {
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    if (!view.byteLength) return;
    const kind = view.getUint8(0);
    if (kind === GOT && view.byteLength >= 6) {
      this.progress(view.getUint32(1, true), view.getUint8(5) === 1);
      return;
    }
    this.answers.push(kind === REFUSED ? { kind, why: view.getUint8(1) } : { kind, view });
    this.stir();
  }

  lost() {
    this.gone = true;
    this.stir();
  }

  cancel() {
    this.cancelled = true;
    this.stir();
  }

  async hello(code) {
    const digits = new TextEncoder().encode(code);
    const { view } = await this.ask([HELLO, VERSION, ...digits], WELCOME, ANSWER_MS);
    this.chunk = view.getUint16(2, true);
    this.window = view.getUint32(4, true);
  }

  // Sends one book. `onProgress(bytes)` tells how much is on the reader's card.
  async send(name, bytes, { replace = false, onProgress = () => {} } = {}) {
    this.cancelled = false;
    this.got = 0;
    this.sent = 0;
    this.moved = Date.now();
    this.wentBack = 0;
    this.onProgress = onProgress;
    this.total = bytes.length;
    await this.ask([BEGIN, replace ? 1 : 0, ...le32(bytes.length), ...new TextEncoder().encode(name)], READY, ANSWER_MS);
    this.moved = Date.now();

    let retreated = Date.now();
    while (this.got < bytes.length) {
      this.check();
      const now = Date.now();
      if (now - this.moved > DEAD_MS) throw new Error("The reader stopped answering.");
      if (now - Math.max(this.moved, retreated) > STALL_MS) {
        this.sent = this.got;
        retreated = now;
      }
      if (this.sent < bytes.length && this.sent - this.got < this.window) {
        const from = this.sent;
        const part = bytes.subarray(from, from + this.chunk);
        const packet = new Uint8Array(4 + part.length);
        packet.set(le32(from));
        packet.set(part, 4);
        this.sent = from + part.length;
        await this.link.data(packet);
      } else {
        await this.pause(200);
      }
    }
    await this.ask([END, ...le32(crc32(bytes))], DONE, FINISH_MS);
  }

  // ---- inside

  answers = [];

  progress(got, again) {
    if (got > this.total) return;
    if (got > this.got) {
      this.got = got;
      this.moved = Date.now();
      if (this.sent < got) this.sent = got;
      this.onProgress(got);
    }
    // A packet went missing: go back once, and give the packets already on the way time to pass.
    if (again && got >= this.got && Date.now() - this.wentBack > 300) {
      this.wentBack = Date.now();
      this.sent = got;
    }
    this.stir();
  }

  check() {
    if (this.gone) throw new Error("The connection to the reader ended.");
    const no = this.answers.find((a) => a.kind === REFUSED);
    if (no) {
      this.answers = [];
      throw new Refused(no.why);
    }
    if (this.cancelled) {
      this.cancelled = false;
      this.link.control(new Uint8Array([CANCEL])).catch(() => {});
      const stop = new Error("Cancelled.");
      stop.cancelled = true;
      throw stop;
    }
  }

  async ask(message, wanted, patience) {
    this.answers = [];
    for (let i = 0; i < TRIES; i++) {
      await this.link.control(new Uint8Array(message));
      const until = Date.now() + patience;
      while (Date.now() < until) {
        this.check();
        const answer = this.answers.find((a) => a.kind === wanted);
        if (answer) {
          this.answers = [];
          return answer;
        }
        await this.pause(until - Date.now());
      }
    }
    throw new Error("The reader does not answer.");
  }

  stir() {
    if (this.wake) this.wake();
  }

  pause(ms) {
    return new Promise((resolve) => {
      const timer = setTimeout(done, Math.max(0, ms));
      const self = this;
      function done() {
        clearTimeout(timer);
        self.wake = null;
        resolve();
      }
      this.wake = done;
    });
  }
}

function le32(n) {
  return [n & 255, (n >>> 8) & 255, (n >>> 16) & 255, (n >>> 24) & 255];
}
